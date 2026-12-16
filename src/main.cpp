// RDR2-VR â€” ScriptHookRDR2 ASI eklentisi (kendi SDK katmanimizla, resmi SDK gerekmez)
// - Alternatif goz kamerasi + kafa takibi
// - Menu / ara sahne / kararma: sinema modu (sabit dev ekran, mide bulantisi yok)
// - Kolla nisan alma ve ates etme, ellerin isaretleri
// - Ata binme (horse.cpp)

#include <windows.h>
#include <cmath>
#include <atomic>
#include "natives.h"
#include "config.h"
#include "pose_source.h"
#include "vr_runtime.h"
#include "log.h"

// ScriptHookRDR2.dll'yi ice aktar: Windows onu modumuzdan once yukler (importlib/*.lib)
__declspec(dllimport) void scriptWait(DWORD);
extern "C" __declspec(dllexport) volatile void* g_rdr2vrForceImport = (void*)&scriptWait;

bool InstallD3D12Hooks();
void RemoveD3D12Hooks();
void UpdateRidingControls(const Config& cfg);
void UpdateMenuControls(const Config& cfg);
void ReleaseWalkKeys();
#include "body_gestures.h"
std::atomic<bool> g_vrActive{ false };
int g_eyeFrameOffset = 0;

static HMODULE g_module = nullptr;
static Cam  g_vrCam = 0;
static bool g_enabled = false;
static bool g_camRendering = false;
static int  g_eye = 0;            // 0 = sol, 1 = sag
static Config g_cfg;
static bool g_aiming = false;
static Vec3 g_aimBaseRot{};       // nisan alirken goruntu bu yone sabitlenir

static const float D2R = 3.14159265f / 180.0f;

static void StartCam() {
    if (g_camRendering) return;
    if (!g_vrCam) {
        g_vrCam = N::CREATE_CAM("DEFAULT_SCRIPTED_CAMERA", true);
        N::SET_CAM_FOV(g_vrCam, g_cfg.fov);
    }
    N::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
    g_camRendering = true;
}

static void StopCam() {
    if (!g_camRendering) return;
    N::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
    g_camRendering = false;
}

static void EnableVR() {
    g_enabled = true;
    g_vrActive = true;
    Log("VR acildi.");
}

static void DisableVR() {
    StopCam();
    if (g_vrCam) { N::DESTROY_CAM(g_vrCam, false); g_vrCam = 0; }
    g_enabled = false;
    g_vrActive = false;
    vr::SetCinemaMode(false);
    Log("VR kapatildi.");
}

// Ara sahne, menu, kararma, oyuncu kontrolu yok -> sinema modu
static bool ShouldUseCinema() {
    return N::IS_PAUSE_MENU_ACTIVE() || N::IS_SCREEN_FADED_OUT() ||
           N::IS_CINEMATIC_CAM_RENDERING() || !N::IS_PLAYER_CONTROL_ON(N::PLAYER_ID());
}

static Vec3 Add(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }

// Takip alanindaki bir konumu (oyun eksenleri) dunyaya cevir: govde yonune gore dondur
static Vec3 TrackToWorld(const HeadPose& p, const HeadPose& head, Vec3 eyeWorld, float bodyYawDeg) {
    float dx = (p.x - head.x) * g_cfg.worldScale;
    float dy = (p.y - head.y) * g_cfg.worldScale;
    float dz = (p.z - head.z) * g_cfg.worldScale;
    float y = bodyYawDeg * D2R;
    return { eyeWorld.x + dx * cosf(y) - dy * sinf(y),
             eyeWorld.y + dx * sinf(y) + dy * cosf(y),
             eyeWorld.z + dz };
}

static void UpdateAiming(const Controllers& c, const Vec3& baseRot) {
    static Hash hAim = N::GET_HASH_KEY("INPUT_AIM");
    static Hash hAttack = N::GET_HASH_KEY("INPUT_ATTACK");

    // Xbox duzeni: LT = nisan, RT = ates (nisan almadan RT de ates eder)
    bool wantAim = c.triggerL > 0.5f;
    if (c.trigger > 0.7f) N::SET_CONTROL_VALUE_NEXT_FRAME(0, hAttack, 1.0f);
    if (wantAim && !g_aiming) g_aimBaseRot = baseRot;   // goruntuyu sabitle
    g_aiming = wantAim;
    if (!g_aiming) return;

    N::SET_CONTROL_VALUE_NEXT_FRAME(0, hAim, 1.0f);

    // Oyunun nisani kolun gosterdigi yere: dunya yonu -> karaktere gore goreli aci
    float worldYaw = g_aimBaseRot.z + c.aim.yaw;
    float rel = worldYaw - N::GET_ENTITY_HEADING(N::PLAYER_PED_ID());
    while (rel > 180.f) rel -= 360.f;
    while (rel < -180.f) rel += 360.f;
    N::SET_GAMEPLAY_CAM_RELATIVE_HEADING(rel);
    N::SET_GAMEPLAY_CAM_RELATIVE_PITCH(c.aim.pitch);
}

static void UpdateVRCamera() {
    N::FORCE_FIRST_PERSON_CAM_THIS_FRAME();   // gozler karakterin kafasinda olsun

    Vec3 basePos = N::GET_GAMEPLAY_CAM_COORD();
    Vec3 baseRot = N::GET_GAMEPLAY_CAM_ROT(2);
    HeadPose head = GetHeadPose();
    Controllers c = vr::LatestControllers();

    // Goruntuyu ortala (sol joystick'e bas): o anki kafa yonu "ileri" olur
    static float yawOffset = 0.f;
    static bool lastRecenter = false;
    if (c.recenter && !lastRecenter) { yawOffset = head.yaw; Log("Goruntu ortalandi."); }
    lastRecenter = c.recenter;
    head.yaw -= yawOffset;
    // Takip alani -> dunya donusu. Ortalama (yawOffset) kafaya uygulaniyor; ellere de uygulanmali,
    // yoksa ortaladiktan sonra eller donuk / ayna gibi (sag-sol ters) gorunur.
    const float trackYawBase = -yawOffset;
    c.aim.yaw -= yawOffset;

    // Sag joystick: oyunun kendi kamerasini dondurur, karakter/at da o yone doner
    static Hash hLookLR = N::GET_HASH_KEY("INPUT_LOOK_LR");
    if (fabsf(c.turnX) > g_cfg.stickDeadzone)
        N::SET_CONTROL_VALUE_NEXT_FRAME(0, hLookLR, c.turnX * g_cfg.turnSpeed);

    if (c.valid) UpdateAiming(c, baseRot);
    if (g_aiming) baseRot = g_aimBaseRot;       // nisan alirken oyun kamerasi kolu izler, goruntu sabit
    else baseRot.x = 0.f;                       // dikey bakis tamamen kafadan gelsin

    if (vr::IsReady()) N::SET_CAM_FOV(g_vrCam, vr::VerticalFovDeg());

    float hy = head.yaw   * (g_cfg.invertYaw   ? -1.f : 1.f);
    float hp = head.pitch * (g_cfg.invertPitch ? -1.f : 1.f);
    float hr = g_cfg.useRoll ? head.roll * (g_cfg.invertRoll ? -1.f : 1.f) : 0.f;
    Vec3 rot = { hp, hr, baseRot.z + hy };
    float yaw = rot.z * D2R;
    Vec3 right = { cosf(yaw), sinf(yaw), 0.0f };
    float half = g_cfg.stereo ? (g_eye == 0 ? -0.5f : 0.5f) * g_cfg.ipdMeters * g_cfg.worldScale : 0.f;
    // Kamerayi kafanin biraz onune al: yoksa karakterin kendi sapkasi/kafasi goruntuye girer
    Vec3 fwd = { -sinf(yaw), cosf(yaw), 0.0f };
    float fo = g_cfg.headForward;
    Vec3 eye = { basePos.x + right.x * half + fwd.x * fo, basePos.y + right.y * half + fwd.y * fo, basePos.z + g_cfg.headUp };

    N::SET_CAM_COORD(g_vrCam, eye.x, eye.y, eye.z);
    N::SET_CAM_ROT(g_vrCam, rot.x, rot.y, rot.z, 2);

    // Karakterin elleri = senin ellerin (kol IK). Nisan alirken oyunun kendi silah animasyonu kalir.
    if (g_cfg.handIK && c.valid && !g_aiming) {
        Ped ped = N::PLAYER_PED_ID();
        N::SET_PED_CAN_ARM_IK(ped, true);
        for (int i = 0; i < 2; i++) {
            Vec3 w = TrackToWorld(c.hand[i], head, basePos, baseRot.z + trackYawBase);
            N::SET_IK_TARGET(ped, i == 0 ? g_cfg.ikLeft : g_cfg.ikRight, w, 100, 200);
        }
    }

    if (g_cfg.showHands && c.valid) {
        for (int i = 0; i < 2; i++) {
            Vec3 w = TrackToWorld(c.hand[i], head, basePos, baseRot.z + trackYawBase);
            N::DRAW_MARKER(g_cfg.handMarker, w, 0.06f, 230, 200, 160, 180);
        }
        if (g_aiming) {   // nisan noktasi: elin 1.5 m ilerisi
            float ay = (baseRot.z + c.aim.yaw) * D2R, ap = c.aim.pitch * D2R;
            Vec3 h = TrackToWorld(c.hand[1], head, basePos, baseRot.z + trackYawBase);
            Vec3 tip = Add(h, { -sinf(ay) * cosf(ap) * 1.5f, cosf(ay) * cosf(ap) * 1.5f, sinf(ap) * 1.5f });
            N::DRAW_MARKER(g_cfg.handMarker, tip, 0.03f, 255, 60, 60, 200);
        }
    }

    SetRenderedEye(g_eye);
    if (g_cfg.stereo) g_eye ^= 1;
}

// ---------------------------------------------------------------------------------------------
// YENI KAMERA (CamMode=1): ayri bir kamera kurmak yerine oyunun KENDI birinci sahis kamerasini
// kafayla dondururuz. Faydalari:
//  - Oyun kendi FP kamerasinda karakterin kafasini/sapkasini gizler -> kafa gorunmez.
//  - Kamera oyunun kendi yumusatmasiyla hareket eder -> titreme olmaz.
//  - Karakter her zaman baktigin yone yurur (W = bakis yonu).
// Saga/sola donme: sag joystick karakterin govdesini dondurur (yumusak donus).
// ---------------------------------------------------------------------------------------------
static void UpdateVRCameraNative() {
    N::FORCE_FIRST_PERSON_CAM_THIS_FRAME();
    Ped ped = N::PLAYER_PED_ID();
    bool onHorse = N::IS_PED_ON_MOUNT(ped);
    HeadPose head = GetHeadPose();
    Controllers c = vr::LatestControllers();

    static float yawOffset = 0.f;
    static bool lastRecenter = false;
    if (c.recenter && !lastRecenter) { yawOffset = head.yaw; Log("Goruntu ortalandi."); }
    lastRecenter = c.recenter;
    head.yaw -= yawOffset;
    c.aim.yaw -= yawOffset;

    // Yumusak donus (yaya): govdeyi dondur. Atta at kendi joystick'iyle doner.
    static DWORD last = GetTickCount();
    DWORD now = GetTickCount();
    float dt = (now - last) / 1000.f; last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (!onHorse && fabsf(c.turnX) > g_cfg.stickDeadzone) {
        float h = N::GET_ENTITY_HEADING(ped) - c.turnX * g_cfg.turnSpeed * 150.f * dt;   // derece/sn
        N::SET_ENTITY_HEADING(ped, h);
    }

    float bodyYaw = N::GET_ENTITY_HEADING(ped);
    float hy = head.yaw   * (g_cfg.invertYaw   ? -1.f : 1.f);
    float hp = head.pitch * (g_cfg.invertPitch ? -1.f : 1.f);

    // Nisan: LT basiliyken oyunun nisani sag kolun gosterdigi yere
    static Hash hAim = N::GET_HASH_KEY("INPUT_AIM"), hAttack = N::GET_HASH_KEY("INPUT_ATTACK");
    g_aiming = c.valid && c.triggerL > 0.5f;
    if (c.valid && c.trigger > 0.7f) N::SET_CONTROL_VALUE_NEXT_FRAME(0, hAttack, 1.0f);
    if (g_aiming) {
        N::SET_CONTROL_VALUE_NEXT_FRAME(0, hAim, 1.0f);
        hy = c.aim.yaw; hp = c.aim.pitch;
    }

    // Oyun kamerasi: karaktere gore goreli aci = kafa (veya nisan) acisi
    float rel = hy;
    while (rel > 180.f) rel -= 360.f;
    while (rel < -180.f) rel += 360.f;
    N::SET_GAMEPLAY_CAM_RELATIVE_HEADING(rel);
    N::SET_GAMEPLAY_CAM_RELATIVE_PITCH(hp);

    // Eller: takip alani -> dunya donusu = govde yonu (kafa acisi zaten govdeye gore)
    Vec3 basePos = N::GET_GAMEPLAY_CAM_COORD();
    HeadPose headNoYaw = head;
    if (g_cfg.handIK && c.valid && !g_aiming) {
        N::SET_PED_CAN_ARM_IK(ped, true);
        for (int i = 0; i < 2; i++) {
            Vec3 w = TrackToWorld(c.hand[i], headNoYaw, basePos, bodyYaw - yawOffset);
            N::SET_IK_TARGET(ped, i == 0 ? g_cfg.ikLeft : g_cfg.ikRight, w, 100, 200);
        }
    }
    SetRenderedEye(0);
}

static void ScriptMain() {
    g_cfg = LoadConfig("RDR2-VR.ini");
    g_eyeFrameOffset = g_cfg.eyeFrameOffset;
    InitPoseSource(g_cfg);
    Log("RDR2-VR yuklendi.");
    // Kancalar DllMain yerine burada kurulur (DllMain icinde D3D cihazi olusturmak kilitlenme yapar)
    vr::SetRuntime(g_cfg.xrRuntime);
    vr::SetStereo(g_cfg.stereo);
    vr::SetPoseDelay(g_cfg.eyeFrameOffset);
    Log("Ayarlar: Stereo=%d UseRoll=%d Invert(Y/P/R)=%d/%d/%d PoseDelay=%d", g_cfg.stereo, g_cfg.useRoll,
        g_cfg.invertYaw, g_cfg.invertPitch, g_cfg.invertRoll, g_cfg.eyeFrameOffset);
    Log("OpenXR calisma zamani: %s", g_cfg.xrRuntime);
    if (g_cfg.useOpenXR) InstallD3D12Hooks();
    if (g_cfg.useKinect) kinect::Start();
    while (true) {
        if (GetAsyncKeyState(g_cfg.toggleKey) & 1) {
            g_enabled ? DisableVR() : EnableVR();
            ReleaseWalkKeys();
        }
        if (g_enabled) {
            bool cinemaNow = ShouldUseCinema();
            vr::SetCinemaMode(cinemaNow);
            if (cinemaNow) {
                StopCam();          // oyunun kendi ara sahne kamerasi aynen gosterilsin
                g_aiming = false;
                ReleaseWalkKeys();
                if (g_cfg.xboxLayout) UpdateMenuControls(g_cfg);   // menude A/B/joystick
            } else {
                if (g_cfg.hideHud) N::HIDE_HUD_AND_RADAR_THIS_FRAME();
                if (g_cfg.camMode == 1) { StopCam(); UpdateVRCameraNative(); }
                else { StartCam(); UpdateVRCamera(); }
                UpdateRidingControls(g_cfg);
            }
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE hInstance, DWORD reason, LPVOID) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = hInstance;
        if (!sh::Load()) {
            Log("HATA: ScriptHookRDR2.dll bulunamadi ya da fonksiyonlari okunamadi. ScriptHookRDR2'yi oyun klasorune kur.");
            return TRUE;
        }
        sh::api().scriptRegister(hInstance, ScriptMain);
        break;
    case DLL_PROCESS_DETACH:
        RemoveD3D12Hooks();
        ShutdownPoseSource();
        if (sh::api().scriptUnregister) sh::api().scriptUnregister(hInstance);
        break;
    }
    return TRUE;
}

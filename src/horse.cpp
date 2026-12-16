// Quest kollari -> Xbox kolu duzeni (oyunun kendi tus semasi)
//   Sol joystick  : yuru / at sur          Sag joystick : don
//   A : kos (atta: hizlan)                  B : yumruk / sarjor degistir
//   X : zipla (atta: atla)                  Y : bin / in / etkilesim
//   LT: nisan al   RT: ates et              LB: silah carki   RB: siper
//   Sol joystick bas: egil                  Menu tusu: duraklat
//   Iki joystick'e birlikte bas: goruntuyu ortala
// Ek: atta elini hizla asagi indirmek (dizgin) de atÄ± hizlandirir.
// Kontrol adlari hash'e oyun icinde cevrilir (GET_HASH_KEY); oyunda olmayan ad hicbir sey yapmaz.

#include <windows.h>
#include <cmath>
#include "natives.h"
#include "config.h"
#include "vr_runtime.h"
#include "log.h"
#include "body_gestures.h"

static Hash H(const char* s) { return N::GET_HASH_KEY(s); }

// Yaya yurume icin yedek: joystick'i klavyenin W/A/S/D tuslarina cevir (SendInput, tarama kodu).
// SET_CONTROL_VALUE_NEXT_FRAME yayayken karakteri yurutmuyor (oyunda goruldu); klavye her zaman calisir.
static void Key(WORD scan, bool down) {
    INPUT in{}; in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    SendInput(1, &in, sizeof(in));
}
struct VKey { WORD scan; bool held = false; void Set(bool on) { if (on != held) { Key(scan, on); held = on; } } };
static VKey kW{ 0x11 }, kA{ 0x1E }, kS{ 0x1F }, kD{ 0x20 }, kShift{ 0x2A };
void ReleaseWalkKeys() { kW.Set(false); kA.Set(false); kS.Set(false); kD.Set(false); kShift.Set(false); }
static void WalkWithKeys(float stickX, float stickY, bool run) {
    const float t = 0.35f;
    kW.Set(stickY > t); kS.Set(stickY < -t);
    kD.Set(stickX > t); kA.Set(stickX < -t);
    kShift.Set(run && (fabsf(stickX) > t || fabsf(stickY) > t));
}
static void Press(Hash h, bool on) { if (on) N::SET_CONTROL_VALUE_NEXT_FRAME(0, h, 1.0f); }

// Menuler / ara sahneler (sinema modu) icin: A = sec, B = geri, joystick = gez
void UpdateMenuControls(const Config& cfg) {
    static Hash acc = H("INPUT_FRONTEND_ACCEPT"), cancel = H("INPUT_FRONTEND_CANCEL");
    static Hash up = H("INPUT_FRONTEND_UP"), down = H("INPUT_FRONTEND_DOWN");
    static Hash left = H("INPUT_FRONTEND_LEFT"), right = H("INPUT_FRONTEND_RIGHT");
    static Hash pause = H("INPUT_FRONTEND_PAUSE"), skip = H("INPUT_SKIP_CUTSCENE");
    static Hash lb = H("INPUT_FRONTEND_LB"), rb = H("INPUT_FRONTEND_RB");
    static Hash x = H("INPUT_FRONTEND_X"), y = H("INPUT_FRONTEND_Y");
    Controllers c = vr::LatestControllers();
    if (!c.valid) return;
    Press(acc, c.a); Press(cancel, c.b); Press(x, c.x); Press(y, c.y);
    Press(pause, c.menu);
    Press(lb, c.gripL > 0.5f); Press(rb, c.grip > 0.5f);
    // Joystick'i yon tusu gibi kullan (tekrarli basma)
    static DWORD next = 0;
    DWORD now = GetTickCount();
    float sx = c.stickX, sy = c.stickY;
    if ((fabsf(sx) > 0.6f || fabsf(sy) > 0.6f)) {
        if (now >= next) {
            if (sy > 0.6f) Press(up, true); else if (sy < -0.6f) Press(down, true);
            if (sx > 0.6f) Press(right, true); else if (sx < -0.6f) Press(left, true);
            next = now + 180;
        }
    } else next = 0;
    (void)cfg; (void)skip;
}

void UpdateRidingControls(const Config& cfg) {
    static Hash hSprint  = H("INPUT_HORSE_SPRINT");
    static Hash hHorseLR = H("INPUT_HORSE_MOVE_LR");
    static Hash hHorseUD = H("INPUT_HORSE_MOVE_UD");
    static Hash hMoveLR  = H("INPUT_MOVE_LR");
    static Hash hMoveUD  = H("INPUT_MOVE_UD");
    // Yayan
    static Hash run = H("INPUT_SPRINT"), jump = H("INPUT_JUMP"), enter = H("INPUT_ENTER");
    static Hash melee = H("INPUT_MELEE_ATTACK"), reload = H("INPUT_RELOAD"), cover = H("INPUT_COVER");
    static Hash duck = H("INPUT_DUCK"), wheel = H("INPUT_OPEN_WHEEL_MENU"), pause = H("INPUT_FRONTEND_PAUSE");
    static Hash interact = H("INPUT_INTERACT_LOCKON");
    // Etkilesim istemleri (ekranda "A/X/Y/B basili tut" yazanlar)
    static Hash cA = H("INPUT_CONTEXT_A"), cB = H("INPUT_CONTEXT_B"), cX = H("INPUT_CONTEXT_X"), cY = H("INPUT_CONTEXT_Y");
    static Hash cLT = H("INPUT_CONTEXT_LT"), cRT = H("INPUT_CONTEXT_RT");
    // At
    static Hash hJump = H("INPUT_HORSE_JUMP"), hExit = H("INPUT_HORSE_EXIT"), hStop = H("INPUT_HORSE_STOP");
    static Hash hAim = H("INPUT_HORSE_AIM"), hAttack = H("INPUT_HORSE_ATTACK");

    static int  sprintFramesLeft = 0;
    static DWORD lastWhip = 0;
    static bool armed = true;

    Controllers c = vr::LatestControllers();
    if (!c.valid) { ReleaseWalkKeys(); return; }

    bool onHorse = N::IS_PED_ON_MOUNT(N::PLAYER_PED_ID());

    // Joystick: olu bolge (kol tam ortada degilse karakter kendi kendine yurumesin)
    auto dz = [&](float v) { return fabsf(v) < cfg.stickDeadzone ? 0.f : v; };
    float lr = dz(c.stickX);
    float ud = dz(c.stickY) * (cfg.invertForward ? 1.f : -1.f);  // RDR2'de ileri = negatif

    // Her iki durumda ortak: etkilesim istemleri, menu
    Press(cA, c.a); Press(cB, c.b); Press(cX, c.x); Press(cY, c.y);
    Press(cLT, c.triggerL > 0.5f); Press(cRT, c.trigger > 0.5f);
    Press(pause, c.menu);
    Press(wheel, c.gripL > 0.5f);

    if (onHorse) {
        ReleaseWalkKeys();
        // Atta yurume eksenlerini de gonder: bazi durumlarda (inis/binis animasyonu) oyun bunlari okur
        if (lr != 0.f) { N::SET_CONTROL_VALUE_NEXT_FRAME(0, hHorseLR, lr); N::SET_CONTROL_VALUE_NEXT_FRAME(0, hMoveLR, lr); }
        if (ud != 0.f) { N::SET_CONTROL_VALUE_NEXT_FRAME(0, hHorseUD, ud); N::SET_CONTROL_VALUE_NEXT_FRAME(0, hMoveUD, ud); }
        // Kinect: one egil -> at ileri + hizlan, arkaya yaslan -> dur
        if (cfg.useKinect) {
            BodyGestures b = kinect::Latest();
            static DWORD nextKick = 0;
            DWORD tnow = GetTickCount();
            if (b.tracked && b.lean > cfg.kinectLeanFwd) {
                if (ud == 0.f) N::SET_CONTROL_VALUE_NEXT_FRAME(0, hHorseUD, -1.f);
                if (tnow >= nextKick) { sprintFramesLeft = 4; nextKick = tnow + 450; }
            } else if (b.tracked && b.lean < cfg.kinectLeanBack) {
                Press(hStop, true);
            }
        }
        Press(hSprint, c.a);
        Press(hJump, c.x);
        Press(hExit, c.y);
        Press(hStop, c.b);
        Press(hAim, c.triggerL > 0.5f);
        Press(hAttack, c.trigger > 0.7f);

        // Dizgin vurusu: herhangi bir el esik hizindan hizli asagi inerse
        float downV = fminf(c.leftVelY, c.rightVelY);
        DWORD now = GetTickCount();
        if (armed && downV < -cfg.whipSpeed && now - lastWhip > (DWORD)cfg.whipCooldownMs) {
            lastWhip = now;
            armed = false;
            sprintFramesLeft = 4;
        }
        if (downV > -cfg.whipSpeed * 0.4f) armed = true;
        if (sprintFramesLeft > 0) { Press(hSprint, true); sprintFramesLeft--; }
    } else {
        sprintFramesLeft = 0;
        // YENI YURUME: yayayken sadece klavye (W/A/S/D + Shift) kullanilir; oyunun kendi yurume
        // sistemi calisir, karakter kameranin (= kafanin) baktigi yone yurur. Eski eksen enjeksiyonu
        // klavyeyle cakisip takilmalara yol aciyordu, kaldirildi.
        // Kinect: yerinde yuru/kos -> ileri (joystick bos ise), comel -> egil
        float sx = c.stickX, sy = c.stickY; bool runKey = c.a;
        if (cfg.useKinect) {
            BodyGestures b = kinect::Latest();
            if (b.tracked && fabsf(sx) < 0.35f && fabsf(sy) < 0.35f && b.walking) { sy = 1.f; runKey = runKey || b.running; }
            static bool lastCrouch = false;
            if (b.tracked && b.crouched != lastCrouch) { Press(duck, true); lastCrouch = b.crouched; }
        }
        if (cfg.walkWithKeys) WalkWithKeys(sx, sy, runKey);
        else {
            if (lr != 0.f) N::SET_CONTROL_VALUE_NEXT_FRAME(0, hMoveLR, lr);
            if (ud != 0.f) N::SET_CONTROL_VALUE_NEXT_FRAME(0, hMoveUD, ud);
            Press(run, c.a);
        }
        Press(jump, c.x);
        Press(enter, c.y);
        Press(melee, c.b); Press(reload, c.b);
        Press(cover, c.grip > 0.5f);
        Press(duck, c.stickClickL && !c.stickClickR);
        Press(interact, c.triggerL > 0.5f && c.trigger < 0.2f && false);
    }
}

#pragma once
#include <windows.h>
#include <string>

struct Config {
    float fov        = 100.0f;   // gozluge gore ayarlanacak
    float ipdMeters  = 0.064f;   // goz arasi mesafe
    float worldScale = 1.0f;
    bool  hideHud    = true;
    int   toggleKey  = VK_F8;
    bool  useOpenXR  = true;     // false: fare ile test modu (gozluksuz)
    int   eyeFrameOffset = 1;    // gozler ters gorunurse 0/1/2 dene
    float whipSpeed      = 1.5f; // dizgin vurusu icin el hizi (m/s)
    int   whipCooldownMs = 250;  // iki vurus arasi en az sure
    float stickDeadzone  = 0.15f;
    bool  invertForward  = false;
    bool  stereo         = true;  // false: iki goze ayni goruntu (3D yok, ama titremez)
    bool  useRoll        = false; // kafayi yana yatirma kameraya yansisin mi
    bool  invertYaw = false, invertPitch = false, invertRoll = false;
    float turnSpeed      = 0.6f;  // sag joystick donme hizi (0..1)
    char  xrRuntime[16]  = "auto";   // auto | oculus | steamvr
    bool  handIK         = true;  // karakterin elleri kollari izlesin
    int   ikLeft = 3, ikRight = 4; // oyunda dogrulandi: 3 = sol kol, 4 = sag kol
    float headForward    = 0.15f; // kamera kafanin kac m onunde (sapka/kafa gorunmesin)
    float headUp         = 0.0f;
    bool  useKinect      = true;  // Kinect v2 varsa: yerinde yuru, comel, atta egil
    float kinectLeanFwd  = 0.10f; // bu kadar one egilince at hizlanir (metre)
    float kinectLeanBack = -0.07f;// bu kadar arkaya yaslaninca at durur
    int   camMode        = 1;     // 1 = oyunun kendi FP kamerasi (titremez, kafa gorunmez), 0 = eski
    bool  walkWithKeys   = true;  // yayan yururken joystick -> W/A/S/D
    bool  xboxLayout     = true;  // menude A/B/joystick ile gezinme
    bool  showHands      = true;
    unsigned handMarker  = 0x50638AB9;   // isaret sekli (oyunda yanlis gorunurse ini'den degistir)
};

inline Config LoadConfig(const char* file) {
    Config c;
    // Ayar dosyasi modun (.asi) yaninda aranir; oyunun calisma klasoru farkli olabilir
    // (oyunda gercek testte bulundu: ini okunmuyordu).
    char path[MAX_PATH];
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&LoadConfig, &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    if (char* s = strrchr(path, '\\')) strcpy_s(s + 1, MAX_PATH - (s + 1 - path), file);
    else GetFullPathNameA(file, MAX_PATH, path, nullptr);
    char buf[32];
    auto f = [&](const char* k, float def) {
        GetPrivateProfileStringA("VR", k, std::to_string(def).c_str(), buf, 32, path);
        return (float)atof(buf);
    };
    c.fov        = f("FOV", c.fov);
    c.ipdMeters  = f("IPD", c.ipdMeters);
    c.worldScale = f("WorldScale", c.worldScale);
    c.hideHud    = GetPrivateProfileIntA("VR", "HideHUD", 1, path) != 0;
    c.toggleKey  = GetPrivateProfileIntA("VR", "ToggleKey", VK_F8, path);
    c.useOpenXR  = GetPrivateProfileIntA("VR", "UseOpenXR", 1, path) != 0;
    c.eyeFrameOffset = GetPrivateProfileIntA("VR", "EyeFrameOffset", 1, path);
    c.whipSpeed      = f("WhipSpeed", c.whipSpeed);
    c.whipCooldownMs = GetPrivateProfileIntA("VR", "WhipCooldownMs", 250, path);
    c.stickDeadzone  = f("StickDeadzone", c.stickDeadzone);
    c.invertForward  = GetPrivateProfileIntA("VR", "InvertForward", 0, path) != 0;
    c.turnSpeed      = f("TurnSpeed", c.turnSpeed);
    c.stereo         = GetPrivateProfileIntA("VR", "Stereo", 1, path) != 0;
    c.useRoll        = GetPrivateProfileIntA("VR", "UseRoll", 0, path) != 0;
    c.invertYaw      = GetPrivateProfileIntA("VR", "InvertYaw", 0, path) != 0;
    c.invertPitch    = GetPrivateProfileIntA("VR", "InvertPitch", 0, path) != 0;
    c.invertRoll     = GetPrivateProfileIntA("VR", "InvertRoll", 0, path) != 0;
    GetPrivateProfileStringA("VR", "XRRuntime", "auto", c.xrRuntime, sizeof(c.xrRuntime), path);
    c.handIK         = GetPrivateProfileIntA("VR", "HandIK", 1, path) != 0;
    c.ikLeft         = GetPrivateProfileIntA("VR", "IKLeft", 3, path);
    c.ikRight        = GetPrivateProfileIntA("VR", "IKRight", 4, path);
    c.headForward    = f("HeadForward", c.headForward);
    c.headUp         = f("HeadUp", c.headUp);
    c.useKinect      = GetPrivateProfileIntA("VR", "UseKinect", 1, path) != 0;
    c.kinectLeanFwd  = f("KinectLeanForward", c.kinectLeanFwd);
    c.kinectLeanBack = f("KinectLeanBack", c.kinectLeanBack);
    c.camMode        = GetPrivateProfileIntA("VR", "CamMode", 1, path);
    if (c.camMode == 1) c.stereo = false;   // oyun kamerasi tek goruntu verir
    c.walkWithKeys   = GetPrivateProfileIntA("VR", "WalkWithKeys", 1, path) != 0;
    c.xboxLayout     = GetPrivateProfileIntA("VR", "XboxMenu", 1, path) != 0;
    c.showHands      = GetPrivateProfileIntA("VR", "ShowHands", 1, path) != 0;
    GetPrivateProfileStringA("VR", "HandMarker", "0x50638AB9", buf, 32, path);
    c.handMarker     = (unsigned)strtoul(buf, nullptr, 0);
    return c;
}

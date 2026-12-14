#pragma once
#include <d3d12.h>
#include "pose_source.h"

// OpenXR + D3D12 tarafi. Present kancasindan cagrilir.
struct Controllers {
    bool  valid = false;
    float stickX = 0, stickY = 0;   // sol kol joystick (-1..1)
    float leftVelY = 0, rightVelY = 0;   // el dikey hizi m/s (asagi = negatif)
    float trigger = 0, grip = 0;         // sag kol tetik / kavrama (0..1)
    float triggerL = 0, gripL = 0;       // sol kol tetik / kavrama
    float turnX = 0, turnY = 0;          // sag joystick
    bool  a = false, b = false, x = false, y = false, menu = false;
    bool  stickClickL = false, stickClickR = false;
    bool  recenter = false;              // iki joystick'e birlikte basma
    HeadPose hand[2];                    // sol/sag el pozu (oyun eksenleri, takip alanina gore)
    HeadPose aim;                        // sag elin nisan yonu (aim pozu)
};

namespace vr {
    Controllers LatestControllers();
    bool  IsReady();
    // Oyunun cihazi/kuyrugu ilk kez yakalandiginda (Present thread'i)
    bool  Init(ID3D12Device* dev, ID3D12CommandQueue* queue, UINT w, UINT h, DXGI_FORMAT fmt);
    // Her Present'te: oyunun bu karede cizdigi goruntuyu ilgili goze gonderir
    void  SubmitEye(ID3D12Resource* backbuffer, int eye);
    // Sinema modu: menu ve ara sahnelerde ayni goruntu, onunde sabit dev bir ekran olarak gosterilir
    void  SetCinemaMode(bool on);
    bool  CinemaMode();
    void  SetStereo(bool on);          // false: iki goze ayni goruntu (3D yok, titreme yok)
    void  SetPoseDelay(int presents);  // gozluge gonderilen poz kac kare geriden alinsin
    // Script thread'i icin son kafa pozu + gozluk FOV'u
    HeadPose LatestPose();
    float VerticalFovDeg();
    void  Shutdown();
    void  SetRuntime(const char* which);   // "auto" | "oculus" | "steamvr"
}

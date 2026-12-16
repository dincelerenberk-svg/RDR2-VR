#pragma once
// Kinect v2 dogrudan okuma (Amethyst / kalibrasyon gerekmez).
// Vucudun KENDI icindeki degisimlere bakar: yerinde yurume, comelme, one/arkaya egilme.
// Kinect yoksa ya da SDK kurulu degilse sessizce kapali kalir; mod normal calisir.

struct BodyGestures {
    bool  tracked = false;     // Kinect seni goruyor mu
    bool  walking = false;     // yerinde yuruyorsun
    bool  running = false;     // yerinde kosuyorsun (hizli adim)
    bool  crouched = false;    // comeldin
    float lean = 0.f;          // + one egik, - arkaya yaslanmis (metre)
    float stepsPerSec = 0.f;
};

namespace kinect {
    bool Start();              // arka planda okumaya baslar (Kinect yoksa false)
    void Stop();
    BodyGestures Latest();
}

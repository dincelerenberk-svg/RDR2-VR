// Kinect v2 hareket algilama. Kinect20.dll calisma aninda yuklenir: Kinect olmayan
// bilgisayarlarda mod yine acilir.
#include <windows.h>
#include "body_gestures.h"
#if __has_include(<Kinect.h>)
#include <Kinect.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <cmath>
#include "body_gestures.h"
#include "log.h"

namespace {
using GetSensorFn = HRESULT(WINAPI*)(IKinectSensor**);

std::atomic<bool> run{ false };
std::thread worker;
std::mutex mx;
BodyGestures latest;

template <class T> void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

void Loop(GetSensorFn getSensor) {
    IKinectSensor* sensor = nullptr;
    IBodyFrameSource* src = nullptr;
    IBodyFrameReader* reader = nullptr;
    if (FAILED(getSensor(&sensor)) || !sensor || FAILED(sensor->Open()) ||
        FAILED(sensor->get_BodyFrameSource(&src)) || FAILED(src->OpenReader(&reader))) {
        Log("Kinect: acilamadi (bagli degil olabilir).");
        SafeRelease(src); SafeRelease(sensor); run = false; return;
    }
    Log("Kinect: okunuyor.");

    // Durum
    float standHead = 0.f;            // ayakta bas yuksekligi (yavas ogrenilir)
    float lastDiff = 0.f; int lastSign = 0;
    DWORD stepTimes[6]{}; int stepIdx = 0;
    bool crouched = false;
    bool wasTracked = false;

    while (run) {
        IBodyFrame* frame = nullptr;
        if (FAILED(reader->AcquireLatestFrame(&frame)) || !frame) { Sleep(10); continue; }
        IBody* bodies[BODY_COUNT]{};
        BodyGestures g;
        if (SUCCEEDED(frame->GetAndRefreshBodyData(BODY_COUNT, bodies))) {
            // Kinect'e en yakin takip edilen kisi
            int best = -1; float bestZ = 99.f; Joint js[JointType_Count];
            for (int i = 0; i < BODY_COUNT; i++) {
                BOOLEAN t = FALSE;
                if (!bodies[i] || FAILED(bodies[i]->get_IsTracked(&t)) || !t) continue;
                Joint j[JointType_Count];
                if (FAILED(bodies[i]->GetJoints(JointType_Count, j))) continue;
                if (j[JointType_SpineBase].Position.Z < bestZ) { bestZ = j[JointType_SpineBase].Position.Z; best = i; memcpy(js, j, sizeof(js)); }
            }
            if (best >= 0) {
                g.tracked = true;
                DWORD now = GetTickCount();
                float head = js[JointType_Head].Position.Y;
                float base = js[JointType_SpineBase].Position.Y;
                float h = head - base;      // govde boyu: Kinect yuksekliginden bagimsiz

                // Ayakta boy: en yuksek degere hizli, asagi yavas uyar
                if (!wasTracked || h > standHead) standHead = h;
                else standHead += (h - standHead) * 0.0005f;
                // Comelme: bas, kalca hizasina gore belirgin dustu -> (dizler bukulunce kalca da iner,
                // bu yuzden ayak bilegine gore bas yuksekligi kullanilir)
                float ank = (js[JointType_AnkleLeft].Position.Y + js[JointType_AnkleRight].Position.Y) * 0.5f;
                static float standFull = 0.f;
                float full = head - ank;
                if (!wasTracked || full > standFull) standFull = full;
                else standFull += (full - standFull) * 0.0005f;
                if (!crouched && full < standFull - 0.30f) crouched = true;
                else if (crouched && full > standFull - 0.18f) crouched = false;
                g.crouched = crouched;

                // Yerinde yurume: iki dizin yukseklik farki isaret degistirdikce bir adim
                float diff = js[JointType_KneeLeft].Position.Y - js[JointType_KneeRight].Position.Y;
                int sign = diff > 0.05f ? 1 : (diff < -0.05f ? -1 : 0);
                if (sign != 0 && sign != lastSign) {
                    if (lastSign != 0) { stepTimes[stepIdx++ % 6] = now; }
                    lastSign = sign;
                }
                lastDiff = diff;
                int recent = 0; DWORD oldest = now;
                for (DWORD t : stepTimes) if (t && now - t < 1500) { recent++; if (t < oldest) oldest = t; }
                float span = (now - oldest) / 1000.f;
                g.stepsPerSec = (recent >= 2 && span > 0.05f) ? recent / fmaxf(span, 0.5f) : 0.f;
                DWORD lastStep = stepTimes[(stepIdx + 5) % 6];
                g.walking = recent >= 2 && now - lastStep < 700;
                g.running = g.walking && g.stepsPerSec > 2.6f;

                // One egilme: omuz, kalcadan Kinect'e (Z) daha yakinsa one egiksin
                // Herkesin dik durusu farkli (Kinect acisi da etkiler): normal durus yavasca ogrenilir,
                // egilme bu normale gore olculur. Ilk saniyelerde hizli ogrenir.
                float rawLean = js[JointType_SpineBase].Position.Z - js[JointType_SpineShoulder].Position.Z;
                static float neutral = 0.f; static int seen = 0;
                if (!wasTracked) seen = 0;
                float k = seen < 60 ? 0.1f : 0.002f;   // ~1 sn hizli, sonra cok yavas
                if (seen < 60 || fabsf(rawLean - neutral) < 0.05f) neutral += (rawLean - neutral) * k;
                seen++;
                g.lean = seen < 60 ? 0.f : rawLean - neutral;
                (void)standHead;
            }
            wasTracked = g.tracked;
            for (auto*& b : bodies) SafeRelease(b);
        }
        SafeRelease(frame);
        { std::lock_guard<std::mutex> lk(mx); latest = g; }
        Sleep(15);
    }
    SafeRelease(reader); SafeRelease(src);
    if (sensor) sensor->Close();
    SafeRelease(sensor);
}
} // namespace

namespace kinect {
bool Start() {
    if (run) return true;
    HMODULE dll = LoadLibraryA("Kinect20.dll");
    if (!dll) { Log("Kinect: Kinect20.dll yok (SDK/runtime kurulu degil), Kinect kapali."); return false; }
    auto fn = (GetSensorFn)GetProcAddress(dll, "GetDefaultKinectSensor");
    if (!fn) { Log("Kinect: GetDefaultKinectSensor bulunamadi."); return false; }
    run = true;
    worker = std::thread(Loop, fn);
    return true;
}
void Stop() {
    run = false;
    if (worker.joinable()) worker.join();
}
BodyGestures Latest() { std::lock_guard<std::mutex> lk(mx); return latest; }
}
#else
// Kinect SDK yok: bos uygulama
namespace kinect { bool Start() { return false; } void Stop() {} BodyGestures Latest() { return {}; } }
#endif

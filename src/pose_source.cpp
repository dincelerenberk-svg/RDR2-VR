#include "pose_source.h"
#include "vr_runtime.h"
#include <atomic>
#include <cmath>

std::atomic<int> g_renderedEye{ 0 };
static Config g_cfg;
static HeadPose g_mouse;

void InitPoseSource(const Config& cfg) { g_cfg = cfg; }

static HeadPose MouseFallback() {
    // Gozluksuz test: orta fare tusu basiliyken fare = kafa
    static POINT last{};
    POINT p; GetCursorPos(&p);
    if (GetAsyncKeyState(VK_MBUTTON) & 0x8000) {
        g_mouse.yaw   -= (p.x - last.x) * 0.15f;
        g_mouse.pitch -= (p.y - last.y) * 0.15f;
        g_mouse.pitch  = fmaxf(-80.f, fminf(80.f, g_mouse.pitch));
    }
    last = p;
    return g_mouse;
}

HeadPose GetHeadPose() {
    if (g_cfg.useOpenXR && vr::IsReady()) return vr::LatestPose();
    return MouseFallback();
}

void SetRenderedEye(int eye) { g_renderedEye = eye; }
void ShutdownPoseSource() {}

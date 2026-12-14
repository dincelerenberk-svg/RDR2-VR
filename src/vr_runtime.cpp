// OpenXR (D3D12) calisma zamani.
// Alternatif goz akisi:
//   goz 0 karesi: xrWaitFrame + xrBeginFrame + xrLocateViews, sol goruntuyu kopyala
//   goz 1 karesi: sag goruntuyu kopyala, xrEndFrame (iki gozlu projeksiyon katmani)
// Oyun simetrik bir kamera ile cizdigi icin gozluge de ayni simetrik FOV bildirilir;
// boylece goruntu bozulmaz (asimetrik lens frustumu kullanilmaz).

#define XR_USE_GRAPHICS_API_D3D12
#define XR_USE_PLATFORM_WIN32
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <vector>
#include <string>
#include <mutex>
#include <cmath>
#include <atomic>
#include "vr_runtime.h"
#include "log.h"

#define XRCHK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { Log("XR HATA %d: %s", (int)r_, #x); return false; } } while (0)

namespace {
XrInstance  inst = XR_NULL_HANDLE;
XrSystemId  sys = XR_NULL_SYSTEM_ID;
XrSession   sess = XR_NULL_HANDLE;
XrSpace     space = XR_NULL_HANDLE;
XrSwapchain sc[2] = {};
std::vector<XrSwapchainImageD3D12KHR> scImg[2];
XrSessionState state = XR_SESSION_STATE_UNKNOWN;
bool running = false, frameOpen = false, ready = false;
XrFrameState frameState{ XR_TYPE_FRAME_STATE };
XrView views[2]{ {XR_TYPE_VIEW}, {XR_TYPE_VIEW} };
UINT W = 0, H = 0;

ID3D12Device* dev = nullptr;
ID3D12CommandQueue* queue = nullptr;
ID3D12CommandAllocator* alloc = nullptr;
ID3D12GraphicsCommandList* cl = nullptr;
ID3D12Fence* fence = nullptr;
UINT64 fenceVal = 0;
HANDLE fenceEvt = nullptr;

std::mutex poseMx;
HeadPose pose;
Controllers ctrl;

// Kollar: sol joystick + iki elin pozu (hizini olcmek icin)
XrActionSet actSet = XR_NULL_HANDLE;
XrAction actStick = XR_NULL_HANDLE, actHand = XR_NULL_HANDLE;
XrAction actAim = XR_NULL_HANDLE, actTrigger = XR_NULL_HANDLE, actGrip = XR_NULL_HANDLE;
XrAction actTurn = XR_NULL_HANDLE, actRecenter = XR_NULL_HANDLE;
// Xbox duzeni icin ek tuslar
XrAction actTriggerL = XR_NULL_HANDLE, actGripL = XR_NULL_HANDLE;
XrAction actA = XR_NULL_HANDLE, actB = XR_NULL_HANDLE, actX = XR_NULL_HANDLE, actY = XR_NULL_HANDLE;
XrAction actMenu = XR_NULL_HANDLE, actClickR = XR_NULL_HANDLE;
XrPath handPath[2]{};
XrSpace handSpace[2]{};
XrSpace aimSpace = XR_NULL_HANDLE;
std::atomic<bool> cinema{ false };
std::atomic<bool> stereo{ true };
std::atomic<int>  poseDelay{ 1 };   // oyun kareyi kac Present gec ciziyor (EyeFrameOffset)
// Her Present'te o anki goz pozlari kaydedilir; gozluge, karenin CIZILDIGI andaki poz gonderilir.
// (Yoksa kafa hareketinde goruntu yuzer/titrer.)
XrView viewHist[8][2];
unsigned histIdx = 0;
XrPosef cinemaAnchor{ {0, 0, 0, 1}, {0, 0, 0} };
bool cinemaAnchorSet = false;

HeadPose ToGame(const XrPosef& p);
XrPath P(const char* s) { XrPath p; xrStringToPath(inst, s, &p); return p; }

bool CreateActions() {
    XrActionSetCreateInfo ai{ XR_TYPE_ACTION_SET_CREATE_INFO };
    strcpy_s(ai.actionSetName, "binicilik");
    strcpy_s(ai.localizedActionSetName, "Binicilik");
    XRCHK(xrCreateActionSet(inst, &ai, &actSet));

    handPath[0] = P("/user/hand/left");
    handPath[1] = P("/user/hand/right");

    XrActionCreateInfo a{ XR_TYPE_ACTION_CREATE_INFO };
    a.actionType = XR_ACTION_TYPE_VECTOR2F_INPUT;
    strcpy_s(a.actionName, "yon");
    strcpy_s(a.localizedActionName, "Yon (joystick)");
    XRCHK(xrCreateAction(actSet, &a, &actStick));

    a.actionType = XR_ACTION_TYPE_POSE_INPUT;
    a.countSubactionPaths = 2; a.subactionPaths = handPath;
    strcpy_s(a.actionName, "el");
    strcpy_s(a.localizedActionName, "El pozu");
    XRCHK(xrCreateAction(actSet, &a, &actHand));

    a.countSubactionPaths = 0; a.subactionPaths = nullptr;
    a.actionType = XR_ACTION_TYPE_POSE_INPUT;
    strcpy_s(a.actionName, "nisan");
    strcpy_s(a.localizedActionName, "Nisan yonu");
    XRCHK(xrCreateAction(actSet, &a, &actAim));

    a.actionType = XR_ACTION_TYPE_FLOAT_INPUT;
    strcpy_s(a.actionName, "ates");
    strcpy_s(a.localizedActionName, "Ates (tetik)");
    XRCHK(xrCreateAction(actSet, &a, &actTrigger));
    strcpy_s(a.actionName, "nisan_al");
    strcpy_s(a.localizedActionName, "Nisan al (kavrama)");
    XRCHK(xrCreateAction(actSet, &a, &actGrip));

    a.actionType = XR_ACTION_TYPE_VECTOR2F_INPUT;
    strcpy_s(a.actionName, "don");
    strcpy_s(a.localizedActionName, "Don (sag joystick)");
    XRCHK(xrCreateAction(actSet, &a, &actTurn));
    auto mk = [&](XrActionType t, const char* name, XrAction* out) {
        XrActionCreateInfo ci{ XR_TYPE_ACTION_CREATE_INFO };
        ci.actionType = t;
        strcpy_s(ci.actionName, name);
        strcpy_s(ci.localizedActionName, name);
        return XR_SUCCEEDED(xrCreateAction(actSet, &ci, out));
    };
    // actRecenter = sol joystick basma (L3). Ortalama artik L3+R3 birlikte.
    if (!mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "l3", &actRecenter) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "r3", &actClickR) ||
        !mk(XR_ACTION_TYPE_FLOAT_INPUT, "lt", &actTriggerL) ||
        !mk(XR_ACTION_TYPE_FLOAT_INPUT, "lb", &actGripL) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "a", &actA) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "b", &actB) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "x", &actX) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "y", &actY) ||
        !mk(XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", &actMenu)) { Log("XR HATA: tus eylemleri"); return false; }

    // Quest (Touch): Xbox ile ayni yerlesim (A/B sag, X/Y sol, tetikler, yan tuslar, iki joystick)
    {
        XrActionSuggestedBinding b[] = {
            { actStick,   P("/user/hand/left/input/thumbstick") },
            { actTurn,    P("/user/hand/right/input/thumbstick") },
            { actHand,    P("/user/hand/left/input/grip/pose") },
            { actHand,    P("/user/hand/right/input/grip/pose") },
            { actAim,     P("/user/hand/right/input/aim/pose") },
            { actTrigger, P("/user/hand/right/input/trigger/value") },
            { actTriggerL,P("/user/hand/left/input/trigger/value") },
            { actGrip,    P("/user/hand/right/input/squeeze/value") },
            { actGripL,   P("/user/hand/left/input/squeeze/value") },
            { actRecenter,P("/user/hand/left/input/thumbstick/click") },
            { actClickR,  P("/user/hand/right/input/thumbstick/click") },
            { actA,       P("/user/hand/right/input/a/click") },
            { actB,       P("/user/hand/right/input/b/click") },
            { actX,       P("/user/hand/left/input/x/click") },
            { actY,       P("/user/hand/left/input/y/click") },
            { actMenu,    P("/user/hand/left/input/menu/click") } };
        XrInteractionProfileSuggestedBinding sb{ XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        sb.interactionProfile = P("/interaction_profiles/oculus/touch_controller");
        sb.suggestedBindings = b; sb.countSuggestedBindings = (uint32_t)(sizeof(b) / sizeof(b[0]));
        if (XR_FAILED(xrSuggestInteractionProfileBindings(inst, &sb))) Log("Kol profili atlandi: touch");
    }
    // Valve Index: sag A/B = A/B, sol A/B = X/Y, menu yok (sol B uzun... -> system yok)
    {
        XrActionSuggestedBinding b[] = {
            { actStick,   P("/user/hand/left/input/thumbstick") },
            { actTurn,    P("/user/hand/right/input/thumbstick") },
            { actHand,    P("/user/hand/left/input/grip/pose") },
            { actHand,    P("/user/hand/right/input/grip/pose") },
            { actAim,     P("/user/hand/right/input/aim/pose") },
            { actTrigger, P("/user/hand/right/input/trigger/value") },
            { actTriggerL,P("/user/hand/left/input/trigger/value") },
            { actGrip,    P("/user/hand/right/input/squeeze/value") },
            { actGripL,   P("/user/hand/left/input/squeeze/value") },
            { actRecenter,P("/user/hand/left/input/thumbstick/click") },
            { actClickR,  P("/user/hand/right/input/thumbstick/click") },
            { actA,       P("/user/hand/right/input/a/click") },
            { actB,       P("/user/hand/right/input/b/click") },
            { actX,       P("/user/hand/left/input/a/click") },
            { actY,       P("/user/hand/left/input/b/click") } };
        XrInteractionProfileSuggestedBinding sb{ XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        sb.interactionProfile = P("/interaction_profiles/valve/index_controller");
        sb.suggestedBindings = b; sb.countSuggestedBindings = (uint32_t)(sizeof(b) / sizeof(b[0]));
        if (XR_FAILED(xrSuggestInteractionProfileBindings(inst, &sb))) Log("Kol profili atlandi: index");
    }
    return true;
}

bool AttachActions() {
    for (int i = 0; i < 2; i++) {
        XrActionSpaceCreateInfo s{ XR_TYPE_ACTION_SPACE_CREATE_INFO };
        s.action = actHand; s.subactionPath = handPath[i];
        s.poseInActionSpace.orientation.w = 1.f;
        XRCHK(xrCreateActionSpace(sess, &s, &handSpace[i]));
    }
    XrActionSpaceCreateInfo s{ XR_TYPE_ACTION_SPACE_CREATE_INFO };
    s.action = actAim;
    s.poseInActionSpace.orientation.w = 1.f;
    XRCHK(xrCreateActionSpace(sess, &s, &aimSpace));
    XrSessionActionSetsAttachInfo at{ XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    at.countActionSets = 1; at.actionSets = &actSet;
    XRCHK(xrAttachSessionActionSets(sess, &at));
    return true;
}

void ReadControllers(XrTime t) {
    XrActiveActionSet as{ actSet, XR_NULL_PATH };
    XrActionsSyncInfo si{ XR_TYPE_ACTIONS_SYNC_INFO };
    si.countActiveActionSets = 1; si.activeActionSets = &as;
    if (XR_FAILED(xrSyncActions(sess, &si))) return;

    Controllers c;
    XrActionStateGetInfo gi{ XR_TYPE_ACTION_STATE_GET_INFO };
    gi.action = actStick;
    XrActionStateVector2f st{ XR_TYPE_ACTION_STATE_VECTOR2F };
    if (XR_SUCCEEDED(xrGetActionStateVector2f(sess, &gi, &st)) && st.isActive) {
        c.stickX = st.currentState.x; c.stickY = st.currentState.y;
    }
    float* vel[2] = { &c.leftVelY, &c.rightVelY };
    for (int i = 0; i < 2; i++) {
        XrSpaceVelocity v{ XR_TYPE_SPACE_VELOCITY };
        XrSpaceLocation loc{ XR_TYPE_SPACE_LOCATION };
        loc.next = &v;
        if (XR_SUCCEEDED(xrLocateSpace(handSpace[i], space, t, &loc))) {
            if (v.velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
                *vel[i] = v.linearVelocity.y;   // OpenXR'da Y yukari
                c.valid = true;
            }
            if (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) c.hand[i] = ToGame(loc.pose);
        }
    }
    XrSpaceLocation al{ XR_TYPE_SPACE_LOCATION };
    if (XR_SUCCEEDED(xrLocateSpace(aimSpace, space, t, &al)) &&
        (al.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) c.aim = ToGame(al.pose);

    auto readF = [&](XrAction act) {
        XrActionStateGetInfo g{ XR_TYPE_ACTION_STATE_GET_INFO }; g.action = act;
        XrActionStateFloat f{ XR_TYPE_ACTION_STATE_FLOAT };
        return (XR_SUCCEEDED(xrGetActionStateFloat(sess, &g, &f)) && f.isActive) ? f.currentState : 0.f;
    };
    auto readB = [&](XrAction act) {
        XrActionStateGetInfo g{ XR_TYPE_ACTION_STATE_GET_INFO }; g.action = act;
        XrActionStateBoolean s{ XR_TYPE_ACTION_STATE_BOOLEAN };
        return XR_SUCCEEDED(xrGetActionStateBoolean(sess, &g, &s)) && s.isActive && s.currentState;
    };
    c.trigger = readF(actTrigger);
    c.grip = readF(actGrip);
    c.triggerL = readF(actTriggerL);
    c.gripL = readF(actGripL);
    {
        XrActionStateGetInfo g{ XR_TYPE_ACTION_STATE_GET_INFO }; g.action = actTurn;
        XrActionStateVector2f v{ XR_TYPE_ACTION_STATE_VECTOR2F };
        if (XR_SUCCEEDED(xrGetActionStateVector2f(sess, &g, &v)) && v.isActive) {
            c.turnX = v.currentState.x; c.turnY = v.currentState.y;
        }
    }
    c.stickClickL = readB(actRecenter);
    c.stickClickR = readB(actClickR);
    c.recenter = c.stickClickL && c.stickClickR;   // iki joystick'e birlikte bas = ortala
    c.a = readB(actA); c.b = readB(actB); c.x = readB(actX); c.y = readB(actY);
    c.menu = readB(actMenu);
    std::lock_guard<std::mutex> lk(poseMx);
    ctrl = c;
}
float vfov = 90.f;


void Barrier(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER br{};
    br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition.pResource = r;
    br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = a;
    br.Transition.StateAfter = b;
    cl->ResourceBarrier(1, &br);
}

// OpenXR (Y yukari, -Z ileri) -> RDR2 (Z yukari, Y ileri), derece
HeadPose ToGame(const XrPosef& p) {
    const float r2d = 57.2957795f;
    float x = p.orientation.x, y = p.orientation.y, z = p.orientation.z, w = p.orientation.w;
    HeadPose h;
    h.yaw   = atan2f(2.f * (w * y + x * z), 1.f - 2.f * (x * x + y * y)) * r2d;
    float s = 2.f * (w * x - y * z);
    h.pitch = asinf(fmaxf(-1.f, fminf(1.f, s))) * r2d;
    // OpenXR'da +roll = kafa sola yatik (Z eksen geriye bakar); RDR2'de +rot.y = saga yatik.
    // Bu yuzden isaret ters (oyunda "kafa kamerasi garip" geri bildirimiyle bulundu).
    h.roll  = -atan2f(2.f * (w * z + x * y), 1.f - 2.f * (x * x + z * z)) * r2d;
    h.x =  p.position.x;
    h.y = -p.position.z;
    h.z =  p.position.y;
    return h;
}

void PollEvents() {
    XrEventDataBuffer ev{ XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(inst, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            state = reinterpret_cast<XrEventDataSessionStateChanged*>(&ev)->state;
            Log("Oturum durumu: %d", (int)state);
            if (state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi{ XR_TYPE_SESSION_BEGIN_INFO };
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                running = XR_SUCCEEDED(xrBeginSession(sess, &bi));
            } else if (state == XR_SESSION_STATE_STOPPING) {
                xrEndSession(sess); running = false; frameOpen = false;
            }
        }
        ev = { XR_TYPE_EVENT_DATA_BUFFER };
    }
}

bool BeginXrFrame() {
    XrFrameWaitInfo wi{ XR_TYPE_FRAME_WAIT_INFO };
    if (XR_FAILED(xrWaitFrame(sess, &wi, &frameState))) return false;
    XrFrameBeginInfo bi{ XR_TYPE_FRAME_BEGIN_INFO };
    if (XR_FAILED(xrBeginFrame(sess, &bi))) return false;
    frameOpen = true;

    XrViewLocateInfo li{ XR_TYPE_VIEW_LOCATE_INFO };
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = frameState.predictedDisplayTime;
    li.space = space;
    XrViewState vs{ XR_TYPE_VIEW_STATE };
    uint32_t n = 0;
    xrLocateViews(sess, &li, &vs, 2, &n, views);
    ReadControllers(frameState.predictedDisplayTime);

    // Kafa merkezi = iki gozun ortasi
    XrPosef c = views[0].pose;
    c.position.x = (views[0].pose.position.x + views[1].pose.position.x) * 0.5f;
    c.position.y = (views[0].pose.position.y + views[1].pose.position.y) * 0.5f;
    c.position.z = (views[0].pose.position.z + views[1].pose.position.z) * 0.5f;
    // Sinema ekranini ilk kez kafanin 2.5 m onune, sadece yatay donusle yerlestir
    if (cinema && !cinemaAnchorSet) {
        float qy = c.orientation.y, qw = c.orientation.w;
        float yaw = atan2f(2.f * (qw * qy + c.orientation.x * c.orientation.z),
                           1.f - 2.f * (c.orientation.x * c.orientation.x + qy * qy));
        cinemaAnchor.orientation = { 0.f, sinf(yaw * 0.5f), 0.f, cosf(yaw * 0.5f) };
        cinemaAnchor.position = { c.position.x - sinf(yaw) * 2.5f, c.position.y, c.position.z - cosf(yaw) * 2.5f };
        cinemaAnchorSet = true;
    }
    if (!cinema) cinemaAnchorSet = false;

    std::lock_guard<std::mutex> lk(poseMx);
    pose = ToGame(c);
    return true;
}

void CopyToEye(ID3D12Resource* bb, int eye) {
    uint32_t idx;
    XrSwapchainImageAcquireInfo ai{ XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (XR_FAILED(xrAcquireSwapchainImage(sc[eye], &ai, &idx))) return;
    XrSwapchainImageWaitInfo wi{ XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    wi.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(sc[eye], &wi);

    ID3D12Resource* dst = scImg[eye][idx].texture;
    alloc->Reset();
    cl->Reset(alloc, nullptr);
    Barrier(bb,  D3D12_RESOURCE_STATE_PRESENT,       D3D12_RESOURCE_STATE_COPY_SOURCE);
    Barrier(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    cl->CopyResource(dst, bb);
    Barrier(dst, D3D12_RESOURCE_STATE_COPY_DEST,     D3D12_RESOURCE_STATE_RENDER_TARGET);
    Barrier(bb,  D3D12_RESOURCE_STATE_COPY_SOURCE,   D3D12_RESOURCE_STATE_PRESENT);
    cl->Close();
    ID3D12CommandList* lists[] = { cl };
    queue->ExecuteCommandLists(1, lists);
    // Basit ve guvenli: kopya bitene kadar bekle (ileride optimize edilebilir)
    queue->Signal(fence, ++fenceVal);
    if (fence->GetCompletedValue() < fenceVal) {
        fence->SetEventOnCompletion(fenceVal, fenceEvt);
        WaitForSingleObject(fenceEvt, 100);
    }

    XrSwapchainImageReleaseInfo ri{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage(sc[eye], &ri);
}

// Kareyi cizdirmek icin kullanilan pozu kaydet / geri al
void PushViewHistory() {
    histIdx++;
    viewHist[histIdx % 8][0] = views[0];
    viewHist[histIdx % 8][1] = views[1];
}
const XrView* RenderedViews() {
    int d = poseDelay.load();
    if (d < 0) d = 0; if (d > 7) d = 7;
    return viewHist[(histIdx + 8 - d) % 8];
}

void EndXrFrame() {
    XrCompositionLayerProjectionView pv[2]{};
    float halfV = vfov * 0.5f * 0.0174532925f;
    float halfH = atanf(tanf(halfV) * (float)W / (float)H);
    const XrView* rv = RenderedViews();
    // Tek goruntu modunda iki goz de ayni (kafa merkezi) pozla gonderilir
    XrPosef center = rv[0].pose;
    center.position.x = (rv[0].pose.position.x + rv[1].pose.position.x) * 0.5f;
    center.position.y = (rv[0].pose.position.y + rv[1].pose.position.y) * 0.5f;
    center.position.z = (rv[0].pose.position.z + rv[1].pose.position.z) * 0.5f;
    for (int i = 0; i < 2; i++) {
        pv[i] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
        pv[i].pose = stereo ? rv[i].pose : center;
        pv[i].fov = { -halfH, halfH, halfV, -halfV };
        pv[i].subImage.swapchain = sc[i];
        pv[i].subImage.imageRect = { {0, 0}, {(int32_t)W, (int32_t)H} };
    }
    XrCompositionLayerProjection layer{ XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    layer.space = space;
    layer.viewCount = 2;
    layer.views = pv;

    // Sinema modu: tek goruntu, 2.5 m ileride 3.2 m genisliginde sabit ekran
    XrCompositionLayerQuad quad{ XR_TYPE_COMPOSITION_LAYER_QUAD };
    quad.space = space;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = sc[0];
    quad.subImage.imageRect = { {0, 0}, {(int32_t)W, (int32_t)H} };
    quad.pose = cinemaAnchor;
    quad.size = { 3.2f, 3.2f * (float)H / (float)W };

    const XrCompositionLayerBaseHeader* layers[] = {
        cinema ? (XrCompositionLayerBaseHeader*)&quad : (XrCompositionLayerBaseHeader*)&layer };

    XrFrameEndInfo ei{ XR_TYPE_FRAME_END_INFO };
    ei.displayTime = frameState.predictedDisplayTime;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ei.layerCount = frameState.shouldRender ? 1 : 0;
    ei.layers = layers;
    xrEndFrame(sess, &ei);
    frameOpen = false;
}
} // namespace

namespace vr {

bool IsReady() { return ready; }

bool Init(ID3D12Device* d, ID3D12CommandQueue* q, UINT w, UINT h, DXGI_FORMAT fmt) {
    dev = d; queue = q; W = w; H = h;
    Log("VR baslatiliyor: %ux%u format=%d", w, h, (int)fmt);

    const char* exts[] = { XR_KHR_D3D12_ENABLE_EXTENSION_NAME };
    XrInstanceCreateInfo ci{ XR_TYPE_INSTANCE_CREATE_INFO };
    strcpy_s(ci.applicationInfo.applicationName, "RDR2-VR");
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ci.enabledExtensionCount = 1;
    ci.enabledExtensionNames = exts;
    XRCHK(xrCreateInstance(&ci, &inst));

    XrSystemGetInfo sg{ XR_TYPE_SYSTEM_GET_INFO };
    sg.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XRCHK(xrGetSystem(inst, &sg, &sys));

    PFN_xrGetD3D12GraphicsRequirementsKHR getReq = nullptr;
    XRCHK(xrGetInstanceProcAddr(inst, "xrGetD3D12GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getReq));
    XrGraphicsRequirementsD3D12KHR req{ XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR };
    XRCHK(getReq(inst, sys, &req));
    if (dev->GetAdapterLuid().LowPart != req.adapterLuid.LowPart)
        Log("UYARI: Gozluk farkli bir ekran kartina bagli olabilir.");

    XrGraphicsBindingD3D12KHR gb{ XR_TYPE_GRAPHICS_BINDING_D3D12_KHR };
    gb.device = dev; gb.queue = queue;
    XrSessionCreateInfo sci{ XR_TYPE_SESSION_CREATE_INFO };
    sci.next = &gb; sci.systemId = sys;
    if (!CreateActions()) Log("UYARI: Kollar ayarlanamadi, sadece kafa takibi calisacak.");
    XRCHK(xrCreateSession(inst, &sci, &sess));

    XrReferenceSpaceCreateInfo rs{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    rs.poseInReferenceSpace.orientation.w = 1.f;
    XRCHK(xrCreateReferenceSpace(sess, &rs, &space));
    // Eylemler oturum baslamadan (xrBeginSession) once baglanmali
    if (actSet && !AttachActions()) Log("UYARI: Kollar baglanamadi.");

    // Gozlugun destekledigi formatlar arasinda oyunun formatini ara
    uint32_t nf = 0;
    xrEnumerateSwapchainFormats(sess, 0, &nf, nullptr);
    std::vector<int64_t> fmts(nf);
    xrEnumerateSwapchainFormats(sess, nf, &nf, fmts.data());
    // Oyunun formati yoksa ayni aileden (kopyalanabilir) bir kardes format sec.
    // Gercek oyun testi: RDR2 = B8G8R8A8_UNORM (87), SteamVR bunu vermiyor ama _SRGB (91) veriyor.
    // Oyun cikisi zaten gamma kodlu, sRGB olarak isaretlemek renkleri dogru gosterir.
    auto sibling = [](DXGI_FORMAT f) {
        switch (f) {
        case DXGI_FORMAT_B8G8R8A8_UNORM:      return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R8G8B8A8_UNORM:      return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
        default: return DXGI_FORMAT_UNKNOWN;
        }
    };
    bool ok = false;
    for (auto f : fmts) if (f == (int64_t)fmt) ok = true;
    if (!ok) {
        DXGI_FORMAT alt = sibling(fmt);
        for (auto f : fmts) if (alt != DXGI_FORMAT_UNKNOWN && f == (int64_t)alt) ok = true;
        if (ok) { Log("Format %d yok, kardes format %d kullaniliyor.", (int)fmt, (int)alt); fmt = alt; }
    }
    if (!ok) {
        std::string list;
        for (auto f : fmts) list += std::to_string(f) + " ";
        Log("Gozlugun destekledigi formatlar: %s", list.c_str());
        // Oyun 10-bit veya HDR cikis veriyorsa gozluk desteklemeyebilir
        Log("HATA: Gozluk oyunun goruntu formatini (%d) desteklemiyor. Oyunda HDR'yi kapat.", (int)fmt);
        return false;
    }

    for (int e = 0; e < 2; e++) {
        XrSwapchainCreateInfo s{ XR_TYPE_SWAPCHAIN_CREATE_INFO };
        s.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        s.format = fmt; s.sampleCount = 1;
        s.width = w; s.height = h;
        s.faceCount = 1; s.arraySize = 1; s.mipCount = 1;
        XRCHK(xrCreateSwapchain(sess, &s, &sc[e]));
        uint32_t ni = 0;
        xrEnumerateSwapchainImages(sc[e], 0, &ni, nullptr);
        scImg[e].assign(ni, { XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR });
        xrEnumerateSwapchainImages(sc[e], ni, &ni, (XrSwapchainImageBaseHeader*)scImg[e].data());
    }

    if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) ||
        FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr, IID_PPV_ARGS(&cl))) ||
        FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        Log("HATA: D3D12 komut nesneleri olusturulamadi."); return false;
    }
    cl->Close();
    fenceEvt = CreateEventA(nullptr, FALSE, FALSE, nullptr);

    // Gozlugun onerdigi dikey FOV (iki gozun ortalamasi)
    uint32_t nv = 0;
    xrEnumerateViewConfigurationViews(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &nv, nullptr);
    Log("VR hazir. Gozluk goz basina onerilen cozunurluk listesi: %u goz", nv);
    ready = true;
    return true;
}

void SubmitEye(ID3D12Resource* bb, int eye) {
    if (!ready) return;
    PollEvents();
    if (!running) return;
    if (!cinema && !stereo) {
        // Tek goruntu: her kare tam VR karesi, iki goze ayni goruntu -> titremesiz
        if (frameOpen) EndXrFrame();
        if (!BeginXrFrame()) return;
        PushViewHistory();
        CopyToEye(bb, 0);
        CopyToEye(bb, 1);
        EndXrFrame();
        return;
    }
    if (cinema) {
        // Her kare tam bir VR karesi: ayni goruntu iki goze de
        if (frameOpen) EndXrFrame();
        if (!BeginXrFrame()) return;
        CopyToEye(bb, 0);
        EndXrFrame();
        return;
    }
    if (eye == 0) {
        if (frameOpen) EndXrFrame();         // senkron kaydiysa onceki kareyi kapat
        if (!BeginXrFrame()) return;
        PushViewHistory();
        // Gozlugun gercek dikey FOV'u (sol goz)
        vfov = (views[0].fov.angleUp - views[0].fov.angleDown) * 57.2957795f;
        CopyToEye(bb, 0);
    } else if (frameOpen) {
        PushViewHistory();
        CopyToEye(bb, 1);
        EndXrFrame();
    }
}

HeadPose LatestPose() { std::lock_guard<std::mutex> lk(poseMx); return pose; }
float VerticalFovDeg() { return vfov; }
void SetCinemaMode(bool on) { cinema = on; }
void SetStereo(bool on) { stereo = on; }
void SetPoseDelay(int presents) { poseDelay = presents; }
bool CinemaMode() { return cinema; }
Controllers LatestControllers() { std::lock_guard<std::mutex> lk(poseMx); return ctrl; }

void Shutdown() {
    ready = false; running = false; frameOpen = false;
    for (auto& s : sc) { if (s) xrDestroySwapchain(s); s = XR_NULL_HANDLE; }
    scImg[0].clear(); scImg[1].clear();
    for (auto& h : handSpace) { if (h) xrDestroySpace(h); h = XR_NULL_HANDLE; }
    if (aimSpace) { xrDestroySpace(aimSpace); aimSpace = XR_NULL_HANDLE; }
    if (space) { xrDestroySpace(space); space = XR_NULL_HANDLE; }
    if (sess) { xrDestroySession(sess); sess = XR_NULL_HANDLE; }
    if (inst) { xrDestroyInstance(inst); inst = XR_NULL_HANDLE; }   // eylemler de onunla silinir
    actSet = XR_NULL_HANDLE; actStick = actHand = actAim = actTrigger = actGrip = actTurn = actRecenter = XR_NULL_HANDLE;
    actTriggerL = actGripL = actA = actB = actX = actY = actMenu = actClickR = XR_NULL_HANDLE;
    if (cl) { cl->Release(); cl = nullptr; }
    if (alloc) { alloc->Release(); alloc = nullptr; }
    if (fence) { fence->Release(); fence = nullptr; }
    if (fenceEvt) { CloseHandle(fenceEvt); fenceEvt = nullptr; }
}

void SetRuntime(const char* which) {
    // auto: Windows'ta secili olan; oculus / steamvr: zorla
    if (_stricmp(which, "oculus") == 0)
        SetEnvironmentVariableA("XR_RUNTIME_JSON", "C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json");
    else if (_stricmp(which, "steamvr") == 0)
        SetEnvironmentVariableA("XR_RUNTIME_JSON", "C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json");
}
} // namespace vr

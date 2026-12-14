// DX12 kancasi (MinHook).
// - ExecuteCommandLists: oyunun DIRECT komut kuyrugunu yakalar
// - Present: her karede oyunun cizdigi goruntuyu VR'a gonderir
// Not: Oyun Vulkan modunda calisiyorsa bu calismaz; RDR2 ayarlarindan DirectX 12 sec.

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <atomic>
#include "MinHook.h"
#include "vr_runtime.h"
#include "log.h"

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

extern std::atomic<int> g_renderedEye;   // pose_source.cpp
extern std::atomic<bool> g_vrActive;     // main.cpp
extern int g_eyeFrameOffset;             // ini: oyunun karesi kac kare gec ciziyor

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT);
using ExecFn    = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
static PresentFn oPresent = nullptr;
static ExecFn    oExec = nullptr;
static std::atomic<ID3D12CommandQueue*> g_queue{ nullptr };
static DWORD g_nextInitTry = 0;   // basarisizsa 5 sn sonra tekrar dene (gozluk sonradan baglanabilir)
static int g_initFails = 0;
static int  g_eyeHistory[8] = {};
static unsigned g_frame = 0;

static void STDMETHODCALLTYPE hkExec(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* l) {
    if (!g_queue && q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
        q->AddRef();
        g_queue = q;
        Log("Oyunun komut kuyrugu yakalandi.");
    }
    oExec(q, n, l);
}

static HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain3* sw, UINT sync, UINT flags) {
    // Script thread'inin bu kare icin sectigi goz; render gecikmesi kadar geriden al
    g_eyeHistory[g_frame % 8] = g_renderedEye.load();
    int eye = g_eyeHistory[(g_frame + 8 - (g_eyeFrameOffset % 8)) % 8];
    g_frame++;

    if (!g_vrActive) { g_initFails = 0; g_nextInitTry = 0; }   // F8 ile kapat-ac = bastan dene
    if (g_vrActive && g_queue) {
        if (!vr::IsReady() && GetTickCount() >= g_nextInitTry && g_initFails < 60) {
            ID3D12Device* dev = nullptr;
            DXGI_SWAP_CHAIN_DESC d{};
            sw->GetDesc(&d);
            if (SUCCEEDED(sw->GetDevice(IID_PPV_ARGS(&dev)))) {
                if (!vr::Init(dev, g_queue, d.BufferDesc.Width, d.BufferDesc.Height, d.BufferDesc.Format)) {
                    vr::Shutdown();   // yarim kalanlari temizle
                    g_initFails++;
                    g_nextInitTry = GetTickCount() + 5000;
                    Log("VR baslatilamadi (deneme %d); oyun normal ekranda devam ediyor, 5 sn sonra tekrar.", g_initFails);
                }
                dev->Release();
            }
        }
        if (vr::IsReady()) {
            ID3D12Resource* bb = nullptr;
            if (SUCCEEDED(sw->GetBuffer(sw->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&bb)))) {
                vr::SubmitEye(bb, eye);
                bb->Release();
            }
        }
    }
    return oPresent(sw, sync, flags);
}

bool InstallD3D12Hooks() {
    // Sanal tablo adreslerini almak icin gecici bir cihaz + swapchain olustur
    WNDCLASSEXA wc{ sizeof(wc), CS_CLASSDC, DefWindowProcA, 0, 0, GetModuleHandleA(nullptr),
                    nullptr, nullptr, nullptr, nullptr, "RDR2VRDummy", nullptr };
    RegisterClassExA(&wc);
    HWND hwnd = CreateWindowA("RDR2VRDummy", "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

    ID3D12Device* dev = nullptr; ID3D12CommandQueue* q = nullptr;
    IDXGIFactory4* fac = nullptr; IDXGISwapChain1* sw = nullptr;
    bool ok = false;
    if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) {
        D3D12_COMMAND_QUEUE_DESC qd{};
        dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
        CreateDXGIFactory1(IID_PPV_ARGS(&fac));
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 100; sd.Height = 100; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        if (q && fac && SUCCEEDED(fac->CreateSwapChainForHwnd(q, hwnd, &sd, nullptr, nullptr, &sw))) {
            void** swVt = *reinterpret_cast<void***>(sw);
            void** qVt  = *reinterpret_cast<void***>(q);
            MH_Initialize();
            ok = MH_CreateHook(swVt[8],  (void*)hkPresent, (void**)&oPresent) == MH_OK &&
                 MH_CreateHook(qVt[10],  (void*)hkExec,    (void**)&oExec)    == MH_OK &&
                 MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
        }
    }
    if (sw) sw->Release(); if (fac) fac->Release(); if (q) q->Release(); if (dev) dev->Release();
    DestroyWindow(hwnd); UnregisterClassA("RDR2VRDummy", wc.hInstance);
    Log(ok ? "DX12 kancalari kuruldu." : "HATA: DX12 kancalari kurulamadi.");
    return ok;
}

void RemoveD3D12Hooks() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    vr::Shutdown();
}

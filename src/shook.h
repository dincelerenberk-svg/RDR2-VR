#pragma once
// Kendi kucuk ScriptHookRDR2 baglayicimiz: SDK'ya gerek yok.
// ScriptHookRDR2.dll calisma aninda bulunur, fonksiyonlari export tablosundan
// isimle aranir (C++ isim susleme farklarina karsi alt-dize eslesmesi).
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace sh {
using RegisterFn   = void(*)(HMODULE, void(*)());
using UnregisterFn = void(*)(HMODULE);
using WaitFn       = void(*)(DWORD);
using InitFn       = void(*)(uint64_t);
using PushFn       = void(*)(uint64_t);
using CallFn       = uint64_t*(*)();

struct Api {
    RegisterFn scriptRegister = nullptr;
    UnregisterFn scriptUnregister = nullptr;
    WaitFn scriptWait = nullptr;
    InitFn nativeInit = nullptr;
    PushFn nativePush64 = nullptr;
    CallFn nativeCall = nullptr;
    bool ok() const { return scriptRegister && scriptWait && nativeInit && nativePush64 && nativeCall; }
};
inline Api& api() { static Api a; return a; }

// "?scriptWait@@YAXK@Z" ya da "scriptWait" — ikisini de bulur
inline void* FindExport(HMODULE m, const char* name) {
    if (void* p = (void*)GetProcAddress(m, name)) return p;
    auto base = (BYTE*)m;
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress) return nullptr;
    auto exp = (IMAGE_EXPORT_DIRECTORY*)(base + dir.VirtualAddress);
    auto names = (DWORD*)(base + exp->AddressOfNames);
    auto ords = (WORD*)(base + exp->AddressOfNameOrdinals);
    auto funcs = (DWORD*)(base + exp->AddressOfFunctions);
    char want[64]; strcpy_s(want, "?"); strcat_s(want, name); strcat_s(want, "@@");
    for (DWORD i = 0; i < exp->NumberOfNames; i++) {
        const char* n = (const char*)(base + names[i]);
        if (strncmp(n, want, strlen(want)) == 0) return base + funcs[ords[i]];
    }
    return nullptr;
}

// Once gercek ScriptHookRDR2 v1.0.1491.17'deki tam adlar (dumpbin ile dogrulandi),
// bulunamazsa ada gore arama. scriptUnregister'in iki surumu var: HMODULE alani lazim.
inline void* Find(HMODULE m, const char* exact, const char* name) {
    if (void* p = (void*)GetProcAddress(m, exact)) return p;
    return FindExport(m, name);
}

inline bool Load() {
    // ScriptHookRDR2'yi bir eklenti ice aktarmazsa ASI yukleyici onu yuklemez (oyunda
    // gercek testte bulundu). main.cpp onu ice aktarir, Windows bizden once yukler.
    HMODULE m = GetModuleHandleA("ScriptHookRDR2.dll");
    if (!m) return false;
    auto& a = api();
    a.scriptRegister   = (RegisterFn)Find(m, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z", "scriptRegister");
    a.scriptUnregister = (UnregisterFn)GetProcAddress(m, "?scriptUnregister@@YAXPEAUHINSTANCE__@@@Z");
    a.scriptWait       = (WaitFn)Find(m, "?scriptWait@@YAXK@Z", "scriptWait");
    a.nativeInit       = (InitFn)Find(m, "?nativeInit@@YAX_K@Z", "nativeInit");
    a.nativePush64     = (PushFn)Find(m, "?nativePush64@@YAX_K@Z", "nativePush64");
    a.nativeCall       = (CallFn)Find(m, "?nativeCall@@YAPEA_KXZ", "nativeCall");
    return a.ok();
}

// --- Native cagirici ---
inline void Push(uint64_t v) { api().nativePush64(v); }
template<typename T> inline void PushArg(T v) {
    uint64_t u = 0;
    static_assert(sizeof(T) <= 8, "arg too big");
    memcpy(&u, &v, sizeof(T));
    Push(u);
}

template<typename R, typename... A>
inline R Invoke(uint64_t hash, A... args) {
    api().nativeInit(hash);
    (PushArg(args), ...);
    uint64_t* r = api().nativeCall();
    if constexpr (!std::is_void_v<R>) { R out; memcpy(&out, r, sizeof(R)); return out; }
}
} // namespace sh

// Oyunun Vector3 donusu: her bilesen 8 bayta hizali
struct NVec3 { float x; DWORD _a; float y; DWORD _b; float z; DWORD _c; };
struct Vec3 { float x, y, z; };
inline Vec3 V(const NVec3& n) { return { n.x, n.y, n.z }; }
inline void WAIT(DWORD ms) { sh::api().scriptWait(ms); }

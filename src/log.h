#pragma once
#include <cstdio>
#include <cstdarg>
#include <mutex>
#include <windows.h>

// Her sey RDR2-VR.log dosyasina yazilir; hata olunca bu dosyayi gonder.
inline void Log(const char* fmt, ...) {
    static std::mutex m;
    std::lock_guard<std::mutex> lk(m);
    static char path[MAX_PATH] = {};
    if (!path[0]) {   // log da modun yanina yazilsin
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)&Log, &self);
        GetModuleFileNameA(self, path, MAX_PATH);
        if (char* s = strrchr(path, '\\')) strcpy_s(s + 1, MAX_PATH - (s + 1 - path), "RDR2-VR.log");
        else strcpy_s(path, "RDR2-VR.log");
    }
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f) return;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f);
    fclose(f);
}

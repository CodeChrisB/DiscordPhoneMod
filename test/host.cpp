// Fake VISE host: loads phone_discord.asi outside the game, runs N ms; drive it by writing scripts\.data\phone_discord.json yourself.
//   host.exe <asi> <ms> [game]   game = also a fake game: a 1920x1080 window behind everything, 1 pixel on the screen (red | green square
// with a moving bar | blue) and a very quiet 19 kHz tone (nobody hears it), for test\camera_test.mjs.
// Fake keyboard: if there is a file "keys", the plugin sees exactly the virtual key numbers in it as held (the real
// keyboard is never read or touched); "0" in it = another window is in front.
// A file called "stop" in the current directory ends it early.
//   cl /EHsc /D_CRT_SECURE_NO_WARNINGS host.cpp user32.lib d3d11.lib ole32.lib
#include <windows.h>
#include <d3d11_1.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
struct sv { const char* p; size_t n; };
struct host { uint32_t size; uint16_t maj, min; void* ctx; int (*log)(void*, int, const sv*); void* skip[12]; int (*emit)(void*, const sv*, const sv*, uint32_t); };
static int logf_(void*, int, const sv* m) { printf("LOG %.*s\n", (int)m->n, m->p); fflush(stdout); return 0; }
static int emit_(void*, const sv* n, const sv* j, uint32_t) { printf("EVENT %.*s %.*s\n", (int)n->n, n->p, (int)j->n, j->p); fflush(stdout); return 0; }

static DWORD WINAPI game_window(void*) {
    WNDCLASSA wc{}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "fake_game"; RegisterClassA(&wc);
    HWND w = CreateWindowExA(WS_EX_NOACTIVATE, "fake_game", "fake game", WS_POPUP, GetSystemMetrics(SM_CXSCREEN) - 1, GetSystemMetrics(SM_CYSCREEN) - 1, 1920, 1080, nullptr, nullptr, nullptr, nullptr);
    SetWindowPos(w, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);  // Windows captures nothing of a window that is completely off-screen: 1 pixel stays
    // A swap chain like a game's (GDI would only paint the one visible pixel).
    DXGI_SWAP_CHAIN_DESC sd{{1920, 1080, {}, DXGI_FORMAT_B8G8R8A8_UNORM}, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, w, TRUE, DXGI_SWAP_EFFECT_FLIP_DISCARD};
    IDXGISwapChain* sc; ID3D11Device* dev; ID3D11DeviceContext* c0; ID3D11DeviceContext1* c;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &c0)) ||
        FAILED(c0->QueryInterface(&c))) { printf("no d3d11\n"); return 1; }
    for (int i = 0;; i++) {
        MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        ID3D11Texture2D* t; ID3D11RenderTargetView* v; sc->GetBuffer(0, IID_PPV_ARGS(&t)); dev->CreateRenderTargetView(t, nullptr, &v);
        LONG x = 420 + i * 10 % 1000;
        auto fill = [&](RECT r, float R, float G, float B) { float f[4] = {R, G, B, 1}; c->ClearView(v, f, &r, 1); };
        fill({0, 0, 420, 1080}, 1, 0, 0); fill({420, 0, 1500, 1080}, 0, 128 / 255.f, 0); fill({1500, 0, 1920, 1080}, 0, 0, 1); fill({x, 500, x + 80, 580}, 1, 1, 1);
        v->Release(); t->Release(); sc->Present(0, 0); Sleep(8);
    }
}
static DWORD WINAPI game_tone(void*) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* e; IMMDevice* d; IAudioClient* c; IAudioRenderClient* r; UINT32 size, pad; BYTE* p; double ph = 0;
    WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0};
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&e)) || FAILED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d)) ||
        FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c)) || FAILED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 1000000, 0, &f, nullptr)) ||
        FAILED(c->GetService(__uuidof(IAudioRenderClient), (void**)&r))) { printf("no sound device\n"); return 1; }
    c->GetBufferSize(&size); c->Start();
    for (;; Sleep(5)) {
        c->GetCurrentPadding(&pad);
        if (size == pad || FAILED(r->GetBuffer(size - pad, &p))) continue;
        for (UINT32 i = 0; i < size - pad; i++, ph += 19000 * 6.283185307 / 48000) ((float*)p)[2 * i] = ((float*)p)[2 * i + 1] = 0.001f * (float)sin(ph);
        r->ReleaseBuffer(size - pad, 0);
    }
}

static bool g_keys[256]; static HWND g_front;
static HWND WINAPI fake_front() {  // the plugin asks for the front window once per poll
    static ULONGLONG at; if (GetTickCount64() != at) { at = GetTickCount64();
        if (FILE* f = fopen("keys", "r")) { bool k[256]{}; for (int v; fscanf(f, "%d", &v) == 1;) k[v & 255] = true; fclose(f); memcpy(g_keys, k, sizeof k); } }
    return g_keys[0] ? GetShellWindow() : g_front;
}
// Fake controller in slot 1: file "pad" = "<buttons> <left stick x>"; the plugin finds it as xinput1_4.dll.
extern "C" __declspec(dllexport) DWORD WINAPI XInputGetState(DWORD i, BYTE* s) {
    int b = 0, x = 0; FILE* f = i == 1 ? fopen("pad", "r") : nullptr;
    if (!f) return ERROR_DEVICE_NOT_CONNECTED;
    fscanf(f, "%d %d", &b, &x); fclose(f); *(WORD*)(s + 4) = (WORD)b; *(SHORT*)(s + 8) = (SHORT)x; return 0;
}
static HMODULE WINAPI fake_module(LPCWSTR n) { return GetModuleHandleW(n && !lstrcmpiW(n, L"xinput1_4.dll") ? nullptr : n); }
static SHORT WINAPI fake_key(int vk) { return g_keys[vk & 255] ? (SHORT)0x8000 : 0; }
// Fake mouse: file "mouse" = "<x> <y> <wheel>": moved once by that much, then the file is gone. The real mouse is never listened to.
static HOOKPROC g_hook;
static HHOOK WINAPI fake_hook(int, HOOKPROC f, HINSTANCE, DWORD) { printf("HOOK on\n"); fflush(stdout); g_hook = f; return (HHOOK)1; }
static BOOL WINAPI fake_unhook(HHOOK) { printf("HOOK off\n"); fflush(stdout); g_hook = nullptr; return TRUE; }
static LRESULT WINAPI fake_next(HHOOK, int, WPARAM, LPARAM) { return 0; }
static BOOL WINAPI fake_cursor(POINT* p) { *p = {500, 500}; return TRUE; }
static void play_mouse() {
    FILE* f = g_hook ? fopen("mouse", "r") : nullptr; int x = 0, y = 0, w = 0;
    if (!f) return;
    int n = fscanf(f, "%d %d %d", &x, &y, &w); fclose(f); if (n != 3) return;
    remove("mouse");
    MSLLHOOKSTRUCT m{{500 + x, 500 + y}}; g_hook(HC_ACTION, WM_MOUSEMOVE, (LPARAM)&m);
    m.mouseData = (DWORD)(w << 16); if (w) g_hook(HC_ACTION, WM_MOUSEWHEEL, (LPARAM)&m);
}
static void patch(HMODULE m, const char* name, void* fn) {  // the import table of the plugin only
    auto b = (BYTE*)m; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress); d->Name; d++)
        for (auto n = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk), t = (IMAGE_THUNK_DATA*)(b + d->FirstThunk); n->u1.AddressOfData; n++, t++)
            if (!IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal) && !strcmp(((IMAGE_IMPORT_BY_NAME*)(b + n->u1.AddressOfData))->Name, name)) {
                DWORD o; VirtualProtect(&t->u1.Function, 8, PAGE_READWRITE, &o); t->u1.Function = (ULONGLONG)fn; VirtualProtect(&t->u1.Function, 8, o, &o); }
}

int main(int argc, char** argv) {
    if (argc > 3) { CreateThread(nullptr, 0, game_window, nullptr, 0, nullptr); CreateThread(nullptr, 0, game_tone, nullptr, 0, nullptr); }
    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("load failed %lu\n", GetLastError()); return 1; }
    if (GetFileAttributesA("keys") != INVALID_FILE_ATTRIBUTES) {
        g_front = CreateWindowA("STATIC", "", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        patch(m, "GetAsyncKeyState", (void*)fake_key); patch(m, "GetModuleHandleW", (void*)fake_module); patch(m, "GetForegroundWindow", (void*)fake_front);
        patch(m, "SetWindowsHookExW", (void*)fake_hook); patch(m, "UnhookWindowsHookEx", (void*)fake_unhook); patch(m, "CallNextHookEx", (void*)fake_next); patch(m, "GetCursorPos", (void*)fake_cursor);
    }
    auto init = (int (*)(host*, void*))GetProcAddress(m, "vise_plugin_init");
    auto shut = (void (*)(host*))GetProcAddress(m, "vise_plugin_shutdown");
    host h{sizeof h, 1, 10, nullptr, logf_, {}, emit_}; char info[0x38]{};
    printf("init=%d\n", init(&h, info));
    for (int ms = argc > 2 ? atoi(argv[2]) : 20000; ms > 0 && GetFileAttributesA("stop") == INVALID_FILE_ATTRIBUTES; ms -= 100) { Sleep(100); play_mouse(); }
    shut(&h);
    printf("shutdown ok\n");
    FreeLibrary(m);
    return 0;
}

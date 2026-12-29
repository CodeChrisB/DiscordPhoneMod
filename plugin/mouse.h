// The mouse while the phone app is open. A low-level hook, because the game may hide, lock or centre the Windows cursor, and Raw Input
// can only be registered once per process (it belongs to the game). hold() hides the movement from the game: VODKA turns raw mouse
// movement into camera movement itself, past the game's controls, so DISABLE_CONTROL_ACTION does not stop it. Buttons and wheel still arrive.
// The same for V: VODKA makes the pad's View button (map) out of it, so typing a v or Ctrl+V opened the map. We read V ourselves.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstring>

struct Mouse {
    // Called every few ms by the plugin's thread. Off = no hook at all, so the rest of Windows never waits for us.
    void listen(bool on) {
        if (on == (thread != nullptr)) return;
        if (on) { x = y = wheel = 0; thread = CreateThread(nullptr, 0, run, nullptr, 0, &tid); return; }
        while (WaitForSingleObject(thread, 20) == WAIT_TIMEOUT) PostThreadMessageW(tid, WM_QUIT, 0, 0);  // again: it may not have a queue yet
        CloseHandle(thread); thread = nullptr;
    }
    static inline std::atomic<int> x, y, wheel;  // since they were last taken (exchange(0)); wheel: 120 = one notch away from the user

    // On = the .exe reads its input through us (its import table), without V, and without mouse movement if `look`. Off = the table is as it was.
    void hold(bool on, bool look) {
        no_look = look;
        if (on == held) return;
        held = on;
        swap("GetRawInputData", (void*)raw_data, (void**)&real_data, on);
        swap("GetRawInputBuffer", (void*)raw_buffer, (void**)&real_buffer, on);
        swap("GetAsyncKeyState", (void*)key_state, (void**)&real_state, on);
        swap("DispatchMessageW", (void*)dispatch, (void**)&real_dispatch, on);
        if (!on) Sleep(30);  // a call that is still inside our functions; this DLL may go next
    }
    // ponytail: only the default map key; read VODKA's bindings.ini if people move the map to another one
    static inline int hidden = 'V';
    static inline std::atomic<int> scale = 100;  // percent of the sideways movement that the game gets (the phone's camera turns faster)
    static inline std::atomic<int> hid;  // where the .exe met that key: 1 = key state, 2 = raw input, 4 = window message

private:
    static inline std::atomic<bool> no_look;
    bool held = false;
    static inline decltype(&GetRawInputData) real_data;
    static inline decltype(&GetRawInputBuffer) real_buffer;
    static inline decltype(&GetAsyncKeyState) real_state;
    static inline decltype(&DispatchMessageW) real_dispatch;
    static SHORT WINAPI key_state(int vk) {
        SHORT s = real_state(vk);
        if (vk != hidden) return s;
        if (s) hid |= 1;
        return 0;
    }
    static LRESULT WINAPI dispatch(const MSG* m) {
        if ((m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) && (int)m->wParam == hidden) { hid |= 4; return 0; }  // letting go still arrives
        return real_dispatch(m);
    }
    static void rest(RAWINPUT* r) {
        if (auto& k = r->data.keyboard; r->header.dwType == RIM_TYPEKEYBOARD && k.VKey == hidden && !(k.Flags & RI_KEY_BREAK)) {
            hid |= 2; k.VKey = 0xFF; k.MakeCode = 0; k.Message = WM_NULL;  // 0xFF = no key
        }
        if (r->header.dwType == RIM_TYPEMOUSE && !no_look && scale != 100 && !(r->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            static int left; left += r->data.mouse.lLastX * scale; r->data.mouse.lLastX = left / 100; left %= 100;
        }
        if (r->header.dwType != RIM_TYPEMOUSE || !no_look) return;
        r->data.mouse.lLastX = r->data.mouse.lLastY = 0;
        r->data.mouse.usFlags &= ~(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP);  // else 0, 0 would be a corner of the screen
    }
    static UINT WINAPI raw_data(HRAWINPUT h, UINT cmd, void* d, UINT* size, UINT head) {
        UINT r = real_data(h, cmd, d, size, head);
        if (cmd == RID_INPUT && d && r != (UINT)-1 && r >= sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD)) rest((RAWINPUT*)d);
        return r;
    }
    static UINT WINAPI raw_buffer(RAWINPUT* d, UINT* size, UINT head) {
        UINT n = real_buffer(d, size, head);
        if (d && n != (UINT)-1) for (UINT i = 0; i < n; i++, d = (RAWINPUT*)(((ULONG_PTR)d + d->header.dwSize + 7) & ~(ULONG_PTR)7)) rest(d);
        return n;
    }
    static void swap(const char* name, void* ours, void** real, bool on) {
        auto* m = (BYTE*)GetModuleHandleW(nullptr);
        auto* nt = (IMAGE_NT_HEADERS*)(m + ((IMAGE_DOS_HEADER*)m)->e_lfanew);
        DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        if (at) for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(m + at); d->Name; d++) {
            if (!d->OriginalFirstThunk) continue;
            auto* n = (IMAGE_THUNK_DATA*)(m + d->OriginalFirstThunk); auto* f = (IMAGE_THUNK_DATA*)(m + d->FirstThunk);
            for (; n->u1.AddressOfData; n++, f++) {
                if (IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal) || strcmp(((IMAGE_IMPORT_BY_NAME*)(m + n->u1.AddressOfData))->Name, name)) continue;
                void** slot = (void**)&f->u1.Function;
                if (!on && *slot != ours) return;  // somebody else came after us
                if (on) *real = *slot;
                DWORD old;
                if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return;
                InterlockedExchangePointer(slot, on ? ours : *real);
                VirtualProtect(slot, sizeof *slot, old, &old);
                return;
            }
        }
    }

    HANDLE thread = nullptr; DWORD tid = 0;
    static LRESULT CALLBACK hook(int code, WPARAM msg, LPARAM l) {
        const auto* m = (const MSLLHOOKSTRUCT*)l; POINT at;
        if (code == HC_ACTION && msg == WM_MOUSEMOVE && GetCursorPos(&at)) { x += m->pt.x - at.x; y += m->pt.y - at.y; }  // pt = where it wants to go
        if (code == HC_ACTION && msg == WM_MOUSEWHEEL) wheel += (short)HIWORD(m->mouseData);
        return CallNextHookEx(nullptr, code, msg, l);
    }
    static DWORD WINAPI run(void*) {  // a thread of its own: Windows waits for the hook at every move
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);  // else pt and GetCursorPos differ on scaled screens
        HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, hook, GetModuleHandleW(nullptr), 0);
        for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {}
        if (h) UnhookWindowsHookEx(h);
        return 0;
    }
};

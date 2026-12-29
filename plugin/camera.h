// Live sources for the browser's virtual webcam: the game's own window (Windows Graphics Capture) and the
// game's own sound (WASAPI process loopback). No hooks: nothing here touches the game's renderer or mixer.
// Each source runs on its own thread, keeps its newest data under a lock and wakes the UI thread with a message.
#pragma once
#include <windows.h>
#include <unknwn.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <dwmapi.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <functiondiscoverykeys_devpkey.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <dcomp.h>
#include "look.h"
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "gdi32.lib")

static const int CAM_W = 1280, CAM_H = 720, CAM_FPS = 30;
static const int CAM_BYTES = CAM_W * CAM_H * 4;
static const int SND_N = 480;                     // frames per packet: 10 ms at 48 kHz, the audio engine's own packet
struct Packet { float s[SND_N * 2]; };            // stereo float
static const UINT WM_CAM_FRAME = WM_APP + 1, WM_CAM_SOUND = WM_APP + 2;

typedef void (*cam_log_fn)(const char*);

struct Worker {  // a thread with a stop event
    HANDLE thread = nullptr, quit = nullptr;
    bool running() const { return thread != nullptr; }
    void stop() {
        if (!thread) return;
        SetEvent(quit); WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread); CloseHandle(quit); thread = quit = nullptr;
    }
    void start(LPTHREAD_START_ROUTINE f, void* arg) {
        quit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        thread = CreateThread(nullptr, 0, f, arg, 0, nullptr);
        if (!thread) { CloseHandle(quit); quit = nullptr; }
    }
};

//////////////////////////////////////////////////////////// picture

// The game's window: the biggest visible top-level window of this process that is not ours. Never another process.
static HWND game_window(HWND ours) {
    struct S { HWND ours, best; LONG area; } s{ours, nullptr, 0};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        S& s = *(S*)p; DWORD pid = 0; RECT r;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId() || h == s.ours || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) || !GetClientRect(h, &r)) return TRUE;
        if (GetWindowLongW(h, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_LAYERED)) return TRUE;  // overlays
        if (r.right * r.bottom > s.area) { s.area = r.right * r.bottom; s.best = h; }
        return TRUE;
    }, (LPARAM)&s);
    return s.best;
}

// Part of the picture that is sent. The phone's Camera app draws its picture as a square of the full screen
// height in the middle (measured on 16:9 pictures), blurred sides and button hints next to it.
// CAM_TALL / CAM_WIDE = the hole in the viewfinder (camera_tall.png, camera_wide.png; tools/make_camera_frames.py), 9:16 and 16:9. The
// wide one is smaller: that keeps it clear of an FPS display in the corner and the button hints.
enum { CAM_ALL, CAM_SQUARE, CAM_TALL, CAM_WIDE };
static RECT cam_source(RECT client, int part) {
    if (part == CAM_ALL) return client;
    LONG w = client.right - client.left, h = client.bottom - client.top, s = w < h ? w : h;
    if (part == CAM_TALL || part == CAM_WIDE) {
        LONG vh = (LONG)(h * (part == CAM_TALL ? 0.90 : 0.70) + 0.5), vw = (LONG)(vh * (part == CAM_TALL ? 9 / 16. : 16 / 9.) + 0.5);
        if (vw > w) vw = w;
        LONG vx = client.left + (w - vw) / 2, vy = client.top + (h - vh) / 2;
        return {vx, vy, vx + vw, vy + vh};
    }
    LONG x = client.left + (w - s) / 2, y = client.top + (h - s) / 2;
    return {x, y, x + s, y + s};
}
// Biggest centred rectangle with the source's shape inside W x H.
static RECT cam_fit(RECT src, int W = CAM_W, int H = CAM_H) {
    double w = src.right - src.left, h = src.bottom - src.top;
    double k = (W / w < H / h) ? W / w : H / h;
    LONG dw = (LONG)(w * k + 0.5), dh = (LONG)(h * k + 0.5), x = (W - dw) / 2, y = (H - dh) / 2;
    return {x, y, x + dw, y + dh};
}

struct WindowPicture {  // Windows Graphics Capture of one window; `ready` = there is a new picture
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice dev{nullptr};
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool pool{nullptr};
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool::FrameArrived_revoker tok;
    winrt::Windows::Graphics::SizeInt32 size{}; winrt::handle ready{CreateEventW(nullptr, FALSE, FALSE, nullptr)}; HWND win; bool resized = false;
    static constexpr auto FORMAT = winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized;

    WindowPicture(ID3D11Device* d, HWND w, int ms) : win(w) {
        using namespace winrt; using namespace winrt::Windows::Graphics::Capture; using winrt::Windows::Foundation::Metadata::ApiInformation;
        com_ptr<IDXGIDevice> xd; check_hresult(d->QueryInterface(IID_PPV_ARGS(xd.put())));
        com_ptr<::IInspectable> insp; check_hresult(CreateDirect3D11DeviceFromDXGIDevice(xd.get(), insp.put()));
        dev = insp.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();
        GraphicsCaptureItem item{nullptr};
        auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        check_hresult(interop->CreateForWindow(win, guid_of<GraphicsCaptureItem>(), put_abi(item)));
        size = item.Size();
        pool = Direct3D11CaptureFramePool::CreateFreeThreaded(dev, FORMAT, 2, size);
        session = pool.CreateCaptureSession(item);
        const wchar_t* cls = L"Windows.Graphics.Capture.GraphicsCaptureSession";
        if (ApiInformation::IsPropertyPresent(cls, L"IsCursorCaptureEnabled")) session.IsCursorCaptureEnabled(false);
        if (ApiInformation::IsPropertyPresent(cls, L"IsBorderRequired")) session.IsBorderRequired(false);
        if (ApiInformation::IsPropertyPresent(cls, L"MinUpdateInterval")) session.MinUpdateInterval(std::chrono::milliseconds(ms));
        tok = pool.FrameArrived(auto_revoke, [e = ready.get()](auto&&, auto&&) { SetEvent(e); });
        session.StartCapture();
    }
    ~WindowPicture() { tok.revoke(); try { session.Close(); pool.Close(); } catch (...) {} }

    winrt::Windows::Graphics::Capture::Direct3D11CaptureFrame newest() {  // null = none, or the size has changed (then `resized`)
        winrt::Windows::Graphics::Capture::Direct3D11CaptureFrame f{nullptr}; resized = false;
        while (auto g = pool.TryGetNextFrame()) { if (f) f.Close(); f = g; }
        if (!f) return f;
        auto cs = f.ContentSize();
        if (cs.Width == size.Width && cs.Height == size.Height) return f;
        f.Close();
        if (cs.Width >= 16 && cs.Height >= 16) { size = cs; pool.Recreate(dev, FORMAT, 2, size); resized = true; }  // else minimized
        return nullptr;
    }
    static winrt::com_ptr<ID3D11Texture2D> texture(const winrt::Windows::Graphics::Capture::Direct3D11CaptureFrame& f) {
        winrt::com_ptr<ID3D11Texture2D> t;
        winrt::check_hresult(f.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(IID_PPV_ARGS(t.put())));
        return t;
    }
    RECT client() const {  // where the client area is in the picture, whatever the window style
        RECT all{0, 0, size.Width, size.Height}, fr{}, cl{}, r; POINT o{0, 0};
        if (!GetClientRect(win, &cl) || !ClientToScreen(win, &o) || FAILED(DwmGetWindowAttribute(win, DWMWA_EXTENDED_FRAME_BOUNDS, &fr, sizeof fr))) return all;
        OffsetRect(&cl, o.x - fr.left, o.y - fr.top);
        return IntersectRect(&r, &all, &cl) ? r : all;
    }
};

struct Camera {
    Worker w; HWND win = nullptr; int part = CAM_SQUARE, W = CAM_W, H = CAM_H; DWORD tid = 0; cam_log_fn log = nullptr;
    std::mutex mx; std::vector<BYTE> pic; bool fresh = false;

    void start(HWND game, int which, DWORD notify, cam_log_fn l) {
        win = game; part = which; W = which == CAM_TALL ? CAM_H : CAM_W; H = which == CAM_TALL ? CAM_W : CAM_H; tid = notify; log = l; fresh = false; pic.resize(CAM_BYTES);
        w.start([](void* p) -> DWORD { ((Camera*)p)->run(); return 0; }, this);
    }
    void stop() { w.stop(); fresh = false; }

    void run() {
        winrt::init_apartment();
        try { loop(); }
        catch (const winrt::hresult_error& e) {
            char b[120]; sprintf_s(b, "browser: phone camera picture failed (0x%08X)", (unsigned)e.code()); log(b);
        }
        winrt::uninit_apartment();
    }

    void loop() {
        using namespace winrt;
        using namespace winrt::Windows::Graphics::Capture;
        using namespace winrt::Windows::Graphics::DirectX;
        using winrt::Windows::Foundation::Metadata::ApiInformation;
        // Own device, so the game's render thread never waits for us.
        com_ptr<ID3D11Device> dev; com_ptr<ID3D11DeviceContext> ctx;
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
                                        nullptr, 0, D3D11_SDK_VERSION, dev.put(), nullptr, ctx.put()));
        auto vdev = dev.as<ID3D11VideoDevice>(); auto vctx = ctx.as<ID3D11VideoContext>();
        WindowPicture grab(dev.get(), win, 1000 / CAM_FPS - 5);
        auto& size = grab.size;

        // Scaled on the GPU into `out`, read back one picture late from two staging textures (no waiting).
        D3D11_TEXTURE2D_DESC td{(UINT)W, (UINT)H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
        com_ptr<ID3D11Texture2D> out, stage[2];
        check_hresult(dev->CreateTexture2D(&td, nullptr, out.put()));
        td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        for (auto& s : stage) check_hresult(dev->CreateTexture2D(&td, nullptr, s.put()));
        com_ptr<ID3D11VideoProcessorEnumerator> en; com_ptr<ID3D11VideoProcessor> vp; com_ptr<ID3D11VideoProcessorOutputView> ov;
        auto make_vp = [&] {
            en = nullptr; vp = nullptr; ov = nullptr;
            D3D11_VIDEO_PROCESSOR_CONTENT_DESC cd{D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE, {CAM_FPS, 1}, (UINT)size.Width, (UINT)size.Height,
                                                  {CAM_FPS, 1}, (UINT)W, (UINT)H, D3D11_VIDEO_USAGE_OPTIMAL_SPEED};
            check_hresult(vdev->CreateVideoProcessorEnumerator(&cd, en.put()));
            check_hresult(vdev->CreateVideoProcessor(en.get(), 0, vp.put()));
            D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC od{D3D11_VPOV_DIMENSION_TEXTURE2D};
            check_hresult(vdev->CreateVideoProcessorOutputView(out.get(), en.get(), &od, ov.put()));
            vctx->VideoProcessorSetStreamAutoProcessingMode(vp.get(), 0, FALSE);
            D3D11_VIDEO_COLOR black{}; black.RGBA = {0, 0, 0, 1};
            vctx->VideoProcessorSetOutputBackgroundColor(vp.get(), FALSE, &black);
        };
        make_vp();
        const bool phone = part == CAM_TALL || part == CAM_WIDE;  // a photo or video, not a webcam: with the filter
        com_ptr<ID3D11Texture2D> plain; FilterPass filter;

        LONGLONG next = 0; int n = 0;
        HANDLE evs[2] = {w.quit, grab.ready.get()};
        while (WaitForMultipleObjects(2, evs, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
            auto f = grab.newest();
            if (grab.resized) make_vp();
            if (!f) continue;
            LONGLONG t = f.SystemRelativeTime().count();  // 100 ns
            if (t < next) { f.Close(); continue; }
            next = (t - next > 10000000 ? t : next) + 10000000 / CAM_FPS;
            auto tex = grab.texture(f);
            RECT src = cam_source(grab.client(), part);
            RECT dst = phone ? RECT{0, 0, W, H} : cam_fit(src, W, H);  // the hole has that shape, give or take a pixel
            D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC id{0, D3D11_VPIV_DIMENSION_TEXTURE2D};
            com_ptr<ID3D11VideoProcessorInputView> iv;
            check_hresult(vdev->CreateVideoProcessorInputView(tex.get(), en.get(), &id, iv.put()));
            vctx->VideoProcessorSetStreamSourceRect(vp.get(), 0, TRUE, &src);
            vctx->VideoProcessorSetStreamDestRect(vp.get(), 0, TRUE, &dst);
            D3D11_VIDEO_PROCESSOR_STREAM st{TRUE}; st.pInputSurface = iv.get();
            check_hresult(vctx->VideoProcessorBlt(vp.get(), ov.get(), 0, 1, &st));
            if (int look = phone ? g_look.load() : 0) {
                if (!plain) {
                    D3D11_TEXTURE2D_DESC pd; out->GetDesc(&pd); pd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    check_hresult(dev->CreateTexture2D(&pd, nullptr, plain.put())); filter.init(dev.get());
                }
                ctx->CopyResource(plain.get(), out.get()); filter.draw(dev.get(), ctx.get(), plain.get(), {0, 0, W, H}, out.get(), look);
            }
            ctx->CopyResource(stage[n % 2].get(), out.get());
            ctx->Flush();
            f.Close();
            n++;
            D3D11_MAPPED_SUBRESOURCE m;
            if (n > 1 && ctx->Map(stage[n % 2].get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) == S_OK) {
                { std::lock_guard lk(mx); for (int y = 0; y < H; y++) memcpy(&pic[(size_t)y * W * 4], (BYTE*)m.pData + (size_t)y * m.RowPitch, W * 4); fresh = true; }
                ctx->Unmap(stage[n % 2].get(), 0);
                PostThreadMessageW(tid, WM_CAM_FRAME, 0, 0);
            }
        }
    }
};

//////////////////////////////////////////////////////////// filter on the screen (see look.h)

struct Look {
    Worker w; HWND win = nullptr; std::atomic<HWND> shown{nullptr}; std::atomic<int> part{CAM_TALL}; cam_log_fn log = nullptr;
    void start(HWND game, cam_log_fn l) { win = game; log = l; w.start([](void* p) -> DWORD { ((Look*)p)->run(); return 0; }, this); }
    void stop() { w.stop(); }

private:
    void run() {
        winrt::init_apartment();
        try { loop(); }
        catch (const winrt::hresult_error& e) { char b[100]; sprintf_s(b, "camera: filter not shown (0x%08X)", (unsigned)e.code()); log(b); }
        if (HWND h = shown.exchange(nullptr)) DestroyWindow(h);
        winrt::uninit_apartment();
    }
    void loop() {
        using namespace winrt;
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        com_ptr<ID3D11Device> dev; com_ptr<ID3D11DeviceContext> ctx;
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, dev.put(), nullptr, ctx.put()));
        FilterPass filter; filter.init(dev.get());
        // No WS_EX_TOPMOST style alone: the window belongs to nobody, and TOOLWINDOW + LAYERED keep game_window() from taking it for the game
        static const wchar_t* CLS = L"phone_camera_filter"; HINSTANCE me = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&FILTERS, &me);
        WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.lpszClassName = CLS; c.hInstance = me; RegisterClassW(&c);
        HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP, CLS, L"", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, me, nullptr);
        if (!h) throw_last_error();
        shown = h;
        com_ptr<IDXGIFactory2> fac; com_ptr<IDXGIAdapter> ad; check_hresult(dev.as<IDXGIDevice>()->GetAdapter(ad.put())); check_hresult(ad->GetParent(IID_PPV_ARGS(fac.put())));
        DXGI_SWAP_CHAIN_DESC1 sd{16, 16, DXGI_FORMAT_B8G8R8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_ALPHA_MODE_IGNORE};
        com_ptr<IDXGISwapChain1> sc; check_hresult(fac->CreateSwapChainForComposition(dev.get(), &sd, nullptr, sc.put()));
        com_ptr<IDCompositionDevice> dc; com_ptr<IDCompositionTarget> dt; com_ptr<IDCompositionVisual> dv;
        check_hresult(DCompositionCreateDevice(dev.as<IDXGIDevice>().get(), IID_PPV_ARGS(dc.put()))); check_hresult(dc->CreateTargetForHwnd(h, TRUE, dt.put()));
        check_hresult(dc->CreateVisual(dv.put())); check_hresult(dv->SetContent(sc.get())); check_hresult(dt->SetRoot(dv.get())); check_hresult(dc->Commit());

        WindowPicture grab(dev.get(), win, 4);
        RECT at{}; HANDLE evs[2] = {w.quit, grab.ready.get()};
        for (;;) {
            DWORD r = MsgWaitForMultipleObjects(2, evs, FALSE, INFINITE, QS_ALLINPUT);
            if (r != WAIT_OBJECT_0 + 1 && r != WAIT_OBJECT_0 + 2) break;
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
            if (r == WAIT_OBJECT_0 + 2) continue;
            auto f = grab.newest();
            if (!f) continue;
            const RECT cl = grab.client(); RECT src = cam_source(cl, part);
            const LONG edge = ((cl.bottom - cl.top) * 3 + 540) / 1080; InflateRect(&src, edge, edge);  // the hole in the drawn frame is that much bigger
            IntersectRect(&src, &src, &cl);
            RECT to = src; POINT o{0, 0}; ClientToScreen(win, &o); OffsetRect(&to, o.x - cl.left, o.y - cl.top);
            const LONG W = to.right - to.left, H = to.bottom - to.top;
            if (W < 16 || H < 16) { f.Close(); continue; }
            if (W != at.right - at.left || H != at.bottom - at.top) check_hresult(sc->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0));
            com_ptr<ID3D11Texture2D> back; check_hresult(sc->GetBuffer(0, IID_PPV_ARGS(back.put())));
            filter.draw(dev.get(), ctx.get(), grab.texture(f).get(), src, back.get(), g_look);
            check_hresult(sc->Present(0, 0)); f.Close();
            if (!EqualRect(&to, &at)) { at = to; SetWindowPos(h, HWND_TOPMOST, to.left, to.top, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW); }
        }
    }
};

//////////////////////////////////////////////////////////// sound

// Windows records "the game and its child processes", and WebView2 (Discord's voices) is a child of the game. In
// tests its sound was NOT in that recording, a plain child process's sound was, so both are handled: the WebView2
// processes are recorded too, and if their sound is found in the game's recording it is subtracted. Both come from
// the same mixer packets, so that is exact once the packets are lined up (timestamps give +-1 packet, the
// correlation finds the right one). Not sure = silence instead of an echo.
struct EchoCut {
    static const int K = 7, MID = 3;                    // tries packets i-3 .. i+3
    enum { UNSURE = -1, ABSENT = -2 };                  // else: which of the K packets is in the mix
    std::map<long long, Packet> ref; double num[K] = {}, den[K] = {}, mixe = 0; int state = UNSURE;
    static bool silent(const Packet& p) { for (float v : p.s) if (v != 0) return false; return true; }

    // One packet of the game's recording; needs ref up to i + MID. Returns it without the pages' sound.
    Packet cut(long long i, const Packet& mix) {
        bool quiet = true, whole = true; const Packet* r[K];
        for (int k = 0; k < K; k++) {
            auto it = ref.find(i + k - MID); r[k] = it == ref.end() ? nullptr : &it->second;
            if (!r[k]) whole = false; else if (!silent(*r[k])) quiet = false;
        }
        ref.erase(ref.begin(), ref.lower_bound(i - MID));
        if (whole && quiet) return mix;
        Packet out{};
        if (!whole) return out;
        mixe *= 0.98;
        for (float v : mix.s) mixe += v * v;
        int best = 0; double fit[K], most = 0;                    // 1 = this packet is in the mix, 0 = unrelated
        for (int k = 0; k < K; k++) {
            num[k] *= 0.98; den[k] *= 0.98;
            for (int j = 0; j < SND_N * 2; j++) { num[k] += (double)mix.s[j] * r[k]->s[j]; den[k] += (double)r[k]->s[j] * r[k]->s[j]; }
            fit[k] = num[k] / (den[k] + 1e-20);
            if (fit[k] > fit[best]) best = k;
            if (den[k] > most) most = den[k];
        }
        double loud = most / (mixe + 1e-20);
        if (loud > 0.02) {                              // loud enough against the game to judge
            if (state >= 0 && fit[state] < 0.5) state = UNSURE;
            if (state == ABSENT && fit[best] > 0.5) state = UNSURE;
            if (state == UNSURE && fit[best] > 0.7 && fit[best] < 1.3) state = best;
            if (state == UNSURE && fit[best] < 0.2 && ++calm > 20) state = ABSENT;
            if (state != UNSURE || fit[best] >= 0.2) calm = 0;
        }
        if (state >= 0) for (int j = 0; j < SND_N * 2; j++) out.s[j] = mix.s[j] - r[state]->s[j];
        else if (state == ABSENT || loud < 0.001) out = mix;
        return out;
    }
    int calm = 0;
};

struct Loopback {  // everything one process tree plays, in 10 ms packets numbered by time
    struct Done : winrt::implements<Done, IActivateAudioInterfaceCompletionHandler> {
        winrt::handle ev{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
        STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) noexcept override { SetEvent(ev.get()); return S_OK; }
    };
    winrt::com_ptr<IAudioClient> c; winrt::com_ptr<IAudioCaptureClient> cc;
    long long last = -1; double phase = 0;

    void open(DWORD pid, HANDLE ready) {
        AUDIOCLIENT_ACTIVATION_PARAMS a{}; a.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        a.ProcessLoopbackParams = {pid, PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE};
        PROPVARIANT v{}; v.vt = VT_BLOB; v.blob.cbSize = sizeof a; v.blob.pBlobData = (BYTE*)&a;
        auto done = winrt::make_self<Done>(); winrt::com_ptr<IActivateAudioInterfaceAsyncOperation> op;
        winrt::check_hresult(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &v, done.get(), op.put()));
        if (WaitForSingleObject(done->ev.get(), 5000) != WAIT_OBJECT_0) winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        HRESULT hr = E_FAIL; winrt::com_ptr<IUnknown> u;
        winrt::check_hresult(op->GetActivateResult(&hr, u.put())); winrt::check_hresult(hr);
        c = u.as<IAudioClient>();
        WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0};
        winrt::check_hresult(c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 2000000, 0, &f, nullptr));
        winrt::check_hresult(c->SetEventHandle(ready));
        winrt::check_hresult(c->GetService(__uuidof(IAudioCaptureClient), cc.put_void()));
    }

    template <class F> void pump(F each) {
        UINT32 n = 0;
        while (SUCCEEDED(cc->GetNextPacketSize(&n)) && n) {
            BYTE* b; DWORD fl; UINT64 pos, q;
            if (FAILED(cc->GetBuffer(&b, &n, &fl, &pos, &q))) return;
            // ponytail: only whole 10 ms packets (what process loopback delivers at 48 kHz); re-chunk if a PC differs
            if (n != SND_N) { cc->ReleaseBuffer(n); winrt::throw_hresult(E_NOTIMPL); }
            double t = q / 100000.0;  // 10 ms units
            if (last < 0) { last = (long long)(t + 0.5) - 1; phase = t - (last + 1); }
            double err = t - phase - (last + 1);           // 0 = the next packet in line
            last += err > 0.75 ? 1 + (long long)(err + 0.5) : 1;
            if (err > -0.75 && err < 0.75) phase += err * 0.01;  // sound card clock drifts against QPC
            Packet p{};
            if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) memcpy(p.s, b, sizeof p.s);
            cc->ReleaseBuffer(n);
            each(last, p);
        }
    }
};

struct GameSound {
    Worker w; DWORD game = 0, pages = 0, tid = 0; cam_log_fn log = nullptr;
    std::mutex mx; std::deque<Packet> out;

    void start(DWORD game_pid, DWORD webview_pid, DWORD notify, cam_log_fn l) {
        game = game_pid; pages = webview_pid; tid = notify; log = l; out.clear();
        w.start([](void* p) -> DWORD { ((GameSound*)p)->run(); return 0; }, this);
    }
    void stop() { w.stop(); out.clear(); }

    void run() {
        winrt::init_apartment();
        try { loop(); }
        catch (const winrt::hresult_error& e) {
            char b[120]; sprintf_s(b, "browser: game audio failed (0x%08X)", (unsigned)e.code()); log(b);
        }
        winrt::uninit_apartment();
    }
    void loop() {
        winrt::handle r1{CreateEventW(nullptr, FALSE, FALSE, nullptr)}, r2{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
        Loopback a, b; EchoCut cut; std::deque<std::pair<long long, Packet>> q;
        a.open(game, r1.get()); b.open(pages, r2.get());
        winrt::check_hresult(b.c->Start()); winrt::check_hresult(a.c->Start());
        HANDLE evs[3] = {w.quit, r1.get(), r2.get()};
        while (WaitForMultipleObjects(3, evs, FALSE, INFINITE) != WAIT_OBJECT_0) {
            b.pump([&](long long i, const Packet& p) { cut.ref[i] = p; });
            a.pump([&](long long i, const Packet& p) { q.push_back({i, p}); });
            bool any = false;
            // Wait for the pages' packets; if they stop coming for 200 ms, cut() gives silence.
            while (!q.empty() && (b.last >= q.front().first + EchoCut::MID || q.size() > 20)) {
                Packet p = cut.cut(q.front().first, q.front().second); q.pop_front();
                std::lock_guard lk(mx); out.push_back(p); any = true;
                if (out.size() > 50) out.pop_front();
            }
            if (any) PostThreadMessageW(tid, WM_CAM_SOUND, 0, 0);
        }
        a.c->Stop(); b.c->Stop();
    }
};

//////////////////////////////////////////////////////////// microphones

static std::vector<std::wstring> mic_names() {
    std::vector<std::wstring> r;
    winrt::com_ptr<IMMDeviceEnumerator> e; winrt::com_ptr<IMMDeviceCollection> all; UINT n = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put())))) return r;
    if (FAILED(e->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, all.put())) || FAILED(all->GetCount(&n))) return r;
    for (UINT i = 0; i < n; i++) {
        winrt::com_ptr<IMMDevice> d; winrt::com_ptr<IPropertyStore> s; PROPVARIANT v{};
        if (SUCCEEDED(all->Item(i, d.put())) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, s.put())) &&
            SUCCEEDED(s->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) r.push_back(v.pwszVal);
        PropVariantClear(&v);
    }
    return r;
}

// Asks Windows, not the page: is a child process of `browser` (WebView2's audio service) recording right now?
static bool mic_in_use(DWORD browser) {
    std::vector<DWORD> kids{browser};
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{sizeof pe};
    if (s != INVALID_HANDLE_VALUE) {
        for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe)) if (pe.th32ParentProcessID == browser) kids.push_back(pe.th32ProcessID);
        CloseHandle(s);
    }
    winrt::com_ptr<IMMDeviceEnumerator> e; winrt::com_ptr<IMMDeviceCollection> all; UINT n = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put())))) return true;
    if (FAILED(e->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, all.put())) || FAILED(all->GetCount(&n))) return true;
    for (UINT i = 0; i < n; i++) {
        winrt::com_ptr<IMMDevice> d; winrt::com_ptr<IAudioSessionManager2> m; winrt::com_ptr<IAudioSessionEnumerator> ss; int k = 0;
        if (FAILED(all->Item(i, d.put())) || FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, m.put_void())) ||
            FAILED(m->GetSessionEnumerator(ss.put())) || FAILED(ss->GetCount(&k))) continue;
        for (int j = 0; j < k; j++) {
            winrt::com_ptr<IAudioSessionControl> c; AudioSessionState st; DWORD pid = 0;
            if (FAILED(ss->GetSession(j, c.put())) || FAILED(c->GetState(&st)) || st != AudioSessionStateActive) continue;
            if (auto c2 = c.try_as<IAudioSessionControl2>(); c2 && SUCCEEDED(c2->GetProcessId(&pid)))
                for (DWORD x : kids) if (x == pid) return true;
        }
    }
    return false;
}

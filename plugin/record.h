// Records the viewfinder as MP4: 30 pictures a second (H.264) with the game's own sound (AAC). Uses camera.h's sources on its own thread, so
// the plugin's thread never waits for the encoder. Tells the plugin: WM_REC_ON = the first picture is in, WM_REC_DONE = ended (see ok).
#pragma once
#include "camera.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>
#include <delayimp.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

static const UINT WM_REC_ON = WM_APP + 3, WM_REC_DONE = WM_APP + 4;
static const int REC_SECONDS = 60;                // the script's bar is as long

struct Recorder {
    Worker w; HWND win = nullptr; int part = CAM_TALL; DWORD pages = 0, tid = 0; UINT32 quality = 0; std::wstring path; cam_log_fn log = nullptr;
    std::atomic<bool> ok{false};                  // after WM_REC_DONE: the file is complete

    void start(HWND game, int which, UINT32 how_good, DWORD webview_pid, const std::wstring& file, DWORD notify, cam_log_fn l) {
        win = game; part = which; quality = how_good; pages = webview_pid; path = file; tid = notify; log = l; ok = false;
        w.start([](void* p) -> DWORD { ((Recorder*)p)->run(); return 0; }, this);
    }
    void end() { if (w.running()) SetEvent(w.quit); }  // WM_REC_DONE follows
    void stop() { w.stop(); }                          // waits until the file is closed

    // MP4 with stream 0 = H.264 from RGB32, stream 1 = AAC from 48 kHz 16 bit stereo. hw = the graphics card's encoder.
    // quality 1 to 100: calm pictures need few bits, so files are about a quarter of what a fixed 12 Mbit/s makes and look the same.
    static winrt::com_ptr<IMFSinkWriter> open(const wchar_t* file, UINT32 W, UINT32 H, UINT32 quality, bool hw) {
        const UINT32 bits = quality < 70 ? 4000000 : 12000000;  // only for encoders that cannot do quality
        winrt::com_ptr<IMFSinkWriter> s; winrt::com_ptr<IMFAttributes> a, q; DWORD vs, as;
        winrt::check_hresult(MFCreateAttributes(a.put(), 1)); a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hw);
        winrt::check_hresult(MFCreateSinkWriterFromURL(file, nullptr, a.get(), s.put()));
        auto video = [&](const GUID& sub) {
            auto t = type(MFMediaType_Video, sub);
            t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); MFSetAttributeSize(t.get(), MF_MT_FRAME_SIZE, W, H);
            MFSetAttributeRatio(t.get(), MF_MT_FRAME_RATE, CAM_FPS, 1); MFSetAttributeRatio(t.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            return t;
        };
        auto audio = [&](const GUID& sub) {
            auto t = type(MFMediaType_Audio, sub);
            t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            return t;
        };
        auto vo = video(MFVideoFormat_H264), vi = video(MFVideoFormat_RGB32), ao = audio(MFAudioFormat_AAC), ai = audio(MFAudioFormat_PCM);
        vo->SetUINT32(MF_MT_AVG_BITRATE, bits); vo->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        vo->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); vo->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);  // what the converter makes; else some players guess wrong
        vo->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); vo->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        vi->SetUINT32(MF_MT_DEFAULT_STRIDE, W * 4);  // top row first
        ao->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
        ai->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); ai->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 48000 * 4);
        winrt::check_hresult(s->AddStream(vo.get(), &vs)); winrt::check_hresult(s->AddStream(ao.get(), &as));
        winrt::check_hresult(MFCreateAttributes(q.put(), 6));
        q->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality); q->SetUINT32(CODECAPI_AVEncCommonQuality, quality);
        q->SetUINT32(CODECAPI_AVEncMPVGOPSize, CAM_FPS * 5);
        q->SetUINT32(CODECAPI_AVEncCommonMeanBitRate, bits); q->SetUINT32(CODECAPI_AVEncCommonMaxBitRate, bits * 3 / 2);
        q->SetUINT32(CODECAPI_AVEncCommonQualityVsSpeed, 100);
        if (FAILED(s->SetInputMediaType(vs, vi.get(), q.get()))) winrt::check_hresult(s->SetInputMediaType(vs, vi.get(), nullptr));
        winrt::check_hresult(s->SetInputMediaType(as, ai.get(), nullptr));
        winrt::check_hresult(s->BeginWriting());
        return s;
    }
    static void put(IMFSinkWriter* s, DWORD stream, const void* data, DWORD size, LONGLONG at, LONGLONG len) {
        winrt::com_ptr<IMFMediaBuffer> b; winrt::com_ptr<IMFSample> m; BYTE* p;
        winrt::check_hresult(MFCreateMemoryBuffer(size, b.put()));
        winrt::check_hresult(b->Lock(&p, nullptr, nullptr)); memcpy(p, data, size); b->Unlock(); b->SetCurrentLength(size);
        winrt::check_hresult(MFCreateSample(m.put())); m->AddBuffer(b.get()); m->SetSampleTime(at); m->SetSampleDuration(len);
        winrt::check_hresult(s->WriteSample(stream, m.get()));
    }

private:
    void run() {
        // Windows N has no Media Foundation (the two DLLs are loaded late for that reason)
        if (!LoadLibraryW(L"mfplat.dll") || !LoadLibraryW(L"mfreadwrite.dll")) log("camera: Windows has no Media Foundation, no video");
        else {
            winrt::init_apartment();
            try { winrt::check_hresult(MFStartup(MF_VERSION, MFSTARTUP_LITE)); loop(); }
            catch (const winrt::hresult_error& e) { char b[100]; sprintf_s(b, "camera: video failed (0x%08X)", (unsigned)e.code()); log(b); }
            MFShutdown(); winrt::uninit_apartment();
        }
        if (!ok) DeleteFileW(path.c_str());
        PostThreadMessageW(tid, WM_REC_DONE, 0, 0);
    }

    static winrt::com_ptr<IMFMediaType> type(const GUID& major, const GUID& sub) {
        winrt::com_ptr<IMFMediaType> t; winrt::check_hresult(MFCreateMediaType(t.put()));
        t->SetGUID(MF_MT_MAJOR_TYPE, major); t->SetGUID(MF_MT_SUBTYPE, sub);
        return t;
    }
    void loop() {
        MSG msg; PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // the sources need our message queue
        struct Sources { Camera cam; GameSound snd; ~Sources() { cam.stop(); snd.stop(); } } src;
        src.cam.start(win, part, GetCurrentThreadId(), log);
        if (pages) src.snd.start(GetCurrentProcessId(), pages, GetCurrentThreadId(), log);
        const UINT32 W = src.cam.W, H = src.cam.H;

        winrt::com_ptr<IMFSinkWriter> s; DWORD vs = 0, as = 1;
        try { s = open(path.c_str(), W, H, quality, true); }
        catch (const winrt::hresult_error&) { log("camera: no video encoder on the graphics card, Windows' own is used"); s = open(path.c_str(), W, H, quality, false); }

        // Both tracks follow one clock that starts with the first picture: a late picture is repeated, missing sound is silence.
        const ULONGLONG born = GetTickCount64(); LONGLONG freq, t0 = 0, now; QueryPerformanceFrequency((LARGE_INTEGER*)&freq);
        std::vector<BYTE> pic(CAM_BYTES); std::vector<short> pcm; LONGLONG frames = 0, samples = 0;
        auto sound = [&](LONGLONG upto) {  // sound until sample `upto`; it arrives about 40 ms late
            pcm.clear();
            {
                std::lock_guard lk(src.snd.mx);
                for (; !src.snd.out.empty(); src.snd.out.pop_front())
                    if (samples + (LONGLONG)pcm.size() / 2 < upto + 2400)  // else too much: a backlog
                        for (float v : src.snd.out.front().s) pcm.push_back((short)(v > 1 ? 32767 : v < -1 ? -32767 : v * 32767));
            }
            LONGLONG have = samples + pcm.size() / 2;
            if (have < upto - 9600) pcm.resize(pcm.size() + 2 * (size_t)(upto - 2400 - have));
            if (pcm.empty()) return;
            put(s.get(), as, pcm.data(), (DWORD)pcm.size() * 2, samples * 10000000 / 48000, (LONGLONG)pcm.size() / 2 * 10000000 / 48000);
            samples += pcm.size() / 2;
        };
        for (bool more = true; more;) {
            more = MsgWaitForMultipleObjects(1, &w.quit, FALSE, 5, QS_POSTMESSAGE) != WAIT_OBJECT_0;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {}
            { std::lock_guard lk(src.cam.mx); if (src.cam.fresh) { pic = src.cam.pic; src.cam.fresh = false; if (!t0) t0 = -1; } }
            QueryPerformanceCounter((LARGE_INTEGER*)&now);
            if (t0 <= 0) {  // wait for the first picture, and up to 0.8 s for the sound
                bool heard; { std::lock_guard lk(src.snd.mx); heard = !src.snd.out.empty(); src.snd.out.clear(); }
                if (GetTickCount64() - born > 4000 && !t0) { log("camera: no picture for the video"); return; }
                if (!t0 || (pages && !heard && GetTickCount64() - born < 800)) continue;
                t0 = now; PostThreadMessageW(tid, WM_REC_ON, 0, 0);
            }
            for (LONGLONG due = (now - t0) * CAM_FPS / freq + 1; frames < due && frames < REC_SECONDS * CAM_FPS; frames++)
                put(s.get(), vs, pic.data(), CAM_BYTES, frames * 10000000 / CAM_FPS, 10000000 / CAM_FPS);
            sound((now - t0) * 48000 / freq);
            if (frames >= REC_SECONDS * CAM_FPS) more = false;
        }
        src.cam.stop(); src.snd.stop();
        if (!frames) return;
        if (LONGLONG gap = frames * 48000 / CAM_FPS - samples; gap > 0) {
            pcm.assign(2 * (size_t)gap, 0); put(s.get(), as, pcm.data(), (DWORD)pcm.size() * 2, samples * 10000000 / 48000, gap * 10000000 / 48000);
        }
        winrt::check_hresult(s->Finalize());
        ok = true;
    }
};

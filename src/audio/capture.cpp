// MuseSound3DBox — capture.cpp
// WASAPI process-loopback capture of Spotify. See capture.h for sources.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "capture.h"

#include <audioclient.h>
#include <audioclientactivationparams.h>  // AUDIOCLIENT_ACTIVATION_PARAMS, PROCESS_LOOPBACK_MODE_*, VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK (Custom Radio spotify_capture.cpp includes this; without it MSVC C2065/C2146 on 'ap' in open_loopback)
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl.h>
#include <wrl/client.h>
#include <shellapi.h>  // ShellExecuteW (v0.2 auto-start)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <tlhelp32.h>
#include <vector>

#include <initguid.h>  // VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK needs this

using Microsoft::WRL::ComPtr;

namespace glsb {
namespace {

// 7.1 channel mask (vi_radio beat.rs: MASK_7_1 = 0x63f). Only FL/FR are used.
constexpr uint32_t kMask71 = 0x63f;
constexpr uint32_t kMaskStereo = 0x3;
constexpr int kRate = 48000;

bool is_spotify_exe(const wchar_t* name) {
    return name && _wcsicmp(name, L"Spotify.exe") == 0;
}

std::string hr_str(HRESULT hr) {
    char buf[32];
    snprintf(buf, sizeof buf, "0x%08lx", static_cast<unsigned long>(hr));
    return buf;
}

// Async activation completion handler — WRL RuntimeClass + FtmBase, copied
// from Custom Radio's spotify_capture.cpp (vi_radio implements IAgileObject
// directly). The handler MUST be agile: our first version hand-rolled
// IUnknown only, and every activation failed with 0x8000000E
// (E_ILLEGAL_METHOD_CALL) — Microsoft Learn lists exactly that error for
// ActivateAudioInterfaceAsync when the completion handler is not
// implemented on an agile object (aggregating a free-threaded marshaler).
// The in-game log (2026-12-26 23:45-23:50) showed the failure repeating
// every 2 s for the Spotify pid, while everything else (init, cmd 9
// activation, spatial tracking to 30.6 m) worked.
struct Activation
    : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                   Microsoft::WRL::FtmBase,
                                   IActivateAudioInterfaceCompletionHandler> {
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT hr = E_FAIL;
    ComPtr<IAudioClient> client;
    ~Activation() { if (done) CloseHandle(done); }
    STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation* op) override {
        ComPtr<IUnknown> unk;
        HRESULT ahr = E_FAIL;
        hr = op->GetActivateResult(&ahr, &unk);
        if (SUCCEEDED(hr)) hr = ahr;
        if (SUCCEEDED(hr)) hr = unk.As(&client);
        SetEvent(done);
        return S_OK;
    }
};

}  // namespace

// v0.2: auto-start. "spotify:" is the URI scheme registered by the
// Spotify installer; ShellExecuteW opens (or brings forward) the app.
// SW_SHOWNOACTIVATE so the game keeps the keyboard focus. A failure is
// only logged: the capture thread retries every 2 s (thread_main).
bool SpotifyCapture::ensure_spotify_running() {
    if (find_spotify_root_pid() != 0) return true;
    if (log_) log_->write("spotifybox: Spotify nao esta rodando; tentando abrir (spotify:)");
    HINSTANCE r = ShellExecuteW(nullptr, L"open", L"spotify:", nullptr, nullptr,
                                SW_SHOWNOACTIVATE);
    const bool ok = reinterpret_cast<INT_PTR>(r) > 32;
    if (log_) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "spotifybox: abrir Spotify %s (ShellExecuteW=%d)",
                      ok ? "ok" : "FALHOU",
                      static_cast<int>(reinterpret_cast<INT_PTR>(r)));
        log_->write(buf);
    }
    return ok;
}

uint32_t SpotifyCapture::find_spotify_root_pid() {
    // vi_radio beat.rs spotify_root(): the Spotify.exe whose parent is not
    // a Spotify.exe (its process tree holds the audio).
    struct Proc { uint32_t pid, parent; };
    std::vector<Proc> procs;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (is_spotify_exe(pe.szExeFile))
            procs.push_back({pe.th32ProcessID, pe.th32ParentProcessID});
    }
    CloseHandle(snap);
    for (const auto& p : procs) {
        bool has_spotify_parent = false;
        for (const auto& q : procs) has_spotify_parent |= (q.pid == p.parent);
        if (!has_spotify_parent) return p.pid;
    }
    return 0;
}

bool SpotifyCapture::spotify_running() {
    return find_spotify_root_pid() != 0;
}

uint32_t SpotifyCapture::spotify_pid() {
    return find_spotify_root_pid();
}

bool SpotifyCapture::start(const Config& config, const std::wstring& dll_dir,
                           CaptureSink sink, Logger* log) {
    if (running_.load()) return true;
    config_ = config;
    dll_dir_ = dll_dir;
    sink_ = std::move(sink);
    log_ = log;
    mixer_file_ = dll_dir_ + L"\\MuseSound3DBox.mixer";
    stop_.store(false);
    // If a previous run crashed while ducked, the mixer file holds the
    // original volume: restore it now before starting (vi_radio pattern).
    restore_mixer();
    thread_ = std::thread(&SpotifyCapture::thread_main, this);
    // v0.1.1: keep the capture thread ahead of the game too, or the ring
    // starves whenever the game hogs the CPU (same "cortando" as the audio
    // thread). Output thread is TIME_CRITICAL; capture is one step below.
    SetThreadPriority(thread_.native_handle(), THREAD_PRIORITY_ABOVE_NORMAL);
    running_.store(true);
    return true;
}

void SpotifyCapture::stop() {
    if (!running_.exchange(false)) return;
    stop_.store(true);
    if (thread_.joinable()) thread_.join();
    restore_mixer();
}

double SpotifyCapture::seconds_since_audio() const {
    const long long last = last_audio_ms_.load(std::memory_order_acquire);
    if (last <= 0) return -1.0;
    return (CarState::now_ms() - last) / 1000.0;
}

void SpotifyCapture::duck() {
    // Lower every Spotify session in the mixer to mixer_low and remember
    // the original volume (Custom Radio media_mixer_volume() pattern).
    // The loopback tap sits AFTER the per-app volume (vi_radio beat.rs):
    // setting the volume to 0 would silence the capture too, so we use
    // 0.0001 (-80 dB) and make it up with capture_gain_ = 1 / mixer_low.
    if (ducked_) return;
    ComPtr<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&en))))
        return;
    ComPtr<IMMDeviceCollection> devs;
    if (FAILED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devs))) return;
    UINT ndev = 0;
    devs->GetCount(&ndev);
    for (UINT d = 0; d < ndev; ++d) {
        ComPtr<IMMDevice> dev;
        if (FAILED(devs->Item(d, &dev))) continue;
        ComPtr<IAudioSessionManager2> mgr;
        if (FAILED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &mgr)))
            continue;
        ComPtr<IAudioSessionEnumerator> list;
        if (FAILED(mgr->GetSessionEnumerator(&list))) continue;
        int n = 0;
        list->GetCount(&n);
        for (int i = 0; i < n; ++i) {
            ComPtr<IAudioSessionControl> c;
            ComPtr<IAudioSessionControl2> c2;
            if (FAILED(list->GetSession(i, &c)) || FAILED(c.As(&c2))) continue;
            DWORD pid = 0;
            c2->GetProcessId(&pid);
            wchar_t path[MAX_PATH] = {};
            if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                DWORD len = MAX_PATH;
                QueryFullProcessImageNameW(h, 0, path, &len);  // 4th arg is PDWORD, not DWORD (MSVC error at 245,56)
                CloseHandle(h);
            }
            const wchar_t* name = wcsrchr(path, L'\\');
            if (!name || !is_spotify_exe(name + 1)) continue;
            ComPtr<ISimpleAudioVolume> vol;
            if (FAILED(c.As(&vol))) continue;
            float v = 0.f;
            vol->GetMasterVolume(&v);
            if (saved_volume_ < 0.f) {
                if (v <= config_.mixer_low * 2.f) {
                    // v0.2.3 (2026-12-27): Spotify already at/below our duck
                    // level — leftover from a crashed session, or the user
                    // zeroed it in the Windows mixer (Juan hit exactly this:
                    // Spotify silent on the headphone, volume at 0, while
                    // YouTube worked). Saving that as the "original" would
                    // restore silence forever. Recover the persisted value
                    // if it is sane, else assume full volume (1.0).
                    float recovered = -1.f;
                    FILE* rf = nullptr;
                    if (_wfopen_s(&rf, mixer_file_.c_str(), L"r, ccs=UTF-8") == 0 && rf) {
                        float fv = -1.f;
                        if (fwscanf(rf, L"%f", &fv) == 1) recovered = fv;
                        fclose(rf);
                    }
                    saved_volume_ = (recovered > config_.mixer_low * 2.f) ? recovered : 1.0f;
                    if (log_) {
                        char wbuf[192];
                        snprintf(wbuf, sizeof wbuf,
                                 "capture: AVISO Spotify ja estava abaixado (%.4f); original assumido %.2f — verifique o volume do Spotify no mixer do Windows",
                                 v, saved_volume_);
                        log_->write(wbuf);
                    }
                } else {
                    saved_volume_ = v;  // keep the FIRST value
                }
            }
            vol->SetMasterVolume(config_.mixer_low, nullptr);
        }
    }
    if (saved_volume_ >= 0.f) {
        // Persist the original volume (vi_radio saved_line): a crash must
        // not leave Spotify at 0.0001. Format: one line, the float.
        FILE* f = nullptr;
        if (_wfopen_s(&f, mixer_file_.c_str(), L"w, ccs=UTF-8") == 0 && f) {
            fwprintf(f, L"%.4f\n", saved_volume_);
            fclose(f);
        }
        capture_gain_.store(1.0f / config_.mixer_low, std::memory_order_release);
        ducked_ = true;
        if (log_) {
            char buf[128];
            snprintf(buf, sizeof buf, "capture: Spotify lowered to %.4f (was %.2f); capture gain x%.0f",
                     config_.mixer_low, saved_volume_, capture_gain_.load());
            log_->write(buf);
        }
    }
}

void SpotifyCapture::restore_mixer() {
    float saved = saved_volume_;
    if (saved < 0.f) {
        // Try the persisted file (previous run may have crashed while ducked).
        FILE* f = nullptr;
        if (_wfopen_s(&f, mixer_file_.c_str(), L"r, ccs=UTF-8") == 0 && f) {
            float v = -1.f;
            if (fwscanf(f, L"%f", &v) == 1) {
                // v0.2.3: a persisted value at duck level is not a real
                // original (it was saved while Spotify was already ducked
                // or zeroed) — restoring it would leave Spotify silent.
                saved = (v > config_.mixer_low * 2.f) ? v : 1.0f;
            }
            fclose(f);
        }
    }
    if (saved < 0.f) return;
    // Only restore sessions that are still at (or below) our low level:
    // if the user already turned Spotify back up, do not touch it.
    ComPtr<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&en))))
        return;
    ComPtr<IMMDeviceCollection> devs;
    if (FAILED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devs))) return;
    UINT ndev = 0;
    devs->GetCount(&ndev);
    for (UINT d = 0; d < ndev; ++d) {
        ComPtr<IMMDevice> dev;
        if (FAILED(devs->Item(d, &dev))) continue;
        ComPtr<IAudioSessionManager2> mgr;
        if (FAILED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &mgr)))
            continue;
        ComPtr<IAudioSessionEnumerator> list;
        if (FAILED(mgr->GetSessionEnumerator(&list))) continue;
        int n = 0;
        list->GetCount(&n);
        for (int i = 0; i < n; ++i) {
            ComPtr<IAudioSessionControl> c;
            ComPtr<IAudioSessionControl2> c2;
            if (FAILED(list->GetSession(i, &c)) || FAILED(c.As(&c2))) continue;
            DWORD pid = 0;
            c2->GetProcessId(&pid);
            wchar_t path[MAX_PATH] = {};
            if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                DWORD len = MAX_PATH;
                QueryFullProcessImageNameW(h, 0, path, &len);  // 4th arg is PDWORD, not DWORD (MSVC error at 245,56)
                CloseHandle(h);
            }
            const wchar_t* name = wcsrchr(path, L'\\');
            if (!name || !is_spotify_exe(name + 1)) continue;
            ComPtr<ISimpleAudioVolume> vol;
            if (FAILED(c.As(&vol))) continue;
            float v = 0.f;
            vol->GetMasterVolume(&v);
            if (v <= config_.mixer_low * 2.f) vol->SetMasterVolume(saved, nullptr);
        }
    }
    DeleteFileW(mixer_file_.c_str());
    saved_volume_ = -1.f;
    ducked_ = false;
    capture_gain_.store(1.0f, std::memory_order_release);
    if (log_) log_->write("capture: Spotify mixer volume restored");
}

void SpotifyCapture::thread_main() {
    // COM must be initialised on this thread (WASAPI is COM).
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool com_init = SUCCEEDED(hr);
    bool announced_no_spotify = false;
    while (!stop_.load(std::memory_order_acquire)) {
        const uint32_t pid = find_spotify_root_pid();
        if (!pid) {
            if (!announced_no_spotify && log_) {
                log_->write("capture: Spotify is not running; waiting (desktop app, not web player)");
                announced_no_spotify = true;
            }
            Sleep(1000);
            continue;
        }
        announced_no_spotify = false;
        // v0.3.1: abaixa o Spotify no mixer ASSIM que o processo aparece.
        // Antes o duck só acontecia dentro de open_loopback(), depois da
        // ativação + Start() — nesse intervalo o Spotify tocava alto no
        // aplicativo enquanto a caixa ficava muda ("só no aplicativo" no
        // primeiro início). duck() é idempotente (volta se já abaixou); a
        // chamada no fim de open_loopback() fica como reserva.
        duck();
        if (log_) {
            char buf[96];
            snprintf(buf, sizeof buf, "capture: capturing Spotify's audio (process tree of pid %lu)",
                     static_cast<unsigned long>(pid));
            log_->write(buf);
        }
        if (!open_loopback()) {
            Sleep(2000);  // retry: Spotify may still be starting up
            continue;
        }
        // open_loopback() returns only after the loop breaks (Spotify exit /
        // error / stop). Loop back to find Spotify again.
        close_loopback();
    }
    if (com_init) CoUninitialize();
}

bool SpotifyCapture::open_loopback() {
    // --- Activation (Custom Radio open_capture / vi_radio loopback_client) ---
    const uint32_t pid = find_spotify_root_pid();
    if (!pid) return false;
    AUDIOCLIENT_ACTIVATION_PARAMS ap{};
    ap.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    ap.ProcessLoopbackParams.TargetProcessId = pid;
    ap.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT pv{};
    pv.vt = VT_BLOB;
    pv.blob.cbSize = sizeof ap;
    pv.blob.pBlobData = reinterpret_cast<BYTE*>(&ap);
    auto handler = Microsoft::WRL::Make<Activation>();
    ComPtr<IActivateAudioInterfaceAsyncOperation> op;
    HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
                                             __uuidof(IAudioClient), &pv, handler.Get(), &op);
    if (FAILED(hr)) {
        if (log_) log_->write("capture: process loopback activation failed: " + hr_str(hr));
        return false;
    }
    if (WaitForSingleObject(handler->done, 5000) != WAIT_OBJECT_0) {
        if (log_) log_->write("capture: process loopback activation timed out");
        return false;
    }
    if (FAILED(handler->hr) || !handler->client) {
        if (log_) log_->write("capture: process loopback activation failed: " + hr_str(handler->hr));
        return false;
    }
    ComPtr<IAudioClient> client = handler->client;

    // --- Format: try 7.1 float first, then stereo (vi_radio beat.rs order) ---
    // 7.1: Windows hands us the front pair unchanged; asking stereo on an
    // 8-channel device folds the channels down and lowers the level.
    struct Layout { WORD channels; DWORD mask; };
    const Layout layouts[2] = {{8, kMask71}, {2, kMaskStereo}};
    ComPtr<IAudioCaptureClient> cap;
    HANDLE event = nullptr;
    WORD channels = 2;
    bool opened = false;
    for (const auto& lay : layouts) {
        WAVEFORMATEXTENSIBLE wf{};
        wf.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        wf.Format.nChannels = lay.channels;
        wf.Format.nSamplesPerSec = kRate;
        wf.Format.wBitsPerSample = 32;
        wf.Format.nBlockAlign = lay.channels * 4;
        wf.Format.nAvgBytesPerSec = kRate * wf.Format.nBlockAlign;
        wf.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        wf.Samples.wValidBitsPerSample = 32;
        wf.dwChannelMask = lay.mask;
        wf.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        // NOTE: AUDCLNT_STREAMFLAGS_EVENTCALLBACK is REQUIRED for the
        // SetEventHandle call below — without it SetEventHandle fails and
        // open_loopback() retries forever. vi_radio's beat.rs passes
        // LOOPBACK | EVENTCALLBACK | AUTOCONVERTPCM; our first version
        // omitted EVENTCALLBACK and the in-game log (2026-12-26 23:56)
        // showed "capture: SetEventHandle failed" on every retry after
        // the FtmBase fix made activation succeed.
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                    AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,
                                2000000, 0,
                                reinterpret_cast<WAVEFORMATEX*>(&wf), nullptr);
        if (SUCCEEDED(hr)) {
            if (SUCCEEDED(client->GetService(IID_PPV_ARGS(&cap)))) {
                channels = lay.channels;
                opened = true;
                break;
            }
        }
        // NOTE: IAudioClient::Initialize can only be called once per client;
        // a failed layout means re-activating, which the caller does by
        // retrying open_loopback() (see the retry loop in thread_main).
        // In practice the first layout (7.1) succeeds on Windows 11.
        if (log_) {
            char buf[128];
            snprintf(buf, sizeof buf, "capture: layout %u ch failed (%s), retrying",
                     lay.channels, hr_str(hr).c_str());
            log_->write(buf);
        }
        return false;
    }
    if (!opened) return false;

    event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event || FAILED(client->SetEventHandle(event))) {
        if (log_) log_->write("capture: SetEventHandle failed");
        if (event) CloseHandle(event);
        return false;
    }
    if (FAILED(client->Start())) {
        if (log_) log_->write("capture: IAudioClient::Start failed");
        CloseHandle(event);
        return false;
    }

    duck();  // only now, with audio flowing, lower Spotify in the mixer
    if (log_) {
        char buf[96];
        snprintf(buf, sizeof buf, "capture: loopback open (%u ch, 48 kHz float)", channels);
        log_->write(buf);
    }

    // --- Capture loop: event-driven GetBuffer, front pair only ---
    std::vector<float> stereo;
    stereo.reserve(4096 * 2);
    bool logged_audio = false;
    while (!stop_.load(std::memory_order_acquire)) {
        if (WaitForSingleObject(event, 500) != WAIT_OBJECT_0) {
            // Spotify process gone? Check cheaply every wake.
            HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
            if (proc) {
                const bool exited = WaitForSingleObject(proc, 0) == WAIT_OBJECT_0;
                CloseHandle(proc);
                if (exited) {
                    if (log_) log_->write("capture: Spotify exited");
                    break;
                }
            }
            continue;
        }
        UINT32 frames = 0;
        BYTE* data = nullptr;
        DWORD flags = 0;
        hr = cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
        if (FAILED(hr)) {
            if (log_) log_->write("capture: GetBuffer failed: " + hr_str(hr));
            break;
        }
        if (frames > 0 && data && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
            const float* in = reinterpret_cast<const float*>(data);
            const float gain = capture_gain_.load(std::memory_order_acquire);
            stereo.resize(static_cast<size_t>(frames) * 2);
            bool any = false;
            for (UINT32 i = 0; i < frames; ++i) {
                // Front pair: channels 0/1 in both the 7.1 and stereo layouts.
                float l = in[static_cast<size_t>(i) * channels + 0] * gain;
                float r = in[static_cast<size_t>(i) * channels + 1] * gain;
                if (!std::isfinite(l)) l = 0.f;
                if (!std::isfinite(r)) r = 0.f;
                if (l != 0.f || r != 0.f) any = true;
                stereo[i * 2 + 0] = l;
                stereo[i * 2 + 1] = r;
            }
            if (any) {
                heard_audio_.store(true, std::memory_order_release);
                last_audio_ms_.store(CarState::now_ms(), std::memory_order_release);
                if (!logged_audio && log_) {
                    log_->write("capture: audio flowing from Spotify");
                    logged_audio = true;
                }
            }
            if (sink_) sink_(stereo.data(), frames);
        }
        cap->ReleaseBuffer(frames);
    }

    client->Stop();
    CloseHandle(event);
    return true;  // caller loops back to find Spotify again
}

void SpotifyCapture::close_loopback() {
    // open_loopback() owns and releases its COM objects before returning;
    // this is kept for symmetry / future use. The mixer is NOT restored
    // here: Spotify may restart immediately, and restore_mixer() runs on
    // stop() and on the next start().
}

}  // namespace glsb

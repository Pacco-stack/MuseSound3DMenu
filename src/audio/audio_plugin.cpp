// MuseSound3DBox — plugin.cpp
// VISE plugin entry points + glue: ms3d:car / ms3d:cmd in, ms3d:beat /
// ms3d:status out. v0.3.0: the MP3 engine lives inside this plugin
// (src/mp3/); the .luau v5 speaks ms3d:* — the old glmusic:* protocol
// (cmd 0/4/5-8/9) is gone, and GraveLivreMusic.asi is no longer used.
// Architecture (MP3-ENGINE-PLAN.md §3):
//   Spotify desktop --WASAPI process loopback--> ring --+
//   MuseSound3D-Musicas/ --minimp3 decode-ahead--> player --+-> DSP
//   (ms3d:car) -> WinMM waveOut. One ring, one DSP, one audio thread;
//   a single active source (Spotify XOR MP3); switching drains the ring.
//   No game hooks, no station clone, no game-memory reads: audio never
//   passes through the cabin radio emitter.
// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <vise.hpp>

#include <algorithm>  // std::clamp (plugin.cpp:257) — MSVC C3861 without it
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>  // v0.3.8: wcscmp na busca da janela do Spotify
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "beat.h"
#include "capture.h"
#include "common.h"
#include "config.h"
#include "dsp.h"
#include "log.h"
#include "mp3/library.h"
#include "mp3/player.h"
#include "output.h"
#include "spotify_cmd.h"    // v0.3.8: decisão pura de Tocar/Pausar (testável)
#include "status_payload.h"  // v0.3.8: JSON de ms3d:status/notice (testável)
#include "menu_f6.h"         // v0.3.9: decisão pura do bind F4→F6 (testável)
#include "nav_filter.h"      // v0.3.13: filtro de teclas de navegação do ImGui

namespace {

// --- Unbuffered diagnostic log -------------------------------------------
// WriteFile + FlushFileBuffers straight to disk: survives a __fastfail in
// a way CRT stdio (fputs/fflush) may not if the crash corrupts CRT state.
// The .diag file lives next to the .asi; the workflow uploads it always.
void diag_write(const std::wstring& dir, const char* msg) {
    if (dir.empty() || !msg) return;
    std::wstring path = dir + L"\\MuseSound3DBox.diag";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string line = std::string(msg) + "\n";
    DWORD written = 0;
    WriteFile(f, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    FlushFileBuffers(f);
    CloseHandle(f);
}

using namespace glsb;

// --- v0.3.8 (portado da v0.3.5): tecla de mídia DIRETO na janela do Spotify ---
// O SendInput global (VK_MEDIA_PLAY_PAUSE) vai para a sessão de mídia
// ATIVA do Windows — no teste v0.3.7, o YouTube do navegador estava
// aberto JUNTO com o Spotify e a tecla foi para ele: o Tocar mandou a
// tecla 4x (retries 1/3, 2/3, 3/3) e o áudio nunca veio (audio=nao em
// todas as linhas de status depois da primeira). Cada retry do tick
// alternava o YouTube. Postar WM_APPCOMMAND na janela do processo
// Spotify.exe entrega a tecla SÓ a ele — é o mecanismo que o Windows
// usa para entregar a tecla à janela em foco; o Spotify trata
// APPCOMMAND_MEDIA_* na janela principal (classe SpotifyMainWindow).
// Sem janela do Spotify, o fallback é a tecla global (comportamento
// antigo, com aviso no log).
// SMTC (Play/Pause ABSOLUTO por sessão) foi reavaliado e NÃO implementado:
// ~250 linhas de ABI WinRT não compiláveis nem testáveis nesta VM; um
// nome de interface errado quebra o build no GitHub. Ver spotify_cmd.h.
// SMTC fica para uma fase futura (junto com o nome da faixa).
int app_command_for_vk(WORD vk) {
    switch (vk) {
        case VK_MEDIA_PLAY_PAUSE: return APPCOMMAND_MEDIA_PLAY_PAUSE;    // 14
        case VK_MEDIA_NEXT_TRACK: return APPCOMMAND_MEDIA_NEXTTRACK;     // 11
        case VK_MEDIA_PREV_TRACK: return APPCOMMAND_MEDIA_PREVIOUSTRACK;  // 12
        default: return 0;
    }
}

struct FindSpotifyWindowCtx {
    DWORD pid;
    HWND by_class = nullptr;  // SpotifyMainWindow
    HWND visible = nullptr;   // primeira top-level visível
    HWND any = nullptr;       // primeira top-level (mesmo oculta)
};

BOOL CALLBACK find_spotify_window_cb(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<FindSpotifyWindowCtx*>(lParam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;  // só top-level
    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    if (std::wcscmp(cls, L"SpotifyMainWindow") == 0) {
        ctx->by_class = hwnd;
        return FALSE;  // achou a principal — para
    }
    if (ctx->any == nullptr) ctx->any = hwnd;
    if (ctx->visible == nullptr && IsWindowVisible(hwnd)) ctx->visible = hwnd;
    return TRUE;
}

constexpr const char* kPluginName = "MuseSound3DBox";
constexpr const char* kVersion = "0.3.15";
constexpr const char* kAuthor = "Muse/Juan (GPL-3.0, see README-BUILD.md)";

// Single active source (Spotify XOR MP3). Stored as int for std::atomic.
enum class Source : int { none = 0, spotify = 1, mp3 = 2 };

// --- Tiny JSON parsers ----------------------------------------------------
// VISE delivers the .luau table as a JSON object, e.g.
//   {"inside":0,"distance":312,"lid":100,"pan":-12,"rear":40,"source":"mp3"}
// No JSON library is bundled with the VISE SDK, and these payloads have a
// fixed shape, so a key search is enough. Returns false if no field parses.
bool json_int(std::string_view json, const char* key, int& out) {
    const std::string needle = std::string("\"") + key + "\"";
    const size_t at = json.find(needle);
    if (at == std::string_view::npos) return false;
    const size_t colon = json.find(':', at + needle.size());
    if (colon == std::string_view::npos) return false;
    size_t i = colon + 1;
    while (i < json.size() && (json[i] == ' ' || json[i] == '\t')) ++i;
    if (i >= json.size()) return false;
    char* end = nullptr;
    const long v = std::strtol(json.data() + i, &end, 10);
    if (end == json.data() + i) return false;
    out = static_cast<int>(v);
    return true;
}

// Extracts a short string field: {"action":"pause"} -> "pause".
// Same key-search approach as json_int (no JSON library bundled).
bool json_str(std::string_view json, const char* key, char* out, size_t cap) {
    const std::string needle = std::string("\"") + key + "\"";
    const size_t at = json.find(needle);
    if (at == std::string_view::npos) return false;
    const size_t colon = json.find(':', at + needle.size());
    if (colon == std::string_view::npos) return false;
    size_t i = colon + 1;
    while (i < json.size() && (json[i] == ' ' || json[i] == '\t')) ++i;
    if (i >= json.size() || json[i] != '"') return false;
    const size_t begin = i + 1;
    const size_t end = json.find('"', begin);
    if (end == std::string_view::npos || end - begin >= cap) return false;
    std::memcpy(out, json.data() + begin, end - begin);
    out[end - begin] = '\0';
    return true;
}

// (json_escape vive em status_payload.h — v0.3.7: o payload de
// ms3d:status é montado lá, num só lugar testado.)

struct Plugin {
    vise::Host host{};
    vise_handle_t tick_handle{};
    vise_handle_t car_handle{};
    vise_handle_t cmd_handle{};      // v0.3.0: "ms3d:cmd" subscription
    vise_handle_t spotify_handle{};  // v0.3.0: "ms3d:spotify_cmd" subscription
    vise_handle_t menu_handle{};     // v0.3.9: "ms3d:menu" subscription (bind F4→F6)
    bool registered = false;
    // v0.3.13: filtro de teclas de navegação do ImGui (WH_KEYBOARD_LL —
    // ver nav_filter.h). Instalado no init; o estado do menu vem de
    // on_ms3d_menu (o mesmo evento do Insert+F6).
    ms3d::NavFilter nav_filter_;

    Config config{};
    Logger log;
    std::wstring dll_dir;

    CarState car{};
    std::atomic<int> source_{static_cast<int>(Source::none)};
    std::unique_ptr<RingBuffer> ring;  // created in init (mutex: not assignable)
    SpotifyCapture capture{};
    SpatialDsp dsp{Config{}};
    BeatTracker beat{};
    WaveOut output{};
    std::unique_ptr<Mp3Player> mp3;  // created in init (needs dll_dir)

    std::thread audio_thread;
    std::atomic<bool> stopping{false};
    std::atomic<bool> audio_running{false};

    std::mutex beat_mutex;
    std::string pending_beat;  // set by the audio thread, emitted by the tick
    bool beat_pending = false;

    std::atomic<long long> last_status_ms{0};
    // v0.3.14: último log do diagnóstico de nav (on_tick) e último
    // contador de vetos já reportado — o status de 10 s com "nav=" só
    // existia com a caixa ativa (dentro do handler de ms3d:car), então
    // no teste de F4 sem caixa ele nunca aparecia.
    std::atomic<long long> last_nav_log_ms{0};
    std::atomic<uint64_t> last_nav_reported_{0};
    std::atomic<uint64_t> underruns_{0};  // v0.1.1: empty ring pops (stutter counter)
    long long last_track_idx_ = -1;        // v0.3.0: track-change status emission
    std::string last_track_text_;
    // v0.3.1: Spotify pausado pelo menu (não é toggle cego — ver
    // on_spotify_cmd). Enquanto pausado, os quadros ms3d:car continuam
    // chegando, mas a caixa fica muda até um "play" explícito: é o que
    // impede o som de "voltar a tocar na caixa" sozinho.
    std::atomic<bool> spotify_paused_{false};
    std::atomic<long long> last_key_ms_{0};  // debounce da tecla de mídia
    // v0.3.2: espera pelo áudio depois de mandar "play" (o Spotify demora
    // segundos para iniciar: auto-start por URI + abertura da captura +
    // enchimento do ring). Sem ela, o usuário apertava Tocar de novo e
    // cada tecla TOGGLE invertia o estado — a música nunca começava.
    // Durante a espera, novos "play" não mandam outra tecla; se o áudio
    // não aparecer, o tick tenta de novo sozinho (até 3 vezes).
    // play_wait_since_ms_ == 0: sem espera ativa.
    std::atomic<long long> play_wait_since_ms_{0};
    std::atomic<int> play_retries_{0};
    // v0.3.8 (portado da v0.3.5): a espera começou no COLD-START (o Spotify
    // ainda NÃO rodava quando o play veio — auto-start por URI)? true = o
    // retry do tick pode reenviar a tecla até 3x (o app está subindo);
    // false = caso "quente" (o Spotify já rodava e a tecla já foi 1x):
    // sem áudio após 5 s, NÃO reenvia — cada retry alternava o YouTube
    // no teste v0.3.7. Em vez disso, desiste e avisa o usuário (ms3d:notice).
    std::atomic<bool> play_cold_start_{false};
    // v0.3.7: último estado "soando" emitido em ms3d:status (-1 = nunca
    // emitido; o .luau lê S.box_sounding para o rótulo Tocar/Pausar).
    std::atomic<int> last_sounding_{-1};

    void log_line(const std::string& s) {
        if (config.log_level > 0) log.write(s);
        host.log(VISE_LOG_INFO, s);
    }

    Source active_source() const {
        return static_cast<Source>(source_.load(std::memory_order_acquire));
    }

    // v0.3.1: o Spotify está tocando AGORA? Baseado em áudio recente
    // (último pacote não-silencioso há < 2 s), não no flag pegajoso
    // has_audio() (que ficava true para sempre depois do primeiro som).
    // É o sinal que decide play/pause com noção de estado.
    bool spotify_flowing() const {
        const double s = capture.seconds_since_audio();
        return s >= 0.0 && s < 2.0;
    }

    // v0.3.7: áudio chegando AGORA (último pacote há < 0,25 s)? Enquanto
    // o Spotify toca, os pacotes chegam a cada ~10 ms — 0,25 s dá 25x de
    // margem. É o discriminador do caso ambíguo do "play" após "pause":
    // "fluindo" (2 s) não distingue pausa real (áudio parou há 0.3-1.7 s)
    // de toggle errado (áudio chegando agora, "audio ha 0.0 s" no log
    // v0.3.3); "fresco" distingue. -1 (nunca houve áudio) = não fresco.
    bool spotify_fresh() const {
        const double s = capture.seconds_since_audio();
        return s >= 0.0 && s < 0.25;
    }

    // v0.3.7: a caixa está soando DE VERDADE? Spotify: áudio fluindo E
    // sem pause do menu (o flag é a intenção do menu; o áudio é o real).
    // MP3: o player produzindo áudio (o pause do MP3 é absoluto, sem
    // toggle — is_flowing() já é o estado real). É o que o .luau lê em
    // ms3d:status ("sounding") para o rótulo Tocar/Pausar.
    bool box_sounding() const {
        const Source s = active_source();
        if (s == Source::spotify)
            return spotify_flowing() &&
                   !spotify_paused_.load(std::memory_order_acquire);
        if (s == Source::mp3 && mp3) return mp3->is_flowing();
        return false;
    }

    void emit_status(const std::string& text) {
        // v0.3.7: além do texto, "sounding" (a caixa soa de verdade) e
        // "audio" (áudio fluindo) — o .luau usa "sounding" para o rótulo
        // Tocar/Pausar (estado real, não a crença local S.playing).
        // O payload é montado em status_payload.h — a v0.3.4 montava na
        // mão com UM NÍVEL A MAIS de escape (JSON inválido) e o host
        // descartava TODOS os ms3d:status; aqui não.
        const bool snd = box_sounding();
        const bool aud = active_source() == Source::spotify
                             ? spotify_flowing()
                             : (active_source() == Source::mp3 && mp3 &&
                                mp3->is_flowing());
        host.emit_event("ms3d:status",
                        ms3d::build_status_payload(text, snd, aud),
                        VISE_EVENT_EMIT_NONE);
    }

    // v0.3.8 (portado da v0.3.5): aviso de uma linha para o menu (o .luau
    // mostra via say(), sem tocar no texto da faixa nem no estado
    // Tocar/Pausar). Ex.: "Spotify nao respondeu - pause a midia do
    // navegador e aperte Tocar de novo" (tecla quente sem áudio — foi
    // para outra sessão).
    void emit_notice(const std::string& text) {
        host.emit_event("ms3d:notice", ms3d::build_notice_payload(text),
                        VISE_EVENT_EMIT_NONE);
    }

    // Current status text for the active source (menu "Faixa atual" +
    // Diagnóstico). MP3: "Álbum — Faixa" (or the empty-library notice);
    // Spotify: fixed string (no track title is available from WASAPI).
    std::string status_text() const {
        const Source s = active_source();
        if (s == Source::mp3 && mp3) {
            const std::string t = mp3->current_track_text();
            return t.empty() ? "MP3 | Sem musicas na pasta" : t;
        }
        if (s == Source::spotify) return "Spotify na caixa";
        return "Sem reproducao";
    }

    // --- Source management -------------------------------------------------
    // Called on every ms3d:car frame. Same source: just store the params.
    // Different source: tear the old one down (drain the ring so the tail
    // of one source never bleeds into the next), then start the new one.
    // NOTE: MP3 does NOT auto-start here — like the Grave player, it waits
    // for ms3d:cmd "play" (the menu's "Tocar"). Spotify auto-starts on
    // select, as in v0.2 (the .luau only sends spotify frames after the
    // user picked the source).
    void set_source(Source s, const CarParams& p) {
        const Source cur = active_source();
        if (s == cur) {
            car.store(p);
            return;
        }
        // v0.3.2: troca de fonte — nenhuma espera de play pendente.
        play_wait_since_ms_.store(0, std::memory_order_release);
        if (cur == Source::spotify) capture.stop();  // restores mixer volume
        if (cur == Source::mp3 && mp3) mp3->stop();
        if (ring) ring->clear();
        output.reset();  // drops queued waveOut blocks (no bleed-through)
        dsp.reset();
        beat.reset();
        if (s == Source::spotify) {
            car.store(p);
            // v0.2: auto-start — if Spotify is not running, try to open it
            // so the user does not have to Alt-Tab out of the game first.
            // Failure is not fatal: the capture thread retries every 2 s.
            capture.ensure_spotify_running();
            // v0.1.1: open the output and start capture BEFORE setting the
            // source, so the audio thread never writes to a closed device.
            if (!capture.start(config, dll_dir,
                               [this](const float* stereo, size_t frames) {
                                   if (ring) ring->push(stereo, frames);
                               },
                               &log)) {
                log_line("spotifybox: capture failed to start (Spotify not running?)");
            }
            if (!output.open()) {
                log_line("spotifybox: waveOut open failed; box will stay silent");
            } else {
                // v0.2.3: say where the box sound is going — the device is
                // the default at game start and does not follow a switch.
                log_line("spotifybox: saida de audio: " + output.device_name());
                output.begin_ramp(true);
            }
            source_.store(static_cast<int>(Source::spotify), std::memory_order_release);
            log_line("spotifybox: Spotify na caixa ATIVADO");
            emit_status("Spotify na caixa");
            return;
        }
        // s == Source::mp3: source selected, player idle until "play".
        car.store(p);
        source_.store(static_cast<int>(Source::mp3), std::memory_order_release);
        if (!output.open()) {
            log_line("spotifybox: waveOut open failed; box will stay silent");
        } else {
            output.begin_ramp(true);
        }
        log_line("spotifybox: MP3 na caixa ATIVO (use Tocar para iniciar)");
        emit_status(status_text());
    }

    void deactivate(const char* reason, bool clear_paused = true) {
        const Source cur = static_cast<Source>(
            source_.exchange(static_cast<int>(Source::none)));
        if (cur == Source::none) return;
        if (cur == Source::spotify) capture.stop();  // restores mixer volume
        if (cur == Source::mp3 && mp3) mp3->stop();
        // v0.3.1: o timeout NÃO limpa o pause — os quadros podem voltar
        // (o .luau continua mandando) e o som não pode voltar sozinho.
        // Só um stop explícito (ou troca de fonte) começa do zero.
        if (clear_paused) spotify_paused_.store(false, std::memory_order_release);
        // v0.3.2: fonte desligada — nenhuma espera de play pendente.
        play_wait_since_ms_.store(0, std::memory_order_release);
        output.reset();
        beat.reset();
        dsp.reset();
        if (ring) ring->clear();
        char buf[160];
        std::snprintf(buf, sizeof buf, "spotifybox: fonte DESLIGADA (%s)", reason);
        log_line(buf);
        emit_status("Fonte desligada");
    }

    // --- VISE event: ms3d:car (v0.3.0) --------------------------------------
    // Spatial-only frames from the .luau v5 (45 ms tick):
    // {"inside":0,"distance":312,"lid":100,"pan":-12,"rear":40,"source":"mp3"}
    // The radio never sends this event (its pulse still comes from
    // GraveLivreRadio.asi via glradio:beat — untouched by Phase 3).
    void on_ms3d_car(std::string_view payload) {
        CarParams p{};
        p.seen = std::chrono::steady_clock::now();
        char source[16]{};
        if (!json_str(payload, "source", source, sizeof source)) {
            log_line("spotifybox: ms3d:car sem campo source (payload inesperado)");
            return;
        }
        json_int(payload, "inside", p.inside);
        json_int(payload, "distance", p.distance_cm);
        json_int(payload, "lid", p.lid_pct);
        json_int(payload, "pan", p.pan);
        json_int(payload, "rear", p.rear);
        Source s = Source::none;
        if (std::strcmp(source, "spotify") == 0) s = Source::spotify;
        else if (std::strcmp(source, "mp3") == 0) s = Source::mp3;
        else {
            log_line(std::string("spotifybox: ms3d:car source desconhecido: ") + source);
            return;
        }
        set_source(s, p);
    }

    // --- VISE event: ms3d:cmd (v0.3.0) ---------------------------------------
    // Named transport actions from the .luau v5 menu:
    // {"action":"play"|"pause"|"next"|"prev"|"stop"|"vol+"|"vol-"|
    //          "album_next"|"album_prev"|"rescan"|"track"}
    // "pause" toggles play/pause (menu "Tocar ou pausar"). Volume is
    // shared: one user_volume multiplier (0..1.5) for both sources.
    void on_ms3d_cmd(std::string_view payload) {
        char action[16]{};
        if (!json_str(payload, "action", action, sizeof action)) {
            log_line("spotifybox: ms3d:cmd sem campo action");
            return;
        }
        const Source s = active_source();
        if (std::strcmp(action, "stop") == 0) {
            deactivate("ms3d:cmd stop");
            return;
        }
        if (std::strcmp(action, "vol+") == 0 || std::strcmp(action, "vol-") == 0) {
            if (s == Source::none) return;
            const float v = dsp.adjust_user_volume(
                std::strcmp(action, "vol+") == 0 ? 0.1f : -0.1f);
            char buf[64];
            std::snprintf(buf, sizeof buf, "spotifybox: volume %d%%",
                          static_cast<int>(std::lround(v * 100.f)));
            log_line(buf);
            return;
        }
        if (std::strcmp(action, "track") == 0) {
            emit_status(status_text());
            return;
        }
        // The rest are MP3 transport actions (Spotify uses media keys).
        if (s != Source::mp3 || !mp3) {
            log_line(std::string("spotifybox: ms3d:cmd ") + action +
                     " ignorado (fonte MP3 inativa)");
            return;
        }
        if (std::strcmp(action, "play") == 0) mp3->play();
        else if (std::strcmp(action, "pause") == 0) mp3->pause();  // v0.3.1: absoluto, não toggle
        else if (std::strcmp(action, "next") == 0) mp3->next();
        else if (std::strcmp(action, "prev") == 0) mp3->prev();
        else if (std::strcmp(action, "album_next") == 0) mp3->next_album();
        else if (std::strcmp(action, "album_prev") == 0) mp3->prev_album();
        else if (std::strcmp(action, "rescan") == 0) {
            if (mp3->rescan())
                log_line("spotifybox: biblioteca MP3 atualizada");
        } else {
            log_line(std::string("spotifybox: ms3d:cmd desconhecido: ") + action);
        }
    }

    // Envia a tecla de mídia para o Spotify: primeiro tenta a janela do
    // app (WM_APPCOMMAND — só o Spotify recebe); sem janela, a tecla
    // global via SendInput (comportamento antigo) se allow_global.
    // Retorna true se ALGUMA tecla foi enviada. Registra o instante para
    // o debounce só quando enviou.
    // v0.3.8 (portado da v0.3.5): sem janela E sem fallback global, retorna
    // false sem enviar nada — o retry do cold-start usa assim (não manda
    // a tecla global enquanto o app está subindo, para não acertar o
    // YouTube).
    bool send_media_key(WORD vk, const char* name, bool allow_global) {
        const int cmd = app_command_for_vk(vk);
        if (cmd != 0) {
            const uint32_t pid = capture.spotify_pid();
            if (pid != 0) {
                FindSpotifyWindowCtx ctx{pid};
                EnumWindows(find_spotify_window_cb,
                            reinterpret_cast<LPARAM>(&ctx));
                HWND hwnd = ctx.by_class ? ctx.by_class
                            : (ctx.visible ? ctx.visible : ctx.any);
                if (hwnd != nullptr) {
                    PostMessageW(hwnd, WM_APPCOMMAND, 0,
                                 static_cast<LPARAM>(cmd << 16));
                    last_key_ms_.store(CarState::now_ms(),
                                       std::memory_order_release);
                    char buf[96];
                    std::snprintf(buf, sizeof buf,
                                  "spotifybox: media key %s enviada para o Spotify (janela)",
                                  name);
                    log_line(buf);
                    return true;
                }
            }
            if (!allow_global) {
                log_line(std::string("spotifybox: media key ") + name +
                         " adiada (janela do Spotify ainda nao existe)");
                return false;
            }
        }
        INPUT in[2]{};
        in[0].type = INPUT_KEYBOARD;
        in[0].ki.wVk = vk;
        in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
        in[1].type = INPUT_KEYBOARD;
        in[1].ki.wVk = vk;
        in[1].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
        const UINT sent = SendInput(2, in, sizeof(INPUT));
        last_key_ms_.store(CarState::now_ms(), std::memory_order_release);
        char buf[128];
        std::snprintf(buf, sizeof buf,
                      "spotifybox: media key %s enviada (%u/2) — sem janela do Spotify, tecla global (pode ir para outra sessao)",
                      name, sent);
        log_line(buf);
        return sent == 2;
    }

    // --- v0.3.11: bind F4→Insert+F6 DENTRO do mod (sem AutoHotkey) --------
    // O F6 do VISE libera o cursor no jogo quando o menu está aberto, e o
    // Insert liga o overlay do núcleo para os cliques chegarem ao ImGui:
    // o .luau v5.10 avisa por ms3d:menu {"open":1} ao abrir e {"open":0}
    // ao fechar (detector de transição, só na mudança) — o emit passa uma
    // TABELA (v0.3.10; a v5.8 emitia string JSON e o host entregava o
    // literal escapado, que o decide_menu_f6 rejeitava sempre — log
    // v0.3.9, ~30x "sem campo open valido"). Nos dois casos o plugin
    // manda Insert+F6 — ao abrir, o overlay liga e o cursor fica livre;
    // ao fechar, o overlay desliga e o cursor volta para o jogo (se o F6
    // for toggle; se for só soltar, o envio é inofensivo). Mesmo mecanismo
    // do AutoHotkey (SendInput), só que de dentro do plugin.
    // POR QUE O INSERT (prova no fonte do VISE, core/src/
    // dx12_imgui_overlay.cpp): o WndProc do overlay só entrega as
    // mensagens do mouse ao ImGui (ImGui_ImplWin32_WndProcHandler) quando
    // o overlay está VISÍVEL (visible_); a janela do F4 é desenhada no
    // on_hud todo frame, mas visible_ só muda com Insert/F2
    // (toggle_visible) — o F4 não toca nele e o F6 só solta o cursor do
    // runner. Sem visible_, o WM_LBUTTONDOWN nunca chega ao ImGui e
    // vise.ui.button() nunca dispara — foi por isso que o teste da
    // v0.3.10 soltou o cursor (F6 funcionou) mas nenhum clique abria
    // nada (log vise-a6e13001.log). O Insert é a ÚNICA tecla que muda
    // visible_ e não há API no SDK nem no vise.ui para isso. Sem janela
    // de status extra: o overlay do núcleo é configurado com
    // use_default_window=false (core_dll.cpp).
    // SEGURANÇA DO INSERT: o reload_key do ViceHook no PC do Juan é
    // Scroll Lock (ViceHook.ini: reload_key=145), NÃO Insert — o Insert
    // sintético não recarrega plugins. O Insert é tecla RESERVADA do
    // plugin agora: se o Juan apertar Insert físico com o menu aberto,
    // o overlay desliga e o clique morre (aperte de novo para religar);
    // F4 fecha + F4 abre ressincroniza. NÃO é trava de input: nada aqui
    // bloqueia tecla do jogo (tópico 2 fora de escopo).
    // O Insert É tecla estendida (KEYEVENTF_EXTENDEDKEY nos dois eventos,
    // como a tecla de mídia acima); o F6 não é (sem o flag). Nenhum dos
    // dois entra no debounce de tecla de mídia (last_key_ms_ é só do
    // Spotify).
    // v0.3.14 — HOLD nas teclas (menu_f6.h: menu_key_plan()): cada
    // tecla vai com down, espera de 40 ms e up, com 20 ms entre as
    // teclas. Até a v0.3.13 as duas iam com hold ZERO (down+up no mesmo
    // SendInput): um pulso de 0 ms é invisível para qualquer consumidor
    // que leia o estado da tecla por amostragem (GetAsyncKeyState bit
    // 15) — o toggle do F6 no runner (vodka.exe, fonte fechada) podia
    // se perder enquanto o do Insert (WndProc, por mensagem) sempre
    // registrava, e os dois ficavam dessincronizados por um — o cursor
    // ficava solto com o menu fechado (vídeo do teste da v5.12: menu
    // fechado às 5,72 s COM o cursor, e às 3,43 s SEM). O Sleep de
    // ~100 ms por transição roda na thread de eventos do host — é
    // imperceptível (ação do usuário, debounce do F4 de ~300 ms).
    // v0.3.15 — F6 PRIMEIRO (menu_f6.h: menu_key_plan()): a ordem
    // TROCOU (era Insert→F6). O teste da v0.3.14 mostrou que o cursor
    // chegava ~60 ms depois do painel (Insert 40 ms de hold + 20 ms de
    // intervalo antes do F6) — o Juan sentiu o delay. Agora o F6 vai
    // primeiro e o cursor solta/trava no instante do F4. A troca é
    // segura (prova no bloco FASE 3.15 de menu_f6.h): o F6 não depende
    // do overlay estar visível (v0.3.10) e o Insert não depende do
    // cursor (toggle por mensagem no WndProc); a janela de ~60 ms só
    // muda do fechamento para a abertura e nenhum clique pode cair
    // numa ação errada do menu. Holds e total (~100 ms) idênticos.
    // Executa UM evento do plano: espera wait_before_ms e envia o
    // evento (down ou up) com UM SendInput.
    void send_menu_key_event(const ms3d::MenuKeyEvent& ev) {
        if (ev.wait_before_ms > 0)
            Sleep(static_cast<DWORD>(ev.wait_before_ms));
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = static_cast<WORD>(ev.vk);
        DWORD flags = 0;
        if (ev.vk == VK_INSERT) flags |= KEYEVENTF_EXTENDEDKEY;
        if (!ev.down) flags |= KEYEVENTF_KEYUP;
        in.ki.dwFlags = flags;
        SendInput(1, &in, sizeof(INPUT));
    }

    void send_insert(const char* why) {
        // Executa os 2 ÚLTIMOS eventos do plano (intervalo 20 ms,
        // Insert down, hold 40 ms, Insert up) e registra como antes
        // ("(2/2)"). v0.3.15: o Insert vai DEPOIS do F6.
        const auto plan = ms3d::menu_key_plan();
        for (int i = 2; i < 4; ++i) send_menu_key_event(plan[i]);
        char buf[96];
        std::snprintf(buf, sizeof buf,
                      "spotifybox: Insert enviada (2/2) (%s)", why);
        log_line(buf);
    }

    void send_f6(const char* why) {
        // Executa os 2 PRIMEIROS eventos do plano (F6 down, hold
        // 40 ms, F6 up) e registra como antes ("(2/2)"). v0.3.15: o F6
        // vai PRIMEIRO — o cursor solta/trava no instante do F4.
        const auto plan = ms3d::menu_key_plan();
        for (int i = 0; i < 2; ++i) send_menu_key_event(plan[i]);
        char buf[96];
        std::snprintf(buf, sizeof buf,
                      "spotifybox: F6 enviada (2/2) (%s)", why);
        log_line(buf);
    }

    // A cada transição do menu: F6 (cursor livre/devolvido) e depois
    // Insert (overlay visível/invisível). Ordem fixa e temporização
    // (hold 40 ms, intervalo 20 ms) no plano de menu_f6.h, coberto
    // pelo smoke test (menu_key_plan). v0.3.15: F6 PRIMEIRO — era
    // Insert→F6 até a v0.3.14 (o cursor chegava ~60 ms depois do
    // painel; ver o bloco FASE 3.15 em menu_f6.h).
    void send_menu_keys(const char* why) {
        send_f6(why);
        send_insert(why);
    }

    // --- VISE event: ms3d:menu (v0.3.11) ------------------------------------
    // Payload do .luau v5.10: {"open":1} menu abriu, {"open":0} menu
    // fechou (emit em TABELA — a v5.8 emitia string e o host entregava o
    // literal escapado). A decisão (1/0/-1) é pura em menu_f6.h, coberta
    // pelo smoke test — aqui só executa: 1 ou 0 manda Insert+F6; -1 só
    // registra no log, com o payload (v0.3.10).
    void on_ms3d_menu(std::string_view payload) {
        const int open = ms3d::decide_menu_f6(payload);
        if (open == 1) {
            // v0.3.13: o filtro de navegação passa a vetar as setas (o
            // menu está aberto — ver nav_filter.h).
            nav_filter_.set_menu_open(true);
            send_menu_keys("menu abriu");
        } else if (open == 0) {
            nav_filter_.set_menu_open(false);
            send_menu_keys("menu fechou");
        } else {
            // v0.3.10: registra o payload cru (truncado) junto com a
            // rejeição — na v0.3.9 o log só dizia "sem campo open valido"
            // e o desencontro de formato (emit em string) só foi
            // descoberto lendo o .luau. Com o payload na linha, o
            // diagnóstico é imediato. Truncado em 80 caracteres para o
            // log não explodir se o host mandar algo grande.
            char raw[81];
            const size_t n = payload.size() < 80 ? payload.size() : 80;
            std::memcpy(raw, payload.data(), n);
            raw[n] = '\0';
            char buf[192];
            std::snprintf(buf, sizeof buf,
                          "spotifybox: ms3d:menu sem campo open valido (esperado 0/1) payload=[%s]",
                          raw);
            log_line(buf);
        }
    }

    // --- VISE event: ms3d:spotify_cmd — media keys (v0.2, renamed v0.3.0) ----
    // Payload from the .luau v5.9 (menu Músicas, fonte Spotify):
    // {"cmd":"play"|"pause"|"next"|"prev"}. "play"/"pause" são ABSOLUTOS
    // com noção de estado (v0.3.1): a tecla VK_MEDIA_PLAY_PAUSE é um
    // TOGGLE cego — mandar às cegas é o que fazia o "tocar no carro não
    // despausar" e o som "voltar sozinho".
    // v0.3.7 (log v0.3.3, 10x "play nao enviada, audio ha 0.0 s", portado
    // da v0.3.4): o gate antigo recusava o "play" quando o áudio fluía,
    // MAS o flag spotify_paused_ (que deixa a caixa muda) só virava quando
    // a tecla era enviada. Quando o toggle dessincronizava, ficava Spotify
    // tocando + caixa muda — e todo "play" era recusado para sempre.
    // Agora a ordem inverteu: (1) a intenção do menu é AUTORITÁRIA para
    // a caixa — o flag vira ANTES de qualquer gate/debounce, então
    // "play" desmuta na hora e "pause" emudece na hora; (2) a tecla só
    // vai quando o estado real difere do desejado (decisão pura em
    // spotify_cmd.h, coberta pelo smoke test), com o discriminador de
    // frescor (0,25 s) no caso ambíguo do "play" após "pause".
    // "next"/"prev" não precisam de estado. Gated on the Spotify source
    // so a stray event cannot toggle the user's Spotify while the box
    // source is off. O pause do menu também marca spotify_paused_: a
    // caixa fica muda até um "play" explícito, mesmo com os quadros
    // ms3d:car chegando.
    // SMTC (Play/Pause ABSOLUTO via GlobalSystemMediaTransportControls):
    // avaliado e NÃO implementado — exige WinRT/C++/WinRT + windowsapp.lib
    // e sessão assíncrona por AppUserModelId, nada disso compilável nem
    // testável nesta VM (o check g++ com stubs não cobre WinRT), e um
    // erro ali trava a thread do jogo. O sensor de áudio da captura
    // (process-loopback só do Spotify) já dá o estado real com a
    // precisão que o gate precisa. SMTC fica para uma fase futura (junto
    // com o nome da faixa do Spotify, que também precisa dele), com
    // ambiente Windows para testar.
    void on_spotify_cmd(std::string_view payload) {
        char cmd[16]{};
        if (!json_str(payload, "cmd", cmd, sizeof cmd)) {
            log_line("spotifybox: ms3d:spotify_cmd sem campo cmd (esperado play/pause/next/prev)");
            return;
        }
        WORD vk = 0;
        const char* name = nullptr;
        bool gated = false;  // play/pause: só envia se o estado diferir
        bool want_playing = false;
        if (std::strcmp(cmd, "play") == 0) {
            vk = VK_MEDIA_PLAY_PAUSE; name = "play"; gated = true; want_playing = true;
        } else if (std::strcmp(cmd, "pause") == 0) {
            vk = VK_MEDIA_PLAY_PAUSE; name = "pause"; gated = true; want_playing = false;
        } else if (std::strcmp(cmd, "next") == 0) { vk = VK_MEDIA_NEXT_TRACK; name = "next"; }
        else if (std::strcmp(cmd, "prev") == 0) { vk = VK_MEDIA_PREV_TRACK; name = "prev"; }
        else {
            log_line(std::string("spotifybox: ms3d:spotify_cmd desconhecido: ") + cmd);
            return;
        }
        if (active_source() != Source::spotify) {
            log_line("spotifybox: media key ignorada (fonte Spotify inativa)");
            return;
        }
        if (gated) {
            // v0.3.7: o flag é AUTORITÁRIO e vira ANTES de qualquer gate
            // ou debounce — é ele que decide se a caixa soa. Antes, ele
            // só virava quando a tecla era enviada, e o gate recusava o
            // "play" para sempre quando o toggle dessincronizava.
            const bool was_paused =
                spotify_paused_.load(std::memory_order_acquire);
            spotify_paused_.store(!want_playing, std::memory_order_release);
            // v0.3.2: Pausar cancela qualquer espera de play pendente —
            // sem isso, o retry do tick mandaria uma tecla depois e
            // ligaria o som que o usuário acabou de pausar.
            if (!want_playing)
                play_wait_since_ms_.store(0, std::memory_order_release);
            const long long now = CarState::now_ms();
            const ms3d::SpotifyKeyAction action = ms3d::decide_spotify_key(
                spotify_flowing(), spotify_fresh(), want_playing, was_paused,
                play_wait_since_ms_.load(std::memory_order_acquire) > 0,
                capture.spotify_running(),
                now - last_key_ms_.load(std::memory_order_acquire));
            switch (action) {
                case ms3d::SpotifyKeyAction::SkipAlreadyInState: {
                    // Estado real já é o desejado — NÃO manda a tecla: um
                    // toggle cego inverteria o Spotify para o lado errado.
                    // A caixa já segue o flag (desmutada no play, muda no
                    // pause) — é isso que faz o Tocar funcionar no
                    // primeiro aperto no deadlock do log v0.3.3.
                    char buf[160];
                    std::snprintf(buf, sizeof buf,
                                  "spotifybox: media key %s nao enviada (Spotify ja esta %s, audio ha %.1f s — caixa %s, sem tecla)",
                                  name, want_playing ? "tocando" : "pausado",
                                  capture.seconds_since_audio(),
                                  want_playing ? "desmutada" : "muda");
                    log_line(buf);
                    return;
                }
                case ms3d::SpotifyKeyAction::SkipWaiting:
                    // v0.3.2: play durante a espera — o Spotify ainda está
                    // iniciando (auto-start + captura + ring). Não manda
                    // outra tecla: um segundo TOGGLE pausaria o que o
                    // primeiro acabou de ligar.
                    log_line("spotifybox: media key play aguardando Spotify iniciar (carencia 5 s)");
                    return;
                case ms3d::SpotifyKeyAction::SkipNotRunning:
                    // v0.3.2: sem processo do Spotify, a tecla iria para
                    // outra sessão de mídia (ou para o nada). Abre o app e
                    // deixa o retry do tick mandar a tecla quando ele subir.
                    // v0.3.8 (portado da v0.3.5): a espera nasce como
                    // COLD-START — o retry do tick pode reenviar a tecla
                    // até 3x (o app está subindo).
                    capture.ensure_spotify_running();
                    play_wait_since_ms_.store(now, std::memory_order_release);
                    play_retries_.store(0, std::memory_order_release);
                    play_cold_start_.store(true, std::memory_order_release);
                    log_line("spotifybox: media key play adiada (Spotify iniciando)");
                    return;
                case ms3d::SpotifyKeyAction::SkipDebounce:
                    log_line(std::string("spotifybox: media key ") + name +
                             " ignorada (debounce 1 s)");
                    return;
                case ms3d::SpotifyKeyAction::Send:
                    break;
            }
            if (want_playing) {
                // v0.3.8 (portado da v0.3.5): a espera nasce como caso
                // "quente" (o Spotify já rodava e a tecla vai agora) — o
                // retry do tick NÃO reenvia: sem áudio após 5 s, desiste
                // e avisa o usuário.
                play_wait_since_ms_.store(now, std::memory_order_release);
                play_retries_.store(0, std::memory_order_release);
                play_cold_start_.store(false, std::memory_order_release);
            }
        }
        send_media_key(vk, name, /*allow_global=*/true);
    }

    // --- VISE tick: watchdog + beat/status emission -------------------------
    void on_tick(double /*dt*/) {
        if (stopping.load(std::memory_order_acquire)) return;
        // Emit a pending beat from the tick thread (synchronous emit is
        // only safe on the tick thread; the audio thread only queues it).
        std::string beat_payload;
        {
            std::lock_guard<std::mutex> lock(beat_mutex);
            if (beat_pending) {
                beat_payload = pending_beat;
                beat_pending = false;
            }
        }
        if (!beat_payload.empty())
            host.emit_event("ms3d:beat", beat_payload, VISE_EVENT_EMIT_NONE);

        const Source s = active_source();
        // v0.3.7: emite ms3d:status com "sounding"/"audio" quando o estado
        // muda — é o que o rótulo Tocar/Pausar do menu lê (estado real,
        // não a crença local do .luau). Antes da fonte (none) também
        // emite, para o rótulo voltar a "Tocar" quando a fonte desliga.
        {
            const int snd = box_sounding() ? 1 : 0;
            if (snd != last_sounding_.load(std::memory_order_acquire)) {
                last_sounding_.store(snd, std::memory_order_release);
                emit_status(status_text());
            }
        }
        // v0.3.14: diagnóstico do filtro de setas INDEPENDENTE da caixa
        // ativa. O status de 10 s com "nav=" vivia dentro do handler de
        // ms3d:car — sem caixa no veículo o .luau nunca emite ms3d:car e
        // a linha nunca aparecia (foi o que aconteceu no teste da
        // v0.3.13: zero linhas com nav=, filtro não confirmado). Agora o
        // tick emite a cada 10 s, SÓ com o menu aberto (ou se houve
        // vetos desde a última linha) — fora do menu o log fica quieto.
        {
            const long long now = CarState::now_ms();
            const uint64_t vetos = nav_filter_.blocked();
            if ((nav_filter_.menu_open() || vetos > last_nav_reported_.load(std::memory_order_acquire)) &&
                now - last_nav_log_ms.load(std::memory_order_acquire) > 10000) {
                last_nav_log_ms.store(now, std::memory_order_release);
                last_nav_reported_.store(vetos, std::memory_order_release);
                char buf[128];
                std::snprintf(buf, sizeof buf,
                              "spotifybox: nav | menu=%s vetos=%llu",
                              nav_filter_.menu_open() ? "aberto" : "fechado",
                              static_cast<unsigned long long>(vetos));
                log_line(buf);
            }
        }
        if (s == Source::none) return;

        // Track change (MP3): the .luau shows the current track in
        // "Faixa atual" / Diagnóstico from ms3d:status.
        if (s == Source::mp3 && mp3) {
            const long long idx = static_cast<long long>(mp3->track_index());
            const std::string text = mp3->current_track_text();
            if (idx != last_track_idx_ || text != last_track_text_) {
                last_track_idx_ = idx;
                last_track_text_ = text;
                if (!text.empty()) emit_status(text);
            }
        }

        // v0.3.2: retry do "play" — se o Spotify não respondeu à tecla
        // (perdida no auto-start, ou o primeiro toggle pausou em vez de
        // ligar), tenta de novo sozinho até 3 vezes, com 5 s entre elas.
        // Só enquanto a fonte é o Spotify e o usuário não pausou. Sem
        // processo do Spotify, espera sem gastar tentativa.
        // v0.3.8 (portado da v0.3.5): o retry só existe no COLD-START
        // (decide_play_retry em spotify_cmd.h). No caso "quente" (o
        // Spotify já rodava e a tecla foi 1x sem áudio — no teste
        // v0.3.7 ela foi para o YouTube), NÃO reenvia: cada retry
        // alternava o YouTube. Desiste e AVISA o usuário (ms3d:notice)
        // — ele aperta Tocar de novo quando quiser.
        if (s == Source::spotify &&
            !spotify_paused_.load(std::memory_order_acquire)) {
            const long long wait_since =
                play_wait_since_ms_.load(std::memory_order_acquire);
            if (wait_since > 0) {
                const long long now = CarState::now_ms();
                if (spotify_flowing()) {
                    play_wait_since_ms_.store(0, std::memory_order_release);
                    log_line("spotifybox: media key play: audio detectado");
                } else if (now - wait_since > 30000) {
                    play_wait_since_ms_.store(0, std::memory_order_release);
                    log_line("spotifybox: media key play sem resposta apos 30 s (Spotify nao iniciou?)");
                } else if (now - wait_since >= 5000) {
                    const ms3d::PlayRetryAction action =
                        ms3d::decide_play_retry(
                            capture.spotify_running(),
                            play_cold_start_.load(std::memory_order_acquire),
                            play_retries_.load(std::memory_order_acquire),
                            now - wait_since);
                    switch (action) {
                        case ms3d::PlayRetryAction::KeepWaiting:
                            // Spotify ainda não subiu — continua esperando.
                            break;
                        case ms3d::PlayRetryAction::RetrySend: {
                            // Cold-start: o app está subindo. Sem janela
                            // ainda, NÃO manda a tecla global (iria para
                            // outra sessão) — espera sem gastar tentativa.
                            if (send_media_key(VK_MEDIA_PLAY_PAUSE, "play",
                                               /*allow_global=*/false)) {
                                play_retries_.fetch_add(1, std::memory_order_acq_rel);
                                play_wait_since_ms_.store(now, std::memory_order_release);
                                char buf[96];
                                std::snprintf(buf, sizeof buf,
                                              "spotifybox: media key play: tentando de novo (%d/3)",
                                              play_retries_.load(std::memory_order_acquire));
                                log_line(buf);
                            } else {
                                play_wait_since_ms_.store(now, std::memory_order_release);
                            }
                            break;
                        }
                        case ms3d::PlayRetryAction::GiveUpWarn: {
                            play_wait_since_ms_.store(0, std::memory_order_release);
                            if (play_cold_start_.load(std::memory_order_acquire)) {
                                log_line("spotifybox: media key play sem resposta apos 3 tentativas");
                            } else {
                                log_line("spotifybox: media key play sem resposta (Spotify rodando, sem audio apos 1 tentativa — a tecla pode ter ido para outra sessao)");
                            }
                            emit_notice("Spotify nao respondeu - pause a midia do navegador e aperte Tocar de novo");
                            break;
                        }
                    }
                }
            }
        }

        const CarParams p = car.snapshot();
        const long long seen_age =
            static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                       std::chrono::steady_clock::now() - p.seen)
                                       .count());
        const long long timeout_ms = p.inside == 1 ? 2500 : 400;
        if (seen_age > timeout_ms) {
            // v0.3.1: o timeout NÃO limpa o pause (deactivate(..., false)):
            // se os quadros voltarem, o som não pode voltar sozinho.
            deactivate("timeout ms3d:car", false);
            return;
        }
        // Periodic status (every 10 s) so the log shows the box is alive.
        const long long now = CarState::now_ms();
        if (now - last_status_ms.load(std::memory_order_acquire) > 10000) {
            last_status_ms.store(now, std::memory_order_release);
            // v0.3.1: "audio=" é áudio AGORA (últimos 2 s), não o flag
            // pegajoso has_audio() — que ficava "sim" para sempre depois
            // do primeiro som, mesmo com o Spotify pausado.
            const bool flowing =
                s == Source::spotify
                    ? spotify_flowing()
                    : (mp3 && mp3->is_flowing());
            char buf[256];
            std::snprintf(buf, sizeof buf,
                          "spotifybox: ativo | fonte=%s dentro=%d dist=%.1f m tampa=%d%% pan=%d ganho=%.2f vol=%d%% audio=%s underruns=%llu nav=%llu",
                          s == Source::spotify ? "spotify" : "mp3",
                          p.inside, p.distance_cm / 100.0, p.lid_pct, p.pan,
                          dsp.current_gain(),
                          static_cast<int>(std::lround(dsp.user_volume() * 100.f)),
                          flowing ? "sim" : "nao",
                          static_cast<unsigned long long>(underruns_.load(std::memory_order_acquire)),
                          static_cast<unsigned long long>(nav_filter_.blocked()));
            log_line(buf);
        }
    }

    // --- Audio thread: ring/player -> DSP -> beat -> waveOut -----------------
    void audio_main() {
        constexpr size_t kB = WaveOut::kFramesPerBlock;  // v0.1.1: 960 (20 ms)
        std::vector<float> block(kB * 2);
        std::vector<float> pre_dsp(kB * 2);
        std::vector<int16_t> pcm(kB * 2);
        bool was_active = false;
        while (!stopping.load(std::memory_order_acquire)) {
            const Source s = active_source();
            if (s == Source::none) {
                was_active = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            if (!was_active) {
                output.begin_ramp(false);  // warm ramp on (re)activation
                was_active = true;
            }
            // v0.3.1: Spotify pausado pelo menu — a caixa fica muda até
            // um "play" explícito, mesmo com os quadros ms3d:car
            // chegando. Descarta o ring (sem tocar o rabo de áudio
            // pré-pausa) e alimenta o waveOut com silêncio, sem contar
            // underrun e sem pulsar o beat.
            if (s == Source::spotify &&
                spotify_paused_.load(std::memory_order_acquire)) {
                if (ring) ring->pop(block.data(), kB);  // descarta
                if (!output.write_silence()) {
                    log_line("spotifybox: waveOut write falhou (silencio)");
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                continue;
            }
            // One shared path: Spotify pops the capture ring, MP3 fills
            // straight from its decode-ahead queue. Both land in `block`
            // as 48 kHz float stereo; everything below is identical.
            size_t got = 0;
            if (s == Source::spotify) {
                got = ring ? ring->pop(block.data(), kB) : 0;
            } else if (mp3) {
                got = mp3->fill(block.data(), kB);
            }
            if (got == 0) {
                // Underrun (Spotify paused / capture lagging / MP3 idle):
                // keep waveOut fed with silence so it keeps time instead
                // of stuttering. v0.3.1: conta SÓ enquanto a fonte está
                // fluindo de verdade — antes, no Spotify, contava sempre
                // (flowing era true fixo), então um Spotify pausado
                // inflava o contador (~50/s; foi o underruns=251 do log).
                const bool flowing = s == Source::spotify
                                         ? spotify_flowing()
                                         : (mp3 && mp3->is_flowing());
                if (flowing)
                    underruns_.fetch_add(1, std::memory_order_relaxed);
                if (!output.write_silence()) {
                    log_line("spotifybox: waveOut write falhou (silencio)");
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                continue;
            }
            if (got < kB) {
                // Partial block: pad the rest with silence and process what
                // arrived, instead of dropping a late packet.
                std::fill(block.begin() + got * 2, block.end(), 0.f);
            }
            // Beat from the PRE-DSP audio (music level, not spatial gain).
            std::memcpy(pre_dsp.data(), block.data(), block.size() * sizeof(float));
            if (beat.feed(pre_dsp.data(), kB, CarState::now_ms())) {
                std::lock_guard<std::mutex> lock(beat_mutex);
                pending_beat = beat.payload();
                beat_pending = true;
            }
            const CarParams p = car.snapshot();
            dsp.process(block.data(), kB, p, true);
            for (size_t i = 0; i < kB * 2; ++i)
                pcm[i] = static_cast<int16_t>(std::lround(
                    std::clamp(block[i], -0.98f, 0.98f) * 32767.0f));
            if (!output.write_block(pcm.data(), kB)) {
                log_line("spotifybox: waveOut write falhou");
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    }
};

Plugin g_plugin;

void VISE_CALL on_car_event(void* /*user*/, vise_str_view_t /*name*/,
                            vise_str_view_t payload) {
    try { g_plugin.on_ms3d_car(vise::view(payload)); } catch (...) {}
}

void VISE_CALL on_cmd_event(void* /*user*/, vise_str_view_t /*name*/,
                            vise_str_view_t payload) {
    try { g_plugin.on_ms3d_cmd(vise::view(payload)); } catch (...) {}
}

void VISE_CALL on_tick(void* /*user*/, double dt_seconds) {
    try { g_plugin.on_tick(dt_seconds); } catch (...) {}
}

void VISE_CALL on_spotify_event(void* /*user*/, vise_str_view_t /*name*/,
                                vise_str_view_t payload) {
    try { g_plugin.on_spotify_cmd(vise::view(payload)); } catch (...) {}
}

void VISE_CALL on_menu_event(void* /*user*/, vise_str_view_t /*name*/,
                             vise_str_view_t payload) {
    try { g_plugin.on_ms3d_menu(vise::view(payload)); } catch (...) {}
}

}  // namespace

vise_status_t ms3d_audio_init(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    // VISE examples (telemetry-hud, vise-console) wrap the entry in
    // try/catch: a C++ exception crossing the C ABI is UB and can kill the
    // host with __fastfail (exit -1073740791) instead of a clean error.
    try {
    vise::Host api(host);
    if (const auto st = api.check(); st != VISE_OK) return st;
    if (!info) return VISE_ERR_INVALID_ARG;
    if (g_plugin.registered) return VISE_ERR_ALREADY_REGISTERED;
    if (!api.has_events()) return VISE_ERR_NOT_SUPPORTED;

    g_plugin.dll_dir = dll_directory();
    diag_write(g_plugin.dll_dir, "diag: init start (dll_directory done)");
    std::string cfg_error;
    if (!load_config(g_plugin.dll_dir, g_plugin.config, &cfg_error)) {
        // Non-fatal: defaults stay in place; the log will note it.
        api.log(VISE_LOG_WARN, "MuseSound3DBox: ini nao lido (" + cfg_error + ")");
    }
    diag_write(g_plugin.dll_dir, "diag: load_config done");
    g_plugin.log.open(g_plugin.dll_dir);
    diag_write(g_plugin.dll_dir, "diag: log.open done");
    g_plugin.ring = std::make_unique<RingBuffer>(
        static_cast<size_t>(48000 * g_plugin.config.ring_ms / 1000));
    g_plugin.dsp.set_config(g_plugin.config);
    // v0.3.0: the MP3 engine (decode thread starts here; it waits for
    // the first "play" — no audio is produced before the user starts it).
    g_plugin.mp3 = std::make_unique<Mp3Player>(
        g_plugin.dll_dir + L"\\" + kMusicFolderName, &g_plugin.log);

    diag_write(g_plugin.dll_dir, "diag: ring+dsp+mp3 done");
    if (const auto st = api.register_tick(on_tick, nullptr, &g_plugin.tick_handle);
        st != VISE_OK)
        return st;
    diag_write(g_plugin.dll_dir, "diag: register_tick done");
    if (const auto st = api.subscribe_event("ms3d:car", on_car_event, nullptr,
                                            &g_plugin.car_handle);
        st != VISE_OK) {
        api.unregister_tick(g_plugin.tick_handle);
        return st;
    }
    // v0.3.0: named transport actions from the .luau v5 (menu Músicas).
    if (const auto st = api.subscribe_event("ms3d:cmd", on_cmd_event, nullptr,
                                            &g_plugin.cmd_handle);
        st != VISE_OK) {
        api.unsubscribe_event(g_plugin.car_handle);
        api.unregister_tick(g_plugin.tick_handle);
        return st;
    }
    // v0.2 media keys, renamed v0.3.0 (menu 85/86/87 in Spotify mode).
    if (const auto st = api.subscribe_event("ms3d:spotify_cmd", on_spotify_event, nullptr,
                                            &g_plugin.spotify_handle);
        st != VISE_OK) {
        api.unsubscribe_event(g_plugin.cmd_handle);
        api.unsubscribe_event(g_plugin.car_handle);
        api.unregister_tick(g_plugin.tick_handle);
        return st;
    }
    // v0.3.11: bind F4→Insert+F6 dentro do mod — o .luau v5.10 avisa
    // quando o menu abre/fecha e o plugin manda Insert (overlay visível,
    // cliques chegam ao ImGui) + F6 (cursor livre sem AutoHotkey).
    if (const auto st = api.subscribe_event("ms3d:menu", on_menu_event, nullptr,
                                            &g_plugin.menu_handle);
        st != VISE_OK) {
        api.unsubscribe_event(g_plugin.spotify_handle);
        api.unsubscribe_event(g_plugin.cmd_handle);
        api.unsubscribe_event(g_plugin.car_handle);
        api.unregister_tick(g_plugin.tick_handle);
        return st;
    }

    diag_write(g_plugin.dll_dir, "diag: subscribe_event done");
    // v0.3.13: filtro de teclas de navegação do ImGui (setas/Enter/
    // Espaço/Tab — ver nav_filter.h). Instalado AQUI, no fim do init
    // (depois de todas as inscrições que podem falhar — se alguma
    // falhar antes, o filtro nem chega a existir e não há o que
    // limpar). NÃO instalar na abertura do menu: o gancho LL precisa
    // de thread com message pump, e instalar na hora do evento
    // travaria o dispatch. Se falhar, o plugin segue SEM o filtro
    // (fail-open — o bug persiste, nada quebra); o estado do menu
    // vem de on_ms3d_menu.
    if (!g_plugin.nav_filter_.install()) {
        g_plugin.log_line(
            "spotifybox: nav filter indisponivel (setas podem interagir com o menu)");
    } else {
        g_plugin.log_line(
            "spotifybox: nav filter instalado (teclas de navegação travadas só com o menu aberto)");
    }
    g_plugin.host = api;
    g_plugin.registered = true;
    g_plugin.audio_thread = std::thread(&Plugin::audio_main, &g_plugin);
    // v0.1.1: the audio thread must not be starved by the game — the 40 ms
    // output queue of v0.1 ran dry whenever the game hogged the CPU, which
    // is what "cortando/falhando" was. Time-critical + the 160 ms queue.
    SetThreadPriority(g_plugin.audio_thread.native_handle(), THREAD_PRIORITY_TIME_CRITICAL);
    g_plugin.audio_running.store(true);
    diag_write(g_plugin.dll_dir, "diag: audio thread started");
    g_plugin.log_line(
        "MuseSound3DBox v0.3.15 inicializado (Spotify + MP3 na caixa; "
        "use o .luau v5.14 — eventos ms3d:* — e desative o vi_radio.asi no teste)");
    diag_write(g_plugin.dll_dir, "diag: init OK");
    return VISE_OK;
    } catch (...) {
        // v0.3.13: se o init falhar DEPOIS do filtro instalado (ex.:
        // a thread de áudio não subir), desinstala o gancho — senão
        // ele ficaria vivo no processo com o plugin "não registrado"
        // e o shutdown (que retorna cedo sem registered) nunca o
        // limparia.
        g_plugin.nav_filter_.shutdown();
        return VISE_ERR_INTERNAL;
    }
}

void ms3d_audio_shutdown(const vise_host_api_v1* host) {
    try {
    if (!g_plugin.registered || host != g_plugin.host.get()) return;
    diag_write(g_plugin.dll_dir, "diag: shutdown start");
    g_plugin.log.write("spotifybox: shutdown start");
    // Order matters: stop the audio thread first (it reads g_plugin), then
    // the MP3 decode thread, then the capture (restores the Spotify
    // mixer), then waveOut, then the VISE registrations.
    g_plugin.stopping.store(true, std::memory_order_release);
    // v0.3.13: desinstala o gancho de teclado ANTES de fechar o log —
    // o proc do gancho vive nesta .asi e não pode rodar durante o
    // descarregamento. (O proc não loga, então a ordem com o log é só
    // higiene: sem gancho, sem callback depois daqui.)
    g_plugin.nav_filter_.shutdown();
    if (g_plugin.audio_thread.joinable()) g_plugin.audio_thread.join();
    g_plugin.audio_running.store(false);
    if (g_plugin.mp3) g_plugin.mp3->shutdown();
    g_plugin.capture.stop();
    g_plugin.output.close();
    if (vise_handle_valid(g_plugin.car_handle))
        g_plugin.host.unsubscribe_event(g_plugin.car_handle);
    if (vise_handle_valid(g_plugin.cmd_handle))
        g_plugin.host.unsubscribe_event(g_plugin.cmd_handle);
    if (vise_handle_valid(g_plugin.spotify_handle))
        g_plugin.host.unsubscribe_event(g_plugin.spotify_handle);
    if (vise_handle_valid(g_plugin.menu_handle))
        g_plugin.host.unsubscribe_event(g_plugin.menu_handle);
    if (vise_handle_valid(g_plugin.tick_handle))
        g_plugin.host.unregister_tick(g_plugin.tick_handle);
    diag_write(g_plugin.dll_dir, "diag: shutdown end");
    g_plugin.log.write("spotifybox: shutdown end");
    g_plugin.log_line("MuseSound3DBox encerrado");
    g_plugin.log.close();
    g_plugin.host = vise::Host{};
    g_plugin.registered = false;
    } catch (...) {
        // Never let an exception cross the shutdown ABI boundary.
    }
}

// MuseSound3DMenu — menu nativo integrado, design v6.1
// Versão única (sem sufixos de versão no .asi)
// Ponte com o .luau via eventos ms3d:* — o .luau é dono do áudio.
#include <vise.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include <windows.h>

#include "log.h"
#include "pages.h"

namespace {

constexpr const char* kPluginName = "MuseSound3DMenu";
constexpr const char* kVersion = "1.0";

// Geometria do painel v6.1 (centralizado, 940x600)
constexpr float kWinW = 940.0f;
constexpr float kWinH = 600.0f;
constexpr float kHeadH = 70.0f;
constexpr float kTabsH = 52.0f;
constexpr float kBarY = 484.0f;
constexpr float kBarH = 80.0f;
constexpr float kFootY = 564.0f;
constexpr float kSideX = 600.0f;   // início da coluna lateral (Tocando)

// Ações da UI
enum class UiAction : int {
    kNone = 0,
    kSrcToggle,      // troca Bluetooth <-> Pendrive
    kRefresh,        // atualizar lista
    kPrev,           // faixa anterior
    kPlayPause,      // play/pause
    kStop,           // parar
    kNext,           // próxima faixa
    kAlbumPrev,      // álbum anterior
    kAlbumNext,      // próximo álbum
    kPanInvert,      // inverter lados L/R
    kVolMinus,       // volume -
    kVolPlus,        // volume +
    kSrcBt,          // Bluetooth (Spotify)
    kSrcPen,         // Pendrive (MP3)
    kClose,          // fechar painel
    kTab,            // mudar aba
    kCmd,            // comando de item de aba (pages.h)
};

struct UiButton {
    float x, y, w, h;
    UiAction action;
    int tab;  // -1 = sempre visível
};

// Botões fixos (cabeçalho, transporte, barra de player)
constexpr UiButton kUiButtons[] = {
    // Cabeçalho
    {600, 16, 132, 38, UiAction::kSrcBt, -1},
    {736, 16, 124, 38, UiAction::kSrcPen, -1},
    {880, 16, 40, 38, UiAction::kClose, -1},
    // Tocando: transporte
    {166, 262, 50, 50, UiAction::kRefresh, 0},
    {226, 262, 50, 50, UiAction::kPrev, 0},
    {286, 258, 58, 58, UiAction::kPlayPause, 0},
    {354, 262, 50, 50, UiAction::kStop, 0},
    {414, 262, 50, 50, UiAction::kNext, 0},
    // Tocando: abas de atalho (cartões laterais) — mapeadas em dispatch_ui_action
    {620, 168, 300, 62, UiAction::kTab, 0},
    {620, 240, 300, 62, UiAction::kTab, 0},
    {620, 312, 300, 62, UiAction::kTab, 0},
    {620, 384, 300, 62, UiAction::kTab, 0},
    // Barra de player (todas as abas)
    {330, 502, 44, 44, UiAction::kPrev, -1},
    {384, 497, 54, 54, UiAction::kPlayPause, -1},
    {448, 502, 44, 44, UiAction::kNext, -1},
    {590, 504, 40, 40, UiAction::kVolMinus, -1},
    {826, 504, 40, 40, UiAction::kVolPlus, -1},
};
constexpr size_t kUiButtonCount = sizeof kUiButtons / sizeof kUiButtons[0];

inline const char* ui_action_name(UiAction a) noexcept
{
    switch (a) {
        case UiAction::kRefresh: return "refresh_list";
        case UiAction::kPrev: return "prev";
        case UiAction::kPlayPause: return "play_pause";
        case UiAction::kStop: return "stop";
        case UiAction::kNext: return "next";
        case UiAction::kAlbumPrev: return "album_prev";
        case UiAction::kAlbumNext: return "album_next";
        case UiAction::kPanInvert: return "pan_invert";
        case UiAction::kVolMinus: return "vol_minus";
        case UiAction::kVolPlus: return "vol_plus";
        default: return nullptr;
    }
}

// Cores (float 0..1, RGBA) — tema azul v6.1
struct Rgba { float r, g, b, a; };
constexpr Rgba kColWinBg{0.027f, 0.035f, 0.047f, 0.98f};    // #070b12
constexpr Rgba kColTitleBg{0.051f, 0.067f, 0.094f, 1.0f};  // #0d121c
constexpr Rgba kColBorder{0.133f, 0.188f, 0.290f, 1.0f};   // #22304a
constexpr Rgba kColText{0.91f, 0.92f, 0.93f, 1.0f};        // #eef3fb
constexpr Rgba kColMuted{0.55f, 0.60f, 0.67f, 1.0f};       // #93a3ba
constexpr Rgba kColBtn{0.067f, 0.098f, 0.153f, 1.0f};      // #111927
constexpr Rgba kColBtnHover{0.125f, 0.180f, 0.290f, 1.0f};
constexpr Rgba kColBtnOn{0.13f, 0.55f, 0.27f, 1.0f};      // verde
constexpr Rgba kColAccent{0.18f, 0.49f, 0.96f, 1.0f};     // #2E7CF6 azul
constexpr Rgba kColTabsBg{0.04f, 0.06f, 0.09f, 1.0f};     // #0a0f18
constexpr Rgba kColDanger{0.75f, 0.22f, 0.17f, 1.0f};     // vermelho (inverter)

// Flags ViceHook
constexpr uint32_t kVhBlockKeyboard = 1u;
constexpr uint32_t kVhBlockMouse = 4u;

// Teclas
constexpr int kVkMenu = 0x73;   // F4
constexpr int kVkLButton = 0x01;

// Hit-test
inline bool point_in_rect(float px, float py, float x, float y, float w, float h) noexcept
{
    return px >= x && px <= x + w && py >= y && py <= y + h;
}

// Estado compartilhado (atomics: tick escreve, HUD só lê)
struct SpikeState {
    std::atomic<bool> menu_open{false};
    std::atomic<int> tab{0};            // 0 Tocando, 1 Caixas, 2 Ajuste, 3 Falantes, 4 Portas, 5 LED, 6 Diag
    std::atomic<int> fonte{0};          // 0 spotify, 1 pasta
    std::atomic<int> volume{100};       // 0..150
    std::atomic<bool> sounding{false};
    std::atomic<bool> pan_invert{false};
    std::atomic<bool> audio_seen{false};
    std::atomic<bool> bridge_on{false};
    std::atomic<bool> vicehook_present{false};
    std::atomic<bool> block_armed{false};
    std::atomic<bool> hud_available{false};
    std::atomic<bool> raw_capture_active{false};
    std::atomic<uint64_t> clicks{0};
    std::atomic<uint64_t> clicks_missed{0};
    std::atomic<uint64_t> press_seen{0};
    std::atomic<uint64_t> ll_eaten{0};
    std::atomic<uint64_t> wm_input_seen{0};
    std::atomic<uint64_t> wm_input_eaten{0};
    std::atomic<uint64_t> wm_input_dx{0};
    std::atomic<uint64_t> raw_capture_ok{0};
    std::atomic<uint64_t> raw_capture_fail{0};
    std::atomic<uint64_t> f4_count{0};
    std::atomic<uint64_t> f4_debounced{0};
    std::atomic<bool> ll_reader_active{false};
    std::atomic<int> cursor_mode{1};    // 1 = software (padrão)
    std::atomic<int> cursor_counter{-999};
    std::atomic<float> mouse_x{0.0f};
    std::atomic<float> mouse_y{0.0f};
    std::atomic<float> viewport_w{0.0f};
    std::atomic<float> viewport_h{0.0f};
    char track_text[2][192]{};
    char last_notice[2][192]{};
    std::atomic<int> track_idx{0};
    std::atomic<int> notice_idx{0};
};

SpikeState g_state;

// Logger + diretório da DLL
ms3dm::Logger g_log;

std::wstring dll_directory()
{
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&dll_directory), &mod)) return L"";
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(mod, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    std::wstring dir(path, n);
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);
    return dir;
}

void log_line(const std::string& line) { g_log.write(line); }

// Anel SPSC de pressionares (gancho LL)
struct PressEvent { int32_t x, y; bool menu_open; };
constexpr size_t kPressRingSize = 64;
PressEvent g_press_ring[kPressRingSize];
std::atomic<uint64_t> g_press_head{0};
std::atomic<uint64_t> g_press_tail{0};

// Fila da ponte (ms3d:*)
struct BridgeEvent { char name[24]{}; char payload[256]{}; };
constexpr size_t kBridgeQueueSize = 16;
BridgeEvent g_bridge_queue[kBridgeQueueSize];
std::atomic<uint64_t> g_bridge_head{0};
std::atomic<uint64_t> g_bridge_tail{0};
std::mutex g_bridge_mutex;

// --- JSON mínimo (sem biblioteca) ---
inline std::string json_str_field(const std::string& json, const std::string& key)
{
    const std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return {};
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    p = json.find('"', p);
    if (p == std::string::npos) return {};
    std::string out;
    for (size_t i = p + 1; i < json.size(); ++i) {
        char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            char n = json[++i];
            out += (n == 'n') ? '\n' : (n == 't') ? '\t' : n;
            continue;
        }
        if (c == '"') break;
        out += c;
    }
    return out;
}

inline int json_int_field(const std::string& json, const std::string& key)
{
    const std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return -1;
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return -1;
    size_t i = p + 1;
    while (i < json.size() && (json[i] == ' ' || json[i] == '\t')) ++i;
    if (i >= json.size()) return -1;
    int sign = 1;
    if (json[i] == '-') { sign = -1; ++i; }
    if (i >= json.size() || json[i] < '0' || json[i] > '9') return -1;
    int v = 0;
    while (i < json.size() && json[i] >= '0' && json[i] <= '9')
        v = v * 10 + (json[i++] - '0');
    return sign * v;
}

// --- Ponte com o .luau (ms3d:*) ---
extern vise::Host g_host;

void VISE_CALL on_bridge_event(void* /*user*/, vise_str_view name, vise_str_view payload)
{
    if (name.data == nullptr) return;
    std::string name_s(name.data, name.len);
    std::string payload_s(payload.data != nullptr ? payload.data : "",
                          payload.data != nullptr ? payload.len : 0);
    std::lock_guard<std::mutex> lock(g_bridge_mutex);
    uint64_t head = g_bridge_head.load(std::memory_order_relaxed);
    uint64_t tail = g_bridge_tail.load(std::memory_order_relaxed);
    uint64_t slot = head;
    if (head - tail >= kBridgeQueueSize) {
        g_bridge_tail.store(tail + 1, std::memory_order_relaxed);
    }
    BridgeEvent& ev = g_bridge_queue[slot % kBridgeQueueSize];
    std::snprintf(ev.name, sizeof ev.name, "%s", name_s.c_str());
    std::snprintf(ev.payload, sizeof ev.payload, "%s", payload_s.c_str());
    g_bridge_head.store(slot + 1, std::memory_order_relaxed);
}

void apply_bridge_event(const char* name, const std::string& payload)
{
    g_state.ev_rx.fetch_add(1, std::memory_order_relaxed);
    if (std::strcmp(name, "ms3d:status") == 0) {
        g_state.audio_seen.store(true, std::memory_order_relaxed);
        int snd = json_int_field(payload, "sounding");
        if (snd >= 0)
            g_state.sounding.store(snd != 0, std::memory_order_relaxed);
        std::string text = json_str_field(payload, "text");
        if (!text.empty()) {
            int idx = 1 - g_state.track_idx.load(std::memory_order_relaxed);
            std::snprintf(g_state.track_text[idx], sizeof g_state.track_text[idx], "%s", text.c_str());
            g_state.track_idx.store(idx, std::memory_order_relaxed);
        }
    } else if (std::strcmp(name, "ms3d:notice") == 0) {
        std::string text = json_str_field(payload, "text");
        if (!text.empty()) {
            int idx = 1 - g_state.notice_idx.load(std::memory_order_relaxed);
            std::snprintf(g_state.last_notice[idx], sizeof g_state.last_notice[idx], "%s", text.c_str());
            g_state.notice_idx.store(idx, std::memory_order_relaxed);
        }
    } else if (std::strcmp(name, "ms3d:ui_state") == 0) {
        int vol = json_int_field(payload, "volume");
        if (vol >= 0 && vol <= 150)
            g_state.volume.store(vol, std::memory_order_relaxed);
        std::string fonte = json_str_field(payload, "fonte");
        if (fonte == "spotify") g_state.fonte.store(0, std::memory_order_relaxed);
        else if (fonte == "pasta") g_state.fonte.store(1, std::memory_order_relaxed);
        std::string msg = json_str_field(payload, "msg");
        if (!msg.empty()) {
            int idx = 1 - g_state.notice_idx.load(std::memory_order_relaxed);
            std::snprintf(g_state.last_notice[idx], sizeof g_state.last_notice[idx], "%s", msg.c_str());
            g_state.notice_idx.store(idx, std::memory_order_relaxed);
        }
        int pan = json_int_field(payload, "pan");
        if (pan >= 0) g_state.pan_invert.store(pan != 0, std::memory_order_relaxed);
    }
}

void drain_bridge_events()
{
    std::lock_guard<std::mutex> lock(g_bridge_mutex);
    uint64_t tail = g_bridge_tail.load(std::memory_order_relaxed);
    uint64_t head = g_bridge_head.load(std::memory_order_relaxed);
    while (tail != head) {
        const BridgeEvent& ev = g_bridge_queue[tail % kBridgeQueueSize];
        apply_bridge_event(ev.name, std::string(ev.payload));
        ++tail;
    }
    g_bridge_tail.store(tail, std::memory_order_relaxed);
}

bool emit_ui_cmd(const char* action)
{
    if (!g_state.bridge_on.load(std::memory_order_relaxed)) return false;
    char payload[96];
    std::snprintf(payload, sizeof payload, "{\"action\":\"%s\"}", action);
    vise_status_t st = g_host.emit_event("ms3d:ui_cmd", payload, VISE_EVENT_EMIT_NONE);
    if (st == VISE_OK) {
        g_state.ev_tx.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    return false;
}

// Despacha ação de clique (roda no tick)
void close_menu();

void dispatch_ui_action(UiAction a, float cx, float cy)
{
    char buf[192];
    if (a == UiAction::kClose) { close_menu(); return; }

    float ox, oy;
    // window_origin será calculado abaixo quando necessário

    if (a == UiAction::kTab) {
        // Índice da aba pelo x do clique (cabeçalho de abas)
        window_origin(ox, oy);
        int tab = static_cast<int>((cx - ox - 8.0f) / 132.0f);
        if (cy - oy > kHeadH + kTabsH) {  // cartões laterais (Tocando)
            float yy = cy - oy;
            tab = yy < 232 ? 1 : yy < 304 ? 4 : yy < 376 ? 5 : 6;
        }
        g_state.tab.store(tab < 0 ? 0 : (tab > 6 ? 6 : tab), std::memory_order_relaxed);
        return;
    }

    if (a == UiAction::kCmd) {
        const char* cmd = nullptr;
        for_each_item(g_state.tab.load(std::memory_order_relaxed),
            [](float, float, const char*) {},
            [&](float x, float y, float w, float h, const Item& it) {
                window_origin(ox, oy);
                if (point_in_rect(cx, cy, ox + x, oy + y, w, h)) cmd = it.cmd;
            });
        if (cmd != nullptr) emit_ui_cmd(cmd);
        return;
    }

    if (a == UiAction::kSrcBt || a == UiAction::kSrcPen) {
        g_state.fonte.store(a == UiAction::kSrcBt ? 0 : 1, std::memory_order_relaxed);
        emit_ui_cmd(a == UiAction::kSrcBt ? "connect:spotify" : "connect:pasta");
        std::snprintf(buf, sizeof buf, "menu: fonte %s", a == UiAction::kSrcBt ? "Bluetooth" : "Pendrive");
        // notice via .luau virá em ms3d:notice
        return;
    }

    const char* name = ui_action_name(a);
    if (name == nullptr) return;

    std::snprintf(buf, sizeof buf, "menu: clique (%.0f, %.0f) -> %s", cx, cy, name);

    // Estado otimista (correção vem do .luau via ms3d:ui_state / ms3d:status)
    if (a == UiAction::kVolPlus || a == UiAction::kVolMinus) {
        int v = g_state.volume.load(std::memory_order_relaxed) + (a == UiAction::kVolPlus ? 10 : -10);
        g_state.volume.store(v < 0 ? 0 : (v > 150 ? 150 : v), std::memory_order_relaxed);
    } else if (a == UiAction::kPanInvert) {
        g_state.pan_invert.store(!g_state.pan_invert.load(std::memory_order_relaxed), std::memory_order_relaxed);
    } else if (a == UiAction::kPlayPause) {
        g_state.sounding.store(!g_state.sounding.load(std::memory_order_relaxed), std::memory_order_relaxed);
    } else if (a == UiAction::kStop) {
        g_state.sounding.store(false, std::memory_order_relaxed);
    }
    emit_ui_cmd(name);
    log_line(buf);
}

// --- Canto do painel (centralizado) ---
inline void window_origin(float& ox, float& oy) noexcept
{
    float vw = g_state.viewport_w.load(std::memory_order_relaxed);
    float vh = g_state.viewport_h.load(std::memory_order_relaxed);
    ox = vw > kWinW ? static_cast<float>(static_cast<int>((vw - kWinW) / 2)) : 0.0f;
    oy = vh > kWinH ? static_cast<float>(static_cast<int>((vh - kWinH) / 2)) : 0.0f;
}

// --- Cursor absoluto (ShowCursor) ---
int show_cursor_force(bool visible)
{
    int c = 0;
    for (int i = 0; i < 64; ++i) {
        c = ShowCursor(visible ? TRUE : FALSE);
        if (visible && c >= 0) break;
        if (!visible && c < 0) break;
    }
    g_state.cursor_counter.store(c, std::memory_order_relaxed);
    return c;
}

void cursor_show()
{
    int mode = g_state.cursor_mode.load(std::memory_order_relaxed);
    if (mode == 0 || mode == 2) {
        int c = show_cursor_force(true);
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
        log_line("menu: cursor MOSTRADO (contador=" + std::to_string(c) + ")");
    } else {
        log_line("menu: cursor de software (modo=1)");
    }
}

void cursor_hide()
{
    int mode = g_state.cursor_mode.load(std::memory_order_relaxed);
    if (mode == 0 || mode == 2) {
        int c = show_cursor_force(false);
        log_line("menu: cursor ESCONDIDO (contador=" + std::to_string(c) + ")");
    } else {
        log_line("menu: cursor de software desligado (modo=1)");
    }
}

// --- Anel de pressionares (produtor: gancho LL) ---
void record_press(int32_t x, int32_t y, bool menu_open)
{
    uint64_t head = g_press_head.load(std::memory_order_relaxed);
    uint64_t tail = g_press_tail.load(std::memory_order_acquire);
    if (head - tail >= kPressRingSize) return;
    g_press_ring[head % kPressRingSize] = PressEvent{x, y, menu_open};
    g_press_head.store(head + 1, std::memory_order_release);
}

// --- Gancho LL de mouse (leitor primário de cliques) ---
class MouseHook {
public:
    bool install()
    {
        if (installed_) return true;
        own_pid_ = GetCurrentProcessId();
        pump_thread_ = std::thread([this] { pump_loop(); });
        for (int i = 0; i < 400 && !pump_ready_; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return installed_;
    }
    void shutdown()
    {
        HHOOK hook = hook_.exchange(nullptr);
        if (hook) UnhookWindowsHookEx(hook);
        DWORD tid = pump_tid_;
        if (tid) PostThreadMessageW(tid, WM_QUIT, 0, 0);
        if (pump_thread_.joinable()) pump_thread_.join();
        installed_ = false;
        s_instance = nullptr;
    }
    void set_menu_open(bool open) { menu_open_ = open; }
    void set_eat_enabled(bool enabled) { eat_enabled_ = enabled; }
    bool installed() const { return installed_; }

private:
    static bool point_over_game(POINT pt, DWORD pid)
    {
        HWND fg = GetForegroundWindow();
        if (!fg) return false;
        DWORD p = 0; GetWindowThreadProcessId(fg, &p);
        if (p == 0 || p != pid) return false;
        RECT rc{}; if (!GetWindowRect(fg, &rc)) return false;
        return pt.x >= rc.left && pt.x < rc.right && pt.y >= rc.top && pt.y < rc.bottom;
    }
    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam)
    {
        if (code >= 0 && lparam) {
            MouseHook* self = s_instance;
            UINT msg = (UINT)wparam;
            MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lparam;
            if (msg == WM_LBUTTONDOWN && self && ms) {
                self->ll_down_ = true;
                if (point_over_game(ms->pt, self->own_pid_))
                    record_press(ms->pt.x, ms->pt.y, self->menu_open_);
            } else if (msg == WM_LBUTTONUP) {
                if (self) self->ll_down_ = false;
            }
            if (self && self->eat_enabled_ && self->menu_open_ && msg == WM_LBUTTONDOWN && ms) {
                if (point_over_game(ms->pt, self->own_pid_)) {
                    self->ll_eaten.fetch_add(1);
                    return 1;  // comido
                }
            }
        }
        return CallNextHookEx(nullptr, code, wparam, lparam);
    }
    void pump_loop()
    {
        s_instance = this;
        pump_tid_ = GetCurrentThreadId();
        HMODULE mod = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)&MouseHook::hook_proc, &mod);
        HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, &MouseHook::hook_proc, mod, 0);
        hook_ = hook;
        installed_ = hook != nullptr;
        pump_ready_ = true;
        MSG m{}; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
        HHOOK leftover = hook_.exchange(nullptr);
        if (leftover) UnhookWindowsHookEx(leftover);
        installed_ = false;
        s_instance = nullptr;
    }
    static MouseHook* s_instance;
    HHOOK hook_ = nullptr;
    bool installed_ = false;
    bool pump_ready_ = false;
    DWORD pump_tid_ = 0;
    std::thread pump_thread_;
    DWORD own_pid_ = 0;
    std::atomic<bool> menu_open_{false};
    std::atomic<bool> eat_enabled_{false};
    std::atomic<bool> ll_down_{false};
    std::atomic<uint64_t> ll_eaten{0};
};
MouseHook* MouseHook::s_instance = nullptr;
MouseHook g_mouse_hook;

// --- Gancho WH_GETMESSAGE (2a camada da trava da câmera) ---
class MsgHook {
public:
    bool install(HWND target, DWORD tid)
    {
        if (installed_) return true;
        HMODULE mod = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)&MsgHook::hook_proc, &mod);
        HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, &MsgHook::hook_proc, mod, tid);
        if (!hook) return false;
        hook_ = hook; target_ = target; installed_ = true;
        return true;
    }
    void uninstall()
    {
        if (hook_) { UnhookWindowsHookEx(hook_); hook_ = nullptr; }
        target_ = nullptr; installed_ = false;
    }
    bool installed() const { return installed_; }

private:
    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam)
    {
        if (code >= 0 && lparam) {
            MSG* m = (MSG*)lparam;
            if (m->message == WM_INPUT && g_state.menu_open.load()) {
                HWND t = target_.load();
                if (t && m->hwnd == t) {
                    BYTE buf[256]; UINT size = sizeof buf;
                    UINT got = GetRawInputData((HRAWINPUT)m->lParam, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER));
                    if (got != (UINT)-1 && got != 0) {
                        RAWINPUT* ri = (RAWINPUT*)buf;
                        if (ri->header.dwType == RIM_TYPEMOUSE) {
                            g_state.wm_input_seen.fetch_add(1);
                            g_state.wm_input_eaten.fetch_add(1);
                            m->message = WM_NULL;  // come o WM_INPUT
                        }
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wparam, lparam);
    }
    std::atomic<HWND> target_{nullptr};
    HHOOK hook_ = nullptr;
    bool installed_ = false;
};
MsgHook g_msg_hook;

// --- Janela só-de-mensagens + raw input (trava da câmera, corrigida) ---
LRESULT CALLBACK raw_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    if (msg == WM_INPUT) {
        BYTE buf[256]; UINT size = sizeof buf;
        GetRawInputData((HRAWINPUT)lparam, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER));
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}
HWND g_raw_hwnd = nullptr;
HMODULE g_raw_mod = nullptr;

bool create_raw_window()
{
    if (g_raw_hwnd) return true;
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)&raw_wnd_proc, &mod)) return false;
    WNDCLASSEXW wc{}; wc.cbSize = sizeof wc; wc.lpfnWndProc = raw_wnd_proc;
    wc.hInstance = mod; wc.lpszClassName = L"MS3DRawSink";
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    g_raw_hwnd = CreateWindowExW(0, L"MS3DRawSink", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, mod, nullptr);
    if (!g_raw_hwnd) return false;
    g_raw_mod = mod;
    return true;
}
void destroy_raw_window()
{
    if (!g_raw_hwnd) return;
    DestroyWindow(g_raw_hwnd); g_raw_hwnd = nullptr;
    UnregisterClassW(L"MS3DRawSink", g_raw_mod); g_raw_mod = nullptr;
}
void drain_raw_input()
{
    if (!g_raw_hwnd) return;
    MSG m{}; for (int i = 0; i < 32; ++i) {
        if (!PeekMessageW(&m, g_raw_hwnd, WM_INPUT, WM_INPUT, PM_REMOVE)) break;
        DispatchMessageW(&m);
    }
}

class RawMouseCapture {
public:
    bool acquire(DWORD& err, HWND target)
    {
        if (active_) return true;
        if (!target) { err = ERROR_INVALID_PARAMETER; return false; }
        RAWINPUTDEVICE cur{}; bool has_saved = false;
        RAWINPUTDEVICE list[16]{}; UINT count = 16;
        UINT n = GetRegisteredRawInputDevices(list, &count, sizeof list[0]);
        if (n != (UINT)-1) {
            for (UINT i = 0; i < n; ++i) {
                if (list[i].usUsagePage == 0x01 && list[i].usUsage == 0x02) {
                    if (list[i].hwndTarget != target) { cur = list[i]; has_saved = true; }
                    break;
                }
            }
        }
        RAWINPUTDEVICE rid{}; rid.usUsagePage = 0x01; rid.usUsage = 0x02;
        rid.dwFlags = RIDEV_INPUTSINK; rid.hwndTarget = target;
        if (RegisterRawInputDevices(&rid, 1, sizeof rid)) {
            active_ = true; target_ = target; saved_ = cur; has_saved_ = has_saved;
            g_state.raw_capture_ok.fetch_add(1);
            return true;
        }
        err = GetLastError(); g_state.raw_capture_fail.fetch_add(1);
        return false;
    }
    std::string release()
    {
        if (!active_) return {};
        RAWINPUTDEVICE rid{};
        if (has_saved_) { rid = saved_; }
        else { rid.usUsagePage = 0x01; rid.usUsage = 0x02; rid.dwFlags = RIDEV_REMOVE; rid.hwndTarget = nullptr; }
        if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) {
            return "FALHOU ao devolver (GetLastError=" + std::to_string(GetLastError()) + ")";
        }
        active_ = false; target_ = nullptr;
        return has_saved_ ? "registro do jogo restaurado" : "registro removido";
    }
    bool active() const { return active_; }
private:
    bool active_ = false; bool has_saved_ = false; RAWINPUTDEVICE saved_{}; HWND target_ = nullptr;
};

// --- Config (.ini ao lado da .asi) ---
int read_cursor_mode(const std::wstring& dll_dir)
{
    std::wstring ini = dll_dir;
    if (!ini.empty() && ini.back() != L'\\') ini += L'\\';
    ini += L"MuseSound3DMenu.ini";
    const int v = static_cast<int>(GetPrivateProfileIntW(L"spike", L"cursor_mode", 1, ini.c_str()));
    if (v < 0 || v > 2) return 0;
    return v;
}

// --- Desenho HUD (render thread do overlay) ---
void VISE_CALL on_hud(void* /*user*/, const vise_draw_api_v1* draw)
{
    if (!draw || !draw->draw_rect || !draw->draw_text_px) return;
    g_state.viewport_w.store(draw->viewport_width, std::memory_order_relaxed);
    g_state.viewport_h.store(draw->viewport_height, std::memory_order_relaxed);
    if (!g_state.menu_open.load(std::memory_order_relaxed)) return;

    auto rect = [&](float x, float y, float w, float h, Rgba c, float r) {
        draw->draw_rect(draw->ctx, x, y, w, h, c.r, c.g, c.b, c.a, r);
    };
    auto text_px = [&](float x, float y, const char* s, float size, int32_t wgt, Rgba c, int32_t align) {
        vise_str_view_t v{s, std::strlen(s)};
        draw->draw_text_px(draw->ctx, x, y, v, size, wgt, c.r, c.g, c.b, c.a, align);
    };

    const int fonte = g_state.fonte.load(std::memory_order_relaxed);
    const bool sounding = g_state.sounding.load(std::memory_order_relaxed);
    const bool pan = g_state.pan_invert.load(std::memory_order_relaxed);
    const int volume = g_state.volume.load(std::memory_order_relaxed);
    const bool audio_ok = g_state.audio_seen.load(std::memory_order_relaxed);
    const int tab = g_state.tab.load(std::memory_order_relaxed);
    const int tidx = g_state.track_idx.load(std::memory_order_relaxed);
    const int nidx = g_state.notice_idx.load(std::memory_order_relaxed);
    const float mx = g_state.mouse_x.load(std::memory_order_relaxed);
    const float my = g_state.mouse_y.load(std::memory_order_relaxed);
    float ox, oy;
    window_origin(ox, oy);

    auto box = [&](float x, float y, float w, float h, Rgba c, float r) { rect(ox + x, oy + y, w, h, c, r); };
    auto outline = [&](float x, float y, float w, float h, Rgba c, float r) {
        if (draw->draw_rect_outline)
            draw->draw_rect_outline(draw->ctx, ox + x, oy + y, w, h, c.r, c.g, c.b, c.a, r, 1.0f);
    };
    auto width_of = [&](const char* str, float size) {
        float tw = 0.0f, th = 0.0f;
        if (draw->measure_text_px) {
            vise_str_view_t v{str, std::strlen(str)};
            draw->measure_text_px(draw->ctx, v, size, VISE_TEXT_WEIGHT_BOLD, &tw, &th);
        } else tw = 0.5f * size * static_cast<float>(std::strlen(str));
        return tw;
    };
    auto label = [&](float x, float y, const char* str, float size, Rgba c) {
        text_px(ox + x, oy + y, str, size, VISE_TEXT_WEIGHT_BOLD, c, VISE_TEXT_ALIGN_LEFT);
    };
    auto centered = [&](float x, float y, float w, const char* str, float size, Rgba c) {
        label(x + (w - width_of(str, size)) * 0.5f, y, str, size, c);
    };
    auto hovered = [&](float x, float y, float w, float h) {
        return point_in_rect(mx, my, ox + x, oy + y, w, h);
    };
    auto button = [&](float x, float y, float w, float h, const char* str, bool on) {
        const Rgba bg = on ? kColAccent : (hovered(x, y, w, h) ? kColBtnHover : kColBtn);
        box(x, y, w, h, bg, 8.0f);
        if (!on) outline(x, y, w, h, kColBorder, 8.0f);
        centered(x, y + (h - 16.0f) * 0.5f, w, str, 16.0f, kColText);
    };
    auto circle = [&](float x, float y, float d, Rgba c) { box(x, y, d, d, c, d * 0.5f); };
    auto tri = [&](float cx, float cy, float s, int dir) {
        for (float i = -s; i <= s; i += 1.0f) {
            float len = 1.6f * s * (1.0f - std::fabs(i) / s);
            float x = dir > 0 ? cx - 0.7f * s : cx + 0.7f * s - len;
            box(x, cy + i, len, 1.2f, kColText, 0.0f);
        }
    };
    auto transport = [&](float x, float y, float d, int kind) {
        const bool main = kind == 0;
        circle(x, y, d, main ? kColAccent : (hovered(x, y, d, d) ? kColBtnHover : kColBtn));
        float cx = x + d * 0.5f, cy = y + d * 0.5f;
        if (kind == 0 && sounding) { box(cx - 8, cy - 10, 5, 20, kColText, 1); box(cx + 3, cy - 10, 5, 20, kColText, 1); }
        else if (kind == 0) tri(cx + 2, cy, 11, 1);
        else if (kind == 1) { box(cx - 10, cy - 8, 3, 16, kColText, 1); tri(cx + 2, cy, 8, -1); }
        else if (kind == 2) { box(cx + 7, cy - 8, 3, 16, kColText, 1); tri(cx - 2, cy, 8, 1); }
        else if (kind == 3) box(cx - 8, cy - 8, 16, 16, kColText, 2);
        else { box(cx - 9, cy - 9, 18, 18, kColText, 9); box(cx - 6, cy - 6, 12, 12, hovered(x, y, d, d) ? kColBtnHover : kColBtn, 6); tri(cx + 8, cy - 6, 5, 1); }
    };

    char buf[256];
    const char* track = g_state.track_text[tidx][0] != '\0' ? g_state.track_text[tidx] : "Nenhuma faixa";

    // Painel + cabeçalho
    box(0, 0, kWinW, kWinH, kColWinBg, 16.0f);
    box(0, 0, kWinW, kHeadH, kColTitleBg, 16.0f);
    box(18, 13, 44, 44, kColAccent, 10.0f);
    box(29, 30, 5, 18, kColText, 2);
    box(38, 22, 5, 26, kColText, 2);
    box(47, 34, 5, 14, kColText, 2);
    label(76, 12, "MUSE SOUND3D", 27.0f, kColText);
    label(77, 45, "SOM NA CAIXA", 12.0f, kColMuted);
    button(600, 16, 132, 38, "BLUETOOTH", fonte == 0);
    button(736, 16, 124, 38, "PENDRIVE", fonte != 0);
    button(880, 16, 40, 38, "X", false);

    // Abas
    box(0, kHeadH, kWinW, kTabsH, kColTabsBg, 0.0f);
    const char* tabs[7] = {"TOCANDO", "CAIXAS", "AJUSTE", "FALANTES", "PORTAS", "LUZES LED", "DIAGNÓSTICO"};
    for (int i = 0; i < 7; ++i)
        button(8.0f + 132.0f * static_cast<float>(i), 77, 128, 38, tabs[i], tab == i);

    if (tab == 0) {
        box(kSideX, 122, 1, kBarY - 122, kColBorder, 0);
        centered(0, 146, kSideX, "TOCANDO AGORA", 18.0f, kColAccent);
        if (draw->push_clip_rect) {
            draw->push_clip_rect(draw->ctx, ox + 20, oy + 176, 560, 40);
            float tw = width_of(track, 26.0f);
            label(tw < 560 ? (kSideX - tw) * 0.5f : 20.0f, 182, track, 26.0f, kColText);
            draw->pop_clip_rect(draw->ctx);
        } else centered(0, 182, kSideX, track, 26.0f, kColText);
        std::snprintf(buf, sizeof buf, "Fonte: %s  |  %s", fonte == 0 ? "Spotify" : "Pendrive", sounding ? "Tocando" : "Pausado");
        centered(0, 224, kSideX, buf, 15.0f, kColMuted);
        transport(166, 262, 50, 4);
        transport(226, 262, 50, 1);
        transport(286, 258, 58, 0);
        transport(354, 262, 50, 3);
        transport(414, 262, 50, 2);
        button(112, 336, 190, 44, "« Álbum anterior", false);
        button(312, 336, 190, 44, "Próximo álbum »", false);
        circle(532, 138, 46, pan ? kColBtnOn : kColDanger);
        centered(532, 152, 46, "L/R", 15.0f, kColText);
        label(620, 140, audio_ok ? "SEÇÕES  |  som conectado" : "SEÇÕES", 15.0f, kColMuted);
        const char* names[4] = {"Caixas", "Alto-falantes", "Portas e carga", "Diagnóstico"};
        for (int i = 0; i < 4; ++i) {
            float y = 168.0f + 72.0f * static_cast<float>(i);
            box(620, y, 300, 62, hovered(620, y, 300, 62) ? kColBtnHover : kColBtn, 10.0f);
            label(636, y + 12, names[i], 17.0f, kColText);
            label(636, y + 37, "Abrir", 13.0f, kColMuted);
            label(894, y + 19, "›", 22.0f, kColAccent);
        }
    } else {
        for_each_item(tab,
            [&](float x, float y, const char* title) { label(x, y, title, 13.0f, kColAccent); },
            [&](float x, float y, float w, float h, const Item& it) {
                box(x, y, w, h, hovered(x, y, w, h) ? kColBtnHover : kColBtn, 6.0f);
                centered(x, y + 6.0f, w, it.label, 13.0f, kColText);
            });
    }

    // Barra de player
    box(0, kBarY, kWinW, kBarH, kColTabsBg, 0.0f);
    box(18, 498, 52, 52, kColBtnHover, 10.0f);
    if (draw->push_clip_rect) draw->push_clip_rect(draw->ctx, ox + 82, oy + 498, 232, 52);
    label(82, 505, track, 15.0f, kColText);
    label(82, 529, fonte == 0 ? "Spotify" : "Pendrive", 13.0f, kColMuted);
    if (draw->pop_clip_rect) draw->pop_clip_rect(draw->ctx);
    transport(330, 502, 44, 1);
    transport(384, 497, 54, 0);
    transport(448, 502, 44, 2);
    label(540, 516, "VOL", 15.0f, kColMuted);
    button(590, 504, 40, 40, "-", false);
    button(826, 504, 40, 40, "+", false);
    float fill = volume < 0 ? 0.0f : (volume > 150 ? 1.0f : volume / 150.0f);
    box(642, 520, 172, 8, kColBtnHover, 4.0f);
    box(642, 520, 172 * fill, 8, kColAccent, 4.0f);
    circle(642 + 172 * fill - 10, 514, 20, kColText);
    std::snprintf(buf, sizeof buf, "%d%%", volume);
    label(878, 516, buf, 16.0f, kColAccent);

    // Rodapé
    std::snprintf(buf, sizeof buf, "Última ação: %s", g_state.last_notice[nidx][0] != '\0' ? g_state.last_notice[nidx] : "menu aberto");
    label(18, kFootY + 11, buf, 13.0f, kColMuted);
    label(778, kFootY + 11, "F4 fecha  |  MuseSound3DMenu", 13.0f, kColMuted);
}

// --- Abertura / fechamento do menu ---
void close_menu();
using BlockGameInputFn = void (*)(uint32_t);
BlockGameInputFn g_block_game_input = nullptr;

void open_menu()
{
    g_state.menu_open.store(true, std::memory_order_relaxed);
    g_mouse_hook.set_menu_open(true);
    if (g_state.vicehook_present.load(std::memory_order_relaxed)) {
        g_block_game_input(kVhBlockKeyboard | kVhBlockMouse);
        g_state.block_armed.store(true, std::memory_order_relaxed);
        log_line("menu: ABERTO (F4) — bloqueio ViceHook armado");
    } else {
        log_line("menu: ABERTO (F4) — sem ViceHook (clique via gancho LL)");
    }
    DWORD raw_err = 0;
    if (g_raw_capture.acquire(raw_err, g_raw_hwnd)) {
        g_state.raw_capture_active.store(true, std::memory_order_relaxed);
        log_line("menu: camera: raw input REGISTRADO (RIDEV_INPUTSINK)");
    } else {
        g_state.raw_capture_active.store(false, std::memory_order_relaxed);
        log_line("menu: camera: AVISO raw input falhou (" + std::to_string(raw_err) + ")");
    }
    HWND fg = GetForegroundWindow();
    DWORD tid = 0;
    if (fg) tid = GetWindowThreadProcessId(fg, nullptr);
    if (fg && tid && g_msg_hook.install(fg, tid)) {
        log_line("menu: camera: WH_GETMESSAGE instalado (2a camada)");
    } else {
        log_line("menu: camera: AVISO WH_GETMESSAGE falhou");
    }
    cursor_show();
    log_line("menu: ABERTO — viewport " + std::to_string(static_cast<int>(g_state.viewport_w.load())) + "x" + std::to_string(static_cast<int>(g_state.viewport_h.load())));
}

void close_menu()
{
    g_state.menu_open.store(false, std::memory_order_relaxed);
    g_mouse_hook.set_menu_open(false);
    g_state.block_armed.store(false, std::memory_order_relaxed);
    log_line("menu: FECHADO (F4)");
    if (g_raw_capture.active()) {
        std::string res = g_raw_capture.release();
        g_state.raw_capture_active.store(false, std::memory_order_relaxed);
        log_line("menu: camera: " + res);
    }
    if (g_msg_hook.installed()) g_msg_hook.uninstall();
    cursor_hide();
}
RawMouseCapture g_raw_capture;

// --- Dreno do anel de pressionares (consumidor: on_tick) ---
void drain_press_events(HWND fg, bool fg_is_game)
{
    uint64_t head = g_press_head.load(std::memory_order_acquire);
    uint64_t tail = g_press_tail.load(std::memory_order_relaxed);
    while (tail != head) {
        PressEvent ev = g_press_ring[tail % kPressRingSize];
        POINT cl{ev.x, ev.y};
        float cx, cy;
        if (fg_is_game && fg && ScreenToClient(fg, &cl)) {
            cx = static_cast<float>(cl.x);
            cy = static_cast<float>(cl.y);
        } else {
            cx = g_state.mouse_x.load(std::memory_order_relaxed);
            cy = g_state.mouse_y.load(std::memory_order_relaxed);
        }
        char buf[192];
        std::snprintf(buf, sizeof buf, "menu: botao visto (menu=%s, %.0f, %.0f)", ev.menu_open ? "aberto" : "fechado", cx, cy);
        log_line(buf);
        if (ev.menu_open) {
            UiAction hit = hit_test_ui(cx, cy);
            if (hit != UiAction::kNone) {
                g_state.clicks.fetch_add(1, std::memory_order_relaxed);
                dispatch_ui_action(hit, cx, cy);
            } else {
                uint64_t n = g_state.clicks_missed.fetch_add(1, std::memory_order_relaxed) + 1;
                std::snprintf(buf, sizeof buf, "menu: clique (%.0f, %.0f) FORA dos botoes (fora total %llu)", cx, cy, static_cast<unsigned long long>(n));
                log_line(buf);
            }
        }
        ++tail;
    }
    g_press_tail.store(tail, std::memory_order_release);
}

// --- Tick (input + log) ---
void VISE_CALL on_tick(void* /*user*/, double dt_seconds)
{
    static bool prev_f4 = false;
    static bool prev_lb = false;
    static bool was_open = false;
    static std::chrono::steady_clock::time_point last_toggle{};
    static double status_acc = 0.0;

    drain_bridge_events();

    HWND fg = GetForegroundWindow();
    DWORD fg_pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fg_pid);
    const bool fg_is_game = fg != nullptr && fg_pid == GetCurrentProcessId();

    const bool f4_down = fg_is_game && (GetAsyncKeyState(kVkMenu) & 0x8000) != 0;
    if (f4_down && !prev_f4) {
        auto now = std::chrono::steady_clock::now();
        if (last_toggle.time_since_epoch().count() == 0 ||
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last_toggle).count() >= 300) {
            last_toggle = now;
            g_state.f4_count.fetch_add(1, std::memory_order_relaxed);
            if (g_state.menu_open.load(std::memory_order_relaxed)) close_menu();
            else open_menu();
        } else {
            g_state.f4_debounced.fetch_add(1, std::memory_order_relaxed);
        }
    }
    prev_f4 = f4_down;

    if (g_state.menu_open.load(std::memory_order_relaxed)) {
        if (g_state.vicehook_present.load(std::memory_order_relaxed))
            g_block_game_input(kVhBlockKeyboard | kVhBlockMouse);
        if (g_raw_capture.active()) drain_raw_input();

        POINT pt{};
        if (GetCursorPos(&pt)) {
            POINT cl = pt;
            if (fg_is_game && ScreenToClient(fg, &cl)) {
                g_state.mouse_x.store(static_cast<float>(cl.x), std::memory_order_relaxed);
                g_state.mouse_y.store(static_cast<float>(cl.y), std::memory_order_relaxed);
            }
            UiAction hov = hit_test_ui(
                g_state.mouse_x.load(std::memory_order_relaxed),
                g_state.mouse_y.load(std::memory_order_relaxed));
            g_state.hover_action.store(static_cast<int>(hov), std::memory_order_relaxed);
        }

        const bool ll_active = g_state.ll_reader_active.load(std::memory_order_relaxed) && g_mouse_hook.installed();
        if (ll_active) {
            drain_press_events(fg, fg_is_game);
            prev_lb = (GetAsyncKeyState(kVkLButton) & 0x8000) != 0;
            was_open = true;
        } else {
            SHORT lb_state = GetAsyncKeyState(kVkLButton);
            bool lb_down = (lb_state & 0x8000) != 0;
            bool lb_pressed = (lb_state & 0x0001) != 0;
            if (!was_open) {
                prev_lb = lb_down;
            } else if (!prev_lb && (lb_down || lb_pressed)) {
                float mx = g_state.mouse_x.load(std::memory_order_relaxed);
                float my = g_state.mouse_y.load(std::memory_order_relaxed);
                UiAction hit = hit_test_ui(mx, my);
                if (hit != UiAction::kNone) {
                    g_state.clicks.fetch_add(1, std::memory_order_relaxed);
                    dispatch_ui_action(hit, mx, my);
                } else {
                    uint64_t n = g_state.clicks_missed.fetch_add(1, std::memory_order_relaxed) + 1;
                    char buf[160];
                    std::snprintf(buf, sizeof buf, "menu: clique (%.0f, %.0f) FORA dos botoes (fora total %llu)", mx, my, static_cast<unsigned long long>(n));
                    log_line(buf);
                }
            }
            prev_lb = lb_down;
            was_open = true;
        }
    } else {
        prev_lb = false;
        was_open = false;
    }

    status_acc += dt_seconds;
    if (status_acc >= 10.0) {
        status_acc = 0.0;
        char buf[384];
        std::snprintf(buf, sizeof buf,
            "menu: status | menu=%s cliques=%llu fora=%llu botao_visto=%llu mouse=(%.0f,%.0f) vicehook=%s bloqueio=%s ll_comidos=%llu leitor=%s wm_in=%llu/%llu dx=%llu raw=%s f4=%llu debounce=%llu cursor_ctr=%d ponte=%s ev_tx=%llu ev_rx=%llu fonte=%s vol=%d som=%s",
            g_state.menu_open.load(std::memory_order_relaxed) ? "aberto" : "fechado",
            static_cast<unsigned long long>(g_state.clicks.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.clicks_missed.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.press_seen.load(std::memory_order_relaxed)),
            g_state.mouse_x.load(std::memory_order_relaxed), g_state.mouse_y.load(std::memory_order_relaxed),
            g_state.vicehook_present.load(std::memory_order_relaxed) ? "sim" : "nao",
            g_state.block_armed.load(std::memory_order_relaxed) ? "armado" : "desarmado",
            static_cast<unsigned long long>(g_state.ll_eaten.load(std::memory_order_relaxed)),
            (g_state.ll_reader_active.load(std::memory_order_relaxed) && g_mouse_hook.installed()) ? "LL" : "poll",
            static_cast<unsigned long long>(g_state.wm_input_seen.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.wm_input_eaten.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.wm_input_dx.load(std::memory_order_relaxed)),
            g_state.raw_capture_active.load(std::memory_order_relaxed) ? "ativo" : "off",
            static_cast<unsigned long long>(g_state.f4_count.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.f4_debounced.load(std::memory_order_relaxed)),
            g_state.cursor_counter.load(std::memory_order_relaxed),
            g_state.bridge_on.load(std::memory_order_relaxed) ? "on" : "off",
            static_cast<unsigned long long>(g_state.ev_tx.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(g_state.ev_rx.load(std::memory_order_relaxed)),
            g_state.fonte.load(std::memory_order_relaxed) == 0 ? "spotify" : "pasta",
            g_state.volume.load(std::memory_order_relaxed),
            g_state.sounding.load(std::memory_order_relaxed) ? "tocando" : "parado");
        log_line(buf);
    }
}

// --- Entrada / saída do plugin ---
std::wstring g_dll_dir;
vise::Host g_host;
vise_handle_t g_tick_handle{};
vise_handle_t g_hud_handle{};
vise_handle_t g_ev_status_handle{};
vise_handle_t g_ev_notice_handle{};
vise_handle_t g_ev_state_handle{};
bool g_registered = false;

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        vise::Host api(host);
        if (api.check() != VISE_OK) return VISE_ERR_INVALID_ARG;
        if (!info) return VISE_ERR_INVALID_ARG;
        if (g_registered) return VISE_ERR_ALREADY_REGISTERED;

        g_dll_dir = dll_directory();
        g_log.open(g_dll_dir);

        int mode = read_cursor_mode(g_dll_dir);
        g_state.cursor_mode.store(mode, std::memory_order_relaxed);
        log_line("MuseSound3DMenu v1.0 inicializado (menu nativo integrado — F4 abre/fecha; design v6.1)");

        // ViceHook
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        if (vh) {
            auto fn = reinterpret_cast<BlockGameInputFn>(GetProcAddress(vh, "blockGameInput"));
            if (fn) {
                g_block_game_input = fn;
                g_state.vicehook_present.store(true, std::memory_order_relaxed);
                log_line("menu: ViceHook.dll OK, blockGameInput resolvido");
            }
        }

        g_mouse_hook.set_eat_enabled(!g_state.vicehook_present.load(std::memory_order_relaxed));
        if (g_mouse_hook.install()) {
            g_state.ll_reader_active.store(true, std::memory_order_relaxed);
            log_line("menu: leitor de clique: LL instalado");
        } else {
            log_line("menu: AVISO gancho LL falhou — clique cai para poll");
        }

        if (create_raw_window())
            log_line("menu: janela de raw input criada (HWND_MESSAGE)");
        else
            log_line("menu: AVISO janela de raw input falhou");

        if (api.has_events()) {
            if (api.subscribe_event("ms3d:status", on_bridge_event, nullptr, &g_ev_status_handle) == VISE_OK &&
                api.subscribe_event("ms3d:notice", on_bridge_event, nullptr, &g_ev_notice_handle) == VISE_OK &&
                api.subscribe_event("ms3d:ui_state", on_bridge_event, nullptr, &g_ev_state_handle) == VISE_OK) {
                g_state.bridge_on.store(true, std::memory_order_relaxed);
                log_line("menu: ponte ms3d:* assinada (status/notice/ui_state)");
            } else {
                log_line("menu: AVISO assinatura ms3d:* parcial");
                g_state.bridge_on.store(true, std::memory_order_relaxed);
            }
        } else {
            log_line("menu: AVISO host sem events — ponte desligada");
        }

        if (api.fill_info(info, kPluginName, kVersion, "Muse/Juan (GPL-3.0)") != VISE_OK)
            return VISE_ERR_INVALID_ARG;
        if (api.register_tick(on_tick, nullptr, &g_tick_handle) != VISE_OK)
            return VISE_ERR_INVALID_ARG;

        if (api.has_overlay_draw() && api.register_hud(on_hud, nullptr, &g_hud_handle) == VISE_OK) {
            g_state.hud_available.store(true, std::memory_order_relaxed);
            log_line("menu: HUD registrado (overlay_draw)");
        } else {
            log_line("menu: AVISO register_hud falhou — sem desenho");
        }

        g_host = api;
        g_registered = true;
        log_line("menu: init OK — aperte F4 no jogo");
        return VISE_OK;
    } catch (...) {
        g_mouse_hook.shutdown();
        destroy_raw_window();
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g_registered || host != g_host.get()) return;
        if (g_state.menu_open.load(std::memory_order_relaxed)) close_menu();
        g_raw_capture.release();
        destroy_raw_window();
        g_msg_hook.uninstall();
        g_mouse_hook.shutdown();
        if (g_ev_status_handle) g_host.unsubscribe_event(g_ev_status_handle);
        if (g_ev_notice_handle) g_host.unsubscribe_event(g_ev_notice_handle);
        if (g_ev_state_handle) g_host.unsubscribe_event(g_ev_state_handle);
        if (g_hud_handle) g_host.unregister_hud(g_hud_handle);
        if (g_tick_handle) g_host.unregister_tick(g_tick_handle);
        log_line("menu: shutdown OK");
        g_log.close();
        g_host = vise::Host{};
        g_registered = false;
    } catch (...) {
        // nunca deixar excecao cruzar a fronteira ABI
    }
}

}  // namespace

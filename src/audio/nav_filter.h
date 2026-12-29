// nav_filter.h — v0.3.13: filtro de teclas de navegação do ImGui (setas,
// Enter, Espaço, Tab, PgUp/PgDn, Home/End) enquanto o menu está aberto.
//
// POR QUE ESTE FILTRO EXISTE (causa provada no fonte do VISE, árvore
// local em ~/workspace/spotify-box-research/vise/, tag v1.1.0 — o Juan
// roda VISE 0.2.0, ABI 1.11, e os trechos abaixo têm o mesmo
// comportamento nas duas linhas, como as v0.3.11/v0.3.12 já provaram
// em jogo para Insert+F6 e no_move/no_resize):
//   * O host liga a navegação por teclado do ImGui GLOBALMENTE:
//     core/src/dx12_imgui_overlay.cpp:4178 —
//     io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard.
//   * O WndProc do overlay entrega TODAS as mensagens de teclado ao
//     ImGui (ImGui_ImplWin32_WndProcHandler) quando o overlay está
//     visível, e as engole quando io.WantCaptureKeyboard
//     (dx12_imgui_overlay.cpp, ~linhas 5818-5845). As setas NUNCA passam
//     pelo input do jogo — a trava do .luau (DISABLE_CONTROL_ACTION,
//     121 controles) bloqueia os controles DO JOGO, não o WndProc.
//   * O plugin luau do host NÃO expõe como desligar a navegação: o
//     enum de flags da janela (plugins/luau/include/vise_luau.h:41-48)
//     tem só no_title/no_resize/no_move/no_bg/auto_resize, e o
//     Script::ui_window (plugins/luau/src/plugin.cpp:8114-8122) lê
//     SÓ essas 5 chaves — não existe opção no_nav. O bridge
//     (core/src/dx12_imgui_overlay.cpp:669-686, bridge_begin_window)
//     mapeia os bits 0x01-0x10 para NoTitleBar/NoResize/NoMove/
//     NoBackground/AlwaysAutoResize — nada para NoNav. O .luau não tem
//     como limpar o foco nem tocar no ImGuiIO.
//   * O QUE AS SETAS FAZEM DE FATO (provado no draw do .luau v5.11 +
//     semântica do ImGui): TODA linha do menu é um vise.ui.button()
//     (navegável), e há checkboxes e sliders (navegáveis também). Com
//     NavEnableKeyboard, as setas movem o FOCO do ImGui entre esses
//     botões e, no limite, ROLAM a janela rolável; Enter/Espaço num
//     botão focado fazem ImGui::Button() retornar true — ou seja, o
//     .luau ATIVARIA a linha focada (activate_row) mesmo com o teclado
//     "desligado" no .luau desde a v5.10 (zero pressed("UP/DOWN/...")).
//     O hl ("> " na lista) é conceito do .luau e NÃO é o foco do ImGui:
//     as setas mexem no foco/rolagem do ImGui sem tocar no hl — por
//     isso o Juan vê o menu "interagindo" com as setas sem nada mudar
//     no hl. O log do teste (vise-bf3bfc35.log) não registra foco nem
//     teclas, então o sintoma só é provado pelo relato dele + este
//     caminho no código.
//   * O CONSERTO LIMPO é no host (docs/vise-host-patch-no-nav.md):
//     uma opção no_nav no plugin luau mapeando para
//     ImGuiWindowFlags_NoNav — o mesmo padrão do no_move da v0.3.12.
//     Mas o patch vive FORA do nosso repo: o Juan precisaria de um
//     VISE com o patch ou do upstream. Este filtro é o melhor que o
//     NOSSO lado pode fazer HOJE, e o .luau v5.12 já passa
//     no_nav = true (forward-compat: ignorado pelo VISE 0.2.0, lido
//     por um host com o patch — chaves desconhecidas na tabela são
//     ignoradas, sem erro: read_opt_table_bool só lê as chaves que
//     conhece, plugin.cpp:1543-1557).
//
// COMO O FILTRO FUNCIONA (WH_KEYBOARD_LL — gancho de baixo nível):
//   * Uma thread dedicada com message pump instala o gancho UMA VEZ
//     no init do plugin; o callback roda nessa thread e NÃO FAZ I/O:
//     só atomic loads, GetForegroundWindow/GetWindowThreadProcessId
//     e um contador atômico. Sem log, sem lock, sem alocação — o
//     Windows descarta ganchos LL lentos (LowLevelHooksTimeout), então
//     o proc tem que ser instantâneo.
//   * VETA SÓ: keydown (WM_KEYDOWN/WM_SYSKEYDOWN) das 11 teclas de
//     navegação do ImGui (setas, Tab, Enter, Espaço, PgUp, PgDn,
//     Home, End) — e SÓ quando (a) o menu está aberto (ms3d:menu,
//     o mesmo flag do Insert+F6) E (b) a janela em primeiro plano
//     pertence ao processo do jogo (GetWindowThreadProcessId ==
//     GetCurrentProcessId). Fora do jogo (alt-tab), tudo passa.
//   * NUNCA VETA: WASD, F4 (fechar o menu), Escape, Alt, teclas de
//     mídia, e NUNCA input injetado (LLKHF_INJECTED — o nosso próprio
//     SendInput de Insert/F6 e as teclas de mídia passam sempre).
//     Keyup NUNCA é vetado (o ImGui só age no keydown).
//   * Se a instalação falhar, o plugin segue SEM o filtro (fail-open:
//     loga uma vez "nav filter indisponivel" e o bug persiste — nada
//     quebra). No shutdown, desinstala o gancho e para a thread.
//   * Contador de vetos (blocked_) vai para a linha de status de 10 s
//     ("nav=N") — é o diagnóstico do próximo teste: se o log mostrar
//     nav>0 com o menu aberto, o filtro está segurando as teclas.
//
// RISCOS AVALIADOS (com rigor — este é o mecanismo mais invasivo do
// plugin até aqui, e por isso a decisão está documentada):
//   * Gancho global: TODA tecla do sistema passa pelo proc enquanto
//     instalado — mas o proc só veta no caso estreito acima; fora dele
//     é um CallNextHookEx imediato (microssegundos). O custo é um
//     call por tecla, igual a qualquer gancho LL.
//   * Dessincronia do menu_open (o plugin achar que o menu está
//     aberto quando fechou): o veto só atinge o CAMINHO DE MENSAGEM.
//     O jogo lê as teclas por estado assíncrono (GetAsyncKeyState),
//     que o gancho NÃO toca — o movimento/câmera com as setas continua
//     funcionando no jogo. E com o menu fechado o overlay não está
//     visível, então o ImGui nem receberia as teclas. Impacto ~zero.
//   * Thread do pump morrer: o gancho para de disparar (fail-open —
//     o bug volta, nada quebra). O pump não faz nada além de
//     GetMessage, então não há o que travar.
//   * Desinstalar: UnhookWindowsHookEx + WM_QUIT na thread, com join
//     — sem chamar código descarregado (o proc vive nesta .asi e o
//     gancho morre antes do log fechar).
//   * Anti-cheat/óptica: é um gancho de teclado global dentro de um
//     mod de single-player, num loader que já hooka WndProc e input.
//     O patch do host (NoNav) continua sendo o conserto limpo e deve
//     substituir este filtro quando existir um VISE com ele.
//
// Funções puras e testáveis (smoke/test_0313.cpp): is_nav_key e
// nav_key_blocked não dependem do host nem do estado do plugin.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include <windows.h>

namespace ms3d {

// Teclas de navegação do ImGui (valores VK em decimal, mesmo estilo do
// kMenuKeys em menu_f6.h). Enter/Espaço entram porque ativam o botão
// focado; Tab/PgUp/PgDn/Home/End movem o foco ou rolam a janela.
inline bool is_nav_key(int vk)
{
    switch (vk) {
        case 0x09:  // VK_TAB
        case 0x0D:  // VK_RETURN
        case 0x20:  // VK_SPACE
        case 0x21:  // VK_PRIOR (PgUp)
        case 0x22:  // VK_NEXT (PgDn)
        case 0x23:  // VK_END
        case 0x24:  // VK_HOME
        case 0x25:  // VK_LEFT
        case 0x26:  // VK_UP
        case 0x27:  // VK_RIGHT
        case 0x28:  // VK_DOWN
            return true;
        default:
            return false;
    }
}

// Decisão pura do veto. Vetar SOMENTE quando as três condições valem
// juntas: tecla de navegação + menu aberto + janela em primeiro plano
// do processo do jogo. Input injetado (SendInput — nosso Insert/F6 e
// as teclas de mídia) NUNCA é vetado. Fora do menu, fora do jogo ou
// com tecla que não é de navegação: passa tudo.
inline bool nav_key_blocked(int vk, bool menu_open, bool foreground_is_game,
                            bool injected)
{
    if (injected) return false;
    if (!menu_open || !foreground_is_game) return false;
    return is_nav_key(vk);
}

class NavFilter {
  public:
    NavFilter() = default;
    NavFilter(const NavFilter&) = delete;
    NavFilter& operator=(const NavFilter&) = delete;

    // Instala o gancho (uma vez; idempotente). Retorna false se a
    // instalação falhar — o plugin segue sem o filtro (fail-open).
    // O gancho é instalado DENTRO da thread do pump (o callback LL
    // roda na thread que instalou, e ela precisa de message pump);
    // install() espera até ~2 s pela confirmação.
    bool install()
    {
        if (installed_.load(std::memory_order_acquire)) return true;
        own_pid_ = GetCurrentProcessId();
        pump_ready_.store(false, std::memory_order_release);
        pump_thread_ = std::thread([this] { pump_loop(); });
        for (int i = 0; i < 400 &&
                        !pump_ready_.load(std::memory_order_acquire);
             ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return installed_.load(std::memory_order_acquire);
    }

    // Desinstala o gancho e para a thread do pump (idempotente).
    // Chamado no shutdown do plugin, antes do log fechar.
    void shutdown()
    {
        const HHOOK hook =
            hook_.exchange(nullptr, std::memory_order_acq_rel);
        if (hook != nullptr) UnhookWindowsHookEx(hook);
        const DWORD tid = pump_thread_id_.load(std::memory_order_acquire);
        if (tid != 0) PostThreadMessageW(tid, WM_QUIT, 0, 0);
        if (pump_thread_.joinable()) pump_thread_.join();
        installed_.store(false, std::memory_order_release);
        s_instance = nullptr;
    }

    void set_menu_open(bool open)
    {
        menu_open_.store(open, std::memory_order_release);
    }
    bool menu_open() const
    {
        return menu_open_.load(std::memory_order_acquire);
    }
    uint64_t blocked() const
    {
        return blocked_.load(std::memory_order_acquire);
    }
    bool installed() const
    {
        return installed_.load(std::memory_order_acquire);
    }

  private:
    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam)
    {
        // Caminho rápido: só keydown importa para a navegação do ImGui.
        // NADA de I/O aqui: o Windows descarta ganchos LL lentos.
        if (code >= 0 && (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN)) {
            const KBDLLHOOKSTRUCT* kb =
                reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
            if (kb != nullptr && (kb->flags & LLKHF_INJECTED) == 0) {
                NavFilter* self = s_instance;
                if (self != nullptr &&
                    self->menu_open_.load(std::memory_order_acquire)) {
                    HWND fg = GetForegroundWindow();
                    DWORD pid = 0;
                    if (fg != nullptr) GetWindowThreadProcessId(fg, &pid);
                    if (pid != 0 && pid == self->own_pid_ &&
                        nav_key_blocked(static_cast<int>(kb->vkCode), true,
                                        true, false)) {
                        self->blocked_.fetch_add(1, std::memory_order_relaxed);
                        return 1;  // veto: a tecla nunca chega ao WndProc
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wparam, lparam);
    }

    void pump_loop()
    {
        s_instance = this;
        pump_thread_id_.store(GetCurrentThreadId(),
                              std::memory_order_release);
        HMODULE mod = nullptr;
        // O handle desta .asi: o mesmo truque de dll_directory()
        // (config.cpp) — o endereço de uma função deste módulo.
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&NavFilter::hook_proc),
                                &mod)) {
            pump_ready_.store(true, std::memory_order_release);
            return;
        }
        const HHOOK hook =
            SetWindowsHookExW(WH_KEYBOARD_LL, &NavFilter::hook_proc, mod, 0);
        hook_.store(hook, std::memory_order_release);
        installed_.store(hook != nullptr, std::memory_order_release);
        pump_ready_.store(true, std::memory_order_release);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // A thread está saindo (WM_QUIT do shutdown): desinstala aqui
        // também, caso o shutdown ainda não tenha feito isso.
        const HHOOK leftover =
            hook_.exchange(nullptr, std::memory_order_acq_rel);
        if (leftover != nullptr) UnhookWindowsHookEx(leftover);
        installed_.store(false, std::memory_order_release);
        s_instance = nullptr;
    }

    static inline NavFilter* s_instance = nullptr;

    std::atomic<bool> menu_open_{false};
    std::atomic<bool> installed_{false};
    std::atomic<bool> pump_ready_{false};
    std::atomic<uint64_t> blocked_{0};
    DWORD own_pid_ = 0;
    std::atomic<HHOOK> hook_{nullptr};
    std::atomic<DWORD> pump_thread_id_{0};
    std::thread pump_thread_;
};

}  // namespace ms3d

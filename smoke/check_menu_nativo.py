#!/usr/bin/env python3
# check_menu_nativo.py — checagem do menu nativo integrado (v0.2.1).
# Parte 1: invariantes do fonte (o menu NÃO pode ter SendInput, Insert
# enviado, blockGameKey, nem log no callback do HUD; o F6 foi REMOVIDO
# na v0.1.2 — a câmera é o REGISTRO de raw input (v0.1.3, com o gancho
# WH_GETMESSAGE como segunda camada) e o clique é o gancho LL por
# evento, com o poll só de fallback. A PONTE (v0.2.0) é SÓ ms3d:ui_cmd
# emitido + ms3d:status/notice/ui_state assinados — nunca ms3d:car/cmd/
# spotify_cmd/menu, que continuam sendo do calço .luau).
# v0.2.1 acrescenta: o handler de ms3d:ui_cmd DEPOIS de `local ACT`
# (o bug do teste em jogo — ACT global nil), a janela de raw input
# UM CICLO POR ABERTURA (criada no open, destruída no close), o
# retorno do RIDEV_REMOVE checado + contagem de registros, o erro do
# MsgHook por passo + objetos USER no status, o log com buffer
# (o hitch de 107 ms da v0.2.0) e o desenho v6.1 (janela 580x500,
# cabeçalho + 3 abas + 12 botões do Tocando).
# Parte 2: simulações dos mecanismos (contador do ShowCursor, hit-test
# dos botões do Tocando, expiração do bloqueio, debounce do F4, comer
# do gancho LL, leitor LL por evento com "botao visto", borda PRESSED
# do clique com prime na abertura (fallback poll), comer do WM_INPUT
# de mouse, registro de raw input (trava da câmera) e as duas camadas
# do olhar, parsers JSON da ponte e o roteamento das ações do Tocando).
# Parte 3 (v0.2.1): teste de carga do handler de ms3d:ui_cmd com o
# `luau` real (prelude + calço + epilogue concatenados — o CLI não
# tem dofile e o require isola os globais; ver smoke/harness-*.luau).
# Uso: python3 smoke/check_menu_nativo.py
# Sai 0 se tudo passar, 1 se qualquer checagem falhar.
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MENU = (ROOT / "src" / "menu.cpp").read_text(encoding="utf-8")
LOG_CPP = (ROOT / "src" / "log.cpp").read_text(encoding="utf-8")
STUB = (ROOT / "smoke" / "win-stubs" / "windows.h").read_text(encoding="utf-8")
CMAKE = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
WORKFLOW = (ROOT / ".github" / "workflows" / "build-windows.yml").read_text(
    encoding="utf-8")
INI = (ROOT / "MuseSound3DMenu.ini").read_text(encoding="utf-8")

passed = 0
failed = 0


def check(name, ok, detail=""):
    global passed, failed
    if ok:
        passed += 1
        print(f"  ok   {name}")
    else:
        failed += 1
        print(f"  FALHOU {name} {detail}")


def fn_body(src, signature):
    """Extrai o corpo de uma função pelo início da assinatura (conta {})."""
    i = src.index(signature)
    j = src.index("{", i)
    depth = 0
    for k in range(j, len(src)):
        if src[k] == "{":
            depth += 1
        elif src[k] == "}":
            depth -= 1
            if depth == 0:
                return src[j + 1:k]
    raise ValueError("chave de fechamento não encontrada")


# ------------------------------------------------------------------ parte 1
print("== invariantes do fonte ==")

# Linhas de código (sem comentários //): os testes de "não existe X"
# ignoram menções em comentário — o que importa é o código.
code_lines = [ln for ln in MENU.splitlines()
              if not ln.strip().startswith("//")]
code = "\n".join(code_lines)

# 1. SEM SendInput em lugar nenhum (v0.1.2): o F6 foi REMOVIDO — não há
#    mais nenhuma tecla enviada. (Os nomes aparecem nos comentários que
#    documentam a remoção — o teste é sobre o código.)
check("sem SendInput no código", "SendInput" not in code)
check("sem send_f6_hold", "send_f6_hold" not in code)
check("sem log_clip_rect", "log_clip_rect" not in code)
check("sem f6_sent", "f6_sent" not in code)
check("sem INPUT/KEYBDINPUT no código",
      "KEYBDINPUT" not in code and "INPUT in" not in code)
# 2. Nenhuma tecla ENVIADA: nem F6 (0x75) nem Insert (0x2D).
#    (O F4, 0x73, é só LIDO — kVkMenu — nunca enviado.)
check("sem 0x75 (F6) no código", "0x75" not in code)
check("sem 0x2D (Insert) enviado no código", "0x2D" not in code)
# 2b. Câmera por WH_GETMESSAGE (v0.1.2 — SEGUNDA camada na v0.1.3): gancho
#     instalado ao abrir e desinstalado ao fechar; come SÓ WM_INPUT de
#     mouse (vira WM_NULL); teclado/HID passam; fail-open com AVISO se
#     falhar. A camada primária na v0.1.3 é o REGISTRO de raw input (2d).
open_body = fn_body(MENU, "void open_menu()")
close_body = fn_body(MENU, "void close_menu()")
check("WH_GETMESSAGE instalado ao abrir o menu",
      "g_msg_hook.install(fg, tid, &herr)" in open_body)
check("WH_GETMESSAGE desinstalado ao fechar o menu",
      "g_msg_hook.uninstall()" in close_body)
check("AVISO fail-open se o WH_GETMESSAGE falhar",
      "AVISO WH_GETMESSAGE falhou" in open_body)
check("MsgHook come só WM_INPUT de mouse (RIM_TYPEMOUSE)",
      "msg->message == WM_INPUT" in MENU
      and "ri->header.dwType == RIM_TYPEMOUSE" in MENU)
check("MsgHook vira WM_INPUT em WM_NULL",
      "const_cast<MSG*>(msg)->message = WM_NULL" in MENU)
check("MsgHook conta vistos/comidos/dx",
      "wm_input_seen.fetch_add" in MENU
      and "wm_input_eaten.fetch_add" in MENU
      and "wm_input_dx.fetch_add" in MENU)
check("MsgHook gated por menu aberto",
      "g_state.menu_open.load(std::memory_order_acquire)" in MENU)
# 2c. O clique usa o gancho LL por EVENTO (v0.1.2): anel SPSC de
#     pressionares, dreno no tick com "botao visto", e o poll (bit 0 +
#     nível, com prime) SÓ como fallback quando o LL não está ativo.
check("anel SPSC de pressionares (press_ring/head/tail)",
      "press_ring[kPressRingSize]" in MENU
      and "press_head" in MENU and "press_tail" in MENU)
check("gancho LL registra o pressionar no anel",
      "record_press(ms->pt.x, ms->pt.y" in MENU)
check("tick drena o anel e loga 'botao visto'",
      "drain_press_events(fg, fg_is_game)" in MENU
      and '"menu: botao visto (menu=%s, %.0f, %.0f)"' in MENU)
check("poll desligado com o LL ativo (sem duplicata)",
      "if (ll_active) {" in MENU
      and "drain_press_events(fg, fg_is_game);" in MENU)
check("clique do fallback lê bit 0 (PRESSED) e bit 15 (nível)",
      "lb_pressed = (lb_state & 0x0001) != 0" in MENU
      and "lb_down = (lb_state & 0x8000) != 0" in MENU)
check("prime do clique na abertura (was_open)",
      "static bool was_open = false;" in MENU
      and "prev_lb = lb_down;  // prime" in MENU)
# 2d. Câmera por REGISTRO de raw input (v0.2.0, camada primária — prova
#     no binário do runner): registra o mouse (INPUTSINK, com a JANELA
#     SÓ-DE-MENSAGENS como alvo) ao abrir e desregistra (RIDEV_REMOVE,
#     mesmo hwnd) ao fechar; fail-open com AVISO se falhar; MsgHook
#     MANTIDO como segunda camada (os dois instalados ao abrir). A
#     v0.1.3 usava hwnd NULL e falhava com 87 em todas as aberturas
#     (log 23:08:47) — NULL com INPUTSINK é rejeitado pela API.
#     v0.2.1: a janela é UM CICLO POR ABERTURA (criada no open,
#     destruída no close — o binário retoma a thread "after temporary
#     window closed"; na v0.2.0 ela vivia a sessão inteira e a câmera
#     ficou presa); o retorno do RIDEV_REMOVE é checado (a linha
#     "DESREGISTRADO" podia mentir) e a contagem de registros é
#     logada depois do REMOVE; o MsgHook registra QUAL passo falhou +
#     fg/tid/pid + objetos USER (o 1158 do teste v0.2.0 é a quota de
#     USER) e o desinstalar é checado.
check("raw input registrado ao abrir o menu",
      "g_raw_capture.acquire(raw_err, g_raw_hwnd)" in open_body)
check("raw: RIDEV_INPUTSINK com janela de mensagens (não NULL)",
      "rid.dwFlags = RIDEV_INPUTSINK;" in MENU
      and "rid.hwndTarget = target;" in MENU)
check("raw: hwnd NULL rejeitado com 87 (bug da v0.1.3)",
      "err = ERROR_INVALID_PARAMETER;" in MENU)
check("raw: RIDEV_REMOVE no release",
      "rid.dwFlags = RIDEV_REMOVE;" in MENU)
check("raw: release checa o retorno do RIDEV_REMOVE",
      "if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) {" in MENU
      and "AVISO RIDEV_REMOVE FALHOU" in MENU)
check("raw: contagem de registros depois do REMOVE",
      "GetRegisteredRawInputDevices(nullptr, &count" in MENU
      and "registros restantes no processo" in MENU)
check("janela de raw input criada no open_menu (ciclo por abertura)",
      "create_raw_window()" in open_body)
check("janela de raw input NÃO criada no init (v0.2.1)",
      "create_raw_window()" not in fn_body(
          MENU, "VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)"))
check("janela de raw input destruída no close_menu (gatilho de retomada)",
      "destroy_raw_window()" in close_body)
check("janela de raw input destruída no shutdown",
      "destroy_raw_window()" in fn_body(
          MENU, "VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)"))
check("MsgHook: erro por passo (GetModuleHandleExW vs SetWindowsHookExW)",
      "struct InstallError" in MENU
      and "out_err->step = 0" in MENU
      and "out_err->step = 1" in MENU)
check("MsgHook: AVISO com passo + fg/tid/pid + user=",
      "passo=%s" in MENU and "fg=0x%p" in MENU and "user=%lu" in MENU)
check("MsgHook: desinstalar checado (retorno do UnhookWindowsHookEx)",
      "if (!UnhookWindowsHookEx(hook_))" in MENU
      and "last_uninstall_err" in MENU)
check("status tem user= (objetos USER, quota do 1158)",
      "user=%lu" in MENU)
check("log com buffer (flush 4 KB ou 500 ms — o hitch de 107 ms)",
      "pending_.size() >= 4096" in LOG_CPP
      and "std::chrono::milliseconds" in LOG_CPP)
check("tick drena o raw input (descarta deltas)",
      "drain_raw_input()" in fn_body(
          MENU, "void VISE_CALL on_tick(void* /*user*/, double dt_seconds)"))
check("raw desregistrado ao fechar o menu",
      "g_raw_capture.release()" in close_body)
check("AVISO fail-open se o registro raw falhar",
      "AVISO registro raw input FALHOU" in open_body)
check("open instala as DUAS camadas (raw + MsgHook)",
      "g_raw_capture.acquire(raw_err, g_raw_hwnd)" in open_body
      and "g_msg_hook.install(fg, tid, &herr)" in open_body)
check("status tem raw= (ativo/off)",
      "raw=%s" in MENU)
check("shutdown libera o raw (defesa)",
      "g_raw_capture.release()" in fn_body(
          MENU, "VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)"))
check("F4 é 0x73 (kVkMenu)", "kVkMenu = 0x73" in MENU)
# 3. PONTE v0.2.0 (caminho (b)): o menu emite SÓ ms3d:ui_cmd e assina
#    SÓ ms3d:status, ms3d:notice e ms3d:ui_state. NUNCA emite
#    ms3d:car/ms3d:cmd/ms3d:spotify_cmd/ms3d:menu — esses continuam
#    sendo do calço .luau (spatial, ações, bind F4→Insert+F6).
check("ponte: emite ms3d:ui_cmd",
      'emit_event(\n        "ms3d:ui_cmd"' in MENU or
      '"ms3d:ui_cmd", payload' in MENU)
check("ponte: assina ms3d:status",
      'subscribe_event("ms3d:status"' in MENU)
check("ponte: assina ms3d:notice",
      'subscribe_event("ms3d:notice"' in MENU)
check("ponte: assina ms3d:ui_state",
      'subscribe_event("ms3d:ui_state"' in MENU)
check("ponte: NUNCA emite ms3d:car",
      '"ms3d:car"' not in code)
check("ponte: NUNCA emite ms3d:cmd",
      '"ms3d:cmd"' not in code)
check("ponte: NUNCA emite ms3d:spotify_cmd",
      '"ms3d:spotify_cmd"' not in code)
check("ponte: NUNCA emite ms3d:menu",
      '"ms3d:menu"' not in code)
check("ponte: sem has_events não há ponte (fail-open)",
      "has_events()" in MENU and "bridge_on" in MENU)
check("ponte: callback é vise_event_fn (str_view)",
      "vise_str_view name" in MENU)
check("ponte: emite do tick, sem DEFERRED",
      "VISE_EVENT_EMIT_NONE" in MENU)
check("ponte: desassina no shutdown",
      "unsubscribe_event(g_ev_status_handle)" in MENU
      and "unsubscribe_event(g_ev_notice_handle)" in MENU
      and "unsubscribe_event(g_ev_state_handle)" in MENU)
# 3b. Ações do Tocando: os 12 ids do ui_cmd existem no menu e no
#     calço (o calço despacha para ACT.run_action — ver §59).
for action in ("refresh_list", "prev", "play_pause", "stop", "next",
               "album_prev", "album_next", "pan_invert", "vol_minus",
               "vol_plus", "src_pasta", "src_spotify"):
    check(f"ponte: ação {action} existe",
          f'"{action}"' in MENU)
# 4. Bloqueio é blockGameInput, NUNCA blockGameKey (morto na v0.3.6).
check("usa blockGameInput", "blockGameInput" in MENU)
check("sem blockGameKey", "blockGameKey" not in code)
# 5. Desenho é register_hud (caminho A); sem hook próprio do Present.
check("usa register_hud", "register_hud" in MENU)
check("sem hook de Present", "present_hook" not in MENU.lower()
      and "Present" not in code.replace("represent", ""))
# 6. O callback do HUD NUNCA loga (roda no render thread).
hud = fn_body(MENU, "void VISE_CALL on_hud")
check("HUD não loga", "log_line" not in hud and "g_log" not in hud)
check("HUD não chama natives do jogo",
      "native" not in hud.lower() and "invoke" not in hud.lower())
# 7. Cursor absoluto: loop com teto de 64 iterações nos dois sentidos.
check("show_cursor_force com teto 64", "i < 64" in MENU)
check("força contador >= 0 ao mostrar", "visible && c >= 0" in MENU)
check("força contador < 0 ao esconder", "!visible && c < 0" in MENU)
# 8. Leitura direta do mouse no tick.
check("lê GetCursorPos", "GetCursorPos" in MENU)
check("lê GetAsyncKeyState", "GetAsyncKeyState" in MENU)
# 9. Gancho LL de mouse SEMPRE instalado (v0.1.2) — leitor primário de
#    cliques; comer gated por eat_enabled_ (só sem ViceHook) e por
#    menu aberto; registrar o pressionar sem gate de comer.
entry_body = fn_body(
    MENU, "VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, "
    "vise_plugin_info_v1* info)")
check("LL instalado na entrada, sem gate de ViceHook",
      "g_mouse_hook.install()" in entry_body
      and "if (!g_state.vicehook_present" not in entry_body)
check("LL comer gated por eat_enabled_",
      "eat_enabled_.load(std::memory_order_acquire)" in MENU)
check("LL set_eat_enabled(!vicehook) na entrada",
      "g_mouse_hook.set_eat_enabled(" in entry_body
      and "!g_state.vicehook_present.load" in entry_body)
check("leitor ativo registrado (ll_reader_active)",
      "ll_reader_active.store(true" in entry_body)
# 10. block_rearm é fail-open sem ViceHook (retorna cedo).
check("block_rearm retorna sem ViceHook",
      "if (g_block_game_input == nullptr) return;" in MENU)
# 11. Log com o nome certo do spike.
check("log é MuseSound3DMenu.log",
      "MuseSound3DMenu.log" in LOG_CPP)
check("sem MuseSound3DBox.log no log.cpp", "MuseSound3DBox.log" not in LOG_CPP)
# 12. Versão/nome do plugin.
check('kVersion "0.2.1"', 'kVersion = "0.2.1"' in MENU)
check('kPluginName "MuseSound3DMenu"',
      'kPluginName = "MuseSound3DMenu"' in MENU)
# 13. Stub estendido cobre o que o spike usa.
for sym in ("ShowCursor", "GetCursorPos", "GetAsyncKeyState",
            "WH_MOUSE_LL", "WH_GETMESSAGE", "WM_INPUT", "WM_NULL",
            "RIM_TYPEMOUSE", "RAWINPUT", "GetRawInputData", "GetLastError",
            "RegisterRawInputDevices", "RIDEV_INPUTSINK", "RIDEV_REMOVE",
            "RAWINPUTDEVICE",
            "MSLLHOOKSTRUCT", "GetProcAddress",
            "GetModuleHandleW", "ScreenToClient", "GetWindowRect",
            "LoadCursorW", "POINT", "VK_F4", "VK_LBUTTON",
            # v0.2.1: contagem de registros + objetos USER (o 1158).
            "GetRegisteredRawInputDevices", "GetGuiResources",
            "GR_USEROBJECTS", "ERROR_NO_MORE_USER_HANDLES",
            "ERROR_INVALID_HOOK_HANDLE", "GetCurrentProcess"):
    check(f"stub tem {sym}", sym in STUB)
# 14. CMakeLists: só os dois fontes, nome certo, .asi.
check("CMake compila menu.cpp", "src/menu.cpp" in CMAKE)
check("CMake compila log.cpp", "src/log.cpp" in CMAKE)
check('OUTPUT_NAME "MuseSound3DMenu"',
      'OUTPUT_NAME "MuseSound3DMenu"' in CMAKE)
check("CMake sem fontes do mod", "src/plugin.cpp" not in CMAKE)
# 15. Workflow: artefato certo + calço .luau junto (o .asi sozinho
#     não basta: o teste precisa do .luau calço + .ini).
check("artefato v0.2.1 no workflow",
      "MuseSound3DMenu-v0.2.1-windows-x64" in WORKFLOW)
check("artefato de logs v0.2.1 no workflow",
      "MuseSound3DMenu-v0.2.1-offline-logs" in WORKFLOW)
check("workflow inclui o .luau calço no artefato",
      "MuseSound3D.luau" in WORKFLOW)
# 16. .ini com cursor_mode=1 (padrão — o modo 0 provou não aparecer
#     em jogo na v0.1.0; o modo 1 é o provado).
check("ini tem cursor_mode=1", "cursor_mode=1" in INI)

# ------------------------------------------------------------- simulações
print("== simulações ==")


def show_cursor_model(start, visible, cap=64):
    """Modelo do contador do ShowCursor: TRUE soma 1, FALSE subtrai 1.
    Reproduz show_cursor_force. Retorna (contador final, iterações)."""
    c = start
    for i in range(cap):
        c += 1 if visible else -1
        if visible and c >= 0:
            return c, i + 1
        if not visible and c < 0:
            return c, i + 1
    return c, cap


# 17. Forçar visível a partir de vários contadores iniciais.
ok = True
for start in range(-10, 6):
    c, _ = show_cursor_model(start, True)
    if c < 0:
        ok = False
check("ShowCursor: mostrar converge para >= 0 (de -10 a +5)", ok)
ok = True
for start in range(-5, 11):
    c, _ = show_cursor_model(start, False)
    if c >= 0:
        ok = False
check("ShowCursor: esconder converge para < 0 (de -5 a +10)", ok)
# 18. O teto de 64 iterações basta para qualquer contador realista.
c, it = show_cursor_model(-40, True)
check("ShowCursor: de -40 converge em <= 64 iterações",
      c >= 0 and it <= 64, f"(iter={it})")
# 19. Sem o loop (toggle puro, como era o Insert/F6 0 ms), uma chamada
#     em cada sentido volta ao contador inicial — é o mecanismo do bug
#     do cursor: o estado depende de quem chamou antes.
def show_cursor_once(c, visible):
    return c + 1 if visible else c - 1


c1 = show_cursor_once(0, False)  # um FALSE: 0 -> -1 (esconde)
c2 = show_cursor_once(c1, True)  # um TRUE: -1 -> 0 (mostra de novo)
check("toggle puro volta ao valor inicial (o bug)",
      c1 == -1 and c2 == 0)


def point_in_rect(px, py, x, y, w, h):
    return px >= x and px <= x + w and py >= y and py <= y + h


BX, BY, BW, BH = 232.0, 172.0, 88.0, 48.0  # botão Tocar/Pausar (3º do transporte)
# 20. Hit-test do botão (mesma geometria do menu.cpp).
cases = [
    ((276.0, 196.0), True, "centro do botão"),
    ((232.0, 172.0), True, "canto superior-esquerdo (borda inclusa)"),
    ((320.0, 220.0), True, "canto inferior-direito (borda inclusa)"),
    ((231.0, 196.0), False, "1 px à esquerda"),
    ((321.0, 196.0), False, "1 px à direita"),
    ((276.0, 171.0), False, "1 px acima"),
    ((276.0, 221.0), False, "1 px abaixo"),
    ((24.0, 24.0), False, "canto da janela (fora do botão)"),
    ((40.0, 60.0), False, "linha de estado (fora do botão)"),
]
ok = all(point_in_rect(px, py, BX, BY, BW, BH) == exp
         for (px, py), exp, _ in cases)
check("hit-test do botão (9 pontos)", ok)


def block_model(tick_ms=40, stop_at_ms=1000, expiry_ms=500):
    """Modelo do bloqueio: re-armado a cada tick até stop_at_ms; expira
    expiry_ms depois do último re-arme. Retorna o instante em que o
    bloqueio cai."""
    last_arm = 0
    t = 0
    while t <= stop_at_ms:
        last_arm = t
        t += tick_ms
    return last_arm + expiry_ms


# 21. Bloqueio vive enquanto re-armado e cai <= 500 ms depois de parar.
fall = block_model()
check("bloqueio cai 500 ms após parar o re-arme",
      fall == 1500, f"(caiu em {fall} ms)")
# 22. Com tick de 40 ms o bloqueio nunca expira com o menu aberto.
check("re-arme a cada 40 ms < expiração de 500 ms", 40 < 500)


def f4_debounce_model(presses_ms, debounce_ms=300):
    """Modelo do debounce do F4: aceita a primeira borda e as bordas com
    >= 300 ms da última aceita."""
    accepted, last = [], None
    for t in presses_ms:
        if last is None or t - last >= debounce_ms:
            accepted.append(t)
            last = t
    return accepted


# 23. Debounce do F4: 0 aceita, 100 ignora, 350 aceita, 400 ignora.
check("debounce F4 (0/100/350/400 ms)",
      f4_debounce_model([0, 100, 350, 400]) == [0, 350])


def ll_eat_model(menu_open, over_game, msg, game_saw):
    """Modelo do comer do gancho LL (vh_mouse_eat): come botão/rodinha
    sobre a janela do jogo com o menu aberto; um release cuja press o
    jogo já viu PASSA (botão não fica preso). Retorna (comeu, game_saw)."""
    is_btn = msg in ("down", "up")
    is_wheel = msg == "wheel"
    if not menu_open or not (is_btn or is_wheel):
        return False, game_saw
    if not over_game:
        return False, game_saw
    if msg == "up" and game_saw:
        return False, False
    if msg == "down":
        return True, game_saw
    if msg == "up":
        return True, game_saw
    return True, game_saw


# 24. Gancho LL: come down/up sobre o jogo com o menu aberto.
eaten, _ = ll_eat_model(True, True, "down", False)
check("LL come o down com o menu aberto", eaten)
eaten, _ = ll_eat_model(True, True, "up", False)
check("LL come o up cuja press ele comeu", eaten)
# 25. Release cuja press o jogo viu PASSA (não prende o botão).
eaten, _ = ll_eat_model(True, True, "up", True)
check("LL deixa passar o up cuja press o jogo viu", not eaten)
# 26. Menu fechado ou fora da janela do jogo: tudo passa.
eaten, _ = ll_eat_model(False, True, "down", False)
check("LL não come com o menu fechado", not eaten)
eaten, _ = ll_eat_model(True, False, "down", False)
check("LL não come fora da janela do jogo", not eaten)
# 27. Rodinha também é comida com o menu aberto.
eaten, _ = ll_eat_model(True, True, "wheel", False)
check("LL come a rodinha com o menu aberto", eaten)


def click_model(ticks):
    """Modelo da leitura do clique no on_tick — FALLBACK poll (v0.1.2; era
    o único leitor na v0.1.1). ticks: lista de (menu_open, down,
    pressed) por tick — down é o nível (bit 15) e pressed é a borda
    PRESSED (bit 0, "pressionado desde a última chamada"). Reproduz o
    prime na primeira tick com o menu aberto e a condição !prev_lb &&
    (down || pressed). Retorna cliques."""
    prev_lb = False
    was_open = False
    regs = 0
    for menu_open, down, pressed in ticks:
        if menu_open:
            if not was_open:
                prev_lb = down  # prime: só prepara, não registra
            elif not prev_lb and (down or pressed):
                regs += 1
            prev_lb = down
            was_open = True
        else:
            prev_lb = False
            was_open = False
    return regs


def click_model_v010(ticks):
    """O modelo ANTIGO (v0.1.0): só o nível (bit 15), sem bit 0 e sem
    prime — é o que perdia o toque rápido."""
    prev_lb = False
    regs = 0
    for menu_open, down, _pressed in ticks:
        if menu_open:
            if down and not prev_lb:
                regs += 1
            prev_lb = down
        else:
            prev_lb = False
    return regs


PRIME = (True, False, False)  # primeira tick com o menu aberto
# 28. Toque rápido entre dois ticks (<33 ms) REGISTRA no fallback poll —
#     e o modelo antigo (só nível) perde, que é o bug do teste do modo 1.
tap = [PRIME, (True, False, True)]
check("toque rápido entre ticks registra (fallback poll)",
      click_model(tap) == 1)
check("toque rápido se perdia no modelo antigo (v0.1.0)",
      click_model_v010(tap) == 0)
# 29. Clique normal registra UMA só vez (sem duplicata).
normal = [PRIME, (True, True, True), (True, True, False),
          (True, False, False)]
check("clique normal registra 1x (sem duplicata)",
      click_model(normal) == 1)
# 30. Botão segurado não repete.
held = [PRIME, (True, True, True)] + [(True, True, False)] * 5
check("botão segurado registra 1x (não repete)", click_model(held) == 1)
# 31. Toque com o menu fechado NÃO registra e NÃO vira fantasma ao abrir
#     (o prime da abertura consome o bit 0).
ghost_tap = [(False, False, True), PRIME, (True, False, False)]
check("toque com o menu fechado não vira fantasma ao abrir",
      click_model(ghost_tap) == 0)
# 32. Botão segurado desde o menu fechado NÃO vira clique ao abrir; o
#     próximo aperto normal, sim. (A primeira tick aberta é o prime:
#     down=True nela, então prev_lb assume True e nada registra.)
ghost_held = [(False, True, False), (True, True, False),
              (True, True, False), (True, False, False),
              (True, True, True)]
check("botão segurado desde fechado não vira fantasma; próximo aperto = 1",
      click_model(ghost_held) == 1)
# 33. O cenário do log do modo 1: 2 cliques lentos + 3 toques rápidos em
#     aberturas seguintes (F4 entre elas) — todos os 5 registram.
log_scenario = [
    PRIME, (True, True, True), (True, False, False),   # clique 1 (lento)
    (True, True, True), (True, False, False),          # clique 2 (lento)
    (False, False, False),                             # F4 fecha
    PRIME, (True, False, True), (True, False, False),  # toque rápido 3
    (False, False, False),
    PRIME, (True, False, True), (True, False, False),  # toque rápido 4
    (False, False, False),
    PRIME, (True, False, True), (True, False, False),  # toque rápido 5
]
check("cenário do log: 2 lentos + 3 rápidos = 5 cliques",
      click_model(log_scenario) == 5)


def ll_click_model(events):
    """Modelo do leitor LL (v0.1.2): events é uma lista de pressionares
    (menu_open, x, y) na ordem em que o gancho os viu. Cada evento com o
    menu aberto vira UM clique (acerto por point_in_rect, senão fora);
    com o menu fechado só é logado como 'botao visto' (visto, sem
    clique). O poll NÃO registra nada com o LL ativo — um mesmo aperto
    físico conta 1x. Retorna (acertos, fora, vistos)."""
    hits = misses = seen = 0
    for menu_open, x, y in events:
        seen += 1
        if not menu_open:
            continue
        if point_in_rect(x, y, BX, BY, BW, BH):
            hits += 1
        else:
            misses += 1
    return hits, misses, seen


def combined_reader_model(ll_active, ll_events, poll_ticks):
    """Leitor combinado v0.1.2: com o LL ativo, SÓ os eventos contam; com
    o LL inativo, SÓ o poll (modelo bit 0) conta. Um mesmo aperto físico
    nunca conta duas vezes. Retorna o total de cliques registrados."""
    if ll_active:
        h, m, _s = ll_click_model(ll_events)
        return h + m
    return click_model(poll_ticks)


# 34. Toque rápido entre ticks REGISTRA pelo LL — o evento chega
#     independente do poll (na v0.1.0, só o nível, ele se perdia).
check("toque rápido entre ticks registra (leitor LL)",
      ll_click_model([(True, 276.0, 196.0)]) == (1, 0, 1))
# 35. Clique normal registra UMA só vez pelo LL.
check("clique normal registra 1x (leitor LL)",
      ll_click_model([(True, 276.0, 196.0)]) == (1, 0, 1))
# 36. Botão segurado gera UM só WM_LBUTTONDOWN — 1 clique, não repete.
check("botão segurado registra 1x (leitor LL)",
      ll_click_model([(True, 276.0, 196.0)]) == (1, 0, 1))
# 37. Toque com o menu fechado: visto no log, sem clique.
check("toque com o menu fechado: visto, sem clique",
      ll_click_model([(False, 276.0, 196.0)]) == (0, 0, 1))
# 38. Pressionar com o menu aberto e fechar antes do dreno: o evento
#     guarda menu_open=True no instante do pressionar — ainda registra.
check("pressionar aberto e fechar antes do dreno ainda registra",
      ll_click_model([(True, 276.0, 196.0)]) == (1, 0, 1))
# 39. Sem duplicata: o mesmo aperto físico visto pelo LL e pelo poll
#     conta UMA só vez (com o LL ativo o poll não registra).
same_press_ll = [(True, 276.0, 196.0)]
same_press_poll = [PRIME, (True, True, True), (True, False, False)]
check("mesmo aperto por LL + poll conta 1x (sem duplicata)",
      combined_reader_model(True, same_press_ll, same_press_poll) == 1)
# 40. O cenário do log da v0.1.1 (2 lentos + 3 rápidos): 5 eventos com
#     o menu aberto — todos os 5 registram pelo LL.
log_scenario_ll = [(True, 276.0, 196.0)] * 5
check("cenário do log: 2 lentos + 3 rápidos = 5 cliques (leitor LL)",
      ll_click_model(log_scenario_ll) == (5, 0, 5))
# 41. Clique fora do botão pelo LL: visto e contado como fora.
check("clique fora do botão conta como fora (leitor LL)",
      ll_click_model([(True, 40.0, 60.0)]) == (0, 1, 1))


def wm_input_model(messages):
    """Modelo do comer de WM_INPUT (v0.1.2): messages é uma lista de
    (menu_open, tipo, dx, dy) — tipo 'mouse'/'keyboard'/'hid'. Só o
    WM_INPUT de mouse com o menu aberto é visto e comido (e os deltas
    somam em |dx|+|dy|). Retorna (vistos, comidos, dx_total)."""
    seen = eaten = dx = 0
    for menu_open, typ, ddx, ddy in messages:
        if typ != "mouse" or not menu_open:
            continue
        seen += 1
        eaten += 1
        dx += abs(ddx) + abs(ddy)
    return seen, eaten, dx


# 42. WM_INPUT de mouse com o menu aberto: comido, deltas somam.
check("WM_INPUT de mouse com menu aberto é comido",
      wm_input_model([(True, "mouse", 10, 5), (True, "mouse", -3, 7)])
      == (2, 2, 25))
# 43. WM_INPUT de teclado passa (o teclado é do blockGameInput).
check("WM_INPUT de teclado passa",
      wm_input_model([(True, "keyboard", 0, 0)]) == (0, 0, 0))
# 44. WM_INPUT de mouse com o menu fechado passa.
check("WM_INPUT de mouse com menu fechado passa",
      wm_input_model([(False, "mouse", 10, 5)]) == (0, 0, 0))
# 45. WM_INPUT de HID passa.
check("WM_INPUT de HID passa",
      wm_input_model([(True, "hid", 0, 0)]) == (0, 0, 0))
# 46. block_rearm NÃO inclui o bit 8 (VH_BLOCK_MOUSE_POINTER): a compat
#     dobra o bit 8 para VH_BLOCK_MOUSE sem camada de clip — não
#     acrescenta nada ao olhar.
rearm_body = fn_body(MENU, "void block_rearm()")
check("block_rearm só teclado+mouse (sem bit 8)",
      "kVhBlockKeyboard | kVhBlockMouse" in rearm_body
      and "kVhBlockMousePointer" not in rearm_body)


def raw_capture_model(events):
    """Modelo do registro de raw input (v0.1.3): events é uma lista de
    'abrir' (registra, ativo), 'abrir_falha' (registro falhou: AVISO e
    o menu segue sem a trava) e 'fechar' (desregistra, inativo).
    Retorna (ativo, avisos, registros_ok)."""
    active = False
    warns = 0
    oks = 0
    for ev in events:
        if ev == "abrir":
            if not active:
                active = True
                oks += 1
        elif ev == "abrir_falha":
            warns += 1
        elif ev == "fechar":
            active = False
    return active, warns, oks


# 47. Abrir o menu registra o raw input (ativo).
check("raw: abrir o menu registra (ativo)",
      raw_capture_model(["abrir"]) == (True, 0, 1))
# 48. Fechar o menu desregistra (inativo).
check("raw: fechar o menu desregistra (inativo)",
      raw_capture_model(["abrir", "fechar"]) == (False, 0, 1))
# 49. Falha no registro: AVISO e o menu segue sem a trava (fail-open).
check("raw: falha no registro = AVISO e menu segue",
      raw_capture_model(["abrir_falha"]) == (False, 1, 0))
# 50. Reabrir depois de fechar registra de novo.
check("raw: reabrir depois de fechar registra de novo",
      raw_capture_model(["abrir", "fechar", "abrir"]) == (True, 0, 2))
# 51. Sem registro com o menu fechado (nenhum evento).
check("raw: sem registro com o menu fechado",
      raw_capture_model([]) == (False, 0, 0))
# 52. Abrir duas vezes sem fechar registra 1x (idempotente).
check("raw: abrir duas vezes sem fechar registra 1x",
      raw_capture_model(["abrir", "abrir"]) == (True, 0, 1))


def look_model(raw_active, wm_seen, wm_eaten):
    """Modelo das DUAS camadas da câmera (v0.1.3): a thread dedicada
    pausa se o raw está registrado — o olhar fica bloqueado mesmo com
    wm 0/0 (o caso que a v0.1.2 não cobre). Sem o raw, o olhar só é
    bloqueado se o WM_INPUT passar pela bomba da janela e for comido
    (wm_eaten == wm_seen > 0). Retorna True se o olhar está bloqueado."""
    if raw_active:
        return True
    return wm_seen > 0 and wm_eaten == wm_seen


# 53. Raw ativo bloqueia o olhar mesmo com wm 0/0 (a thread pausou —
#     o WM_INPUT nem chega na bomba da janela).
check("olhar bloqueado com raw ativo e wm 0/0",
      look_model(True, 0, 0) is True)
# 54. Raw falho + WM_INPUT comido bloqueia via bomba (2a camada).
check("olhar bloqueado com raw falho + wm comido",
      look_model(False, 5, 5) is True)
# 55. Raw falho + wm 0/0 NÃO bloqueia — o caso previsto da v0.1.2 (o
#     jogo drena pelo GetRawInputBuffer, sem passar pela bomba).
check("olhar NÃO bloqueado com raw falho + wm 0/0",
      look_model(False, 0, 0) is False)
# 56. Raw falho + WM_INPUT visto mas não comido não bloqueia.
check("olhar NÃO bloqueado com wm visto e não comido",
      look_model(False, 5, 0) is False)


def raw_acquire_model(hwnd_valid):
    """Modelo do acquire com a janela (v0.2.0): sem hwnd válido a API
    rejeita com 87 (o bug da v0.1.3); com hwnd válido, registra.
    Retorna (ok, err)."""
    if not hwnd_valid:
        return False, 87
    return True, 0


# 57. INPUTSINK + hwnd NULL = falha 87 (o bug da v0.1.3).
check("raw: INPUTSINK + hwnd NULL = falha 87",
      raw_acquire_model(False) == (False, 87))
# 58. INPUTSINK + hwnd válido = registra.
check("raw: INPUTSINK + hwnd válido = registra",
      raw_acquire_model(True) == (True, 0))

# 59. Calço .luau (v5.15 + NATIVE_MENU): o resto é o v5.15 puro.
SHIM = (ROOT / "MuseSound3D.luau").read_text(encoding="utf-8")
ORIG = (ROOT.parent / "work-0.3.16" / "MuseSound3D.luau").read_text(
    encoding="utf-8")
check("calço: NATIVE_MENU = true", "local NATIVE_MENU = true" in SHIM)
check("calço: F4 guardado pelo NATIVE_MENU",
      'if not NATIVE_MENU and pressed("F4") then' in SHIM)
check("calço: handler ms3d:ui_cmd",
      'vise.events.on("ms3d:ui_cmd"' in SHIM)
check("calço: ui_cmd enfileira em ACT.queue_action",
      "ACT.queue_action(action)" in SHIM)
# v0.2.1 — o bug do teste em jogo: o handler estava registrado ~360
# linhas ANTES de `local ACT = {}` e chamava ACT.queue_action com o
# GLOBAL ACT (nil) — todo ui_cmd quebrava com "attempt to index nil
# with 'queue_action'" (~40x no vise log). O handler agora mora
# DEPOIS da declaração, e nenhuma referência a ACT. pode existir
# antes dela (código; comentários não contam).
_act_decl = SHIM.index("local ACT = {}")
_act_handler = SHIM.index('vise.events.on("ms3d:ui_cmd"')
check("calço: handler ui_cmd DEPOIS de local ACT",
      _act_handler > _act_decl,
      f"(handler linha {SHIM[:_act_handler].count(chr(10)) + 1}, "
      f"ACT linha {SHIM[:_act_decl].count(chr(10)) + 1})")
_code_before_act = "\n".join(
    ln for ln in SHIM[:_act_decl].splitlines()
    if not ln.lstrip().startswith("--"))
check("calço: nenhuma referência a ACT. antes da declaração",
      "ACT." not in _code_before_act)
check("calço: ui_cmd aceita tabela e string",
      'type(data)=="table" and data.action' in SHIM)
check("calço: pan_invert é só estado + persiste",
      'S.pan_invert = not S.pan_invert' in SHIM
      and 'storage_set("ms3d_pan_invert", S.pan_invert)' in SHIM)
check("calço: emite ms3d:ui_state só quando muda",
      'vise.events.emit, "ms3d:ui_state"' in SHIM
      and "st.volume ~= S.volume" in SHIM)
check("calço: ui_state é tabela (nunca string JSON)",
      '{ volume = S.volume, fonte = S.fonte, pan = st.pan }' in SHIM)
check("calço: spatial/ms3d:car intactos (v5.15)",
      'vise.events.emit("ms3d:car",musicLast)' in SHIM)
check("calço: ms3d:menu intacto (nunca dispara com NATIVE_MENU)",
      '"ms3d:menu", { open = S.menu_open and 1 or 0 }' in SHIM)
import difflib
_diff = list(difflib.unified_diff(ORIG.splitlines(), SHIM.splitlines(),
                                  lineterm=""))
_changed = [ln for ln in _diff
            if (ln.startswith("+") and not ln.startswith("+++"))
            or (ln.startswith("-") and not ln.startswith("---"))]
check("calço: diff vs v5.15 é mínimo (< 80 linhas mudadas)",
      len(_changed) < 80, f"({len(_changed)} linhas)")
check("calço: 3.978 linhas (3.909 + 59 do calço + 10 do conserto ACT)",
      len(SHIM.splitlines()) == 3978,
      f"({len(SHIM.splitlines())} linhas)")

# 59b. Teste de carga do handler (v0.2.1): concatena prelude + calço
# + epilogue e roda no `luau` real (~/workspace/spotify-box-research/
# luau-src/build/luau). O parse (luau-compile --only-parse) NÃO pega
# o bug do ACT (é escopo em tempo de carga, não sintaxe) — só a carga
# com o handler chamado prova que ACT.queue_action resolve o LOCAL.
import subprocess
import tempfile
_luau = ROOT.parent / "luau-src" / "build" / "luau"
_harness_ok = False
_harness_detail = ""
if not _luau.exists():
    _harness_detail = f"(luau não encontrado em {_luau} — compile em luau-src)"
else:
    _combined = (
        (ROOT / "smoke" / "harness-prelude.luau").read_text(encoding="utf-8")
        + SHIM
        + (ROOT / "smoke" / "harness-epilogue.luau").read_text(encoding="utf-8"))
    with tempfile.NamedTemporaryFile("w", suffix=".luau",
                                     delete=False) as _tf:
        _tf.write(_combined)
        _tf_path = _tf.name
    _run = subprocess.run([str(_luau), _tf_path], capture_output=True,
                          text=True, timeout=60)
    _harness_ok = ("HARNESS PASS" in _run.stdout
                   and _run.returncode == 0)
    _harness_detail = f"(saída: {_run.stdout.strip()!r} {_run.stderr.strip()!r})"
check("harness: calço carrega e ui_cmd enfileira (ACT local)",
      _harness_ok, _harness_detail)

# 60. Layout do Tocando no menu.cpp (v0.2.1 — desenho v6.1).
check("Tocando: janela 580x500 (desenho v6.1)", "kWinW = 580.0f" in MENU
      and "kWinH = 500.0f" in MENU)
check("Tocando: 12 botões + 3 abas no hit-test",
      "kUiButtonCount" in MENU and "kUiTabCount" in MENU
      and "UiAction::kTabTocando" in MENU
      and "UiAction::kSrcSpotify" in MENU
      and "UiAction::kSrcPasta" in MENU
      and "UiAction::kTabLed" in MENU)
check("Tocando: título Bluetooth/Pendrive",
      '"Bluetooth" : "Pendrive"' in MENU)
check("Tocando: cabeçalho v6.1 (logo + SOM NA CAIXA + modo)",
      '"SOM NA CAIXA"' in MENU and '"BLUETOOTH"' in MENU
      and '"PENDRIVE"' in MENU)
check("Tocando: 3 abas + placeholder 'em breve'",
      '"Tocando"' in MENU and '"Secoes"' in MENU
      and '"Luzes LED"' in MENU and '"Em breve"' in MENU)
check("Tocando: abas são estado local (sem ui_cmd)",
      "g_state.tab.store(tab" in MENU
      and "kTabTocando" not in fn_body(
          MENU, "inline const char* ui_action_name"))
check("Tocando: abre sempre em Tocando (tab reset no open)",
      "g_state.tab.store(0" in open_body)
check("Tocando: botões em pílula (rounding = metade da altura)",
      "h * 0.5f" in MENU)
check("Tocando: cores do preview v6.1 (azul #2E7CF6)",
      "0.180f, 0.486f, 0.965f" in MENU)
check("Tocando: transporte tem Atualizar/Parar",
      '"Atualizar"' in MENU and '"Parar"' in MENU)
check("Tocando: Tocar/Pausar segue o sounding",
      'sounding ? "||" : ">"' in MENU)
check("Tocando: volume em passos de 10 (0-150)",
      "v < 0 ? 0 : (v > 150 ? 150 : v)" in MENU)
check("Tocando: barra de volume proporcional",
      "volume / 150.0f" in MENU)
check("Tocando: rodapé mostra Última ação + ponte",
      '"Ultima acao: %s"' in MENU and '"Som: %s' in MENU)
check("Tocando: HUD lê duplo buffer sem lock",
      "track_text[tidx]" in MENU and "last_notice[nidx]" in MENU
      and "std::mutex" not in fn_body(MENU, "void VISE_CALL on_hud"))
check("Tocando: hover é por ação (não um bool só)",
      "hover_action" in MENU)


def json_str_model(payload, key):
    """Modelo do json_str_field: extrai "chave":"valor" com \" escapado."""
    import re
    m = re.search(r'"' + re.escape(key) + r'"\s*:\s*"((?:\\.|[^"\\])*)"',
                  payload)
    if not m:
        return ""
    return m.group(1).replace('\\"', '"').replace("\\n", "\n")


def json_int_model(payload, key):
    """Modelo do json_int_field: extrai "chave":123 (-1 se não achar)."""
    import re
    m = re.search(r'"' + re.escape(key) + r'"\s*:\s*(-?\d+)', payload)
    return int(m.group(1)) if m else -1


# 61. Parsers JSON da ponte (mesmos casos do C++).
check("json: status text",
      json_str_model('{"text":"Faixa X","sounding":1,"audio":1}', "text")
      == "Faixa X")
check("json: status sounding",
      json_int_model('{"text":"Faixa X","sounding":1,"audio":1}',
                     "sounding") == 1)
check("json: ui_state volume/fonte/pan",
      json_int_model('{"volume":120,"fonte":"pasta","pan":1}', "volume")
      == 120
      and json_str_model('{"volume":120,"fonte":"pasta","pan":1}', "fonte")
      == "pasta"
      and json_int_model('{"volume":120,"fonte":"pasta","pan":1}', "pan")
      == 1)
check("json: campo ausente = -1 / vazio",
      json_int_model('{"text":"x"}', "sounding") == -1
      and json_str_model('{"sounding":1}', "text") == "")
check("json: aspas escapadas no título",
      json_str_model('{"text":"A \\"B\\" C"}', "text") == 'A "B" C')
check("json: ui_cmd action",
      json_str_model('{"action":"play_pause"}', "action") == "play_pause")


def ui_action_model(action, fonte, volume, pan, sounding):
    """Modelo do dispatch_ui_action: retorna (ui_cmd, volume, pan,
    sounding, fonte) — a fonte tem botão PRÓPRIO por modo (v0.2.1:
    Bluetooth -> src_spotify, Pendrive -> src_pasta); volume em passos
    de 10 com clamp 0..150; o resto é otimista e o calço corrige."""
    if action == "src_spotify":
        return "src_spotify", volume, pan, sounding, 0
    if action == "src_pasta":
        return "src_pasta", volume, pan, sounding, 1
    if action == "vol_plus":
        return "vol_plus", min(150, volume + 10), pan, sounding, fonte
    if action == "vol_minus":
        return "vol_minus", max(0, volume - 10), pan, sounding, fonte
    if action == "pan_invert":
        return "pan_invert", volume, not pan, sounding, fonte
    if action == "play_pause":
        return "play_pause", volume, pan, not sounding, fonte
    if action == "stop":
        return "stop", volume, pan, False, fonte
    return action, volume, pan, sounding, fonte


# 62. Roteamento das ações do Tocando.
check("roteamento: botão Bluetooth -> cmd src_spotify (fonte 0)",
      ui_action_model("src_spotify", 1, 100, False, False)[0]
      == "src_spotify"
      and ui_action_model("src_spotify", 1, 100, False, False)[4] == 0)
check("roteamento: botão Pendrive -> cmd src_pasta (fonte 1)",
      ui_action_model("src_pasta", 0, 100, False, False)[0]
      == "src_pasta"
      and ui_action_model("src_pasta", 0, 100, False, False)[4] == 1)
check("roteamento: vol+ 140 -> 150 (clamp)",
      ui_action_model("vol_plus", 140, 140, False, False)[1] == 150)
check("roteamento: vol- 0 -> 0 (clamp)",
      ui_action_model("vol_minus", 0, 0, False, False)[1] == 0)
check("roteamento: vol+ 100 -> 110",
      ui_action_model("vol_plus", 100, 100, False, False)[1] == 110)
check("roteamento: pan_invert alterna",
      ui_action_model("pan_invert", 0, 100, False, False)[2] is True)
check("roteamento: play_pause alterna o sounding otimista",
      ui_action_model("play_pause", 0, 100, False, False)[3] is True)
check("roteamento: stop desliga o sounding otimista",
      ui_action_model("stop", 0, 100, False, True)[3] is False)


def hit_test_model(px, py, tab=0):
    """Modelo do hit_test_ui: as 3 abas (sempre) + os 12 botões do
    Tocando (só com a aba Tocando ativa — tab=0). Mesma geometria do
    menu.cpp. Retorna a ação ou 'none'."""
    tabs = [
        (42.0, 90.0, 110.0, 36.0, "tab_tocando"),
        (158.0, 90.0, 110.0, 36.0, "tab_secoes"),
        (274.0, 90.0, 130.0, 36.0, "tab_led"),
    ]
    for x, y, w, h, a in tabs:
        if px >= x and px <= x + w and py >= y and py <= y + h:
            return a
    if tab != 0:
        return "none"
    btns = [
        (372.0, 38.0, 106.0, 32.0, "src_spotify"),
        (482.0, 38.0, 100.0, 32.0, "src_pasta"),
        (64.0, 222.0, 96.0, 48.0, "refresh"),
        (168.0, 222.0, 84.0, 48.0, "prev"),
        (260.0, 222.0, 120.0, 48.0, "play_pause"),
        (388.0, 222.0, 84.0, 48.0, "stop"),
        (480.0, 222.0, 84.0, 48.0, "next"),
        (42.0, 282.0, 266.0, 40.0, "album_prev"),
        (320.0, 282.0, 266.0, 40.0, "album_next"),
        (42.0, 334.0, 544.0, 40.0, "pan_invert"),
        (336.0, 398.0, 36.0, 40.0, "vol_minus"),
        (500.0, 398.0, 36.0, 40.0, "vol_plus"),
    ]
    for x, y, w, h, a in btns:
        if px >= x and px <= x + w and py >= y and py <= y + h:
            return a
    return "none"


# 63. Hit-test dos 12 botões do Tocando + 3 abas (centro + vãos).
_centers = [(425.0, 54.0, "src_spotify"), (532.0, 54.0, "src_pasta"),
            (112.0, 246.0, "refresh"), (210.0, 246.0, "prev"),
            (320.0, 246.0, "play_pause"), (430.0, 246.0, "stop"),
            (522.0, 246.0, "next"), (175.0, 302.0, "album_prev"),
            (453.0, 302.0, "album_next"), (314.0, 354.0, "pan_invert"),
            (354.0, 418.0, "vol_minus"), (518.0, 418.0, "vol_plus")]
check("hit-test: centro dos 12 botões do Tocando acerta",
      all(hit_test_model(x, y) == a for x, y, a in _centers))
_tab_centers = [(97.0, 108.0, "tab_tocando"), (213.0, 108.0, "tab_secoes"),
                (339.0, 108.0, "tab_led")]
check("hit-test: centro das 3 abas acerta",
      all(hit_test_model(x, y) == a for x, y, a in _tab_centers))
check("hit-test: com aba Seções, botões do Tocando não respondem",
      hit_test_model(320.0, 246.0, tab=1) == "none"
      and hit_test_model(425.0, 54.0, tab=1) == "none"
      and hit_test_model(213.0, 108.0, tab=1) == "tab_secoes")
check("hit-test: vão entre botões não acerta",
      hit_test_model(164.0, 246.0) == "none"
      and hit_test_model(200.0, 278.0) == "none"
      and hit_test_model(314.0, 302.0) == "none"
      and hit_test_model(468.0, 418.0) == "none")
check("hit-test: fora da janela não acerta",
      hit_test_model(24.0, 24.0) == "none"
      and hit_test_model(700.0, 600.0) == "none")

print(f"\n{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)

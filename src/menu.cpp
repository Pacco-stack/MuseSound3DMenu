// MuseSound3DMenu — menu.cpp
// Menu NATIVO integrado (estilo Kerosene) — v0.2.1. Por ordem do Juan
// (2026-12-28 23:08): "na proxima atualização ja faz o menu e o mod do
// som junto" + 23:09 "já vai adiantando ai".
//
// ARQUITETURA (decisão, com evidência — ver README.md §1):
//   DOIS plugins + calço mínimo no .luau (caminho (b)), NÃO um .asi só
//   absorvendo o motor de áudio (caminho (a), rejeitado). O menu emite
//   UM evento novo, ms3d:ui_cmd {"action": ...}, pelo Host::emit_event
//   (vise.hpp; provado em produção no sentido contrário: o plugin emite
//   ms3d:status/notice/beat e o .luau consome). Um calço no
//   MuseSound3D.luau (v5.15 + NATIVE_MENU) despacha o ui_cmd para a
//   camada de ação que JÁ EXISTE (ACT.run_action) e devolve o estado
//   (volume/fonte/pan) em ms3d:ui_state. O .luau continua dono do
//   spatial(), do vínculo ao veículo, das caixas e dos LEDs — e o
//   plugin de áudio (MuseSound3DBox 0.3.16) NÃO MUDA: zero linhas.
//   O caminho (a) exigiria reescrever o spatial() + gerenciador de
//   caixas em C++ contra natives do jogo que o spike nunca chamou e o
//   SDK não provou expor, e fundir 4 threads + HUD + tick num módulo
//   só (um bug no menu silenciaria a caixa). Ver README.md §1.
//
// O PROBLEMA QUE O MENU NATIVO RESOLVE: hoje o mouse do menu .luau
// depende de DOIS toggles independentes (Insert → overlay visível, F6
// → cursor solto no runner fechado) — é isso que causa o bug do cursor
// (v0.3.11–v0.3.15: dessincronia, delay de ~60 ms). Num menu nativo,
// o menu é dono do cursor: mostra ao abrir, esconde ao fechar, em
// estado ABSOLUTO (sem toggle), lê o clique ele mesmo e bloqueia o
// jogo. O spike v0.1.0–v0.1.3 provou cada peça no jogo (desenho por
// register_hud, cursor de software modo 1, clique LL com 117 acertos
// e 0 perdidos na v0.1.2); a trava de câmera por registro de raw input
// (v0.1.3) falhou no teste com erro 87 — o conserto (janela
// só-de-mensagens como alvo do INPUTSINK) está nesta versão.
//
// FATIA 1 (esta versão): casca F4 + Tocando ligada às ações reais
// (Tocar/Pausar, próxima/anterior, Parar, Atualizar lista, volume
// 0–150%, inverter lados, trocar a fonte). Próximas fatias: Seções
// (Caixas/Alto-falantes/Portas/Diagnóstico), depois Luzes LED.
//
// CAMINHO DE DESENHO ESCOLHIDO — VISE register_hud (vise_draw_api_v1),
// NÃO um hook próprio do Present. Por quê (avaliado no fonte):
//   * O núcleo JÁ hooka o Present do swapchain (core/src/
//     dx12_imgui_overlay.cpp: install_slots — patch do slot 8 da vtable,
//     com probe matching, classificação de módulo e publicação de slot
//     compartilhado para frame-gen (sl.interposer.dll)). Um segundo
//     patcher teria que encadear exatamente certo (Present, Present1,
//     ResizeBuffers) sem quebrar o overlay — risco alto, sem necessidade.
//   * A API do host JÁ expõe desenho nativo: register_hud roda no
//     render thread do overlay a cada frame, mesmo com a janela do VISE
//     fechada (vise.h: "overlay_draw" capability; o draw do .luau usa
//     exatamente este caminho por baixo do vise.ui). A tabela
//     vise_draw_api_v1 tem retângulo com rounding, outline, linha,
//     texto em qualquer tamanho (draw_text_px, com pesos), gradiente,
//     clip rect e canvas (upload RGBA = imagens). É D3D12 nativo, sem
//     ImGui, sem .luau — e sem depender do Kerosene/ViceHook.
//   * O que falta aqui vs. o Kerosene: fonte customizada (.ttf/.otf) e
//     imagem por arquivo (o draw do host só tem a fonte padrão do
//     overlay; imagem só via canvas RGBA, que precisaria de um decoder
//     PNG no plugin). Para o spike não faz falta; para o painel nativo
//     completo, ver o caminho B no relatório.
// CAMINHO B (avaliado, NÃO usado no spike) — API de desenho do ViceHook
// (drawRect/drawText/createTexture/createFont + scriptRegister): é a
// construção literal do Kerosene (o binário dele importa drawRect,
// drawText, drawImage, createTexture de ViceHook.dll — conferido com
// objdump no Kerosene.asi copiado). Dá fonte customizada e imagem por
// arquivo, mas exige ViceHook.dll carregado (só existe no PC do Juan
// porque o Kerosene o carrega) e desenho a partir de um script fiber.
// Se o painel nativo completo precisar de fonte/imagem, o caminho B é
// o próximo passo — o spike prova o resto (cursor/input) no caminho A.
//
// CURSOR — estado ABSOLUTO, sem Insert/F6:
//   * ShowCursor é um contador por processo: o spike força o contador
//     para >= 0 ao abrir e < 0 ao fechar (loop com teto de 64
//     iterações, com o valor final no log). Sem toggle, sem depender
//     de quem chamou antes.
//   * NUANCE HONESTA (conferida no fonte): o hook de esconder cursor
//     do núcleo (core/src/qol_worker.cpp, WH_CALLWNDPROCRET) é OPT-IN,
//     desligado por padrão (core_config.hpp: hide_cursor = false) e SÓ
//     esconde enquanto um CONTROLE está ativo (XInput/SDL/HID),
//     restaurando em qualquer atividade de mouse/teclado. No PC do
//     Juan (mouse+teclado) ele quase certamente está dormente — o
//     cursor some durante o jogo por comportamento do PRÓPRIO jogo, não
//     por esse hook. A afirmação da v0.3.14 ("o núcleo esconde o cursor
//     via hook") precisa dessa nuance. O teste em jogo decide se o
//     ShowCursor absoluto basta.
//   * Modo de cursor por .ini (cursor_mode): 0 = ShowCursor absoluto
//     (padrão); 1 = cursor de software (o HUD desenha uma setinha na
//     posição do mouse — funciona mesmo que o cursor do SO não
//     apareça); 2 = os dois (para comparar; pode mostrar DOIS
//     cursores — é esperado nesse modo).
//
// INPUT — leitura por EVENTO + bloqueio estilo Kerosene:
//   * Leitura: o gancho WH_MOUSE_LL (sempre instalado, ver abaixo) é o
//     LEITOR PRIMÁRIO de cliques — cada pressionar do botão esquerdo é
//     um EVENTO que cai num anel SPSC, e o tick drena o anel, loga
//     "botao visto" e registra o clique (v0.1.2). O poll por
//     GetAsyncKeyState (borda PRESSED, bit 0, + nível, bit 15, com
//     prime na abertura) SÓ é fallback, se o LL falhar — e com o LL
//     ativo o poll NÃO registra nada (sem duplo registro). Pela
//     compat (vise/compat/vicehook/...: "Plugin and menu callers are
//     never hidden"), as leituras do plugin NÃO são escondidas pelo
//     bloqueio — o Kerosene faz exatamente isso do próprio módulo
//     dele. v0.1.1 usava só o poll (bit 0); o teste em jogo registrou
//     ZERO cliques em 20 s com o menu aberto sem distinguir "não
//     clicou" de "o clique se perdeu" — é o que o "botao visto" da
//     v0.1.2 resolve.
//   * Bloqueio de teclado: blockGameInput(VH_BLOCK_KEYBOARD) do
//   * Bloqueio de teclado: blockGameInput(VH_BLOCK_KEYBOARD) do
//     ViceHook.dll, resolvido por nome via GetProcAddress (o DLL já
//     está carregado porque o Kerosene o carrega; sem ele, o spike
//     vira no-op nesse ponto e registra no log). Re-armado a cada
//     tick com o menu aberto (expira em 500 ms sem re-arme —
//     kVhKeyboardBlockExpiryMs; para desbloquear basta PARAR de
//     re-armar). Sem o ViceHook, NÃO HÁ bloqueio de teclado possível
//     pelo plugin (gancho LL/WndProc não para o GetAsyncKeyState nem
//     o GameInput scan do jogo — lição da v0.3.6, que morreu por
//     isso). O spike registra qual caminho está ativo.
//   * Bloqueio de mouse: o mesmo blockGameInput (VH_BLOCK_MOUSE)
//     quando o ViceHook existe; QUANDO NÃO EXISTE, o gancho próprio
//     WH_MOUSE_LL (mesmo mecanismo do mouse_proc da compat e do
//     NavFilter da v0.3.13: thread com message pump, proc sem I/O)
//     come os botões/rodinha sobre a janela do jogo com o menu
//     aberto — os movimentos passam sempre (o GetCursorPos precisa
//     deles). Com ViceHook, o gancho NÃO come (o blockGameInput já
//     come) — só observa e registra os pressionares no anel (v0.1.2).
//     O gancho registra no log o que comeu (contador).
//   * Câmera (v0.2.0): REGISTRO de raw input do próprio spike — com o
//     menu aberto o spike registra o mouse (RegisterRawInputDevices,
//     RIDEV_INPUTSINK, com a JANELA SÓ-DE-MENSAGENS do plugin como
//     alvo); pelo mecanismo do próprio binário do runner, isso faz a
//     thread dedicada de raw input do jogo PAUSAR ("another component
//     took the raw mouse input"). Ao fechar, desregistra (RIDEV_REMOVE)
//     e a thread retoma. Segunda
//     camada: o gancho WH_GETMESSAGE (v0.1.2, MANTIDO) come o WM_INPUT
//     de mouse na bomba da janela — é para onde o olhar cai quando a
//     thread dedicada para (fallback). Só com o menu aberto e o jogo
//     em primeiro plano, fail-open (ver RawMouseCapture e MsgHook).
//   * F4: lido pelo tick via GetAsyncKeyState (borda + debounce de
//     300 ms), SÓ quando a janela em primeiro plano é do processo do
//     jogo. SEM SendInput, SEM Insert, SEM F6 — grep o arquivo: não
//     existe nenhum SendInput aqui.
//
// DESENHO: o callback do HUD roda no render thread do overlay — NUNCA
// loga, NUNCA trava lock, NUNCA chama natives do jogo, só lê atomics
// e desenha. Todo log acontece no tick.
//
// PONTE COM O MOD (v0.2.0): este plugin SÓ fala com o mod por eventos
// ms3d:* do host — nunca toca o áudio direto. Emite SÓ "ms3d:ui_cmd"
// ({"action": "play_pause"|"prev"|"next"|"stop"|"refresh_list"|
// "album_prev"|"album_next"|"vol_plus"|"vol_minus"|"src_spotify"|
// "src_pasta"|"pan_invert"}) e assina SÓ "ms3d:status", "ms3d:notice"
// e "ms3d:ui_state". NUNCA emite ms3d:car/ms3d:cmd/ms3d:spotify_cmd/
// ms3d:menu — esses continuam sendo do .luau (spatial, ações, bind
// F4→Insert+F6 do menu .luau, que aqui NÃO abre: o calço NATIVE_MENU
// guarda o toggle F4 do .luau). Para o teste, o .luau do mod tem que
// ser o CALÇO (MuseSound3D.luau desta pasta), não o v5.15 puro — ver
// README.md. O fallback é o v5.15 puro sem este .asi (menu .luau).
//
// v0.1.1 — DOIS consertos (Juan, 2026-12-28 22:08):
//   (1) CLIQUE: o tick lia GetAsyncKeyState(VK_LBUTTON) ~30x/s e só
//   registrava na borda do NÍVEL (bit 15, "pressionado AGORA") — um
//   toque rápido (<33 ms, entre dois ticks) sumia por completo. No
//   teste do modo 1 (log MuseSound3DMenu-091c4377.log), dois
//   cliques lentos acertaram (LIGADO, DESLIGADO) e nenhum clique
//   depois foi registrado — nem acerto, nem fora. FIX: borda PRESSED
//   (bit 0, "pressionado desde a última chamada") + nível, com prime
//   na primeira tick com o menu aberto (sem clique fantasma ao
//   abrir). É o conserto que os próprios docs do Kerosene mandam
//   (kerosene.gg/docs/addons/input/): "use _PRESSED, not _DOWN: a
//   quick tap can come and go within one frame".
//   (2) CÂMERA: com o menu aberto a câmera continuava olhando junto
//   com o mouse — o blockGameInput(VH_BLOCK_MOUSE) NÃO cobre o olhar:
//   a compat (vise/compat/vicehook/include/vise/compat/
//   vicehook_input.h) deixa os pacotes crus de mouse passarem
//   ("Raw keyboard packet only. Mouse and HID packets stay") e só
//   come cliques/rodinha; o teste em jogo provou (a câmera orbitava
//   com o bloqueio armado). O olhar é travado pela TRAVA DE CURSOR
//   do runner — "Vodka's cursor lock" (F6), nos docs do Kerosene:
//   "the game holds it in the middle of the window for looking
//   around, until the player lets it go with their cursor lock
//   (F6)". FIX: mandar F6 (hold 40 ms, o padrão provado do mod —
//   menu_f6.h, v0.3.14/0.3.15) ao abrir (libera a trava) e ao fechar
//   (devolve a trava), pareado como o mod. SÓ o F6 — NUNCA Insert
//   (o spike desenha via register_hud e lê o clique ele mesmo; o
//   Insert é só para o overlay ImGui do mod). O F6 aqui é só para a
//   CÂMERA: o cursor continua absoluto (software, modo 1) ou
//   ShowCursor (modo 0), sem depender do toggle do F6. Se o F6 for
//   perdido numa transição, a câmera mexe mas o menu continua
//   clicável — falha menor que o descompasso do cursor do mod.
//   Caminhos avaliados e NÃO usados: VH_BLOCK_MOUSE_POINTER (bit 8)
//   — a compat dobra para VH_BLOCK_MOUSE sem camada de clip, não
//   acrescenta nada; comer WM_INPUT via WH_GETMESSAGE — depende de
//   como o jogo lê o raw input (GetRawInputBuffer passaria por cima)
//   e o jogo pode ler pelo GameInput; detour de GetRawInputData —
//   fundo e frágil demais para um spike. Se o F6 falhar no teste, o
//   próximo passo é o WM_INPUT.
//
// v0.1.2 — DOIS consertos (Juan, 2026-12-28 22:29: "não funcionou o
// click e não travou o cursor", teste da v0.1.1, log
// MuseSound3DMenu-d1ea16ec.log, sessão 3, 22:27:51–22:29:09):
//   (1) F6 REFUTADO E REMOVIDO: o log prova que a v0.1.1 estava
//   instalada (início "v0.1.1 start"), o menu abriu 1x por 20 s
//   (modo 1, ViceHook OK) e o F6 foi enviado PAREADO (f6=1 ao abrir,
//   +1 ao fechar, "F6 enviado" nos dois) — e a câmera CONTINUOU se
//   mexendo (relato do Juan). O clip do cursor é (1,1)-(1919,1079)
//   IGUAL ao abrir e ao fechar — o runner NÃO prende o cursor com
//   clip, então o F6 não se vê no clip. E o mouse se mexia livre
//   ((8,317) → (248,313)) — a trava nunca esteve observavelmente
//   engatada nem na v0.1.0 (sem F6) nem na v0.1.1 (com F6). O F6 é
//   um toggle CEGO (sem API para ler o estado): se a trava já
//   estivesse solta, o F6 de abrir TRAVARIA (e o de fechar soltaria)
//   — invertido — e poderia até recentralizar o cursor e congelar a
//   setinha do modo 1 no centro. REMOVIDO: sem SendInput, sem F6.
//   (2) CÂMERA — comer o WM_INPUT: o olhar é movido pelos deltas de
//   raw input que o jogo lê, e nem o blockGameInput nem a trava de
//   cursor seguram isso. FIX: um gancho WH_GETMESSAGE na thread da
//   janela do jogo, instalado ao abrir e desinstalado ao fechar, que
//   come as mensagens WM_INPUT DE MOUSE (vira WM_NULL) antes da
//   WndProc do jogo ver — só com o menu aberto, fail-open (se a
//   instalação falhar, o log avisa e o menu segue sem a trava).
//   Limite honesto: se o jogo drenar o raw input por
//   GetRawInputBuffer em vez de WM_INPUT, comer a mensagem não para
//   nada — o log prova (wm_in=0 com a câmera mexendo) e o próximo
//   passo seria RIDEV_REMOVE ou detour (fora do escopo do spike).
//   (3) CLIQUE — leitor por EVENTO: o poll (bit 0 + nível) registrou
//   ZERO cliques em 20 s com o menu aberto (cliques=0, fora=0 — nem
//   acerto, nem erro). A lógica do poll foi conferida à mão e está
//   correta no papel, e o check script só simula a lógica — não
//   prova o comportamento real da API no jogo. Ou o Juan não clicou
//   nessa janela (ele estava mexendo o mouse para testar a câmera),
//   ou os apertos não chegaram ao poll — o log não distingue. FIX:
//   o gancho WH_MOUSE_LL vira o LEITOR PRIMÁRIO de cliques
//   (instalado sempre, não só sem ViceHook): cada pressionar do
//   botão esquerdo é um EVENTO, independente do poll. Sem duplo
//   registro: com o LL ativo o poll não registra nada (o poll só é
//   fallback se o LL falhar). Com ViceHook, o LL só OBSERVA (o
//   blockGameInput já come os cliques); sem ViceHook, ele come
//   (fallback, como antes). DIAGNÓSTICO NOVO: o tick loga CADA
//   pressionar visto ("menu: botao visto (menu=aberto/fechado,
//   x,y)") — o próximo log distingue "ele não clicou" de "o clique
//   não foi registrado".
//
// v0.1.3 — CÂMERA pelo caminho certo (prova do binário do runner):
//   O vodka.exe (41.388.032 bytes, baixado do Drive do Juan) prova:
//   importa RegisterRawInputDevices, GetRawInputData e
//   GetRawInputBuffer (NENHUM gameinput.dll); strings: "F6 = cursor
//   lock"; "mouse aiming: dedicated raw-input thread disabled
//   (LARP_MOUSE_RAW_THREAD=0); using game window pump"; "mouse aiming:
//   another component took the raw mouse input; pausing dedicated
//   raw-input thread until target window closes"; "another component
//   took the raw mouse input (registered without a target window);
//   the dedicated raw-input thread stops, falling back to game window
//   pump"; "reclaimed raw mouse input for dedicated thread after
//   temporary window closed"; "1:1 through the title's look (released
//   on its menus, F10 and the weapon wheel)". CONCLUSÃO: o olhar é
//   alimentado por uma THREAD DEDICADA de raw input (drena por
//   GetRawInputBuffer), NÃO pela bomba da janela — por isso o
//   WH_GETMESSAGE da v0.1.2 quase certamente NÃO segura a câmera (o
//   log da v0.1.2 vai mostrar wm_in=0/0 com a câmera mexendo). E o
//   F6 só alterna a trava do cursor (visibilidade/confinamento), não
//   o fluxo de deltas da thread — por isso o F6 da v0.1.1 não segurou
//   o olhar. FIX: com o menu aberto o spike REGISTRA o mouse em raw
//   input ele mesmo (RIDEV_INPUTSINK, SEM janela-alvo) — pelo
//   mecanismo do próprio binário, a thread dedicada PAUSA; ao fechar,
//   desregistra (RIDEV_REMOVE) e a thread retoma ("reclaimed").
//   Os deltas que chegarem ao spike são IGNORADOS (o cursor de
//   software continua por GetCursorPos — o spike não precisa deles;
//   o MsgHook já conta o fluxo em wm_in). MsgHook MANTIDO como
//   segunda camada: quando a thread dedicada para, o olhar cai na
//   bomba da janela — e é exatamente essa bomba que o MsgHook come;
//   sem o MsgHook, o fallback passaria. Fail-open: se o registro
//   falhar, AVISO no log e o menu segue (a câmera pode mexer — o log
//   dirá, com raw=off + wm_in). Caminhos rejeitados: detour de
//   GetRawInputData (fundo e frágil demais para um spike); tentar
//   desregistrar o runner (RIDEV_REMOVE só remove o registro de quem
//   chama — não dá para remover o registro do runner pelo plugin).
//   O CLIQUE da v0.1.2 NÃO muda (LL por evento + "botao visto").
//
// v0.2.0 — CÂMERA: o registro da v0.1.3 FALHOU no teste em jogo (log
//   MuseSound3DMenu-89cef775.log, sessão 23:08:47, modo 1):
//   "AVISO registro raw input FALHOU (GetLastError=87)" em TODAS as
//   aberturas, raw=off em todas as linhas de status, wm_in=0/0 sempre.
//   87 é ERROR_INVALID_PARAMETER: RegisterRawInputDevices com
//   RIDEV_INPUTSINK EXIGE um hwnd válido — NULL com INPUTSINK dá 87.
//   O mecanismo do binário NÃO foi refutado (o registro nem chegou a
//   acontecer); o bug é o parâmetro. FIX: uma JANELA SÓ-DE-MENSAGENS
//   (HWND_MESSAGE, invisível, criada no init) como alvo do registro;
//   RIDEV_REMOVE com o mesmo hwnd ao fechar; a janela é destruída no
//   shutdown. Os deltas que chegam são drenados no tick (descartados).
//   O clique da v0.1.3 estava PERFEITO (46 acertos, 0 perdidos).
// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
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

namespace {

// --- Constantes do spike --------------------------------------------------
constexpr const char* kPluginName = "MuseSound3DMenu";
constexpr const char* kVersion = "0.2.1";
constexpr const char* kAuthor = "Muse/Juan (GPL-3.0, see LICENSE)";

// Valores ABI do ViceHook.dll — conferidos contra os static_asserts de
// compat/tests/vicehook_0170_c11_check.c (VH_BLOCK_KEYBOARD == 1,
// VH_BLOCK_PAD_NAV == 2, VH_BLOCK_MOUSE == 4,
// VH_BLOCK_MOUSE_POINTER == 8). São a ABI entre o nosso plugin e o
// ViceHook.dll REAL (carregado pelo Kerosene); a reimplementação compat
// usa os mesmos valores.
constexpr uint32_t kVhBlockKeyboard = 1u;
constexpr uint32_t kVhBlockPadNav = 2u;
constexpr uint32_t kVhBlockMouse = 4u;
// Bit 8 (0.15 cursor flag): a compat dobra para VH_BLOCK_MOUSE.
constexpr uint32_t kVhBlockMousePointer = 8u;

// Teclas (decimal, mesmo estilo do kMenuKeys do mod).
constexpr int kVkMenu = 0x73;      // F4 — abre/fecha a janelinha
constexpr int kVkLButton = 0x01;   // VK_LBUTTON

// Geometria da janela do menu (coordenadas de cliente, mesmo espaço
// de desenho do overlay — ver ESTUDO.md §7/§9). Janela 520x560 no
// canto superior esquerdo (o desenho aprovado do painel v6.1).
constexpr float kWinX = 24.0f;
constexpr float kWinY = 24.0f;
constexpr float kWinW = 580.0f;  // v0.2.1: 580x500 (o desenho v6.1)
constexpr float kWinH = 500.0f;
constexpr float kHeadH = 56.0f;  // cabeçalho (logo + título + modo)
constexpr float kTabsH = 48.0f;  // barra de abas

// Layout da tela TOCANDO (v0.2.1 — desenho v6.1, fatia 1). Botões em
// coordenadas absolutas de cliente (a janela está em kWinX/kWinY).
//   cabeçalho: logo azul + "MuseSound3D / SOM NA CAIXA" + modo
//     BLUETOOTH/PENDRIVE (2 botões — a fonte ativa é azul)
//   abas: Tocando / Seções / Luzes LED (estado local, sem ui_cmd)
//   tocando: título grande (fonte atual) + "Fonte: ..." + transporte
//     (5 pílulas) + álbuns (2) + inverter (1, vermelho/verde) +
//     barra do player (capa + faixa + volume -/barra/+/%)
//   rodapé: "Última ação" + "F4 fecha — v0.2.1" + linha de diagnóstico
constexpr float kPadX = 42.0f;   // margem interna (x)
constexpr float kContentW = 544.0f;  // 580 - 2*18 (a janela tem 18 de borda)
// Cabeçalho.
constexpr float kLogoX = 42.0f, kLogoY = 34.0f, kLogoS = 40.0f;
constexpr float kTitleX = 94.0f, kTitleY = 36.0f, kSubY = 62.0f;
constexpr float kModeX = 368.0f, kModeY = 34.0f, kModeW = 218.0f,
                kModeH = 40.0f;
constexpr float kModeBtX = 372.0f, kModeBtY = 38.0f, kModeBtW = 106.0f,
                kModeBtH = 32.0f;
constexpr float kModePdX = 482.0f, kModePdW = 100.0f;
// Abas.
constexpr float kTabY = 90.0f, kTabH = 36.0f;
constexpr float kTabTocX = 42.0f, kTabTocW = 110.0f;
constexpr float kTabSecX = 158.0f, kTabSecW = 110.0f;
constexpr float kTabLedX = 274.0f, kTabLedW = 130.0f;
// Tocando: título + meta + transporte + álbuns + inverter + player.
constexpr float kKickY = 140.0f;
constexpr float kBigTitleY = 156.0f;
constexpr float kMetaY = 194.0f;
constexpr float kTrY = 222.0f, kTrH = 48.0f;
constexpr float kTrRefreshX = 64.0f, kTrRefreshW = 96.0f;
constexpr float kTrPrevX = 168.0f, kTrPrevW = 84.0f;
constexpr float kTrPlayX = 260.0f, kTrPlayW = 120.0f;
constexpr float kTrStopX = 388.0f, kTrStopW = 84.0f;
constexpr float kTrNextX = 480.0f, kTrNextW = 84.0f;
constexpr float kAlbY = 282.0f, kAlbH = 40.0f, kAlbW = 266.0f;
constexpr float kAlbX1 = 42.0f, kAlbX2 = 320.0f;
constexpr float kInvX = 42.0f, kInvY = 334.0f, kInvW = 544.0f,
                kInvH = 40.0f;
constexpr float kPbY = 386.0f, kPbH = 60.0f;  // barra do player
constexpr float kCoverX = 50.0f, kCoverY = 392.0f, kCoverS = 48.0f;
constexpr float kTrackX = 106.0f, kTrackY = 409.0f;
constexpr float kVolMinusX = 336.0f, kVolMinusY = 398.0f, kVolMinusW = 36.0f,
                kVolMinusH = 40.0f;
constexpr float kVolBarX = 380.0f, kVolBarY = 412.0f, kVolBarW = 112.0f,
                kVolBarH = 12.0f;
constexpr float kVolPlusX = 500.0f, kVolPlusW = 36.0f;
constexpr float kVolPctX = 544.0f, kVolPctY = 410.0f;
// Rodapé.
constexpr float kFootDivY = 458.0f;
constexpr float kFoot1Y = 468.0f;
constexpr float kFoot2Y = 488.0f;

// Ações do menu (o id é o que vai no ms3d:ui_cmd — as abas são estado
// LOCAL e não emitem nada).
enum class UiAction : int {
    kNone = 0,
    kTabTocando,   // aba Tocando (local)
    kTabSecoes,    // aba Seções (local, "em breve")
    kTabLed,       // aba Luzes LED (local, "em breve")
    kSrcSpotify,   // botão BLUETOOTH -> "src_spotify"
    kSrcPasta,     // botão PENDRIVE -> "src_pasta"
    kRefresh,      // "refresh_list"
    kPrev,         // "prev"
    kPlayPause,    // "play_pause"
    kStop,         // "stop"
    kNext,         // "next"
    kAlbumPrev,    // "album_prev"
    kAlbumNext,    // "album_next"
    kPanInvert,    // "pan_invert"
    kVolMinus,     // "vol_minus"
    kVolPlus,      // "vol_plus"
};

// Tabela de hit-test (ordem = ordem de desenho). As 3 abas valem
// sempre; os 12 botões do Tocando só valem com a aba Tocando ativa.
struct UiButton {
    float x, y, w, h;
    UiAction action;
};
constexpr UiButton kUiTabs[] = {
    {kTabTocX, kTabY, kTabTocW, kTabH, UiAction::kTabTocando},
    {kTabSecX, kTabY, kTabSecW, kTabH, UiAction::kTabSecoes},
    {kTabLedX, kTabY, kTabLedW, kTabH, UiAction::kTabLed},
};
constexpr size_t kUiTabCount = sizeof kUiTabs / sizeof kUiTabs[0];
constexpr UiButton kUiButtons[] = {
    {kModeBtX, kModeBtY, kModeBtW, kModeBtH, UiAction::kSrcSpotify},
    {kModePdX, kModeBtY, kModePdW, kModeBtH, UiAction::kSrcPasta},
    {kTrRefreshX, kTrY, kTrRefreshW, kTrH, UiAction::kRefresh},
    {kTrPrevX, kTrY, kTrPrevW, kTrH, UiAction::kPrev},
    {kTrPlayX, kTrY, kTrPlayW, kTrH, UiAction::kPlayPause},
    {kTrStopX, kTrY, kTrStopW, kTrH, UiAction::kStop},
    {kTrNextX, kTrY, kTrNextW, kTrH, UiAction::kNext},
    {kAlbX1, kAlbY, kAlbW, kAlbH, UiAction::kAlbumPrev},
    {kAlbX2, kAlbY, kAlbW, kAlbH, UiAction::kAlbumNext},
    {kInvX, kInvY, kInvW, kInvH, UiAction::kPanInvert},
    {kVolMinusX, kVolMinusY, kVolMinusW, kVolMinusH, UiAction::kVolMinus},
    {kVolPlusX, kVolMinusY, kVolPlusW, kVolMinusH, UiAction::kVolPlus},
};
constexpr size_t kUiButtonCount = sizeof kUiButtons / sizeof kUiButtons[0];

// Ação -> "action" do ms3d:ui_cmd (o calço .luau despacha o id).
// As abas retornam nullptr (são locais — ver dispatch_ui_action).
inline const char* ui_action_name(UiAction a) noexcept
{
    switch (a) {
        case UiAction::kSrcSpotify: return "src_spotify";
        case UiAction::kSrcPasta: return "src_pasta";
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

// Hit-test do menu (borda incluída, igual ao ImGui). tab: 0 = Tocando,
// 1 = Seções, 2 = Luzes LED — com o placeholder aberto, só as abas
// respondem (os botões do Tocando ficam escondidos atrás dele).
inline UiAction hit_test_ui(float px, float py, int tab) noexcept
{
    for (size_t i = 0; i < kUiTabCount; ++i) {
        const UiButton& b = kUiTabs[i];
        if (px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h)
            return b.action;
    }
    if (tab != 0) return UiAction::kNone;
    for (size_t i = 0; i < kUiButtonCount; ++i) {
        const UiButton& b = kUiButtons[i];
        if (px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h)
            return b.action;
    }
    return UiAction::kNone;
}

// Cores (float 0..1, RGBA) — paleta do preview v6.1.
struct Rgba { float r, g, b, a; };
constexpr Rgba kColWinBg{0.051f, 0.071f, 0.110f, 0.96f};    // #0d121c painel
constexpr Rgba kColHeadBg{0.071f, 0.106f, 0.169f, 1.0f};    // #121b2b cabeçalho
constexpr Rgba kColTabsBg{0.039f, 0.059f, 0.094f, 1.0f};    // #0a0f18 abas/modo
constexpr Rgba kColPanel2{0.067f, 0.098f, 0.153f, 1.0f};    // #111927 botão/barra
constexpr Rgba kColPanel3{0.086f, 0.125f, 0.200f, 1.0f};    // #162033 hover
constexpr Rgba kColBorder{0.133f, 0.188f, 0.290f, 1.0f};    // #22304a borda
constexpr Rgba kColLineSoft{0.102f, 0.149f, 0.224f, 1.0f};  // #1a2639 divisor
constexpr Rgba kColText{0.933f, 0.953f, 0.984f, 1.0f};      // #eef3fb texto
constexpr Rgba kColMuted{0.576f, 0.639f, 0.729f, 1.0f};      // #93a3ba apagado
constexpr Rgba kColFaint{0.392f, 0.455f, 0.557f, 1.0f};      // #64748e fraco
constexpr Rgba kColBtn{0.067f, 0.098f, 0.153f, 1.0f};        // #111927 botão
constexpr Rgba kColBtnHover{0.086f, 0.125f, 0.200f, 1.0f};   // #162033 hover
constexpr Rgba kColBtnOn{0.153f, 0.682f, 0.376f, 1.0f};      // #27ae60 verde
constexpr Rgba kColBtnOnHover{0.208f, 0.816f, 0.498f, 1.0f}; // #35d07f
constexpr Rgba kColBtnOff{0.753f, 0.224f, 0.169f, 1.0f};     // #c0392b vermelho
constexpr Rgba kColBtnOffHover{0.878f, 0.376f, 0.310f, 1.0f}; // #e0604f
constexpr Rgba kColAccent{0.180f, 0.486f, 0.965f, 1.0f};     // #2E7CF6 azul
constexpr Rgba kColAccentHi{0.357f, 0.608f, 1.000f, 1.0f};   // #5b9bff azul claro

// --- Funções puras (testáveis, sem host) ----------------------------------
// Hit-test do botão. Borda incluída (<=): clicar exatamente na borda
// conta como dentro, igual ao ImGui.
inline bool point_in_rect(float px, float py, float x, float y, float w,
                          float h) noexcept
{
    return px >= x && px <= x + w && py >= y && py <= y + h;
}

// --- Estado compartilhado -------------------------------------------------
// Tudo atômico: o tick (input+log) e o render thread do HUD (desenho)
// acessam sem lock. O HUD NUNCA escreve.
//
// Anel SPSC de eventos de pressionar (v0.1.2): produtor é o proc do
// gancho LL (thread do pump), consumidor é o on_tick. Cada evento é um
// pressionar do botão esquerdo sobre a janela do jogo, com o estado do
// menu no instante do pressionar. head/tail são os únicos atomics que
// ordenam o acesso ao anel: o produtor escreve o slot e só então avança
// head (release); o consumidor lê head (acquire) e só então lê os slots.
struct PressEvent {
    int32_t x = 0;        // tela (o tick converte p/ cliente)
    int32_t y = 0;        // tela
    bool menu_open = false;  // menu aberto no instante do pressionar
};
constexpr size_t kPressRingSize = 64;

struct SpikeState {
    std::atomic<bool> menu_open{false};
    std::atomic<int> hover_action{0};  // UiAction sob o mouse (0 = nenhum)
    std::atomic<uint64_t> clicks{0};
    std::atomic<uint64_t> clicks_missed{0};
    std::atomic<float> mouse_x{0.0f};
    std::atomic<float> mouse_y{0.0f};
    std::atomic<int> cursor_mode{0};  // 0 ShowCursor, 1 software, 2 ambos
    std::atomic<int> cursor_counter{-999};  // último retorno do ShowCursor
    std::atomic<bool> vicehook_present{false};
    std::atomic<bool> block_armed{false};
    std::atomic<bool> hud_available{false};
    std::atomic<uint64_t> ll_eaten{0};
    std::atomic<bool> ll_button_down{false};  // o que o gancho LL viu
    std::atomic<uint64_t> f4_count{0};
    std::atomic<uint64_t> f4_debounced{0};
    // v0.2.0 — PONTE com o mod (ms3d:ui_cmd / ms3d:status / ms3d:notice /
    // ms3d:ui_state). O HUD só lê atomics; os textos usam duplo buffer
    // sem lock (o tick escreve no buffer inativo e vira o índice).
    std::atomic<bool> bridge_on{false};    // eventos do host disponíveis
    std::atomic<bool> audio_seen{false};   // algum ms3d:status já chegou
    std::atomic<uint64_t> ev_tx{0};        // ms3d:ui_cmd emitidos
    std::atomic<uint64_t> ev_rx{0};        // ms3d:status/notice/ui_state
    std::atomic<bool> sounding{false};     // a caixa soa (ms3d:status)
    std::atomic<int> volume{100};          // 0..150 (ms3d:ui_state)
    std::atomic<int> fonte{0};             // 0 = spotify, 1 = pasta
    std::atomic<bool> pan_invert{false};   // inverter lados (som)
    char track_text[2][192]{};             // faixa atual (ms3d:status)
    char last_notice[2][192]{};            // último aviso (ms3d:notice)
    std::atomic<int> track_idx{0};
    std::atomic<int> notice_idx{0};
    // v0.1.2 — anel de pressionares (leitor LL) + WM_INPUT (câmera).
    PressEvent press_ring[kPressRingSize];
    std::atomic<uint64_t> press_head{0};
    std::atomic<uint64_t> press_tail{0};
    std::atomic<uint64_t> press_seen{0};     // pressionares registrados
    std::atomic<uint64_t> press_dropped{0};  // perdidos por anel cheio
    std::atomic<bool> ll_reader_active{false};  // LL instalado = leitor
    std::atomic<uint64_t> wm_input_seen{0};   // WM_INPUT de mouse vistos
    std::atomic<uint64_t> wm_input_eaten{0};  // WM_INPUT de mouse comidos
    std::atomic<uint64_t> wm_input_dx{0};     // |dx|+|dy| comidos (px)
    // v0.1.3 — registro de raw input (trava da câmera): ativo agora,
    // quantos registros deram certo e quantos falharam (AVISO no log).
    std::atomic<bool> raw_capture_active{false};
    std::atomic<uint64_t> raw_capture_ok{0};
    std::atomic<uint64_t> raw_capture_fail{0};
    std::atomic<uint64_t> raw_remove_fail{0};  // v0.2.1: REMOVEs falhos
    // v0.2.1 — aba ativa do menu (0 = Tocando, 1 = Seções, 2 = Luzes
    // LED). Estado local: não emite ui_cmd; volta a Tocando ao abrir.
    std::atomic<int> tab{0};
    std::atomic<float> viewport_w{0.0f};
    std::atomic<float> viewport_h{0.0f};
};

SpikeState g_state;

// --- Logger + diretório da DLL ---------------------------------------------
glsb::Logger g_log;

std::wstring dll_directory()
{
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&dll_directory), &mod))
        return L"";
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(mod, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    std::wstring dir(path, n);
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);
    return dir;
}

void log_line(const std::string& line) { g_log.write(line); }

// --- Ponte com o mod (v0.2.0, caminho (b)) ---------------------------------
// (g_host é definido na seção de entrada, abaixo; a ponte só o usa.)
extern vise::Host g_host;
// O menu fala com o .luau (calço) SÓ por eventos do host:
//   emite  ms3d:ui_cmd   {"action": "<id>"}          (do tick, síncrono)
//   assina ms3d:status   {"text": "...", "sounding": 0|1, "audio": 0|1}
//   assina ms3d:notice   {"text": "..."}
//   assina ms3d:ui_state {"volume": 0..150, "fonte": "spotify"|"pasta",
//                          "pan": 0|1}
// Os callbacks de evento rodam no script tick thread (com isolamento
// de falha) e SÓ enfileiram (mutex curto) — o on_tick drena a fila e
// aplica no estado. O HUD nunca toca a fila nem o mutex: só lê
// atomics e os duplos buffers de texto. JSON mínimo, no mesmo estilo
// do plugin (busca por chave, sem biblioteca): o payload do host é o
// JSON serializado da tabela do .luau, então os campos chegam como
// {"text":"...","sounding":1} — o parser aceita string escapada e
// tabela (o .luau aceita as duas formas no sentido contrário).

// Extrai um campo string "chave":"valor" (com \" escapado). Vazio se
// não achar.
inline std::string json_str_field(const std::string& json,
                                  const std::string& key)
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
        const char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            const char n = json[++i];
            out += (n == 'n') ? '\n' : (n == 't') ? '\t' : n;
            continue;
        }
        if (c == '"') break;
        out += c;
    }
    return out;
}

// Extrai um campo inteiro "chave":123. -1 se não achar.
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

// Fila de eventos recebidos (produtor: callback do host; consumidor:
// on_tick). Um slot por evento; se encher, o mais antigo cai (o
// estado é corrigido pelo próximo evento — nada aqui é one-shot).
struct BridgeEvent {
    char name[24]{};
    char payload[256]{};
};
constexpr size_t kBridgeQueueSize = 16;
BridgeEvent g_bridge_queue[kBridgeQueueSize];
std::atomic<uint64_t> g_bridge_head{0};
std::atomic<uint64_t> g_bridge_tail{0};
std::mutex g_bridge_mutex;  // só protege o enqueue (callback) — o tick
                            // drena com o mesmo mutex, nunca no HUD

// Callback único das 3 assinaturas (o nome distingue). Roda no script
// tick thread: enfileira e volta — sem log, sem parse, sem natives.
// Assinatura do SDK: vise_event_fn = void(void*, vise_str_view name,
// vise_str_view payload_json) — sem flags.
void VISE_CALL on_bridge_event(void* /*user*/, vise_str_view name,
                               vise_str_view payload)
{
    if (name.data == nullptr) return;
    const std::string name_s(name.data, name.len);
    const std::string payload_s(payload.data != nullptr ? payload.data : "",
                                payload.data != nullptr ? payload.len : 0);
    std::lock_guard<std::mutex> lock(g_bridge_mutex);
    const uint64_t head = g_bridge_head.load(std::memory_order_relaxed);
    const uint64_t tail = g_bridge_tail.load(std::memory_order_relaxed);
    uint64_t slot = head;
    if (head - tail >= kBridgeQueueSize) {
        // Cheia: descarta o mais antigo (avança a cauda).
        g_bridge_tail.store(tail + 1, std::memory_order_relaxed);
    }
    BridgeEvent& ev = g_bridge_queue[slot % kBridgeQueueSize];
    std::snprintf(ev.name, sizeof ev.name, "%s", name_s.c_str());
    std::snprintf(ev.payload, sizeof ev.payload, "%s", payload_s.c_str());
    g_bridge_head.store(slot + 1, std::memory_order_relaxed);
}

// Aplica UM evento recebido no estado (roda no on_tick).
void apply_bridge_event(const char* name, const std::string& payload)
{
    g_state.ev_rx.fetch_add(1, std::memory_order_relaxed);
    if (std::strcmp(name, "ms3d:status") == 0) {
        g_state.audio_seen.store(true, std::memory_order_relaxed);
        const int snd = json_int_field(payload, "sounding");
        if (snd >= 0)
            g_state.sounding.store(snd != 0, std::memory_order_relaxed);
        const std::string text = json_str_field(payload, "text");
        if (!text.empty()) {
            const int idx = 1 - g_state.track_idx.load(
                                     std::memory_order_relaxed);
            std::snprintf(g_state.track_text[idx],
                          sizeof g_state.track_text[idx], "%s",
                          text.c_str());
            g_state.track_idx.store(idx, std::memory_order_relaxed);
        }
    } else if (std::strcmp(name, "ms3d:notice") == 0) {
        const std::string text = json_str_field(payload, "text");
        if (!text.empty()) {
            const int idx = 1 - g_state.notice_idx.load(
                                     std::memory_order_relaxed);
            std::snprintf(g_state.last_notice[idx],
                          sizeof g_state.last_notice[idx], "%s",
                          text.c_str());
            g_state.notice_idx.store(idx, std::memory_order_relaxed);
        }
    } else if (std::strcmp(name, "ms3d:ui_state") == 0) {
        const int vol = json_int_field(payload, "volume");
        if (vol >= 0 && vol <= 150)
            g_state.volume.store(vol, std::memory_order_relaxed);
        const std::string fonte = json_str_field(payload, "fonte");
        if (fonte == "spotify")
            g_state.fonte.store(0, std::memory_order_relaxed);
        else if (fonte == "pasta")
            g_state.fonte.store(1, std::memory_order_relaxed);
        const int pan = json_int_field(payload, "pan");
        if (pan >= 0)
            g_state.pan_invert.store(pan != 0, std::memory_order_relaxed);
    }
}

// Drena a fila de eventos (roda no on_tick).
void drain_bridge_events()
{
    std::lock_guard<std::mutex> lock(g_bridge_mutex);
    uint64_t tail = g_bridge_tail.load(std::memory_order_relaxed);
    const uint64_t head = g_bridge_head.load(std::memory_order_relaxed);
    while (tail != head) {
        const BridgeEvent& ev = g_bridge_queue[tail % kBridgeQueueSize];
        apply_bridge_event(ev.name, std::string(ev.payload));
        ++tail;
    }
    g_bridge_tail.store(tail, std::memory_order_relaxed);
}

// Emite ms3d:ui_cmd {"action": "<id>"} (roda no on_tick — síncrono no
// script tick thread, sem DEFERRED). Fail-open: sem bridge, só loga.
bool emit_ui_cmd(const char* action)
{
    if (!g_state.bridge_on.load(std::memory_order_relaxed)) {
        log_line(std::string("menu: ponte ausente — ui_cmd \"") + action +
                 "\" descartado");
        return false;
    }
    char payload[96];
    std::snprintf(payload, sizeof payload, "{\"action\":\"%s\"}", action);
    const vise_status_t st = g_host.emit_event(
        "ms3d:ui_cmd", payload, VISE_EVENT_EMIT_NONE);
    if (st == VISE_OK) {
        g_state.ev_tx.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    log_line(std::string("menu: AVISO emit ui_cmd \"") + action +
             "\" falhou (" + std::to_string(static_cast<int>(st)) + ")");
    return false;
}

// Despacha uma ação da tela Tocando: emite o ui_cmd e atualiza o
// estado local de forma OTIMISTA (o calço corrige via ms3d:ui_state /
// ms3d:status no próximo tick se a ação for recusada — ex.: álbum no
// Spotify). Roda no on_tick (dreno do clique).
void dispatch_ui_action(UiAction a, float cx, float cy)
{
    char buf[192];
    // v0.2.1: as ABAS são estado LOCAL — não emitem ui_cmd (o calço
    // .luau não sabe delas; o conteúdo das fatias 2 e 3 nem existe).
    if (a == UiAction::kTabTocando || a == UiAction::kTabSecoes ||
        a == UiAction::kTabLed) {
        const int tab = a == UiAction::kTabTocando
                            ? 0
                            : (a == UiAction::kTabSecoes ? 1 : 2);
        g_state.tab.store(tab, std::memory_order_relaxed);
        std::snprintf(buf, sizeof buf, "menu: clique (%.0f, %.0f) -> aba %s",
                      cx, cy,
                      tab == 0   ? "Tocando"
                      : tab == 1 ? "Secoes"
                                 : "Luzes LED");
        log_line(buf);
        return;
    }
    const char* name = ui_action_name(a);
    if (name == nullptr) return;
    std::snprintf(buf, sizeof buf, "menu: clique (%.0f, %.0f) -> %s",
                  cx, cy, name);
    log_line(buf);
    // Otimista (correção vem do calço no próximo tick). A fonte tem
    // botão PRÓPRIO por modo (v0.2.1 — não é mais um toggle), então o
    // estado é o botão clicado.
    if (a == UiAction::kVolPlus || a == UiAction::kVolMinus) {
        const int v = g_state.volume.load(std::memory_order_relaxed) +
                      (a == UiAction::kVolPlus ? 10 : -10);
        g_state.volume.store(v < 0 ? 0 : (v > 150 ? 150 : v),
                             std::memory_order_relaxed);
    } else if (a == UiAction::kPanInvert) {
        g_state.pan_invert.store(
            !g_state.pan_invert.load(std::memory_order_relaxed),
            std::memory_order_relaxed);
    } else if (a == UiAction::kPlayPause) {
        g_state.sounding.store(
            !g_state.sounding.load(std::memory_order_relaxed),
            std::memory_order_relaxed);
    } else if (a == UiAction::kStop) {
        g_state.sounding.store(false, std::memory_order_relaxed);
    } else if (a == UiAction::kSrcSpotify) {
        g_state.fonte.store(0, std::memory_order_relaxed);
    } else if (a == UiAction::kSrcPasta) {
        g_state.fonte.store(1, std::memory_order_relaxed);
    }
    emit_ui_cmd(name);
}

// --- Cursor absoluto (ShowCursor) ------------------------------------------
// ShowCursor é um contador POR PROCESSO: o valor de retorno é o contador
// novo. Forçar para >= 0 (visível) ou < 0 (escondido) dá estado ABSOLUTO
// sem depender de quem chamou antes. Teto de 64 iterações: se não
// convergir, algo está brigando pelo contador — o log registra.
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
    const int mode = g_state.cursor_mode.load(std::memory_order_relaxed);
    if (mode == 0 || mode == 2) {
        const int c = show_cursor_force(true);
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));  // IDC_ARROW
        log_line("menu: cursor MOSTRADO (ShowCursor contador=" +
                 std::to_string(c) + ", modo=" + std::to_string(mode) + ")");
    } else {
        log_line("menu: cursor de software (modo=1, sem ShowCursor)");
    }
}

void cursor_hide()
{
    const int mode = g_state.cursor_mode.load(std::memory_order_relaxed);
    if (mode == 0 || mode == 2) {
        const int c = show_cursor_force(false);
        log_line("menu: cursor ESCONDIDO (ShowCursor contador=" +
                 std::to_string(c) + ", modo=" + std::to_string(mode) + ")");
    } else {
        log_line("menu: cursor de software desligado (modo=1)");
    }
}

// --- Anel de pressionares (produtor: proc do gancho LL) ------------------
// Sem lock, sem I/O: só atomics. Se o anel estiver cheio (64 eventos sem
// drenar — um tick a cada ~40 ms drena tudo, então só em pane), o evento
// novo é descartado e contado (press_dropped, visível no status).
void record_press(int32_t x, int32_t y, bool menu_open)
{
    const uint64_t head =
        g_state.press_head.load(std::memory_order_relaxed);
    const uint64_t tail =
        g_state.press_tail.load(std::memory_order_acquire);
    if (head - tail >= kPressRingSize) {
        g_state.press_dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_state.press_ring[head % kPressRingSize] = PressEvent{x, y, menu_open};
    g_state.press_head.store(head + 1, std::memory_order_release);
    g_state.press_seen.fetch_add(1, std::memory_order_relaxed);
}

// (v0.1.2: o F6 foi REMOVIDO — a seção "Trava de cursor do runner (F6)"
// com send_f6_hold/log_clip_rect saiu daqui. Prova no log da v0.1.1,
// sessão 3: F6 enviado pareado (f6=1 ao abrir, +1 ao fechar) e a
// câmera continuou mexendo; clip (1,1)-(1919,1079) idêntico ao abrir e
// ao fechar; o mouse se mexia livre com e sem F6. Toggle cego sem
// estado legível — manter seria arriscar inverter a trava. A trava da
// câmera agora é o gancho WH_GETMESSAGE (MsgHook, abaixo).)

// --- Ponte do ViceHook (blockGameInput) -------------------------------------
// Resolvido por nome via GetProcAddress, SÓ se o DLL já estiver carregado
// (o Kerosene o carrega). NUNCA LoadLibrary: sem o Kerosene, o spike
// segue sem o bloqueio de teclado e registra isso no log (fail-open).
// Mesmo padrão de bridge da v0.3.6 (GetProcAddress por nome, sem
// redistribuir nada).
using BlockGameInputFn = void (*)(uint32_t);
BlockGameInputFn g_block_game_input = nullptr;

bool vicehook_resolve()
{
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (vh == nullptr) {
        log_line("menu: ViceHook.dll NAO carregado (sem Kerosene) — "
                 "bloqueio de teclado INATIVO; mouse cai para o gancho LL");
        return false;
    }
    auto fn = reinterpret_cast<BlockGameInputFn>(
        GetProcAddress(vh, "blockGameInput"));
    if (fn == nullptr) {
        log_line("menu: ViceHook.dll carregado mas sem blockGameInput — "
                 "bloqueio INATIVO");
        return false;
    }
    g_block_game_input = fn;
    g_state.vicehook_present.store(true, std::memory_order_relaxed);
    log_line("menu: ViceHook.dll OK, blockGameInput resolvido por nome");
    return true;
}

// Re-arma o bloqueio (teclado + mouse). O bloqueio expira em 500 ms sem
// re-arme (kVhKeyboardBlockExpiryMs na compat) — para desbloquear basta
// PARAR de chamar. Não existe "unblock" na API.
void block_rearm()
{
    if (g_block_game_input == nullptr) return;
    g_block_game_input(kVhBlockKeyboard | kVhBlockMouse);
    g_state.block_armed.store(true, std::memory_order_relaxed);
}

// --- Gancho de mouse LL (LEITOR PRIMÁRIO de cliques, v0.1.2) ------------
// Mesmo mecanismo do mouse_proc da compat (WH_MOUSE_LL numa thread com
// message pump) e do NavFilter da v0.3.13. Instalado SEMPRE (não só sem
// ViceHook): cada pressionar do botão esquerdo sobre a janela do jogo
// vira um EVENTO no anel (record_press) — o tick drena o anel, loga
// "botao visto" e registra o clique. O proc NÃO FAZ I/O: só atomics +
// GetForegroundWindow/GetWindowRect (o Windows descarta ganchos LL
// lentos). Comer (botões/rodinha sobre a janela do jogo, com o menu
// aberto) SÓ quando eat_enabled_ — isto é, SEM ViceHook: com ViceHook,
// o blockGameInput já come os cliques e o gancho só OBSERVA (comer
// duas vezes arriscaria deixar o botão preso no jogo). Os MOVIMENTOS
// passam sempre (o GetCursorPos precisa deles).
// Lógica de comer (vh_mouse_eat, compat): com o menu aberto e o ponto
// sobre a janela do jogo, come o botão/rodinha; um release cuja press o
// jogo já viu PASSA (senão o jogo fica com o botão preso).
class MouseHook {
  public:
    MouseHook() = default;
    MouseHook(const MouseHook&) = delete;
    MouseHook& operator=(const MouseHook&) = delete;

    bool install()
    {
        if (installed_.load(std::memory_order_acquire)) return true;
        own_pid_ = GetCurrentProcessId();
        pump_ready_.store(false, std::memory_order_release);
        pump_thread_ = std::thread([this] { pump_loop(); });
        for (int i = 0;
             i < 400 && !pump_ready_.load(std::memory_order_acquire); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return installed_.load(std::memory_order_acquire);
    }

    void shutdown()
    {
        const HHOOK hook = hook_.exchange(nullptr, std::memory_order_acq_rel);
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
    // Comer ligado = sem ViceHook (com ViceHook, o blockGameInput já
    // come os cliques e o gancho só observa). Chamar antes do install.
    void set_eat_enabled(bool enabled)
    {
        eat_enabled_.store(enabled, std::memory_order_release);
    }
    bool installed() const
    {
        return installed_.load(std::memory_order_acquire);
    }

  private:
    static bool point_over_game_window(POINT pt, DWORD own_pid)
    {
        const HWND fg = GetForegroundWindow();
        if (fg == nullptr) return false;
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == 0 || pid != own_pid) return false;
        RECT rc{};
        if (!GetWindowRect(fg, &rc)) return false;
        return pt.x >= rc.left && pt.x < rc.right && pt.y >= rc.top &&
               pt.y < rc.bottom;
    }

    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam)
    {
        if (code >= 0 && lparam != 0) {
            MouseHook* self = s_instance;
            const UINT msg = static_cast<UINT>(wparam);
            const MSLLHOOKSTRUCT* ms =
                reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
            // v0.1.2 — REGISTRAR o pressionar (leitor primário): cada
            // WM_LBUTTONDOWN sobre a janela do jogo vira um evento no
            // anel, com o estado do menu no instante do pressionar.
            // Acontece SEMPRE (menu aberto ou fechado, comendo ou não)
            // — é o que alimenta o diagnóstico "botao visto". Fora da
            // janela do jogo não registra (clique em outro programa é
            // ruído para o spike). Sem I/O aqui: só atomics.
            if (msg == WM_LBUTTONDOWN) {
                g_state.ll_button_down.store(true,
                                             std::memory_order_relaxed);
                if (self != nullptr && ms != nullptr &&
                    point_over_game_window(ms->pt, self->own_pid_)) {
                    record_press(ms->pt.x, ms->pt.y,
                                 self->menu_open_.load(
                                     std::memory_order_acquire));
                }
            } else if (msg == WM_LBUTTONUP) {
                g_state.ll_button_down.store(false,
                                             std::memory_order_relaxed);
            }
            // COMER (só fallback sem ViceHook, só com o menu aberto):
            // botões/rodinha sobre a janela do jogo. Um release cuja
            // press o jogo já viu PASSA (botão não fica preso).
            if (self != nullptr &&
                self->eat_enabled_.load(std::memory_order_acquire) &&
                self->menu_open_.load(std::memory_order_acquire)) {
                uint32_t bit = 0;
                bool down = false;
                if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) {
                    bit = 1u;
                    down = msg == WM_LBUTTONDOWN;
                } else if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) {
                    bit = 2u;
                    down = msg == WM_RBUTTONDOWN;
                } else if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP) {
                    bit = 4u;
                    down = msg == WM_MBUTTONDOWN;
                }
                const bool wheel = msg == WM_MOUSEWHEEL;
                if (bit != 0u || wheel) {
                    if (ms != nullptr &&
                        point_over_game_window(ms->pt, self->own_pid_)) {
                        if (!(!down && (self->game_saw_.load(
                                            std::memory_order_relaxed) &
                                        bit) != 0u)) {
                            g_state.ll_eaten.fetch_add(1,
                                                       std::memory_order_relaxed);
                            return 1;  // comido: o jogo nunca vê
                        }
                    }
                    if (bit != 0u) {
                        uint32_t saw = self->game_saw_.load(
                            std::memory_order_relaxed);
                        if (down)
                            saw |= bit;
                        else
                            saw &= ~bit;
                        self->game_saw_.store(saw,
                                              std::memory_order_relaxed);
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
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&MouseHook::hook_proc),
                                &mod)) {
            pump_ready_.store(true, std::memory_order_release);
            return;
        }
        const HHOOK hook =
            SetWindowsHookExW(WH_MOUSE_LL, &MouseHook::hook_proc, mod, 0);
        hook_.store(hook, std::memory_order_release);
        installed_.store(hook != nullptr, std::memory_order_release);
        pump_ready_.store(true, std::memory_order_release);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const HHOOK leftover = hook_.exchange(nullptr, std::memory_order_acq_rel);
        if (leftover != nullptr) UnhookWindowsHookEx(leftover);
        installed_.store(false, std::memory_order_release);
        s_instance = nullptr;
    }

    static inline MouseHook* s_instance = nullptr;

    std::atomic<bool> menu_open_{false};
    std::atomic<bool> eat_enabled_{false};  // v0.1.2: comer só sem ViceHook
    std::atomic<bool> installed_{false};
    std::atomic<bool> pump_ready_{false};
    std::atomic<uint32_t> game_saw_{0};
    DWORD own_pid_ = 0;
    std::atomic<HHOOK> hook_{nullptr};
    std::atomic<DWORD> pump_thread_id_{0};
    std::thread pump_thread_;
};

MouseHook g_mouse_hook;

// --- Gancho WH_GETMESSAGE (trava da CÂMERA — 2a camada, v0.1.2, MANTIDA na v0.1.3) -----------------------
// O olhar do jogo é movido pelos deltas de raw input que o jogo lê —
// nem o blockGameInput (só cliques/rodinha; os pacotes crus passam) nem
// a trava de cursor do runner (F6, REFUTADA em jogo na v0.1.1 e
// REMOVIDA) seguram isso. Este gancho, instalado na thread da janela
// do jogo ao abrir o menu e desinstalado ao fechar, come as mensagens
// WM_INPUT DE MOUSE antes da WndProc do jogo ver: a mensagem vira
// WM_NULL (técnica padrão — a aplicação despacha WM_NULL, inofensivo)
// e os contadores provam o que foi comido (wm_input_seen/eaten e o
// |dx|+|dy| acumulado). SÓ com o menu aberto; SÓ WM_INPUT de mouse
// (teclado e HID passam — o teclado já é bloqueado pelo blockGameInput);
// SÓ na janela do jogo (msg->hwnd == alvo capturado ao abrir).
// O proc NÃO FAZ I/O e não trava nada: só atomics + GetRawInputData
// (leitura do pacote, não consome nada — o jogo é que deixaria de ler).
// Fail-open: se a instalação falhar, o log avisa e o menu segue sem a
// trava (a câmera pode mexer, o clique continua funcionando).
// LIMITE HONESTO: se o jogo drenar o raw input por GetRawInputBuffer
// em vez de consumir WM_INPUT, comer a mensagem não para nada — o log
// prova isso (wm_in=0/0 com a câmera mexendo). É por isso que a v0.1.3
// registra o raw input (RawMouseCapture, abaixo) e o MsgHook fica como
// segunda camada (a bomba da janela, para onde o olhar cai quando a
// thread dedicada para). O jogo também pode ler o olhar pelo GameInput
// (o Kerosene importa GameInputCreate) — o vodka.exe NÃO importa
// gameinput.dll, então esse caminho está descartado no runner.
class MsgHook {
  public:
    MsgHook() = default;
    MsgHook(const MsgHook&) = delete;
    MsgHook& operator=(const MsgHook&) = delete;

    // v0.2.1: o passo que falhou (0 = GetModuleHandleExW, 1 =
    // SetWindowsHookExW) + o erro colhido IMEDIATAMENTE após a chamada.
    // Antes, open_menu() lia GetLastError() depois do retorno — o
    // valor podia não ser o da chamada que falhou. O teste v0.2.0
    // falhou com 1158 (ERROR_NO_MORE_USER_HANDLES — quota de objetos
    // USER do processo esgotada) a partir da 6ª abertura (sessão 1)
    // / 4ª (sessão 2), e nunca se recuperou. O nosso código cria no
    // máximo 1 gancho por ciclo, então 6 ciclos não esgotam uma quota
    // de 10.000 sozinhos: o processo já está perto da quota por outros
    // motivos (jogo/Kerosene/VISE) e o nosso SetWindowsHookEx é o
    // canário que bate nela primeiro. O contador de objetos USER vai
    // no status de 10 s (user=) para mostrar a tendência no teste.
    struct InstallError {
        int step = -1;  // -1 = sem falha (ou nem tentado)
        DWORD err = 0;
    };

    bool install(HWND target, DWORD thread_id, InstallError* out_err)
    {
        if (installed_) return true;
        HMODULE mod = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&MsgHook::hook_proc),
                                &mod)) {
            if (out_err) {
                out_err->step = 0;
                out_err->err = GetLastError();
            }
            return false;
        }
        const HHOOK hook =
            SetWindowsHookExW(WH_GETMESSAGE, &MsgHook::hook_proc, mod,
                              thread_id);
        if (hook == nullptr) {
            if (out_err) {
                out_err->step = 1;
                out_err->err = GetLastError();
            }
            return false;
        }
        hook_ = hook;
        target_.store(target, std::memory_order_release);
        installed_ = true;
        return true;
    }

    // v0.2.1: o retorno do UnhookWindowsHookEx NÃO era checado — se
    // falhasse, o gancho ficava instalado mas o handle era perdido
    // (vazamento de objeto USER, que é justamente a quota do 1158).
    // Retorna false se o desinstalar falhou; nesse caso o handle é
    // MANTIDO para tentar de novo no próximo fechamento — exceto
    // ERROR_INVALID_HOOK_HANDLE (o gancho já foi removido pelo
    // sistema: trata como removido).
    bool uninstall()
    {
        if (hook_ == nullptr) {
            target_.store(nullptr, std::memory_order_release);
            installed_ = false;
            return true;
        }
        if (!UnhookWindowsHookEx(hook_)) {
            const DWORD err = GetLastError();
            if (err == ERROR_INVALID_HOOK_HANDLE) {
                hook_ = nullptr;
                target_.store(nullptr, std::memory_order_release);
                installed_ = false;
                return true;
            }
            uninstall_err_ = err;
            return false;
        }
        hook_ = nullptr;
        target_.store(nullptr, std::memory_order_release);
        installed_ = false;
        return true;
    }

    DWORD last_uninstall_err() const { return uninstall_err_; }

    bool installed() const { return installed_; }

  private:
    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam)
    {
        if (code >= 0 && lparam != 0) {
            const MSG* msg = reinterpret_cast<const MSG*>(lparam);
            if (msg->message == WM_INPUT &&
                g_state.menu_open.load(std::memory_order_acquire)) {
                const HWND target =
                    target_.load(std::memory_order_acquire);
                if (target != nullptr && msg->hwnd == target) {
                    // Só o mouse interessa: lê o pacote (buffer de
                    // pilha — pacote de mouse tem ~40 bytes) e confere
                    // o tipo. Teclado/HID ou falha de leitura: passa.
                    BYTE buf[256];
                    UINT size = sizeof buf;
                    const UINT got = GetRawInputData(
                        reinterpret_cast<HRAWINPUT>(msg->lParam), RID_INPUT,
                        buf, &size, sizeof(RAWINPUTHEADER));
                    if (got != static_cast<UINT>(-1) && got != 0) {
                        const RAWINPUT* ri =
                            reinterpret_cast<const RAWINPUT*>(buf);
                        if (ri->header.dwType == RIM_TYPEMOUSE) {
                            g_state.wm_input_seen.fetch_add(
                                1, std::memory_order_relaxed);
                            g_state.wm_input_eaten.fetch_add(
                                1, std::memory_order_relaxed);
                            const LONG dx = ri->data.mouse.lLastX;
                            const LONG dy = ri->data.mouse.lLastY;
                            const uint64_t adx =
                                dx >= 0
                                    ? static_cast<uint64_t>(dx)
                                    : static_cast<uint64_t>(-(dx + 1)) + 1u;
                            const uint64_t ady =
                                dy >= 0
                                    ? static_cast<uint64_t>(dy)
                                    : static_cast<uint64_t>(-(dy + 1)) + 1u;
                            g_state.wm_input_dx.fetch_add(
                                adx + ady, std::memory_order_relaxed);
                            // Come: a WndProc do jogo nunca vê este
                            // WM_INPUT — o olhar não recebe o delta.
                            const_cast<MSG*>(msg)->message = WM_NULL;
                        }
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wparam, lparam);
    }

    static inline std::atomic<HWND> target_{nullptr};

    HHOOK hook_ = nullptr;
    bool installed_ = false;
    DWORD uninstall_err_ = 0;  // v0.2.1: último erro do desinstalar
};

MsgHook g_msg_hook;

// v0.2.1: quantos objetos USER o processo está usando (GetGuiResources,
// GR_USEROBJECTS). Vai no status de 10 s (user=) e no AVISO do
// WH_GETMESSAGE — é o número que diz se a quota do 1158 está perto.
inline DWORD user_object_count() noexcept
{
    return GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
}

// --- Janela só-de-mensagens + registro de raw input (trava da CÂMERA) ----
// v0.2.0 — CORREÇÃO do teste da v0.1.3 (log
// MuseSound3DMenu-89cef775.log, sessão 23:08:47, modo 1):
// RegisterRawInputDevices com RIDEV_INPUTSINK + hwndTarget=NULL falha
// com GetLastError=87 (ERROR_INVALID_PARAMETER) em TODAS as aberturas
// — a API EXIGE um hwnd válido com INPUTSINK. O mecanismo do binário
// NÃO foi refutado (o registro nem chegou a acontecer); o bug é o
// parâmetro. O conserto: uma JANELA SÓ-DE-MENSAGENS (HWND_MESSAGE,
// invisível, sem visibilidade) criada a cada abertura do menu
// (v0.2.1 — antes, no init); o registro
// usa esse hwnd como alvo — é esse registro que, pelo mecanismo do
// binário ("another component took the raw mouse input"), deve pausar
// a thread dedicada do runner. Ao fechar o menu, RIDEV_REMOVE com o
// mesmo hwnd; no shutdown, a janela é destruída. Os deltas que chegam
// na janela são drenados no tick (descartados — o cursor de software
// continua por GetCursorPos, e o MsgHook já conta o fluxo em wm_in).
// v0.2.1 — CICLO POR ABERTURA (mudança do teste v0.2.0): a janela
// era criada no init e vivia a sessão inteira — mas o binário diz que
// a thread retoma "after temporary window closed": o gatilho de
// retomada é FECHAR a janela-alvo, não o RIDEV_REMOVE. Com a janela
// viva para sempre, a thread nunca recebia o sinal — e o teste
// mostrou a câmera presa depois de abrir/fechar o menu. Agora a
// janela nasce no open_menu() e morre no close_menu() (DEPOIS do
// RIDEV_REMOVE — o REMOVE vem primeiro, a destruição é o segundo
// gatilho). Efeito colateral bom: a janela agora nasce na thread do
// tick (a mesma que drena os WM_INPUT), então o drain_raw_input
// passa a funcionar de fato (antes a janela era do init, outra
// thread, e o PeekMessageW do tick não via nada).
// Fail-open: se o registro falhar, o log avisa (AVISO + GetLastError)
// e o menu segue sem a trava dedicada — o MsgHook continua como
// segunda camada (cobre o caso LARP_MOUSE_RAW_THREAD=0, em que o
// olhar já nasce na bomba da janela). Sem detour, sem tocar no
// registro do runner (RIDEV_REMOVE só remove o registro de quem chama).
LRESULT CALLBACK raw_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam,
                              LPARAM lparam)
{
    if (msg == WM_INPUT) {
        // Dreno e descarta: o spike não precisa dos deltas.
        BYTE buf[256];
        UINT size = sizeof buf;
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, buf,
                        &size, sizeof(RAWINPUTHEADER));
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

HWND g_raw_hwnd = nullptr;    // janela só-de-mensagens (alvo do INPUTSINK)
HMODULE g_raw_mod = nullptr;  // módulo da classe da janela (p/ destruir)

bool create_raw_window()
{
    if (g_raw_hwnd != nullptr) return true;
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&raw_wnd_proc),
                            &mod)) {
        return false;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = raw_wnd_proc;
    wc.hInstance = mod;
    wc.lpszClassName = L"MS3DRawSink";
    if (!RegisterClassExW(&wc) &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    g_raw_hwnd = CreateWindowExW(0, L"MS3DRawSink", L"", 0, 0, 0, 0, 0,
                                 HWND_MESSAGE, nullptr, mod, nullptr);
    if (g_raw_hwnd == nullptr) return false;
    g_raw_mod = mod;
    return true;
}

bool destroy_raw_window()
{
    if (g_raw_hwnd == nullptr) return true;
    const HWND hwnd = g_raw_hwnd;
    g_raw_hwnd = nullptr;
    if (!DestroyWindow(hwnd)) {
        const DWORD err = GetLastError();
        g_raw_hwnd = hwnd;  // v0.2.1: não morreu — guarda p/ tentar de novo
        char buf[160];
        std::snprintf(buf, sizeof buf,
                      "menu: camera: AVISO destruir janela de raw input "
                      "FALHOU (GetLastError=%lu)",
                      static_cast<unsigned long>(err));
        log_line(buf);
        return false;
    }
    UnregisterClassW(L"MS3DRawSink", g_raw_mod);
    g_raw_mod = nullptr;
    return true;
}

// Drena os WM_INPUT que chegam na janela (descarta os deltas).
// Chamado no tick, com a captura ativa — no máximo 32 por tick para
// nunca travar o tick se o mouse estiver se mexendo sem parar.
void drain_raw_input()
{
    if (g_raw_hwnd == nullptr) return;
    MSG msg{};
    for (int i = 0; i < 32; ++i) {
        if (!PeekMessageW(&msg, g_raw_hwnd, WM_INPUT, WM_INPUT,
                          PM_REMOVE))
            break;
        DispatchMessageW(&msg);
    }
}

class RawMouseCapture {
  public:
    RawMouseCapture() = default;
    RawMouseCapture(const RawMouseCapture&) = delete;
    RawMouseCapture& operator=(const RawMouseCapture&) = delete;

    // Registra o mouse (INPUTSINK, com a janela só-de-mensagens como
    // alvo). Idempotente: se já ativo, retorna true sem registrar de
    // novo. hwnd NULL é rejeitado com 87 (ERROR_INVALID_PARAMETER) —
    // é o bug da v0.1.3: a API exige hwnd válido com INPUTSINK.
    // Em falha, err recebe o GetLastError() e o chamador loga o AVISO.
    bool acquire(DWORD& err, HWND target)
    {
        if (active_) return true;
        if (target == nullptr) {
            err = ERROR_INVALID_PARAMETER;
            g_state.raw_capture_fail.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        RAWINPUTDEVICE rid{};
        rid.usUsagePage = 0x01;  // Generic Desktop Controls
        rid.usUsage = 0x02;      // Mouse
        rid.dwFlags = RIDEV_INPUTSINK;
        rid.hwndTarget = target;
        if (RegisterRawInputDevices(&rid, 1, sizeof rid)) {
            active_ = true;
            target_ = target;
            g_state.raw_capture_ok.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        err = GetLastError();
        g_state.raw_capture_fail.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    // Desregistra (RIDEV_REMOVE, mesmo hwnd do registro). Idempotente.
    // v0.2.1: o retorno NÃO era checado — a linha "DESREGISTRADO"
    // podia mentir. O teste v0.2.0 mostra REGISTRADO/DESREGISTRADO
    // pareados todo ciclo mas a câmera presa: se o REMOVE falha, o
    // registro continua e a thread do runner NÃO retoma. Em falha,
    // loga AVISO com o GetLastError e MANTÉM active_ (o registro
    // continua lá — o próximo fechamento tenta de novo; a destruição
    // da janela no close_menu() também o remove). Em sucesso, registra
    // a contagem de GetRegisteredRawInputDevices (prova de que o nosso
    // registro sumiu: a contagem cai 1 — o do runner continua).
    // Retorna true se desregistrou (ou já estava inativo).
    bool release()
    {
        if (!active_) return true;
        RAWINPUTDEVICE rid{};
        rid.usUsagePage = 0x01;
        rid.usUsage = 0x02;
        rid.dwFlags = RIDEV_REMOVE;
        rid.hwndTarget = target_;
        if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) {
            const DWORD err = GetLastError();
            g_state.raw_remove_fail.fetch_add(1, std::memory_order_relaxed);
            char buf[192];
            std::snprintf(buf, sizeof buf,
                          "menu: camera: AVISO RIDEV_REMOVE FALHOU "
                          "(GetLastError=%lu) — registro continua ativo",
                          static_cast<unsigned long>(err));
            log_line(buf);
            return false;
        }
        active_ = false;
        target_ = nullptr;
        UINT count = 0;
        GetRegisteredRawInputDevices(nullptr, &count,
                                     sizeof(RAWINPUTDEVICE));
        char buf[160];
        std::snprintf(buf, sizeof buf,
                      "menu: camera: raw input DESREGISTRADO (RIDEV_REMOVE "
                      "— registros restantes no processo: %u)",
                      count);
        log_line(buf);
        return true;
    }

    // A janela-alvo foi destruída: o sistema remove o registro junto
    // (a janela não existe mais) — limpa o estado sem chamar REMOVE,
    // para o próximo ciclo registrar de novo. Só chamar depois de
    // destroy_raw_window() ter destruído a janela de fato.
    void on_target_destroyed() noexcept
    {
        active_ = false;
        target_ = nullptr;
    }

    bool active() const { return active_; }

  private:
    bool active_ = false;
    HWND target_ = nullptr;
};

RawMouseCapture g_raw_capture;

// --- Config (.ini ao lado da .asi) ------------------------------------------
// cursor_mode: 0 = ShowCursor absoluto; 1 = cursor de software
// (PADRÃO — o modo 0 provou não aparecer em jogo, v0.1.0); 2 = ambos.
int read_cursor_mode(const std::wstring& dll_dir)
{
    std::wstring ini = dll_dir;
    if (!ini.empty() && ini.back() != L'\\') ini += L'\\';
    ini += L"MuseSound3DMenu.ini";
    const int v = static_cast<int>(
        GetPrivateProfileIntW(L"spike", L"cursor_mode", 1, ini.c_str()));
    if (v < 0 || v > 2) return 0;
    return v;
}

// --- Desenho (callback do HUD) ----------------------------------------------
// Roda no render thread do overlay, a cada frame, mesmo com a janela do
// VISE fechada. NUNCA loga, NUNCA trava lock, NUNCA chama natives do
// jogo — só lê atomics e desenha. Se menu fechado, não desenha nada
// (estado fechado visualmente limpo).
void VISE_CALL on_hud(void* /*user*/, const vise_draw_api_v1* draw)
{
    if (draw == nullptr || draw->draw_rect == nullptr) return;
    g_state.viewport_w.store(draw->viewport_width,
                             std::memory_order_relaxed);
    g_state.viewport_h.store(draw->viewport_height,
                             std::memory_order_relaxed);
    if (!g_state.menu_open.load(std::memory_order_relaxed)) return;

    const auto rect = [&](float x, float y, float w, float h, Rgba c,
                          float rounding) {
        draw->draw_rect(draw->ctx, x, y, w, h, c.r, c.g, c.b, c.a, rounding);
    };
    const auto text_px = [&](float x, float y, const char* s, float size,
                             int32_t weight, Rgba c, int32_t align) {
        if (draw->draw_text_px == nullptr) return;
        const vise_str_view_t v{s, std::strlen(s)};
        draw->draw_text_px(draw->ctx, x, y, v, size, weight, c.r, c.g, c.b,
                           c.a, align);
    };

    // Janela (a janela É o painel — não há cabeçalho/rodapé fixo
    // separado no draw nativo: são fileiras desenhadas dentro dela).
    // A borda é desenhada por último (depois das faixas), para ficar
    // por cima dos preenchimentos.
    rect(kWinX, kWinY, kWinW, kWinH, kColWinBg, 8.0f);

    // Estado lido (só atomics + duplos buffers — sem lock, sem log).
    const int fonte = g_state.fonte.load(std::memory_order_relaxed);
    const bool sounding = g_state.sounding.load(std::memory_order_relaxed);
    const bool pan = g_state.pan_invert.load(std::memory_order_relaxed);
    const int volume = g_state.volume.load(std::memory_order_relaxed);
    const bool audio_ok = g_state.audio_seen.load(std::memory_order_relaxed);
    const int hov = g_state.hover_action.load(std::memory_order_relaxed);
    const int tidx = g_state.track_idx.load(std::memory_order_relaxed);
    const int nidx = g_state.notice_idx.load(std::memory_order_relaxed);
    const int tab = g_state.tab.load(std::memory_order_relaxed);

    // Rótulo centralizado num botão (mede o texto — o align CENTER do
    // draw não documenta se x é centro ou borda, então não confio).
    const auto btn_label = [&](float x, float y, float w, float h,
                               const char* label, float size) {
        if (draw->measure_text_px != nullptr) {
            const vise_str_view_t lbl{label,
                                      static_cast<size_t>(std::strlen(label))};
            float tw = 0.0f, th = 0.0f;
            draw->measure_text_px(draw->ctx, lbl, size,
                                  VISE_TEXT_WEIGHT_BOLD, &tw, &th);
            text_px(x + (w - tw) * 0.5f, y + (h - th) * 0.5f, label, size,
                    VISE_TEXT_WEIGHT_BOLD, kColText, VISE_TEXT_ALIGN_LEFT);
        } else {
            text_px(x + 8.0f, y + (h - size) * 0.5f, label, size,
                    VISE_TEXT_WEIGHT_BOLD, kColText, VISE_TEXT_ALIGN_LEFT);
        }
    };
    // Texto alinhado à direita (rodapé) — mede quando dá, senão x fixo.
    const auto text_right = [&](float right_x, float y, const char* s,
                                float size, Rgba c) {
        if (draw->measure_text_px != nullptr) {
            const vise_str_view_t v{s, std::strlen(s)};
            float tw = 0.0f, th = 0.0f;
            draw->measure_text_px(draw->ctx, v, size,
                                  VISE_TEXT_WEIGHT_REGULAR, &tw, &th);
            text_px(right_x - tw, y, s, size, VISE_TEXT_WEIGHT_REGULAR, c,
                    VISE_TEXT_ALIGN_LEFT);
        } else {
            text_px(right_x - 110.0f, y, s, size, VISE_TEXT_WEIGHT_REGULAR,
                    c, VISE_TEXT_ALIGN_LEFT);
        }
    };
    // Botão em pílula (rounding = metade da altura — o mais perto de
    // um botão redondo que o draw_rect permite). Cores explícitas:
    // normal, azul (ação principal/ativo) ou vermelho/verde (inverter).
    const auto button = [&](float x, float y, float w, float h,
                            const char* label, float size, UiAction a,
                            Rgba base, Rgba hov_c) {
        const bool is_hov = hov == static_cast<int>(a);
        rect(x, y, w, h, is_hov ? hov_c : base, h * 0.5f);
        btn_label(x, y, w, h, label, size);
    };
    // Aba: azul quando ativa, transparente (cor da faixa) quando não.
    const auto button_tab = [&](float x, float y, float w, float h,
                                const char* label, UiAction a, bool active) {
        const bool is_hov = hov == static_cast<int>(a);
        const Rgba bc = active ? (is_hov ? kColAccentHi : kColAccent)
                               : (is_hov ? kColPanel3 : kColTabsBg);
        rect(x, y, w, h, bc, 8.0f);
        btn_label(x, y, w, h, label, 15.0f);
    };

    char buf[256];
    // --- Cabeçalho: logo azul + título + modo BLUETOOTH/PENDRIVE. ---
    rect(kWinX, kWinY, kWinW, kHeadH, kColHeadBg, 8.0f);
    rect(kWinX, kWinY + kHeadH - 1.0f, kWinW, 1.0f, kColLineSoft, 0.0f);
    rect(kLogoX, kLogoY, kLogoS, kLogoS, kColAccent, 10.0f);
    btn_label(kLogoX, kLogoY, kLogoS, kLogoS, "M", 20.0f);
    text_px(kTitleX, kTitleY, "MuseSound3D", 22.0f, VISE_TEXT_WEIGHT_BOLD,
            kColText, VISE_TEXT_ALIGN_LEFT);
    text_px(kTitleX, kSubY, "SOM NA CAIXA", 11.0f, VISE_TEXT_WEIGHT_BOLD,
            kColMuted, VISE_TEXT_ALIGN_LEFT);
    rect(kModeX, kModeY, kModeW, kModeH, kColTabsBg, 10.0f);
    button(kModeBtX, kModeBtY, kModeBtW, kModeBtH, "BLUETOOTH", 15.0f,
           UiAction::kSrcSpotify, fonte == 0 ? kColAccent : kColTabsBg,
           fonte == 0 ? kColAccentHi : kColPanel3);
    button(kModePdX, kModeBtY, kModePdW, kModeBtH, "PENDRIVE", 15.0f,
           UiAction::kSrcPasta, fonte == 1 ? kColAccent : kColTabsBg,
           fonte == 1 ? kColAccentHi : kColPanel3);
    // --- Abas: Tocando / Seções / Luzes LED (estado local). ---
    rect(kWinX, kWinY + kHeadH, kWinW, kTabsH, kColTabsBg, 0.0f);
    rect(kWinX, kWinY + kHeadH + kTabsH - 1.0f, kWinW, 1.0f, kColLineSoft,
         0.0f);
    button_tab(kTabTocX, kTabY, kTabTocW, kTabH, "Tocando",
               UiAction::kTabTocando, tab == 0);
    button_tab(kTabSecX, kTabY, kTabSecW, kTabH, "Secoes",
               UiAction::kTabSecoes, tab == 1);
    button_tab(kTabLedX, kTabY, kTabLedW, kTabH, "Luzes LED",
               UiAction::kTabLed, tab == 2);

    if (tab != 0) {
        // Placeholder das fatias 2 e 3 — o conteúdo vem nas próximas
        // versões; a aba já existe para o desenho ficar completo.
        const char* name = tab == 1 ? "Secoes" : "Luzes LED";
        text_px(kPadX, 200.0f, name, 24.0f, VISE_TEXT_WEIGHT_BOLD, kColText,
                VISE_TEXT_ALIGN_LEFT);
        text_px(kPadX, 240.0f, "Em breve", 16.0f, VISE_TEXT_WEIGHT_REGULAR,
                kColMuted, VISE_TEXT_ALIGN_LEFT);
        text_px(kPadX, 268.0f, "Esta secao chega na proxima versao do menu.",
                14.0f, VISE_TEXT_WEIGHT_REGULAR, kColMuted,
                VISE_TEXT_ALIGN_LEFT);
    } else {
        // --- TOCANDO: título grande + "Fonte:" + transporte + álbuns
        // + inverter + barra do player. ---
        text_px(kPadX, kKickY, "TOCANDO AGORA", 12.0f,
                VISE_TEXT_WEIGHT_BOLD, kColMuted, VISE_TEXT_ALIGN_LEFT);
        text_px(kPadX, kBigTitleY, fonte == 0 ? "Bluetooth" : "Pendrive",
                30.0f, VISE_TEXT_WEIGHT_BOLD, kColText, VISE_TEXT_ALIGN_LEFT);
        std::snprintf(buf, sizeof buf, "Fonte: %s  —  %s",
                      fonte == 0 ? "Spotify" : "Pendrive",
                      sounding ? "Tocando" : "Pausado");
        text_px(kPadX, kMetaY, buf, 15.0f, VISE_TEXT_WEIGHT_REGULAR,
                kColText, VISE_TEXT_ALIGN_LEFT);
        // Transporte: 5 pílulas (Atualizar | faixa anterior |
        // Tocar/Pausar | Parar | próxima faixa). Rótulos em texto: o
        // draw não tem os glifos ▶ ⏮ ↻ ■ nem botão redondo (ver o
        // ESTUDO.md §6 — o preview também não reproduz o slider azul
        // com bolinha branca nem o título itálico).
        button(kTrRefreshX, kTrY, kTrRefreshW, kTrH, "Atualizar", 15.0f,
               UiAction::kRefresh, kColBtn, kColBtnHover);
        button(kTrPrevX, kTrY, kTrPrevW, kTrH, "|<<", 18.0f, UiAction::kPrev,
               kColBtn, kColBtnHover);
        button(kTrPlayX, kTrY, kTrPlayW, kTrH, sounding ? "||" : ">",
               20.0f, UiAction::kPlayPause, kColAccent, kColAccentHi);
        button(kTrStopX, kTrY, kTrStopW, kTrH, "Parar", 15.0f, UiAction::kStop,
               kColBtn, kColBtnHover);
        button(kTrNextX, kTrY, kTrNextW, kTrH, ">>|", 18.0f, UiAction::kNext,
               kColBtn, kColBtnHover);
        // Álbuns (só MP3 — o calço recusa no Spotify e avisa).
        button(kAlbX1, kAlbY, kAlbW, kAlbH, "<< Album anterior", 15.0f,
               UiAction::kAlbumPrev, kColBtn, kColBtnHover);
        button(kAlbX2, kAlbY, kAlbW, kAlbH, "Proximo album >>", 15.0f,
               UiAction::kAlbumNext, kColBtn, kColBtnHover);
        // Inverter lados (som): vermelho desligado, verde ligado.
        button(kInvX, kInvY, kInvW, kInvH,
               pan ? "Inverter lados: ON" : "Inverter lados: OFF", 15.0f,
               UiAction::kPanInvert, pan ? kColBtnOn : kColBtnOff,
               pan ? kColBtnOnHover : kColBtnOffHover);
        // Barra do player: capa + faixa + volume -/barra/+/% (sem
        // artista nem capa de verdade — não há fonte de dados).
        rect(kPadX, kPbY, kContentW, kPbH, kColPanel2, 10.0f);
        rect(kCoverX, kCoverY, kCoverS, kCoverS, kColAccent, 8.0f);
        btn_label(kCoverX, kCoverY, kCoverS, kCoverS, "M", 20.0f);
        // Faixa atual (do ms3d:status; vazio até o primeiro chegar) —
        // truncada para caber entre a capa e o volume.
        char track_short[40];
        std::snprintf(track_short, sizeof track_short, "%s",
                      g_state.track_text[tidx]);
        if (std::strlen(track_short) > 30) {
            track_short[27] = '.';
            track_short[28] = '.';
            track_short[29] = '.';
            track_short[30] = '\0';
        }
        text_px(kTrackX, kTrackY, track_short, 15.0f,
                VISE_TEXT_WEIGHT_REGULAR, kColText, VISE_TEXT_ALIGN_LEFT);
        // Volume: - [barra] + (passos de 10, 0–150%).
        button(kVolMinusX, kVolMinusY, kVolMinusW, kVolMinusH, "-", 20.0f,
               UiAction::kVolMinus, kColBtn, kColBtnHover);
        button(kVolPlusX, kVolMinusY, kVolPlusW, kVolMinusH, "+", 20.0f,
               UiAction::kVolPlus, kColBtn, kColBtnHover);
        rect(kVolBarX, kVolBarY, kVolBarW, kVolBarH, kColBtn, 4.0f);
        rect(kVolBarX, kVolBarY,
             kVolBarW * (volume < 0 ? 0.0f : (volume > 150 ? 1.0f
                                                          : volume / 150.0f)),
             kVolBarH, kColAccent, 4.0f);
        std::snprintf(buf, sizeof buf, "%d%%", volume);
        text_px(kVolPctX, kVolPctY, buf, 14.0f, VISE_TEXT_WEIGHT_REGULAR,
                kColText, VISE_TEXT_ALIGN_LEFT);
    }

    // --- Rodapé: última ação (ms3d:notice) + diagnóstico + F4. ---
    rect(kPadX, kFootDivY, kContentW, 1.0f, kColLineSoft, 0.0f);
    char last_short[48];
    std::snprintf(last_short, sizeof last_short, "%s",
                  g_state.last_notice[nidx][0] != '\0'
                      ? g_state.last_notice[nidx]
                      : (audio_ok ? "menu aberto"
                                  : "sem resposta do mod de som"));
    if (std::strlen(last_short) > 44) {
        last_short[41] = '.';
        last_short[42] = '.';
        last_short[43] = '.';
        last_short[44] = '\0';
    }
    std::snprintf(buf, sizeof buf, "Ultima acao: %s", last_short);
    text_px(kPadX, kFoot1Y, buf, 13.0f, VISE_TEXT_WEIGHT_REGULAR, kColMuted,
            VISE_TEXT_ALIGN_LEFT);
    std::snprintf(buf, sizeof buf, "F4 fecha  —  v%s", kVersion);
    text_right(kPadX + kContentW, kFoot1Y, buf, 13.0f, kColMuted);
    std::snprintf(buf, sizeof buf,
                  "Som: %s  —  ViceHook: %s  —  raw: %s  —  cliques: %llu "
                  "(fora: %llu)  —  ui_cmd: %llu",
                  audio_ok ? "ok" : "ausente (verifique o MuseSound3DBox.asi)",
                  g_state.vicehook_present.load(std::memory_order_relaxed)
                      ? "sim"
                      : "nao",
                  g_state.raw_capture_active.load(std::memory_order_relaxed)
                      ? "ativo"
                      : "off",
                  static_cast<unsigned long long>(
                      g_state.clicks.load(std::memory_order_relaxed)),
                  static_cast<unsigned long long>(
                      g_state.clicks_missed.load(std::memory_order_relaxed)),
                  static_cast<unsigned long long>(
                      g_state.ev_tx.load(std::memory_order_relaxed)));
    text_px(kPadX, kFoot2Y, buf, 13.0f, VISE_TEXT_WEIGHT_REGULAR, kColMuted,
            VISE_TEXT_ALIGN_LEFT);
    // Borda por último (por cima das faixas).
    if (draw->draw_rect_outline != nullptr)
        draw->draw_rect_outline(draw->ctx, kWinX, kWinY, kWinW, kWinH,
                                kColBorder.r, kColBorder.g, kColBorder.b,
                                kColBorder.a, 8.0f, 1.5f);

    // Cursor de software (modo 1 ou 2): setinha desenhada na posição do
    // mouse. É o "equivalente" do ShowCursor se o cursor do SO não
    // aparecer (o jogo pode ter zerado o handle dele).
    const int mode = g_state.cursor_mode.load(std::memory_order_relaxed);
    if ((mode == 1 || mode == 2) && draw->draw_line != nullptr) {
        const float mx = g_state.mouse_x.load(std::memory_order_relaxed);
        const float my = g_state.mouse_y.load(std::memory_order_relaxed);
        // Contorno escuro (+1,+1) e seta branca por cima.
        const float px[7] = {0.0f, 0.0f, 4.5f, 7.0f, 9.5f, 6.0f, 11.0f};
        const float py[7] = {0.0f, 16.0f, 12.0f, 18.5f, 17.0f, 11.5f, 11.0f};
        for (int pass = 0; pass < 2; ++pass) {
            const float ox = pass == 0 ? 1.0f : 0.0f;
            const float oy = pass == 0 ? 1.0f : 0.0f;
            const float r = pass == 0 ? 0.0f : 1.0f;
            const float g = pass == 0 ? 0.0f : 1.0f;
            const float b = pass == 0 ? 0.0f : 1.0f;
            for (int i = 0; i < 7; ++i) {
                const int j = (i + 1) % 7;
                draw->draw_line(draw->ctx, mx + px[i] + ox, my + py[i] + oy,
                                mx + px[j] + ox, my + py[j] + oy, r, g, b,
                                1.0f, 1.5f);
            }
        }
    }
}

// --- Abertura / fechamento ---------------------------------------------------
void open_menu()
{
    g_state.menu_open.store(true, std::memory_order_relaxed);
    g_state.tab.store(0, std::memory_order_relaxed);  // v0.2.1: sempre abre em Tocando
    g_mouse_hook.set_menu_open(true);
    if (g_state.vicehook_present.load(std::memory_order_relaxed)) {
        block_rearm();
        log_line("menu: menu ABERTO (F4) — bloqueio ViceHook armado "
                 "(teclado+mouse)");
    } else if (g_mouse_hook.installed()) {
        log_line("menu: menu ABERTO (F4) — gancho LL de mouse ativo "
                 "(ViceHook ausente; teclado SEM bloqueio)");
    } else {
        log_line("menu: menu ABERTO (F4) — SEM bloqueio (sem ViceHook e "
                 "sem gancho LL; o jogo vai receber os cliques/teclas)");
    }
    // v0.2.0: trava da CÂMERA por REGISTRO de raw input (camada
    // primária — prova no binário do runner). Registra o mouse
    // (INPUTSINK, com a JANELA SÓ-DE-MENSAGENS como alvo — a v0.1.3
    // usava hwnd NULL e falhava com 87 em todas as aberturas): a
    // thread dedicada de raw input do jogo PAUSA. v0.2.1: a janela
    // nasce AQUI, um ciclo por abertura (ver o comentário da seção
    // da janela) — a destruição dela no close_menu() é o gatilho de
    // retomada do binário. Fail-open: se falhar, AVISO no log e o
    // menu segue — o MsgHook abaixo continua como segunda camada.
    DWORD raw_err = 0;
    if (!create_raw_window()) {
        g_state.raw_capture_active.store(false, std::memory_order_relaxed);
        log_line("menu: camera: AVISO janela de raw input FALHOU — "
                 "câmera sem trava dedicada (WM_INPUT segue como 2a camada)");
    } else if (g_raw_capture.acquire(raw_err, g_raw_hwnd)) {
        g_state.raw_capture_active.store(true, std::memory_order_relaxed);
        log_line("menu: camera: janela de raw input criada (HWND_MESSAGE "
                 "— ciclo por abertura)");
        log_line("menu: camera: raw input REGISTRADO (RIDEV_INPUTSINK, "
                 "janela de mensagens — thread dedicada do runner PAUSADA)");
    } else {
        g_state.raw_capture_active.store(false, std::memory_order_relaxed);
        log_line("menu: camera: AVISO registro raw input FALHOU "
                 "(GetLastError=" +
                 std::to_string(raw_err) +
                 ") — sem trava dedicada (WM_INPUT segue como 2a camada)");
    }
    // v0.1.2, MANTIDO como segunda camada: trava da CÂMERA por WM_INPUT
    // (o F6 foi REFUTADO em jogo na v0.1.1 e removido — ver o
    // cabeçalho). Instala o gancho WH_GETMESSAGE na thread da janela
    // do jogo: as mensagens WM_INPUT de mouse são comidas antes da
    // WndProc do jogo ver — é para onde o olhar cai quando a thread
    // dedicada para (fallback da bomba da janela). Fail-open: se
    // falhar, o log avisa e o menu segue (a câmera pode mexer).
    // v0.2.1: o AVISO diz QUAL passo falhou + fg/tid/pid + objetos
    // USER (o 1158 do teste v0.2.0 é a quota de USER). O alvo é a
    // janela em primeiro plano AGORA — o F4 só dispara quando ela já
    // é do jogo (o gate fg_is_game no on_tick), então guardar a
    // janela no init não ajudaria (podia ser o launcher/console).
    const HWND fg = GetForegroundWindow();
    DWORD tid = 0;
    DWORD pid = 0;
    if (fg != nullptr) tid = GetWindowThreadProcessId(fg, &pid);
    MsgHook::InstallError herr;
    if (fg != nullptr && tid != 0 && g_msg_hook.install(fg, tid, &herr)) {
        log_line("menu: camera: WH_GETMESSAGE instalado (WM_INPUT do "
                 "mouse comido — a câmera não pode se mexer)");
    } else {
        char buf[320];
        std::snprintf(buf, sizeof buf,
                      "menu: camera: AVISO WH_GETMESSAGE falhou (passo=%s "
                      "GetLastError=%lu fg=0x%p tid=%lu pid=%lu user=%lu) — "
                      "câmera SEM trava",
                      herr.step == 0   ? "GetModuleHandleExW"
                      : herr.step == 1 ? "SetWindowsHookExW"
                                       : "sem fg/tid",
                      static_cast<unsigned long>(herr.err),
                      static_cast<void*>(fg),
                      static_cast<unsigned long>(tid),
                      static_cast<unsigned long>(pid),
                      static_cast<unsigned long>(user_object_count()));
        log_line(buf);
    }
    cursor_show();
    log_line("menu: menu ABERTO — viewport " +
             std::to_string(static_cast<int>(
                 g_state.viewport_w.load(std::memory_order_relaxed))) +
             "x" +
             std::to_string(static_cast<int>(
                 g_state.viewport_h.load(std::memory_order_relaxed))));
}

void close_menu()
{
    g_state.menu_open.store(false, std::memory_order_relaxed);
    g_mouse_hook.set_menu_open(false);
    g_state.block_armed.store(false, std::memory_order_relaxed);
    log_line("menu: menu FECHADO (F4) — bloqueio: re-arme parado "
             "(expira em <=500 ms)");
    // v0.1.3: desregistra o raw input (RIDEV_REMOVE) — a thread
    // dedicada do runner retoma e a câmera volta a se mexer normal no
    // mesmo instante. v0.2.1: o DESREGISTRADO (com a contagem de
    // registros restantes) e o AVISO de falha são logados dentro de
    // release() — o retorno passou a ser checado.
    if (g_raw_capture.active()) {
        if (g_raw_capture.release()) {
            g_state.raw_capture_active.store(false,
                                             std::memory_order_relaxed);
        }
    }
    // v0.2.1 (3c): DESTRÓI a janela do ciclo — é o gatilho de retomada
    // que o binário descreve ("after temporary window closed"). Se o
    // REMOVE falhou, a janela morre com o registro (o sistema remove
    // o registro da janela destruída) — limpa o estado para o próximo
    // ciclo registrar de novo. Se a janela NÃO morreu, raw= continua
    // como estava (verdade) e o próximo fechamento tenta de novo.
    if (g_raw_hwnd != nullptr && destroy_raw_window()) {
        g_raw_capture.on_target_destroyed();
        g_state.raw_capture_active.store(false, std::memory_order_relaxed);
        log_line("menu: camera: janela de raw input destruida "
                 "(HWND_MESSAGE — thread dedicada do runner retoma)");
    }
    // v0.1.2: desinstala o gancho WH_GETMESSAGE — o WM_INPUT volta ao
    // jogo e a câmera volta a se mexer normal no mesmo instante.
    // v0.2.1: o retorno é checado (antes era ignorado — se falhasse,
    // o gancho ficava instalado e o handle se perdia).
    if (g_msg_hook.installed()) {
        if (g_msg_hook.uninstall()) {
            log_line("menu: camera: WH_GETMESSAGE desinstalado (WM_INPUT "
                     "volta ao jogo — a câmera volta a se mexer)");
        } else {
            log_line("menu: camera: AVISO WH_GETMESSAGE NAO desinstalou "
                     "(GetLastError=" +
                     std::to_string(g_msg_hook.last_uninstall_err()) +
                     ") — gancho mantido p/ tentar de novo");
        }
    }
    cursor_hide();
}

// --- Dreno do anel de pressionares (consumidor: on_tick) -------------------
// Para cada evento: loga "botao visto" (o diagnóstico que distingue
// "ele não clicou" de "o clique não foi registrado") e, se o menu
// estava ABERTO no instante do pressionar, registra o clique —
// acerto/erro pelo hit-test nas coordenadas DO PRESSIONAR (convertidas
// para cliente; se a conversão falhar, usa a última posição conhecida,
// igual ao poll da v0.1.1). Um pressionar com o menu fechado só é
// logado, nunca vira clique (nem fantasma ao abrir: o estado do menu
// foi capturado no instante do pressionar).
void drain_press_events(HWND fg, bool fg_is_game)
{
    const uint64_t head =
        g_state.press_head.load(std::memory_order_acquire);
    uint64_t tail = g_state.press_tail.load(std::memory_order_relaxed);
    while (tail != head) {
        const PressEvent ev = g_state.press_ring[tail % kPressRingSize];
        POINT cl{ev.x, ev.y};
        float cx, cy;
        if (fg_is_game && fg != nullptr && ScreenToClient(fg, &cl)) {
            cx = static_cast<float>(cl.x);
            cy = static_cast<float>(cl.y);
        } else {
            cx = g_state.mouse_x.load(std::memory_order_relaxed);
            cy = g_state.mouse_y.load(std::memory_order_relaxed);
        }
        char buf[192];
        std::snprintf(buf, sizeof buf,
                      "menu: botao visto (menu=%s, %.0f, %.0f)",
                      ev.menu_open ? "aberto" : "fechado", cx, cy);
        log_line(buf);
        if (ev.menu_open) {
            const UiAction hit = hit_test_ui(
                cx, cy, g_state.tab.load(std::memory_order_relaxed));
            if (hit != UiAction::kNone) {
                g_state.clicks.fetch_add(1, std::memory_order_relaxed);
                dispatch_ui_action(hit, cx, cy);
            } else {
                const uint64_t n = g_state.clicks_missed.fetch_add(
                                       1, std::memory_order_relaxed) +
                                   1;
                std::snprintf(buf, sizeof buf,
                              "menu: clique (%.0f, %.0f) FORA dos botoes "
                              "(fora total %llu)",
                              cx, cy, static_cast<unsigned long long>(n));
                log_line(buf);
            }
        }
        ++tail;
    }
    g_state.press_tail.store(tail, std::memory_order_release);
}

// --- Tick (input + log) ------------------------------------------------------
// Roda no script tick thread do host (~25 Hz em jogo). Lê F4 e o mouse
// direto da nossa DLL (GetAsyncKeyState/GetCursorPos — NÃO escondidos
// pelo bloqueio, ver o cabeçalho). Re-arma o bloqueio a cada tick com o
// menu aberto. Log de status a cada 10 s.
void VISE_CALL on_tick(void* /*user*/, double dt_seconds)
{
    static bool prev_f4 = false;
    static bool prev_lb = false;
    static bool was_open = false;  // v0.1.1: prime do clique na abertura
    static std::chrono::steady_clock::time_point last_toggle{};
    static double status_acc = 0.0;

    // v0.2.0: drena os eventos da ponte (ms3d:status/notice/ui_state)
    // todo tick, menu aberto ou fechado — o estado (faixa, volume,
    // fonte) tem que estar certo quando o menu abrir.
    drain_bridge_events();

    // Janela em primeiro plano é do processo do jogo?
    const HWND fg = GetForegroundWindow();
    DWORD fg_pid = 0;
    if (fg != nullptr) GetWindowThreadProcessId(fg, &fg_pid);
    const bool fg_is_game = fg != nullptr && fg_pid == GetCurrentProcessId();

    // F4 (borda + debounce 300 ms).
    const bool f4_down =
        fg_is_game && (GetAsyncKeyState(kVkMenu) & 0x8000) != 0;
    if (f4_down && !prev_f4) {
        const auto now = std::chrono::steady_clock::now();
        if (last_toggle.time_since_epoch().count() == 0 ||
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - last_toggle)
                    .count() >= 300) {
            last_toggle = now;
            g_state.f4_count.fetch_add(1, std::memory_order_relaxed);
            if (g_state.menu_open.load(std::memory_order_relaxed))
                close_menu();
            else
                open_menu();
        } else {
            g_state.f4_debounced.fetch_add(1, std::memory_order_relaxed);
        }
    }
    prev_f4 = f4_down;

    if (g_state.menu_open.load(std::memory_order_relaxed)) {
        // Re-arme do bloqueio (só vive 500 ms sem re-arme).
        if (g_state.vicehook_present.load(std::memory_order_relaxed))
            block_rearm();

        // v0.2.0: drena os WM_INPUT da janela só-de-mensagens
        // (descarta os deltas do raw input).
        if (g_raw_capture.active()) drain_raw_input();

        // Mouse: posição (cliente) + hover + clique.
        POINT pt{};
        if (GetCursorPos(&pt)) {
            POINT cl = pt;
            if (fg_is_game && ScreenToClient(fg, &cl)) {
                g_state.mouse_x.store(static_cast<float>(cl.x),
                                      std::memory_order_relaxed);
                g_state.mouse_y.store(static_cast<float>(cl.y),
                                      std::memory_order_relaxed);
            }
            const UiAction hov = hit_test_ui(
                g_state.mouse_x.load(std::memory_order_relaxed),
                g_state.mouse_y.load(std::memory_order_relaxed),
                g_state.tab.load(std::memory_order_relaxed));
            g_state.hover_action.store(static_cast<int>(hov),
                                       std::memory_order_relaxed);
        }
        // v0.1.2: o clique vem do gancho LL (EVENTO), drenado do anel
        // — o poll (bit 0 + nível) SÓ é fallback, se o LL não instalou.
        // Com o LL ativo o poll NÃO registra nada: um mesmo aperto
        // físico só entra por um caminho (sem duplicata). Se o gancho
        // morrer no meio da sessão (installed() cai), o tick percebe
        // aqui e o poll assume no mesmo instante.
        const bool ll_active =
            g_state.ll_reader_active.load(std::memory_order_relaxed) &&
            g_mouse_hook.installed();
        if (ll_active) {
            drain_press_events(fg, fg_is_game);
            // Mantém prev_lb no nível atual: se o gancho morrer e o
            // poll assumir, nenhum aperto antigo vira clique fantasma
            // (e a leitura consome o bit 0, que não fica pendente
            // para o fallback).
            prev_lb = (GetAsyncKeyState(kVkLButton) & 0x8000) != 0;
            was_open = true;
        } else {
            // Fallback (v0.1.1): borda PRESSED (bit 0 do
            // GetAsyncKeyState) + nível (bit 15). O bit 0 é
            // "pressionado desde a última chamada" — um toque rápido
            // (<33 ms, entre dois ticks) some no poll de nível, mas o
            // bit 0 o vê (é o _PRESSED dos docs do Kerosene: "a quick
            // tap can come and go within one frame"). Sem duplicata:
            // um mesmo aperto físico só registra uma vez — a condição
            // é !prev_lb && (down || pressed), com prev_lb = down no
            // fim (ver check_menu_nativo.py).
            // Prime na primeira tick com o menu aberto: a leitura
            // consome o bit 0 (um toque com o menu FECHADO não vira
            // clique ao abrir) e prev_lb assume o nível atual (um
            // botão segurado desde o menu fechado também não vira
            // clique).
            const SHORT lb_state = GetAsyncKeyState(kVkLButton);
            const bool lb_down = (lb_state & 0x8000) != 0;
            const bool lb_pressed = (lb_state & 0x0001) != 0;
            if (!was_open) {
                prev_lb = lb_down;  // prime: só prepara, não registra
            } else if (!prev_lb && (lb_down || lb_pressed)) {
                const float mx =
                    g_state.mouse_x.load(std::memory_order_relaxed);
                const float my =
                    g_state.mouse_y.load(std::memory_order_relaxed);
                const UiAction hit = hit_test_ui(
                    mx, my, g_state.tab.load(std::memory_order_relaxed));
                if (hit != UiAction::kNone) {
                    g_state.clicks.fetch_add(1, std::memory_order_relaxed);
                    dispatch_ui_action(hit, mx, my);
                } else {
                    const uint64_t n = g_state.clicks_missed.fetch_add(
                                           1, std::memory_order_relaxed) +
                                       1;
                    char buf[160];
                    std::snprintf(buf, sizeof buf,
                                  "menu: clique (%.0f, %.0f) FORA dos botoes "
                                  "(fora total %llu)",
                                  mx, my,
                                  static_cast<unsigned long long>(n));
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

    // Status a cada 10 s.
    status_acc += dt_seconds;
    if (status_acc >= 10.0) {
        status_acc = 0.0;
        char buf[384];
        std::snprintf(
            buf, sizeof buf,
            "menu: status | menu=%s cliques=%llu fora=%llu botao_visto=%llu "
            "mouse=(%.0f,%.0f) vicehook=%s bloqueio=%s ll_comidos=%llu "
            "leitor=%s wm_in=%llu/%llu dx=%llu raw=%s user=%lu f4=%llu debounce=%llu "
            "cursor_ctr=%d ponte=%s ev_tx=%llu ev_rx=%llu fonte=%s vol=%d som=%s",
            g_state.menu_open.load(std::memory_order_relaxed) ? "aberto"
                                                              : "fechado",
            static_cast<unsigned long long>(
                g_state.clicks.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.clicks_missed.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.press_seen.load(std::memory_order_relaxed)),
            g_state.mouse_x.load(std::memory_order_relaxed),
            g_state.mouse_y.load(std::memory_order_relaxed),
            g_state.vicehook_present.load(std::memory_order_relaxed) ? "sim"
                                                                     : "nao",
            g_state.block_armed.load(std::memory_order_relaxed) ? "armado"
                                                                : "desarmado",
            static_cast<unsigned long long>(
                g_state.ll_eaten.load(std::memory_order_relaxed)),
            (g_state.ll_reader_active.load(std::memory_order_relaxed) &&
             g_mouse_hook.installed())
                ? "LL"
                : "poll",
            static_cast<unsigned long long>(
                g_state.wm_input_seen.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.wm_input_eaten.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.wm_input_dx.load(std::memory_order_relaxed)),
            g_state.raw_capture_active.load(std::memory_order_relaxed)
                ? "ativo"
                : "off",
            static_cast<unsigned long>(user_object_count()),
            static_cast<unsigned long long>(
                g_state.f4_count.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.f4_debounced.load(std::memory_order_relaxed)),
            g_state.cursor_counter.load(std::memory_order_relaxed),
            g_state.bridge_on.load(std::memory_order_relaxed) ? "on"
                                                             : "off",
            static_cast<unsigned long long>(
                g_state.ev_tx.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(
                g_state.ev_rx.load(std::memory_order_relaxed)),
            g_state.fonte.load(std::memory_order_relaxed) == 0 ? "spotify"
                                                               : "pasta",
            g_state.volume.load(std::memory_order_relaxed),
            g_state.sounding.load(std::memory_order_relaxed) ? "tocando"
                                                             : "parado");
        log_line(buf);
    }
}

// --- Entrada / saída do plugin ----------------------------------------------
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
        if (const auto st = api.check(); st != VISE_OK) return st;
        if (!info) return VISE_ERR_INVALID_ARG;
        if (g_registered) return VISE_ERR_ALREADY_REGISTERED;

        g_dll_dir = dll_directory();
        g_log.open(g_dll_dir);

        const int mode = read_cursor_mode(g_dll_dir);
        g_state.cursor_mode.store(mode, std::memory_order_relaxed);
        log_line("MuseSound3DMenu v0.2.1 inicializado (menu nativo "
                 "integrado — F4 abre/fecha; sem Insert, sem F6; clique por "
                 "evento LL; câmera por raw input + WM_INPUT; ponte "
                 "ms3d:ui_cmd -> calço .luau)");
        log_line("menu: cursor_mode=" + std::to_string(mode) +
                 " (0=ShowCursor, 1=software, 2=ambos)");

        // ViceHook (fail-open): sem ele, sem bloqueio de teclado.
        vicehook_resolve();

        // v0.1.2: gancho LL de mouse SEMPRE instalado — é o LEITOR
        // PRIMÁRIO de cliques (evento, não poll). Com ViceHook, ele só
        // observa (o blockGameInput já come os cliques); sem ViceHook,
        // ele come (fallback, como antes). Se falhar, o clique cai
        // para o poll (bit 0) e o log registra.
        g_mouse_hook.set_eat_enabled(
            !g_state.vicehook_present.load(std::memory_order_relaxed));
        if (g_mouse_hook.install()) {
            g_state.ll_reader_active.store(true, std::memory_order_relaxed);
            log_line("menu: leitor de clique: LL (evento) — gancho "
                     "instalado");
        } else {
            log_line("menu: AVISO gancho LL de mouse FALHOU — clique "
                     "cai para o poll (bit 0)");
        }

        // v0.2.1: a janela só-de-mensagens (alvo do registro de raw
        // input — sem ela o INPUTSINK falha com 87, como na v0.1.3)
        // NÃO é mais criada aqui: ela nasce no open_menu() e morre no
        // close_menu(), um ciclo por abertura (o gatilho de retomada
        // da thread do runner é fechar a janela-alvo). Sem ela, a
        // trava de câmera cai para o MsgHook.

        // v0.2.0: PONTE com o mod. Assina os 3 eventos que o calço e o
        // plugin emitem; o menu emite ms3d:ui_cmd no tick. Fail-open:
        // sem a capability "events" o menu desenha e lê cliques, mas
        // as ações não chegam ao mod (o rodapé avisa "ponte off").
        if (api.has_events()) {
            bool sub_ok = true;
            if (api.subscribe_event("ms3d:status", on_bridge_event,
                                    nullptr, &g_ev_status_handle) !=
                VISE_OK)
                sub_ok = false;
            if (api.subscribe_event("ms3d:notice", on_bridge_event,
                                    nullptr, &g_ev_notice_handle) !=
                VISE_OK)
                sub_ok = false;
            if (api.subscribe_event("ms3d:ui_state", on_bridge_event,
                                    nullptr, &g_ev_state_handle) !=
                VISE_OK)
                sub_ok = false;
            if (sub_ok) {
                g_state.bridge_on.store(true, std::memory_order_relaxed);
                log_line("menu: ponte ms3d:* assinada "
                         "(status/notice/ui_state) — ui_cmd pronto");
            } else {
                log_line("menu: AVISO uma assinatura ms3d:* falhou — "
                         "ponte parcial");
                g_state.bridge_on.store(true, std::memory_order_relaxed);
            }
        } else {
            log_line("menu: AVISO host sem capability events — ponte "
                     "ms3d:* desligada (menu sem acoes)");
        }

        if (const auto st =
                vise::fill_info(info, kPluginName, kVersion, kAuthor);
            st != VISE_OK)
            return st;
        if (const auto st = api.register_tick(on_tick, nullptr,
                                              &g_tick_handle);
            st != VISE_OK)
            return st;

        // HUD (fail-open): sem overlay_draw, o spike segue sem desenho
        // (o input+cursor ainda são testáveis; o log registra).
        if (api.has_overlay_draw()) {
            if (const auto st = api.register_hud(on_hud, nullptr,
                                                 &g_hud_handle);
                st == VISE_OK) {
                g_state.hud_available.store(true,
                                            std::memory_order_relaxed);
                log_line("menu: HUD registrado (overlay_draw)");
            } else {
                log_line("menu: AVISO register_hud falhou — spike sem "
                         "desenho");
            }
        } else {
            log_line("menu: AVISO host sem overlay_draw — spike sem "
                     "desenho");
        }

        g_host = api;
        g_registered = true;
        log_line("menu: init OK — aperte F4 no jogo");
        return VISE_OK;
    } catch (...) {
        g_mouse_hook.shutdown();
        destroy_raw_window();  // v0.2.0: se a janela já foi criada
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g_registered || host != g_host.get()) return;
        // Ordem: fecha o menu (cursor + bloqueio + gancho WM_INPUT) e
        // desinstala os ganchos ANTES de fechar o log — os procs dos
        // ganchos vivem nesta .asi e não podem rodar durante o
        // descarregamento.
        if (g_state.menu_open.load(std::memory_order_relaxed)) close_menu();
        g_raw_capture.release();  // v0.1.3: defesa — desregistra se ficou
        destroy_raw_window();     // v0.2.0: destrói a janela de raw input
        g_msg_hook.uninstall();
        g_mouse_hook.shutdown();
        if (vise_handle_valid(g_ev_status_handle))
            g_host.unsubscribe_event(g_ev_status_handle);
        if (vise_handle_valid(g_ev_notice_handle))
            g_host.unsubscribe_event(g_ev_notice_handle);
        if (vise_handle_valid(g_ev_state_handle))
            g_host.unsubscribe_event(g_ev_state_handle);
        if (vise_handle_valid(g_hud_handle))
            g_host.unregister_hud(g_hud_handle);
        if (vise_handle_valid(g_tick_handle))
            g_host.unregister_tick(g_tick_handle);
        log_line("menu: shutdown OK");
        g_log.close();
        g_host = vise::Host{};
        g_registered = false;
    } catch (...) {
        // Nunca deixar exceção cruzar a fronteira ABI.
    }
}

}  // namespace

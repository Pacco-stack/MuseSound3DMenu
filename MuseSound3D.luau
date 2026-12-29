-- MuseSound3D.luau — v5.15 + CALÇO NATIVO (v0.2.0 do menu integrado)
-- (Fase 3.16: o abafamento errado em picapes —
-- a cacamba aberta nao abafa mais o som: o angulo da tampa nao dirige
-- o ratio; a % da tampa continua no sensor como informacao)
--
-- CALÇO v0.2.0 — o menu nativo (MuseSound3DMenu.asi) NÃO substitui
-- este .luau: ele é o MOTOR do som (spatial, vínculo, caixas, LEDs,
-- volume, fontes) e o menu nativo só MANDA AÇÕES por ms3d:ui_cmd e LÊ
-- o estado por ms3d:status/ms3d:ui_state. Por isso:
--   * NATIVE_MENU = true guarda o toggle F4 do .luau (o F4 passa a
--     ser do menu nativo — sem ele os DOIS menus abririam e o Insert
--     +F6 do .luau brigaria com o cursor absoluto do nativo).
--   * o handler de ms3d:ui_cmd despacha para ACT.queue_action (a
--     mesma fila do menu .luau — nenhuma ação nova aqui).
--   * o tick emite ms3d:ui_state {volume, fonte, pan} quando muda.
-- TODO O RESTO É O v5.15 PURO, byte a byte: spatial, muffling por
-- categoria (3.16), trava de input, LEDs, caixas, portas, carga,
-- diagnóstico, auto-detect (stub). O fallback é o v5.15 puro SEM o
-- .asi nativo (o menu .luau volta sozinho: NATIVE_MENU = false).
local NATIVE_MENU = true
--
-- FASE 3.16 (o abafamento por CATEGORIA de veiculo — o Juan, 2026-12-28,
-- no teste da v0.3.15: "nao faz sentido esse abafamento em carros
-- picape... da pra separar as categorias dos veiculos?"): numa picape
-- a cacamba e aberta para o ceu — a tampa traseira e so uma paredinha
-- baixa e NAO fecha a caixa. A v5.2 passou a ler o angulo AO VIVO da
-- tampa (porta 5) e usa-lo como ratio do abafamento quando a cacamba
-- era "aberta" por tipo; com a tampa fechada (0%) o ratio ia a 0 e o
-- som saia abafado (o log mostrava tampa=0% em 14 linhas). Agora, com
-- a cacamba ABERTA por tipo (bedOpen), o ratio e 1 SEMPRE — a tampa
-- pode estar aberta, fechada ou fechando sozinha ao dirigir, o som
-- sai limpo. A % da tampa continua sendo lida e mostrada no sensor
-- ("Cacamba aberta (tampa N%)"), so nao abafa o som. NADA muda para
-- cacamba COBERTA (bedOpen devolve falso com bedMode "covered" — cai
-- no opening() e a tampa dirige o abafamento, como antes) nem para
-- carro fechado/van (porta-malas pela tampa ao vivo — funciona
-- perfeitamente, nao mexido). O modo manual (Auto/Aberto/Abafado)
-- continua valendo por cima, como antes.
--
-- FASE 3.15 (só comentários e strings de versão — NENHUMA mudança de
-- lógica, para o rebase do painel continuar mecânico): o teste da
-- v5.13 mostrou que o cursor chegava ~60 ms depois do painel (o F6
-- vinha depois do Insert) e o Juan sentiu o delay. O plugin 0.3.15
-- manda F6 primeiro — o cursor solta/trava no instante do F4. A
-- troca é segura (prova em src/menu_f6.h, bloco FASE 3.15): o F6 não
-- depende do overlay estar visível e o Insert não depende do cursor.
-- MOD NOVO, SOMENTE SOM (sem suspensão a ar — ArLivre fora do escopo, por
-- decisão do Juan, 2026-12-27). Baseado no GraveLivre.luau do Livre Auto
-- 1.0, de JuninOverdrive — a lógica de caixas, alto-falantes, LEDs, portas,
-- carga e áudio foi portada dele; o menu é próprio (ImGui via vise.ui).
--
-- PAINEL: o menu espelha o painel original do Livre Grave — mesmas seções
-- na mesma ordem (Caixas, Alto-falantes, Iluminação, Músicas e rádio,
-- Áudio do veículo, Portas e carga, Diagnóstico), mesmos rótulos onde fazem
-- sentido, descrições das seções copiadas do LivreAuto.asi e marcador ✓ na
-- fonte ativa. Adaptações aprovadas pelo Juan (valem sobre a cópia):
--   * uma seção "Caixas" unificada: Adicionar | Remover | Posicionar
--     (no original eram "Adicionar caixa" e "Ajustar caixa" separadas);
--   * SEM "caixa no chão" (só no veículo);
--   * SEM "Suspensão a ar";
--   * fonte com 2 opções — Pendrive e Spotify — e as 2 estações da rádio
--     do jogo (Spotify e Pendrive); volume e troca de faixa nas duas;
--     álbum só para MP3; a 3ª opção ("Rádio do carro") saiu na v5.3
--     (o Juan confirmou que ela faz a mesma função que o Spotify) e a
--     detecção automática de fonte saiu junto (só detectava a rádio);
--   * navegação em LISTA (Fase 1 aprovada), F4, trava de input de 121
--     controles (setas/Enter/Backspace travados do jogo, WASD livre),
--     canto superior esquerdo, tema escuro+ciano.
-- O que ficou de fora e por quê está em PHASE3-STATUS.md.
--
-- FASE 3.7 (esta versão): correções do teste em jogo da v5.3, TÓPICO 1
-- (dificuldade de iniciar a música) — portado da v0.3.4/v0.3.5 para a
-- base 0.3.3, por decisão do Juan (2026-12-28): Tocar/Pausar agora é UM
-- botão só cujo rótulo reflete o estado REAL (o plugin manda "sounding"
-- em ms3d:status: a caixa soa de verdade = áudio fluindo E sem pause do
-- menu); no plugin, o flag da caixa virou AUTORITÁRIO (vira antes de
-- qualquer gate/debounce) e a tecla só vai quando o estado real difere
-- do desejado, com o discriminador de frescor (0,25 s) no caso ambíguo
-- do "play" após "pause" — é o que resolve o deadlock do log v0.3.3
-- (10x "Tocar" recusado com "audio ha 0.0 s"). O payload de ms3d:status
-- é montado em status_payload.h (forma válida, com sounding/audio) — a
-- v0.3.4 montava com escape duplo e o host descartava todos os status,
-- por isso o botão Pausar sumiu no teste dela.
-- NÃO veio da v0.3.4/v0.3.5: a trava de input fica EXATAMENTE como na
-- v5.3 (121 controles, grupos {0,2}, só DISABLE_CONTROL_ACTION — sem
-- grupo 1, sem SET_INPUT_EXCLUSIVE, sem diagnóstico); a tecla de mídia
-- continua global (sem WM_APPCOMMAND — o conserto do YouTube é da
-- v0.3.5 e ficou de fora); sem ms3d:notice; sem SMTC. O TÓPICO 2
-- (setas/Enter/Backspace interferindo no jogo) está FORA de escopo por
-- decisão do Juan (2026-12-28) — a trava não muda nesta versão.
--
-- FASE 3.10 (esta versão): conserto do bind F4→F6 — o teste em jogo da
-- v0.3.9 NÃO soltou o cursor (log vise-4aceaa6e.log + vídeo do Juan):
-- o menu abria/fechava e o .luau emitia ms3d:menu, mas o plugin
-- rejeitava TODOS ("sem campo open valido", ~30x) e o F6 nunca era
-- enviado. CAUSA RAIZ: o emit da v5.8 passava uma STRING ('{"open":1}'),
-- e o host entrega ao plugin a serialização JSON do valor emitido —
-- string vira o literal escapado ("{\"open\":1}"), o needle "open"
-- nunca casa e decide_menu_f6 retorna -1 sempre. TODOS os outros
-- eventos do código passam TABELA ({action="stop"} etc.) e chegam
-- parseáveis. FIX: o emit agora passa TABELA
-- ({ open = S.menu_open and 1 or 0 }), que o host serializa como
-- {"open":1}/{"open":0}. LIÇÃO: no VISE, evento .luau→plugin SEMPRE em
-- tabela, nunca em string JSON. O plugin 0.3.10 também loga o payload
-- cru (truncado, ~80 caracteres) quando rejeitar um ms3d:menu, para um
-- futuro desencontro de formato ser diagnosticável numa só linha.
-- Rodapé do menu atualizado para v5.9 (ainda dizia "v5.3 — Fase 3.3").
--
-- FASE 3.11: o MOUSE funciona no menu + navegação por
-- teclado DESLIGADA (pedido do Juan, 2026-12-28 19:04 — palavras dele:
-- "o intuito de abrir o f4 e ativar o mouse com o f6 deu certo, porem
-- com o mouse nao consigo abrir nenhuma opção do menu ... eu quero que
-- arrume o mouse para abrir as opções e desative a navegação com as
-- seta, enter e backspace").
-- CAUSA RAIZ DO CLIQUE (provada no fonte do VISE, core/src/
-- dx12_imgui_overlay.cpp): o WndProc do overlay só entrega as mensagens
-- do mouse ao ImGui quando o overlay do núcleo está VISÍVEL
-- (visible_); a janela do F4 é desenhada no on_hud TODO frame, mas o
-- visible_ só muda com Insert/F2 (toggle_visible) — o F4 não toca nele
-- e o F6 só solta o cursor do runner. Sem visible_, o WM_LBUTTONDOWN
-- nunca chega ao ImGui, io.MouseDown fica falso e vise.ui.button()
-- nunca dispara. FIX: o plugin 0.3.11 manda Insert (0x2D, tecla
-- estendida) + F6 ao abrir e ao fechar (ms3d:menu, mesmo emit em tabela
-- da v5.9) — o Insert liga/desliga o overlay do núcleo e os cliques
-- passam a chegar. Sem janela de status extra: o overlay do núcleo é
-- configurado com use_default_window=false (core_dll.cpp). O Insert é
-- SEGURO aqui: o reload_key do ViceHook no PC do Juan é Scroll Lock
-- (ViceHook.ini: reload_key=145), não Insert; e o Insert físico virou
-- tecla RESERVADA do plugin — não aperte Insert com o menu aberto, ou
-- o clique desliga (aperte de novo para religar). Se o clique parar,
-- F4 fecha + F4 abre ressincroniza (o plugin manda Insert a cada
-- transição). O caminho on_menu (abrir por Insert) foi REMOVIDO: sem o
-- F6 do plugin o cursor ficava preso no centro e o menu por Insert era
-- uma armadilha (visível, sem clique, sem teclado).
-- "ABRINDO E VOLTANDO" (mesmo pedido): toda sub-página começa com a
-- linha 1 = "Voltar" (back_row) e push_page põe hl=1 — então, se UM
-- aperto gerasse DUAS ativações, a 1ª abria a página e a 2ª ativava o
-- "Voltar". O defeito ESTRUTURAL é provado no código: o tick checava
-- DUAS fontes independentes sem deduplicar (teclado ENTER + pad A), e
-- nada impedia a 2ª ativação de cair na página nova. A 2ª fonte mais
-- provável é o pad A (a tabela do vise-mnk mapeia Enter→A, e o
-- poll do pad lê XInput/SDL/GameInput — o runner pode alimentar um
-- pad virtual; não dá para provar daqui qual fonte disparou no teste).
-- FIX em duas camadas, independente da fonte: (1) teclado e controle
-- DESLIGADOS no menu (só F4 fica) — não há mais segunda fonte de
-- ativação; (2) cooldown de clique: push_page/go_back travam os
-- cliques por 6 ticks (~200 ms), então o 2º clique de um duplo não
-- cai no "Voltar" da página nova. Trava de input INTACTA (tópico 2
-- fora de escopo).
--
-- FASE 3.12 (esta versão): correções do teste em jogo da v5.10 (log
-- vise-2afe10dd.log, 924 linhas, 2026-12-28): o mouse FUNCIONOU (abriu
-- as abas, Tocar/Pausar pelo clique, volume 80%, underruns 0), mas o
-- Juan achou 3 bugs — "o mouse esta segurando o painel e o movendo"
-- (repetido 4x), conteúdo sem caber, e bugs ao abrir/fechar o menu.
-- (1) PAINEL ESTÁTICO. CAUSA RAIZ (provada no fonte do VISE): o
-- bridge_begin_window (core/src/dx12_imgui_overlay.cpp) aplica
-- SetNextWindowPos/SetNextWindowSize só com ImGuiCond_FirstUseEver e
-- o .luau não passava nenhuma flag — sem NoMove, a janela ImGui é
-- arrastável pela barra de título por padrão, e o arrastar fica valendo
-- na sessão (o host NÃO salva imgui.ini: io.IniFilename = nullptr, por
-- isso a posição volta a (24,24) a cada jogo — o arrastar só vive
-- dentro da sessão). FIX: vise.ui.window agora recebe no_move = true
-- e no_resize = true (a opção existe em vise.ui: plugins/luau/src/
-- plugin.cpp lê "no_move"/"no_resize" e o bridge mapeia para
-- ImGuiWindowFlags_NoMove/NoResize). A janela fica cravada em (24,24).
-- (2) ROLAGEM. CAUSA (provada no código): a janela tem 520×560 fixos e
-- o draw limitava as linhas a 9 visíveis (janela manual com S.scroll),
-- com "^ mais acima"/"v mais abaixo" só como TEXTO — com o teclado
-- desligado na v5.10, NADA movia o hl/scroll, então as linhas além da
-- 9ª (ex.: "Adicionar", 40 modelos) eram INALCANÇÁVEIS pelo mouse.
-- FIX: o limite manual saiu — o draw desenha TODAS as linhas e o
-- ImGui mostra a barra de rolagem NATIVA da janela (a rolagem do mouse
-- chega pelo mesmo WndProc que os cliques: dx12_imgui_overlay.cpp
-- entrega WM_MOUSEWHEEL ao ImGui_ImplWin32_WndProcHandler quando o
-- overlay está visível — mesmo portão do clique, provado na v0.3.11).
-- Escolha documentada: rolagem nativa, NÃO auto_resize (a flag existe,
-- mas a janela cresceria a cada página e em listas de 40 linhas
-- estouraria a tela; e sem child no vise.ui não dá para fixar o rodapé
-- fora da rolagem — o rodapé agora rola junto com a lista, no fim do
-- conteúdo). S.scroll removido (não é mais lido em lugar nenhum).
-- (3) ABRE/FECHA RÁPIDO (log, linhas 884-888 e 899-903: abriu e fechou
-- com 1-2 ticks de diferença, 3x). CAUSA — O QUE É PROVADO: o detector
-- just_pressed É borda de subida amostrada 1x por tick (VISE
-- plugins/luau/src/plugin.cpp: just_pressed + pump em Script::tick, e
-- GetAsyncKeyState bit 0x8000 em input_keys.cpp) — UM aperto físico dá
-- UMA borda; só há UM call site (o toggle do tick) e UMA instância (um
-- só "carregado" no log); a string "menu FECHADO (F4)" só existe no
-- ramo do F4 (o go_back() na raiz fecha em SILÊNCIO, sem log) — logo
-- os ciclos são DUAS bordas de F4 com ~40-75 ms de diferença. O QUE
-- NÃO DÁ PARA PROVAR NO LOG (sem timestamps): se a 2ª borda foi bounce
-- da tecla, duplo aperto do Juan, ou um 2º F4 sintético de fora (AHK
-- rodando? Kerosene? o log não mostra). FIX (defesa em profundidade,
-- seguro): debounce de 8 ticks (~300 ms) no toggle do F4 — mata o
-- bounce e o duplo aperto acidental, sem atrapalhar o uso deliberado
-- (ninguém abre+fecha de propósito em <300 ms) — + DIAGNÓSTICO: o log
-- agora traz o tick de cada abrir/fechar e a duração em ticks ("menu
-- FECHADO (F4) apos N ticks aberto") e cada F4 ignorado pelo debounce
-- ("F4 ignorado (debounce: N ticks ...)"). Se o próximo log mostrar
-- fechamento com 1-2 ticks APESAR do debounce, o toggle não vem do F4
-- e a investigação vai para go_back()/handler duplicado. Trava de input
-- INTACTA (tópico 2 fora de escopo).
--
-- FASE 3.13 (esta versão): "as setas ainda interagem com o menu"
-- (Juan, teste da v5.11, log vise-bf3bfc35.log, 922 linhas, 2026-12-28:
-- o mouse funcionou e ficou bom, o painel ficou estático, a rolagem
-- funcionou, abrir/fechar limpo — mas as setas ainda mexem no menu).
-- O QUE AS SETAS FAZEM DE FATO (provado no fonte do VISE + no draw
-- deste .luau): o host liga a navegação por teclado do ImGui
-- GLOBALMENTE (core/src/dx12_imgui_overlay.cpp:4178:
-- io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard) e o WndProc
-- do overlay entrega as teclas ao ImGui quando o overlay está visível
-- — a trava deste .luau só bloqueia os controles DO JOGO, nunca o
-- WndProc. TODA linha do menu é um vise.ui.button() (navegável), e há
-- checkboxes e sliders (navegáveis também): as setas movem o FOCO do
-- ImGui entre os botões e, no limite, ROLAM a janela; Enter/Espaço
-- num botão focado fazem ImGui::Button() retornar true — o .luau
-- ATIVARIA a linha focada mesmo com o teclado "desligado" desde a
-- v5.10. O hl ("> " na lista) NÃO é o foco do ImGui: as setas mexem
-- no foco/rolagem sem tocar no hl. O log não registra foco nem teclas,
-- então o sintoma é provado pelo relato do Juan + este caminho.
-- CAMADA DO CONSERTO (avaliada em ordem, ver o plugin 0.3.13):
-- (1) NENHUM caminho exposto pelo vise.ui desliga a navegação: o
-- enum de flags (plugins/luau/include/vise_luau.h) tem só
-- no_title/no_resize/no_move/no_bg/auto_resize e o ui_window
-- (plugins/luau/src/plugin.cpp:8114-8122) lê SÓ essas 5 chaves —
-- NÃO existe no_nav; o bridge mapeia só os bits 0x01-0x10.
-- (2) O conserto LIMPO é no host (docs/vise-host-patch-no-nav.md):
-- no_nav no plugin luau mapeando para ImGuiWindowFlags_NoNav — mas
-- o patch vive FORA do nosso repo e o zip NÃO muda o host.
-- (3) O QUE SHIPA HOJE é o filtro do plugin (src/nav_filter.h):
-- gancho WH_KEYBOARD_LL que veta SÓ as teclas de navegação do ImGui
-- (setas, Tab, Enter, Espaço, PgUp, PgDn, Home, End), SÓ no keydown,
-- SÓ com o menu aberto (ms3d:menu), SÓ com o jogo em primeiro plano,
-- NUNCA input injetado (o nosso Insert/F6 passa sempre), NUNCA WASD,
-- F4 ou Escape. Contador de vetos no status de 10 s ("nav=N").
-- Este .luau passa no_nav = true no window (abaixo): o VISE 0.2.0
-- IGNORA a chave (chaves desconhecidas na tabela são ignoradas, sem
-- erro — read_opt_table_bool só lê as que conhece); num host com o
-- patch, ela vale nativamente e o filtro vira redundante (inofensivo).
-- Trava de input INTACTA (tópico 2 fora de escopo).
--
-- FASE 3.14 (esta versão): "o cursor ainda continua bugando quando fica
-- apertando f4" (Juan, teste da v5.12, log vise-4dcf6d6d.log, 1.095
-- linhas + vídeo 8,6 s, 2026-12-28). PROVA NO VÍDEO: menu FECHADO às
-- 3,43 s SEM cursor (certo) e menu FECHADO às 5,72 s COM o cursor branco
-- na calçada (errado) — intermitente, por UM toggle. O log está
-- EQUILIBRADO (35 abrir / 35 fechar, 5 "F4 ignorado", Insert 70 / F6 70
-- em pares, zero erros) — o descompasso NÃO está no nosso contador.
-- MECANISMO (provado no fonte do VISE + no teste da v0.3.10): são DOIS
-- toggles independentes por borda, sem estado absoluto — (1) Insert →
-- visible_ do overlay (WndProc do núcleo: cada WM_KEYDOWN de Insert
-- não-repetido chama toggle_visible(); o WndProc só entrega o mouse ao
-- ImGui com visible_ — por isso o Insert existe); (2) F6 → trava de
-- cursor do RUNNER (vodka.exe, fonte fechada — o cursor que o Juan vê
-- é o ponteiro DO WINDOWS liberado pelo F6, NÃO o do ImGui: com
-- use_default_window=false, io.MouseDrawCursor = visible_ &&
-- cursor_visible_, e cursor_visible_ nunca é setado por ninguém na
-- árvore — e na v0.3.10, só com F6, o cursor soltou com visible_ em
-- falso, o que só o ponteiro do SO explica). O plugin mandava os dois
-- pulsos com hold ZERO (down+up no mesmo SendInput): um pulso de 0 ms
-- é invisível para qualquer consumidor que leia o estado da tecla por
-- amostragem (GetAsyncKeyState bit 15) — um toggle se perde, o outro
-- não, e os dois ficam dessincronizados por um. FIX (plugin 0.3.14):
-- cada tecla agora vai com HOLD de 40 ms (down, espera, up) e intervalo
-- de 20 ms entre as teclas — 40 ms garante 2+ amostras até a 60 Hz e
-- está longe dos ~500 ms do auto-repeat; a ordem era Insert→F6 na
-- v5.13 e virou F6→Insert na v5.14 (o cursor chegava ~60 ms depois do
-- painel; ver o bloco FASE 3.15 em src/menu_f6.h).
-- INSERT MANTIDO (pedido do Juan, 2026-12-28 20:36, "tira o insert tmb
-- acredito q n seja ultil" — AVALIADO, NÃO APLICADO): sem o Insert o
-- menu NÃO é clicável — provado no fonte (o WndProc só alimenta o mouse
-- quando visible_; visible_ só muda com Insert/F2, e o F2 está
-- DESLIGADO na config real do núcleo; o plugin luau não expõe nenhuma
-- API de visibilidade — a bridge v1 só desenha — e vise_core_set_menu_
-- open só seta um flag, não toca no overlay nem no cursor) E no teste
-- da v0.3.10 (só F6: cursor livre, ZERO cliques abriram nada). Tirar o
-- Insert também NÃO consertaria o cursor: o descompasso é do toggle do
-- F6 no runner, não do Insert. O conserto limpo no host (patch em
-- docs/vise-host-patch-overlay-visible.md) exporia a visibilidade
-- ABSOLUTA ao plugin luau — aí sim o Insert poderia sair; o patch vive
-- FORA do nosso repo. DIAGNÓSTICO: o status de 10 s com "nav=" só
-- existia com a caixa ativa (dentro do handler de ms3d:car) — no teste
-- de F4 sem caixa ele nunca aparecia; agora o on_tick do plugin emite
-- a linha de nav a cada 10 s com o menu aberto, com ou sem caixa.
-- Trava de input INTACTA (tópico 2 fora de escopo).
--
-- FASE 3.9: o bind F4→F6 vive DENTRO do mod — sem
-- AutoHotkey (pedido do Juan, 2026-12-28). O F6 do VISE libera o cursor
-- sozinho no jogo: aperta F4 (menu abre), o F6 fica ativo, apertando F6
-- o jogo solta o cursor — nada de cursor criado, sem ClipCursor, sem
-- quadrado, sem ShowCursor. O .luau emite ms3d:menu {"open":1/0} SÓ na
-- transição (detector no tick, cobre o toggle do F4 e o go_back() de
-- Backspace/Insert/B); o plugin 0.3.9 assina e manda o F6 via SendInput
-- (mesmo mecanismo do AutoHotkey, de dentro do plugin). O script AHK
-- fica guardado como fallback se o teste no jogo falhar. A trava de
-- input continua EXATAMENTE como na v5.3 (tópico 2 fora de escopo, por
-- decisão do Juan).
--
-- FASE 3.8: correções do teste em jogo da v5.6 — o YouTube
-- aberto JUNTO com o Spotify roubava a tecla de mídia: no log v0.3.7 o
-- Tocar mandou a tecla global 4x (retries 1/3, 2/3, 3/3) e o áudio nunca
-- veio (audio=nao em todas as linhas de status). Portado da v0.3.5 para
-- a base 0.3.7: a tecla agora vai DIRETO na janela do Spotify via
-- WM_APPCOMMAND (EnumWindows pelo PID raiz, classe SpotifyMainWindow
-- preferida; play/pause→14, next→11, prev→12); sem janela do Spotify,
-- volta à tecla global (com aviso no log). O retry do tick agora
-- distingue cold-start (Spotify iniciando — pode reenviar até 3x) do
-- caso quente (Spotify já rodava — sem áudio após 5 s, NÃO reenvia: cada
-- retry alternava o YouTube; desiste e AVISA via ms3d:notice, que o menu
-- mostra com say()). A trava de input continua EXATAMENTE como na v5.3
-- (tópico 2 fora de escopo, por decisão do Juan).
--
-- FASE 3.3: correções do teste em jogo da v5.2 — o LED
-- acompanha a caixa de verdade (a v5.2 compensava com a velocidade da
-- caixa, mas uma entidade ANEXADA não tem velocidade própria — a fonte
-- certa é o veículo); o abafamento da tampa agora vale DENTRO do carro
-- também (o DSP ignorava o lid dentro); "Passo de movimento" na página
-- Posicionar (1/2/5/10 cm, padrão 5 cm); fontes só Pendrive e Spotify
-- (a rádio saiu do menu e da detecção automática); a trava de input
-- cresceu de 16 para 121 controles (pisca, rádio da cabine, interação
-- e chute não passam mais com o menu aberto).
--
-- FASE 3.2: correções do teste em jogo da v5.1 — Insert volta no menu
-- como o Backspace e Enter só seleciona no menu (ambos travados do
-- jogo); o abafamento do porta-malas segue o ângulo AO VIVO da tampa
-- (antes, com caçamba "aberta", o lid ficava forçado em 100% mesmo com
-- a tampa fechada sozinha ao dirigir); o LED acompanha a caixa em
-- movimento (compensa 1 quadro com a velocidade da caixa — NÃO
-- funcionou: ver FASE 3.3).
--
-- FASE 3.1: correções do teste em jogo da v5/v0.3.0 —
-- Tocar/Pausar separados com noção de estado, som para quando o veículo
-- é deletado ou explode, dica "F4 abre o menu" some após ~10 s. O resto
-- é a Fase 3: motor de MP3 PRÓPRIO dentro do MuseSound3DBox
-- (minimp3, pasta MuseSound3D-Musicas/, pastas = álbuns, gapless) —
-- o GraveLivreMusic.asi NÃO é mais usado. Protocolo novo ms3d:*
-- (ms3d:car só espacial, ms3d:cmd com ações nomeadas, ms3d:beat,
-- ms3d:status); "Atualizar lista de músicas" agora funciona (rescan);
-- botões de álbum (só MP3). O resto é a Fase 2: criar, remover, duplicar
-- e posicionar caixas; salvar/usar encaixe; trocar alto-falantes, médios,
-- ovais e acabamento; LEDs (efeitos, aros, cor, intensidade, velocidade,
-- sensibilidade); fonte (Pendrive / Spotify), volume, pausar,
-- próxima/anterior, parar; vincular som; sensor de abertura; abafamento;
-- portas e carga; diagnóstico. O que ainda é stub está marcado VISÍVEL
-- no menu e listado no STATUS.
--
-- THREADING (regra do VISE): natives SÓ no tick, nunca em callback de UI.
-- O menu só muda estado local e enfileira ações (queue_action); o tick
-- executa run_action. vise.log só no tick (qlog enfileira).
--
-- DEPENDÊNCIAS (plugins/): GraveLivreRadio.asi + GraveLivreRadio.dat
-- (rádio — SEM USO desde a v5.3: a fonte "Rádio do carro" saiu do menu e
-- da detecção; o .asi só alimentava o pulso do rádio. Pode ficar no
-- plugins/ sem efeito, ou ser removido numa limpeza futura),
-- MuseSound3DBox.asi v0.3.3 (Spotify + MP3 na caixa). O LivreAuto.asi,
-- o GraveLivre.luau ORIGINAL e o GraveLivreMusic.asi ficam DESATIVADOS —
-- este arquivo é o script do mod novo. Músicas MP3 em
-- MuseSound3D-Musicas/ (dentro da pasta do mod), pastas = álbuns.
--
-- ESPACIAL (regra do Juan): o yaw da câmera JÁ vem em radianos
-- (validador + log da Fase 0) — NÃO converter com math.rad. Se os lados
-- saírem invertidos no teste real, o problema é o sinal: opção
-- "Inverter lados (som)" no menu (Músicas e rádio).
--
-- VALIDAÇÃO: rode validate-luau-scripts.py --check no clone VISE. O
-- validador só confere nomes/hashes de natives — a sintaxe real só é
-- confirmada carregando no VISE, no PC do Juan.

local TAG = "musesound3d"

-- ---------------------------------------------------------------------------
-- Tema (troque as cores aqui — valores r, g, b, a de 0 a 1)
-- ---------------------------------------------------------------------------
local THEME = {
    title_bg     = { 0.03, 0.10, 0.16, 0.97 },  -- fundo da barra de título
    window_bg    = { 0.05, 0.07, 0.11, 0.95 },  -- fundo da janela
    border       = { 0.15, 0.75, 0.80, 0.90 },  -- borda ciano
    text         = { 0.92, 0.95, 0.97, 1.00 },  -- texto normal
    text_dim     = { 0.55, 0.65, 0.70, 1.00 },  -- texto apagado (dica/status)
    button       = { 0.10, 0.22, 0.30, 0.95 },  -- linha normal
    button_hover = { 0.15, 0.55, 0.62, 0.97 },  -- linha com o mouse em cima
    accent       = { 0.15, 0.75, 0.80, 1.00 },  -- destaque (linha selecionada)
}

-- ---------------------------------------------------------------------------
-- Trava de input (PAD::DISABLE_CONTROL_ACTION, grupos 0 e 2, todo tick com
-- o menu aberto). Lista COMPLETA (v5.3): as setas, o celular e o Enter,
-- MAIS tudo o que as teclas do menu disparam no jogo (pisca, rádio,
-- interagir, chute). Nomes confirmados no trainer do VISE
-- (plugins/vise-menu/src/trainer.cpp:1707-1738, "Lock Game Input") para
-- FRONTEND_*, GAME_MENU_* e INPUT_PHONE/INPUT_CELLPHONE_CANCEL; os
-- INPUT_CELLPHONE_* direcionais são os nomes padrão do RAGE para navegar
-- no celular aberto — incluídos por segurança, caso o celular já esteja
-- aberto quando o menu abrir (se o nome não existir no build, o hash vira
-- no-op inofensivo). Os hashes JOAAT são calculados no carregamento
-- (vise.joaat); sem vise.native, a lista fica vazia e a trava desliga
-- sozinha. FORA da lista de propósito: INPUT_MOVE_* (WASD — o personagem
-- anda normal com o menu aberto, pedido do Juan), INPUT_ENTER (tecla F —
-- entrar/sair do veículo), INPUT_VEH_EXIT, INPUT_LOOK_* e
-- INPUT_NEXT_CAMERA (a câmera/mouse não conflita com as teclas do menu).
-- INPUT_JUMP também fica FORA (Espaço não é tecla do menu). Custo
-- conhecido: INPUT_SPRINT está DENTRO (o Enter físico é o botão A, que
-- inclui correr) — com o menu aberto o Shift não corre, só anda; em
-- compensação o Enter não dispara mais corrida nem freio de mão.
-- ---------------------------------------------------------------------------
local LOCK_GROUPS = { 0, 2 }
local LOCK_CONTROLS = {
    -- Setas no contexto de frontend (menu do jogo) — é aqui que a seta para
    -- cima abria o celular com o menu aberto.
    "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT", "INPUT_FRONTEND_RIGHT",
    -- Setas no contexto de menu do jogo (o trainer inclui os dois contextos).
    "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT",
    -- Setas navegando dentro do celular, caso ele já esteja aberto.
    "INPUT_CELLPHONE_UP", "INPUT_CELLPHONE_DOWN", "INPUT_CELLPHONE_LEFT", "INPUT_CELLPHONE_RIGHT",
    -- Abrir o celular (seta para cima) e fechar/cancelar o celular.
    "INPUT_PHONE", "INPUT_CELLPHONE_CANCEL",
    -- Enter físico (selecionar no menu): aceitar nos dois contextos.
    "INPUT_FRONTEND_ACCEPT", "INPUT_GAME_MENU_ACCEPT",
    -- v5.3: o resto é o que as teclas do menu disparam NO JOGO (a v5.2 só
    -- travava os contextos de menu). Lista do trainer do VISE ("Lock Game
    -- Input") + ações ligadas às setas (D-pad), Enter (botão A) e Backspace
    -- (botão B) em data/control/common (build 1.0.2.1). Não há
    -- INPUT_VEH_RADIO_WHEEL nem INPUT_VEH_INDICATOR_* no GTA VI: o pisca e
    -- a roda do rádio são as ações do D-pad — por isso as ações sem nome
    -- estão em LOCK_EXTRA_HASHES (abaixo), pelo hash joaat do catálogo.
    -- Cancelar/voltar nos menus (Backspace = B = "voltar").
    "INPUT_FRONTEND_CANCEL", "INPUT_GAME_MENU_CANCEL",
    "INPUT_FRONTEND_X", "INPUT_FRONTEND_Y",
    "INPUT_GAME_MENU_OPTION", "INPUT_GAME_MENU_TAB_LEFT", "INPUT_GAME_MENU_TAB_RIGHT",
    -- D-pad: o que as setas fazem fora dos menus (pisca, rádio, contexto).
    "INPUT_VEH_NEXT_RADIO", "INPUT_VEH_PREV_RADIO",
    "INPUT_VEH_NEXT_RADIO_TRACK", "INPUT_VEH_PREV_RADIO_TRACK",
    "INPUT_VEH_HEADLIGHT", "INPUT_VEH_SHUFFLE", "INPUT_VEH_ROOF",
    "INPUT_VEH_TOGGLE_HOOK_ATTACH",
    "INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_SELECT_PREV_WEAPON",
    "INPUT_VEH_FLY_SELECT_NEXT_WEAPON", "INPUT_VEH_FLY_VERTICAL_FLIGHT_MODE",
    "INPUT_VEH_GRAPPLING_HOOK",
    "INPUT_CONTEXT", "INPUT_CONTEXT_SECONDARY", "INPUT_CONTEXT_Y",
    "INPUT_DETONATE", "INPUT_TALK", "INPUT_TAG_TARGET", "INPUT_SWITCH_FIRING_MODE",
    "INPUT_SWITCH_SHOULDER", "INPUT_PLAYER_MENU",
    "INPUT_SHOP_MENU_LEFT", "INPUT_SHOP_MENU_RIGHT",
    "INPUT_OPEN_WHEEL_MENU", "INPUT_CHARACTER_WHEEL", "INPUT_HUD_SPECIAL",
    "INPUT_REVEAL_HUD", "INPUT_SELECT_RADAR_MODE", "INPUT_DROP_WEAPON",
    "INPUT_CINEMATIC_CAM_EXIT", "INPUT_OPEN_PHOTO_MODE",
    "INPUT_WEAPON_SPECIAL", "INPUT_WEAPON_SPECIAL_TWO",
    "INPUT_SNIPER_ZOOM_IN_SECONDARY", "INPUT_TOGGLE_WEAPON_SCOPE",
    -- Botão A (Enter): correr, freio de mão, interagir, pular no veículo.
    "INPUT_SPRINT", "INPUT_VEH_HANDBRAKE",
    "INPUT_CONTEXT_ACTION", "INPUT_COVER_TRANSITION", "INPUT_DYNAMIC_SCENARIO",
    "INPUT_CONTEXT_A",
    "INPUT_VEH_JUMP", "INPUT_VEH_TRAVERSAL", "INPUT_VEH_DROP_PROJECTILE",
    "INPUT_VEH_PUSHBIKE_PEDAL", "INPUT_VEH_PUSHBIKE_SPRINT",
    "INPUT_PARACHUTE_DEPLOY", "INPUT_PARACHUTE_SMOKE",
    "INPUT_SKIP_CUTSCENE", "INPUT_SKIP_SEQUENCE",
    -- Botão B (Backspace): soco/chute, recarregar, agachar, ações do veículo.
    "INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_AIM",
    "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY",
    "INPUT_MELEE_ATTACK_HOLD_ON", "INPUT_MELEE_ATTACK_ALTERNATE", "INPUT_MELEE_BLOCK",
    "INPUT_MELEE_COUNTER", "INPUT_MELEE_GRAPPLE_TURN",
    "INPUT_RELOAD", "INPUT_VEH_RELOAD", "INPUT_VEHICLE_MELEE",
    "INPUT_VEH_DETACH", "INPUT_VEH_SMASH_WINDOW",
    "INPUT_DUCK", "INPUT_DIVE", "INPUT_VEH_DUCK",
    "INPUT_VEH_CAR_BOOST", "INPUT_VEH_PUSHBIKE_JUMP",
    "INPUT_DROP_AMMO", "INPUT_THROW_CANCEL", "INPUT_THROWABLE_ACTION",
    "INPUT_VEH_FLY_YAW_RIGHT", "INPUT_VEH_PLANE_YAW_RIGHT",
    -- O resto da lista do trainer (armas, roda de armas, buzina, cobertura).
    "INPUT_SPECIAL_ABILITY", "INPUT_COVER", "INPUT_VEH_ATTACK", "INPUT_VEH_AIM",
    "INPUT_VEH_HORN", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_PASSENGER_AIM",
    "INPUT_SELECT_WEAPON", "INPUT_SELECT_NEXT_WEAPON", "INPUT_SELECT_PREV_WEAPON",
    "INPUT_WEAPON_WHEEL_UD", "INPUT_WEAPON_WHEEL_LR",
    "INPUT_WEAPON_WHEEL_NEXT", "INPUT_WEAPON_WHEEL_PREV",
    "INPUT_DRAW_WEAPON", "INPUT_FRONTEND_PAUSE", "INPUT_FRONTEND_PAUSE_ALTERNATE",
}
-- Ações SEM NOME no catálogo do GTA VI (só o hash): D-pad esquerdo/direito
-- no veículo e a pé — os prováveis gatilhos do pisca e da roda do rádio.
-- Hashes "script key" do catálogo público (controls.md): #97 (a pé, D-pad
-- esq.), #197 (veículo, D-pad esq.), #215 (veículo, D-pad dir.), #298
-- (carro, D-pad esq.). Um hash errado aqui é no-op, como um nome errado.
local LOCK_EXTRA_HASHES = { 0x3A87B2D8, 0x7D7CF35A, 0x41E80497, 0x9046260A }
local LOCK_HASHES = {}  -- preenchido no carregamento (vise.joaat)

-- ---------------------------------------------------------------------------
-- Estado (só dados; a lógica roda no tick)
-- ---------------------------------------------------------------------------
local FONTE_NOME = {
    pasta = "Pendrive",
    spotify = "Spotify",
}
local BED_MODES = { "Fechada", "Aberta", "Auto" }
-- Os 39 modelos reais vêm do labels do v3 (página "Adicionar").

-- Título de cada página (para o breadcrumb no topo da janela).
local PAGE_TITLE = {
    root = "MuseSound3D",
    caixas = "Caixas",
    add = "Adicionar",
    montagem = "Montagem",
    sel_box = "Selecionar caixa",
    remove = "Remover",
    pos = "Posicionar",
    escala = "Escala da caixa inteira",
    dims = "Dimensões da caixa",
    fabric = "Acabamento",
    alto = "Alto-falantes",
    marca = "Por marca",
    gl = "Linha GL",
    small1 = "Falante menor 1",
    small2 = "Falante menor 2",
    oval = "Ovais 6x9",
    luz = "Iluminação",
    efeitos = "Efeitos da caixa",
    aros = "Aros dos alto-falantes",
    cor = "Cor",
    intens = "Intensidade e ritmo",
    musica = "Músicas e rádio",
    fonte = "Fonte dos graves",
    aveic = "Áudio do veículo",
    sensor = "Sensor de abertura",
    portas = "Portas e carga",
    porta_0 = "Dianteira esquerda",
    porta_1 = "Dianteira direita",
    porta_2 = "Traseira esquerda",
    porta_3 = "Traseira direita",
    porta_4 = "Capô",
    porta_5 = "Porta-malas",
    diag = "Diagnóstico",
}

local S = {
    menu_open = false,      -- F4 abre/fecha
    -- Pilha de navegação: cada entrada é { page = "root", hl = 1 }.
    -- O topo é a página atual; voltar tira o topo e restaura a seleção
    -- da página anterior (onde o jogador estava).
    stack = { { page = "root", hl = 1 } },
    fonte = "pasta",        -- fonte ativa (Pendrive ou Spotify, por escolha no menu; a detecção automática saiu na v5.3)
    volume = 100,           -- 0..150 (igual ao v0.2.1 do plugin SpotifyBox)
    vol_applied = 100,      -- volume já enviado ao player/plugin (o tick alcança S.volume em passos de 10)
    playing = false,        -- tocando/pausado (estimado; o player não devolve o estado)
    sensor = true,          -- sensor de abertura
    som_externo = true,     -- som externo
    leds = true,            -- LEDs da caixa
    cone = true,            -- movimento do cone
    bed_mode = 3,           -- 1 Fechada, 2 Aberta, 3 Auto
    pos_x = 0.0, pos_y = -1.9, pos_z = 0.35, rot = 0, rx = 0, ry = 0,  -- posição da caixa selecionada
    scale_pct = 100,        -- escala da caixa selecionada (só leitura aqui; muda em "Escala da caixa inteira")
    pos_dirty = false,      -- sliders de posição mexidos (o tick aplica com pin)
    bed_dirty = false,      -- (reservado; o sensor grava direto no tick)
    dim_step = 1,           -- passo de ajuste das dimensões: 1=1 cm, 2=2 cm, 3=5 cm
    pos_step = 3,           -- passo de movimento do posicionamento: 1=1 cm, 2=2 cm, 3=5 cm, 4=10 cm (padrão 5 cm)
    pan_invert = false,     -- inverte o pan esquerda/direita (teste de lados)
    auto_src = true,        -- (v5.3: sem uso — a detecção automática saiu; mantido p/ não quebrar o save)
    manual_src = false,     -- o usuário escolheu a fonte no menu (desliga a detecção até reativar)
    pending_page = nil,     -- página pedida por uma ação do tick (ex.: "Montagem")
    track_text = nil,       -- último texto do player (p/ "Faixa atual")
    box_sounding = nil,     -- a caixa soa de verdade? (plugin, ms3d:status "sounding"; nil = sem leitura ainda)
    pending_actions = {},   -- fila de ações do menu (o tick executa)
    confirmLeft = 0,        -- janela de confirmação de exclusão (s)
    detectTimer = 0,        -- (v5.3: sem uso — a detecção automática saiu)
    ver = "?",              -- versão do VISE (preenchida na carga)
    last_action = "MuseSound3D v5.15 — Fase 3.16. Clique numa opção.",
    ui_available = false,
    hud_seen = false,
    hud_window_failed = false,  -- janela no on_hud deu erro (testar no PC)
    font_id = nil,
    tick_logged = false,
    input_checked = false,
    native_ok = false,      -- vise.native disponível (trava de input)
    lock_active = false,    -- trava aplicada neste tick (menu aberto)
}

local pending_logs = {}  -- fila de mensagens; só o tick escreve no vise.log
local function qlog(msg)
    if #pending_logs >= 8 then
        table.remove(pending_logs, 1)
    end
    -- vise.log aceita no máximo 256 bytes por mensagem: manter curto.
    if #msg > 200 then
        msg = string.sub(msg, 1, 200)
    end
    table.insert(pending_logs, msg)
end

local function log_now(msg)
    vise.log(TAG .. ": " .. msg)
end

local function storage_get(key)
    if not vise.storage or not vise.storage.get then
        return nil
    end
    local ok, v = pcall(vise.storage.get, key)
    if ok then
        return v
    end
    return nil
end

local function storage_set(key, value)
    if not vise.storage or not vise.storage.set then
        return
    end
    pcall(vise.storage.set, key, value)
end

-- ---------------------------------------------------------------------------
-- Persistência leve (volume, fonte e ajustes sobrevivem ao reload do script)
-- ---------------------------------------------------------------------------
local function load_saved()
    local v = storage_get("ms3d_fonte")
    if type(v) == "string" then
        if v == "radio" then
            v = "spotify"  -- migração v5.3: a rádio saiu do menu
        end
        if FONTE_NOME[v] then
            S.fonte = v
        end
    end
    local vol = storage_get("ms3d_volume")
    if type(vol) == "number" then
        S.volume = math.max(0, math.min(150, math.floor(vol)))
    end
    for _, key in ipairs({ "sensor", "som_externo", "leds", "cone", "pan_invert", "auto_src" }) do
        local val = storage_get("ms3d_" .. key)
        if type(val) == "boolean" then
            S[key] = val
        end
    end
end

local save_pending = false
local function save_later()
    save_pending = true
end

local function save_now()
    save_pending = false
    storage_set("ms3d_fonte", S.fonte)
    storage_set("ms3d_volume", S.volume)
    storage_set("ms3d_sensor", S.sensor)
    storage_set("ms3d_som_externo", S.som_externo)
    storage_set("ms3d_leds", S.leds)
    storage_set("ms3d_cone", S.cone)
    storage_set("ms3d_pan_invert", S.pan_invert)
    storage_set("ms3d_auto_src", S.auto_src)
end

-- ---------------------------------------------------------------------------
-- Verificações de carga (top-level, sem natives)
-- ---------------------------------------------------------------------------
do
    local ok_ver, ver = pcall(vise.version)
    if ok_ver and ver then
        log_now("VISE " .. tostring(ver.version) .. " ABI "
            .. tostring(ver.abi_major) .. "." .. tostring(ver.abi_minor))
        S.ver = tostring(ver.version) .. " ABI "
            .. tostring(ver.abi_major) .. "." .. tostring(ver.abi_minor)
    end
    local ok_ui, avail = pcall(vise.ui.available)
    if ok_ui then
        S.ui_available = avail == true
        if S.ui_available then
            log_now("vise.ui.available()=true (Fase 1 pronta p/ testar)")
        else
            log_now("vise.ui.available()=false (SEM overlay -> Rota A inviavel)")
        end
    else
        log_now("vise.ui.available() deu erro")
    end
    -- Fonte própria: opcional. Sem o arquivo em scripts/fonts/, volta nil
    -- e o menu usa a fonte padrão do overlay.
    local ok_font, fid = pcall(vise.ui.load_font, "fonts/Roboto.ttf", 20)
    if ok_font and fid then
        S.font_id = fid
        log_now("fonte propria carregada (fonts/Roboto.ttf)")
    end
    -- Trava de input: pré-calcula os hashes JOAAT dos controles e verifica
    -- se natives estão disponíveis. Sem vise.native (host offline), a
    -- trava fica desligada e o menu funciona como antes (sem bloqueio).
    if vise.joaat then
        local ok_h, hashes = pcall(function()
            local t = {}
            for _, name in ipairs(LOCK_CONTROLS) do
                t[#t + 1] = vise.joaat(name)
            end
            for _, h in ipairs(LOCK_EXTRA_HASHES) do
                t[#t + 1] = h
            end
            return t
        end)
        if ok_h and hashes then
            LOCK_HASHES = hashes
        end
    end
    local ok_n, navail = pcall(vise.native.available)
    S.native_ok = ok_n and navail == true and #LOCK_HASHES > 0
    if S.native_ok then
        log_now("vise.native ok (trava de input disponivel: "
            .. tostring(#LOCK_HASHES) .. " controles)")
    else
        log_now("vise.native indisponivel (SEM trava de input)")
    end
    load_saved()
end

local names={"glp01","glp02","glp03","glp04","glp05","glp06","glp07","gl15","gl15box","glp08","glp09","glp10","glp11","glp12","glp13","glp14","glp15","glp16","glp17","glp18","glp19","glp20","glp21","glp22","glp23","glp24","glp25","glp26","glp27","glp28","glcpt31","glcpt32","glcpt33","glcpt34","glcpt35","glcpt36","glova37","glova38","glova39"}
local call = (vise.native and vise.native.call) or function(_, ...) return nil end
local boxes,selected,model={},0,9
local confirm,pending=false,nil
local labels={"Dupla Rubi","Deck Verde 20","Trio Prata","Torre Grafite","Quadra Vermelha","Mural 6","Mini Trio","GL15","GL15 Bass","Dupla Rubi GL","Imperial Gold","Slim Azul","Arena Violeta","Trio Rubi","Trio Bronze","Trio Jade","Cara Preta Solo","Cara Preta Dupla","Bicho Papao Trio","Bicho Papao Dupla","Tornado Torre","Tornado Dupla","Neon Dupla","Neon Solo","Deck Laranja 12","Deck Azul 16","Cascata Trio","Fortaleza 4","Trio Coliseu","Mural Octa","Solo Grafite","Dupla Cinza","Slim Areia","Trio Bordo","Quadra Carbono","Torre Petroleo","6x9 Oval Solo","6x9 Oval Dupla","6x9 Oval Quadra"}
local function deck(id) return id==2 or id==25 or id==26 end
local function say(s)
    s = tostring(s)
    S.last_action = s
    qlog("MS3Dmen " .. s)
    pcall(vise.events.emit, "livre:status", { text = s })
end
local function exists(h)
 return type(h)=="string" and vise.native.handle_valid(h) and call("ENTITY::DOES_ENTITY_EXIST","h->b",h)
end
local function match(h,b)
 return exists(h) and string.upper(call("ENTITY::GET_ENTITY_MODEL","h->u64",h))==string.upper(b.hash)
end
local heights={.2,.2,.62,.2,.2,.2,.2,.22,.22,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2,.2}
local gain,enabled,peak,age,excursion,phase=1,true,0,10,0,0
local sampleWave=nil
local gains={8,15,4}
local musicCar,musicHash=nil,nil
-- PATCH v3 Spotify na caixa (2026-12-26): true enquanto a fonte ativa for o
-- Spotify tocado pelo plugin MuseSound3DBox.asi (nao pelo player de MP3).
-- A fonte Spotify usa musicCar (como a pasta), para spatial()/folderBeat()/
-- vincular (93)/sensor funcionarem sem mudanca; radioCar fica nil.
local spotifyBox=nil
-- PATCH v0.2.1: volume do Spotify mostrado no menu (0..150%, passos de 10).
-- E so exibicao: a verdade do audio e o multiplicador do plugin, que anda
-- junto porque ambos usam passos de 10%. Nao e zerado ao trocar de fonte:
-- o plugin tambem mantem o volume enquanto estiver carregado.
local radioCar,radioHash=nil,nil
local radioTimer,radioOn=0,false
local radioVolTimer=0
local clockState={serial=1}
local function clearClock()
 clockState={serial=clockState.serial%1000000+1,status="Aguardando faixa",last=-1,stale=0,log=0}
 sampleWave=nil;peak=0;age=10;excursion=0
 for _,o in ipairs(boxes) do o.floor=0;o.pulse=0;o.flash=0 end
end
local function resetSignal()
 clearClock()
 radioTimer=0;radioOn=false
end
local function follows(o)
 return o.car~=nil and o.car==(radioCar or musicCar)
end
-- v5: folderBeat aceita o beat das duas fontes, porque Spotify e MP3
-- usam musicCar; o plugin emite ms3d:beat no mesmo formato.
local function folderBeat(data)
 if radioCar or not musicCar then return end
 local value=tonumber(type(data)=="table" and data.bass or tostring(data):match("%d+"))
 local w=tonumber(type(data)=="table" and data.wave or tostring(data):match('"wave"%s*:%s*(%d+)'))
 sampleWave=w and (w-10000)/10000 or nil
 if value then age=0;peak=math.clamp(value/10000,0,1) end
end
vise.events.on("ms3d:beat",folderBeat)
local function numberField(data,k)
 if type(data)=="table" then return tonumber(data[k]) end
 return tonumber(tostring(data):match('"'..k..'"%s*:%s*(%d+)'))
end
vise.events.on("glradio:beat",function(data)
 local c=clockState
 if not radioCar or not radioOn or c.stale>.18 or numberField(data,"token")~=c.serial then return end
 local kind=numberField(data,"kind") or 0
 local slot=numberField(data,"slot") or 0
 if c.kind~=kind or c.slot~=slot then
  vise.log(string.format("GL sync track=%s kind=%d slot=%d",tostring(c.track),kind,slot))
 end
 c.kind=kind;c.slot=slot
 if kind==0 or slot==0 then c.status="Sem mapa";peak=0;return end
 c.status=kind==1 and "ID confirmado" or "Duracao unica"
 peak=math.clamp((numberField(data,"bass") or 0)/10000,0,.25)
 age=0
end)
local function radioStatus()
 local c=clockState
 if not radioOn then return "Radio desligada ou sem sinal" end
 local vol=""
 local ok,loud=pcall(call,"AUDIO::_GET_ENTITY_RADIO_LOUDNESS","h->f32",radioCar)
 if ok and type(loud)=="number" then vol=string.format(" | Vol %.0f%%",math.clamp(loud,0,1)*100) end
 return string.format("%s | %.1f s | Pulso %d%%%s",c.status or "Aguardando", (c.pos or 0)/1000,math.min(100,math.floor(peak*800)),vol)
end
local function clockAt(key)
 local id=call("AUDIO::GET_CURRENT_TRACK_SOUND_NAME","i32->i32",key)
 local length=call("AUDIO::_GET_CURRENT_TRACK_DURATION","i32->f32",key)
 local pos=call("AUDIO::_GET_CURRENT_TRACK_TIME","i32->f32",key)
 if not (length>0 and length<=1000000 and pos>=0 and pos<=length+.01) then return nil end
 local scale=length>1500 and 1 or 1000
 return id,math.floor(length*scale+.5),math.floor(pos*scale+.5)
end
local function readRadio(dt)
 if not match(radioCar,{hash=radioHash}) then
  radioCar=nil;resetSignal();say("Carro indisponivel | Fonte: pasta");return
 end
 radioTimer=radioTimer+dt
 if radioTimer<.022 then return end
 local elapsed=radioTimer;radioTimer=0
 if not call("AUDIO::_GET_ENTITY_RADIO_IS_ON","h,b->b",radioCar,false) then
  if radioOn then resetSignal() end
  return
 end
 radioOn=true
 -- PATCH v2 Radio na caixa (2026-12-26): forca o volume da radio do carro
 -- para 1.0 enquanto a fonte Radio esta ativa. O jogo abaixa esse volume
 -- sozinho quando voce sai do carro (0.25/0.75), e e isso que faz o som
 -- sumir fora do carro. Se nao funcionar, o jogo ignora a chamada.
 radioVolTimer=radioVolTimer-elapsed
 if radioVolTimer<=0 then
  radioVolTimer=.5
  local ok,applied=pcall(call,"AUDIO::_SET_ENTITY_RADIO_VOLUME","h,f32,b->b",radioCar,1.0,true)
  if ok and applied then vise.log("GL radio volume 1.0 aplicado") end
 end
 local index=call("AUDIO::_GET_VEHICLE_RADIO_STATION_INDEX","h->i32",radioCar)
 local station=call("AUDIO::_GET_ENTITY_RADIO_STATION","h->i32",radioCar)
 local c=clockState
 if c.station~=station or c.index~=index then
  clearClock();c=clockState;c.station=station;c.index=index
  vise.log(string.format("GL sync station=%d index=%d",station,index))
 end
 local key=c.key or station
 local id,len,pos
 if (key~=0 and key~=-1) or key==index then id,len,pos=clockAt(key) end
 if not id and index>=0 and index<128 and index~=key then
  key=index;id,len,pos=clockAt(index)
 end
 if not id then
  if c.status~="Sem relogio" then vise.log("GL sync sem relogio de faixa") end
  if c.track then clearClock();c=clockState;c.station=station;c.index=index end
  c.status="Sem relogio";c.key=nil;sampleWave=nil;peak=0;age=10;return
 end
 if c.track~=id or c.duration~=len then
  clearClock();c=clockState;c.station=station;c.index=index;c.key=key;c.track=id;c.duration=len
  vise.log(string.format("GL sync key=%d track=%d duration=%d pos=%d",key,id,len,pos))
 end
 if pos==c.last then
  c.stale=c.stale+elapsed
  if c.stale>.18 then
   if c.status~="Relogio parado" then vise.log(string.format("GL sync parado track=%d pos=%d",id,pos)) end
   sampleWave=nil;peak=0;age=10;c.status="Relogio parado"
  end
  return
 end
 if c.last<0 then c.last=pos;c.pos=pos;return end
 if pos<c.last or math.abs(pos-c.last)>math.max(400,elapsed*2000) then
  c.serial=c.serial%1000000+1;sampleWave=nil;peak=0;age=10;excursion=0
 end
 c.last=pos;c.pos=pos;c.stale=0;c.log=c.log+elapsed
 if c.log>1 and not c.kind then c.status="Sem resposta do plugin" end
 if c.log>=8 then
  vise.log(string.format("GL sync track=%d pos=%d %s",id,pos,radioStatus()));c.log=0
 end
 vise.events.emit("glradio:clock",{token=c.serial,track=id,duration=len,pos=pos})
end

local widths={116.3,123.3,136.3,117.3,125.3,135.3,88.3,50.1,50.1,105.3,67.3,129.3,109.3,90.3,113.3,62.7,55.3,86.3,73.9,78.7,60.3,108.3,107.3,78.5,123.3,123.3,133.3,122.3,99.7,139.3,43.0,95.4,68.0,110.2,84.2,50.8,31.0,58.0,58.0}
local shape={
{1.163,0.727,0.513562,-0.023562,0.800218,0.500722,0.26975},
{1.233,0.642172,1.5072,-0.0072,0.848238,0.336802,1.035939},
{1.363,0.785,0.492426,-0.022426,0.937418,0.54051,0.258733},
{1.173,0.791,0.553491,-0.023491,0.807078,0.544626,0.290568},
{1.253,0.862,0.532142,-0.022142,0.861958,0.593332,0.279436},
{1.353,1.074,0.562639,-0.022639,0.930558,0.738764,0.295338},
{0.883,0.524,0.455124,-0.025124,0.608138,0.361464,0.239281},
{0.501,0.628,0.357,-0.023,0.346086,0.432808,0.188126},
{0.501,0.628,0.356,-0.022,0.346086,0.432808,0.187604},
{1.053,0.488,0.459846,-0.023846,0.724758,0.336768,0.241747},
{0.673,0.732,0.497467,-0.027467,0.464078,0.504152,0.261361},
{1.293,0.402,0.420722,-0.020722,0.889398,0.277772,0.221347},
{1.093,0.79,0.518698,-0.024698,0.752198,0.54394,0.272429},
{0.903,0.532,0.462556,-0.024556,0.621858,0.366952,0.24316},
{1.133,0.452,0.436716,-0.021716,0.779638,0.312072,0.229688},
{0.627,0.809,0.463337,-0.025337,0.432522,0.556974,0.243567},
{0.553,0.382,0.409018,-0.019018,0.381758,0.264052,0.215247},
{0.863,0.399,0.459018,-0.019018,0.594418,0.275714,0.241315},
{0.739,0.422,0.428947,-0.018947,0.509354,0.291492,0.225637},
{0.787,0.544,0.508947,-0.018947,0.542282,0.375184,0.267346},
{0.603,0.696,0.531538,-0.021538,0.416058,0.479456,0.279124},
{1.083,0.504,0.561539,-0.021538,0.745338,0.347744,0.294764},
{1.073,0.608,0.484799,-0.019799,0.738478,0.419088,0.254755},
{0.785,0.661,0.494781,-0.022781,0.54091,0.455446,0.259959},
{1.233,0.645012,1.5072,-0.0072,0.848238,0.338282,1.035939},
{1.233,0.642172,1.5072,-0.0072,0.848238,0.336802,1.035939},
{1.333,0.775,0.56129,-0.02129,0.916838,0.53365,0.294634},
{1.223,0.958,0.54487,-0.01987,0.841378,0.659188,0.286073},
{0.997,0.781,0.531278,-0.023278,0.686342,0.537766,0.278988},
{1.393,0.958,0.532953,-0.017953,0.957998,0.659188,0.279859}
}
local function zoom(b) return (b.pct or 100)/100 end
local function dimensions(b)
 local a=shape[b.id]
 return a[1]+(b.cm or 0)*.01,a[2]+(b.hc or 0)*.01,a[3]+(b.dc or 0)*.01
end
local function scale(b)
 local a=shape[b.id]
 local w,h,d=dimensions(b)
 -- Extra space belongs to the cabinet. Keep the baffle and hole centers at factory scale.
 return math.min(1,w/a[1],h/a[2],d/a[3])
end
local function validSize(b)
 local a=shape[b.id]
 local w,h,d=dimensions(b)
 local mx=math.max(w/a[1],h/a[2],d/a[3])
 return math.min(w,h,d)>.19 and scale(b)>=.54 and mx<=math.min(w/a[1],h/a[2],d/a[3])*1.90
end
local function covering(id,c,shell,orig)
 return orig
end
local function panels(b)
 local a=shape[b.id]
 local w,h,d=dimensions(b)
 local s=scale(b)
 local top=deck(b.id)
 local factor=math.max(w/a[1],h/a[2],d/a[3])/1.34
 local pw,ph,pd=a[5]*factor,a[6]*factor,a[7]*factor
 local y0=a[4]*s
 local y1=y0+d
 local z0=0
 local z1=h
 if top then
  y0=y0-(d-a[3]*s)*.5;y1=y0+d
  z1=a[2]*s-.24*h;z0=a[2]*s-h
 else
  y0=y0+.24*d
  z0=-(h-a[2]*s)*.5;z1=z0+h
 end
 local pieces={}
 if (b.fabric or 0)>0 then
  local hash=vise.mm3_64("glskin"..b.fabric)
  local x0=-w*.5-.002
  local ww=w+.004
  y0=y0-(top and .002 or 0)
  y1=y1+.002
  z0=z0-.002
  z1=z1+(top and 0 or .002)
  local dd,hh=y1-y0,z1-z0
  local edge=math.min(ww,dd,hh)
  local nx,ny,nz=math.ceil(ww/edge),math.ceil(dd/edge),math.ceil(hh/edge)
  local function center(span,count,i)
   return edge*.5+(span-edge)*i/math.max(1,count-1)
  end
  for ix=0,nx-1 do
   for iy=0,ny-1 do
    for iz=0,nz-1 do
     local relief=(#pieces%13)*.00004
     table.insert(pieces,{shell=true,hash=hash,name="glskin"..b.fabric,
      x=x0+center(ww,nx,ix),y=y0+center(dd,ny,iy),z=z0+center(hh,nz,iz),factor=(edge+relief)/.4})
    end
   end
  end
  return pieces
 end
 for _,ix in ipairs({-1,1}) do
  for _,iy in ipairs({-1,1}) do
   for _,iz in ipairs({-1,1}) do
    local x=ix*(w-pw)*.5
    local y=iy<0 and y0+pd*.5 or y1-pd*.5
    local z=iz<0 and z0+ph*.5 or z1-ph*.5
    -- Small seam relief keeps parallel faces at different depths.
    local k=(#pieces%4)*.00011
    table.insert(pieces,{shell=true,hash=vise.mm3_64(covering(b.id,b.fabric,true,string.format("glcab%02d",b.id))),x=x-ix*k,y=y-iy*((#pieces%2+math.floor(#pieces/4)*2)*.00011),z=z-iz*math.floor(#pieces/2)*.00011,factor=factor})
   end
  end
 end
 return pieces
end
local function sizesText(b)
 local w,h,d=dimensions(b)
 local p=b.pct or 100
 return string.format("%d%% | L %.1f  A %.1f  P %.1f cm",p,p*w,p*h,p*d)
end
local function drive(dt)
 age=age+dt
 if radioCar then
  local ok,err=pcall(readRadio,dt)
  if not ok then
   radioCar=nil;resetSignal();vise.log("GL radio "..tostring(err));say("Radio indisponivel | Fonte: pasta")
  end
 end
 local goal=enabled and age<.18 and math.clamp((peak-.002)*gains[gain],0,1) or 0
 -- Audio envelope affects only the cone. LED sampling keeps the original peak.
 local step=math.clamp(dt,0,.06)
 if not radioCar and sampleWave then
  if goal==0 or age>.08 then return 0 end
  local v=sampleWave*gains[gain]*.59
  v=v/math.sqrt(1+v*v)
  return v*(v>0 and .010 or .008)
 end
 if excursion<.005 and goal>.03 then phase=0 end
 excursion=excursion+(goal-excursion)*(1-math.exp(-step*(goal>excursion and 54 or 16)))
 if excursion<.002 and goal==0 then excursion=0;phase=0;return 0 end
 phase=(phase+math.min(step*7.5,.24))%1
 local wave=math.sin(phase*math.pi*2)
 return excursion*wave*(wave>0 and .010 or .008)
end

-- Aligned with profiles[voice+1]. The factory cone assembly moves as one piece.
local travel={.88,.90,.76,.84,1,.89,.94,.83,.92,.80,.72,.86,.93,.78,.81,.97,.91,.87,.96}
local function coneTravel(o,c,offset,dt)
 local amount=travel[o.voice+1] or .85
 if c.midrange then amount=.38
 elseif c.radius then amount=amount*math.clamp(c.radius/185,.62,1)
 elseif o.voice==0 then
  if deck(o.id) then amount=o.id==25 and .81 or .66
  elseif o.id==9 then amount=.96
  elseif o.id==30 then amount=.69 end
 end
 local target=math.clamp(offset*amount*math.min(1,scale(o)),-.008,.010)
 if not radioCar and sampleWave and age<.08 then
  c.travel=target
  return math.round(target*10000)/10000
 end
 local previous=c.travel or 0
 local step=math.clamp(dt,0,.05)
 local rate=math.abs(target)>math.abs(previous) and 101 or 65
 local delta=(target-previous)*(1-math.exp(-step*rate))
 local value=previous+math.clamp(delta,-.32*step,.32*step)
 if target==0 and math.abs(value)<.00005 then value=0 end
 c.travel=value
 return math.round(value*10000)/10000
end
-- Positions are stored in metres. Attached objects may inherit the parent transform.
local function anchorScale(b)
 if not b or b.inherits==false then return 1 end
 return b.factor or 1
end
local function pin(b)
 local u=anchorScale(b.parent)
 call("ENTITY::ATTACH_ENTITY_TO_ENTITY","h,h,i32,v3,v3,b,b,b,b,i32->",b.h,b.car,-1,b.x/u,b.y/u,b.z/u,math.rad(b.rx or 0),math.rad(b.ry or 0),math.rad(b.angle or b.rot),false,false,false,false,2)
 b.check=.55
end
local function verifyAnchor(b,dt)
 if b.inherits~=nil or math.abs(b.factor-1)<.005 then return end
 b.settle=(b.settle or .2)-dt
 if b.settle>0 then return end
 b.settle=.12
 local far,dist2=nil,0
 for _,c in ipairs(b.children) do
  if c.fixed then
   local d=c.x*c.x+c.by*c.by+c.bz*c.bz
   if d>dist2 then far,dist2=c,d end
  end
 end
 if not far or dist2<.0025 or not match(b.h,b) or not match(far.h,far) then return end
 local x,y,z=call("ENTITY::GET_ENTITY_COORDS","h,b->v3",b.h,true)
 local a,m,n=call("ENTITY::GET_ENTITY_COORDS","h,b->v3",far.h,true)
 local actual=math.sqrt(((a-x)^2+(m-y)^2+(n-z)^2)/dist2)
 local tol=math.abs(1-1/b.factor)*.3
 local vote=0
 if math.abs(actual-1)<tol then vote=1
 elseif math.abs(actual-1/b.factor)<tol then vote=-1 end
 b.votes=(b.votes or 0)+vote
 if math.abs(b.votes)<3 then return end
 b.inherits=b.votes>0
 if not b.inherits then
  for _,c in ipairs(b.children) do if match(c.h,c) then pin(c) end end
 end
 vise.log("GL anchor | "..labels[b.id].." | inherited="..tostring(b.inherits))
end
local function drop(b)
 if b.children then for _,c in b.children do drop(c) end;b.children={} end
 if match(b.h,b) then
  call("ENTITY::DETACH_ENTITY","h,b,b->",b.h,false,false)
  call("OBJECT::DELETE_OBJECT","buf->",buffer.fromstring(b.h))
 end
end
local function find(b)
 for _,m in {true,false} do
  local h=call("OBJECT::GET_CLOSEST_OBJECT_OF_TYPE","v3,f32,u64,u64,b->h",b.a,b.b,b.c,b.parent and .9 or 1.15,b.hash,0,m)
  if match(h,b) then
   local owned=false
   for _,o in boxes do
    if o.h==h then owned=true end
    for _,c in o.children do if c.h==h then owned=true end end
   end
   if b.parent then for _,c in b.parent.children do if c.h==h then owned=true end end end
   if not owned then return h end
  end
 end
end
local sizes={"a","b","","d","e"}
local widthStep=1
local colors={{255,5,3},{4,44,255},{4,255,34},{162,8,255},{255,7,104},{255,75,2},{0,230,255},{255,242,225}}
local shades={"Vermelho","Azul","Verde","Violeta","Rosa","Laranja","Ciano","Branco"}
local modes={"Desligado","Fixo","Pulso de grave","RGB","Respirar","RGB com grave","Onda RGB","Varredura no grave","Aros no grave","Aros RGB","Aros fixos"}
local layouts
local accents={
 [1]={{-.28,.60},{.28,.60}},[3]={{-.36,.66},{.36,.66}},
 [6]={{-.35,.98},{.35,.98}},[8]={{0,.55}},[9]={{0,.55}},
 [10]={{0,.24}},[11]={{0,.60}},[16]={{.143,.7}},
 [17]={{.17,.19}},[20]={{0,.45}},[21]={{.18,.59},{-.18,.59}},[22]={{0,.25}},
 [23]={{-.44,.207},{.44,.207},{0,.51}},[24]={{-.301,.246},{.301,.246},{0,.57}},
 [27]={{-.31,.55},{.31,.55},{0,.70}},[28]={{0,.39},{0,.88}},
 [29]={{-.353,.225},{.353,.225}},[30]={{-.32,.80},{.32,.80}}
}
local function ringRig(o)
 local points={}
 local top=deck(o.id)
 for _,t in ipairs(layouts[o.id]) do
  local r=t[3]/1000
  local x=-t[1]/1000
  local z=t[2]/1000
  local h=.045+.72*r
  if top then
   table.insert(points,{x,.625+h,z,r*1.68})
  else
   table.insert(points,{x,z,-h,r*1.72})
  end
 end
 return points
end
local function lightRig(o)
 local id=o.id
 local points={}
 if deck(id) then
  for _,y in ipairs({.31,.75,1.19}) do
   for _,x in ipairs({-.285,.285}) do table.insert(points,{x,.765,y,.48}) end
  end
  for _,x in ipairs({-.29,.29}) do table.insert(points,{x,.28,-.115,.47}) end
 else
  for _,t in ipairs(layouts[id]) do
   local r=t[3]/1000
   table.insert(points,{-t[1]/1000,t[2]/1000,-.09-r*.23,math.clamp(r*1.92+.07,.29,.61)})
  end
  for _,t in ipairs(accents[id] or {}) do table.insert(points,{t[1],t[2],-.11,.34}) end
 end
 table.sort(points,function(a,b)
  if a[1]==b[1] then return a[2]+a[3]<b[2]+b[3] end
  return a[1]<b[1]
 end)
 return points
end
local function ledStatus(o)
 say("#"..selected.." "..labels[o.id].." | "..modes[o.mode].." | "..((o.mode==4 or o.mode==6 or o.mode==7 or o.mode==10) and "RGB" or shades[o.tint]).." | "..o.bright.."/5")
end
local function lightValues(o,dt)
 local mode=o.mode
 o.clock=(o.clock+dt*({.5,1,2})[o.speed])%60
 local rgb=colors[o.tint]
 if mode==4 or mode==6 or mode==10 then
  local a=o.clock*math.pi/3
  rgb={}
  for i=1,3 do rgb[i]=math.round(255*math.max(0,math.cos(a-(i-1)*2*math.pi/3))^.8) end
 end
 local power=1
 if mode==3 or mode==6 or mode==8 or mode==9 or mode==10 then
  if not follows(o) then o.flash=0;o.pulse=0;o.floor=0;return rgb,0 end
  local level=if age<.18 then math.clamp((peak-.006)*gains[gain],0,1) else 0
  o.floor+=(level-o.floor)*(1-math.exp(-dt*3))
  o.pulse=math.max(o.pulse*math.exp(-dt*11),math.clamp((level-o.floor*.82)*1.8,0,1))
  power=o.pulse
  if mode==9 or mode==10 then
   local hit=math.clamp((level-.045-o.floor*.7)*2.35,0,1)
   o.flash=math.max((o.flash or 0)*math.exp(-dt*16),hit)
   power=math.clamp(o.flash*1.15,0,1)
  end
 elseif mode==5 then power=.08+.92*(.5-.5*math.cos(o.clock*math.pi*2/3))
 elseif mode==1 then power=0 end
 return rgb,power*({.25,.55,1,1.6,2.4})[o.bright]
end
local function renderLED(o,dt,budget)
 local rgb,level=lightValues(o,dt)
 if level<.015 then return end
 local evx,evy,evz=0,0,0
 local okv,vx,vy,vz=false,nil,nil,nil
 if o.car then
  okv,vx,vy,vz=pcall(call,"ENTITY::GET_ENTITY_VELOCITY","h->v3",o.car)
 end
 if not (okv and type(vx)=="number" and type(vy)=="number" and type(vz)=="number") then
  okv,vx,vy,vz=pcall(call,"ENTITY::GET_ENTITY_VELOCITY","h->v3",o.h)
 end
 if okv and type(vx)=="number" and type(vy)=="number" and type(vz)=="number" then
  local step=math.min(dt or 0,.05)
  evx,evy,evz=vx*step,vy*step,vz*step
 end
 local s=scale(o)*zoom(o)/anchorScale(o)
 if not o.rig then o.rig=lightRig(o) end
 local points=o.rig
 if o.mode>=9 then
  if not o.rings then o.rings=ringRig(o) end
  points=o.rings
  level=level*1.12
 end
 local n=math.min(#points,budget)
 for j=1,n do
  local i=1+math.floor((j-.5)*#points/n)
  local point=points[i]
  local x,y,z=call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS","h,v3->v3",o.h,point[1]*s,point[3]*s,point[2]*s)
  x,y,z=x+evx,y+evy,z+evz
  local col=rgb
  local intensity=level
  if o.mode==7 then
   local a=math.pi*2*(o.clock/3-(i-1)/#points)
   col={}
   for k=1,3 do col[k]=math.round(255*math.max(0,math.cos(a-(k-1)*2*math.pi/3))^.8) end
   intensity=level*(.42+.58*(.5+.5*math.cos(a))^2)
  elseif o.mode==8 then
   local a=math.pi*2*(o.clock*.65-(i-1)/#points)
   intensity=level*(.22+.78*(.5+.5*math.cos(a)))
  end
  call("GRAPHICS::DRAW_LIGHT_WITH_RANGE","v3,i32,i32,i32,f32,f32->",x,y,z,col[1],col[2],col[3],point[4]*s,intensity*1.9*math.min(1,math.sqrt((o.mode>=9 and 12 or 4)/n)))
 end
end
local function leds(dt)
 local count=0
 for _,o in ipairs(boxes) do if o.mode>1 and not o.deleted then count=count+1 end end
 if count==0 then return end
 local budget=math.floor(24/count)
 for _,o in ipairs(boxes) do
  if o.mode>1 and not o.deleted and match(o.h,o) then
   local ok,err=pcall(renderLED,o,dt,budget)
   if not ok then o.mode=1;vise.log("GL LED "..tostring(err));say("Luz indisponivel. Veja vise.log") end
  end
 end
end
local profiles={"Original","Cara Preta 309","Bicho Papao 12","Tornado 15","JL Audio W7","Kicker CompR","Cara Preta 311","Bicho Papao 15","Tornado 18","GL Turbina Azul","GL Gold Flat","GL Violeta","Pioneer Champion","Bomber Upgrade","JBL Club","JL Audio W6","Kicker CompQ","Alpine Type R","Rockford Fosgate Punch"}
layouts={
 {{-235,242,222},{235,242,222}}, {},
 {{-428,330,206},{0,330,206},{428,330,206}},
 {{-264,238,221},{264,238,221},{-396,632,143,1},{396,632,143,1}}, {}, {},
 {{0,262,244}},{{0,279,197}},{{0,279,197}},
 {{-266,244,226},{266,244,226}},{{0,303,277}},
 {{-426,201,182},{0,201,182},{426,201,182}},
 {{-258,262,238},{258,262,238},{-293,657,111,1},{293,657,111,1}},
 {{162,266,236},{-265,354,139,1}},
 {{-337,226,196},{337,226,196},{0,309,115,1}},
 {{0,279,247},{128,667,117,1}},
 {{55,191,158}},{{-198,200,158},{198,200,158}},
 {{164,211,157},{-171,269,120,1}},{{-173,189,157},{173,189,157}},
 {{0,241,193.5},{0,589,91,1}},{{-299,252,193.5},{299,252,193.5}},
 {{-184,207,169},{184,207,169}},{{0,246,211}}
}
layouts[25]={}
layouts[26]={}
for x=-1,1 do for j=0,3 do table.insert(layouts[25],{x*1160/3,213.75+j*357.5,172}) end end
for x=-435,435,290 do for j=0,3 do table.insert(layouts[26],{x,321+j*286,132}) end end
for x=-435,435,290 do for y=178,1322,286 do table.insert(layouts[2],{x,y,132}) end end
for _,x in {-209,209} do for _,z in {223,639} do table.insert(layouts[5],{x,z,202}) end end
for x=-430,430,430 do for _,z in {232,668} do table.insert(layouts[6],{x,z,209}) end end
layouts[27]={{-418,224,190},{0,224,190},{418,224,190}}
layouts[28]={{-370,209,170},{370,209,170},{-370,581,170},{370,581,170}}
layouts[29]={{0,254,218},{-233,645,109,1},{233,645,109,1}}
layouts[30]={}
for _,x in {-491,-164,164,491} do for _,z in {174,492} do table.insert(layouts[30],{x,z,143}) end end
-- Physical outer radius and forward projection relative to nominal radius.
local speakerGeometry={
 {0.97000,0.12400,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.15500,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.07300,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.18000,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.13700,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.12400,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.15500,{118,132,148,166,186,208,233,261,292,327}},
 {0.97000,0.07300,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.08600,{80,91,103,117,133,151,171}},
 {0.91000,0.12200,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.09200,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.14400,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.13400,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.15300,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.10400,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.16700,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.16100,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.14600,{118,132,148,166,186,208,233,261,292,327}},
 {0.91000,0.13000,{118,132,148,166,186,208,233,261,292,327}},
}
local factory={}
shape[31]={0.43,0.43,0.316,0,0.29497999999999996,0.29497999999999996,0.16474976}
layouts[31]={{0,215.0,178}}
factory[31]=6
shape[32]={0.954,0.46,0.34,0,0.654444,0.31556,0.17726240000000001}
layouts[32]={{247,230.0,192},{-173,230.0,192}}
factory[32]=7
shape[33]={0.68,0.36,0.259,0,0.46648,0.24695999999999999,0.13503224}
layouts[33]={{160,180.0,146},{-160,180.0,146}}
factory[33]=4
shape[34]={1.102,0.394,0.287,0,0.755972,0.27028399999999997,0.14963032}
layouts[34]={{354,197.0,162},{0,197.0,162},{-354,197.0,162}}
factory[34]=14
shape[35]={0.842,0.772,0.296,0,0.577612,0.529592,0.15432256}
layouts[35]={{218,203.0,167},{218,569.0,167},{-148,203.0,167},{-148,569.0,167}}
factory[35]=5
shape[36]={0.508,0.84,0.324,0,0.34848799999999996,0.57624,0.16892063999999998}
layouts[36]={{34,220.0,183},{34,620.0,183}}
factory[36]=3
shape[37]={0.31,0.23,0.225,0,0.21266,0.15778,0.117306}
layouts[37]={{0,115,128}}
factory[37]=1
shape[38]={0.58,0.23,0.225,0,0.39788,0.15778,0.117306}
layouts[38]={{135,115,128},{-135,115,128}}
factory[38]=1
shape[39]={0.58,0.42,0.225,0,0.39788,0.28812,0.117306}
layouts[39]={{135,115,128},{135,305,128},{-135,115,128},{-135,305,128}}
factory[39]=1
local matching={[4]=10,[13]=11,[14]=1,[15]=3,[16]=5,[19]=7,[21]=3,[29]=8}
local function plan(b)
 local parts={}
 local s=scale(b)
 local pos=0
 for _,t in layouts[b.id] do
  if t[4] then pos=pos+1 end
  local mini=pos==1 and b.small1 or b.small2
  if b.id>=37 or (t[4] and mini and mini>0) then
   local oval=b.id>=37
   local name=oval and ("gl69"..((b.oval or 0)>0 and b.oval or b.id-36)) or ("glmid"..mini)
   local mid=not oval and mini>=4
   if mid then name="gf"..(mini+16).."auto" end
   local factor=(t[3]*.887-.7)*s/100
   local part={hash=vise.mm3_64(name),name=name,factor=factor,radius=t[3],midrange=true,x=-t[1]*s/1000,y=.010*factor,z=t[2]*s/1000,rx=0}
   do
    part.fixed=true
    local moving=mid and ("gc"..(mini+16).."auto") or (name.."c")
    table.insert(parts,{hash=vise.mm3_64(moving),name=moving,factor=factor,radius=t[3],midrange=true,x=part.x,y=part.y,z=part.z,rx=0})
   end
   table.insert(parts,part)
  else
  local v=t[4] and 9 or (b.voice==0 and (factory[b.id] or matching[b.id] or 1)) or (b.voice>=9 and b.voice+1 or b.voice)
  local geometry=speakerGeometry[v]
  local narrow=b.id>=17 and b.id<=22 and not t[4]
  local target=(t[3]*(narrow and .85 or .887)-.7)*s
  local nominal=target/geometry[1]
  local closest=v==9 and 103 or 208
  local inset=math.max(2*s,geometry[2]*nominal-.055*t[3]*s)/1000
  for _,prefix in ipairs({"gc","gf"}) do
  local name=prefix..v.."auto"
  local top=deck(b.id)
  table.insert(parts,{hash=vise.mm3_64(name),name=name,fixed=prefix=="gf",factor=nominal/closest,radius=t[3],midrange=t[4],x=-t[1]*s/1000,y=top and t[2]*s/1000 or inset,z=top and (.625*s-inset) or t[2]*s/1000,rx=top and -90 or 0})
  end
  end
 end
 local assembled={}
 for j=1,#parts,2 do
  local cone,frame=parts[j],parts[j+1]
  local name=frame.name:gsub("^gf","gr")
  if name==frame.name then name=name.."r" end
  local roll={hash=vise.mm3_64(name),name=name,factor=cone.factor,radius=cone.radius,x=cone.x,y=cone.y,z=cone.z,rx=cone.rx,flex=cone}
  table.insert(assembled,cone)
  table.insert(assembled,roll)
  table.insert(assembled,frame)
 end
 return assembled
end
local function spawnPart(b)
 local c=b.parts[#b.children+1]
 c.factor=c.factor or c.radius and (c.radius*scale(b)/tonumber(c.name:match("r(%d+)$"))) or b.factor
 c.parent=b;c.car=b.h;c.age=0;c.rot=0;c.by=c.y;c.bz=c.z
 for j=0,6 do
  c.a,c.b,c.c=call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS","h,v3->v3",b.h,0,-1.45-j*.55,.55)
  if not find(c) then break end
  if j==6 then drop(b);say("Sem espaco para montar");return end
 end
 if call("VISE::_CREATE_OBJECT","u64,v3,b->i32",c.hash,c.a,c.b,c.c,false)==0 then drop(b);say("Fila ocupada");return end
 pending=c
end

local function report(b)
 say(string.format("#%d %s | XYZ %.0f %.0f %.0f cm | Giro %d %d %d",selected,labels[b.id],100*b.x,100*b.y,100*b.z,b.rx,b.ry,b.rot))
end
local function profile(car,id,slot)
 return "gl12_"..tostring(call("ENTITY::GET_ENTITY_MODEL","h->u64",car)).."_"..id.."_"..slot
end
local function readFit(key)
    local function split_str(s, sep)
        local out = {}
        local start = 1
        while true do
            local i = s:find(sep, start, true)
            if not i then
                out[#out + 1] = s:sub(start)
                break
            end
            out[#out + 1] = s:sub(start, i - 1)
            start = i + 1
        end
        return out
    end
 local ok,raw=pcall(vise.storage.get,key)
 if not ok or type(raw)~="string" then return nil end
 local t=split_str(raw,"|")
 if #t~=5 and #t~=8 and #t~=9 and #t~=13 and #t~=15 and #t~=19 and #t~=20 then return nil end
 for i=1,#t do
  local v=tonumber(t[i])
  if not v or not (math.abs(v)<= ((i==4 or i>5) and 360 or 5)) then return nil end
  t[i]=v
 end
 if not sizes[t[5]] or (t[8] and (math.abs(t[8])>20 or t[8]%1~=0 or (t[8]~=0 and t[5]~=3))) then return nil end
 local cm=t[8] or 0
 if t[5]~=3 then cm=math.sign(t[5]-3)*4 end

 if t[9] and not profiles[t[9]+1] then return nil end
 if #t>=13 then
  for j,maxval in {11,8,5,3} do local v=t[9+j];if v<1 or v>maxval or v%1~=0 then return nil end end
 end
 if #t>=15 and (math.abs(t[14])>20 or math.abs(t[15])>20 or t[14]%1~=0 or t[15]%1~=0) then return nil end
 if t[20] and (t[20]<80 or t[20]>120 or t[20]%1~=0) then return nil end
 if #t>=19 then
  for j,limit in ipairs({6,5,5,3}) do
   local x=t[15+j]
   if x%1~=0 or x<0 or x>limit then return nil end
  end
 end
 return {pct=t[20] or 100,fabric=t[16] or 0,small1=t[17] or 0,small2=t[18] or 0,oval=t[19] or 0,hc=t[14] or 0,dc=t[15] or 0,mode=t[10],tint=t[11],bright=t[12],speed=t[13],voice=t[9] or 0,x=t[1],y=t[2],z=t[3],rot=t[4],size=3,rx=t[6] or 0,ry=t[7] or 0,cm=cm}
end
local function placeBox(b)
 local function clear(x,y,z)
  for _,o in ipairs(boxes) do
   if o.car==b.car and not o.deleted and math.abs(o.y-y)<.60 and math.abs(o.z-z)<.55
    and math.abs(o.x-x)<((widths[o.id]+o.cm)*zoom(o)+(widths[b.id]+b.cm)*zoom(b))*.005+.04 then return false end
  end
  return true
 end
 if b.x and clear(b.x,b.y,b.z) then return end
 for _,dz in ipairs({0,.92,1.84,2.76}) do
  for _,dy in ipairs({0,.70,1.40}) do
   for _,x in ipairs({0,.64,-.64}) do
    if (x==0 or widths[b.id]+b.cm<68) and clear(x,b.y+dy,b.z+dz) then
     b.x,b.y,b.z=x,b.y+dy,b.z+dz
     return
    end
   end
  end
 end
 b.x=nil
end
local function add(old,fit,duplicateVoice,duplicateLight)
 if pending then say("Aguarde a caixa anterior");return end
 if not old and #boxes>=12 then say("Limite de 12 caixas");return end
 local ped=call("PLAYER::PLAYER_PED_ID","->h")
 if not exists(ped) then return end
 local car=if old then old.car else call("PED::GET_VEHICLE_PED_IS_USING","h,b->h",ped,true)
 if not exists(car) then say("Entre no veiculo primeiro");return end
 local slot=old and old.slot or 1
 if not old or old.id~=model then
  slot=1
  local used={}
  for _,o in boxes do if o~=old and o.id==model and o.car==car and not o.deleted then used[o.slot]=true end end
  while used[slot] do slot+=1 end
 end
 local key=profile(car,model,slot)
 if duplicateLight then
  local src=duplicateLight
  fit={x=src.x,y=src.y,z=src.z,size=3,cm=src.cm,hc=src.hc,dc=src.dc,rx=src.rx,ry=src.ry,rot=src.rot}
 else fit=fit or readFit(key) end
 local size=fit and fit.size or 3
 local cm=fit and fit.cm or 0
 local desired=cm
 cm=0
 local suffix=if cm==0 then sizes[size] else "m"..tostring(20+cm)
 local voice=duplicateVoice or (fit and fit.voice) or 0
 local body=if model==9 or model==8 then (cm==0 and "gl15box" or "gb") else names[model]
 local style=duplicateLight or (fit and fit.fabric~=nil and fit) or (old and old.id==model and old) or {}
 body=covering(model,style.fabric,false,body)
 local b={pct=(fit and fit.pct) or style.pct or 100,fabric=style.fabric or 0,small1=style.small1 or 0,small2=style.small2 or 0,oval=style.oval or 0,voice=voice,children={},car=car,id=model,cm=desired,basecm=cm,rx=fit and fit.rx or 0,ry=fit and fit.ry or 0,hash=vise.mm3_64(body..suffix),y=-1.9,z=heights[model],rot=0,age=0,slot=slot,key=key,size=size,old=old}
 if fit then b.x,b.y,b.z,b.rot=fit.x,fit.y,fit.z,fit.rot end

 local light=duplicateLight or (fit and fit.mode and fit) or old or {}
 b.mode=light.mode or 10
 b.tint=light.tint or ({[2]=3,[25]=6,[26]=2,[27]=7,[28]=4,[29]=6,[30]=1})[model] or 1;b.bright=light.bright or 3;b.speed=light.speed or 2
 b.pulse=0;b.floor=0;b.clock=0
 b.hc=fit and fit.hc or 0;b.dc=fit and fit.dc or 0
 if not validSize(b) then say("Medidas fora do limite");return end
 b.modular=b.fabric>0 or b.cm~=0 or b.hc~=0 or b.dc~=0
 b.factor=scale(b)*zoom(b)
 b.parts=plan(b)
 if b.modular then for _,part in ipairs(panels(b)) do table.insert(b.parts,part) end end
 for _,c in b.parts do
  local u=zoom(b)
  c.x,c.y,c.z,c.factor=c.x*u,c.y*u,c.z*u,c.factor*u
  if not call("STREAMING::IS_MODEL_VALID","u64->b",c.hash) then say("Falante indisponivel: "..(c.name or "original"));return end
 end
 if not call("STREAMING::IS_MODEL_VALID","u64->b",b.hash) then say("Modelo indisponivel");return end
 if not old then placeBox(b) end
 if not b.x then say("Sem espaco livre para esta caixa");return end
 for i=0,4 do
  b.a,b.b,b.c=call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS","h,v3->v3",car,b.x,b.y+i*.55-(old and 1.6 or 0),b.z)
  if not find(b) then break end
  if i==4 then say("Mova uma caixa para liberar espaco");return end
 end
 if call("VISE::_CREATE_OBJECT","u64,v3,b->i32",b.hash,b.a,b.b,b.c,false)==0 then say("Fila ocupada");return end
 pending=b;say("Carregando "..labels[b.id])
end
local function abortBuild()
 local p=pending
 pending=nil
 if p then
  if p.parent then pcall(drop,p) end
  pcall(drop,p.parent or p)
 end
end
local function maintain(dt)
 local b=pending
 if b then
  b.age+=dt
  local h=find(b)

  if h then
   b.h=h
   if not exists(b.car) then abortBuild();say("Montagem cancelada. Veiculo indisponivel");return end
   call("ENTITY::SET_ENTITY_COLLISION","h,b,b,b->",h,false,false,false)
   pin(b)
   if b.factor and math.abs(b.factor-1)>.00001 and not pcall(call,"OBJECT::_SET_OBJECT_SCALE","h,f32->",b.h,b.factor) then
    abortBuild()
    say("Escala indisponivel. Caixa nao alterada");return
   end
   if b.parent then
    table.insert(b.parent.children,b)
    b=b.parent;pending=b
   end
   if #b.children<#b.parts then
    if #b.children%10==0 then say(labels[b.id].." | Montando "..#b.children.."/"..#b.parts) end
    spawnPart(b)
    if pending==b then pending=nil end
    return
   end
   local idx=b.old and table.find(boxes,b.old)
   if (b.old and not idx) or not call("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY","h,h->b",b.h,b.car) then
    abortBuild();say("Falha ao fixar a caixa");return
   end
   pending=nil
   if idx then drop(b.old);boxes[idx]=b;selected=idx
   else table.insert(boxes,b);selected=#boxes end
   b.old=nil;confirm=false;report(b)
  elseif b.age>10 then abortBuild();say("Tempo esgotado. Tente outro modelo") end
 end
 local offset=drive(dt)
 for i=#boxes,1,-1 do
  local o=boxes[i]
  if #o.children>0 and not o.deleted then

   verifyAnchor(o,dt)
   local active=o.id~=8 and follows(o)
   local checked=false
   for _,c in o.children do
    local d=0
    if c.flex then
     d=(c.flex.excursion or 0)*.5
    elseif not c.shell and not c.fixed then
     d=coneTravel(o,c,active and offset or 0,dt)
     c.excursion=d
    end
    local y=if deck(o.id) then c.by else c.by-d
    local z=if deck(o.id) then c.bz+d else c.bz
    if y~=c.y or z~=c.z or o.check<=dt then
     if not match(c.h,c) or (not checked and not match(o.h,o)) then o.deleted=true;o.check=0;break end
     checked=true
     if y~=c.y or z~=c.z then c.y=y;c.z=z;pin(c) end
    end
   end
  end
  if o.angle and o.angle~=o.rot and not o.deleted and match(o.h,o) and exists(o.car) then
   local delta=(o.rot-o.angle+180)%360-180
   local lim=math.min(dt,.05)*48
   o.angle=if math.abs(delta)<=lim then o.rot else (o.angle+math.sign(delta)*lim)%360
   pin(o)
  end
  o.check-=dt
  if o.check<=0 then
   if not match(o.h,o) or not exists(o.car) or o.deleted then
    drop(o)
    table.remove(boxes,i);if selected>=i then selected=math.max(1,selected-1) end
    if #boxes==0 then selected=0 end
    confirm=false
   elseif not call("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY","h,h->b",o.h,o.car) then
    say("Falha ao fixar "..labels[o.id]);drop(o);o.deleted=true;o.check=.3
   else o.check=1 end
  end
 end
end

local hiddenCargo={}
local function isAudio(h)
 for _,box in ipairs(boxes) do
  if box.h==h then return true end
  for _,part in ipairs(box.children) do if part.h==h then return true end end
 end
 return false
end
local function restoreCargo(car)
 local remaining={}
 local restored=0
 for h,hash in pairs(hiddenCargo[car]) do
  local ok=pcall(function()
   if exists(h) and match(h,{hash=hash}) and not isAudio(h) then
    call("ENTITY::SET_ENTITY_VISIBLE","h,b->",h,true)
    if not call("ENTITY::IS_ENTITY_VISIBLE","h->b",h) then remaining[h]=hash else restored=restored+1 end
   end
  end)
  if not ok then remaining[h]=hash end
 end
 hiddenCargo[car]=next(remaining) and remaining or nil
 return restored
end

local function locate(car,h)
 local x,y,z=call("ENTITY::GET_ENTITY_COORDS","h,b->v3",h,true)
 return call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS","h,v3->v3",car,x,y,z)
end
local function isVan(car)
 return string.upper(tostring(call("ENTITY::GET_ENTITY_MODEL","h->u64",car)))=="0X96E180FBD7265F71"
end
local function inside(car,u,v,w)
 if isVan(car) then return math.abs(u)<1.05 and v<-.82 and v> -4.4 and w>-.48 and w<1.45 end
 return math.abs(u)<1.08 and v< -1.05 and v> -3.25 and w> -.38 and w<1.2
end
local function inspect(car,h,found,set)
 if h==car or not exists(h) or isAudio(h) or not call("ENTITY::IS_ENTITY_AN_OBJECT","h->b",h) then return end
 local u,v,w=locate(car,h)
 local hash=call("ENTITY::GET_ENTITY_MODEL","h->u64",h)
 local visible=call("ENTITY::IS_ENTITY_VISIBLE","h->b",h)
 local attached=call("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY","h,h->b",h,car)
 local inner=math.abs(u)<.79 and v< -1.34 and v> -2.34 and w> -.09 and w<.74
 if isVan(car) then inner=set~=nil and math.abs(u)<.96 end
 local accept=visible and inside(car,u,v,w) and (attached or (inner and not call("ENTITY::IS_ENTITY_ATTACHED","h->b",h)))
 vise.log(string.format("GL cargo %s xyz %.2f %.2f %.2f attached=%s visible=%s pick=%s",tostring(hash),u,v,w,tostring(attached),tostring(visible),tostring(accept)))
 if accept then found[h]=hash end
end
local function scan(car,filter,found,set)
 local list=call("ITEMSETS::CREATE_ITEMSET","b->i32",true)
 if list<0 or not call("ITEMSETS::IS_ITEMSET_VALID","i32->b",list) then error("Lista indisponivel") end
 local ok,err=pcall(function()
  local x,y,z=call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS","h,v3->v3",car,0,-1.9,.28)
  local n
  if set then
   n=call("PROPSET::_GET_ENTITIES_FROM_PROP_SET","h,i32,u64,b,b->i32",set,list,0,false,false)
  else
   n=call("ENTITY::_GET_ENTITIES_NEAR_POINT","v3,f32,i32,i32->i32",x,y,z,isVan(car) and 3.2 or 1.65,list,filter)
  end
  local total=call("ITEMSETS::GET_ITEMSET_SIZE","i32->i32",list)
  vise.log("GL cargo filter="..filter.." result="..n.." items="..total)
  for i=0,math.min(total,96)-1 do
   local item=call("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET","i32,i32->h",i,list)
   if item then
    local h=item
    if not exists(h) then h=call("MISC::_GET_ENTITY_FROM_ITEM","h->h",item) end
    if exists(h) then inspect(car,h,found,set) else vise.log("GL cargo unresolved "..i) end
   end
  end
 end)
 call("ITEMSETS::DESTROY_ITEMSET","i32->",list)
 if not ok then error(err) end
end
local function vanSets(car,found)
 local count=call("PROPSET::_GET_NUM_VEHICLE_PROP_SETS","h->i32",car)
 vise.log("GL van sets="..count)
 if count<=0 then return end
 if not call("PROPSET::_ARE_VEHICLE_PROP_SETS_LOADED","h->b",car) then return "loading" end
 local seen,used={},0
 for slot=0,7 do
  local set=call("PROPSET::_GET_VEHICLE_PROP_SET","h,i32->h",car,slot)
  if set and vise.native.handle_valid(set) and not seen[set] then
   seen[set]=true
   scan(car,"set"..slot,found,set)
   used=used+1
   if used>=count then break end
  end
 end
end
local cargoTimer=0
local function watchCargo(dt)
 if not next(hiddenCargo) then return end
 cargoTimer=cargoTimer-dt
 if cargoTimer>0 then return end
 cargoTimer=.4
 for car,items in pairs(hiddenCargo) do
  if not exists(car) then restoreCargo(car)
  else
   for h,hash in pairs(items) do
    if not match(h,{hash=hash}) then items[h]=nil
    elseif not inside(car,locate(car,h)) or isAudio(h) then
     call("ENTITY::SET_ENTITY_VISIBLE","h,b->",h,true)
     items[h]=nil
    end
   end
   if not next(items) then hiddenCargo[car]=nil end
  end
 end
end
local function toggleCargo()
 local ped=call("PLAYER::PLAYER_PED_ID","->h")
 if not exists(ped) or not call("PED::IS_PED_IN_ANY_VEHICLE","h,b,b,b->b",ped,false,false,false) then say("Entre no carro primeiro");return end
 local car=call("PED::GET_VEHICLE_PED_IS_USING","h,b->h",ped,true)
 if not exists(car) then say("Carro indisponivel");return end
 if hiddenCargo[car] then
  local n=restoreCargo(car)
  say("Porta-malas | Restaurados: "..n)
  return
 end
 if pending then say("Aguarde a montagem");return end
 local found={}
 vise.log("GL cargo VAN1 car="..tostring(call("ENTITY::GET_ENTITY_MODEL","h->u64",car)))
 scan(car,3,found)
 if not next(found) then scan(car,0,found) end
 if isVan(car) then
  local ok,result=pcall(vanSets,car,found)
  if not ok then vise.log("GL van "..tostring(result)) end
  if result=="loading" and not next(found) then say("Aguarde a carga da van e tente novamente");return end
 end
 if not next(found) then say("Nenhum objeto detectado no porta-malas");return end
 local n=0
 hiddenCargo[car]={}
 for h,hash in pairs(found) do
  hiddenCargo[car][h]=hash
  call("ENTITY::SET_ENTITY_VISIBLE","h,b->",h,false)
  n=n+1
 end
 if n==0 then hiddenCargo[car]=nil end
 say("Porta-malas | Ocultacao solicitada: "..n.." | Repita para restaurar")
end

local musicTimer,musicMode,musicSlot=0,0,-1
local musicLast={}
local musicModes={"Auto","Aberto","Abafado"}
vise.events.on("ms3d:status",function(data)
 local text=type(data)=="table" and data.text or tostring(data):match('"text"%s*:%s*"([^"]+)"')
 -- v5.6: "sounding" do plugin (estado real) — ver comentário acima.
 local snd=type(data)=="table" and data.sounding or tonumber((tostring(data):match('"sounding"%s*:%s*(%d+)') or ""))
 if snd ~= nil then S.box_sounding = (snd == 1) end
 if text and text ~= S.track_text then S.track_text = text; say("MS3D | "..text) end
end)
-- v5.7: aviso do plugin (ms3d:notice) — o plugin desiste da espera de
-- "play" e avisa (ex.: "Spotify nao respondeu..."); o menu mostra via
-- say(), sem tocar no texto da faixa nem no estado Tocar/Pausar.
vise.events.on("ms3d:notice",function(data)
 local text=type(data)=="table" and data.text or tostring(data):match('"text"%s*:%s*"([^"]+)"')
 if text then say("MS3D | "..text) end
end)
-- v0.2.0 (CALÇO NATIVO): comandos do menu nativo (MuseSound3DMenu.asi).
-- O menu emite ms3d:ui_cmd {action="<id>"} e este handler SÓ enfileira
-- na mesma fila do menu .luau (ACT.queue_action) — o tick executa
-- ACT.run_action, com natives permitidas. Nenhuma ação nova aqui: os
-- ids são os mesmos do menu .luau (play_pause, prev, next, stop,
-- refresh_list, album_prev/next, vol_plus/vol_minus, src_spotify/
-- src_pasta, pan_invert). O payload chega como tabela (o host
-- serializa a tabela do C++); a forma string é aceita por segurança
-- (mesmo padrão do handler de ms3d:status, acima).
local ACT -- declarado antes do handler do painel (preenchido mais abaixo)
do
local say_base=say
say=function(s)
 say_base(s)
 if vise.events and vise.events.emit then pcall(vise.events.emit,"ms3d:ui_state",{msg=tostring(s)}) end
end
end
-- (o handler de ms3d:ui_cmd é registrado abaixo, depois de ACT = {},
--  para garantir que ACT.queue_action e as irmãs existam quando o
--  menu C++ enviar o primeiro comando — evitando
--  "attempt to index nil with 'queue_action'" no vise.log)
local function currentRide()
 local ped=call("PLAYER::PLAYER_PED_ID","->h")
 if not exists(ped) or not call("PED::IS_PED_IN_ANY_VEHICLE","h,b,b,b->b",ped,false,false,false) then return nil end
 local car=call("PED::GET_VEHICLE_PED_IS_USING","h,b->h",ped,true)
 if exists(car) then return car end
end
local function musicStop()
 radioCar=nil;resetSignal()
 musicCar=nil
 spotifyBox=nil -- PATCH v3
 musicHash=nil
 vise.events.emit("ms3d:cmd",{action="stop"})
end
local sensorNames={[-1]="Automatico",[0]="Dianteira esq.",[1]="Dianteira dir.",[2]="Traseira esq.",[3]="Traseira dir.",[4]="Capô",[5]="Porta-malas"}
local vanDoors={1,3,5}
local lastSensor="Auto"
local bedMode="auto"
local function bedKey(hash)
 return "gl_bed_"..string.upper(tostring(hash))
end
local function loadBed(hash)
 local ok,v=pcall(vise.storage.get,bedKey(hash))
 if ok and (v=="open" or v=="covered") then return v end
 return "auto"
end
local function bedOpen(car,hash,van,mode)
 if mode=="open" then return true end
 if mode=="covered" or van then return false end
 if string.upper(tostring(hash))=="0X81BDC927EE9C8D03" then return true end
 for _,b in ipairs(boxes) do
  if b.car==car and not b.deleted and deck(b.id) then return true end
 end
 return false
end
local function readOpening(car,slot)
 local good,r=pcall(call,"VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO","h,i32->f32",car,slot)
 if good and type(r)=="number" and r==r and r>=0 and r<=1.01 then return math.clamp(r,0,1) end
 return nil
end
local function opening(car,van,slot)
 if slot==-1 and van then
  local best,which=-1,-1
  for _,i in ipairs(vanDoors) do
   local r=readOpening(car,i)
   if r and r>best then best,which=r,i end
  end
  if best<0 then return 1,"Sem leitura" end
  if best<=.015 then return 0,"Van fechada" end
  return best,sensorNames[which]
 end
 if slot==-1 then slot=5 end
 local r=readOpening(car,slot)
 if not r then return 1,"Sem leitura" end
 return r,sensorNames[slot]
end
-- PATCH Radio na caixa (2026-12-26): spatial() aceita tambem o carro da radio.
local function spatial()
 local car=musicCar or radioCar
 if not car then return end
 local hash=car==musicCar and musicHash or radioHash
 if not match(car,{hash=hash}) then
  if car==musicCar then musicCar=nil;musicHash=nil;spotifyBox=nil;vise.events.emit("ms3d:cmd",{action="stop"})
  else radioCar=nil;resetSignal() end
  return
 end
 local ped=call("PLAYER::PLAYER_PED_ID","->h")
 if not exists(ped) then
  if car==musicCar then musicStop() else radioCar=nil;resetSignal() end
  return
 end
 local px,py,pz=call("ENTITY::GET_ENTITY_COORDS","h,b->v3",ped,true)
 local x,y,z=call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS","h,v3->v3",car,0,-1.9,.35)
 local dx,dy,dz=x-px,y-py,z-pz
 local d=math.sqrt(dx*dx+dy*dy+dz*dz)
 local _,front=call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS","h,v3->v3",car,px,py,pz)
 local rear=math.clamp((-front-1.9)/math.max(1,d),0,1)
 local ok,rx,ry,yaw=pcall(call,"CAMERA::GET_GAMEPLAY_CAM_ROT","i32->v3",2)
 local side=0
 if ok and type(yaw)=="number" then
  -- REGRA DO JUAN (corrigida pelo validador): o yaw do
  -- CAMERA::GET_GAMEPLAY_CAM_ROT JÁ vem em RADIANOS no GTA VI 1.0.2.1
  -- (o validador avisa "radians-treated-as-degrees" se converter com
  -- math.rad; o log da Fase 0 também diz "camera rotations are radians").
  -- O original usava yaw direto — certo nas unidades. O mod do amigo
  -- aplicou math.rad achando que era grau, e o Juan ouve os lados
  -- INVERTIDOS lá — coerente com a conversão errada. NÃO converter.
  -- Se os lados saírem invertidos no teste real, o problema é o SINAL
  -- da fórmula (não as unidades): ligue "Inverter lados (som)" no menu.
  side=(dx*math.cos(yaw)+dy*math.sin(yaw))/math.max(2,d)
  if S.pan_invert then side=-side end
 end
 local ratio=0
 if musicMode==0 then
  local van=string.upper(tostring(hash))=="0X96E180FBD7265F71"
  if musicSlot==-1 and bedOpen(car,hash,van,bedMode) then
   -- v5.15 (Fase 3.16): a cacamba ABERTA nao fecha a caixa — a tampa
   -- traseira e so uma paredinha baixa atras e o som sai para o ceu
   -- aberto. O angulo AO VIVO da tampa (porta 5) NAO dirige mais o
   -- abafamento: a v5.2 confundiu a LEITURA do sensor com o RATIO —
   -- tampa fechada (0%) -> ratio 0 -> abafado, o que nao faz sentido
   -- numa picape (o log da v0.3.15 mostrava tampa=0% em 14 linhas
   -- com a caixa na cacamba, e o Juan ouviu o som abafado — mesmo
   -- com "Cacamba aberta | Salvo" no menu). A % da tampa continua
   -- sendo LIDA e mostrada no sensor, so nao abafa o som. A cacamba
   -- COBERTA nao passa por aqui (bedOpen devolve falso com bedMode
   -- "covered") e o porta-malas fechado continua abafando pelo ramo
   -- opening() — o que funciona perfeitamente.
   ratio=1
   local lid_live=readOpening(car,5)
   if lid_live then lastSensor="Cacamba aberta (tampa "..math.floor(lid_live*100+.5).."%)"
   else lastSensor="Cacamba aberta" end
  else
   ratio,lastSensor=opening(car,van,musicSlot)
  end
 elseif musicMode==1 then ratio=1;lastSensor="Aberto manual"
 else lastSensor="Abafado manual" end
 local opened=math.clamp((ratio-.015)*1.35,0,1)
 musicLast={inside=(currentRide()==car and 1 or 0),distance=math.floor(d*100+.5),lid=math.floor(opened*100+.5),pan=math.floor(side*85),rear=math.floor(rear*100),source=(spotifyBox and "spotify" or "mp3")}
 -- v5: ms3d:car é só espacial — sem cmd. A rádio NÃO emite ms3d:car
 -- (o pulso dela vem do GraveLivreRadio via glradio:beat); o plugin
 -- ativa a fonte do quadro (mp3/spotify) e desliga por timeout.
 if car==musicCar then vise.events.emit("ms3d:car",musicLast) end
end

local function musicUpdate(dt)
 if not musicCar and not radioCar then return end
 musicTimer=musicTimer-dt
 if musicTimer<=0 then musicTimer=.045;spatial() end
end

local locks={}
local doorTimer=0
local doorNames={"Dianteira esquerda","Dianteira direita","Traseira esquerda","Traseira direita","Capô","Porta-malas"}
local function keep(car,id,on)
 return pcall(call,"VEHICLE::_SET_VEHICLE_DOOR_KEEP_OPEN","h,i32,b->",car,id,on)
end
local function releaseAll()
 for car,state in pairs(locks) do
  if match(car,state) then
   for id in pairs(state.parts) do keep(car,id,false) end
  end
 end
 locks={}
end
local function openDoor(car,id,instant)
 call("VEHICLE::SET_VEHICLE_DOOR_OPEN","h,i32,b,b->",car,id,false,instant)
end
local function doorAction(n)
 if n==119 then releaseAll();say("Todas as travas liberadas");return end
 local car=currentRide()
 if not car then say("Entre no veiculo primeiro");return end
 local id=math.floor((n-120)/4)
 local mode=(n-120)%4
 local name=doorNames[id+1]
 local state=locks[car]
 if state and not match(car,state) then locks[car]=nil;state=nil end
 local ok,has=pcall(call,"VEHICLE::_DOES_VEHICLE_HAVE_DOOR","h,i32->b",car,id)
 if mode~=3 and ok and has==false then say(name.." | Indisponivel neste veiculo");return end
 if mode==0 then
  openDoor(car,id,false)
  state=state or {hash=call("ENTITY::GET_ENTITY_MODEL","h->u64",car),parts={}}
  state.parts[id]={wait=.8,failed=0}
  locks[car]=state
  keep(car,id,true)
  say(name.." | Trava aberta ativada")
  return
 end
 if state and state.parts[id] then
  keep(car,id,false);state.parts[id]=nil
  if not next(state.parts) then locks[car]=nil end
 end
 if mode==1 then openDoor(car,id,false);say(name.." | Abrir sem trava")
 elseif mode==2 then call("VEHICLE::SET_VEHICLE_DOOR_SHUT","h,i32,b->",car,id,false);say(name.." | Fechar")
 else say(name.." | Trava liberada") end
end
local function watchDoors(dt)
 if not next(locks) then return end
 doorTimer=doorTimer+dt
 if doorTimer<.075 then return end
 local elapsed=doorTimer;doorTimer=0
 for car,state in pairs(locks) do
  if not match(car,state) then locks[car]=nil
  else
   for id,item in pairs(state.parts) do
    item.wait=item.wait-elapsed
    if item.wait<=0 then
     local ok,r=pcall(call,"VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO","h,i32->f32",car,id)
     if ok and type(r)=="number" and r<.88 then
      item.failed=r<.01 and item.failed+1 or 0
      if item.failed>=8 then
       keep(car,id,false);state.parts[id]=nil;say(doorNames[id+1].." | Sem resposta, trava liberada")
      else
       pcall(openDoor,car,id,true);keep(car,id,true)
       item.wait=r<.01 and .32 or .12
      end
     else item.failed=0 end
    end
   end
   if not next(state.parts) then locks[car]=nil end
  end
 end
end

local choice=nil
local function chooseBox(id)
 choice=nil
 if pending then say("Aguarde a montagem");return end
 local car=currentRide()
 if not car then say("Entre no veiculo primeiro");return end
 local target=nil
 for i,o in ipairs(boxes) do
  if o.car==car and not o.deleted and match(o.h,o) then
   target=i
   if i==selected then break end
  end
 end
 model=id
 if not target then add();return end
 selected=target
 local old=boxes[target]
 choice={car=car,id=id,old=old,hash=call("ENTITY::GET_ENTITY_MODEL","h->u64",car)}
 local msg="[CAIXA] "..labels[id].." | Atual #"..target.." "..labels[old.id]
 say(msg)
end
local function finishChoice(n)
 local q=choice
 choice=nil
 if n==118 then say("Escolha cancelada");return end
 if not q then say("Escolha o modelo primeiro");return end
 if pending or currentRide()~=q.car or not match(q.car,q) then say("Veiculo mudou ou montagem em curso");return end
 local b=q.old
 if boxes[selected]~=b or b.deleted or not match(b.h,b) then say("Selecao mudou. Escolha o modelo novamente");return end
 model=q.id
 if n==116 then add();return end
 add(b,{x=b.x,y=b.y,z=b.z,rot=b.rot,rx=b.rx,ry=b.ry,size=3,cm=0})
end

local function changeWhole(b,n)
 local pct=math.clamp((b.pct or 100)+(n==194 and 1 or -1),80,120)
 if n==196 then pct=100 end
 if pct==(b.pct or 100) then say(sizesText(b));return end
 local ratio=pct/(b.pct or 100)
 local saved={}
 for _,c in ipairs(b.children) do
  if not match(c.h,c) then say("Peca indisponivel");return end
  saved[c]={c.x,c.by,c.bz,c.factor,c.y,c.z}
 end
 local original=b.factor
 local ok=pcall(function()
  b.factor=scale(b)*pct/100
  call("OBJECT::_SET_OBJECT_SCALE","h,f32->",b.h,b.factor)
  for _,c in ipairs(b.children) do
   c.x,c.by,c.bz,c.factor=c.x*ratio,c.by*ratio,c.bz*ratio,c.factor*ratio
   c.y,c.z=c.by,c.bz
   pin(c)
   call("OBJECT::_SET_OBJECT_SCALE","h,f32->",c.h,c.factor)
  end
 end)
 if not ok then
  b.factor=original
  pcall(call,"OBJECT::_SET_OBJECT_SCALE","h,f32->",b.h,original)
  for c,t in pairs(saved) do
   c.x,c.by,c.bz,c.factor,c.y,c.z=t[1],t[2],t[3],t[4],t[5],t[6]
   pcall(pin,c);pcall(call,"OBJECT::_SET_OBJECT_SCALE","h,f32->",c.h,c.factor)
  end
  say("Falha na escala");return
 end
 b.settle=.2;b.votes=0
 b.pct=pct
 say(sizesText(b))
end

local function changeSize(b,n)
 if n==145 then say(sizesText(b).." | Passo "..widthStep.." cm");return end
 local nextSize={id=b.id,fabric=b.fabric,cm=b.cm,hc=b.hc,dc=b.dc}
 if n==27 then nextSize.cm,nextSize.hc,nextSize.dc=0,0,0
 else
  local field=(n==23 or n==24) and "cm" or (n==146 or n==147) and "hc" or "dc"
  local delta=(n==23 or n==146 or n==148) and -widthStep or widthStep
  nextSize[field]=math.clamp(nextSize[field]+delta,-20,20)
 end
 if not validSize(nextSize) then say("Limite de encaixe | "..sizesText(b));return end
 if nextSize.cm==b.cm and nextSize.hc==b.hc and nextSize.dc==b.dc then say(sizesText(b));return end
 local hasShell=b.modular
 if not hasShell or b.fabric>0 or n==27 then
  model=b.id
  add(b,{x=b.x,y=b.y,z=b.z,rot=b.rot,rx=b.rx,ry=b.ry,size=3,cm=nextSize.cm,hc=nextSize.hc,dc=nextSize.dc,voice=b.voice})
  return
 end
 local newPanels=panels(nextSize)
 local ratio=scale(nextSize)/scale(b)
 local state={}
 local function save(o)
  state[o]={x=o.x,y=o.y,z=o.z,by=o.by,bz=o.bz,factor=o.factor}
 end
 save(b)
 for _,c in ipairs(b.children) do
  if not match(c.h,c) then say("Peca indisponivel");return end
  save(c)
 end
 local ok,err=pcall(function()
  if ratio~=1 then
   b.factor=scale(nextSize)*zoom(b)
   call("OBJECT::_SET_OBJECT_SCALE","h,f32->",b.h,b.factor)
  end
  local i=0
  for _,c in ipairs(b.children) do
   if c.shell then
    i=i+1
    local t=newPanels[i]
    c.x,c.by,c.bz,c.factor=t.x*zoom(b),t.y*zoom(b),t.z*zoom(b),t.factor*zoom(b)
   elseif ratio~=1 then
    c.x,c.by,c.bz,c.factor=c.x*ratio,c.by*ratio,c.bz*ratio,c.factor*ratio
   end
   if c.shell or ratio~=1 then
    c.y,c.z=c.by,c.bz
    pin(c)
    call("OBJECT::_SET_OBJECT_SCALE","h,f32->",c.h,c.factor)
   end
  end
  assert(i==8)

 end)
 if not ok then
  b.factor=state[b].factor
  pcall(call,"OBJECT::_SET_OBJECT_SCALE","h,f32->",b.h,b.factor)
  for o,t in pairs(state) do
   o.x,o.y,o.z,o.by,o.bz,o.factor=t.x,t.y,t.z,t.by,t.bz,t.factor
   pcall(pin,o);pcall(call,"OBJECT::_SET_OBJECT_SCALE","h,f32->",o.h,o.factor)
  end
  vise.log(tostring(err));say("Falha ao ajustar");return
 end
 b.cm,b.hc,b.dc=nextSize.cm,nextSize.hc,nextSize.dc
 say(sizesText(b))
end

-- ===========================================================================
-- Ações diretas da v4 (Fase 2 + painel original)
--
-- O v3 recebia NÚMEROS de menu (0-205) do LivreAuto.asi e os roteava em
-- command(n)/musicAction(n). No MuseSound3D não há .asi de menu: o menu da
-- Fase 1 chama ACT.queue_action(id) — seguro em callback de UI, só enfileira —
-- e o tick executa ACT.run_action(id), onde natives são permitidas.
-- As funções abaixo são os braços do command(n) original, extraídos 1 a 1
-- (mesma lógica, sem o número): vozes, médios, ovais, acabamento, LEDs,
-- portas, carga, diagnóstico, escolha de modelo (chooseBox/finishChoice).
-- ===========================================================================

ACT = {}

function ACT.queue_action(id, data)
    if #S.pending_actions >= 16 then
        table.remove(S.pending_actions, 1)
    end
    table.insert(S.pending_actions, { id = id, data = data })
end

-- Handler de comandos do menu nativo (C++). Registrado AQUI, depois de
-- ACT = {} e de ACT.queue_action, para garantir que o motor de som já
-- existe quando o primeiro ms3d:ui_cmd chegar (evita o erro
-- "attempt to index nil with 'queue_action'" no vise.log).
vise.events.on("ms3d:ui_cmd",function(data)
 local action=type(data)=="table" and data.action or tostring(data):match('"action"%s*:%s*"([^"]+)"')
 if not action or action=="" then return end
 if action=="pan_invert" then
  -- só estado (o spatial lê S.pan_invert a cada frame) + persiste.
  S.pan_invert = not S.pan_invert
  storage_set("ms3d_pan_invert", S.pan_invert)
  say("Inverter lados (som) | "..(S.pan_invert and "ligado" or "desligado"))
  return
 end
 local ARGS={pick_model={"model"},dim={"n"},scale={"n"},set_voice={"voice"},set_small={"slot","val"},set_oval={"val"},set_fabric={"fabric"},set_led_mode={"mode"},set_led_tint={"tint"},led_bright={"dir"},door={"door","mode"},sensor_set={"kind"}}
 local parts={}
 for p in string.gmatch(action,"[^:]+") do parts[#parts+1]=p end
 local id=parts[1]
 if id=="connect" then
  -- conecta a fonte e já manda tocar (mesma fila, em ordem)
  ACT.queue_action(parts[2]=="pasta" and "src_pasta" or "src_spotify")
  ACT.queue_action("play")
  return
 end
 if id=="sel" then ACT.select_box(tonumber(parts[2]) or 1);return end
 if id=="move" then
  if not ACT.selected_box() then say("Adicione uma caixa primeiro");return end
  ACT.sync_pos_from_box()
  local key=({x="pos_x",y="pos_y",z="pos_z",rot="rot",rx="rx",ry="ry"})[parts[2]]
  if key then S[key]=(S[key] or 0)+(tonumber(parts[3]) or 0);S.pos_dirty=true end
  return
 end
 local data={}
 for i,name in ipairs(ARGS[id] or {}) do data[name]=tonumber(parts[i+1]) or parts[i+1] end
 ACT.queue_action(id,data)
end)

-- --- utilidades ------------------------------------------------------------

function ACT.selected_box()
    local b = boxes[selected]
    if b and not b.deleted then
        return b
    end
    return nil
end

-- Seleção de caixa (estado puro — seguro em callback de UI).
function ACT.sync_pos_from_box()
    local b = ACT.selected_box()
    if not b then
        return
    end
    S.pos_x, S.pos_y, S.pos_z = b.x or 0, b.y or -1.9, b.z or 0.35
    S.rot = b.rot or 0
    S.rx, S.ry = b.rx or 0, b.ry or 0
    S.scale_pct = b.pct or 100
    S.pos_box = b
end

function ACT.select_box(dir)
    if #boxes == 0 then
        say("Adicione uma caixa primeiro")
        return
    end
    selected = (selected - 1 + dir) % #boxes + 1
    local b = boxes[selected]
    say("#" .. selected .. "/" .. #boxes .. "  " .. labels[b.id] .. " / " .. profiles[b.voice + 1])
    ACT.sync_pos_from_box()
end

function ACT.select_box_idx(idx)
    if #boxes == 0 or not boxes[idx] then
        say("Adicione uma caixa primeiro")
        return
    end
    selected = idx
    local b = boxes[selected]
    say("#" .. selected .. "/" .. #boxes .. "  " .. labels[b.id] .. " / " .. profiles[b.voice + 1])
    ACT.sync_pos_from_box()
end

-- --- vínculo / fonte --------------------------------------------------------
function ACT.link_current_car()
    local car = currentRide()
    if not car then
        say("Entre no carro para vincular o som")
        return nil
    end
    musicCar = car
    musicHash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
    bedMode = loadBed(musicHash)
    return car
end

-- Vincular (v3 n==93): com a rádio ativa, vincula sem matá-la; sem rádio,
-- (re)vincula e reseta o relógio da rádio como o original fazia.
function ACT.link_action()
    if radioCar then
        local car = currentRide()
        if not car then
            say("Entre no carro para vincular o som")
            return
        end
        musicCar = car
        musicHash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
        bedMode = loadBed(musicHash)
        spatial()
        say("Som vinculado | Radio do carro mantida")
        return
    end
    local car = currentRide()
    if not car then
        say("Entre no carro para vincular o som")
        return
    end
    if car ~= musicCar then
        musicSlot = -1
        musicMode = 0
    end
    resetSignal()
    musicCar = car
    musicHash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
    bedMode = loadBed(musicHash)
    spatial()
    say("Som vinculado ao carro atual")
end

function ACT.src_set_pasta()
    radioCar = nil
    resetSignal()
    if spotifyBox then
        spotifyBox = nil
        vise.events.emit("ms3d:cmd", { action = "stop" })
    end
    S.fonte = "pasta"
    S.manual_src = true
    if not musicCar then
        if not ACT.link_current_car() then
            return
        end
    end
    spatial()
    say("Fonte: Pasta (MP3 / Pendrive) — use Tocar para iniciar")
    save_later()
end

function ACT.src_set_spotify()
    local car = currentRide()
    if not car then
        say("Entre no carro primeiro")
        return
    end
    musicStop()
    musicCar = car
    musicHash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
    bedMode = loadBed(musicHash)
    spotifyBox = true
    S.fonte = "spotify"
    S.manual_src = true
    spatial()
    say("Fonte | Spotify")
    save_later()
end

function ACT.src_status()
    if spotifyBox then
        say(string.format("Spotify | %s %d%% | %.1f m",
            musicLast.inside == 1 and "Cabine" or "Exterior",
            musicLast.lid or 100, (musicLast.distance or 0) / 100))
    elseif radioCar then
        say(radioStatus())
    else
        say("Pendrive | " .. (age < .18 and "Player conectado" or "Sem reproducao"))
    end
end

-- --- mídia / volume ---------------------------------------------------------
-- v5.1: Tocar e Pausar são botões SEPARADOS, com noção de estado — o
-- toggle cego ("Pausar/Retomar" mandando a tecla de mídia sem saber se o
-- Spotify estava tocando) é o que fazia o "tocar no carro não despausar"
-- e o som "voltar sozinho". O plugin (ms3d:spotify_cmd play/pause) só
-- envia a tecla quando o estado real difere do desejado; MP3 usa
-- ms3d:cmd play/pause absolutos. Rádio -> aviso (a rádio é do jogo,
-- não pausa por aqui). O protocolo antigo, com cmd numérico (1/2/3),
-- morreu com o GraveLivreMusic.asi.
function ACT.media_cmd(kind)
    if spotifyBox then
        vise.events.emit("ms3d:spotify_cmd", { cmd = kind })
        say("Spotify | " .. (kind == "play" and "Tocar" or kind == "pause" and "Pausar" or kind == "prev" and "Faixa anterior" or "Proxima faixa"))
        if kind == "play" then
            S.playing = true
        elseif kind == "pause" then
            S.playing = false
        end
        return
    end
    if radioCar then
        say("A radio e do jogo — pause/troca de faixa no volante")
        return
    end
    if not musicCar then
        if not ACT.link_current_car() then
            return
        end
    end
    vise.events.emit("ms3d:cmd", { action = kind })
    if kind == "play" then
        S.playing = true
    elseif kind == "pause" then
        S.playing = false
    end
    say(kind == "play" and "Pendrive | Tocar" or kind == "pause" and "Pendrive | Pausar" or kind == "prev" and "Pendrive | Faixa anterior" or "Pendrive | Proxima faixa")
end

function ACT.stop_source()
    musicStop()
    S.playing = false
    say("Parado | Fonte desligada")
end

-- Volume (tick): S.volume é o alvo (0..150, passos de 10). O plugin só
-- aceita +/- 10% por comando ("vol+"/"vol-"), então o tick emite até 3
-- comandos por frame até alcançar o alvo — e se auto-corrige se o volume
-- real estiver diferente do mostrado. O volume é UM só para as duas
-- fontes (Spotify e MP3 compartilham o user_volume do DSP).
function ACT.apply_volume()
    if S.volume == S.vol_applied then
        return
    end
    if not musicCar then
        return
    end
    local diff = S.volume - S.vol_applied
    local steps = math.floor(math.abs(diff) / 10 + 0.5)
    if steps == 0 then
        S.vol_applied = S.volume
        return
    end
    steps = math.min(steps, 3)
    local action = diff > 0 and "vol+" or "vol-"
    for _ = 1, steps do
        vise.events.emit("ms3d:cmd", { action = action })
    end
    S.vol_applied = S.vol_applied + (diff > 0 and steps * 10 or -steps * 10)
end

-- --- posição / escala / dimensões (tick) ------------------------------------
function ACT.apply_pos()
    if not S.pos_dirty then
        return
    end
    S.pos_dirty = false
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        return
    end
    b.x = math.clamp(S.pos_x, -5, 5)
    b.y = math.clamp(S.pos_y, -5, 5)
    b.z = math.clamp(S.pos_z, -5, 5)
    b.rot = S.rot % 360
    b.rx = math.clamp(S.rx, -180, 180)
    b.ry = math.clamp(S.ry, -180, 180)
    pin(b)
    report(b)
end

function ACT.apply_bed()
    if not S.bed_dirty then
        return
    end
    S.bed_dirty = false
    local car = currentRide() or musicCar or radioCar
    if not car then
        return
    end
    local hash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
    local value = BED_VALUES[S.bed_mode]
    local ok, stored = pcall(vise.storage.set, bedKey(hash), value)
    if not ok or stored == false then
        say("Falha ao salvar sensor")
        return
    end
    bedMode = value
    if car == musicCar or car == radioCar then
        musicSlot = -1
        musicMode = 0
        spatial()
    end
    say(BED_MODES[S.bed_mode] == "Aberta" and "Cacamba aberta | Salvo"
        or BED_MODES[S.bed_mode] == "Fechada" and "Cacamba coberta | Salvo"
        or "Automatico | Salvo")
end

-- --- sensor / abafamento ------------------------------------------------------
-- Sensor de abertura (v3 n==96/198-203/197/204/205). kind: "auto" (sensor
-- automático por veículo), "open" (caçamba aberta), "covered" (caçamba
-- coberta) ou número 0-5 (porta: 0 dianteira esq., 1 dianteira dir.,
-- 2 traseira esq., 3 traseira dir., 4 capô, 5 porta-malas).
function ACT.sensor_set(kind)
    if kind == "auto" then
        musicSlot = -1
        musicMode = 0
        if musicCar or radioCar then
            spatial()
        end
        say("Sensor automatico")
        return
    end
    if kind == "open" or kind == "covered" then
        local car = currentRide() or musicCar or radioCar
        if not car or not exists(car) then
            say("Entre no veiculo primeiro")
            return
        end
        local hash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
        local value = kind
        local ok, stored = pcall(vise.storage.set, bedKey(hash), value)
        if not ok or stored == false then
            say("Falha ao salvar sensor")
            return
        end
        if car == musicCar or car == radioCar then
            musicSlot = -1
            musicMode = 0
            bedMode = value
            spatial()
        else
            bedMode = value
        end
        say(kind == "open" and "Cacamba aberta | Salvo" or "Cacamba coberta | Salvo")
        return
    end
    musicSlot = kind
    musicMode = 0
    if musicCar or radioCar then
        spatial()
    end
    say("Sensor | " .. sensorNames[musicSlot])
end

-- Modo de abafamento (v3 n==94): cicla Auto -> Aberto -> Abafado.
function ACT.abafamento_cycle()
    musicMode = (musicMode + 1) % 3
    say("Som externo | " .. musicModes[musicMode + 1])
end

-- Combina os toggles da Fase 1 no musicMode do v3 (estado puro — seguro em
-- callback de UI): som externo off -> abafado (2); on + sensor on -> auto
-- (0); on + sensor off -> aberto (1). O spatial() de 45 ms aplica sozinho.
function ACT.apply_audio_mode()
    if not S.som_externo then
        musicMode = 2
    elseif S.sensor then
        musicMode = 0
    else
        musicMode = 1
    end
end

-- --- encaixe ------------------------------------------------------------------
function ACT.save_fit_action()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    local ok, v = pcall(vise.storage.set, b.key, string.format("%.4f|%.4f|%.4f|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d",
        b.x, b.y, b.z, b.rot, b.size, b.rx, b.ry, b.cm, b.voice, b.mode, b.tint, b.bright, b.speed, b.hc, b.dc,
        b.fabric or 0, b.small1 or 0, b.small2 or 0, b.oval or 0, b.pct or 100))
    say(ok and v ~= false and ("Encaixe salvo | " .. labels[b.id] .. " #" .. b.slot) or "Falha ao salvar")
end

function ACT.load_fit_action()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    local fit = readFit(b.key)
    if not fit then
        say("Sem encaixe salvo")
        return
    end
    if fit.pct == b.pct and fit.size == b.size and fit.cm == b.cm and fit.hc == b.hc and fit.dc == b.dc
        and fit.voice == b.voice and fit.fabric == b.fabric and fit.small1 == b.small1
        and fit.small2 == b.small2 and fit.oval == b.oval then
        if fit.mode then
            b.mode, b.tint, b.bright, b.speed = fit.mode, fit.tint, fit.bright, fit.speed
        end
        b.x, b.y, b.z, b.rot, b.angle, b.rx, b.ry = fit.x, fit.y, fit.z, fit.rot, fit.rot, fit.rx, fit.ry
        pin(b)
        report(b)
    else
        model = b.id
        add(b, fit)
    end
end

function ACT.restore_pos_action()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    b.x = 0
    b.y = -1.9
    b.z = heights[b.id]
    b.rot = 0
    b.angle = 0
    b.rx = 0
    b.ry = 0
    pin(b)
    ACT.sync_pos_from_box()
    report(b)
end

-- --- caixas: adicionar / remover / duplicar -----------------------------------
function ACT.add_vehicle_action()
    if pending then
        say("Aguarde a caixa anterior")
        return
    end
    if #boxes >= 12 then
        say("Limite de 12 caixas")
        return
    end
    add()
end

function ACT.remove_one_action()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    if pending then
        say("Aguarde a montagem")
        return
    end
    if confirm == b then
        drop(b)
        b.deleted = true
        b.check = .3
        confirm = false
        say("Caixa #" .. selected .. " removida")
    else
        confirm = b
        S.confirmLeft = 4
        say("Confirme em 4 s para excluir #" .. selected .. " (aperte Excluir de novo)")
    end
end

function ACT.remove_all_action()
    if pending then
        say("Aguarde a montagem")
        return
    end
    if #boxes == 0 then
        say("Nenhuma caixa para remover")
        return
    end
    for _, b in ipairs(boxes) do
        if not b.deleted then
            drop(b)
            b.deleted = true
        end
    end
    selected = 0
    confirm = false
    say("Removendo todas as caixas...")
end

function ACT.duplicate_action()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    if pending then
        say("Aguarde a montagem")
        return
    end
    model = b.id
    add(nil, nil, b.voice, b)
end

-- --- alto-falantes / acabamento / LEDs -----------------------------------------
function ACT.rebuild_with(b, fit)
    model = b.id
    add(b, fit)
end

function ACT.base_fit(b)
    return { x = b.x, y = b.y, z = b.z, rot = b.rot, rx = b.rx, ry = b.ry, size = 3,
        cm = b.cm, hc = b.hc, dc = b.dc, voice = b.voice, pct = b.pct,
        fabric = b.fabric, small1 = b.small1, small2 = b.small2, oval = b.oval }
end

function ACT.set_voice_action(voice)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    if b.id >= 37 then
        say("Use Alto-falantes > Ovais 6x9")
        return
    end
    if b.voice == voice then
        report(b)
        return
    end
    local f = ACT.base_fit(b)
    f.voice = voice
    ACT.rebuild_with(b, f)
end

function ACT.set_small_action(slot, val)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    local count = 0
    for _, t in ipairs(layouts[b.id]) do
        if t[4] then
            count = count + 1
        end
    end
    if count < slot then
        say("Esta caixa tem " .. count .. " encaixe(s) de medio")
        return
    end
    local f = ACT.base_fit(b)
    f["small" .. slot] = val
    ACT.rebuild_with(b, f)
end

function ACT.set_oval_action(val)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    if b.id < 37 then
        say("Escolha uma caixa 6x9 primeiro")
        return
    end
    local f = ACT.base_fit(b)
    f.oval = val
    ACT.rebuild_with(b, f)
end

function ACT.set_fabric_action(fabric)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    local f = ACT.base_fit(b)
    f.fabric = fabric
    ACT.rebuild_with(b, f)
end

-- LEDs (efeitos/modos 1-11, cores 1-8, brilho 1-5, velocidade 1-3).
function ACT.set_led_mode(mode)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    b.mode = mode
    ledStatus(b)
end

function ACT.set_led_tint(tint)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    b.tint = tint
    if b.mode == 4 or b.mode == 7 or b.mode == 1 then
        b.mode = 2
    elseif b.mode == 6 then
        b.mode = 3
    elseif b.mode == 10 then
        b.mode = 9
    end
    ledStatus(b)
end

function ACT.led_bright(dir)
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    b.bright = math.max(1, math.min(5, b.bright + dir))
    ledStatus(b)
end

function ACT.led_speed()
    local b = ACT.selected_box()
    if not b or not match(b.h, b) then
        say("Adicione uma caixa primeiro")
        return
    end
    b.speed = b.speed % 3 + 1
    say("Velocidade: " .. ({ "lenta", "normal", "rapida" })[b.speed])
end

function ACT.gain_cycle()
    gain = gain % 3 + 1
    say("Sensibilidade: " .. ({ "normal", "alta", "baixa" })[gain])
end

function ACT.leds_toggle_action()
    for _, o in ipairs(boxes) do
        if not o.deleted then
            o.mode = S.leds and 10 or 1
        end
    end
    local b = ACT.selected_box()
    if b then
        ledStatus(b)
    end
end

-- LEDs ligados/desligados (toggle do menu): estado puro, seguro em callback.
function ACT.on_toggle_changed(row)
    if row.field == "sensor" or row.field == "som_externo" then
        ACT.apply_audio_mode()
    elseif row.field == "leds" then
        ACT.leds_toggle_action()
    elseif row.field == "cone" then
        enabled = S.cone
    elseif row.field == "auto_src" then
        if S.auto_src then
            S.manual_src = false
        end
    elseif row.field == "pan_invert" then
        -- só estado (o spatial lê S.pan_invert a cada frame)
    end
    save_later()
end

-- --- portas / carga / diagnóstico ----------------------------------------------
function ACT.door_action_entry(door, mode)
    local car = currentRide()
    if not car then
        say("Entre no veiculo primeiro")
        return
    end
    doorAction(120 + door * 4 + mode)
end

function ACT.diag_system()
    say(string.format("MuseSound3D v5.3 | VISE %s | natives %s | %d/12 caixas | Fonte: %s | Vol %d%%",
        S.ver or "?", S.native_ok and "ok" or "off", #boxes, FONTE_NOME[S.fonte], S.volume))
end

function ACT.diag_version()
    if spotifyBox then
        ACT.src_status()
    elseif radioCar then
        say("MuseSound3D v5.3 | " .. radioStatus())
    else
        say(string.format("MuseSound3D v5.3 | %d/12 caixas | %s",
            #boxes, age < .3 and ("Graves " .. math.floor(peak * 100) .. "%") or "Audio inativo"))
    end
end

function ACT.sensor_status_action()
    if not musicCar and not radioCar then
        say("Inicie a musica dentro do carro")
        return
    end
    spatial()
    if musicCar or radioCar then
        say(string.format("%s | %s %d%% | %.1f m",
            musicLast.inside == 1 and "Cabine" or "Exterior",
            lastSensor, musicLast.lid, musicLast.distance / 100))
    end
end

-- --- detecção automática de fonte ----------------------------------------------
-- v5.3: REMOVIDA. A única coisa que a detecção detectava SOZINHA era a
-- rádio ligada (o plugin não emite "Spotify está tocando" e o player de
-- pasta só toca quando o .luau manda) — e o Juan tirou a rádio do menu
-- (ela faz a mesma função que o Spotify). Manter a detecção faria o jogo
-- trocar sozinho para uma fonte sem opção no menu, com um nome de status
-- que não existe mais. A função fica como no-op (o tick ainda a chama);
-- S.auto_src/S.manual_src continuam no estado (inofensivos) e a linha
-- "Detecção automática de fonte" saiu do menu. Spotify e Pendrive são
-- escolha manual no menu; tocar uma faixa da pasta pelo menu JÁ é a
-- seleção (não precisa detectar).
function ACT.auto_detect(dt)
    return
end

-- --- despachante (roda no tick) --------------------------------------------------
function ACT.run_action(e)
    if not S.native_ok then
        say("Natives indisponiveis — ação ignorada")
        return
    end
    local ok, err = pcall(function()
        local id = e.id
        local d = e.data or {}
        if id == "add_vehicle" then
            ACT.add_vehicle_action()
        elseif id == "pick_model" then
            model = d.model or 9
            chooseBox(model)
            if choice then
                S.pending_page = "montagem"
            end
        elseif id == "choice_add" then
            finishChoice(116)
        elseif id == "choice_replace" then
            finishChoice(117)
        elseif id == "choice_cancel" then
            finishChoice(118)
        elseif id == "remove_one" then
            ACT.remove_one_action()
        elseif id == "remove_all" then
            ACT.remove_all_action()
        elseif id == "duplicate" then
            ACT.duplicate_action()
        elseif id == "save_fit" then
            ACT.save_fit_action()
        elseif id == "load_fit" then
            ACT.load_fit_action()
        elseif id == "restore_pos" then
            ACT.restore_pos_action()
        elseif id == "dim" then
            local b = ACT.selected_box()
            if b and match(b.h, b) then
                changeSize(b, d.n)
            else
                say("Adicione uma caixa primeiro")
            end
        elseif id == "scale" then
            local b = ACT.selected_box()
            if b and match(b.h, b) then
                changeWhole(b, d.n)
            else
                say("Adicione uma caixa primeiro")
            end
        elseif id == "set_voice" then
            ACT.set_voice_action(d.voice)
        elseif id == "set_small" then
            ACT.set_small_action(d.slot, d.val)
        elseif id == "set_oval" then
            ACT.set_oval_action(d.val)
        elseif id == "set_fabric" then
            ACT.set_fabric_action(d.fabric)
        elseif id == "set_led_mode" then
            ACT.set_led_mode(d.mode)
        elseif id == "set_led_tint" then
            ACT.set_led_tint(d.tint)
        elseif id == "led_bright" then
            ACT.led_bright(d.dir)
        elseif id == "led_speed" then
            ACT.led_speed()
        elseif id == "gain_cycle" then
            ACT.gain_cycle()
        elseif id == "src_pasta" then
            ACT.src_set_pasta()
        elseif id == "src_spotify" then
            ACT.src_set_spotify()
        elseif id == "src_status" then
            ACT.src_status()
        elseif id == "track_now" then
            if S.track_text then
                say("Faixa atual | " .. S.track_text)
            else
                ACT.src_status()
            end
        elseif id == "refresh_list" then
            -- v5: "Atualizar lista" agora funciona de verdade — o motor
            -- próprio relê a pasta MuseSound3D-Musicas (rescan). No
            -- Grave, o cmd 8 era o rescan e a v4 mandava o cmd 7 errado
            -- (que era só a consulta de faixa atual).
            if musicCar and not spotifyBox and not radioCar then
                vise.events.emit("ms3d:cmd", { action = "rescan" })
            end
            say("Lista de musicas atualizada")
        elseif id == "album_prev" or id == "album_next" then
            -- v5: troca de álbum (pastas = álbuns) — só no MP3. No
            -- original não havia botão de álbum.
            if spotifyBox or radioCar or not musicCar then
                say("Albuns so no MP3 (Pasta)")
            else
                vise.events.emit("ms3d:cmd", { action = id })
            end
        elseif id == "play" then
            ACT.media_cmd("play")
        elseif id == "pause" then
            ACT.media_cmd("pause")
        elseif id == "play_pause" then
            -- v5.6: o rótulo já reflete o estado real — o comando é o
            -- oposto do estado atual (soando -> pausar, parado -> tocar).
            ACT.media_cmd(S.box_sounding and "pause" or "play")
        elseif id == "prev" then
            ACT.media_cmd("prev")
        elseif id == "next" then
            ACT.media_cmd("next")
        elseif id == "stop" then
            ACT.stop_source()
        elseif id == "link" then
            ACT.link_action()
        elseif id == "sensor_set" then
            ACT.sensor_set(d.kind)
        elseif id == "abafamento" then
            ACT.abafamento_cycle()
        elseif id == "sensor_status" then
            ACT.sensor_status_action()
        elseif id == "door" then
            ACT.door_action_entry(d.door, d.mode)
        elseif id == "doors_release" then
            releaseAll()
            say("Todas as travas liberadas")
        elseif id == "cargo" then
            toggleCargo()
        elseif id == "diag_system" then
            ACT.diag_system()
        elseif id == "diag_version" then
            ACT.diag_version()
        elseif id == "diag_sound" then
            ACT.sensor_status_action()
        end
    end)
    if not ok then
        say("Erro: " .. tostring(err))
    end
end

-- --- update (tick): lógica de verdade, com menu aberto ou fechado --------------
-- v0.3.1: o carro vinculado existe e está vivo? Um veículo deletado
-- (mod menu) ou destruído (explodiu) deixava o handle em musicCar e o
-- spatial() seguia mandando quadros — o som não parava nunca.
-- IS_ENTITY_DEAD com pcall: se a native não existir no mapa, o pcall
-- falha e só vale o exists() (fail-open).
local function car_alive(h)
    if not exists(h) then
        return false
    end
    local ok, dead = pcall(call, "ENTITY::IS_ENTITY_DEAD", "h->b", h)
    if ok and dead then
        return false
    end
    return true
end

function ACT.update(dt)
    if confirm then
        S.confirmLeft = S.confirmLeft - dt
        if S.confirmLeft <= 0 then
            confirm = false
        end
    end
    if S.native_ok then
        -- v0.3.1: veículo deletado ou destruído -> para o som. O pause
        -- do Spotify vai junto: sem ele, o capture.stop() devolveria o
        -- volume do aplicativo e o Spotify continuaria tocando no
        -- desktop depois que a caixa parasse.
        if musicCar and not car_alive(musicCar) then
            local was_spotify = spotifyBox
            musicStop()
            S.playing = false
            if was_spotify then
                pcall(vise.events.emit, "ms3d:spotify_cmd", { cmd = "pause" })
            end
            say("Veiculo destruido ou removido — som parado")
        elseif radioCar and not car_alive(radioCar) then
            radioCar = nil
            resetSignal()
            say("Veiculo da radio destruido ou removido")
        end
        local okMusic, musicError = pcall(musicUpdate, dt)
        if not okMusic then
            pcall(musicStop)
            say("MS3D player " .. tostring(musicError))
        end
        local okMotion, motionError = pcall(maintain, dt)
        if not okMotion and pending then
            abortBuild()
        end
        if not okMotion and S.last_action ~= tostring(motionError) then
            say(tostring(motionError))
        end
        local okLED, ledError = pcall(leds, dt)
        if not okLED and S.last_action ~= tostring(ledError) then
            say(tostring(ledError))
        end
        if next(locks) then
            pcall(watchDoors, dt)
        end
        local okCargo, errCargo = pcall(watchCargo, dt)
        if not okCargo then
            vise.log("GL cargo watch " .. tostring(errCargo))
        end
    end
    while #S.pending_actions > 0 do
        ACT.run_action(table.remove(S.pending_actions, 1))
    end
    if S.native_ok then
        ACT.apply_volume()
        ACT.apply_pos()
        ACT.apply_bed()
        ACT.auto_detect(dt)
    end
end

local push_page, go_back  -- declaradas aqui; definidas em P1NAV (abaixo)

-- Descrições das seções (copiadas dos rótulos do LivreAuto.asi; "Caixas" é
-- a seção unificada aprovada pelo Juan, então junta as duas descrições).
-- Todas as tabelas de rótulos vivem em LBL (um só registrador top-level:
-- o Luau limita o chunk a 200 locais).
local LBL = {}
LBL.ROOT_DESC = {
    caixas = "39 modelos para instalar ou substituir | Posição, acabamento, escala e encaixes salvos",
    alto = "Subwoofers, triaxiais, médios e ovais",
    luz = "Cores, aros e efeitos ao ritmo dos graves",
    musica = "Reprodução, volume e fonte dos graves",
    aveic = "Vínculo, abafamento e sensores das portas",
    portas = "Travas individuais e objetos na traseira",
    diag = "Conexão, sinal e leitura de abertura",
}

-- Rótulos das 39 caixas (v3) — a página "Adicionar" lista todas, na mesma
-- ordem do painel original (as categorias do original eram só navegação;
-- aqui a lista rola, então os modelos ficam em uma lista só).
local function model_rows()
    if LBL.MODEL_ROWS then
        return LBL.MODEL_ROWS
    end
    LBL.MODEL_ROWS = {}
    for i = 1, 39 do
        LBL.MODEL_ROWS[#LBL.MODEL_ROWS + 1] = { id = "pick_model", model = i, label = labels[i], kind = "action" }
    end
    return LBL.MODEL_ROWS
end

-- Rótulos das vozes (v3, profiles[2..19]) — "Por marca" lista as 18 vozes
-- sem ser a Original, com o nome de marca do próprio painel original.
local function voice_rows()
    if LBL.VOICE_ROWS then
        return LBL.VOICE_ROWS
    end
    LBL.VOICE_ROWS = {}
    for v = 1, 18 do
        LBL.VOICE_ROWS[#LBL.VOICE_ROWS + 1] = { id = "set_voice", voice = v, label = profiles[v + 1], kind = "action" }
    end
    return LBL.VOICE_ROWS
end

-- Modelos de alto-falante por slot: 6 opções (0 = voltar ao original) com
-- os nomes de médios/triaxiais do painel original.
LBL.SMALL_LABELS = { "Voltar ao original", "JBL triaxial", "Pioneer triaxial", "Bomber triaxial", "JBL médio-grave", "Pioneer médio-grave" }
local function small_rows(slot)
    local rows = {}
    for i = 0, 5 do
        rows[#rows + 1] = { id = "set_small", slot = slot, val = i, label = LBL.SMALL_LABELS[i + 1], kind = "action" }
    end
    return rows
end

LBL.OVAL_LABELS = { "Oval Solo", "Oval Dupla", "Oval Quadra" }
LBL.FABRIC_LABELS = { "Original", "Carpete preto", "Carpete cinza", "Carpete areia", "Carpete bordô", "Carpete azul", "Grafite acetinado" }
LBL.TINT_LABELS = { "Vermelho", "Azul", "Verde", "Violeta", "Rosa", "Laranja", "Ciano", "Branco" }
LBL.SENSOR_ROWS = {
    { skind = "auto", label = "Automático por veículo" },
    { skind = "open", label = "Caçamba aberta" },
    { skind = "covered", label = "Caçamba coberta" },
    { skind = 5, label = "Porta-malas" },
    { skind = 1, label = "Dianteira direita" },
    { skind = 3, label = "Traseira direita" },
    { skind = 0, label = "Dianteira esquerda" },
    { skind = 2, label = "Traseira esquerda" },
    { skind = 4, label = "Capô" },
}

local function back_row()
    return { id = "__back", label = "< Voltar", kind = "action" }
end

-- Portas: 6 submenus (uma por porta) com as 4 ações do painel original.
local function door_rows(door)
    return {
        { id = "door", door = door, mode = 0, label = "Abrir e manter aberto", kind = "action" },
        { id = "door", door = door, mode = 1, label = "Abrir sem travar", kind = "action" },
        { id = "door", door = door, mode = 2, label = "Fechar", kind = "action" },
        { id = "door", door = door, mode = 3, label = "Liberar trava", kind = "action" },
    }
end

-- Caixas no veículo atual, para "Selecionar caixa" (pular de uma para outra).
local function sel_box_rows()
    local rows = {}
    local car = currentRide()
    for i, b in ipairs(boxes) do
        if not b.deleted and (not car or b.car == car or not b.car) then
            rows[#rows + 1] = { id = "select_box_idx", idx = i, label = "#" .. i .. "  " .. labels[b.id], kind = "action" }
        end
    end
    if #rows == 0 then
        rows[#rows + 1] = { id = "__none", label = "Nenhuma caixa no veículo", kind = "action" }
    end
    return rows
end

-- Linhas de uma página do menu (a Fase 1 aprovou a navegação em lista).
local function rows_for_page(page)
    if page == "root" then
        return {
            { id = "page:caixas", label = "Caixas", kind = "submenu", target = "caixas" },
            { id = "page:alto", label = "Alto-falantes", kind = "submenu", target = "alto" },
            { id = "page:luz", label = "Iluminação", kind = "submenu", target = "luz" },
            { id = "page:musica", label = "Músicas e rádio", kind = "submenu", target = "musica" },
            { id = "page:aveic", label = "Áudio do veículo", kind = "submenu", target = "aveic" },
            { id = "page:portas", label = "Portas e carga", kind = "submenu", target = "portas" },
            { id = "page:diag", label = "Diagnóstico", kind = "submenu", target = "diag" },
        }
    end
    if page == "caixas" then
        return {
            back_row(),
            { id = "page:add", label = "Adicionar", kind = "submenu", target = "add" },
            { id = "page:remove", label = "Remover", kind = "submenu", target = "remove" },
            { id = "page:pos", label = "Posicionar", kind = "submenu", target = "pos" },
        }
    end
    if page == "add" then
        local rows = { back_row() }
        for _, r in ipairs(model_rows()) do
            rows[#rows + 1] = r
        end
        return rows
    end
    if page == "montagem" then
        return {
            { id = "choice_add", label = "Adicionar outra caixa", kind = "action" },
            { id = "choice_replace", label = "Substituir a selecionada", kind = "action" },
            { id = "choice_cancel", label = "Cancelar escolha", kind = "action" },
        }
    end
    if page == "sel_box" then
        local rows = { back_row() }
        for _, r in ipairs(sel_box_rows()) do
            rows[#rows + 1] = r
        end
        return rows
    end
    if page == "remove" then
        return {
            back_row(),
            { id = "page:sel_box", label = "Selecionar caixa", kind = "submenu", target = "sel_box" },
            { id = "show_box", label = "Ver caixa selecionada", kind = "action" },
            { id = "prev_box", label = "Caixa anterior", kind = "action" },
            { id = "next_box", label = "Próxima caixa", kind = "action" },
            { id = "duplicate", label = "Duplicar caixa", kind = "action" },
            { id = "remove_one", label = "Excluir caixa selecionada", kind = "action" },
            { id = "remove_all", label = "Excluir todas as caixas", kind = "action" },
        }
    end
    if page == "pos" then
        -- v5.3: passo de movimento escolhido no menu (antes, 10 cm fixo).
        -- O passo é lido de S.pos_step a cada montagem da página (as linhas
        -- são montadas a cada tick), então muda na hora. Padrão 5 cm.
        local step = ({ 0.01, 0.02, 0.05, 0.1 })[S.pos_step or 3]
        return {
            back_row(),
            { id = "pos_x", label = "Posição X", kind = "slider_f", field = "pos_x", min = -5, max = 5, step = step },
            { id = "pos_y", label = "Posição Y", kind = "slider_f", field = "pos_y", min = -5, max = 5, step = step },
            { id = "pos_z", label = "Posição Z", kind = "slider_f", field = "pos_z", min = -5, max = 5, step = step },
            { id = "pos_step", label = "Passo de movimento", kind = "choice", options = { "1 cm", "2 cm", "5 cm", "10 cm" }, field = "pos_step" },
            { id = "rot", label = "Rotação", kind = "slider_i", field = "rot", min = 0, max = 359, step = 5 },
            { id = "rx", label = "Inclinar X", kind = "slider_i", field = "rx", min = -180, max = 180, step = 5 },
            { id = "ry", label = "Inclinar Y", kind = "slider_i", field = "ry", min = -180, max = 180, step = 5 },
            { id = "page:escala", label = "Escala da caixa inteira", kind = "submenu", target = "escala" },
            { id = "page:dims", label = "Dimensões da caixa", kind = "submenu", target = "dims" },
            { id = "page:fabric", label = "Acabamento", kind = "submenu", target = "fabric" },
            { id = "save_fit", label = "Salvar encaixe", kind = "action" },
            { id = "load_fit", label = "Usar encaixe salvo", kind = "action" },
            { id = "restore_pos", label = "Restaurar posição e ângulos", kind = "action" },
        }
    end
    if page == "escala" then
        return {
            back_row(),
            { id = "show_measures", label = "Ver escala e medidas", kind = "action" },
            { id = "scale_up", label = "Aumentar tudo  +1%", kind = "action" },
            { id = "scale_down", label = "Diminuir tudo  -1%", kind = "action" },
            { id = "scale_reset", label = "Restaurar escala  100%", kind = "action" },
        }
    end
    if page == "dims" then
        return {
            back_row(),
            { id = "show_measures", label = "Ver medidas", kind = "action" },
            { id = "dim_step", label = "Passo de ajuste", kind = "choice", options = { "1 cm", "2 cm", "5 cm" }, field = "dim_step" },
            { id = "dim_cm_minus", label = "Diminuir largura", kind = "action" },
            { id = "dim_cm_plus", label = "Aumentar largura", kind = "action" },
            { id = "dim_hc_minus", label = "Diminuir altura", kind = "action" },
            { id = "dim_hc_plus", label = "Aumentar altura", kind = "action" },
            { id = "dim_dc_minus", label = "Diminuir profundidade", kind = "action" },
            { id = "dim_dc_plus", label = "Aumentar profundidade", kind = "action" },
            { id = "dim_reset", label = "Restaurar as três medidas", kind = "action" },
        }
    end
    if page == "fabric" then
        local rows = { back_row() }
        for i, label in ipairs(LBL.FABRIC_LABELS) do
            rows[#rows + 1] = { id = "set_fabric", fabric = i - 1, label = label, kind = "action" }
        end
        return rows
    end
    if page == "alto" then
        return {
            back_row(),
            { id = "page:sel_box", label = "Selecionar caixa", kind = "submenu", target = "sel_box" },
            { id = "show_box", label = "Ver caixa selecionada", kind = "action" },
            { id = "page:marca", label = "Por marca", kind = "submenu", target = "marca" },
            { id = "page:gl", label = "Linha GL", kind = "submenu", target = "gl" },
            { id = "voice_original", label = "Voltar ao original", kind = "action" },
            { id = "page:small1", label = "Falante menor 1", kind = "submenu", target = "small1" },
            { id = "page:small2", label = "Falante menor 2", kind = "submenu", target = "small2" },
            { id = "page:oval", label = "Ovais 6x9", kind = "submenu", target = "oval" },
        }
    end
    if page == "marca" then
        local rows = { back_row() }
        for _, r in ipairs(voice_rows()) do
            rows[#rows + 1] = r
        end
        return rows
    end
    if page == "gl" then
        return {
            back_row(),
            { id = "set_voice", voice = 9, label = "GL Turbina Azul", kind = "action" },
            { id = "set_voice", voice = 10, label = "GL Gold Flat", kind = "action" },
            { id = "set_voice", voice = 11, label = "GL Violeta", kind = "action" },
        }
    end
    if page == "small1" or page == "small2" then
        local slot = page == "small1" and 1 or 2
        local rows = { back_row() }
        for _, r in ipairs(small_rows(slot)) do
            rows[#rows + 1] = r
        end
        return rows
    end
    if page == "oval" then
        local rows = { back_row() }
        for i, label in ipairs(LBL.OVAL_LABELS) do
            rows[#rows + 1] = { id = "set_oval", val = i - 1, label = label, kind = "action" }
        end
        return rows
    end
    if page == "luz" then
        return {
            back_row(),
            { id = "page:sel_box", label = "Selecionar caixa", kind = "submenu", target = "sel_box" },
            { id = "show_leds", label = "Ver configuração dos LEDs", kind = "action" },
            { id = "page:efeitos", label = "Efeitos da caixa", kind = "submenu", target = "efeitos" },
            { id = "page:aros", label = "Aros dos alto-falantes", kind = "submenu", target = "aros" },
            { id = "page:cor", label = "Cor", kind = "submenu", target = "cor" },
            { id = "page:intens", label = "Intensidade e ritmo", kind = "submenu", target = "intens" },
        }
    end
    if page == "efeitos" then
        return {
            back_row(),
            { id = "set_led_mode", mode = 1, label = "Desligado", kind = "action" },
            { id = "set_led_mode", mode = 2, label = "Luz fixa", kind = "action" },
            { id = "set_led_mode", mode = 3, label = "Piscar com o grave", kind = "action" },
            { id = "set_led_mode", mode = 4, label = "RGB contínuo", kind = "action" },
            { id = "set_led_mode", mode = 5, label = "Respirar", kind = "action" },
            { id = "set_led_mode", mode = 6, label = "RGB com o grave", kind = "action" },
            { id = "set_led_mode", mode = 7, label = "Onda RGB", kind = "action" },
            { id = "set_led_mode", mode = 8, label = "Varredura no grave", kind = "action" },
        }
    end
    if page == "aros" then
        return {
            back_row(),
            { id = "set_led_mode", mode = 9, label = "Aros no grave", kind = "action" },
            { id = "set_led_mode", mode = 10, label = "Aros RGB", kind = "action" },
            { id = "set_led_mode", mode = 11, label = "Aros fixos", kind = "action" },
        }
    end
    if page == "cor" then
        local rows = { back_row() }
        for i, label in ipairs(LBL.TINT_LABELS) do
            rows[#rows + 1] = { id = "set_led_tint", tint = i, label = label, kind = "action" }
        end
        return rows
    end
    if page == "intens" then
        return {
            back_row(),
            { id = "led_bright_minus", label = "Reduzir intensidade", kind = "action" },
            { id = "led_bright_plus", label = "Aumentar intensidade", kind = "action" },
            { id = "led_speed", label = "Velocidade RGB / respirar", kind = "action" },
            { id = "gain_cycle", label = "Sensibilidade aos graves", kind = "action" },
            { id = "leds_pause", label = "Ativar ou pausar graves", kind = "action" },
        }
    end
    if page == "musica" then
        return {
            back_row(),
            { id = "page:fonte", label = "Fonte dos graves", kind = "submenu", target = "fonte" },
            -- v5.6: Tocar/Pausar virou UM botão só, com o rótulo refletindo
            -- o estado REAL (S.box_sounding, vindo do plugin em
            -- ms3d:status): soando = "Pausar", parado = "Tocar". Dois
            -- botões fixos convidavam a martelar o Tocar quando o toggle
            -- cego dessincronizava (log v0.3.3: 10x Tocar recusado).
            { id = "play_pause", label = (S.box_sounding and "Pausar" or "Tocar"), kind = "action" },
            { id = "prev", label = "Faixa anterior", kind = "action" },
            { id = "next", label = "Próxima faixa", kind = "action" },
            { id = "album_prev", label = "Álbum anterior", kind = "action" },
            { id = "album_next", label = "Próximo álbum", kind = "action" },
            { id = "stop", label = "Parar", kind = "action" },
            { id = "vol_minus", label = "Volume -", kind = "action" },
            { id = "vol_plus", label = "Volume +", kind = "action" },
            { id = "track_now", label = "Faixa atual", kind = "action" },
            { id = "refresh_list", label = "Atualizar lista de músicas", kind = "action" },
            { id = "src_status", label = "Ver fonte e sinal", kind = "action" },
            { id = "pan_invert", label = "Inverter lados (som)", kind = "toggle", field = "pan_invert" },
        }
    end
    if page == "fonte" then
        return {
            back_row(),
            { id = "src_pasta", label = "Pendrive", kind = "action" },
            { id = "src_spotify", label = "Spotify", kind = "action" },
        }
    end
    if page == "aveic" then
        return {
            back_row(),
            { id = "link", label = "Vincular som a este veículo", kind = "action" },
            { id = "page:sensor", label = "Sensor de abertura", kind = "submenu", target = "sensor" },
            { id = "abafamento", label = "Modo de abafamento", kind = "action" },
            { id = "sensor_status", label = "Ver abertura e distância", kind = "action" },
        }
    end
    if page == "sensor" then
        local rows = { back_row() }
        for _, r in ipairs(LBL.SENSOR_ROWS) do
            rows[#rows + 1] = { id = "sensor_set", skind = r.skind, label = r.label, kind = "action" }
        end
        return rows
    end
    if page == "portas" then
        local rows = { back_row() }
        for i, name in ipairs(doorNames) do
            rows[#rows + 1] = { id = "page:porta_" .. (i - 1), label = name, kind = "submenu", target = "porta_" .. (i - 1) }
        end
        rows[#rows + 1] = { id = "doors_release", label = "Liberar todas as travas", kind = "action" }
        rows[#rows + 1] = { id = "cargo", label = "Ocultar ou mostrar carga", kind = "action" }
        return rows
    end
    if page:sub(1, 6) == "porta_" then
        local door = tonumber(page:sub(7)) or 0
        local rows = { back_row() }
        for _, r in ipairs(door_rows(door)) do
            rows[#rows + 1] = r
        end
        return rows
    end
    if page == "diag" then
        return {
            back_row(),
            { id = "diag_system", label = "Verificar sistema", kind = "action" },
            { id = "diag_version", label = "Versão e sinal de grave", kind = "action" },
            { id = "diag_sound", label = "Ver som e distância", kind = "action" },
        }
    end
    return { back_row() }
end

-- Ações do menu (roda em callback de UI — só estado puro e queue_action;
-- natives ficam para o tick, em run_action). Chamado por activate_row.
local function do_action(id, row)
    row = row or {}
    if id == "__back" then
        go_back()
        return
    end
    if id:sub(1, 5) == "page:" then
        push_page(id:sub(6))
        return
    end
    if id == "show_box" then
        local b = ACT.selected_box()
        if b then
            report(b)
        else
            say("Adicione uma caixa primeiro")
        end
        return
    end
    if id == "show_leds" then
        local b = ACT.selected_box()
        if b then
            ledStatus(b)
        else
            say("Adicione uma caixa primeiro")
        end
        return
    end
    if id == "show_measures" then
        local b = ACT.selected_box()
        if b then
            say(sizesText(b))
        else
            say("Adicione uma caixa primeiro")
        end
        return
    end
    if id == "prev_box" then
        ACT.select_box(-1)
        return
    end
    if id == "next_box" then
        ACT.select_box(1)
        return
    end
    if id == "select_box_idx" then
        ACT.select_box_idx(row.idx or 1)
        return
    end
    if id == "vol_minus" or id == "vol_plus" then
        S.volume = math.clamp(S.volume + (id == "vol_plus" and 10 or -10), 0, 150)
        save_later()
        return
    end
    if id == "leds_pause" then
        enabled = not enabled
        say("Graves " .. (enabled and "ativados" or "pausados"))
        return
    end
    -- O resto vai para a fila e executa no tick (natives lá).
    local q = {
        pick_model = { model = row.model },
        choice_add = {}, choice_replace = {}, choice_cancel = {},
        remove_one = {}, remove_all = {}, duplicate = {},
        save_fit = {}, load_fit = {}, restore_pos = {},
        dim = { n = ({ dim_cm_minus = 23, dim_cm_plus = 24, dim_hc_minus = 146, dim_hc_plus = 147,
            dim_dc_minus = 148, dim_dc_plus = 149, dim_reset = 27 })[id] },
        scale = { n = ({ scale_up = 194, scale_down = 195, scale_reset = 196 })[id] },
        set_voice = { voice = row.voice },
        voice_original = { voice = 0 },
        set_small = { slot = row.slot, val = row.val },
        set_oval = { val = row.val },
        set_fabric = { fabric = row.fabric },
        set_led_mode = { mode = row.mode },
        set_led_tint = { tint = row.tint },
        led_bright_minus = { dir = -1 }, led_bright_plus = { dir = 1 },
        led_speed = {}, gain_cycle = {},
        src_pasta = {}, src_spotify = {}, src_status = {},
        track_now = {}, refresh_list = {},
        play = {}, pause = {}, play_pause = {}, prev = {}, next = {}, album_prev = {}, album_next = {}, stop = {},
        link = {}, sensor_set = { kind = row.skind }, abafamento = {}, sensor_status = {},
        door = { door = row.door, mode = row.mode },
        doors_release = {}, cargo = {},
        diag_system = {}, diag_version = {}, diag_sound = {},
    }
    local map = {
        dim_cm_minus = "dim", dim_cm_plus = "dim", dim_hc_minus = "dim", dim_hc_plus = "dim",
        dim_dc_minus = "dim", dim_dc_plus = "dim", dim_reset = "dim",
        scale_up = "scale", scale_down = "scale", scale_reset = "scale",
        voice_original = "set_voice",
        led_bright_minus = "led_bright", led_bright_plus = "led_bright",
    }
    local qid = map[id] or id
    -- Os dados vivem na chave ORIGINAL (voice_original, led_bright_*) ou
    -- na chave MAPEADA (dim_*/scale_* -> dim/scale, cujo "n" depende do
    -- id). Tenta a original primeiro e cai para a mapeada.
    local data = q[id]
    if data == nil then
        data = q[qid]
    end
    if data then
        ACT.queue_action(qid, data)
    end
end

local function cur_entry()
    return S.stack[#S.stack]
end

local function cur_page()
    return cur_entry().page
end

local function clamp_hl()
    local rows = rows_for_page(cur_page())
    local e = cur_entry()
    if e.hl < 1 then
        e.hl = #rows
    elseif e.hl > #rows then
        e.hl = 1
    end
end

-- Entra numa sub-página (empilha; seleção começa na linha 1).
-- v5.10: trava os cliques por 6 ticks (~200 ms) — o 2º clique de um
-- duplo (ou a 2ª ativação do mesmo aperto) não pode cair na linha 1
-- ("Voltar") da página nova: é o conserto do "abrindo e voltando".
push_page = function(page)
    table.insert(S.stack, { page = page, hl = 1 })
    S.nav_lock_until = (S.tick_n or 0) + 6
    qlog("lista: " .. (PAGE_TITLE[page] or page))
end

-- Volta uma página. Na lista principal, fecha o menu. Retorna true se
-- fechou o menu (o chamador registra no log).
go_back = function()
    if #S.stack > 1 then
        table.remove(S.stack)
        clamp_hl()
        S.nav_lock_until = (S.tick_n or 0) + 6
        return false
    end
    S.menu_open = false
    return true
end

local function activate_row()
    local rows = rows_for_page(cur_page())
    local row = rows[cur_entry().hl]
    if not row then
        return
    end
    if row.kind == "submenu" then
        push_page(row.target)
    elseif row.kind == "back" then
        go_back()
    elseif row.kind == "action" then
        do_action(row.id, row)
    elseif row.kind == "choice" then
        local idx = (S[row.field] % #row.options) + 1
        S[row.field] = idx
        S.last_action = row.label .. ": " .. row.options[idx]
        qlog("escolha: " .. row.id .. "=" .. row.options[idx])
        if row.field == "dim_step" then
            widthStep = ({ 1, 2, 5 })[S.dim_step]
        end
    elseif row.kind == "toggle" then
        S[row.field] = not S[row.field]
        S.last_action = row.label .. ": " .. (S[row.field] and "ligado" or "desligado")
        qlog("ajuste: " .. row.id .. "=" .. tostring(S[row.field]))
        ACT.on_toggle_changed(row)
        save_later()
    end
    -- slider: Enter não faz nada (ajusta com setas esquerda/direita).
end

-- Ajusta a linha selecionada com seta esquerda/direita. dir = +1/-1.
-- Trava de input: bloqueia os controles do jogo enquanto o menu está
-- aberto. Frame-scoped (PAD::DISABLE_CONTROL_ACTION só vale no frame em
-- que é chamado) — por isso roda TODO tick com o menu aberto; quando o
-- menu fecha, o código para de chamar e o jogo volta sozinho, sem precisar
-- de "destravar". Roda SÓ no tick (nunca em callback de UI), sempre em
-- pcall. NÃO afeta a leitura do menu (vise.input lê o teclado raw do
-- Windows, fora da camada de controles do jogo — é o que o comentário do
-- trainer do VISE garante).
local function lock_game_input()
    if not S.native_ok or #LOCK_HASHES == 0 then
        S.lock_active = false
        return
    end
    local call = vise.native.call
    for _, group in ipairs(LOCK_GROUPS) do
        for _, hash in ipairs(LOCK_HASHES) do
            pcall(call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", group, hash, true)
        end
    end
    S.lock_active = true
end



-- ---------------------------------------------------------------------------
-- Desenho da janela (chamado do on_hud com F4).
-- Só lê estado e marca flags — nunca chama natives nem vise.log aqui.
-- Mouse: UM clique na linha seleciona E abre/executa (estilo Livre Auto).
-- v5.10: o clique SÓ funciona porque o plugin manda Insert ao abrir o
-- menu (o Insert liga o overlay do núcleo e o WndProc passa a entregar
-- as mensagens do mouse ao ImGui — sem ele o botão nunca dispara; ver
-- o cabeçalho, FASE 3.11). click_ok(): trava os cliques por 6 ticks
-- depois de trocar de página (push_page/go_back) — o 2º clique de um
-- duplo não cai no "Voltar" da página nova ("abrindo e voltando").
-- ---------------------------------------------------------------------------
local function click_ok()
    return (S.tick_n or 0) >= (S.nav_lock_until or 0)
end

local function draw_menu_window()
    local vw, vh = vise.ui.viewport_size()
    local win_w, win_h = 520, 560
    -- Canto superior esquerdo (pedido do Juan, 2026-12-27): encostado no
    -- topo-esquerda com uma margem pequena, não centralizado. Só recua se
    -- a tela for menor que a janela.
    local win_x, win_y = 24, 24
    if vw and vw > 0 and vh and vh > 0 then
        if win_x + win_w > vw then
            win_x = math.max(0, vw - win_w)
        end
        if win_y + win_h > vh then
            win_y = math.max(0, vh - win_h)
        end
    end

    vise.ui.push_color("title_bg", THEME.title_bg[1], THEME.title_bg[2], THEME.title_bg[3], THEME.title_bg[4])
    vise.ui.push_color("window_bg", THEME.window_bg[1], THEME.window_bg[2], THEME.window_bg[3], THEME.window_bg[4])
    vise.ui.push_color("border", THEME.border[1], THEME.border[2], THEME.border[3], THEME.border[4])
    vise.ui.push_color("text", THEME.text[1], THEME.text[2], THEME.text[3], THEME.text[4])
    vise.ui.push_color("button", THEME.button[1], THEME.button[2], THEME.button[3], THEME.button[4])
    vise.ui.push_color("button_hover", THEME.button_hover[1], THEME.button_hover[2], THEME.button_hover[3], THEME.button_hover[4])

    local font_pushed = false
    if S.font_id and vise.ui.push_font(S.font_id) then
        font_pushed = true
    end

    local title_parts = {}
    for _, e in ipairs(S.stack) do
        title_parts[#title_parts + 1] = PAGE_TITLE[e.page] or e.page
    end
    local title = table.concat(title_parts, " > ")

    vise.ui.window(title, function()
        local rows = rows_for_page(cur_page())
        clamp_hl()
        local hl = cur_entry().hl
        -- v5.11: SEM limite manual de linhas — o draw desenha TODAS as
        -- linhas e o ImGui mostra a barra de rolagem NATIVA da janela
        -- (a rolagem do mouse chega pelo mesmo WndProc que os cliques).
        -- O limite antigo (9 linhas visíveis + S.scroll + "^ mais acima"/
        -- "v mais abaixo" como texto) deixava as linhas além da 9ª
        -- INALCANÇÁVEIS pelo mouse com o teclado desligado (nada movia
        -- o hl/scroll) — ex.: "Adicionar" tem 40 modelos. O rodapé
        -- (status) agora fica no fim do conteúdo rolável.
        for i = 1, #rows do
            local row = rows[i]
            local selected = (i == hl)
            local prefix = selected and "> " or "   "
            local label = prefix .. row.label
            -- Sub-lista: seta no fim mostra que Enter abre outra lista.
            if row.kind == "submenu" then
                label = label .. "  >"
            end

            if row.kind == "action" or row.kind == "submenu" or row.kind == "back" or row.kind == "choice" then
                local full = label
                if row.kind == "choice" then
                    full = label .. ": " .. row.options[S[row.field]]
                end
                if selected then
                    vise.ui.push_color("button", THEME.accent[1], THEME.accent[2], THEME.accent[3], 0.45)
                    if vise.ui.button(full) and click_ok() then
                        -- Clique = selecionar + ativar (um clique só abre).
                        cur_entry().hl = i
                        activate_row()
                    end
                    vise.ui.pop_color(1)
                else
                    if vise.ui.button(full) and click_ok() then
                        cur_entry().hl = i
                        activate_row()
                    end
                end
                -- Mostra qual fonte está ativa na lista de Fonte.
                if cur_page() == "fonte" and row.id == "src_" .. S.fonte then
                    vise.ui.same_line()
                    vise.ui.text(" ✓")
                end
            elseif row.kind == "toggle" then
                local next_val, changed = vise.ui.checkbox(label, S[row.field])
                if changed and click_ok() then
                    cur_entry().hl = i
                    S[row.field] = next_val
                    S.last_action = row.label .. ": " .. (next_val and "ligado" or "desligado")
                    qlog("ajuste: " .. row.id .. "=" .. tostring(next_val))
                    ACT.on_toggle_changed(row)
                    save_later()
                end
            elseif row.kind == "slider_f" then
                local next_val, changed = vise.ui.slider_float(label, S[row.field], row.min, row.max)
                if changed and click_ok() then
                    cur_entry().hl = i
                    S[row.field] = next_val
                    if row.field == "pos_x" or row.field == "pos_y" or row.field == "pos_z"
                        or row.field == "rot" or row.field == "rx" or row.field == "ry" then
                        S.pos_dirty = true
                    end
                end
            elseif row.kind == "slider_i" then
                local next_val, changed = vise.ui.slider_int(label, S[row.field], row.min, row.max)
                if changed and click_ok() then
                    cur_entry().hl = i
                    S[row.field] = next_val
                    if row.field == "pos_x" or row.field == "pos_y" or row.field == "pos_z"
                        or row.field == "rot" or row.field == "rx" or row.field == "ry" then
                        S.pos_dirty = true
                    end
                end
            end
        end

        vise.ui.separator()
        -- Status (só leitura do estado local).
        -- v5.6: estado REAL (box_sounding); S.playing só como fallback.
        local sounding = S.box_sounding
        if sounding == nil then sounding = S.playing end
        vise.ui.text("Fonte: " .. FONTE_NOME[S.fonte]
            .. "  |  Volume: " .. tostring(S.volume) .. "%"
            .. "  |  " .. (sounding and "Tocando" or "Pausado"))
        local sb = ACT.selected_box()
        vise.ui.text("Caixas: " .. #boxes .. "/12"
            .. (sb and ("  |  #" .. selected .. " " .. labels[sb.id] .. " / " .. profiles[sb.voice + 1]) or ""))
        vise.ui.text(S.lock_active and "Input do jogo: setas/Enter/Backspace travados | WASD livre"
            or "Input do jogo: solto (trava off)")
        -- Na raiz, mostra a descrição da seção destacada (painel original).
        if cur_page() == "root" then
            local r = rows[hl]
            if r then
                local d = LBL.ROOT_DESC[(r.id or ""):gsub("page:", "")]
                if d then
                    vise.ui.text(d)
                end
            end
        end
        vise.ui.text(S.last_action)
        vise.ui.separator()
        vise.ui.text("Clique abre  |  F4 fecha")
    end, {
        x = win_x,
        y = win_y,
        w = win_w,
        h = win_h,
        bg = THEME.window_bg,
        -- v5.11: painel ESTÁTICO — sem arrastar nem redimensionar (o
        -- mouse segurava o painel e o movia; ver o cabeçalho, FASE 3.12).
        no_move = true,
        no_resize = true,
        -- v5.12: no_nav = true — DESLIGA a navegação por teclado do
        -- ImGui nesta janela (as setas moviam o foco/rolavam a janela
        -- e Enter/Espaço ativavam o botão focado; ver o cabeçalho,
        -- FASE 3.13). FORWARD-COMPAT: o VISE 0.2.0 IGNORA esta chave
        -- (não existe no_nav no ui_window dele) — quem trava as setas
        -- HOJE é o filtro do plugin (src/nav_filter.h). Num host com
        -- o patch (docs/vise-host-patch-no-nav.md), ela vale nativa.
        no_nav = true,
    })

    if font_pushed then
        vise.ui.pop_font()
    end
    vise.ui.pop_color(6)
end

-- ---------------------------------------------------------------------------
-- HUD discreto quando o menu está fechado (igual ao probe da Fase 0)
-- ---------------------------------------------------------------------------
vise.ui.on_hud(function()
    S.hud_seen = true
    S.hud_hint_frames = (S.hud_hint_frames or 0) + 1
    if not S.menu_open then
        if S.hud_hint_frames <= 600 then
        vise.ui.draw_rect(16, 16, 330, 46, 0.03, 0.10, 0.16, 0.85, 6.0)
        vise.ui.draw_rect(16, 16, 5, 46, 0.15, 0.75, 0.80, 1.0, 2.0)
        vise.ui.draw_text(30, 24, "MuseSound3D  |  F4 abre o menu", 0.92, 0.95, 0.97, 1.0, S.font_id)
        vise.ui.draw_text(30, 42, "Fonte: " .. FONTE_NOME[S.fonte],
            0.55, 0.65, 0.70, 1.0, S.font_id)
        end
        return
    end
    -- Menu aberto pelo F4: a janela é desenhada aqui, em todo frame.
    -- v5.10: os cliques funcionam aqui porque o plugin manda Insert ao
    -- abrir o menu (o Insert liga o overlay do núcleo e o WndProc passa
    -- a entregar o mouse ao ImGui — ver o cabeçalho, FASE 3.11). Antes
    -- da v5.10 o clique não chegava e o Insert era a reserva; agora o
    -- Insert é tecla RESERVADA do plugin — não aperte Insert à toa.
    local ok, err = pcall(draw_menu_window)
    if not ok and not S.hud_window_failed then
        S.hud_window_failed = true
        qlog("janela no HUD falhou (" .. tostring(err) .. ")")
    end
end)

-- ---------------------------------------------------------------------------
-- on_menu: DESLIGADO na v5.10. Antes ele desenhava a janela quando o menu
-- era aberto pelo Insert (overlay do núcleo) sem o F4 — mas sem o F6 do
-- plugin o cursor ficava preso no centro e o menu por Insert era uma
-- armadilha (visível, sem clique e sem teclado). O Insert agora é tecla
-- RESERVADA do plugin (liga/desliga o overlay do núcleo a cada
-- abrir/fechar do F4); o menu só abre por F4. O callback continua
-- registrado e retorna na hora, para o host não desenhar nada aqui.
-- ---------------------------------------------------------------------------
vise.ui.on_menu(function()
    return
end)

-- ---------------------------------------------------------------------------
-- Tick: F4 abre/fecha, flush do log, saves.
-- v5.10: NÃO há mais navegação por teclado nem por controle no menu —
-- só o MOUSE navega (pedido do Juan, 2026-12-28). Setas, Enter,
-- Backspace, Insert e D-pad/A/B não fazem nada aqui; o F4 continua
-- abrindo/fechando. O Insert é tecla RESERVADA do plugin (liga/desliga
-- o overlay do núcleo) e NÃO pode ser lido como "voltar" — o Insert
-- sintético que o plugin manda ao abrir fecharia o menu na hora.
-- Natives só aqui, nunca em callback de UI.
-- ---------------------------------------------------------------------------
local function pressed(name)
    if not vise.input or not vise.input.just_pressed then
        return false
    end
    local ok, v = pcall(vise.input.just_pressed, name)
    return ok and v == true
end


-- ---------------------------------------------------------------------------
-- Tick: F4 abre/fecha, flush do log, saves — e a
-- LÓGICA DE VERDADE (update), que roda com o menu aberto OU fechado, como
-- no v3 (a música continua tocando e as caixas continuam pulsando com o
-- menu fechado). Natives só aqui, nunca em callback de UI.
-- ---------------------------------------------------------------------------
vise.on_tick(function(dt)
    -- Contador de ticks (base do cooldown de clique do draw: 6 ticks).
    S.tick_n = (S.tick_n or 0) + 1
    if not S.tick_logged then
        S.tick_logged = true
        log_now("tick rodando (MuseSound3D v5.15 — Fase 3.16)")
        if S.hud_seen then
            log_now("on_hud rodando (overlay vivo)")
        end
    end
    if not S.input_checked then
        S.input_checked = true
        local ok = false
        if vise.input and vise.input.is_down then
            ok = pcall(vise.input.is_down, "F4")
        end
        if ok then
            log_now("vise.input ok (F4 detectavel)")
        else
            log_now("vise.input indisponivel (F4 pode nao funcionar)")
        end
    end

    -- F4 abre/fecha (tecla do Juan; teclado 60% tem F4). NÃO mexer — o log
    -- do teste 2026-12-27 02:17 provou que abre e fecha 3 vezes com F4.
    -- v5.11: DEBOUNCE de 8 ticks (~300 ms) — o teste da v5.10 (log
    -- vise-2afe10dd.log, linhas 884-888 e 899-903) mostrou 3 ciclos
    -- abre/fecha com 1-2 ticks de diferença. O just_pressed É borda de
    -- subida (1 aperto = 1 borda; ver o cabeçalho, FASE 3.12), então os
    -- ciclos são DUAS bordas de F4 com ~40-75 ms: bounce ou duplo
    -- aperto. O debounce mata as duas causas; o log agora traz o tick
    -- de cada abrir/fechar e a duração em ticks, para o próximo teste
    -- provar a fonte se o sintoma voltar APESAR do debounce.
    -- v0.2.0 (CALÇO NATIVO): com o menu nativo, o F4 é dele — o toggle
    -- do .luau fica guardado para os DOIS menus não abrirem juntos (e
    -- o ms3d:menu do .luau não mandar Insert+F6 contra o cursor
    -- absoluto do nativo). Sem o .asi nativo, use o v5.15 puro
    -- (NATIVE_MENU = false) e o menu .luau volta sozinho.
    if not NATIVE_MENU and pressed("F4") then
        local since_toggle = (S.tick_n or 0) - (S.f4_last_toggle_tick or -100000)
        if since_toggle < 8 then
            log_now("F4 ignorado (debounce: " .. since_toggle .. " ticks apos o ultimo toggle)")
        else
            S.f4_last_toggle_tick = S.tick_n
            S.menu_open = not S.menu_open
            if S.menu_open then
                S.f4_open_tick = S.tick_n
                -- Volta sempre para a lista principal ao abrir.
                S.stack = { { page = "root", hl = 1 } }
                log_now("menu ABERTO (F4) tick=" .. tostring(S.tick_n))
                if S.native_ok then
                    log_now("trava de input ligada (setas + Enter + Backspace no menu, WASD livre)")
                else
                    log_now("SEM trava de input (natives off) — setas/Enter chegam no jogo")
                end
            else
                local open_ticks = (S.tick_n or 0) - (S.f4_open_tick or S.tick_n)
                log_now("menu FECHADO (F4) apos " .. open_ticks .. " ticks aberto")
            end
        end
    end

    if S.menu_open then
        -- Trava de input: todo tick com o menu aberto (frame-scoped — parou
        -- de chamar, o jogo volta a receber input sozinho no próximo frame).
        -- INTACTA (tópico 2 fora de escopo): o jogo continua sem receber
        -- setas/Enter/Backspace enquanto o menu está aberto.
        lock_game_input()

        -- v5.10: SEM navegação por teclado ou controle dentro do menu —
        -- só o MOUSE navega (pedido do Juan). Setas, Enter, Backspace,
        -- Insert e D-pad/A/B não fazem nada aqui. O F4 (acima) continua
        -- abrindo/fechando — é a única tecla do menu. O Insert NÃO pode
        -- ser lido aqui: o plugin manda Insert sintético a cada abrir/
        -- fechar para ligar o overlay do núcleo, e ler esse Insert como
        -- "voltar" fecharia o menu na hora (go_back no mesmo tick).
    end

    -- v5.10: avisa o plugin quando o menu abre/fecha (bind F4→Insert+F6
    -- no lado do plugin, ms3d:menu) — detector de transição, um só lugar:
    -- cobre o toggle do F4 e o go_back() da linha "Voltar". O plugin
    -- 0.3.11 manda Insert+F6 via SendInput quando o menu abre (o Insert
    -- liga o overlay do núcleo para os cliques chegarem ao ImGui; o F6
    -- do VISE libera o cursor no jogo) e de novo quando fecha (overlay
    -- desliga, cursor volta). Sem AutoHotkey: o bind vive dentro do mod.
    -- O emit acontece no tick seguinte à transição (um frame de atraso
    -- no máximo).
    -- IMPORTANTE (lição da v5.8): o emit passa uma TABELA, nunca uma
    -- string JSON. A v5.8 emitia '{"open":1}' em string e o host entrega
    -- ao plugin a serialização JSON do valor: string vira o literal
    -- escapado "{\"open\":1}", o needle "open" nunca casa e o plugin
    -- rejeitava TODOS os eventos (log v0.3.9: ~30x "sem campo open
    -- valido"). Tabela vira {"open":1}, que o decide_menu_f6 lê.
    if S.menu_open_sent == nil then S.menu_open_sent = false end
    if S.menu_open ~= S.menu_open_sent then
        S.menu_open_sent = S.menu_open
        if vise.events and vise.events.emit then
            pcall(vise.events.emit, "ms3d:menu", { open = S.menu_open and 1 or 0 })
        end
    end

    -- v0.2.0 (CALÇO NATIVO): estado para o menu nativo (ms3d:ui_state).
    -- O menu nativo mostra volume/fonte/pan e corrige o estado otimista
    -- dele com este evento. Emite SÓ quando muda (tabela, nunca string).
    if NATIVE_MENU then
        if S.ui_state_sent == nil then S.ui_state_sent = {} end
        local st = S.ui_state_sent
        if st.volume ~= S.volume or st.fonte ~= S.fonte or st.pan ~= (S.pan_invert and 1 or 0) then
            st.volume = S.volume
            st.fonte = S.fonte
            st.pan = S.pan_invert and 1 or 0
            if vise.events and vise.events.emit then
                pcall(vise.events.emit, "ms3d:ui_state", { volume = S.volume, fonte = S.fonte, pan = st.pan })
            end
        end
    end

    -- Lógica real (v3): caixas, música, LEDs, portas, carga — com o menu
    -- aberto ou fechado. Drena a fila de ações do menu neste mesmo tick.
    local okU, errU = pcall(ACT.update, dt)
    if not okU and S.last_action ~= tostring(errU) then
        say(tostring(errU))
    end

    -- Página pedida por uma ação do tick (ex.: "Montagem" após escolher
    -- um modelo com caixa já selecionada).
    if S.pending_page then
        local pg = S.pending_page
        S.pending_page = nil
        if S.menu_open then
            push_page(pg)
        end
    end

    -- Flush dos logs enfileirados pelos callbacks de UI e pelo update.
    while #pending_logs > 0 do
        log_now(table.remove(pending_logs, 1))
    end
    if save_pending then
        save_now()
    end
end)

vise.on_unload(function(reason)
    pcall(releaseAll)
    pcall(musicStop)
    for car in pairs(hiddenCargo) do
        pcall(restoreCargo, car)
    end
    pcall(abortBuild)
    for _, b in ipairs(boxes) do
        pcall(drop, b)
    end
    log_now("descarregado (" .. tostring(reason) .. ")")
end)

log_now("MuseSound3D v5.15 carregado — Fase 3.16 (abafamento por categoria: cacamba aberta nao abafa, porta-malas fechado abafa como antes; painel estatico + rolagem nativa + debounce do F4 + filtro de setas + teclas F6+Insert com hold, F6 primeiro; teclado desligado, só F4; trava igual à v5.3) — aperte F4 no jogo")

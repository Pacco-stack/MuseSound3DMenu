# MuseSound3DMenu v0.2.1 — menu NATIVO integrado

Menu nativo (estilo Kerosene) do MuseSound3D, integrado ao mod de som.
Por ordem do Juan (2026-12-28 23:08): "na proxima atualização ja faz o
menu e o mod do som junto" + 23:09 "já vai adiantando ai" + 23:57
"faz o menu novo o mais semelhante possivel a esse" (preview v6.1).

**Não é o mod de som.** O mod continua sendo o plugin MuseSound3DBox
0.3.16 + o `.luau` v5.15. Este `.asi` é SÓ o menu — e ele fala com o
mod por eventos do host (ver §1).

## 0. v0.2.1 — o que mudou (consertos do teste em jogo da v0.2.0)

O teste da v0.2.0 (2026-12-28 23:44–23:48, logs `MuseSound3DMenu.log`
+ `vise-5b8893db.log`) provou 3 bugs:

1. **Botões não faziam nada** — o vise log repetia `[ERROR]
   MuseSound3D.luau:1752: attempt to index nil with 'queue_action'`
   (~40x). Causa: o handler de `ms3d:ui_cmd` estava registrado ~360
   linhas ANTES de `local ACT = {}` (linha 2102) e chamava
   `ACT.queue_action` com o GLOBAL `ACT` (nil). Só o `pan_invert`
   funcionava (tratado antes da chamada a ACT). **Conserto:** o
   handler mora agora DEPOIS de `local ACT = {}` (o registro de
   evento não depende de ordem — o host só entrega no tick — mas o
   handler precisa nascer depois do local que ele usa). Prova
   offline nova: o harness com o `luau` real carrega o calço e chama
   o handler com `play_pause`/`pan_invert`/`vol_plus` sem erro
   (o parse sozinho NÃO pegaria esse bug — é escopo em tempo de
   carga, não sintaxe). Ver §3.
2. **"Som: ausente"** — o vise log lista os plugins e NÃO tinha o
   `MuseSound3DBox.asi`: o Juan tirou o `.asi` do som ao trocar os
   arquivos. Instalação, não código — mas agora está no §5 em
   negrito: o Box 0.3.16 tem que estar em `plugins/` junto.
3. **Câmera presa na 2ª abertura + MsgHook falhando** — o log mostra
   `AVISO WH_GETMESSAGE falhou (GetLastError=1158)` a partir da 6ª
   abertura (sessão 1) / 4ª (sessão 2), e `wm_in` congelava. 1158 é
   ERROR_NO_MORE_USER_HANDLES: a quota de objetos USER do processo
   esgotou (o nosso código cria no máximo 1 gancho por ciclo — 6
   ciclos não esgotam 10.000 sozinhos; o processo já está perto da
   quota por outros motivos e o nosso `SetWindowsHookEx` é o canário).
   **Consertos:** (a) o MsgHook registra QUAL passo falhou
   (`GetModuleHandleExW` vs `SetWindowsHookExW`, com o erro colhido
   imediatamente) + fg/tid/pid + a contagem de objetos USER
   (`user=` no status de 10 s — mostra a tendência no próximo
   teste); (b) o retorno do `UnhookWindowsHookEx` passou a ser
   checado (antes era ignorado — se falhasse, o gancho ficava e o
   handle se perdia); (c) o retorno do `RIDEV_REMOVE` passou a ser
   checado (a linha "DESREGISTRADO" podia mentir) e a contagem de
   registros de raw input é logada depois do REMOVE; (d) **a janela
   só-de-mensagens agora é UM CICLO POR ABERTURA** — criada no
   `open_menu()`, destruída no `close_menu()` (o binário retoma a
   thread "after temporary window closed"; na v0.2.0 ela vivia a
   sessão inteira e a thread nunca recebia o sinal). Ver §4.
4. **Hitches de 107 ms** — o vise log tinha `[WARN] perf hitch:
   severe 107544us top MuseSound3DMenu 107102us`. O hitch veio na
   primeira rajada de cliques (23:45:38), não na primeira abertura
   (23:45:16, sem hitch) — fonte descartada. Suspeito: cada linha de
   log era `WriteFile` + `FlushFileBuffers` (sincroniza o disco). O
   logger agora tem buffer: o flush vai ao disco quando acumula 4 KB
   ou 500 ms (ou no fechamento); o cabeçalho de abertura continua
   com flush imediato (diagnóstico de crash).
5. **Redesenho v6.1** (ordem do Juan 23:57): o menu agora é o desenho
   do preview — janela 580×500, cabeçalho azul-marinho com logo +
   "MuseSound3D / SOM NA CAIXA" + modo BLUETOOTH/PENDRIVE, 3 abas
   (Tocando / Seções / Luzes LED), título grande Bluetooth/Pendrive,
   "Fonte: ...", transporte em 5 pílulas, álbuns, inverter
   vermelho/verde, barra do player (capa + faixa + volume -/barra/+/%
   ) e rodapé ("Última ação", "F4 fecha — v0.2.1", diagnóstico). As
   abas Seções e Luzes LED mostram "Em breve" — o conteúdo é a
   fatia 2 e 3. Ver §2 e a lista honesta do que o nativo NÃO faz.

**O que o nativo NÃO consegue fazer (lista honesta, como o ESTUDO
da v6.1):** botão circular com ícone (o `draw_rect` aceita
arredondamento — os botões são pílulas, não círculos); glifos
▶ ⏮ ↻ ■ (os rótulos são texto: `|<<`, `>`, `>>|`, "Parar",
"Atualizar"); capa de álbum / artista (não há fonte de dados — a
capa é um quadrado azul com "M" e a faixa é o texto do
`ms3d:status`); cabeçalho/rodapé fixo separado (a janela É o painel
— cabeçalho e rodapé são fileiras desenhadas dentro dela); título
itálico e slider azul com bolinha branca (o próprio preview avisa
que o jogo não reproduz).

## 1. Arquitetura — DOIS plugins + calço mínimo no .luau (caminho (b))

Decisão tomada com evidência, antes de codar (dois investigadores em
paralelo, 2026-12-28 ~23:10):

- **Caminho (b) — ESCOLHIDO.** O menu emite UM evento novo,
  `ms3d:ui_cmd {"action": "<id>"}`, pelo `Host::emit_event` do SDK
  VISE (`vise.hpp`; `vise_host_api_v1::emit_event`, `vise.h:480-493` —
  nome ≤128 bytes, payload ≤32.768 bytes; entrega síncrona no script
  tick thread sem `DEFERRED`, senão enfileirada; "safe to call from
  any thread, init, or overlay UI"; callbacks sempre no script tick
  thread). O plugin de áudio já assina eventos por nome
  (`api.subscribe_event`, `plugin.cpp:1125-1160`) e o sentido contrário
  já funciona em produção (o plugin emite `ms3d:status`/`notice`/`beat`
  em C++ e o `.luau` consome). O calço no `.luau` (v5.15 +
  `NATIVE_MENU`, 59 linhas a mais) despacha o `ui_cmd` para a camada
  de ação que JÁ EXISTE (`ACT.queue_action` → `ACT.run_action`) e
  devolve o estado em `ms3d:ui_state {volume, fonte, pan}` quando muda.
  O menu assina `ms3d:status`, `ms3d:notice` e `ms3d:ui_state`.
  **Zero linhas mudadas no MuseSound3DBox 0.3.16** (testado em jogo,
  "o abafamento ficou perfeito"). Condições: o `.luau` não emite em
  paralelo (o calço é o único emissor dos comandos); o `ms3d:car`
  continua fluindo a cada tick pelo calço (o plugin desvincula por
  timeout); o menu emite do tick (síncrono); o rodapé avisa quando o
  mod de som não responde (`Som: ausente`).
- **Caminho (a) — REJEITADO (um .asi só, absorvendo o motor de áudio).**
  O motor em si é quase todo portável sem alteração (~4.400 linhas
  sem o minimp3, ~90% reaproveitáveis: captura, DSP, saída, ring,
  beat, config, log, `mp3/`). Mas o trabalho real está FORA do motor:
  o `spatial()` + o vínculo ao veículo + o gerenciador de caixas +
  a máquina de estado do menu vivem no `.luau` e teriam que ser
  reescritos em C++ contra natives do jogo que o spike nunca chamou
  e o SDK não provou expor (a maior incógnita — inclui o fix de
  abafamento da v0.3.16 para picapes, que vive no `.luau`). Além
  disso: fundir 4 threads de áudio + tick + HUD num módulo só, com
  ordem de shutdown crítica (um bug no menu silenciaria a caixa);
  e perder o `.luau` como válvula de escape e velocidade de iteração
  (hoje menu/spatial/caixas são texto editável sem rebuild; depois,
  cada ajuste exigiria rebuild C++ + Actions + reteste completo).

## 2. Fatia 1 (esta versão) — casca F4 + TOCANDO (desenho v6.1)

Janela 580×500 no canto superior esquerdo, desenho por `register_hud`
(`vise_draw_api_v1`), cursor de software modo 1 (padrão — o modo 0
provou não aparecer em jogo), clique por evento LL, trava de câmera
por registro de raw input + MsgHook, bloqueio ViceHook. Sem Insert/F6
para o cursor. Sem dependência de Kerosene.

Cabeçalho: logo azul "M" + "MuseSound3D / SOM NA CAIXA" + modo
BLUETOOTH/PENDRIVE (2 botões — a fonte ativa é azul). Abas: Tocando /
Seções / Luzes LED (estado local do menu — não emitem `ui_cmd`; o
menu sempre abre em Tocando). Tela Tocando (desenho aprovado v6.1,
adaptado ao nativo: botões em pílula com texto — o draw não tem botão
redondo nem os glifos ▶ ⏮ ↻ ■):

| Controle | Ação (`ms3d:ui_cmd`) | O que faz no calço |
|---|---|---|
| BLUETOOTH | `src_spotify` | fonte Spotify (vincula o carro atual) |
| PENDRIVE | `src_pasta` | fonte Pendrive (vincula o carro atual) |
| Atualizar | `refresh_list` | relê a pasta MuseSound3D-Musicas |
| `\|<<` | `prev` | faixa anterior |
| `>` / `\|\|` | `play_pause` | Tocar/Pausar (rótulo segue o `sounding` real; botão azul) |
| Parar | `stop` | desliga a fonte |
| `>>\|` | `next` | próxima faixa |
| `<< Album anterior` | `album_prev` | álbum anterior (só MP3) |
| `Proximo album >>` | `album_next` | próximo álbum (só MP3) |
| Inverter lados: OFF/ON | `pan_invert` | inverte o pan esquerda/direita (vermelho/verde) |
| `-` / barra / `+` / `%` | `vol_minus` / `vol_plus` | volume 0–150%, passos de 10 |

Título grande: "Bluetooth" ou "Pendrive" (a fonte atual). Linha
"Fonte: Spotify/Pendrive — Tocando/Pausado". Barra do player: capa
(quadrado azul "M") + faixa atual (do `ms3d:status`, truncada) +
volume. Rodapé: "Última ação" (do `ms3d:notice`), "F4 fecha —
v0.2.1", "Som: ok/ausente — ViceHook — raw — cliques — ui_cmd". O
estado local (volume, fonte, pan, tocando) é OTIMISTA e corrigido no
próximo tick pelo `ms3d:ui_state` / `ms3d:status` do calço.

## 3. O calço `.luau` (MuseSound3D.luau, v5.15 + 69 linhas)

- `local NATIVE_MENU = true` no topo.
- Toggle F4 do `.luau` guardado: `if not NATIVE_MENU and
  pressed("F4")` — sem ele os DOIS menus abririam e o Insert+F6 do
  `.luau` brigaria com o cursor absoluto do nativo. Com o calço, o
  `ms3d:menu` nunca dispara (o `menu_open` não muda).
- Handler `ms3d:ui_cmd`: aceita tabela ou string JSON, despacha para
  `ACT.queue_action(action)` (a mesma fila do menu `.luau`); o
  `pan_invert` é só estado (o `spatial()` lê `S.pan_invert` a cada
  frame) + persiste. **v0.2.1: o handler mora DEPOIS de
  `local ACT = {}`** — na v0.2.0 ele estava ~360 linhas antes e
  chamava `ACT.queue_action` com o GLOBAL `ACT` (nil): todo `ui_cmd`
  quebrava no jogo com "attempt to index nil with 'queue_action'"
  (só o `pan_invert` funcionava). A ordem de registro não importa
  (o host só entrega no tick) — o que importa é o handler nascer
  depois do local que ele usa.
- Tick emite `ms3d:ui_state {volume, fonte, pan}` SÓ quando muda
  (tabela, nunca string JSON).
- **Todo o resto é o v5.15 puro**: spatial, muffling por categoria
  (3.16), trava de input, LEDs, caixas, portas, carga, diagnóstico.
  Fallback: v5.15 puro SEM este `.asi` — o menu `.luau` volta sozinho.

## 4. Câmera — o conserto da v0.1.3 (janela só-de-mensagens) + v0.2.1 (ciclo por abertura)

O teste da v0.1.3 (log `MuseSound3DNativeSpike-89cef775.log`, sessão
23:08:47) mostrou `AVISO registro raw input FALHOU (GetLastError=87)`
em TODAS as aberturas e `raw=off` sempre — o clique estava perfeito
(46 acertos, 0 perdidos). Diagnóstico: erro 87 é
ERROR_INVALID_PARAMETER — `RegisterRawInputDevices` com
`RIDEV_INPUTSINK` EXIGE um hwnd válido; a v0.1.3 passava `nullptr`.
O mecanismo do binário NÃO foi refutado (o registro nem chegou a
acontecer). **Conserto (v0.2.0):** o plugin cria uma JANELA
SÓ-DE-MENSAGENS (`HWND_MESSAGE`, invisível) e registra o
`RIDEV_INPUTSINK` com esse hwnd; no fechamento, `RIDEV_REMOVE` com o
mesmo hwnd. É essa janela que recebe o raw input — e é o registro
com alvo válido que, pelo mecanismo do binário ("another component
took the raw mouse input"), deve pausar a thread dedicada do runner.
Fail-open: se o registro falhar, loga o GetLastError e segue com o
WM_INPUT como 2ª camada.

**v0.2.1 — ciclo por abertura (o teste da v0.2.0 travou a câmera na
2ª abertura):** a janela vivia a sessão inteira (criada no init) —
mas o binário diz que a thread retoma "after temporary window
closed": o gatilho de retomada é FECHAR a janela-alvo, não o
`RIDEV_REMOVE`. Agora a janela nasce no `open_menu()` e morre no
`close_menu()` (DEPOIS do REMOVE — o REMOVE vem primeiro, a
destruição é o segundo gatilho). Efeito colateral bom: a janela
agora nasce na thread do tick (a mesma que drena os WM_INPUT),
então o `drain_raw_input` passa a funcionar de fato (antes a janela
era do init, outra thread, e o `PeekMessageW` do tick não via nada).
Além disso: o retorno do `RIDEV_REMOVE` é checado (em falha, AVISO
+ GetLastError e o registro é mantido — o próximo fechamento tenta
de novo) e a contagem de `GetRegisteredRawInputDevices` é logada
depois do REMOVE (prova de que o nosso registro sumiu). O MsgHook
também ganhou diagnóstico por passo (qual chamada falhou +
fg/tid/pid + objetos USER) e o desinstalar checado — o 1158 do teste
v0.2.0 é a quota de objetos USER do processo (ver §0 item 3).

## 5. Instalação (teste)

Jogo FECHADO. Na pasta `C:\Users\Armel\AppData\Local\vodka`:

1. `plugins\MuseSound3DMenu.asi` (novo) + `plugins\MuseSound3DMenu.ini`
   (novo, já vem com `cursor_mode=1`).
2. `scripts\MuseSound3D.luau` — **trocar pelo CALÇO desta versão**
   (não o v5.15 puro). Guarde o v5.15 puro como reserva.
3. `plugins\MuseSound3DBox.asi` 0.3.16 fica como está (NÃO troca) —
   **e tem que ESTAR lá: no teste da v0.2.0 ele estava ausente (o
   Juan tirou ao trocar os arquivos) e o menu mostrou "Som:
   ausente" — sem ele nenhum botão faz som.**
4. Remova o spike antigo (`MuseSound3DNativeSpike.asi`/`.ini`), se
   ainda estiver lá.

Abrir o jogo, apertar F4. O menu abre com o cursor de software; mover
o mouse NÃO pode mover a câmera; clicar em cada botão da Tocando tem
que agir (Tocar/Pausar, próxima, volume, trocar a fonte); fechar com
F4 — a câmera volta a mexer normal. **Enviar o log
`MuseSound3DMenu.log`** (ao lado da `.asi`).

**Rollback:** jogo fechado, apague `MuseSound3DMenu.asi`/`.ini` e
volte o `MuseSound3D.luau` v5.15 puro — o menu `.luau` volta sozinho.

## 6. O que SÓ o teste no jogo pode provar

- **Botões agindo:** o harness prova que o handler enfileira
  offline, mas só o jogo prova que o `ui_cmd` chega ao calço e a
  ação executa (o vise log NÃO pode ter mais o erro da linha 1752;
  o status de 10 s mostra `ponte=on ev_tx=N ev_rx=N`).
- **Câmera travando E destravando em ciclos repetidos:** a janela
  por ciclo é o conserto do "travou na 2ª vez e não destravou mais"
  — abrir/fechar o menu várias vezes seguidas: a câmera NÃO pode
  mexer com o menu aberto e TEM que voltar a mexer ao fechar, em
  todo ciclo. O log tem que mostrar `janela de raw input criada`
  + `raw input REGISTRADO` em cada abertura e `DESREGISTRADO
  (registros restantes: N)` + `janela de raw input destruida` em
  cada fechamento, sem `AVISO RIDEV_REMOVE FALHOU` e sem 1158
  (o `user=` do status mostra a tendência da quota).
- **Hitches:** o log com buffer deve sumir com o hitch de 107 ms
  do vise log (o `top MuseSound3DMenu` não pode mais aparecer no
  `[WARN] perf hitch`).
- **Cursor/click em jogo:** o modo 1 e o LL já foram provados no
  spike (v0.1.2: 117 acertos, 0 perdidos), mas a janela maior e os
  12 botões + 3 abas são novos — clicar em cada um e nas abas
  (Seções/Luzes LED mostram "Em breve").

## 7. Próxima fatia

Seções: Caixas (Adicionar/Remover/Posicionar), Alto-falantes, Portas
e carga, Diagnóstico. Depois: Luzes LED. O `.luau` painel Fase 1
continua como plano B (menu `.luau` com o desenho v6.1).

## 8. Histórico (spike v0.1.0–v0.1.3)

- **v0.1.0** (2026-12-28 ~21:34): janela desenha por `register_hud`;
  cursor absoluto por ShowCursor (modo 0) + software (modo 1);
  `blockGameInput` do ViceHook. Teste: a janela DESENHA, mas o cursor
  do SO não aparece (modo 0) e a câmera continua mexendo.
- **v0.1.0 modo 1** (~22:05): o cursor de software APARECE e o botão
  TESTE foi acertado 2x — o menu nativo PODE ser clicado. Depois só
  2 cliques registraram (poll ~30x/s perdia toques rápidos).
- **v0.1.1** (~22:19): clique por bit 0 (PRESSED) + F6 para a câmera.
  Teste (~22:28): F6 REFUTADO (a câmera continuou mexendo) e 0
  cliques em 20 s (não dá para distinguir "não clicou" de "perdeu").
- **v0.1.2** (~22:41): clique por gancho WH_MOUSE_LL (primário, com
  "botao visto" para cada pressionar) + WM_INPUT comido (câmera).
  Teste (~22:55): CLIQUE PERFEITO (117 acertos, 0 perdidos); câmera
  NÃO travou (`wm_in=0/0` sempre — o jogo drena por
  `GetRawInputBuffer`, não pela bomba da janela).
- **v0.1.3** (~22:55): câmera por REGISTRO de raw input
  (`RIDEV_INPUTSINK`, sem janela-alvo). Teste (~23:10): registro
  FALHOU com erro 87 em todas as aberturas (NULL com INPUTSINK);
  clique perfeito (46 acertos). O conserto (janela só-de-mensagens)
  está na v0.2.0 (§4).
- **v0.2.0** (~23:30): menu integrado (ponte `ms3d:ui_cmd` + calço).
  Teste (~23:44–23:48): o painel ABRE, o clique funciona (38
  cliques) e a trava de câmera FUNCIONA (raw REGISTRADO em toda
  abertura) — mas os botões NÃO fazem nada (erro 1752, ACT nil —
  §0 item 1), o "Som: ausente" (Box 0.3.16 fora — §0 item 2), a
  câmera trava na 2ª abertura e não destrava (janela vivendo a
  sessão inteira + MsgHook com 1158 — §0 item 3) e hitches de 107 ms
  (§0 item 4). Os consertos estão na v0.2.1 (§0).

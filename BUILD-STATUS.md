# MuseSound3DMenu — BUILD-STATUS.md

## Status: v0.2.1 pronta para o build no GitHub Actions

Menu nativo INTEGRADO (estilo Kerosene) — v0.2.1. Data: 2026-12-29.
Consertos do teste em jogo da v0.2.0 (23:44–23:48) + redesenho v6.1
(ordem do Juan 23:57). Por ordem do Juan (23:08 "na proxima
atualização ja faz o menu e o mod do som junto"; 23:09 "já vai
adiantando ai").

## O que mudou da v0.2.0 para a v0.2.1

1. **Bug ACT (os botões não faziam nada):** o handler de
   `ms3d:ui_cmd` saiu de ~1744 para depois de `local ACT = {}`
   (linha 2081) — na v0.2.0 ele chamava `ACT.queue_action` com o
   GLOBAL `ACT` (nil) e todo `ui_cmd` quebrava com "attempt to index
   nil with 'queue_action'" (~40x no vise log). O calço tem agora
   3.978 linhas (3.909 + 59 do calço + 10 do conserto ACT), diff de
   73 linhas vs o v5.15 puro (só as regiões do calço + o conserto).
2. **Câmera presa na 2ª abertura:** a janela só-de-mensagens é UM
   CICLO POR ABERTURA (criada no `open_menu()`, destruída no
   `close_menu()` — o binário retoma a thread "after temporary window
   closed"); o retorno do `RIDEV_REMOVE` é checado + contagem de
   registros logada; o MsgHook registra QUAL passo falhou +
   fg/tid/pid + objetos USER (`user=` no status) e o desinstalar é
   checado (o 1158 do teste é a quota de objetos USER do processo).
3. **Hitches de 107 ms:** o logger tem buffer (flush a 4 KB ou
   500 ms, ou no fechamento; cabeçalho de abertura com flush
   imediato).
4. **Redesenho v6.1:** janela 580×500, cabeçalho (logo + título +
   modo BLUETOOTH/PENDRIVE), 3 abas (Tocando / Seções / Luzes LED —
   as duas últimas mostram "Em breve"), título grande, "Fonte:",
   transporte em 5 pílulas, álbuns, inverter vermelho/verde, barra
   do player (capa + faixa + volume -/barra/+/%), rodapé ("Última
   ação", "F4 fecha — v0.2.1", diagnóstico). A fonte tem botão
   PRÓPRIO por modo (não é mais um toggle). Paleta do preview
   (#0d121c, #2E7CF6, etc.). O que o nativo NÃO faz está no README
   §0 (botão circular, glifos ▶ ⏮ ↻ ■, capa/artista, cabeçalho
   fixo separado, título itálico, slider com bolinha).
5. **Cabeçalho do log:** "MuseSound3DMenu v0.2.1 start" (era v0.1.3
   na v0.2.0). Versão bumpada em `kVersion`, CMake, workflow,
   `.ini`, rodapé (`v%s`).

## Verificado nesta VM (2026-12-29 ~00:05)

- `g++ -fsyntax-only -std=c++20` com os headers REAIS do VISE SDK +
  o stub em `smoke/win-stubs/`: **OK** (exit 0).
- `python3 smoke/check_menu_nativo.py`: **220/220 passed, 0 failed**
  (194 antigos + 26 novos: ordem do ACT, janela por ciclo, retorno
  do REMOVE + contagem, diagnóstico do MsgHook por passo + user=,
  log com buffer, layout v6.1, 12 botões + 3 abas, hit-test com tab).
- `luau-compile --only-parse` (Luau compilado do fonte nesta VM,
  `~/workspace/spotify-box-research/luau-src/build/luau-compile` —
  o `/tmp/luau-src/` antigo não existe mais; o rebuild é persistente
  agora): **OK** no calço `MuseSound3D.luau` (3.978 linhas,
  md5 `f7c9ef283e2946901875292559f278b6`) e no v5.15 puro
  (3.909 linhas).
- **Harness de carga (novo):** o `luau` real (mesmo build) carrega o
  calço com um `vise` falso e chama o handler de `ms3d:ui_cmd` com
  `play_pause` / `pan_invert` / `vol_plus` — **HARNESS PASS**
  (o parse sozinho NÃO pega o bug do ACT; a carga prova que
  `ACT.queue_action` resolve o LOCAL). Arquivos:
  `smoke/harness-prelude.luau` + `smoke/harness-epilogue.luau`
  (o check script concatena e roda; o CLI não tem dofile e o
  `require` isola os globais — ver o comentário do prelude).
- Calço vs v5.15: **diff de 73 linhas mudadas** (só as regiões do
  calço + o conserto ACT, com o comentário de 10 linhas da v0.2.1).
  Todo o resto é o v5.15 puro, byte a byte.

## O que vai para o repo (Pacco-stack/MuseSound3DMenu)

12 arquivos no zip de fontes (`MuseSound3DMenu-v0.2.1-src.zip`):

- `src/menu.cpp` (2.362 linhas) + `src/log.cpp` + `src/log.h`
- `MuseSound3D.luau` (calço v5.15 + NATIVE_MENU + conserto ACT,
  3.978 linhas)
- `MuseSound3DMenu.ini` (`cursor_mode=1` — padrão provado em jogo)
- `CMakeLists.txt` (alvo `MuseSound3DMenu`, `.asi`, v0.2.1)
- `.github/workflows/build-windows.yml` (artefato
  `MuseSound3DMenu-v0.2.1-windows-x64`: `.asi` + `.ini` + `.luau`
  calço + README + BUILD-STATUS)
- `README.md`, `BUILD-STATUS.md`
- `smoke/check_menu_nativo.py` + `smoke/win-stubs/windows.h` +
  `smoke/harness-prelude.luau` + `smoke/harness-epilogue.luau`

O plugin de áudio (MuseSound3DBox 0.3.16) NÃO muda e NÃO vai neste
build. O spike v0.1.3 NÃO é mais entregue (o integrado o substitui).

## Build (GitHub Actions, como o spike)

MSVC x64, VISE SDK v1.1.0 (mesmo workflow do spike). Artefato
`MuseSound3DMenu-v0.2.1-windows-x64` com `.asi` + `.ini` + `.luau`
calço. O `.luau` do artefato é o CALÇO — o Juan troca os DOIS
arquivos novos (`.asi` do menu + `.luau` calço) e MANTÉM o
MuseSound3DBox.asi 0.3.16 — **e o Box 0.3.16 tem que ESTAR em
`plugins/`** (no teste da v0.2.0 ele estava ausente e o menu mostrou
"Som: ausente").

## Pendente (só o teste no jogo prova)

- Os 12 botões da Tocando + as 3 abas agindo de verdade (o vise log
  NÃO pode ter mais o erro da linha 1752; o status de 10 s mostra
  `ponte=on ev_tx=N ev_rx=N`; Seções/Luzes LED mostram "Em breve").
- Câmera travando E destravando em ciclos repetidos (abrir/fechar
  várias vezes: sem mexer com o menu aberto, mexendo normal ao
  fechar, em TODO ciclo — o log mostra `janela de raw input criada`
  + `REGISTRADO` em cada abertura e `DESREGISTRADO (registros
  restantes: N)` + `janela de raw input destruida` em cada
  fechamento, sem `AVISO RIDEV_REMOVE FALHOU` e sem 1158; o `user=`
  do status mostra a tendência da quota).
- Hitches: o `top MuseSound3DMenu` não pode mais aparecer no
  `[WARN] perf hitch` do vise log.
- O som no jogo é do Juan (o menu só emite os comandos; o Box
  0.3.16 tem que estar instalado — ver acima).

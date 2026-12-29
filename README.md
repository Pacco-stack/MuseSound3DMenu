# MuseSound3DMenu v0.2.0 — menu NATIVO integrado

Menu nativo (estilo Kerosene) do MuseSound3D, integrado ao mod de som.
Por ordem do Juan (2026-12-28 23:08): "na proxima atualização ja faz o
menu e o mod do som junto" + 23:09 "já vai adiantando ai".

**Não é o mod de som.** O mod continua sendo o plugin MuseSound3DBox
0.3.16 + o `.luau` v5.15. Este `.asi` é SÓ o menu — e ele fala com o
mod por eventos do host (ver §1).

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

## 2. Fatia 1 (esta versão) — casca F4 + TOCANDO

Janela 520×560 no canto superior esquerdo, desenho por `register_hud`
(`vise_draw_api_v1`), cursor de software modo 1 (padrão — o modo 0
provou não aparecer em jogo), clique por evento LL, trava de câmera
por registro de raw input + MsgHook, bloqueio ViceHook. Sem Insert/F6
para o cursor. Sem dependência de Kerosene.

Tela Tocando (desenho aprovado v6.1, adaptado ao nativo: botões
retangulares com texto — o draw não tem botão redondo nem os glifos
▶ ⏮ ↻ ■):

| Controle | Ação (`ms3d:ui_cmd`) | O que faz no calço |
|---|---|---|
| Título Bluetooth/Pendrive | `src_pasta` / `src_spotify` | troca a fonte (vincula o carro atual) |
| Atualizar | `refresh_list` | relê a pasta MuseSound3D-Musicas |
| `\|<<` | `prev` | faixa anterior |
| `>` / `\|\|` | `play_pause` | Tocar/Pausar (rótulo segue o `sounding` real) |
| Parar | `stop` | desliga a fonte |
| `>>\|` | `next` | próxima faixa |
| `<< Album anterior` | `album_prev` | álbum anterior (só MP3) |
| `Proximo album >>` | `album_next` | próximo álbum (só MP3) |
| Inverter lados: OFF/ON | `pan_invert` | inverte o pan esquerda/direita |
| `-` / `+` + barra | `vol_minus` / `vol_plus` | volume 0–150%, passos de 10 |

Rodapé: "Última ação" (do `ms3d:notice`), "Som: ok/ausente",
mouse/ViceHook/raw, contadores. O estado local (volume, fonte, pan,
tocando) é OTIMISTA e corrigido no próximo tick pelo `ms3d:ui_state`
/ `ms3d:status` do calço.

## 3. O calço `.luau` (MuseSound3D.luau, v5.15 + 59 linhas)

- `local NATIVE_MENU = true` no topo.
- Toggle F4 do `.luau` guardado: `if not NATIVE_MENU and
  pressed("F4")` — sem ele os DOIS menus abririam e o Insert+F6 do
  `.luau` brigaria com o cursor absoluto do nativo. Com o calço, o
  `ms3d:menu` nunca dispara (o `menu_open` não muda).
- Handler `ms3d:ui_cmd`: aceita tabela ou string JSON, despacha para
  `ACT.queue_action(action)` (a mesma fila do menu `.luau`); o
  `pan_invert` é só estado (o `spatial()` lê `S.pan_invert` a cada
  frame) + persiste.
- Tick emite `ms3d:ui_state {volume, fonte, pan}` SÓ quando muda
  (tabela, nunca string JSON).
- **Todo o resto é o v5.15 puro**: spatial, muffling por categoria
  (3.16), trava de input, LEDs, caixas, portas, carga, diagnóstico.
  Fallback: v5.15 puro SEM este `.asi` — o menu `.luau` volta sozinho.

## 4. Câmera — o conserto da v0.1.3 (janela só-de-mensagens)

O teste da v0.1.3 (log `MuseSound3DNativeSpike-89cef775.log`, sessão
23:08:47) mostrou `AVISO registro raw input FALHOU (GetLastError=87)`
em TODAS as aberturas e `raw=off` sempre — o clique estava perfeito
(46 acertos, 0 perdidos). Diagnóstico: erro 87 é
ERROR_INVALID_PARAMETER — `RegisterRawInputDevices` com
`RIDEV_INPUTSINK` EXIGE um hwnd válido; a v0.1.3 passava `nullptr`.
O mecanismo do binário NÃO foi refutado (o registro nem chegou a
acontecer). **Conserto (nesta versão):** o plugin cria uma JANELA
SÓ-DE-MENSAGENS (`HWND_MESSAGE`, invisível) no init e registra o
`RIDEV_INPUTSINK` com esse hwnd; no fechamento, `RIDEV_REMOVE` com o
mesmo hwnd; a janela é destruída no shutdown. É essa janela que
recebe o raw input — e é o registro com alvo válido que, pelo
mecanismo do binário ("another component took the raw mouse input"),
deve pausar a thread dedicada do runner. Fail-open: se o registro
falhar, loga o GetLastError e segue com o WM_INPUT como 2ª camada.

## 5. Instalação (teste)

Jogo FECHADO. Na pasta `C:\Users\Armel\AppData\Local\vodka`:

1. `plugins\MuseSound3DMenu.asi` (novo) + `plugins\MuseSound3DMenu.ini`
   (novo, já vem com `cursor_mode=1`).
2. `scripts\MuseSound3D.luau` — **trocar pelo CALÇO desta versão**
   (não o v5.15 puro). Guarde o v5.15 puro como reserva.
3. `plugins\MuseSound3DBox.asi` 0.3.16 fica como está (NÃO troca).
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

- **Câmera com a janela válida:** se o registro com `HWND_MESSAGE`
  também falhar no jogo, o próximo passo é investigar como o
  Kerosene registra (ele importa `GetRawInputData` + `GameInputCreate`)
  — mas só depois do teste, não agora. Se falhar, o log mostra o
  `GetLastError` e o `raw=off` no status de 10 s.
- **Ponte em jogo:** o `ui_cmd` chegar ao calço e o `ui_state` voltar
  (o status de 10 s mostra `ponte=on ev_tx=N ev_rx=N`).
- **Cursor/click em jogo:** o modo 1 e o LL já foram provados no
  spike (v0.1.2: 117 acertos, 0 perdidos), mas a janela maior e os 11
  botões são novos.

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

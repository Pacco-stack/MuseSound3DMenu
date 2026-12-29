# MuseSound3DMenu — BUILD-STATUS.md

## Status: v0.2.0 pronta para o build no GitHub Actions

Menu nativo INTEGRADO (estilo Kerosene) — v0.2.0. Data: 2026-12-28.
Por ordem do Juan (23:08 "na proxima atualização ja faz o menu e o
mod do som junto"; 23:09 "já vai adiantando ai").

## Verificado nesta VM (2026-12-28 ~23:30)

- `g++ -fsyntax-only -std=c++20` com os headers REAIS do VISE SDK +
  o stub em `smoke/win-stubs/`: **OK** (exit 0). Dois erros reais
  encontrados e corrigidos no caminho: o callback de evento do SDK é
  `vise_event_fn = void(void*, vise_str_view, vise_str_view)` (sem
  flags — o `vise_str_view` tem `data` + `len`, não `size`).
- `python3 smoke/check_menu_nativo.py`: **194/194 passed, 0 failed**
  (133 do spike — casca, cursor, clique LL, câmera raw+WM_INPUT,
  F4 — + 61 novos: ponte ms3d:*, ações do Tocando, calço .luau,
  parsers JSON, roteamento, hit-test dos 11 botões).
- `luau-compile --only-parse` (Luau compilado do fonte nesta VM,
  `/tmp/luau-src/build/luau-compile`): **OK** no calço
  `MuseSound3D.luau` (3.968 linhas) e no v5.15 puro (3.909 linhas).
- Calço vs v5.15: **diff de 63 linhas mudadas** em 4 regiões só
  (cabeçalho + `NATIVE_MENU`, handler `ms3d:ui_cmd`, guarda do F4,
  emit `ms3d:ui_state`). Todo o resto é o v5.15 puro, byte a byte.

## O que vai para o repo (novo — NÃO subir ainda)

Repo próprio (a decidir com o pai: mesmo repo do spike
`Pacco-stack/MuseSound3DNativeSpike` renomeado, ou repo novo
`Pacco-stack/MuseSound3DMenu`): 11 arquivos no zip de fontes
(`MuseSound3DMenu-v0.2.0-src.zip`):

- `src/menu.cpp` (ex-`spike.cpp`, ~2.000 linhas) + `src/log.cpp` +
  `src/log.h`
- `MuseSound3D.luau` (calço v5.15 + NATIVE_MENU, 3.968 linhas)
- `MuseSound3DMenu.ini` (`cursor_mode=1` — padrão provado em jogo)
- `CMakeLists.txt` (alvo `MuseSound3DMenu`, `.asi`, v0.2.0)
- `.github/workflows/build-windows.yml` (artefato
  `MuseSound3DMenu-v0.2.0-windows-x64`: `.asi` + `.ini` + `.luau`
  calço + README + BUILD-STATUS)
- `README.md`, `BUILD-STATUS.md`
- `smoke/check_menu_nativo.py` + `smoke/win-stubs/windows.h`

O plugin de áudio (MuseSound3DBox 0.3.16) NÃO muda e NÃO vai neste
build. O spike v0.1.3 NÃO é mais entregue (o integrado o substitui).

## Build (GitHub Actions, como o spike)

MSVC x64, VISE SDK v1.1.0 (mesmo workflow do spike). Artefato
`MuseSound3DMenu-v0.2.0-windows-x64` com `.asi` + `.ini` + `.luau`
calço. O `.luau` do artefato é o CALÇO — o Juan troca os DOIS
arquivos novos (`.asi` do menu + `.luau` calço) e MANTÉM o
MuseSound3DBox.asi 0.3.16.

## Pendente (só o teste no jogo prova)

- Câmera com a janela só-de-mensagens (o registro da v0.1.3 falhou
  com erro 87 — o conserto está nesta versão, §4 do README).
- Ponte `ui_cmd`/`ui_state` em jogo (`ponte=on ev_tx/ev_rx` no
  status de 10 s do `MuseSound3DMenu.log`).
- Os 11 botões da Tocando agindo de verdade (o hit-test e o
  roteamento estão verificados offline; o som no jogo é do Juan).

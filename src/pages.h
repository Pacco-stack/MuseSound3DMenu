#pragma once

// Itens das abas (gerado). cmd = "acao[:arg[:arg]]" enviado ao .luau.
struct Item { const char* label; const char* cmd; };
struct Section { int tab; const char* title; int cols; const Item* items; int n; };

// Tab 0 — Tocando (cartões de atalho laterais, sem grade de itens).
constexpr Item kItems0[] = {};

// Tab 1 — CAIXAS
constexpr Item kItems1[] = {
    {"Dupla Rubi", "pick_model:1"}, {"Deck Verde 20", "pick_model:2"},
    {"Trio Prata", "pick_model:3"}, {"Torre Grafite", "pick_model:4"},
    {"Quadra Vermelha", "pick_model:5"}, {"Mural 6", "pick_model:6"},
    {"Mini Trio", "pick_model:7"}, {"GL15", "pick_model:8"},
    {"GL15 Bass", "pick_model:9"}, {"Dupla Rubi GL", "pick_model:10"},
    {"Imperial Gold", "pick_model:11"}, {"Slim Azul", "pick_model:12"},
    {"Arena Violeta", "pick_model:13"}, {"Trio Rubi", "pick_model:14"},
    {"Trio Bronze", "pick_model:15"}, {"Trio Jade", "pick_model:16"},
    {"Cara Preta Solo", "pick_model:17"}, {"Cara Preta Dupla", "pick_model:18"},
    {"Bicho Papao Trio", "pick_model:19"}, {"Bicho Papao Dupla", "pick_model:20"},
    {"Tornado Torre", "pick_model:21"}, {"Tornado Dupla", "pick_model:22"},
    {"Neon Dupla", "pick_model:23"}, {"Neon Solo", "pick_model:24"},
    {"Deck Laranja 12", "pick_model:25"}, {"Deck Azul 16", "pick_model:26"},
    {"Cascata Trio", "pick_model:27"}, {"Fortaleza 4", "pick_model:28"},
    {"Trio Coliseu", "pick_model:29"}, {"Mural Octa", "pick_model:30"},
    {"Solo Grafite", "pick_model:31"}, {"Dupla Cinza", "pick_model:32"},
    {"Slim Areia", "pick_model:33"}, {"Trio Bordo", "pick_model:34"},
    {"Quadra Carbono", "pick_model:35"}, {"Torre Petroleo", "pick_model:36"},
    {"6x9 Solo", "pick_model:37"}, {"6x9 Dupla", "pick_model:38"},
    {"6x9 Quadra", "pick_model:39"},
};

constexpr Item kItems2[] = {
    {"Substituir", "choice_replace"}, {"Adicionar", "choice_add"},
    {"Cancelar", "choice_cancel"}, {"< Caixa", "sel:-1"},
    {"Caixa >", "sel:1"}, {"Duplicar", "duplicate"},
    {"Remover", "remove_one"}, {"Remover todas", "remove_all"},
    {"Som no veículo", "add_vehicle"}, {"Salvar encaixe", "save_fit"},
    {"Carregar", "load_fit"}, {"Restaurar pos.", "restore_pos"},
};

// Tab 2 — AJUSTE
constexpr Item kItems3[] = {
    {"Lado -", "move:x:-0.05"}, {"Frente -", "move:y:-0.05"},
    {"Altura -", "move:z:-0.05"}, {"Girar -", "move:rot:-5"},
    {"Inclinar -", "move:rx:-5"}, {"Rolar -", "move:ry:-5"},
    {"Lado +", "move:x:0.05"}, {"Frente +", "move:y:0.05"},
    {"Altura +", "move:z:0.05"}, {"Girar +", "move:rot:5"},
    {"Inclinar +", "move:rx:5"}, {"Rolar +", "move:ry:5"},
};
constexpr Item kItems4[] = {
    {"Largura -", "dim:23"}, {"Largura +", "dim:24"},
    {"Altura -", "dim:146"}, {"Altura +", "dim:147"},
    {"Dim. original", "dim:27"}, {"Fundo -", "dim:148"},
    {"Fundo +", "dim:149"}, {"Escala -", "scale:195"},
    {"Escala +", "scale:194"}, {"Escala 100%", "scale:196"},
};
constexpr Item kItems5[] = {
    {"Original", "set_fabric:0"}, {"Carpete preto", "set_fabric:1"},
    {"Carpete cinza", "set_fabric:2"}, {"Carpete areia", "set_fabric:3"},
    {"Carpete bordô", "set_fabric:4"}, {"Carpete azul", "set_fabric:5"},
    {"Grafite acetinado", "set_fabric:6"},
};

// Tab 3 — FALANTES
constexpr Item kItems6[] = {
    {"Original", "set_voice:0"}, {"Cara Preta 309", "set_voice:1"},
    {"Bicho Papao 12", "set_voice:2"}, {"Tornado 15", "set_voice:3"},
    {"JL Audio W7", "set_voice:4"}, {"Kicker CompR", "set_voice:5"},
    {"Cara Preta 311", "set_voice:6"}, {"Bicho Papao 15", "set_voice:7"},
    {"Tornado 18", "set_voice:8"}, {"GL Turbina Azul", "set_voice:9"},
    {"GL Gold Flat", "set_voice:10"}, {"GL Violeta", "set_voice:11"},
    {"Pioneer Champion", "set_voice:12"}, {"Bomber Upgrade", "set_voice:13"},
    {"JBL Club", "set_voice:14"}, {"JL Audio W6", "set_voice:15"},
    {"Kicker CompQ", "set_voice:16"}, {"Alpine Type R", "set_voice:17"},
    {"Rockford Punch", "set_voice:18"},
};
constexpr Item kItems7[] = {
    {"Original", "set_small:1:0"}, {"JBL triaxial", "set_small:1:1"},
    {"Pioneer triaxial", "set_small:1:2"}, {"Bomber triaxial", "set_small:1:3"},
    {"JBL médio-grave", "set_small:1:4"}, {"Pioneer méd-grave", "set_small:1:5"},
};
constexpr Item kItems8[] = {
    {"Original", "set_small:2:0"}, {"JBL triaxial", "set_small:2:1"},
    {"Pioneer triaxial", "set_small:2:2"}, {"Bomber triaxial", "set_small:2:3"},
    {"JBL médio-grave", "set_small:2:4"}, {"Pioneer méd-grave", "set_small:2:5"},
};
constexpr Item kItems9[] = {
    {"Oval Solo", "set_oval:0"}, {"Oval Dupla", "set_oval:1"},
    {"Oval Quadra", "set_oval:2"},
};

// Tab 4 — PORTAS
constexpr Item kItems10[] = {
    {"Travar Diant. esq.", "door:0:0"}, {"Travar Diant. dir.", "door:1:0"},
    {"Travar Tras. esq.", "door:2:0"}, {"Travar Tras. dir.", "door:3:0"},
    {"Travar Capô", "door:4:0"}, {"Travar Porta-malas", "door:5:0"},
    {"Abrir Diant. esq.", "door:0:1"}, {"Abrir Diant. dir.", "door:1:1"},
    {"Abrir Tras. esq.", "door:2:1"}, {"Abrir Tras. dir.", "door:3:1"},
    {"Abrir Capô", "door:4:1"}, {"Abrir Porta-malas", "door:5:1"},
    {"Fechar Diant. esq.", "door:0:2"}, {"Fechar Diant. dir.", "door:1:2"},
    {"Fechar Tras. esq.", "door:2:2"}, {"Fechar Tras. dir.", "door:3:2"},
    {"Fechar Capô", "door:4:2"}, {"Fechar Porta-malas", "door:5:2"},
    {"Soltar Diant. esq.", "door:0:3"}, {"Soltar Diant. dir.", "door:1:3"},
    {"Soltar Tras. esq.", "door:2:3"}, {"Soltar Tras. dir.", "door:3:3"},
    {"Soltar Capô", "door:4:3"}, {"Soltar Porta-malas", "door:5:3"},
};
constexpr Item kItems11[] = {
    {"Automático", "sensor_set:auto"}, {"Caçamba aberta", "sensor_set:open"},
    {"Caçamba coberta", "sensor_set:covered"}, {"Porta-malas", "sensor_set:5"},
    {"Diant. direita", "sensor_set:1"}, {"Tras. direita", "sensor_set:3"},
    {"Diant. esquerda", "sensor_set:0"}, {"Tras. esquerda", "sensor_set:2"},
    {"Capô", "sensor_set:4"},
};
constexpr Item kItems12[] = {
    {"Liberar travas", "doors_release"}, {"Carga", "cargo"},
    {"Vincular carro", "link"}, {"Abafamento", "abafamento"},
};

// Tab 5 — LUZES LED
constexpr Item kItems13[] = {
    {"Desligado", "set_led_mode:1"}, {"Luz fixa", "set_led_mode:2"},
    {"Piscar no grave", "set_led_mode:3"}, {"RGB contínuo", "set_led_mode:4"},
    {"Respirar", "set_led_mode:5"}, {"RGB com grave", "set_led_mode:6"},
    {"Onda RGB", "set_led_mode:7"}, {"Varredura grave", "set_led_mode:8"},
    {"Aros no grave", "set_led_mode:9"}, {"Aros RGB", "set_led_mode:10"},
    {"Aros fixos", "set_led_mode:11"},
};
constexpr Item kItems14[] = {
    {"Vermelho", "set_led_tint:1"}, {"Azul", "set_led_tint:2"},
    {"Verde", "set_led_tint:3"}, {"Violeta", "set_led_tint:4"},
    {"Rosa", "set_led_tint:5"}, {"Laranja", "set_led_tint:6"},
    {"Ciano", "set_led_tint:7"}, {"Branco", "set_led_tint:8"},
};
constexpr Item kItems15[] = {
    {"Brilho -", "led_bright:-1"}, {"Brilho +", "led_bright:1"},
    {"Velocidade", "led_speed"}, {"Sensibilidade", "gain_cycle"},
};

// Tab 6 — DIAGNÓSTICO
constexpr Item kItems16[] = {
    {"Sistema", "diag_system"}, {"Versão", "diag_version"},
    {"Sensor", "diag_sound"}, {"Fonte", "src_status"},
    {"Faixa atual", "track_now"}, {"Parar tudo", "stop"},
};

constexpr Section kSections[] = {
    {1, "MODELOS (entre no veículo)", 6, kItems0, 39},
    {1, "MONTAGEM E CAIXAS", 6, kItems2, 12},
    {2, "POSIÇÃO DA CAIXA SELECIONADA", 6, kItems3, 12},
    {2, "DIMENSÕES E ESCALA", 5, kItems4, 10},
    {2, "ACABAMENTO", 4, kItems5, 7},
    {3, "ALTO-FALANTES (MARCA / LINHA GL)", 5, kItems6, 19},
    {3, "FALANTE MENOR 1", 6, kItems7, 6},
    {3, "FALANTE MENOR 2", 6, kItems8, 6},
    {3, "OVAIS 6x9", 3, kItems9, 3},
    {4, "PORTAS", 6, kItems10, 24},
    {4, "SENSOR DE ABERTURA", 5, kItems11, 9},
    {4, "CARGA E VÍNCULO", 4, kItems12, 4},
    {5, "MODO DAS LUZES", 4, kItems13, 11},
    {5, "COR", 4, kItems14, 8},
    {5, "BRILHO E RITMO", 4, kItems15, 4},
    {6, "DIAGNÓSTICO", 3, kItems16, 6},
};

// Percorre os botões de uma aba: fn(x, y, w, h, item).
// Uma única fonte de geometria para o desenho e o hit-test.
// Altura livre: y 126..482.
template <typename T, typename F>
inline void for_each_item(int tab, T title_fn, F fn)
{
    float y = 128.0f;
    for (const Section& s : kSections) {
        if (s.tab != tab) continue;
        title_fn(16.0f, y, s.title);
        y += 18.0f;
        const float w = (908.0f + 6.0f) / static_cast<float>(s.cols) - 6.0f;
        for (int i = 0; i < s.n; ++i)
            fn(16.0f + static_cast<float>(i % s.cols) * (w + 6.0f),
               y + static_cast<float>(i / s.cols) * 29.0f, w, 26.0f, s.items[i]);
        y += static_cast<float>((s.n + s.cols - 1) / s.cols) * 29.0f + 4.0f;
    }
}

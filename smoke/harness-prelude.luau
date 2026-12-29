-- Harness de carga do calço (v0.2.1) — PRELUDE.
-- O CLI do Luau não tem dofile/loadfile/io e o `require` isola o
-- ambiente global do módulo (o `vise` falso não chega lá). Por isso o
-- teste CONCATENA prelude + MuseSound3D.luau + epilogue num único
-- arquivo e roda com o `luau` (ver check_menu_nativo.py, parte 4):
-- o calço não tem `return` no top-level, então a concatenação é segura.
-- O prelude define o `vise` falso ANTES do calço carregar e registra
-- os handlers de vise.events.on no `handlers` (local, visível no
-- epilogue porque tudo é o mesmo chunk).

local handlers = {}
local stored = {}

local function noop(...) return nil end

-- Sub-tabela falsa: qualquer vise.ui.* / vise.native.* / vise.input.*
-- que o calço chamar no carregamento vira no-op (o callback do on_hud
-- é descartado — o harness nunca desenha).
local function stub_table(t)
    return setmetatable(t or {}, {
        __index = function(_, k) return noop end,
    })
end

vise = {
    events = {
        on = function(name, fn) handlers[name] = fn end,
        emit = function(...) end,
    },
    storage = {
        get = function(k) return stored[k] end,
        set = function(k, v) stored[k] = v end,
    },
    log = noop,
    ui = stub_table({
        available = function() return false end,
    }),
    native = stub_table(),
    input = stub_table(),
}
-- Qualquer outro vise.* usado no carregamento vira no-op.
setmetatable(vise, { __index = function(_, k) return noop end })

-- (aqui entra o MuseSound3D.luau inteiro, concatenado pelo check)

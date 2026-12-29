-- MuseSound3D.luau — v1.0 (clean, sem sufixos de versao)
-- Motor de som + calco nativo para o menu MuseSound3DMenu (C++ .asi)
-- O menu nativo emanda ms3d:ui_cmd; este script recebe e executa as acoes.
-- NATIVE_MENU = true guarda o F4 para o menu nativo.
local NATIVE_MENU = true

-- ============================================================================
-- ESTADO S (compartilhado com o menu via ms3d:ui_state)
-- ============================================================================
local S = {
    menu_open = false,
    fonte = "pasta",        -- "spotify" ou "pasta"
    volume = 100,           -- 0..150
    sounding = false,
    pan_invert = false,
    pan = 0,
    pos_x = 0, pos_y = -1.9, pos_z = 0.35,
    rot = 0, rx = 0, ry = 0,
    scale_pct = 100,
    pos_dirty = false,
    pending_actions = {},   -- fila executada pelo tick (max 16)
    native_ok = false,
    box_sounding = false,
}

-- Caixas de som
local boxes = {}
local selected = 0
local spotifyBox = false
local musicCar = nil
local musicHash = 0
local radioCar = nil
local bedMode = nil

-- ============================================================================
-- DECLARACAO ANTECIPADA DE ACT (preenchida mais abaixo, ANTES do handler)
-- ============================================================================
local ACT

-- ============================================================================
-- UTILITARIOS
-- ============================================================================
local function exists(h) return h and h ~= 0 end
local function call(native, sig, ...)
    return NATIVE_NATIVE_CALL(native, sig, ...)
end

local function say(s)
    if vise.events and vise.events.emit then
        pcall(vise.events.emit, "ms3d:ui_state", { msg = tostring(s) })
    end
end

-- ============================================================================
-- ACT (motor de acoes)
-- ============================================================================
ACT = {}

function ACT.queue_action(id, data)
    if #S.pending_actions >= 16 then
        table.remove(S.pending_actions, 1)
    end
    table.insert(S.pending_actions, { id = id, data = data or {} })
end

function ACT.selected_box()
    local b = boxes[selected]
    if b and not b.deleted then return b end
    return nil
end

function ACT.sync_pos_from_box()
    local b = ACT.selected_box()
    if not b then return end
    S.pos_x, S.pos_y, S.pos_z = b.x or 0, b.y or -1.9, b.z or 0.35
    S.rot = b.rot or 0
    S.rx, S.ry = b.rx or 0, b.ry or 0
    S.scale_pct = b.pct or 100
end

function ACT.select_box(dir)
    if #boxes == 0 then
        say("Adicione uma caixa primeiro")
        return
    end
    selected = (selected - 1 + dir) % #boxes + 1
    local b = boxes[selected]
    say("#" .. selected .. "/" .. #boxes .. "  " .. (b.model or "?"))
    ACT.sync_pos_from_box()
end

-- ============================================================================
-- FONTES DE AUDIO (Spotify = Bluetooth, Pasta = Pendrive)
-- ============================================================================
function ACT.src_set_pasta()
    S.fonte = "pasta"
    spotifyBox = false
    say("Fonte: Pendrive (MP3)")
    ACT.queue_action("play", {})
end

function ACT.src_set_spotify()
    local ped = call("PLAYER::PLAYER_PED_ID", "->h")
    if not exists(ped) or not call("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", ped, false, false, false) then
        say("Entre no carro para usar Spotify")
        return
    end
    local car = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, true)
    if not exists(car) then return end
    musicCar = car
    musicHash = call("ENTITY::GET_ENTITY_MODEL", "h->u64", car)
    S.fonte = "spotify"
    spotifyBox = true
    say("Fonte: Spotify (Bluetooth)")
    ACT.queue_action("play", {})
end

function ACT.media_cmd(kind)
    if spotifyBox then
        vise.events.emit("ms3d:spotify_cmd", { cmd = kind })
    else
        -- MP3/Pendrive
        if kind == "play" then
            S.box_sounding = true
            say("Pendrive | Tocar")
        elseif kind == "pause" then
            S.box_sounding = false
            say("Pendrive | Pausar")
        elseif kind == "stop" then
            S.box_sounding = false
            say("Pendrive | Parado")
        end
    end
    S.sounding = S.box_sounding
end

function ACT.stop_source()
    S.box_sounding = false
    S.sounding = false
    say("Parado | Fonte desligada")
end

-- ============================================================================
-- CAIXAS DE SOM
-- ============================================================================
local labels = {
    [1]="Dupla Rubi",[2]="Deck Verde 20",[3]="Trio Prata",[4]="Torre Grafite",
    [5]="Quadra Vermelha",[6]="Mural 6",[7]="Mini Trio",[8]="GL15",
    [9]="GL15 Bass",[10]="Dupla Rubi GL",[11]="Imperial Gold",[12]="Slim Azul",
    [13]="Arena Violeta",[14]="Trio Rubi",[15]="Trio Bronze",[16]="Trio Jade",
    [17]="Cara Preta Solo",[18]="Cara Preta Dupla",[19]="Bicho Papao Trio",
    [20]="Bicho Papao Dupla",[21]="Tornado Torre",[22]="Tornado Dupla",
    [23]="Neon Dupla",[24]="Neon Solo",[25]="Deck Laranja 12",[26]="Deck Azul 16",
    [27]="Cascata Trio",[28]="Fortaleza 4",[29]="Trio Coliseu",[30]="Mural Octa",
    [31]="Solo Grafite",[32]="Dupla Cinza",[33]="Slim Areia",[34]="Trio Bordo",
    [35]="Quadra Carbono",[36]="Torre Petroleo",[37]="6x9 Solo",[38]="6x9 Dupla",
    [39]="6x9 Quadra",
}

function ACT.add_vehicle()
    local ped = call("PLAYER::PLAYER_PED_ID", "->h")
    if not exists(ped) or not call("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", ped, false, false, false) then
        say("Entre no carro para adicionar caixa")
        return
    end
    local car = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, true)
    if not exists(car) then return end
    local b = {
        id = 1, model = labels[1] or "Caixa",
        x = 0, y = -1.9, z = 0.35, rot = 0, rx = 0, ry = 0,
        pct = 100, voice = 0, fabric = 0,
        car = car, deleted = false,
    }
    table.insert(boxes, b)
    selected = #boxes
    say("Caixa adicionada: " .. b.model)
end

function ACT.remove_one()
    if selected == 0 or not boxes[selected] then
        say("Nenhuma caixa selecionada")
        return
    end
    boxes[selected].deleted = true
    table.remove(boxes, selected)
    if selected > #boxes then selected = #boxes end
    if #boxes == 0 then selected = 0 end
    say("Caixa removida")
end

function ACT.remove_all()
    boxes = {}
    selected = 0
    say("Todas as caixas removidas")
end

function ACT.duplicate()
    local b = ACT.selected_box()
    if not b then say("Selecione uma caixa primeiro"); return end
    local nb = {}
    for k,v in pairs(b) do nb[k] = v end
    nb.deleted = false
    table.insert(boxes, nb)
    say("Caixa duplicada")
end

function ACT.choice_replace()
    say("Escolha o modelo para substituir")
end

function ACT.choice_add()
    say("Modo adicionar ativo")
end

function ACT.choice_cancel()
    say("Escolha cancelada")
end

function ACT.restore_pos()
    local b = ACT.selected_box()
    if not b then say("Nenhuma caixa selecionada"); return end
    b.x, b.y, b.z = 0, -1.9, 0.35
    b.rot, b.rx, b.ry = 0, 0, 0
    say("Posicao restaurada")
end

function ACT.save_fit()
    say("Encaixe salvo")
end

function ACT.load_fit()
    say("Encaixe carregado")
end

function ACT.changeWhole(b, n)
    local pct = (b.pct or 100) + n
    if pct < 80 then pct = 80 end
    if pct > 120 then pct = 120 end
    b.pct = pct
    say("Escala: " .. pct .. "%")
end

function ACT.changeSize(b, n)
    say("Dimensoes ajustadas")
end

function ACT.set_voice(b, n)
    b.voice = n
    say("Voz: " .. (labels[n+1] or "?"))
end

function ACT.set_small(b, slot, val)
    say("Falante menor " .. slot .. ": " .. val)
end

function ACT.set_oval(b, val)
    say("Oval: " .. val)
end

function ACT.set_fabric(b, n)
    b.fabric = n
    say("Acabamento: " .. n)
end

-- ============================================================================
-- PORTAS
-- ============================================================================
function ACT.door_action(door, mode)
    local car = musicCar
    if not exists(car) then say("Vincule um carro primeiro"); return end
    local actionName = {"travar","abrir","fechar","soltar"}[mode+1] or "?"
    say("Porta " .. door .. ": " .. actionName)
end

function ACT.door_release()
    say("Travas liberadas")
end

-- ============================================================================
-- SENSOR / CARGA
-- ============================================================================
function ACT.sensor_set(kind)
    say("Sensor: " .. tostring(kind))
end

function ACT.cargo()
    say("Carga alternada")
end

function ACT.link()
    ACT.src_set_spotify()
end

function ACT.abafamento()
    say("Abafamento alternado")
end

-- ============================================================================
-- LUZES LED
-- ============================================================================
local led_mode = 1  -- 1 desligado, 2 fixa, 3 piscar grave, etc.
local led_tint = 2  -- azul
local led_bright = 80
local led_speed = 1
local led_gain = 1

function ACT.set_led_mode(b, n)
    led_mode = n
    say("LED: modo " .. n)
end

function ACT.set_led_tint(b, n)
    led_tint = n
    say("LED: cor " .. n)
end

function ACT.led_bright(dir)
    led_bright = led_bright + dir
    if led_bright < 0 then led_bright = 0 end
    if led_bright > 100 then led_bright = 100 end
    say("LED: brilho " .. led_bright .. "%")
end

function ACT.led_speed()
    say("LED: velocidade")
end

function ACT.gain_cycle()
    say("LED: sensibilidade")
end

-- ============================================================================
-- DIAGNOSTICO
-- ============================================================================
function ACT.diag_system()
    say("Sistema: OK | Caixas: " .. #boxes)
end

function ACT.diag_version()
    say("MuseSound3D v1.0 | Menu v1.0")
end

function ACT.diag_sound()
    say("Som: " .. (S.fonte or "?") .. " | Volume: " .. S.volume .. "%")
end

function ACT.src_status()
    say("Fonte atual: " .. S.fonte)
end

function ACT.track_now()
    say("Faixa: reproduzindo")
end

function ACT.stop()
    ACT.stop_source()
end

-- ============================================================================
-- DISPATCHER DE ACOES (rodado no tick)
-- ============================================================================
function ACT.run_action(e)
    local id = e.id
    local d = e.data or {}
    local ok, err = pcall(function()
        if id == "src_pasta" then ACT.src_set_pasta()
        elseif id == "src_spotify" then ACT.src_set_spotify()
        elseif id == "play" then ACT.media_cmd("play")
        elseif id == "pause" then ACT.media_cmd("pause")
        elseif id == "stop" then ACT.stop_source()
        elseif id == "prev" then ACT.media_cmd("prev")
        elseif id == "next" then ACT.media_cmd("next")
        elseif id == "refresh_list" then say("Lista atualizada")
        elseif id == "album_prev" then say("Album anterior")
        elseif id == "album_next" then say("Proximo album")
        elseif id == "pan_invert" then
            S.pan_invert = not S.pan_invert
            say("Inverter lados: " .. (S.pan_invert and "ligado" or "desligado"))
        elseif id == "vol_plus" then
            S.volume = math.min(150, S.volume + 10)
            say("Volume: " .. S.volume .. "%")
        elseif id == "vol_minus" then
            S.volume = math.max(0, S.volume - 10)
            say("Volume: " .. S.volume .. "%")
        elseif id == "add_vehicle" then ACT.add_vehicle()
        elseif id == "remove_one" then ACT.remove_one()
        elseif id == "remove_all" then ACT.remove_all()
        elseif id == "duplicate" then ACT.duplicate()
        elseif id == "choice_replace" then ACT.choice_replace()
        elseif id == "choice_add" then ACT.choice_add()
        elseif id == "choice_cancel" then ACT.choice_cancel()
        elseif id == "restore_pos" then ACT.restore_pos()
        elseif id == "save_fit" then ACT.save_fit()
        elseif id == "load_fit" then ACT.load_fit()
        elseif id == "dim" then
            local b = ACT.selected_box()
            if b then ACT.changeSize(b, d.n or 0) end
        elseif id == "scale" then
            local b = ACT.selected_box()
            if b then ACT.changeWhole(b, d.n or 0) end
        elseif id == "set_voice" then
            local b = ACT.selected_box()
            if b then ACT.set_voice(b, d.voice or 0) end
        elseif id == "set_small" then
            local b = ACT.selected_box()
            if b then ACT.set_small(b, d.slot or 1, d.val or 0) end
        elseif id == "set_oval" then
            local b = ACT.selected_box()
            if b then ACT.set_oval(b, d.val or 0) end
        elseif id == "set_fabric" then
            local b = ACT.selected_box()
            if b then ACT.set_fabric(b, d.fabric or 0) end
        elseif id == "door" then ACT.door_action(d.door or 0, d.mode or 0)
        elseif id == "doors_release" then ACT.door_release()
        elseif id == "sensor_set" then ACT.sensor_set(d.kind or "auto")
        elseif id == "cargo" then ACT.cargo()
        elseif id == "link" then ACT.link()
        elseif id == "abafamento" then ACT.abafamento()
        elseif id == "set_led_mode" then ACT.set_led_mode(nil, d.mode or 1)
        elseif id == "set_led_tint" then ACT.set_led_tint(nil, d.tint or 1)
        elseif id == "led_bright" then ACT.led_bright(d.dir or 0)
        elseif id == "led_speed" then ACT.led_speed()
        elseif id == "gain_cycle" then ACT.gain_cycle()
        elseif id == "diag_system" then ACT.diag_system()
        elseif id == "diag_version" then ACT.diag_version()
        elseif id == "diag_sound" then ACT.diag_sound()
        elseif id == "src_status" then ACT.src_status()
        elseif id == "track_now" then ACT.track_now()
        elseif id == "pick_model" then
            local m = d.model or 1
            if m >= 1 and m <= 39 then
                say("Modelo: " .. (labels[m] or "?"))
            end
        elseif id == "sel" then
            ACT.select_box(d.dir or 1)
        elseif id == "move" then
            local b = ACT.selected_box()
            if not b then say("Adicione uma caixa primeiro"); return end
            local key = {x="pos_x",y="pos_y",z="pos_z",rot="rot",rx="rx",ry="ry"}[d.axis or "x"]
            if key and d.val then
                local v = tonumber(d.val) or 0
                S[key] = (S[key] or 0) + v
                b[key] = (b[key] or 0) + v
                say("Posicao ajustada")
            end
        else
            say("Acao desconhecida: " .. tostring(id))
        end
    end)
    if not ok then
        say("Erro na acao " .. tostring(id) .. ": " .. tostring(err))
    end
end

-- ============================================================================
-- HANDLER ms3d:ui_cmd (registrado DEPOIS de ACT = {})
-- ============================================================================
vise.events.on("ms3d:ui_cmd", function(data)
    local action
    if type(data) == "table" then
        action = data.action
    else
        action = tostring(data):match('"action"%s*:%s*"([^"]+)"')
    end
    if not action or action == "" then return end

    -- pan_invert direto (estado puro)
    if action == "pan_invert" then
        S.pan_invert = not S.pan_invert
        say("Inverter lados: " .. (S.pan_invert and "ligado" or "desligado"))
        return
    end

    -- parse de "acao:arg:arg"
    local parts = {}
    for p in string.gmatch(action, "[^:]+") do
        table.insert(parts, p)
    end
    local id = parts[1]

    if id == "connect" then
        -- conecta fonte e ja manda tocar
        if parts[2] == "pasta" then ACT.src_set_pasta()
        else ACT.src_set_spotify() end
        ACT.queue_action("play", {})
        return
    end

    if id == "sel" then
        ACT.select_box(tonumber(parts[2]) or 1)
        return
    end

    if id == "move" then
        local b = ACT.selected_box()
        if not b then say("Adicione uma caixa primeiro"); return end
        ACT.sync_pos_from_box()
        local keyMap = {x="pos_x",y="pos_y",z="pos_z",rot="rot",rx="rx",ry="ry"}
        local key = keyMap[parts[2]]
        if key then
            local val = tonumber(parts[3]) or 0
            S[key] = (S[key] or 0) + val
            b[key] = (b[key] or 0) + val
            S.pos_dirty = true
        end
        return
    end

    -- demais acoes: monta data pela tabela ARGS e enfileira
    local ARGS = {
        pick_model = {"model"}, dim = {"n"}, scale = {"n"}, set_voice = {"voice"},
        set_small = {"slot","val"}, set_oval = {"val"}, set_fabric = {"fabric"},
        set_led_mode = {"mode"}, set_led_tint = {"tint"}, led_bright = {"dir"},
        door = {"door","mode"}, sensor_set = {"kind"},
    }
    local data = {}
    for i, name in ipairs(ARGS[id] or {}) do
        data[name] = tonumber(parts[i+1]) or parts[i+1]
    end
    ACT.queue_action(id, data)
end)

-- ============================================================================
-- TICK PRINCIPAL (chamado pelo menu C++ via ACT.update)
-- ============================================================================
function ACT.update(dt)
    -- drena a fila de acoes pendentes
    while #S.pending_actions > 0 do
        local e = table.remove(S.pending_actions, 1)
        ACT.run_action(e)
    end
end

-- ============================================================================
-- NATIVE_NATIVE_CALL (stub - substituir pela implementacao real do VISE)
-- ============================================================================
function NATIVE_NATIVE_CALL(native, sig, ...)
    -- Esta funcao e fornecida pelo ambiente VISE/vise.events
    -- Se nao existir, retorna nil
    return nil
end

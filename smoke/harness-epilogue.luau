-- Harness de carga do calço (v0.2.1) — EPILOGUE (roda depois do calço).
-- Prova que o handler de ms3d:ui_cmd nasce DEPOIS de `local ACT = {}`:
-- na v0.2.0 o handler chamava ACT.queue_action com ACT global (nil) e
-- quebrava no primeiro ui_cmd ("attempt to index nil with
-- 'queue_action'", ~40x no vise log do teste). Se o calço carregar e o
-- handler enfileirar sem erro, o bug está consertado.

print("LOAD OK")

local h = handlers["ms3d:ui_cmd"]
if not h then
    print("HANDLER MISSING: ms3d:ui_cmd nao registrado")
    os.exit(1)
end
print("HANDLER REGISTRADO")

-- play_pause: vai para ACT.queue_action (a linha que quebrava na v0.2.0).
local ok2, err2 = pcall(h, { action = "play_pause" })
if not ok2 then
    print("HANDLER FAIL play_pause: " .. tostring(err2))
    os.exit(1)
end
print("HANDLER OK play_pause (enfileirou sem erro)")

-- pan_invert: caminho que NAO passa por ACT (só estado + storage).
local ok3, err3 = pcall(h, { action = "pan_invert" })
if not ok3 then
    print("HANDLER FAIL pan_invert: " .. tostring(err3))
    os.exit(1)
end
print("HANDLER OK pan_invert")

-- vol_plus: outro caminho por ACT.queue_action.
local ok4, err4 = pcall(h, { action = "vol_plus" })
if not ok4 then
    print("HANDLER FAIL vol_plus: " .. tostring(err4))
    os.exit(1)
end
print("HANDLER OK vol_plus")
print("HARNESS PASS")

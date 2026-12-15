-- 03_hacking.lua: Salvaged Rig Manager + Vintage BASIC / C / 6502 / 68000 Hacking IDE

HACK = {
  focus = "scripts", -- "rig" | "scripts" | "editor"
  rig_slot = 1,      -- 1=cpu, 2=ram, 3=rom, 4=comm
  script_idx = 1,
  patch_idx = 1,
  log = "Pronto. Seleziona un programma da modificare e compilare.",
  log_ok = true,
}

local SLOT_ORDER = { "cpu", "ram", "rom", "comm" }
local SLOT_LABELS = { cpu = "CPU", ram = "RAM", rom = "ROM", comm = "MODEM" }

function hack_owned_for_slot(slot)
  local list = {}
  for id, owned in pairs(G.owned_parts) do
    if owned and HW_PARTS[id] and HW_PARTS[id].slot == slot then
      list[#list + 1] = id
    end
  end
  table.sort(list)
  return list
end

function hack_cycle_part(slot, dir)
  local list = hack_owned_for_slot(slot)
  if #list <= 1 then return end
  local cur = G.rig[slot]
  local idx = 1
  for i, id in ipairs(list) do
    if id == cur then idx = i break end
  end
  idx = ((idx - 1 + dir) % #list) + 1
  G.rig[slot] = list[idx]
  sfx_beep(520, 40)
  save_state()
end

function hack_hw_ok(sc)
  local cpu = HW_PARTS[G.rig.cpu]
  local ram = HW_PARTS[G.rig.ram]
  if not cpu or not ram then return false, "Hardware mancante" end
  if cpu.tier < sc.req_cpu then
    local need = sc.req_cpu == 3 and "Motorola 68000" or "Zilog Z80A / 68000"
    return false, "CPU insufficiente: serve " .. need
  end
  if ram.kb < sc.req_ram then
    return false, "RAM insufficiente: servono " .. sc.req_ram .. " KB"
  end
  return true
end

function hack_compile_and_run(sc)
  local ok_hw, err_hw = hack_hw_ok(sc)
  if not ok_hw then
    HACK.log = "ERRORE HW: " .. err_hw
    HACK.log_ok = false
    sfx_beep(160, 120)
    return
  end
  local patches = G.script_patches[sc.id] or { 1, 1 }
  for i, p in ipairs(sc.patches) do
    if patches[i] ~= p.correct then
      HACK.log = "COMPILAZIONE OK, MA ESECUZIONE FALLITA su [" .. p.label .. "]. Sugg: " .. sc.hint
      HACK.log_ok = false
      sfx_beep(190, 100)
      return
    end
  end
  G.codewords[sc.codeword] = true
  G.compiled_scripts[sc.id] = true
  HACK.log = "SUCCESSO (" .. sc.lang .. ")! Ottenuto codice: " .. sc.codeword
  HACK.log_ok = true
  sfx_beep(880, 70)
  save_state()
end

function hack_update()
  if btnp("b") or keyp("tab") then
    if HACK.focus == "editor" then
      HACK.focus = "scripts"
      sfx_beep(340, 30)
      return
    end
  end

  if HACK.focus == "rig" then
    if btnp("up") then HACK.rig_slot = ((HACK.rig_slot - 2) % 4) + 1; sfx_beep(420, 20)
    elseif btnp("down") then HACK.rig_slot = (HACK.rig_slot % 4) + 1; sfx_beep(420, 20)
    elseif btnp("left") then hack_cycle_part(SLOT_ORDER[HACK.rig_slot], -1)
    elseif btnp("right") or btnp("ok") then hack_cycle_part(SLOT_ORDER[HACK.rig_slot], 1)
    elseif keyp("right") then HACK.focus = "scripts" end
    if btnp("x") then HACK.focus = "scripts"; sfx_beep(480, 25) end

  elseif HACK.focus == "scripts" then
    if btnp("up") then HACK.script_idx = ((HACK.script_idx - 2) % #SCRIPTS) + 1; sfx_beep(420, 20)
    elseif btnp("down") then HACK.script_idx = (HACK.script_idx % #SCRIPTS) + 1; sfx_beep(420, 20)
    elseif btnp("left") or btnp("x") then HACK.focus = "rig"; sfx_beep(480, 25)
    elseif btnp("ok") or btnp("right") then
      HACK.focus = "editor"
      HACK.patch_idx = 1
      sfx_beep(600, 35)
    end

  elseif HACK.focus == "editor" then
    local sc = SCRIPTS[HACK.script_idx]
    local patches = G.script_patches[sc.id]
    if not patches then
      patches = { 1, 1 }
      G.script_patches[sc.id] = patches
    end
    if btnp("up") then HACK.patch_idx = ((HACK.patch_idx - 2) % #sc.patches) + 1; sfx_beep(420, 20)
    elseif btnp("down") then HACK.patch_idx = (HACK.patch_idx % #sc.patches) + 1; sfx_beep(420, 20)
    elseif btnp("left") then
      local p = sc.patches[HACK.patch_idx]
      patches[HACK.patch_idx] = ((patches[HACK.patch_idx] - 2) % #p.opts) + 1
      sfx_beep(520, 25)
    elseif btnp("right") then
      local p = sc.patches[HACK.patch_idx]
      patches[HACK.patch_idx] = (patches[HACK.patch_idx] % #p.opts) + 1
      sfx_beep(520, 25)
    elseif btnp("ok") or keyp("return") or keyp("f5") then
      hack_compile_and_run(sc)
    end
  end
end

function hack_draw()
  font("6x12")
  -- Left panel: Salvaged Hardware Rig (x: 8..224, y: 34..332)
  local rig_border = (HACK.focus == "rig") and COL.AMBER or COL.STEEL
  draw_panel(8, 34, 218, 298, COL.NAVY, rig_border)
  print("RIG VINTAGE (RECUPERO)", 16, 40, COL.AMBER)
  print("Zero manifattura: solo rottami", 16, 54, COL.MIST)

  for i, slot in ipairs(SLOT_ORDER) do
    local y = 74 + (i - 1) * 46
    local sel = (HACK.focus == "rig" and HACK.rig_slot == i)
    local part = HW_PARTS[G.rig[slot]]
    local bg = sel and COL.SLATE or COL.VOID
    local bd = sel and COL.AMBER or COL.STEEL
    rectfill(14, y, 198, 40, bg)
    rect(14, y, 198, 40, bd)
    if part then
      draw_icon(part.icon, 20, y + 6)
      print(SLOT_LABELS[slot] .. ": " .. part.name, 42, y + 4, sel and COL.ICE_WHITE or COL.CYAN)
      local owned = hack_owned_for_slot(slot)
      print("Disponibili: " .. #owned .. "  [< > cambia]", 42, y + 20, COL.MIST)
    end
  end

  -- Rig summary
  local cpu = HW_PARTS[G.rig.cpu]
  local ram = HW_PARTS[G.rig.ram]
  local comm = HW_PARTS[G.rig.comm]
  rectfill(14, 264, 198, 60, COL.VOID)
  rect(14, 264, 198, 60, COL.DEEP_CYAN)
  print(string.format("BUS: %d-bit @ %d MHz", cpu.bits, cpu.mhz), 22, 272, COL.GREEN)
  print(string.format("MEMORIA: %d KB", ram.kb), 22, 286, COL.GREEN)
  print(string.format("PORTANTE: %d baud", comm.baud), 22, 300, comm.baud > 0 and COL.AMBER or COL.RED)

  -- Right panel: Scripts & Vintage Code Editor (x: 232..632, y: 34..332)
  local ed_border = (HACK.focus ~= "rig") and COL.CYAN or COL.STEEL
  draw_panel(232, 34, 400, 298, COL.NAVY, ed_border)

  -- Script selector tabs
  for i, sc in ipairs(SCRIPTS) do
    local sx = 240 + (i - 1) * 96
    local sel = (HACK.script_idx == i)
    local done = G.compiled_scripts[sc.id]
    local unlocked = G.unlocked_scripts[sc.id]
    local bg = sel and COL.SLATE or COL.VOID
    local bd = sel and COL.CYAN or (done and COL.GREEN or COL.STEEL)
    rectfill(sx, 42, 90, 26, bg)
    rect(sx, 42, 90, 26, bd)
    local tag = done and "[OK]" or (unlocked and "[*]" or "[ ]")
    print(tag .. " " .. sc.lang, sx + 4, 45, done and COL.GREEN or (sel and COL.ICE_WHITE or COL.MIST))
    print(string.sub(sc.title, 1, 13), sx + 4, 56, sel and COL.AMBER or COL.SILVER)
  end

  local sc = SCRIPTS[HACK.script_idx]
  local patches = G.script_patches[sc.id] or { 1, 1 }
  print("Target: " .. sc.target, 240, 74, COL.ICE_BLUE)
  local req_txt = string.format("Req: CPU Tier %d | RAM %d KB", sc.req_cpu, sc.req_ram)
  local hw_ok = hack_hw_ok(sc)
  print(req_txt, 240, 88, hw_ok and COL.GREEN or COL.RED)

  -- Code listing box
  rectfill(240, 104, 384, 120, COL.BLACK)
  rect(240, 104, 384, 120, COL.DIM_GREEN)
  for li, raw_line in ipairs(sc.lines) do
    local ly = 108 + (li - 1) * 14
    local line_txt = raw_line
    local col = COL.GREEN
    local is_patch = false
    for pi, p in ipairs(sc.patches) do
      if p.line == li then
        is_patch = true
        line_txt = p.opts[patches[pi]] .. "  ; <-- PATCH " .. pi
        col = (HACK.focus == "editor" and HACK.patch_idx == pi) and COL.AMBER or COL.CYAN
      end
    end
    if not is_patch and (string.sub(raw_line, 1, 1) == ";" or string.sub(raw_line, 1, 1) == "*" or string.sub(raw_line, 1, 2) == "/*") then
      col = COL.DIM_GREEN
    end
    print(line_txt, 246, ly, col)
  end

  -- Patch controls
  rectfill(240, 230, 384, 52, COL.VOID)
  rect(240, 230, 384, 52, COL.STEEL)
  for pi, p in ipairs(sc.patches) do
    local py = 236 + (pi - 1) * 20
    local sel = (HACK.focus == "editor" and HACK.patch_idx == pi)
    local prefix = sel and "> " or "  "
    print(prefix .. p.label .. ": < " .. p.opts[patches[pi]] .. " >", 246, py, sel and COL.AMBER or COL.ICE_WHITE)
  end

  -- Output / Compile status bar
  rectfill(240, 288, 384, 36, COL.BLACK)
  rect(240, 288, 384, 36, HACK.log_ok and COL.DEEP_CYAN or COL.RED)
  print_wrapped(HACK.log, 246, 294, 372, HACK.log_ok and COL.ICE_WHITE or COL.RED)
end

-- 05_ui.lua: Main loop, Pixel-Art renderer, Story View, Chapter Tracker (Red non-original numbers), Save/Load

local U = require "bmui"

COL = {
  VOID      = 0x080C16,
  NAVY      = 0x0F172A,
  SLATE     = 0x1C2A42,
  STEEL     = 0x364C6C,
  MIST      = 0x6C8CAE,
  ICE_BLUE  = 0x94D2EB,
  ICE_WHITE = 0xE2F4FC,
  CYAN      = 0x48E0E8,
  DEEP_CYAN = 0x18768E,
  GREEN     = 0x38E54D,
  DIM_GREEN = 0x146826,
  AMBER     = 0xFFB000,
  RED       = 0xFF3B3B, -- Capitoli NON originali!
  DARK_RED  = 0x841822,
  MAGENTA   = 0xD848C4,
  GOLD      = 0xF6D660,
  BLACK     = 0x04060C,
  SILVER    = 0xB8C4D4,
}

local SCENE_RECTS = {
  wastes   = { 0,   0 },
  bazaar   = { 160, 0 },
  boneyard = { 320, 0 },
  relay    = { 0,   96 },
  terminal = { 160, 96 },
  heart    = { 320, 96 },
  combat   = { 0,   192 },
}

frame_cnt = 0
local mode = "title" -- "title" | "chargen" | "play"
local tab = 1        -- 1=Storia, 2=Rig&Soft, 3=AI Node, 4=Registro
local title_sel = 1
local chargen_idx = 1
local choice_idx = 1
local text_scroll = 0
local reg_idx = 1
local toast_msg, toast_t = "", 0
local snow = {}

KEYS_QUEUE = {}
local keys_map = {}

function poll_keys()
  KEYS_QUEUE = {}
  keys_map = {}
  if not keyp then return end
  while true do
    local k = keyp()
    if not k then break end
    KEYS_QUEUE[#KEYS_QUEUE + 1] = k
    keys_map[k] = true
  end
end

function k_hit(name) return keys_map[name] == true end
function act_up()    return btnp("up")    or k_hit("up")    or k_hit("w") end
function act_down()  return btnp("down")  or k_hit("down")  or k_hit("s") end
function act_left()  return btnp("left")  or k_hit("left")  or k_hit("a") end
function act_right() return btnp("right") or k_hit("right") or k_hit("d") end
function act_ok()    return btnp("ok")    or k_hit("\n")    or k_hit(" ") or k_hit("z") end
function act_back()  return btnp("back")  or k_hit("esc")   or k_hit("x") or k_hit("\b") end
function act_start() return btnp("start") or k_hit("\n") end

G = {}

local function init_snow()
  snow = {}
  for i = 1, 36 do
    snow[i] = { x = (i * 37) % 160, y = (i * 23) % 96, sp = 0.3 + (i % 3) * 0.25 }
  end
end

function sfx_beep(hz, ms)
  if note then note(0, hz, ms or 40, 0, 75) end
end

function draw_panel(x, y, w, h, bg, bd)
  rectfill(x, y, w, h, bg)
  rect(x, y, w, h, bd)
end

function draw_icon(idx, x, y)
  sspr(idx * 16, 288, 16, 16, x, y)
end

function print_wrapped(str, x, y, max_w, col, max_lines)
  local cw = 6
  local cols = math.max(10, math.floor(max_w / cw))
  local lines = {}
  for para in string.gmatch(str .. "\n", "([^\n]*)\n") do
    if para == "" then
      lines[#lines + 1] = ""
    else
      local cur = ""
      for word in string.gmatch(para, "%S+") do
        if #cur == 0 then
          cur = word
        elseif #cur + 1 + #word <= cols then
          cur = cur .. " " .. word
        else
          lines[#lines + 1] = cur
          cur = word
        end
      end
      if #cur > 0 then lines[#lines + 1] = cur end
    end
  end
  local drawn = 0
  for i, l in ipairs(lines) do
    if not max_lines or drawn < max_lines then
      print(l, x, y + (i - 1) * 13, col)
      drawn = drawn + 1
    end
  end
  return #lines
end

local function new_game_state(keep_read)
  local prev_read = keep_read and G.read_chapters or {}
  G = {
    chapter = 1,
    hp = 20,
    max_hp = 20,
    scads = 15,
    skills = { cyber = true, shoot = true, surv = true, cunning = true },
    items = { pistol = true, medkit = true },
    codewords = {},
    owned_parts = {
      cpu_6502 = true,
      ram_16k = true,
      rom_cass = true,
      comm_none = true,
    },
    rig = {
      cpu = "cpu_6502",
      ram = "ram_16k",
      rom = "rom_cass",
      comm = "comm_none",
    },
    unlocked_scripts = { cryo_asm = true },
    compiled_scripts = {},
    script_patches = {
      cryo_asm = { 1, 1 },
      clinic_c = { 1, 1 },
      gaia_bas = { 1, 1 },
      oracle_68k = { 1, 1 },
    },
    entered_chapters = { [1] = true },
    read_chapters = prev_read,
  }
  G.read_chapters[1] = true
end

function save_state()
  if save then save(G, 1) end
end

local function show_toast(msg)
  toast_msg = msg
  toast_t = 150
end

local function apply_chapter_enter(ch_id)
  local ch = BOOK[ch_id]
  if not ch then return end
  G.read_chapters[ch_id] = true
  if ch.on_enter and not G.entered_chapters[ch_id] then
    G.entered_chapters[ch_id] = true
    local e = ch.on_enter
    if e.hp then G.hp = math.max(1, math.min(G.max_hp, G.hp + e.hp)) end
    if e.scads then G.scads = G.scads + e.scads end
    if e.add_item then G.items[e.add_item] = true end
    if e.add_part then G.owned_parts[e.add_part] = true end
    if e.add_part2 then G.owned_parts[e.add_part2] = true end
    if e.add_code then G.codewords[e.add_code] = true end
    if e.unlock_script then G.unlocked_scripts[e.unlock_script] = true end
  end
  save_state()
end

local function choice_available(c)
  if c.req_skill and not G.skills[c.req_skill] then return false, "Richiede " .. c.req_skill end
  if c.req_code and not G.codewords[c.req_code] then return false, "Richiede " .. c.req_code end
  if c.req_item and not G.items[c.req_item] then return false, "Richiede " .. c.req_item end
  if c.cost_scads and G.scads < c.cost_scads then return false, "Servono " .. c.cost_scads .. " scads" end
  return true
end

local function pick_choice(c)
  local ok, why = choice_available(c)
  if not ok then
    show_toast(why)
    sfx_beep(180, 90)
    return
  end
  if c.restart then
    new_game_state(true)
    mode = "chargen"
    choice_idx = 1
    text_scroll = 0
    save_state()
    return
  end
  if c.cost_scads then G.scads = G.scads - c.cost_scads end
  if c.reward_part then G.owned_parts[c.reward_part] = true; show_toast("Ottenuto: " .. HW_PARTS[c.reward_part].name) end
  if c.reward_part2 then G.owned_parts[c.reward_part2] = true end
  if c.reward_item then G.items[c.reward_item] = true; show_toast("Ottenuto: " .. ITEMS_INFO[c.reward_item].name) end
  if c.hp_delta then G.hp = math.max(1, math.min(G.max_hp, G.hp + c.hp_delta)) end

  G.chapter = c.to
  choice_idx = 1
  text_scroll = 0
  apply_chapter_enter(c.to)
  sfx_beep(640, 40)
end

local function count_read()
  local orig_r, orig_t, ext_r, ext_t = 0, 0, 0, 0
  for _, id in ipairs(BOOK_ORDER) do
    local ch = BOOK[id]
    if ch.ext then
      ext_t = ext_t + 1
      if G.read_chapters[id] then ext_r = ext_r + 1 end
    else
      orig_t = orig_t + 1
      if G.read_chapters[id] then orig_r = orig_r + 1 end
    end
  end
  return orig_r, orig_t, ext_r, ext_t
end

-- === INIT ===
function _init()
  mouse(true)
  init_snow()
  local old = saved and saved(1)
  if old and old.chapter then
    G = old
    if not G.read_chapters then G.read_chapters = { [G.chapter] = true } end
  else
    new_game_state(false)
  end
end

-- === UPDATE ===
function _update()
  frame_cnt = frame_cnt + 1
  poll_keys()
  U.update()
  if toast_t > 0 then toast_t = toast_t - 1 end

  for _, s in ipairs(snow) do
    s.y = (s.y + s.sp) % 96
    s.x = (s.x + 0.15) % 160
  end

  if mode == "title" then
    local has_save = saved and saved(1) ~= nil
    local max_opt = has_save and 2 or 1
    if act_up() or act_down() then
      if max_opt > 1 then title_sel = (title_sel == 1) and 2 or 1; sfx_beep(440, 25) end
    elseif act_ok() or act_start() then
      if has_save and title_sel == 1 then
        G = saved(1)
        mode = "play"
        sfx_beep(720, 50)
      else
        new_game_state(true)
        mode = "chargen"
        sfx_beep(620, 50)
      end
    end
    return
  end

  if mode == "chargen" then
    if act_up() then chargen_idx = ((chargen_idx - 2) % #SKILLS_CATALOG) + 1; sfx_beep(420, 20)
    elseif act_down() then chargen_idx = (chargen_idx % #SKILLS_CATALOG) + 1; sfx_beep(420, 20)
    elseif btnp("ok") or k_hit(" ") or k_hit("z") then
      local sk = SKILLS_CATALOG[chargen_idx].id
      if G.skills[sk] then
        G.skills[sk] = nil
      else
        local cnt = 0
        for _ in pairs(G.skills) do cnt = cnt + 1 end
        if cnt < 4 then G.skills[sk] = true else show_toast("Massimo 4 abilita'!") end
      end
      sfx_beep(540, 30)
    elseif act_start() then
      local cnt = 0
      for _ in pairs(G.skills) do cnt = cnt + 1 end
      if cnt == 4 then
        mode = "play"
        apply_chapter_enter(1)
        sfx_beep(800, 60)
      else
        show_toast("Seleziona esattamente 4 abilita' (" .. cnt .. "/4)")
        sfx_beep(200, 80)
      end
    end
    return
  end

  -- Play mode: Tab switching (keys 1-4 or L1/R1, ignored while typing prompt)
  if not (tab == 3 and AI_TERM.typing) then
    if k_hit("1") then tab = 1; sfx_beep(500, 20)
    elseif k_hit("2") then tab = 2; sfx_beep(500, 20)
    elseif k_hit("3") then tab = 3; sfx_beep(500, 20)
    elseif k_hit("4") or btnp("select") or k_hit("\t") then tab = 4; sfx_beep(500, 20)
    elseif btnp("l1") then tab = ((tab - 2) % 4) + 1; sfx_beep(500, 20)
    elseif btnp("r1") then tab = (tab % 4) + 1; sfx_beep(500, 20)
    end
  end

  -- Mouse click on top tabs
  if U.clicked(0) then
    for i = 1, 4 do
      local tx = 8 + (i - 1) * 102
      if U.x >= tx and U.x <= tx + 96 and U.y >= 4 and U.y <= 26 then
        tab = i
        sfx_beep(500, 20)
        return
      end
    end
  end

  if tab == 2 then
    hack_update()
    return
  elseif tab == 3 then
    ai_term_update()
    return
  elseif tab == 4 then
    if act_left() then reg_idx = ((reg_idx - 2) % #BOOK_ORDER) + 1; sfx_beep(420, 15)
    elseif act_right() then reg_idx = (reg_idx % #BOOK_ORDER) + 1; sfx_beep(420, 15)
    elseif act_up() then reg_idx = ((reg_idx - 8) % #BOOK_ORDER) + 1; sfx_beep(420, 15)
    elseif act_down() then reg_idx = ((reg_idx + 6) % #BOOK_ORDER) + 1; sfx_beep(420, 15)
    end
    return
  end

  -- Tab 1: Story navigation
  local ch = BOOK[G.chapter]
  if not ch then return end
  local n = #ch.choices
  if act_up() then choice_idx = ((choice_idx - 2) % n) + 1; sfx_beep(420, 20)
  elseif act_down() then choice_idx = (choice_idx % n) + 1; sfx_beep(420, 20)
  elseif act_ok() then
    pick_choice(ch.choices[choice_idx])
  elseif btnp("y") or k_hit("h") or k_hit("v") then
    if G.items.medkit and G.hp < G.max_hp then
      G.items.medkit = nil
      G.hp = math.min(G.max_hp, G.hp + 8)
      show_toast("Kit Medico usato: +8 PV")
      sfx_beep(740, 50)
      save_state()
    end
  end
end

-- === DRAW ===
local function draw_scene_box(scene_name, x, y)
  local r = SCENE_RECTS[scene_name] or SCENE_RECTS.wastes
  sspr(r[1], r[2], 160, 96, x, y)
  -- Subtle animated snow & CRT scanlines
  for _, s in ipairs(snow) do
    pset(x + math.floor(s.x), y + math.floor(s.y), COL.ICE_WHITE)
  end
  rect(x - 1, y - 1, 162, 98, COL.CYAN)
end

function _draw()
  U.begin()
  cls(COL.VOID)
  font("6x12")

  if mode == "title" then
    draw_panel(40, 24, 560, 312, COL.NAVY, COL.CYAN)
    draw_scene_box("heart", 80, 48)
    draw_scene_box("terminal", 400, 48)
    font("8x16")
    print("HEART OF ICE", 264, 56, COL.ICE_WHITE)
    font("6x12")
    print("RETRO-CYBERPUNK EDITION", 252, 78, COL.AMBER)
    print("Da Dave Morris // Estensione 6502 & 68000", 196, 158, COL.MIST)
    print("Capitoli originali (Bianco) + Estensione (Rosso)", 168, 174, COL.RED)

    local has_save = saved and saved(1) ~= nil
    if has_save then
      draw_panel(210, 210, 220, 28, title_sel == 1 and COL.SLATE or COL.VOID, title_sel == 1 and COL.AMBER or COL.STEEL)
      print("Continua Partita (Cap. " .. G.chapter .. ")", 232, 218, title_sel == 1 and COL.ICE_WHITE or COL.MIST)
      draw_panel(210, 246, 220, 28, title_sel == 2 and COL.SLATE or COL.VOID, title_sel == 2 and COL.AMBER or COL.STEEL)
      print("Nuova Partita", 278, 254, title_sel == 2 and COL.ICE_WHITE or COL.MIST)
    else
      draw_panel(210, 224, 220, 28, COL.SLATE, COL.AMBER)
      print("Inizia Avventura", 268, 232, COL.ICE_WHITE)
    end
    print("Frecce/D-Pad + Invio/A | 1-4 Schede", 214, 304, COL.STEEL)
    return
  end

  if mode == "chargen" then
    draw_panel(24, 18, 592, 324, COL.NAVY, COL.CYAN)
    font("8x16")
    print("CREAZIONE PERSONAGGIO (4 ABILITA')", 156, 28, COL.ICE_WHITE)
    font("6x12")
    local cnt = 0
    for _ in pairs(G.skills) do cnt = cnt + 1 end
    print("Selezionate: " .. cnt .. "/4   [A/Spazio: Attiva]   [Invio/Start: Inizia]", 130, 52, COL.AMBER)

    for i, sk in ipairs(SKILLS_CATALOG) do
      local y = 76 + (i - 1) * 28
      local sel = (chargen_idx == i)
      local active = G.skills[sk.id]
      rectfill(44, y, 552, 24, sel and COL.SLATE or COL.VOID)
      rect(44, y, 552, 24, active and COL.GREEN or (sel and COL.AMBER or COL.STEEL))
      print((active and "[X] " or "[ ] ") .. sk.name, 54, y + 6, active and COL.GREEN or COL.ICE_WHITE)
      print(sk.desc, 220, y + 6, COL.MIST)
    end
    if toast_t > 0 then
      draw_panel(160, 312, 320, 22, COL.DARK_RED, COL.RED)
      print(toast_msg, 174, 317, COL.ICE_WHITE)
    end
    return
  end

  -- Top Navigation Bar
  local tabs = { "[1] Storia", "[2] Rig & Soft", "[3] AI Node", "[4] Registro" }
  for i, label in ipairs(tabs) do
    local tx = 8 + (i - 1) * 102
    local active = (tab == i)
    rectfill(tx, 4, 96, 22, active and COL.SLATE or COL.NAVY)
    rect(tx, 4, 96, 22, active and COL.CYAN or COL.STEEL)
    print(label, tx + 8, 9, active and COL.ICE_WHITE or COL.MIST)
  end

  -- Top-right HUD: HP, Scads, Chapter badge (RED if non-original!)
  local ch = BOOK[G.chapter]
  local is_ext = ch and ch.ext
  local ch_col = is_ext and COL.RED or COL.ICE_WHITE
  local ch_bd = is_ext and COL.RED or COL.CYAN
  rectfill(424, 4, 208, 22, COL.NAVY)
  rect(424, 4, 208, 22, ch_bd)
  print(string.format("PV:%d/%d  $:%d", G.hp, G.max_hp, G.scads), 432, 9, COL.AMBER)
  print("CAP." .. tostring(G.chapter), 564, 9, ch_col)

  if tab == 2 then
    hack_draw()
  elseif tab == 3 then
    ai_term_draw()
  elseif tab == 4 then
    -- Registro Capitoli (Chapter Tracker)
    draw_panel(8, 34, 624, 298, COL.NAVY, COL.CYAN)
    local or_r, or_t, ex_r, ex_t = count_read()
    print(string.format("REGISTRO CAPITOLI  |  Originali: %d/%d  |  Estensione (ROSSO): %d/%d", or_r, or_t, ex_r, ex_t), 18, 42, COL.ICE_WHITE)
    print("Bianco/Ciano = Librogame Originale   |   Rosso = Nuovi Capitoli Retro-Cyberpunk", 18, 56, COL.MIST)

    local cols = 7
    for i, id in ipairs(BOOK_ORDER) do
      local c = BOOK[id]
      local col_i = (i - 1) % cols
      local row_i = math.floor((i - 1) / cols)
      local bx = 18 + col_i * 86
      local by = 78 + row_i * 34
      local read = G.read_chapters[id]
      local sel = (reg_idx == i)
      local bd = sel and COL.AMBER or (c.ext and COL.RED or COL.STEEL)
      local bg = read and (c.ext and COL.DARK_RED or COL.SLATE) or COL.VOID
      rectfill(bx, by, 80, 28, bg)
      rect(bx, by, 80, 28, bd)
      local num_col = c.ext and COL.RED or (read and COL.ICE_WHITE or COL.MIST)
      print(string.format("#%d %s", id, read and "[X]" or "[ ]"), bx + 6, by + 8, num_col)
    end

    local sel_id = BOOK_ORDER[reg_idx]
    local sel_ch = BOOK[sel_id]
    rectfill(18, 284, 604, 40, COL.BLACK)
    rect(18, 284, 604, 40, sel_ch.ext and COL.RED or COL.CYAN)
    if G.read_chapters[sel_id] then
      print(string.format("Cap. %d (%s) - %s", sel_id, sel_ch.area, sel_ch.title), 26, 290, sel_ch.ext and COL.RED or COL.ICE_WHITE)
      print(string.sub(sel_ch.text, 1, 92) .. "...", 26, 306, COL.MIST)
    else
      print(string.format("Cap. %d (%s) - Non ancora esplorato", sel_id, sel_ch.ext and "Estensione" or "Originale"), 26, 298, COL.STEEL)
    end
  else
    -- Tab 1: Story View
    -- Left Column
    draw_panel(8, 34, 218, 298, COL.NAVY, ch_bd)
    draw_scene_box(ch.scene, 37, 42)
    local tag = is_ext and string.format("CAPITOLO %d [ESTENSIONE]", ch.id) or string.format("CAPITOLO %d [ORIGINALE]", ch.id)
    print(tag, 18, 146, ch_col)
    print("Area: " .. ch.area, 18, 160, COL.ICE_BLUE)

    local cpu = HW_PARTS[G.rig.cpu]
    local ram = HW_PARTS[G.rig.ram]
    print("Deck: " .. (cpu and cpu.name or "?"), 18, 178, COL.GREEN)
    print("RAM:  " .. (ram and ram.kb or 0) .. " KB", 18, 192, COL.GREEN)

    print("Codici:", 18, 212, COL.AMBER)
    local cw_str = ""
    for k, _ in pairs(G.codewords) do cw_str = cw_str .. k .. " " end
    if cw_str == "" then cw_str = "(nessuno)" end
    print_wrapped(cw_str, 18, 226, 198, COL.ICE_WHITE, 3)

    print("Oggetti ([Y/H] Kit Medico):", 18, 272, COL.AMBER)
    local ix = 18
    for id, has in pairs(G.items) do
      if has and ITEMS_INFO[id] then
        draw_icon(ITEMS_INFO[id].icon, ix, 288)
        ix = ix + 20
      end
    end

    -- Right Column: Narrative + Choices
    draw_panel(232, 34, 400, 298, COL.NAVY, COL.STEEL)
    font("8x16")
    print(ch.title, 244, 42, is_ext and COL.RED or COL.ICE_WHITE)
    font("6x12")
    print_wrapped(ch.text, 244, 64, 376, COL.SILVER, 11)

    -- Choices
    local cy_base = 216
    for i, c in ipairs(ch.choices) do
      local cy = cy_base + (i - 1) * 28
      local sel = (choice_idx == i)
      local ok, why = choice_available(c)
      local target_ext = BOOK[c.to] and BOOK[c.to].ext
      local bg = sel and COL.SLATE or COL.VOID
      local bd = sel and (target_ext and COL.RED or COL.AMBER) or COL.STEEL
      rectfill(242, cy, 380, 24, bg)
      rect(242, cy, 380, 24, bd)

      local num_txt = string.format("[%d]", c.to)
      print(num_txt, 248, cy + 6, target_ext and COL.RED or COL.CYAN)
      local lbl = ok and c.label or (c.label .. " (" .. why .. ")")
      print(string.sub(lbl, 1, 52), 286, cy + 6, ok and (sel and COL.ICE_WHITE or COL.SILVER) or COL.STEEL)
    end
  end

  if toast_t > 0 then
    draw_panel(160, 336, 320, 20, COL.SLATE, COL.AMBER)
    print(toast_msg, 172, 340, COL.ICE_WHITE)
  else
    print("Frecce/D-Pad: Muovi | A/Invio: Conferma | 1-4 o L1/R1: Schede | [Y/H]: Kit Medico", 60, 342, COL.MIST)
  end
end

-- bm NES: the user interface of the Famicom / NES emulator. The machine itself is in C (core/src/bm/nes.c); this
-- cartridge lists the ROMs of /nes, loads one, passes the pads to it every frame, draws its picture, keeps the
-- battery RAM in /docs and has the menu. Original code.

local SW, SH = 256, 240
local AUTOPLAY = false        -- a build for the bridge (NES_PLAY=1): opens the first ROM and taps Start now and then; the logger writes the speed

-- the NES buttons as bits (nes.h): A B Select Start Up Down Left Right
local PAD_A, PAD_B, PAD_SELECT, PAD_START, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT = 1, 2, 4, 8, 16, 32, 64, 128
-- The NES has two buttons: B on the left, A on the right. On a pad the bottom and the right buttons are A, the left and the top
-- buttons are B (both work, so any hand fits). bm's names: on the RGB30 (and Nintendo pads) bottom is "b", right "a", left "y", top "x";
-- on a keyboard or an Xbox pad bottom is "a", right "b", left "x", top "y".
-- Keyboard as player (menu): off, the keyboard plays together with pad 1 (player 1); on, it is a player of its own: player 2 when a pad is player 1,
-- else player 1.
local kb_player = false
local nintendo = false
local kbp = 1                 -- the player the keyboard keys play
local function pad_layout()
  local c = controller and controller(1)
  nintendo = c and c.layout == "nintendo"
  kbp = (kb_player and c and c.kind ~= "keyboard" and c.kind ~= "none") and 2 or 1
end

local frames = 0
-- The region of the console: NTSC runs 60 frames a second, PAL 50. A European game runs 20% too fast as NTSC. "auto" takes the
-- header of the file, then the tags of its name; the choice of the menu is kept per ROM in /docs/nesreg.txt.
local region, region_choice, rom_name = "ntsc", "auto", ""
local hz, due = 60, 0         -- frames a second of the machine; the part of a frame that is due (in 60ths)
local REGION_FILE = "nesreg.txt"
local PAL_TAGS = { e = true, europe = true, pal = true, a = true, australia = true, f = true, france = true, g = true,
                   germany = true, i = true, italy = true, s = true, spain = true, sw = true, sweden = true, netherlands = true }
local NTSC_TAGS = { u = true, usa = true, j = true, japan = true, ntsc = true }
local function name_region(name)               -- "(Europe)", "(E)", "(USA, Europe)": a name that also says USA or Japan is NTSC
  local pal = false
  for tag in name:lower():gmatch("[%(%[]([^%)%]]*)[%)%]]") do
    for word in tag:gmatch("%a+") do
      if NTSC_TAGS[word] then return "ntsc" end
      if PAL_TAGS[word] then pal = true end
    end
  end
  return pal and "pal" or "ntsc"
end
local function saved_regions()
  local t = {}
  for name, r in (doc_read(REGION_FILE) or ""):gmatch("([^\r\n]+)=(%a+)") do
    if r == "pal" or r == "ntsc" then t[name] = r end
  end
  return t
end
local function save_region()
  local t, lines = saved_regions(), {}
  t[rom_name] = region_choice ~= "auto" and region_choice or nil
  for name, r in pairs(t) do lines[#lines + 1] = name .. "=" .. r end
  table.sort(lines)
  doc_write(REGION_FILE, table.concat(lines, "\n") .. "\n")
end
-- Sets the machine to the chosen region. A change of region resets it: true then. A kernel with no nes_region runs NTSC.
local function apply_region()
  if not nes_region then return false end
  local want = region_choice
  if want == "auto" then want = nes_info().region or name_region(rom_name) end
  local changed = want ~= region
  region = nes_region(want)
  hz = region == "pal" and 50 or 60
  return changed
end
function region_label()
  if not nes_region then return "Region: NTSC only" end
  local r = region == "pal" and "PAL" or "NTSC"
  if region_choice == "auto" then return "Region: Auto (" .. r .. ")" end
  return "Region: " .. r
end

local esc_grace = 0          -- ignores kernel's Esc->Start fallback while Esc opens/closes the .bm menu

-- the bridge build plays by itself: Start now and then, to pass a title screen
local function auto_pad(f)
  if f < 120 then return 0 end
  local t = f - 120
  if t % 90 < 6 then return PAD_START end
  if t % 90 > 60 then return PAD_RIGHT | ((t % 30) < 15 and PAD_A or 0) end
  return 0
end

-- The keyboard is read with keydown (rawkeys: it is not a controller, so Esc is only the .bm menu). USB usages:
-- WASD and the arrows move, O is B, P is A, "," is Select, "." is Start. Esc opens/closes the emulator menu.
local KB = { { 0x1A, PAD_UP }, { 0x16, PAD_DOWN }, { 0x04, PAD_LEFT }, { 0x07, PAD_RIGHT }, { 0x52, PAD_UP }, { 0x51, PAD_DOWN }, { 0x50, PAD_LEFT }, { 0x4F, PAD_RIGHT },
             { 0x12, PAD_B }, { 0x13, PAD_A }, { 0x36, PAD_SELECT }, { 0x37, PAD_START } }
local kprev = {}
local function kedge(u)                        -- true once when the key goes down; kscan() runs at the end of every update
  return keydown(u) and not kprev[u]
end
local function kscan() for _, u in ipairs({ 0x1A, 0x16, 0x52, 0x51, 0x28, 0x2C, 0x29, 0x15, 0x12, 0x13 }) do kprev[u] = keydown(u) end end
local function nav_up() return btnp("up") or kedge(0x1A) or kedge(0x52) end
local function nav_down() return btnp("down") or kedge(0x16) or kedge(0x51) end
local function nav_ok() return btnp("a") or kedge(0x28) or kedge(0x2C) or kedge(0x13) end
-- The key or button that started the cart (Enter, A) can still be down in the first frames: the list must not take it for a choice.
-- It plays a ROM only after every OK key and button has been up once.
local ok_armed = false
local function ok_held() return btn("a") or keydown(0x28) or keydown(0x2C) or keydown(0x13) end
local function ok_arm() if not ok_armed and not ok_held() then ok_armed = true end end

local function readpad(p)
  if AUTOPLAY and p == 1 then return auto_pad(frames) end
  local v = 0
  if p == kbp then for i = 1, #KB do if keydown(KB[i][1]) then v = v | KB[i][2] end end end
  if btn("up", p) then v = v | PAD_UP end
  if btn("down", p) then v = v | PAD_DOWN end
  if btn("left", p) then v = v | PAD_LEFT end
  if btn("right", p) then v = v | PAD_RIGHT end
  if btn("start", p) and not (p == 1 and esc_grace > 0) then v = v | PAD_START end
  if btn("select", p) then v = v | PAD_SELECT end
  local bottom, right, left, top
  if nintendo then bottom, right, left, top = "b", "a", "y", "x" else bottom, right, left, top = "a", "b", "x", "y" end
  if btn(bottom, p) or btn(right, p) then v = v | PAD_A end
  if btn(left, p) or btn(top, p) then v = v | PAD_B end
  if v & 0x0C0 == 0x0C0 then v = v & ~0x0C0 end         -- left and right together: none
  if v & 0x030 == 0x030 then v = v & ~0x030 end
  return v
end

local launched = false        -- opened from the NES or SNES tab of the menu with a ROM (cart_arg): no list, the last menu row closes the cartridge
local state = "browse"           -- browse, run, menu
local files, sel, msg = {}, 1, nil
local top = 1                                -- the first ROM of the list that shows (the list scrolls with the selector)
local function rom_rows() return math.max(1, (SCREEN_H - 60 - 90) // 18 + 1) end
local function rom_scroll()
  local rows = rom_rows()
  if sel < top then top = sel end
  if sel > top + rows - 1 then top = sel - rows + 1 end
  top = math.max(1, math.min(top, math.max(1, #files - rows + 1)))
end
local scr
local holdmenu, menusel = 0, 1
local show_fps = false
local draw_ms = { 0, 0 }
local toast = nil
local srm, pending_sram, sram_err = "", nil, nil
local last_sram, sram_backoff = nil, 0

-- How often a picture is made: every `every` emulated frames (1 = a picture each frame). The machine runs 60 frames a second (PAL: 50) whatever the picture
-- costs (frameskip), so the cart makes more pictures when the console keeps up and fewer when it does not. A window of 90 updates is timed. Same rules as bm SNES:
-- - overloaded: under 57 updates a second, or under 50 draws a second: a picture less often, and no step back for 15 seconds;
-- - three good windows in a row (58.8 updates and 55 draws a second or more), and the step back is allowed only when the cost measured now leaves room.
local every, win_n, win_t, win_last, cooldown, good = 1, 0, 0, nil, 0, 0
local win_dr, win_u, win_d, win_u_ticks = 0, 0, 0, 0
local last_ups = 0
local function adapt()
  local t = time()
  if win_last then win_t = win_t + (t - win_last); win_n = win_n + win_u_ticks end
  win_u_ticks = 0
  win_last = t
  if cooldown > 0 then cooldown = cooldown - 1 end
  if win_n >= 90 then
    local ups = win_n / win_t
    local dps = win_dr / win_t
    local cost = (win_u + win_d) / win_n
    last_ups = ups
    if ups < 57 or dps < 50 then
      good = 0
      if every < 4 then every = every + 1; cooldown = 900 end
    elseif ups >= 58.8 and dps >= 55 then
      good = good + 1
      if good >= 3 and every > 1 and cooldown == 0 and cost < (every == 2 and 11 or 13) then every = every - 1; good = 0
      elseif good >= 3 then good = 3 end
    else
      good = 0
    end
    win_n, win_t, win_dr, win_u, win_d = 0, 0, 0, 0, 0
  end
end
local mode = "sharp"
local START_MODE = "native"                      -- the default scale

-- The logger: one line a second in the kernel's log (`log`), no text on the screen. Read it with `pi.py line log` or the monitor command `log`.
-- Fields: t seconds; upd = emulated frames; drw = pictures drawn; fps = the console's loop; pic = picture every N frames;
-- umax/uavg = the longest and the mean update (ms); dmax/davg = the same for the draw; gap = the longest time between two draws (ms);
-- late = draws more than 40 ms after the last; lua = stat(1); then the machine's own times (us frame, ppu, cpu) and audio stats.
local dbg, dbg_n = nil, 0
local log_on = true
local lg = { t0 = nil, f0 = 0, drw = 0, umax = 0, dmax = 0, gap = 0, late = 0, last = nil, usum = 0, dsum = 0 }
local function log_reset(now) lg.t0 = now; lg.f0 = frames; lg.drw = 0; lg.umax = 0; lg.dmax = 0; lg.gap = 0; lg.late = 0; lg.usum = 0; lg.dsum = 0 end
local function log_draw(dm)
  local now = time()
  if not lg.t0 then log_reset(now) end
  if lg.last then
    local g = (now - lg.last) * 1000
    if g > lg.gap then lg.gap = g end
    if g > 40 then lg.late = lg.late + 1 end
  end
  lg.last = now
  lg.drw = lg.drw + 1; lg.dsum = lg.dsum + dm
  if dm > lg.dmax then lg.dmax = dm end
  if now - lg.t0 >= 1 then
    local n = math.max(1, frames - lg.f0)
    local d2 = dbg
    log(string.format("nes t=%.1f upd=%d drw=%d fps=%d pic=1/%d umax=%.1f uavg=%.1f dmax=%.1f davg=%.1f gap=%.0f late=%d lua=%.0f mode=%s hz=%d | %s | %s",
      now, frames - lg.f0, lg.drw, stat(2), every, lg.umax, lg.usum / n, lg.dmax, lg.dsum / math.max(1, lg.drw), lg.gap, lg.late, stat(1), mode, hz,
      d2 and d2.us or "-", d2 and d2.audio or "-"))
    log_reset(now)
  end
end

local function list_roms()
  files = {}
  msg = nil
  local l, why = doc_list("nes")
  if not l then msg = why or "the player did not allow the files"; return end
  for _, d in ipairs(l) do
    local ext = d.name:match("%.([^.]+)$")
    ext = ext and ext:lower()
    if ext == "nes" or ext == "unf" then files[#files + 1] = d end
  end
  table.sort(files, function(a, b) return a.name < b.name end)
  if sel > #files then sel = math.max(1, #files) end
end

local function save_sram(force)
  local s = nes_sram()
  if srm == "" then pending_sram = nil; return true end
  if s ~= nil and s ~= last_sram then pending_sram = s end
  if not pending_sram then return true end
  if not force and frames < sram_backoff then return false end
  local ok, why = doc_write(srm, pending_sram)
  if ok then
    local rec = sram_err ~= nil
    last_sram = pending_sram
    pending_sram, sram_err, sram_backoff = nil, nil, 0
    if rec then toast = nil; log("nes save " .. srm .. ": ok") end
    return true
  end
  sram_backoff = frames + 1800
  local r = tostring(why or "write failed")
  log("nes save " .. srm .. ": " .. r)
  sram_err = "Save failed: " .. r
  toast = sram_err:sub(1, 26)
  return false
end

local function open_rom(d)
  local data, why = doc_read(d.name, "nes")
  if not data then msg = why or "cannot read the file"; return end
  local ok, err = nes_load(data)
  if not ok then msg = err; return end
  rom_name = d.name
  region = nes_region and nes_region() or "ntsc"       -- the load set the region of the header
  region_choice = saved_regions()[rom_name] or "auto"
  apply_region()
  due = 0
  local info = nes_info()
  local base = d.name:gsub("%.[^.]*$", ""):gsub("[^%w_%-]", ""):sub(1, 8)
  if base == "" then base = "rom" end
  pending_sram, sram_err = nil, nil
  last_sram, sram_backoff = nil, 0
  srm = info.sram > 0 and (base .. ".nsv") or ""
  if srm ~= "" then
    local s = doc_read(srm)
    if s then nes_sram(s); last_sram = s end
  end
  msg = nil
  state = "run"
  frames = 0
  dbg = nil
  win_n, win_t, win_last, win_dr, win_u, win_d, win_u_ticks = 0, 0, nil, 0, 0, 0, 0
  lg.last = nil; lg.t0 = nil
end

local dx, dy, dw, dh = 0, 0, SW, SH            -- where and how big the picture is on the screen
-- "native": the screen is 256x256 (the console centres it in a 480x270 screen: 4x at whole pixels on a 1080p TV); "sharp": a whole-number scale (1x on a 360-line screen);
-- "fit": 4:3 on the whole screen; "gpu2" and "gpu3": the screen is 960x540 (a 1080p TV shows it at whole pixels) or 1280x720 (a 720p TV), and the GPU draws the
-- picture 2 or 3 times bigger (nes_to_sheet and sspr)
local gmesh
local pic_new = true                       -- the machine made a picture since the last nes_to_sheet
local scr_dirty = true
local gpu_pic, gpu_zoom = false, 3             -- the picture goes by the sprite sheet and sspr (no render target)
local last_sw, last_sh = 0, 0
local function layout()
  local w, h
  last_sw, last_sh = SCREEN_W, SCREEN_H
  if (mode == "gpu2" or mode == "gpu3") and SCREEN_H >= 480 then
    gpu_zoom = math.max(1, math.floor(math.min(SCREEN_H / SH, SCREEN_W / SW)))
    gpu_pic = true
    dw, dh = SW * gpu_zoom, SH * gpu_zoom
    dx, dy = (SCREEN_W - dw) // 2, (SCREEN_H - dh) // 2
    return
  end
  gpu_pic = false
  if mode == "full" then
    w, h = SCREEN_W, SCREEN_H
  elseif mode == "fit" then
    w, h = (SCREEN_H * 4) // 3, SCREEN_H
    if w > SCREEN_W then w = SCREEN_W; h = (SCREEN_W * 3) // 4 end
  else
    local s = math.max(1, math.floor(math.min(SCREEN_H / SH, SCREEN_W / SW)))   -- a whole number: every pixel the same size
    w, h = SW * s, SH * s
  end
  if w ~= dw or h ~= dh or not scr then
    dw, dh = w, h
    scr = target_create(dw, dh)             -- the machine scales its picture into it: the kernel's own scaling is slow
    scr_dirty = true
  end
  dx, dy = (SCREEN_W - dw) // 2, (SCREEN_H - dh) // 2
end

local filt = "off"
local MODE_LABEL = { sharp = "Scale: sharp", native = "Scale: native 256x256", gpu2 = "Scale: GPU 2x (540p)", gpu3 = "Scale: GPU 3x (720p)", fit = "Scale: fit 4:3", full = "Scale: full screen" }
local FILT_LABEL = { off = "Filter: off", blend = "Filter: soft blend", crt = "Filter: CRT blend", trinitron = "Filter: CRT Trinitron" }
function mode_label() return MODE_LABEL[mode] end
function filter_label() return FILT_LABEL[filt] end

local function save_prefs()
  doc_write("nesopt.cfg", string.format("mode=%s\nfilt=%s\nfps=%d\nkb=%d\nlog=%d\n",
    mode, filt, show_fps and 1 or 0, kb_player and 1 or 0, log_on and 1 or 0))
end

local function load_prefs()
  local s = doc_read("nesopt.cfg")
  if not s then return end
  local m, f
  for k, v in s:gmatch("(%w+)=([%w_]+)") do
    if k == "mode" and MODE_LABEL[v] then m = v
    elseif k == "filt" and FILT_LABEL[v] then f = v
    elseif k == "fps" then show_fps = (v == "1")
    elseif k == "kb" then kb_player = (v == "1")
    elseif k == "log" then log_on = (v == "1") end
  end
  if f then filt = f end
  if m then set_mode(m) end
end

-- the menu is 252 pixels high: centred, but it never goes below the screen (the native screen is 256 high)
function menu_top() return math.max(4, math.min(SCREEN_H // 2 - 70, SCREEN_H - 256)) end

-- Changes the scale mode. The GPU modes ask for a bigger screen (screen() takes effect at the next frame); a console that cannot give it keeps the mode it had.
function set_mode(m)
  local ok = true
  local sq = (filt == "off") and 360 or 720
  if m == "native" then ok = screen(256, 256)   -- the console puts it in the middle of a 480x270 screen: 4x at whole pixels on a 1080p TV
  elseif m == "gpu2" then ok = screen(960, 540)
  elseif m == "gpu3" then ok = screen(1280, 720)
  elseif m == "full" then ok = screen and screen(sq, sq) or false
  elseif m == "fit" and screen and screen(sq, sq) then ok = true
  elseif screen and SCREEN_W ~= 640 and (mode == "gpu2" or mode == "gpu3" or mode == "native" or mode == "full") then if not screen(640, 360) then screen(360, 360) end end
  if not ok then return false end
  mode = m
  layout()
  return true
end

function next_mode()
  local order = { "sharp", "native", "gpu2", "gpu3", "fit", "full" }
  local i = 1
  for k = 1, #order do if order[k] == mode then i = k end end
  for step = 1, #order do
    local m = order[(i + step - 1) % #order + 1]
    if set_mode(m) then return end
  end
end

function next_filter()
  local order = { "off", "blend", "crt", "trinitron" }
  local i = 1
  for k = 1, #order do if order[k] == filt then i = k end end
  filt = order[i % #order + 1]
  scr_dirty = true
  if (mode == "full" or mode == "fit") and screen then
    local sq = (filt == "off") and 360 or 720
    screen(sq, sq)
  end
  layout()
end

function _init()
  if devkit then devkit(0) end
  if devkit_chord then devkit_chord(false) end
  layout()
  local is_rgb30 = false
  if screen and screen(360, 360) then is_rgb30 = true end
  if START_MODE == "native" then
    if not set_mode("native") then set_mode("full") end
  elseif START_MODE ~= mode then
    set_mode(START_MODE)
  end
  if not AUTOPLAY then load_prefs() end
  pad_layout()
  frameskip(4)
  if rawkeys then rawkeys(true) end
  list_roms()
  if AUTOPLAY and files[1] then open_rom(files[1]) end
  local a = cart_arg and cart_arg()
  local name = a and a.path and a.path:match("([^/]+)$")
  if name and name:lower():match("%.nes$") then launched = true; open_rom({ name = name }) end
end

function _exit()
  save_sram(true)
  return true
end

function _update()
  if keydown(0x29) then esc_grace = 10 elseif esc_grace > 0 then esc_grace = esc_grace - 1 end
  if state == "browse" then
    if nav_up() then sel = math.max(1, sel - 1) end
    if nav_down() then sel = math.min(#files, sel + 1) end
    rom_scroll()
    if btnp("x") or kedge(0x15) then list_roms() end
    ok_arm()
    if ok_armed and nav_ok() and files[sel] then open_rom(files[sel]) end
  elseif state == "run" then
    -- the emulator menu: Esc on a keyboard, or L2 and R2 held for half a second on a pad
    local esc_edge = kedge(0x29)
    if btn("l2") and btn("r2") then holdmenu = holdmenu + 1 else holdmenu = 0 end
    if holdmenu > 30 or esc_edge then state = "menu"; menusel = 1; holdmenu = 0; toast = nil; save_sram(true); kscan(); return end
    win_u_ticks = win_u_ticks + 1
    due = due + hz                                      -- 60 updates a second: NTSC runs a frame in each, PAL in five of six
    if due >= 60 then
      due = due - 60
      local tf = time()
      local render = frames % every == 0
      nes_frame(readpad(1), readpad(2), render)         -- a picture every `every` frames
      local u = (time() - tf) * 1000
      win_u = win_u + u
      if log_on then lg.usum = lg.usum + u; if u > lg.umax then lg.umax = u end end
      if render then pic_new = true end
      frames = frames + 1
      if frames % 120 == 0 then pad_layout() end
      if frames % 3600 == 0 then save_sram(false) end
    end
  elseif state == "menu" then
    if nav_up() then menusel = math.max(1, menusel - 1) end
    if nav_down() then menusel = math.min(9, menusel + 1) end
    if nav_ok() then
      if menusel == 1 then state = "run"
      elseif menusel == 2 then save_sram(true); nes_reset(); frames = 0; lg.last = nil; lg.t0 = nil; state = "run"
      elseif menusel == 3 then show_fps = not show_fps; save_prefs()
      elseif menusel == 4 then next_mode(); save_prefs()
      elseif menusel == 5 then next_filter(); save_prefs()
      elseif menusel == 6 then
        if nes_region then                              -- Auto, NTSC, PAL
          toast = nil
          local ok_sram = save_sram(true)
          region_choice = region_choice == "auto" and "ntsc" or region_choice == "ntsc" and "pal" or "auto"
          if apply_region() then frames = 0; due = 0; lg.last = nil; lg.t0 = nil; if ok_sram then toast = "the game starts again" end end
          save_region()
        else toast = "update the kernel" end
      elseif menusel == 7 then kb_player = not kb_player; pad_layout(); save_prefs()
      elseif menusel == 8 then log_on = not log_on; log("nes log " .. (log_on and "on" or "off")); save_prefs()
      elseif launched then save_sram(true); quit() else save_sram(true); state = "browse"; list_roms(); if sram_err and not msg then msg = sram_err end end
    end
    if btnp("b") or kedge(0x29) or kedge(0x12) then state = "run"; holdmenu = 0 end
  end
  kscan()
end

-- The keys of the list as chips (prompt()): the keyboard's when it was used last, else the pad's.
function list_footer()
  local x, y = 8, SCREEN_H - 40
  local function item(key, text)
    x = prompt(key, x, y) + 4
    print(text, x, y, 0x9090A0)
    x = x + #text * 8 + 10
  end
  if lastinput() == "keyboard" then
    item("enter", "play"); item("r", "refresh"); item("esc", "menu")
    print("WASD O=B P=A ,=Sel .=Start", 8, y + 20, 0x9090A0)
  else
    item("A", "play"); item("X", "refresh")
    x, y = 8, y + 20
    item("L2", "+"); item("R2", "held: menu")
  end
end

function _draw()
  if state == "browse" then
    cls(0x201014)
    print("bm NES", 16, 12, 0xFF6060, 2)
    print("Put .nes files in the /nes", 16, 48, 0x9090A0)       -- two lines: the native screen is 256 wide
    print("folder of the SD card.", 16, 66, 0x9090A0)
    if #files == 0 then print("No ROM found.", 16, 100, 0xFFFFFF) end
    local y = 90
    rom_scroll()
    local last = math.min(#files, top + rom_rows() - 1)
    for i = top, last do
      local f = files[i]
      local c = (i == sel) and 0xFFFFFF or 0xA0A0B0
      if i == sel then rectfill(10, y - 1, SCREEN_W - 20, 17, 0x603040) end
      print(f.name:sub(1, 48), 16, y, c)
      print(string.format("%d KB", f.size // 1024), SCREEN_W - 120, y, c)
      y = y + 18
    end
    if top > 1 then print("^", SCREEN_W - 20, 72, 0x9090A0) end
    if last < #files then print("v " .. (#files - last) .. " more", SCREEN_W - 100, SCREEN_H - 60, 0x9090A0) end
    if msg then print(msg, 16, SCREEN_H - 62, 0xFF6060) end
    list_footer()
    return
  end
  if SCREEN_W ~= last_sw or SCREEN_H ~= last_sh then layout() end   -- screen() took effect
  if state == "run" then adapt() end
  local t0 = time()
  if gpu_pic then
    if pic_new then                            -- the sheet is made again only for a new picture (the GPU keeps its texture)
      nes_to_sheet(0, 0)
      pic_new = false
    end
    gmesh = gmesh or mesh({ -1, -1, 0, 1, -1, 0, 0, 1, 0 }, { 1, 2, 3, -1 }, { 0, 0, 1, 0, 0, 1 })
    zclear()                                   -- a 3D call opens the GPU's job (a tiny triangle, far away): the 2D that follows is drawn by the GPU, in the job
    camera3d(0, 0, -2000)
    light3d(0, 0, -1, 1)
    draw3d(gmesh, 0, 0, 0)
    rectfill(0, 0, SCREEN_W, SCREEN_H, 0)
    sspr(0, 0, 256, SH, dx, dy, false, false, gpu_zoom)
    if state == "run" then win_dr = win_dr + 1 end
    if state ~= "run" then lg.last = nil; lg.t0 = nil elseif log_on then log_draw(0) end
  else
    local direct = false
    if filt == "off" and dw == SW and dh == SH then          -- 1x: the picture goes straight into the page (no surface, no blit); nil while the 2D goes to the GPU
      direct = nes_draw(nil, dx, dy) ~= nil
    end
    if not direct and (pic_new or scr_dirty) then
      nes_draw(scr, dw, dh, filt ~= "off" and filt or nil)
      pic_new = false
      scr_dirty = false
    end
    local t1 = time()
    if dx > 0 then                             -- the screen has two buffers: the margins are cleared every frame
      rectfill(0, 0, dx, SCREEN_H, 0)
      rectfill(dx + dw, 0, SCREEN_W - dx - dw, SCREEN_H, 0)
    end
    if dy > 0 then
      rectfill(0, 0, SCREEN_W, dy, 0)
      rectfill(0, dy + dh, SCREEN_W, SCREEN_H - dy - dh, 0)
    end
    if not direct then scr:draw(dx, dy) end
    draw_ms = { (t1 - t0) * 1000, (time() - t1) * 1000 }
    if state == "run" then win_dr = win_dr + 1; win_d = win_d + draw_ms[1] + draw_ms[2] end
    if state ~= "run" then lg.last = nil; lg.t0 = nil elseif log_on then log_draw(draw_ms[1] + draw_ms[2]) end
  end
  dbg_n = dbg_n + 1
  if dbg_n % 30 == 0 then dbg = nes_debug() end
  if show_fps then print(string.format("%d fps  %.1f upd/s  pic 1/%d  %d Hz", stat(2), last_ups, every, hz), 4, 4, 0x00FF00) end
  if state == "menu" then
    rectfill(SCREEN_W // 2 - 110, menu_top(), 220, 252, 0x201014)
    rect(SCREEN_W // 2 - 110, menu_top(), 220, 252, 0xFF6060)
    local items = { "Resume", "Reset", show_fps and "FPS: on" or "FPS: off",
                    mode_label(), filter_label(), region_label(), kb_player and "Keyboard as player: on" or "Keyboard as player: off", log_on and "Log: on" or "Log: off", launched and "Back to the menu" or "Back to the list" }
    for i = 1, 9 do
      print(items[i], SCREEN_W // 2 - 90, menu_top() + 10 + (i - 1) * 21, i == menusel and 0xFFFFFF or 0x9090A0)
    end
    local info = nes_info()
    print(string.format("mapper %d  %d KB", info.mapper, info.prg // 1024), SCREEN_W // 2 - 90, menu_top() + 208, 0x9090A0)
    if toast then print(toast, SCREEN_W // 2 - 104, menu_top() + 228, 0xFFD050) end
  end
end

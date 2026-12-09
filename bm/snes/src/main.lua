-- bm SNES: the user interface of the Super Nintendo emulator. The machine itself is in C (core/src/bm/snes_*.c); this
-- cartridge lists the ROMs of /snes, loads one, passes the pads to it every frame, draws its picture, keeps the
-- battery RAM in /docs and has the menu. Original code.

local SW, SH = 256, 240
local AUTOPLAY = false        -- a build for the bridge (SNES_PLAY=1): opens the first ROM and plays by itself, with no test screen; the logger writes the speed
local M7TEST = false          -- a build for the bridge (SNES_M7TEST=1): opens m7test.sfc and presses the keys of its five variants by itself (docs/progress/snes-gpu-pi.md)
local AUTO = false            -- a test build opens the first ROM by itself (the bridge cannot press keys)

-- the SNES buttons as bits (snes.h): B Y Select Start Up Down Left Right A X L R
local BTNS = { { "b", 0x8000 }, { "y", 0x4000 }, { "select", 0x2000 }, { "start", 0x1000 }, { "up", 0x0800 },
               { "down", 0x0400 }, { "left", 0x0200 }, { "right", 0x0100 }, { "a", 0x0080 }, { "x", 0x0040 },
               { "l1", 0x0020 }, { "r1", 0x0010 } }
-- The SNES buttons sit as A right, B bottom, X top, Y left. On the RGB30 (and Nintendo pads) bm's names are the
-- same. On a keyboard or an Xbox pad bm's A is the bottom button and X the left one: swap them.
local SWAP = { a = "b", b = "a", x = "y", y = "x" }
local swap = false
-- Keyboard as player (menu): off, the keyboard plays together with pad 1 (player 1); on, it is a player of its own: player 2 when a pad is player 1,
-- else player 1.
local kb_player = false
local kbp = 1                 -- the player the keyboard keys play
local function pad_layout()
  local c = controller and controller(1)
  swap = not (c and c.layout == "nintendo")
  kbp = (kb_player and c and c.kind ~= "keyboard" and c.kind ~= "none") and 2 or 1
end

local frames = 0

-- the test build plays by itself (the bridge cannot press keys): through the title and the file select, then to the right
local function auto_pad(f)
  if f < 300 then return 0 end
  local t = f - 300
  if t < 2400 then                                              -- taps of Start, A and B in turn: the title, the file, the messages
    if t % 40 < 6 then
      if t < 400 then return ({ 0x1000, 0x0080, 0x8000 })[(t // 40) % 3 + 1] end    -- Start only at the title (in a level it is the pause)
      return ({ 0x0080, 0x8000 })[(t // 40) % 2 + 1]
    end
    return 0
  end
  return 0x0100 | ((t % 60) < 25 and 0x8000 or 0) | 0x4000      -- right, running (Y), jumping (B) now and then
end

-- The keyboard is read with keydown (rawkeys: it is not a controller, so Esc is not Start). USB usages:
-- WASD and the arrows move, U I O P are Y X B A (the SNES layout: Y left, X top, B bottom, A right), Q and E are L and R, "," is Select, "." is Start.
-- Esc opens the emulator menu.
local KB = { { 0x1A, 0x0800 }, { 0x16, 0x0400 }, { 0x04, 0x0200 }, { 0x07, 0x0100 }, { 0x52, 0x0800 }, { 0x51, 0x0400 }, { 0x50, 0x0200 }, { 0x4F, 0x0100 },
             { 0x18, 0x4000 }, { 0x0C, 0x0040 }, { 0x12, 0x8000 }, { 0x13, 0x0080 }, { 0x14, 0x0020 }, { 0x08, 0x0010 }, { 0x36, 0x2000 }, { 0x37, 0x1000 } }
local kprev = {}
local function kedge(u)                        -- true once when the key goes down; kscan() runs at the end of every update
  return keydown(u) and not kprev[u]
end
local function kscan() for _, u in ipairs({ 0x1A, 0x16, 0x52, 0x51, 0x28, 0x2C, 0x29, 0x15 }) do kprev[u] = keydown(u) end end
local function nav_up() return btnp("up") or kedge(0x1A) or kedge(0x52) end
local function nav_down() return btnp("down") or kedge(0x16) or kedge(0x51) end
local function nav_ok() return btnp("a") or kedge(0x28) or kedge(0x2C) end
-- The key or button that started the cart (Enter, A) can still be down in the first frames: the list must not take it for a choice.
-- It plays a ROM only after every OK key and button has been up once.
local ok_armed = false
local function ok_held() return btn("a") or keydown(0x28) or keydown(0x2C) end
local function ok_arm() if not ok_armed and not ok_held() then ok_armed = true end end

-- The Mode 7 test ROM script: 20 s of emulated time (1200 frames) for each variant 1 2 3 4 5 1. The keys are B or none, Y, A, X, L.
local M7_KEYS = { 0, 0x4000, 0x0080, 0x0040, 0x0020, 0 }
local M7_STEP = 1200
local m7f, m7v = 0, 0
local function m7_pad()
  local k = m7f // M7_STEP + 1
  if k > #M7_KEYS then k = #M7_KEYS end
  if k ~= m7v then
    m7v = k
    log(string.format("m7test variant %d step=%d t=%.1f", k == 6 and 1 or k, k, m7f / 60))
  end
  m7f = m7f + 1
  return M7_KEYS[k]
end

local function readpad(p)
  if M7TEST and p == 1 then return m7_pad() end
  if (AUTO or AUTOPLAY) and p == 1 then return auto_pad(frames) end
  local v = 0
  if p == kbp then for i = 1, #KB do if keydown(KB[i][1]) then v = v | KB[i][2] end end end
  for i = 1, #BTNS do
    local e = BTNS[i]
    local name = swap and SWAP[e[1]] or e[1]
    if btn(name, p) then v = v | e[2] end
  end
  if v & 0x0300 == 0x0300 then v = v & ~0x0300 end          -- left and right together: none
  if v & 0x0C00 == 0x0C00 then v = v & ~0x0C00 end
  return v
end

-- Export the sprites the game shows now: each tile an OAM sprite uses, with the palette of that sprite, laid out as in the video RAM
-- (16 tiles in a row, the second name table below the first) into a 128 x 256 PNG in /docs; bm Pixel imports it (Sheet > Import a PNG).
local SPR_SIZES = { { 1, 2 }, { 1, 4 }, { 1, 8 }, { 2, 4 }, { 2, 8 }, { 4, 8 }, { 2, 4 }, { 2, 4 } }     -- tiles a side: small and large
local toast, export_n = nil, 0
local srm, pending_sram, sram_err = "", nil, nil
local last_sram, sram_backoff = nil, 0
function export_sprites()
  local d = snes_debug()
  local ob = tonumber(d.regs:match("obsel (%x+)"), 16) or 0
  local base = (ob & 7) << 14
  local gap = ((((ob >> 3) & 3) + 1) << 14)
  local sz = SPR_SIZES[((ob >> 5) & 7) + 1]
  local oam = d.oam
  for y = 0, 255 do for x = 0, 127 do sset(x, 256 + y, nil) end end
  local done, count = {}, 0
  for i = 0, 127 do
    local x, y, t, a = oam:byte(i * 4 + 1), oam:byte(i * 4 + 2), oam:byte(i * 4 + 3), oam:byte(i * 4 + 4)
    local hi = (oam:byte(513 + (i >> 2)) >> ((i & 3) * 2)) & 3
    local big = hi & 2 ~= 0
    local tw = big and sz[2] or sz[1]
    local x9 = x | ((hi & 1) << 8)
    if x9 >= 256 then x9 = x9 - 512 end
    if (y < 224 or y + tw * 8 > 256) and x9 > -tw * 8 and x9 < 256 then
      for ty = 0, tw - 1 do
        for tx = 0, tw - 1 do
          local n = ((((t >> 4) + ty) & 15) << 4) | ((t + tx) & 15)
          local table2 = a & 1
          local key = table2 * 256 + n
          if not done[key] then
            done[key] = true
            count = count + 1
            local addr = base + table2 * gap + n * 32
            snes_tiles(addr, 4, 1, 1, (n & 15) * 8, 256 + (table2 * 16 + (n >> 4)) * 8, 128, (a >> 1) & 7)
          end
        end
      end
    end
  end
  if count == 0 then toast = "no sprite on the screen"; return end
  export_n = export_n + 1
  local name = string.format("spr%d.png", export_n)
  local bytes, why = sheet_png(0, 256, 128, 256)
  if not bytes then toast = "export failed: " .. tostring(why); return end
  local ok, err = doc_write(name, bytes)
  toast = ok and (count .. " tile(s) in /docs/" .. name) or ("export failed: " .. tostring(err))
end

local launched = false        -- opened from the NES or SNES tab of the menu with a ROM (cart_arg): no list, the last menu row closes the cartridge
local state = "browse"           -- browse, run, menu
local files, sel, msg = {}, 1, nil
local rom_name = "-"                         -- the ROM that plays (the logger writes it in each line)
local top = 1                                -- the first ROM of the list that shows (the list scrolls with the selector)
local function rom_rows() return math.max(1, (SCREEN_H - 40 - 90) // 18 + 1) end
local function rom_scroll()
  local rows = rom_rows()
  if sel < top then top = sel end
  if sel > top + rows - 1 then top = sel - rows + 1 end
  top = math.max(1, math.min(top, math.max(1, #files - rows + 1)))
end
local scr
local holdmenu, menusel = 0, 1
local esc_prev = false                        -- Esc was down at the last update (the menu opens and closes on the press)
local show_fps = false
local draw_ms = { 0, 0 }
local acc = { n = 0, f = 0, p = 0, s = 0, n2 = 0, tf = 0, bg = 0, ob = 0, wi = 0, co = 0, mi = 0 }
local snap                                         -- the test build's kept lines

-- How often a picture is made: every `every` emulated frames (1 = 60 pictures a second). The machine runs 60 frames a second whatever the picture costs
-- (frameskip), so the cart makes more pictures when the console keeps up and fewer when it does not. A window of 90 updates is timed, and the draws
-- and the cost of an update and a draw are summed in it. Pi Zero W, 2026-11-11 (log of a play): at 1/1 the updates stayed at 60 a second but the loop
-- fell to 30 draws a second with gaps of 56 ms; at 1/2 it held 58 draws a second. So the loop counts as much as the updates:
-- - overloaded: under 57 updates a second, or under 50 draws a second. A picture less often, and no step back for 15 seconds (60 seconds
--   when the step back to 1/1 or to a level that just failed was the cause: `hold`);
-- - three good windows in a row (58.8 updates and 55 draws a second or more), and a step back is allowed only when the frame predicted for the finer
--   level (`frame_ms`: CPU and sound of a frame plus PPU and draw of a picture, divided by the pictures) is under 14 ms for 1/1 and under 13 ms for the others.
--   2026-11-11 (Super Mario World, Pi Zero W): the old rule took the cost of the update and the draw of a light scene at 1/2 (9.9 ms) and went to 1/1; the
--   scene came back to a PPU of 9 ms and the loop fell to 37 pictures a second for two seconds. The predicted frame at 1/1 is 17.7 ms: it stays at 1/2.
local MAX_EVERY = 6        -- the coarsest picture rate: 1/6 (10 pictures a second). Doom on the Pi Zero W (Super FX drawing the 3D view) is over budget at 1/4: PPU 8.8 ms and the draw 3.2 ms a picture
local is_rgb30 = false
local every, win_n, win_t, win_last, cooldown, good = 3, 0, 0, nil, 0, 0
local win_dr, win_u, win_d, win_u_ticks, stepped = 0, 0, 0, 0, false     -- draws, update ms, draw ms and update ticks in the window; the last move was a step to a finer level
local dbg, dbg_n = nil, 0                    -- the last debug table and a counter of draws
local ppu_hi = 0                             -- the PPU time of a drawn frame (us), the highest of the last minute or so: it falls 1% a sample (two a second)
-- The ms of a frame at 1 picture in `k` frames, from the times the machine measured: the CPU and the sound of each frame, and the PPU and the draw
-- of each picture (a drawn frame, so a light scene at 1/2 does not look cheap at 1/1); the PPU is the highest of the last minute (`ppu_hi`). Pi Zero W, 2026-11-11, Super Mario World: 3.2 + 1.8 + (9.4 + 3.3) / k
-- = 17.7 ms at 1/1 (the frame is 16.7 ms), 11.4 ms at 1/2. nil when the machine has no times yet.
local function frame_ms(k)
  local us = dbg and dbg.us
  if not us then return nil end
  local p, sp, c = string.match(us, "ppu (%d+) spc (%d+) cpu (%d+)")
  if not p then return nil end
  local draw = win_dr > 0 and win_d / win_dr or 3.3
  -- The Super FX is not in `cpu`: a cartridge with the chip (Doom: 8 to 15 ms a frame on the Pi Zero W) adds its own time, else the cart steps to a finer picture while the chip eats the frame.
  local g = tonumber(string.match(us, " gsu (%d+)")) or 0
  return (tonumber(c) + tonumber(sp) + g) / 1000 + (math.max(tonumber(p), ppu_hi) / 1000 + draw) / k
end
local MINI, last_ups, last_dps = false, 0, 0              -- a test build with a one-line speed readout
local function adapt()
  local t = time()
  if win_last then win_t = win_t + (t - win_last); win_n = win_n + win_u_ticks end
  win_u_ticks = 0
  win_last = t
  if cooldown > 0 then cooldown = cooldown - 1 end
  if win_n >= 90 then
    local ups = win_n / win_t                          -- _update a second
    local dps = win_dr / win_t                         -- draws a second (the loop)
    local cost = (win_u + win_d) / win_n               -- ms of an update plus a draw
    last_ups, last_dps = ups, dps
    if ups < 57 or dps < 50 then
      good = 0
      if every < MAX_EVERY then every = every + 1; cooldown = stepped and 3600 or 900 end
      stepped = false
    elseif ups >= 58.8 and dps >= 55 then
      good = good + 1
      stepped = false                                  -- the last step held for a window: it was not the cause
      local room = frame_ms(every - 1)                  -- the cost of the finer level, predicted; the old rule (the cost now) when there are no times
      local need = 3
      local limit = every == 2 and 14 or 13
      if good >= need and every > 1 and cooldown == 0 and (room and room < limit or not room and cost < (every == 2 and 11 or 13)) then every = every - 1; good = 0; stepped = true
      elseif good >= need then good = need end
    else
      good = 0; stepped = false
    end
    win_n, win_t, win_dr, win_u, win_d = 0, 0, 0, 0, 0
  end
end

-- The ROM folder is /snes.
local rom_dir = "snes"

local function rom_files(dir)
  local out = {}
  local l, why = doc_list(dir)
  if not l then return nil, why end
  for _, d in ipairs(l) do
    local ext = d.name:match("%.([^.]+)$")
    ext = ext and ext:lower()
    if ext == "sfc" or ext == "smc" or ext == "swc" or ext == "fig" then out[#out + 1] = d end
  end
  return out
end

local function list_roms()
  files = {}
  msg = nil
  local l, why = rom_files("snes")
  if not l then msg = why or "the player did not allow the files"; return end
  files = l
  table.sort(files, function(a, b) return a.name < b.name end)
  if sel > #files then sel = math.max(1, #files) end
end

local function save_sram(force)
  local s = snes_sram()
  if srm == "" then pending_sram = nil; return true end
  if s ~= nil and s ~= last_sram then pending_sram = s end
  if not pending_sram then return true end
  if not force and frames < sram_backoff then return false end
  local ok, why = doc_write(srm, pending_sram)
  if ok then
    local rec = sram_err ~= nil
    last_sram = pending_sram
    pending_sram, sram_err, sram_backoff = nil, nil, 0
    if rec then toast = nil; log("snes save " .. srm .. ": ok") end
    return true
  end
  sram_backoff = frames + 1800
  local r = tostring(why or "write failed")
  log("snes save " .. srm .. ": " .. r)
  sram_err = "Save failed: " .. r
  toast = sram_err:sub(1, 26)
  return false
end

-- A DSP-1/2/3/4 cartridge needs the firmware of the chip (not in the repository): dspN.rom (8192 bytes), dsp1b.rom, or N.program.rom with N.data.rom, in /snes (or /sfc, the old folder).
local dsp_note = nil
local function load_dsp_fw(n)
  local l = doc_list(rom_dir) or {}
  local have = {}
  for _, f in ipairs(l) do have[f.name:lower()] = f.name end
  local names = n == 1 and { "dsp1b.rom", "dsp1.rom", "dsp1a.rom" } or { "dsp" .. n .. ".rom" }
  for _, nm in ipairs(names) do
    if have[nm] then
      local b = doc_read(have[nm], rom_dir)
      if b then
        local ok, why = snes_dsp_firmware(b)
        if ok then log("snes dsp" .. n .. " firmware " .. nm); return end
        dsp_note = nm .. ": " .. tostring(why)
        log("snes dsp" .. n .. " " .. dsp_note)
        return
      end
    end
  end
  local pn, dn = have["dsp" .. n .. ".program.rom"], have["dsp" .. n .. ".data.rom"]
  if pn and dn then
    local pb, db = doc_read(pn, rom_dir), doc_read(dn, rom_dir)
    if pb and db then
      local ok, why = snes_dsp_firmware(pb, db)
      if ok then log("snes dsp" .. n .. " firmware " .. pn); return end
      dsp_note = pn .. ": " .. tostring(why)
      log("snes dsp" .. n .. " " .. dsp_note)
      return
    end
  end
  dsp_note = "No DSP-" .. n .. " firmware: put " .. names[#names] .. " in /snes. The game runs without the chip."
  log("snes dsp" .. n .. " no firmware")
end

local function open_rom(d)
  local data, why = doc_read(d.name, rom_dir)
  if not data then msg = why or "cannot read the file"; return end
  local ok, err = snes_load(data)
  if not ok then msg = err; return end
  local info = snes_info()
  dsp_note = nil
  if info.dsp > 0 then load_dsp_fw(info.dsp) end
  local base = d.name:gsub("%.[^.]*$", ""):gsub("[^%w_%-]", ""):sub(1, 8)
  if base == "" then base = "rom" end
  pending_sram, sram_err = nil, nil
  last_sram, sram_backoff = nil, 0
  srm = info.sram > 0 and (base .. ".srm") or ""
  if srm ~= "" then
    local s = doc_read(srm)
    if s then snes_sram(s); last_sram = s end
  end
  msg = nil
  rom_name = (d.name:gsub("[^%w%._%-]", "")):sub(1, 24)
  log("snes rom " .. rom_name)
  state = "run"
  frames = 0
  win_n, win_t, win_last, win_dr, win_u, win_d, win_u_ticks = 0, 0, nil, 0, 0, 0, 0
end

local dx, dy, dw, dh = 0, 0, SW, SH            -- where and how big the picture is on the screen
-- "native": the screen is 256x256 (the console centres it in a 480x270 screen: 4x on a 1080p TV); "sharp": a whole-number scale (1x on a 360-line screen), all pixels the same size; "fit": 4:3 on the whole screen; "gpu2" and "gpu3": the screen is 960x540 (a 1080p TV
-- shows it at whole pixels) or 1280x720 (a 720p TV), and the GPU draws the picture 2 or 3 times bigger (snes_to_sheet and sspr)
local mode = "sharp"
local START_MODE = "native"                      -- the default scale; a test build starts in another mode
local cur_lines = 224                          -- lines of the picture now: 224, or 239 (PAL and overscan)

-- Where the picture goes for `lines` lines. A new size makes a new render target: the machine fills it whole.
local gmesh
-- the menu is 276 pixels high: centred, but it never goes below the screen
function menu_top() return math.max(4, math.min(SCREEN_H // 2 - 70, SCREEN_H - 280)) end
-- The logger: one line a second in the kernel's log (`log`), no text on the screen. Read it with `pi.py line log` or the monitor command `log`.
-- Fields: t seconds; upd = emulated frames; drw = pictures drawn; fps = the console's loop; pic = picture every N frames;
-- umax/uavg = the longest and the mean update (ms); dmax/davg = the same for the draw; gap = the longest time between two draws (ms);
-- late = draws more than 40 ms after the last; lua = stat(1); then the machine's own times (us frame, ppu, spc; the PPU parts).
local log_on = true                                -- the menu item "Log" switches it
local lg = { t0 = nil, f0 = 0, drw = 0, umax = 0, dmax = 0, gap = 0, late = 0, last = nil, usum = 0, dsum = 0 }
local function log_reset(now) lg.t0 = now; lg.f0 = frames; lg.drw = 0; lg.umax = 0; lg.dmax = 0; lg.gap = 0; lg.late = 0; lg.usum = 0; lg.dsum = 0 end
local function is_black(d)
  return d and d.inidisp and (d.inidisp & 0x80 ~= 0 or (d.inidisp & 0x0F) == 0)
end
function log_draw(dm)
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
    local scene = "-"                          -- the PPU mode and the layers on (main and sub screen): the scene a line was in
    do
      local m, tm, ts = string.match((d2 and d2.regs) or "", "mode (%d) obsel %x+ tm (%x+) ts (%x+)")
      if m then scene = "m" .. m .. "/" .. tm .. "/" .. ts end
    end
    local blk = ""
    if frames > 180 and is_black(d2) then
      local st = (d2.wai and " WAI" or "") .. (d2.stp and " STP" or "")
      blk = string.format(" pc=%06X%s inidisp=%02X spc=%s@%04X ports=[%s]",
        d2.pc or 0, st, d2.inidisp, d2.spc or "-", d2.spc_pc or 0, d2.ports or "")
    end
    log(string.format("snes t=%.1f upd=%d drw=%d fps=%d pic=1/%d umax=%.1f uavg=%.1f dmax=%.1f davg=%.1f gap=%.0f late=%d lua=%.0f mode=%s rom=%s scn=%s | %s | %s%s",
      now, frames - lg.f0, lg.drw, stat(2), every, lg.umax, lg.usum / n, lg.dmax, lg.dsum / math.max(1, lg.drw), lg.gap, lg.late, stat(1), mode, rom_name, scene,
      d2 and d2.us or "-", d2 and d2.us_ppu or "-", blk))
    log_reset(now)
  end
end
local GPU_EMPTY = false                    -- a test: no picture, to time the empty 720p frame
local pic_new = true                       -- the machine made a picture since the last snes_to_sheet
local scr_dirty = true
local GPU3D = true                         -- call zclear() so that the GPU draws the 2D (needed at 1280x720)
local gpu_pic, gpu_zoom = false, 3             -- the picture goes by the sprite sheet and sspr (no render target)
local last_sw, last_sh = 0, 0
local function layout(lines)
  local w, h
  last_sw, last_sh = SCREEN_W, SCREEN_H
  if (mode == "gpu2" or mode == "gpu3") and SCREEN_H >= 448 then
    gpu_zoom = math.max(1, math.floor(math.min(SCREEN_H / lines, SCREEN_W / 256)))
    gpu_pic = true
    dw, dh = 256 * gpu_zoom, lines * gpu_zoom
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
    local s = math.max(1, math.floor(math.min(SCREEN_H / lines, SCREEN_W / 256)))   -- a whole number: every pixel the same size
    w, h = 256 * s, lines * s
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
  doc_write("snesopt.cfg", string.format("mode=%s\nfilt=%s\nfps=%d\nkb=%d\nlog=%d\n",
    mode, filt, show_fps and 1 or 0, kb_player and 1 or 0, log_on and 1 or 0))
end

local function load_prefs()
  local s = doc_read("snesopt.cfg")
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

-- Changes the scale mode. The GPU modes ask for a bigger screen (screen() takes effect at the next frame); a console that cannot give it keeps the mode it had.
function set_mode(m)
  local ok = true
  local sq = (filt == "off") and 360 or 720
  if m == "native" then ok = screen(256, 256)   -- the console puts it in the middle of a 480x270 screen: 4x at whole pixels on a 1080p TV
  elseif m == "gpu2" then ok = screen(960, 540)
  elseif m == "gpu3" then ok = screen(1280, 720)
  elseif m == "full" then ok = screen and screen(sq, sq) or false
  elseif m == "fit" and screen and screen(sq, sq) then ok = true
  elseif screen and SCREEN_W ~= 640 and (mode == "gpu2" or mode == "gpu3" or mode == "native" or mode == "full") then screen(640, 360) end
  if not ok then return false end
  mode = m
  layout(cur_lines)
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
  layout(cur_lines)
end

function _init()
  if devkit then devkit(0) end
  if devkit_chord then devkit_chord(false) end
  layout(cur_lines)
  if screen and screen(360, 360) then
    is_rgb30 = true
    every = 1
  end
  if START_MODE == "native" then
    if not set_mode("native") then set_mode("full") end
  elseif START_MODE ~= mode then
    set_mode(START_MODE)
  end
  if not AUTO and not AUTOPLAY and not M7TEST then load_prefs() end
  pad_layout()
  frameskip(4)
  if rawkeys then rawkeys(true) end
  list_roms()
  if (AUTO or AUTOPLAY) and files[1] then open_rom(files[1]) end
  local a = cart_arg and cart_arg()
  local name = a and a.path and a.path:match("([^/]+)$")
  local low = name and name:lower()
  if low and (low:match("%.s[fm]c$") or low:match("%.swc$") or low:match("%.fig$")) then launched = true; open_rom({ name = name }) end
  if M7TEST then
    local pick
    for _, f in ipairs(files) do
      local n = f.name:lower()
      if n == "m7test.sfc" then pick = f; break end
      if not pick and n:sub(1, 6) == "m7test" then pick = f end
    end
    if pick then open_rom(pick) else log("m7test no ROM named m7test* in " .. rom_dir) end
  end
end

function _exit()
  save_sram(true)
  return true
end

function _update()
  if state == "browse" then
    if nav_up() then sel = math.max(1, sel - 1) end
    if nav_down() then sel = math.min(#files, sel + 1) end
    rom_scroll()
    if btnp("x") or kedge(0x15) then list_roms() end
    ok_arm()
    if ok_armed and nav_ok() and files[sel] then open_rom(files[sel]) end
  elseif state == "run" then
    -- the emulator menu: Esc on a keyboard, or L2 and R2 held for half a second on a pad (Q and E are L and R of the game)
    local esc_edge = kedge(0x29)
    if btn("l2") and btn("r2") then holdmenu = holdmenu + 1 else holdmenu = 0 end
    if holdmenu > 30 or esc_edge then state = "menu"; menusel = 1; holdmenu = 0; toast = nil; save_sram(true); kscan(); return end
    local bench = AUTO and frames >= 600 and frames < 3200      -- the test build: every frame in this range is drawn, and the time of the parts is summed: the same frames in every run
    if not (AUTO and frames >= 3200) then                                -- the test build stops at frame 3200: the same picture in every run, to compare two kernels
      local tf = time()
      if not AUTO then win_u_ticks = win_u_ticks + 1 end
      local render = bench or pic_due(frames, AUTO and 4 or every)
      snes_frame(readpad(1), readpad(2), render)      -- a picture every `every` frames (pic.lua); the test build: every fourth
      local u = (time() - tf) * 1000
      win_u = win_u + u
      if log_on then lg.usum = lg.usum + u; if u > lg.umax then lg.umax = u end end
      if render then pic_new = true end
      if bench then acc.tf = acc.tf + (time() - tf) end
    end
    if bench then
      local bg, ob, wi, co, mi = string.match(snes_debug().us_ppu, "bg (%d+) obj (%d+) win (%d+) comp (%d+) mix (%d+)")
      if bg then acc.n2 = acc.n2 + 1; acc.bg = acc.bg + bg; acc.ob = acc.ob + ob; acc.wi = acc.wi + wi; acc.co = acc.co + co; acc.mi = acc.mi + mi end
    end
    frames = frames + 1
    if frames % 120 == 0 then pad_layout() end
    if frames % 3600 == 0 then save_sram(false) end
  elseif state == "menu" then
    if nav_up() then menusel = math.max(1, menusel - 1) end
    if nav_down() then menusel = math.min(9, menusel + 1) end
    if nav_ok() then
      if menusel == 1 then state = "run"
      elseif menusel == 2 then save_sram(true); snes_reset(); state = "run"
      elseif menusel == 3 then show_fps = not show_fps; save_prefs()
      elseif menusel == 4 then next_mode(); save_prefs()
      elseif menusel == 5 then next_filter(); save_prefs()
      elseif menusel == 6 then kb_player = not kb_player; pad_layout(); save_prefs()
      elseif menusel == 7 then export_sprites()
      elseif menusel == 8 then log_on = not log_on; log("snes log " .. (log_on and "on" or "off")); save_prefs()
      elseif launched then save_sram(true); quit() else save_sram(true); state = "browse"; list_roms(); if sram_err and not msg then msg = sram_err end end
    end
    if btnp("b") or kedge(0x29) then state = "run"; holdmenu = 0 end
  end
  kscan()
end

-- The keys of the list as chips (prompt()): the keyboard's when it was used last, else the pad's.
local function list_footer()
  if not prompt then
    print("Enter or A play   R or X refresh   L2+R2 menu", 16, SCREEN_H - 24, 0x8090A0)
    return
  end
  local x, y = 8, SCREEN_H - 40
  local function item(key, text)
    x = prompt(key, x, y) + 4
    print(text, x, y, 0x90A0B0)
    x = x + #text * 8 + 10
  end
  if lastinput and lastinput() == "keyboard" then
    item("enter", "play"); item("r", "refresh"); item("esc", "menu")
    print("WASD UIOP=YXBA QE=LR ,=Sel .=Start", 8, y + 20, 0x90A0B0)
  else
    item("A", "play"); item("X", "refresh")
    x, y = 8, y + 20
    item("L2", "+"); item("R2", "held: menu")
  end
end

local function update_dbg()
  -- the machine's debug table is big (strings, the sprite table): the test build takes it at every picture, the cart twice a second, for the message of a screen that stays off
  dbg_n = dbg_n + 1
  if AUTO or dbg_n % 30 == 0 then
    dbg = snes_debug(AUTO and 0xCFC0 or nil)
    local pu = dbg and dbg.us and string.match(dbg.us, "ppu (%d+)")
    if pu then ppu_hi = math.max(tonumber(pu), ppu_hi * 0.99) end       -- a light scene does not make the next heavy one a surprise
  end
end

local function draw_black_banner(d)
  if is_black(d) and frames > 180 and not AUTO and show_fps then      -- a game that keeps the screen off: say why (only with "FPS: on")
    local io = {}
    for i = 1, 6 do io[i] = string.format("%04X", d.io[i]) end
    print(string.format("screen off: PC %06X%s%s  nmi %02X  sound %s %04X", d.pc, d.wai and " WAI" or "",
      d.stp and " STP" or "", d.nmi, d.spc, d.spc_pc), 4, SCREEN_H - 32, 0xFF8040)
    print("reads: " .. table.concat(io, " ") .. "  " .. snes_info().mapping .. " " .. snes_info().title, 4,
      SCREEN_H - 16, 0xFF8040)
    print("cpu " .. d.cpu_code .. "  spc " .. d.spc_code, 4, SCREEN_H - 48, 0xFF8040)
    print("ports " .. d.ports, 4, SCREEN_H - 64, 0xFF8040)
  end
end

function _draw()
  if state == "browse" then
    cls(0x101820)
    print("bm SNES", 16, 12, 0xFFD050, 2)
    print("Put .sfc or .smc files in the /snes", 16, 48, 0x8090A0)
    print("folder of the SD card.", 16, 66, 0x8090A0)
    if #files == 0 then print("No ROM found.", 16, 100, 0xFFFFFF) end
    local y = 90
    rom_scroll()
    local last = math.min(#files, top + rom_rows() - 1)
    local maxc = math.max(18, (SCREEN_W - 32) // 8)
    for i = top, last do
      local f = files[i]
      local c = (i == sel) and 0xFFFFFF or 0x90A0B0
      if i == sel then rectfill(10, y - 1, SCREEN_W - 20, 17, 0x304860) end
      print(f.name:gsub("%.[^.]+$", ""):sub(1, maxc), 16, y, c)
      y = y + 18
    end
    if top > 1 then print("^", SCREEN_W - 20, 72, 0x8090A0) end
    if msg then print(msg, 16, SCREEN_H - 72, 0xFF6060) end
    list_footer()
    return
  end
  if SCREEN_W ~= last_sw or SCREEN_H ~= last_sh then layout(cur_lines) end   -- screen() took effect
  if state == "run" and not AUTO then adapt() end
  if gpu_pic then
    local lines = cur_lines
    if pic_new then                            -- the sheet is made again only for a new picture (the GPU keeps its texture)
      lines = snes_to_sheet(0, 0)
      pic_new = false
    end
    if lines ~= cur_lines then cur_lines = lines; layout(lines) end
    if GPU3D then                              -- a 3D call opens the GPU's job (a tiny triangle, far away): the 2D that follows is drawn by the GPU, in the job
      gmesh = gmesh or mesh({ -1, -1, 0, 1, -1, 0, 0, 1, 0 }, { 1, 2, 3, -1 }, { 0, 0, 1, 0, 0, 1 })
      zclear()
      camera3d(0, 0, -2000)
      light3d(0, 0, -1, 1)
      draw3d(gmesh, 0, 0, 0)
    end
    rectfill(0, 0, SCREEN_W, SCREEN_H, 0)
    if not GPU_EMPTY then sspr(0, 0, 256, lines, dx, dy, false, false, gpu_zoom) end
    if state == "run" then win_dr = win_dr + 1 end
    update_dbg()
    if log_on and state == "run" then log_draw(0) end
    if MINI then print(string.format("%.0f fps  %.1f upd/s  pic 1/%d  x%d  gpu %.0f  frame %.0f ms  job %.0f ms  wait %.0f ms", stat(2), last_ups, every, gpu_zoom, stat(9), stat(1), stat(16), stat(18)), 4, 4, 0x00FF00) end
    draw_black_banner(dbg)
    if state == "menu" then
      rectfill(SCREEN_W // 2 - 110, menu_top(), 220, 276, 0x101820)
      local items = { "Resume", "Reset", show_fps and "FPS: on" or "FPS: off", mode_label(), filter_label(), kb_player and "Keyboard as player: on" or "Keyboard as player: off", "Export sprites to /docs", log_on and "Log: on" or "Log: off", launched and "Back to the menu" or "Back to the list" }
      for i = 1, 9 do print(items[i], SCREEN_W // 2 - 90, menu_top() + 12 + (i - 1) * 24, i == menusel and 0xFFFFFF or 0x8090A0) end
      if toast then print(toast, SCREEN_W // 2 - 104, menu_top() + 248, 0xFFD050)
    elseif dsp_note then print(dsp_note:sub(1, 34), SCREEN_W // 2 - 104, menu_top() + 248, 0xFF8060) end
    end
    return
  end
  local t0 = time()
  local direct = false
  local lines
  if filt == "off" and dw == 256 and dh == cur_lines then          -- 1x: the picture goes straight into the page (no surface, no blit); nil while the 2D goes to the GPU
    lines = snes_draw(nil, dx, dy)
    direct = lines ~= nil
  end
  if not direct then
    if pic_new or scr_dirty then
      lines = snes_draw(scr, dw, dh, filt ~= "off" and filt or nil)
      pic_new = false
      scr_dirty = false
    else
      lines = cur_lines
    end
  end
  local t1 = time()
  if lines ~= cur_lines then cur_lines = lines; layout(lines) end   -- the next picture has the new size
  if dx > 0 then                                   -- the screen has two buffers: the margins are cleared every frame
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
  update_dbg()
  local d = dbg
  draw_black_banner(d)
  if AUTO then                                           -- the test build: the mean cost of the parts over the same game frames (600 to 3200), to compare two kernels
    local f, p, sp = string.match(d.us, "us frame (%d+) ppu (%d+) spc (%d+)")
    if f and d.frames >= 600 and d.frames < 3300 then
      acc.n = acc.n + 1; acc.f = acc.f + f; acc.p = acc.p + p; acc.s = acc.s + sp
    end
    if acc.n > 0 then print(string.format("mean of %d draws, frames 600-%d: frame %d ppu %d spc %d us", acc.n, math.min(d.frames, 3300), acc.f // acc.n, acc.p // acc.n, acc.s // acc.n), 4, 90, 0xFFFF00) end
  end
  if AUTO and show_fps then                              -- the test build: the PPU registers, the first sprites, the other sprites, a tile and a palette; the overworld's values are kept
    local o, first, rest = d.oam, {}, {}
    for i = 0, 127 do
      local b = i * 4
      local y = o:byte(b + 2)
      if y < 224 then
        local hi = (o:byte(513 + (i >> 2)) >> ((i & 3) * 2)) & 3
        local t = string.format("%d:%d,%d t%02X a%02X s%d", i, o:byte(b + 1) + (hi & 1) * 256, y, o:byte(b + 3), o:byte(b + 4), hi >> 1)
        if #first < 4 then first[#first + 1] = t end
        if o:byte(b + 3) ~= 0x7E and #rest < 7 then rest[#rest + 1] = t end
      end
    end
    local hx, cg = {}, {}
    for i = 1, 16 do hx[i] = string.format("%02X", d.vram:byte(i)) end
    for i = 1, 8 do cg[i] = string.format("%02X%02X", d.cgram:byte(i * 2), d.cgram:byte(i * 2 - 1)) end
    local lines = { d.regs, "first: " .. table.concat(first, "  "), (acc.n2 > 0) and string.format("%d fr %.2f ms: bg %d obj %d win %d comp %d mix %d = %d us", acc.n2, acc.tf * 1000 / acc.n2, acc.bg // acc.n2, acc.ob // acc.n2, acc.wi // acc.n2, acc.co // acc.n2, acc.mi // acc.n2, (acc.bg + acc.ob + acc.wi + acc.co + acc.mi) // acc.n2) or ("other: " .. table.concat(rest, "  ")), "t7E " .. table.concat(hx, "", 1, 8) .. " vm " .. d.vmap:sub(193, 256) }
    if not snap and d.regs:find("hofs 1003") and #first > 0 and d.inidisp == 0x0F then snap = lines end       -- the overworld: keep it
    local out = snap or lines
    for i = 1, #out do print(out[i], 4, 282 + i * 16, snap and 0xFFC080 or 0x80FF80) end
  end
  if AUTO and show_fps then
    rectfill(0, 0, 400, 78, 0)                          -- a black bar under the lines, to read them
    print(string.format("%d fps  pic 1/%d  blank %02X  tm %02X  sound %s %04X", stat(2), every, d.inidisp, d.tm, d.spc, d.spc_pc), 4, 4, 0x00FF00)
    print(d.us_ppu, 4, 36, 0x00FF00)
    print(d.audio, 4, 52, 0x00FF00)
    print(string.format("PC %06X%s%s  nmi %02X  reads %04X %04X %04X  frames %d", d.pc, d.wai and " WAI" or "", d.stp and " STP" or "", d.nmi, d.io[1], d.io[3], d.io[6], d.frames), 4, 68, 0x00FF00)
    print(d.us .. string.format("  copy %.1f blit %.1f ms  lua %.0f ms", draw_ms[1], draw_ms[2], stat(1)), 4, 20, 0x00FF00)
  end
  if MINI or (show_fps and not AUTO) then
    print(string.format("%d fps  %.1f upd/s  pic 1/%d", stat(2), last_ups, every), 4, 4, 0x00FF00)   -- one line: the loop, the machine (updates a second), the picture rate
    if show_fps and dbg and dbg.us then print(dbg.us, 4, 16, 0x00FF00) end
  end
  if state == "menu" then
    rectfill(SCREEN_W // 2 - 110, menu_top(), 220, 276, 0x101820)
    rect(SCREEN_W // 2 - 110, menu_top(), 220, 276, 0xFFD050)
    local items = { "Resume", "Reset", show_fps and "FPS: on" or "FPS: off",
                    mode_label(), filter_label(), kb_player and "Keyboard as player: on" or "Keyboard as player: off", "Export sprites to /docs", log_on and "Log: on" or "Log: off", launched and "Back to the menu" or "Back to the list" }
    for i = 1, 9 do
      print(items[i], SCREEN_W // 2 - 90, menu_top() + 12 + (i - 1) * 24, i == menusel and 0xFFFFFF or 0x8090A0)
    end
    print(snes_info().title, SCREEN_W // 2 - 90, menu_top() + 232, 0x8090A0)
    if toast then print(toast, SCREEN_W // 2 - 104, menu_top() + 248, 0xFFD050) end
  end
end

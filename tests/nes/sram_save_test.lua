-- Test of NES SRAM save error handling and retry (bm/nes/src/main.lua):
--   build/host/luahost tests/nes/sram_save_test.lua [ROOT]
local ROOT = arg[1] or "."

local checks, fails = 0, 0
local function check(ok, msg)
  checks = checks + 1
  if not ok then
    fails = fails + 1
    io.write("FAIL " .. msg .. "\n")
  end
end

SCREEN_W, SCREEN_H = 640, 360

local now = 0
local logs = {}
local prints = {}
local writes = {}
local btn_down, btn_press, key_down = {}, {}, {}
local sram_val = nil
local write_ok, write_why = true, nil
local rom_sram_size = 8192
local cur_region = "ntsc"

function time() return now end
function stat() return 60 end
function log(s) logs[#logs + 1] = s end
function devkit() end
function devkit_chord() end
function rawkeys() end
function frameskip() end
function cart_arg() return nil end
function quit() end
function screen() return false end
function target_create() return { draw = function() end } end
function controller() return { kind = "gamepad", layout = "nintendo" } end
function btn(name) return btn_down[name] == true end
function btnp(name) return btn_press[name] == true end
function keydown(code) return key_down[code] == true end
function cls() end
function rectfill() end
function rect() end
function print(text, x, y, c) prints[#prints + 1] = { text = tostring(text), x = x, y = y, c = c } end
function prompt(k, x, y) return x + 16 end
function lastinput() return "gamepad" end

function doc_list(dir)
  if dir == "nes" then
    return {
      { name = "zelda_legend.nes", size = 4096 },
      { name = "nosram.nes", size = 2048 },
    }
  end
  return {}
end

function doc_read(name, dir)
  if dir == "nes" then return "NESROM_" .. name end
  return nil
end

function doc_write(name, data)
  writes[#writes + 1] = { name = name, data = data }
  if name:match("%.nsv$") and not write_ok then
    return nil, write_why
  end
  return true
end

function nes_load() return true end
function nes_info() return { sram = rom_sram_size, mapper = 1, prg = 131072, region = "ntsc" } end
function nes_region(want)
  if want ~= nil then cur_region = want end
  return cur_region
end
function nes_sram(v)
  if v ~= nil then return end
  return sram_val
end
function nes_frame() end
function nes_reset() end
function nes_draw() return true end
function nes_debug() return { us = "us 0", audio = "ok" } end

dofile(ROOT .. "/bm/nes/src/main.lua")

local function step(opts)
  opts = opts or {}
  btn_down = opts.btn or {}
  btn_press = opts.btnp or {}
  key_down = opts.key or {}
  now = now + 1 / 60
  _update()
end

local function render()
  prints = {}
  _draw()
end

local function has_print(pred)
  for _, p in ipairs(prints) do
    if pred(p.text) then return p.text end
  end
  return nil
end

local function has_log(pat)
  for _, l in ipairs(logs) do
    if l:find(pat, 1, true) then return l end
  end
  return nil
end

local function nsv_writes()
  local out = {}
  for _, w in ipairs(writes) do
    if w.name:match("%.nsv$") then out[#out + 1] = w end
  end
  return out
end

_init()

-- Frame 1 arms ok_armed; frame 2 opens the second ROM (zelda_legend.nes -> zelda_le.nsv).
step()
step({ btnp = { down = true } })
step({ btnp = { a = true } })

-- 1. First save fails at frame 3600; toast <= 26 chars and log records failure.
sram_val = "NES_SRAM_1"
write_ok, write_why = false, "disk full and read only filesystem"
for _ = 1, 3600 do step() end
local nw = nsv_writes()
check(#nw == 1 and nw[1].name == "zelda_le.nsv" and nw[1].data == "NES_SRAM_1",
  "first save writes zelda_le.nsv")
check(has_log("nes save zelda_le.nsv: disk full and read only filesystem") ~= nil,
  "failure is logged with filename and reason")

-- Open menu with nes_sram() == nil while doc_write still fails: retry uses pending_sram.
sram_val = nil
step({ key = { [0x29] = true } })
nw = nsv_writes()
check(#nw == 2 and nw[2].name == "zelda_le.nsv" and nw[2].data == "NES_SRAM_1",
  "retry on nes_sram() == nil reuses pending_sram")
render()
local toast_txt = has_print(function(t) return t:sub(1, 13) == "Save failed: " end)
check(toast_txt ~= nil, "menu draws failure toast")
check(toast_txt ~= nil and #toast_txt <= 26, "failure toast fits <= 26 chars (got " .. tostring(toast_txt and #toast_txt) .. ")")

-- 2. menusel == 6 (region toggle): when save_sram() fails and region changes (ntsc -> pal),
--    toast must NOT be overwritten by "the game starts again".
for _ = 1, 5 do step({ btnp = { down = true } }) end -- menusel 1 -> 6
step({ btnp = { a = true } }) -- auto -> ntsc (apply_region() false, save_sram() fails)
step({ btnp = { a = true } }) -- ntsc -> pal (apply_region() true, save_sram() fails)
check(cur_region == "pal", "menusel == 6 switched region to pal")
render()
local toast_after_reg_fail = has_print(function(t) return t:sub(1, 13) == "Save failed: " end)
check(toast_after_reg_fail ~= nil and #toast_after_reg_fail <= 26,
  "menusel == 6 preserves save failure toast when apply_region() returns true")
check(has_print(function(t) return t == "the game starts again" end) == nil,
  "menusel == 6 does not overwrite failure toast with 'the game starts again'")

-- 3. Now let doc_write succeed with nes_sram() == nil on menusel == 6 (pal -> auto -> ntsc):
--    recovery logs ok, region resets game, and toast becomes "the game starts again".
write_ok, write_why = true, nil
sram_val = nil
local before_ok_n = #nsv_writes()
step({ btnp = { a = true } }) -- pal -> auto (ntsc)
nw = nsv_writes()
check(#nw == before_ok_n + 1 and nw[#nw].data == "NES_SRAM_1",
  "recovery retry on menusel == 6 writes cached NES_SRAM_1")
check(has_log("nes save zelda_le.nsv: ok") ~= nil, "recovery logs 'nes save ...: ok'")
render()
check(has_print(function(t) return t == "the game starts again" end) == "the game starts again",
  "menusel == 6 sets 'the game starts again' when save_sram() succeeds")

-- 4. Fail again, then choose 'Back to the list' (menusel == 9); msg is preserved after list_roms().
sram_val = "NES_SRAM_2"
write_ok, write_why = false, "card removed"
for _ = 1, 3 do step({ btnp = { down = true } }) end -- menusel 6 -> 9
step({ btnp = { a = true } })
nw = nsv_writes()
check(nw[#nw].data == "NES_SRAM_2", "Back to the list attempts save")
render()
check(has_print(function(t) return t == "Save failed: card removed" end) == "Save failed: card removed",
  "browse list preserves sram_err in msg after list_roms()")

-- 5. Opening a ROM without SRAM resets pending_sram and sram_err.
rom_sram_size = 0
write_ok = true
sram_val = nil
step({ btnp = { up = true } }) -- select nosram.nes (sorted first)
step({ btnp = { a = true } })
local prev_n = #nsv_writes()
step({ key = { [0x29] = true } })
check(#nsv_writes() == prev_n, "opening ROM without SRAM clears pending_sram")
for _ = 1, 8 do step({ btnp = { down = true } }) end
step({ btnp = { a = true } })
render()
check(has_print(function(t) return t:sub(1, 13) == "Save failed: " end) == nil,
  "opening new ROM clears prior sram_err")

-- 6. Unchanged SRAM skips doc_write (last_sram), and periodic save respects 1800-frame backoff.
rom_sram_size = 8192
write_ok = true
sram_val = "NES_SRAM_3"
step({ btnp = { down = true } }) -- select zelda_legend.nes
step({ btnp = { a = true } })
local base_n = #nsv_writes()
step({ key = { [0x29] = true } }) -- menu open saves NES_SRAM_3
check(#nsv_writes() == base_n + 1 and nsv_writes()[#nsv_writes()].data == "NES_SRAM_3",
  "first save of NES_SRAM_3 writes")
step({ btnp = { b = true } })
step({ key = { [0x29] = true } }) -- reopen menu with same NES_SRAM_3 -> skipped
check(#nsv_writes() == base_n + 1, "unchanged SRAM skips redundant doc_write")
step({ btnp = { b = true } })
for _ = 1, 2000 do step() end -- frames == 2000
sram_val = "NES_SRAM_4"
write_ok, write_why = false, "busy"
step({ key = { [0x29] = true } }) -- forced save fails -> sram_backoff = 3800
check(#nsv_writes() == base_n + 2, "forced save writes despite backoff")
step({ btnp = { b = true } })
for _ = 1, 1600 do step() end -- frames == 3600 < 3800 -> periodic save skipped
check(#nsv_writes() == base_n + 2, "periodic save at 3600 skipped during backoff")
for _ = 1, 3600 do step() end -- frames == 7200 >= 3800 -> periodic save retries
check(#nsv_writes() == base_n + 3 and nsv_writes()[#nsv_writes()].data == "NES_SRAM_4",
  "periodic save at 7200 retries after backoff")

io.write(string.format("nes sram_save: %d checks, %d failed\n", checks, fails))
os.exit(fails == 0 and 0 or 1)

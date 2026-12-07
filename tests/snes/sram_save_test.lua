-- Test of SNES SRAM save error handling and retry (bm/snes/src/main.lua):
--   build/host/luahost tests/snes/sram_save_test.lua [ROOT]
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
  if dir == "snes" then
    return {
      { name = "chrono_trigger.sfc", size = 4096 },
      { name = "nosram.sfc", size = 2048 },
    }
  end
  return {}
end

function doc_read(name, dir)
  if dir == "snes" then return "ROM_" .. name end
  return nil
end

function doc_write(name, data)
  writes[#writes + 1] = { name = name, data = data }
  if name:match("%.srm$") and not write_ok then
    return nil, write_why
  end
  return true
end

function snes_load() return true end
function snes_info() return { dsp = 0, sram = rom_sram_size, mapping = "LoROM", title = "TEST ROM" } end
function snes_sram(v)
  if v ~= nil then return end
  return sram_val
end
function snes_frame() end
function snes_reset() end
function snes_draw() return 224 end
function snes_debug() return { inidisp = 0x0F, us = "ppu 1000 spc 500 cpu 1000", regs = "mode 1 obsel 00 tm 1F ts 00" } end

dofile(ROOT .. "/bm/snes/src/pic.lua")
dofile(ROOT .. "/bm/snes/src/main.lua")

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

_init()

-- Frame 1 arms ok_armed; frame 2 opens the first ROM (chrono_trigger.sfc -> chrono_t.srm).
step()
step({ btnp = { a = true } })

-- 1. First save fails with a long reason; toast is <= 26 chars and log records the failure.
sram_val = "SRAM_DATA_1"
write_ok, write_why = false, "disk full and read only filesystem"
for _ = 1, 3600 do step() end
check(#writes == 1 and writes[1].name == "chrono_t.srm" and writes[1].data == "SRAM_DATA_1",
  "first save writes chrono_t.srm")
check(has_log("snes save chrono_t.srm: disk full and read only filesystem") ~= nil,
  "failure is logged with filename and reason")

-- Open the menu without changing SRAM (snes_sram() returns nil) while doc_write still fails:
-- pending_sram must be retried, and the menu must show a toast <= 26 chars.
sram_val = nil
step({ key = { [0x29] = true } })
check(#writes == 2 and writes[2].name == "chrono_t.srm" and writes[2].data == "SRAM_DATA_1",
  "retry on snes_sram() == nil reuses pending_sram")
render()
local toast_txt = has_print(function(t) return t:sub(1, 13) == "Save failed: " end)
check(toast_txt ~= nil, "menu draws failure toast")
check(toast_txt ~= nil and #toast_txt <= 26, "failure toast fits <= 26 chars (got " .. tostring(toast_txt and #toast_txt) .. ")")

-- 2. Next retry succeeds even with snes_sram() == nil; toast clears and recovery is logged.
write_ok, write_why = true, nil
sram_val = nil
-- Select Reset (menusel == 2) to trigger save_sram() and return to run, then reopen menu.
step({ btnp = { down = true } })
step({ btnp = { a = true } })
check(#writes == 3 and writes[3].name == "chrono_t.srm" and writes[3].data == "SRAM_DATA_1",
  "recovery retry writes cached SRAM_DATA_1")
check(has_log("snes save chrono_t.srm: ok") ~= nil, "recovery logs 'snes save ...: ok'")
step({ key = { [0x29] = true } })
render()
check(has_print(function(t) return t:sub(1, 13) == "Save failed: " end) == nil,
  "toast is cleared after recovery")

-- 3. Fail again, then choose 'Back to the list' (menusel == 9); msg is preserved after list_roms().
sram_val = "SRAM_DATA_2"
write_ok, write_why = false, "io error"
for _ = 1, 8 do step({ btnp = { down = true } }) end
step({ btnp = { a = true } })
check(#writes == 4 and writes[4].data == "SRAM_DATA_2", "Back to the list attempts save")
render()
local list_msg = has_print(function(t) return t == "Save failed: io error" end)
check(list_msg == "Save failed: io error", "browse list preserves sram_err in msg after list_roms()")

-- 4. Opening a ROM without SRAM resets pending_sram and sram_err.
rom_sram_size = 0
write_ok = true
sram_val = nil
step({ btnp = { down = true } })
step({ btnp = { a = true } })
local prev_writes = #writes
step({ key = { [0x29] = true } })
check(#writes == prev_writes, "opening ROM without SRAM clears pending_sram")
for _ = 1, 8 do step({ btnp = { down = true } }) end
step({ btnp = { a = true } })
render()
check(has_print(function(t) return t:sub(1, 13) == "Save failed: " end) == nil,
  "opening new ROM clears prior sram_err")

-- 5. Unchanged SRAM skips doc_write (last_sram), and periodic save respects 1800-frame backoff.
rom_sram_size = 8192
write_ok = true
sram_val = "SRAM_DATA_3"
step({ btnp = { up = true } }) -- select chrono_trigger.sfc
step({ btnp = { a = true } })
local base_writes = #writes
step({ key = { [0x29] = true } }) -- menu open saves SRAM_DATA_3
check(#writes == base_writes + 1 and writes[#writes].data == "SRAM_DATA_3",
  "first save of SRAM_DATA_3 writes")
step({ btnp = { b = true } }) -- close menu
step({ key = { [0x29] = true } }) -- reopen menu with same SRAM_DATA_3 -> skipped
check(#writes == base_writes + 1, "unchanged SRAM skips redundant doc_write")
step({ btnp = { b = true } })
for _ = 1, 2000 do step() end -- frames == 2000
sram_val = "SRAM_DATA_4"
write_ok, write_why = false, "busy"
step({ key = { [0x29] = true } }) -- forced save fails -> sram_backoff = 3800
check(#writes == base_writes + 2, "forced save writes despite backoff")
step({ btnp = { b = true } })
for _ = 1, 1600 do step() end -- frames == 3600 < 3800 -> periodic save skipped
check(#writes == base_writes + 2, "periodic save at 3600 skipped during backoff")
for _ = 1, 3600 do step() end -- frames == 7200 >= 3800 -> periodic save retries
check(#writes == base_writes + 3 and writes[#writes].data == "SRAM_DATA_4",
  "periodic save at 7200 retries after backoff")

io.write(string.format("snes sram_save: %d checks, %d failed\n", checks, fails))
os.exit(fails == 0 and 0 or 1)

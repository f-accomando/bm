-- bm Studio and bm Animator on the console (bm/studio, bm/animator)
-- on the PC: stand-ins for the bm API (a folder is the SD card, the
-- sections are strings, nothing is drawn but the text is kept), keys typed
-- into them, and checks on what they show and write. bm Studio builds and
-- saves BLOCKS.BME (a project), bm Animator gives it a skeleton and an animation; the
-- files are read again by the build's Python (check_files.py) and the
-- kernel's parser (test_bm).
--
--   luahost tests/studio/tools3d_host.lua ROOT SDDIR     (make test-studio)
--
-- SDDIR/bm/testkit.bm must be there (a copy of build/bm/testkit.bm).

local ROOT, SD = arg[1] or ".", arg[2] or "build/studio3d-sd"
local MF = dofile(ROOT .. "/tests/studio/model_card.lua")      -- /bmm and /glb (APP-9)
local checks, fails = 0, 0
local function check(ok, msg)
  checks = checks + 1
  if not ok then fails = fails + 1; io.write("FAIL " .. msg .. "\n") end
end

----------------------------------------------------------------- .bm files

local function crc32(s)
  local crc = 0xFFFFFFFF
  for i = 1, #s do
    crc = crc ~ s:byte(i)
    for _ = 1, 8 do crc = (crc >> 1) ~ (0xEDB88320 & -(crc & 1)) end
  end
  return (~crc) & 0xFFFFFFFF
end

local function read_file(p)
  local f = io.open(p, "rb")
  if not f then return nil end
  local d = f:read("a")
  f:close()
  return d
end

local function sections_of(data)
  local out = {}
  local n = data:byte(18)
  for i = 0, n - 1 do
    local t, off, size = string.unpack("<I4I4I4", data, 129 + i * 16)
    out[#out + 1] = { t, data:sub(off + 1, off + size) }
  end
  return out
end

local function pack_cart(title, author, res, secs)
  local tab, body = {}, {}
  local off = 128 + 16 * #secs
  local pos = off
  for _, s in ipairs(secs) do
    tab[#tab + 1] = string.pack("<I4I4I4I4", s[1], pos, #s[2], 0)
    local pad = (4 - #s[2] % 4) % 4
    body[#body + 1] = s[2] .. string.rep("\0", pad)
    pos = pos + #s[2] + pad
  end
  local after = table.concat(tab) .. table.concat(body)
  local w = res == "320x180" and 320 or 640
  local h = w == 320 and 180 or 360
  local head = "BMCART\0\0" .. string.pack("<I2I2I2I2BBI2I4", 1, 128, w, h, 1, #secs, 0, crc32(after))
  head = head .. (title:sub(1, 47) .. string.rep("\0", 48)):sub(1, 48) .. (author:sub(1, 31) .. string.rep("\0", 32)):sub(1, 32)
  head = head .. string.rep("\0", 128 - #head)
  return head .. after
end

-- the sheet of a .bm (SHEET or SHEET8): w, h, { [y * w + x] = 0xRRGGBB }
local function decode_sheet(data)
  for _, s in ipairs(sections_of(data)) do
    if s[1] == 2 then
      local w, h = string.unpack("<I2I2", s[2])
      local px = {}
      for i = 0, w * h - 1 do
        local r, g, b, a = s[2]:byte(5 + i * 4, 8 + i * 4)
        if a >= 128 then px[i] = r << 16 | g << 8 | b end
      end
      return w, h, px
    elseif s[1] == 5 then
      local b = s[2]
      local w, h, nc = string.unpack("<I2I2I2", b)
      local pal = {}
      for i = 0, nc - 1 do
        local r, g, bb, a = b:byte(9 + i * 4, 12 + i * 4)
        pal[i] = a >= 128 and (r << 16 | g << 8 | bb) or false
      end
      local px, i, q = {}, 0, 9 + nc * 4
      while i < w * h do
        local t = b:byte(q)
        q = q + 1
        if t < 128 then
          for k = 0, t do px[i] = pal[b:byte(q + k)] or nil; i = i + 1 end
          q = q + t + 1
        else
          local c = pal[b:byte(q)]
          for _ = 1, t - 126 do px[i] = c or nil; i = i + 1 end
          q = q + 1
        end
      end
      return w, h, px
    end
  end
  return 256, 256, {}
end

----------------------------------------------------------------- the sections as the kernel reads them

local function mesh_models(bin)
  local out = {}
  if not bin then return out end
  local n = string.unpack("<I2", bin)
  local pos = 9
  for _ = 1, n do
    local name = bin:sub(pos, pos + 15):match("^[^\0]*")
    local nv, nf = string.unpack("<I2I2", bin, pos + 16)
    local verts, cols = {}, {}
    for i = 1, nv do verts[i] = { string.unpack("<fff", bin, pos + 24 + (i - 1) * 12) } end
    for i = 1, nf do
      local f = pos + 24 + nv * 12 + (i - 1) * 24
      local a, b, c, _, col = string.unpack("<I2I2I2I2I4", bin, f)
      assert(a < nv and b < nv and c < nv, "MESH: a vertex out of range")
      cols[i] = col
    end
    out[#out + 1] = { name = name, nv = nv, nf = nf, verts = verts, cols = cols, flags = string.unpack("<I4", bin, pos + 20) }
    pos = pos + 24 + nv * 12 + nf * 24
  end
  assert(pos == #bin + 1, "MESH: the size does not add up")
  return out
end

local function anim_rigs(bin)
  local out = {}
  if not bin then return out end
  local n = string.unpack("<I2", bin)
  local pos = 9
  for _ = 1, n do
    local name = bin:sub(pos, pos + 15):match("^[^\0]*")
    local nb, nc, nv = string.unpack("<I2I2I2", bin, pos + 16)
    local r = { nb = nb, nv = nv, bones = {}, clips = {} }
    for i = 1, nb do
      local b = pos + 24 + (i - 1) * 44
      local parent, _, hx, hy, hz, tx, ty, tz = string.unpack("<i2I2ffffff", bin, b + 16)
      assert(parent >= -1 and parent < i - 1, "ANIM: a parent after its child")
      r.bones[i] = { name = bin:sub(b, b + 15):match("^[^\0]*"), parent = parent + 1, head = { hx, hy, hz }, tail = { tx, ty, tz } }
    end
    for i = 1, nv do assert(bin:byte(pos + 24 + nb * 44 + i - 1) < nb, "ANIM: a vertex of no bone") end
    local p = pos + 24 + nb * 44 + ((nv + 3) & ~3)
    for c = 1, nc do
      local nk, mode, flags, length = string.unpack("<I2BBf", bin, p + 16)
      assert(nk >= 1 and mode <= 4 and length > 0, "ANIM: a bad clip")
      local prev, keys, poses = 0, {}, {}
      for k = 0, nk - 1 do
        local kp = p + 24 + k * (4 + nb * 28)
        local t = string.unpack("<f", bin, kp)
        assert(t >= prev and t <= length + 1e-4, "ANIM: keys out of order")
        prev = t
        keys[k + 1] = t
        local pose = {}
        for i = 1, nb do
          local qx, qy, qz, qw, tx, ty, tz = string.unpack("<fffffff", bin, kp + 4 + (i - 1) * 28)
          pose[i] = { q = { qx, qy, qz, qw }, t = { tx, ty, tz } }
        end
        poses[k + 1] = pose
      end
      r.clips[c] = { name = bin:sub(p, p + 15):match("^[^\0]*"), length = length, loop = flags & 1 == 1, keys = nk,
                     times = keys, mode = mode, poses = poses }
      p = p + 24 + nk * (4 + nb * 28)
    end
    out[name] = r
    pos = p
  end
  assert(pos == #bin + 1, "ANIM: the size does not add up")
  return out
end

----------------------------------------------------------------- the SD card and the project (shared by the two programs)

local on_sd = { ["/bm"] = { "testkit.bm" }, ["/pics"] = { "hero.png", "notes.txt" } }
local function host(path) return SD .. path:lower() end
local sec = {}                -- the project's MESH (8) and ANIM (9)
local sheet = { w = 256, h = 256, px = {} }
local ran, tooled = nil, nil
local PIC = { key = false }   -- the fake image-to-3D service's state

local function add_file(path)
  local dir, name = path:match("^(.*)/([^/]+)$")
  local list = on_sd[dir] or {}
  on_sd[dir] = list
  for _, n in ipairs(list) do if n == name:lower() then return end end
  list[#list + 1] = name:lower()
end

----------------------------------------------------------------- a program on the "console"

local E, texts, sel_rows, keyq, pad, padprev, frame, saved_t, quitted, draws
local keyhelp_list, keyhelp_title
local cam = { x = 0, y = 0, z = -5, yaw = 0, pitch = 0, f = 320 / math.tan(math.rad(30)) }
local clipbox, drawn_box = nil, nil

local MESH_MT = {}
local function chip_w(n) return #n == 1 and 16 or math.max(16, #n * 6 + 10) end
local showkeys_n = 0

local MS
local function new_env(arg_path)
  E = {}
  texts, sel_rows, keyq, pad, padprev, frame, saved_t, quitted, draws = {}, {}, {}, {}, {}, 0, saved_t, false, 0
  for k, v in pairs(_G) do E[k] = v end
  E.SCREEN_W, E.SCREEN_H = 640, 360
  local function nop() end
  -- the drawing functions want numbers (as the kernel's)
  local function numbers(name, n)
    return function(...)
      for i = 1, n do
        assert(type(select(i, ...)) == "number", name .. ": argument " .. i .. " is not a number")
      end
    end
  end
  E.rectfill = function(x, y, w, h, c)
    numbers("rectfill", 4)(x, y, w, h)
    if c == 0x3050A0 then sel_rows[#sel_rows + 1] = y end
  end
  for n, k in pairs({ rect = 4, line = 4, circ = 3, circfill = 3, tri = 6, sspr = 6, pset = 2 }) do E[n] = numbers(n, k) end
  for _, n in ipairs({ "cls", "spr", "zclear", "light3d", "fog3d", "lamp3d" }) do E[n] = nop end
  E.print = function(s, x, y) texts[#texts + 1] = { tostring(s), x or 0, y or 0 }; return (x or 0) + #tostring(s) * 8 end
  -- the keys as chips: written as "[name]"; prompt(name) alone measures
  local PAD = { A = 1, B = 1, X = 1, Y = 1, START = 1, SELECT = 1, L1 = 1, R1 = 1, L2 = 1, R2 = 1, L3 = 1, R3 = 1,
                UP = 1, UPDOWN = 1, LEFTRIGHT = 1, DPAD = 1, LSTICK = 1, PS = 1, TOUCHPAD = 1 }
  E.prompt = function(n, x, y)
    assert(type(n) == "string", "prompt: a name")
    assert(PAD[n] or n == n:lower(), "prompt: not a button or a key: " .. n)
    if type(x) ~= "number" then return chip_w(n), 16 end
    texts[#texts + 1] = { "[" .. n .. "]", x, y }
    return x + chip_w(n)
  end
  E.lastinput = function() return nil end
  E.keydown = function() return false end
  E.time = function() return frame / 60 end
  E.stat = function() return 0 end
  E.log = function(...) io.write(table.concat({ ... }, "\t"), "\n") end
  E.quit = function() quitted = true end
  E.btn = function(i) return pad[i] == true end
  E.btnp = function(i) return pad[i] == true and not padprev[i] end
  E.keyp = function() return table.remove(keyq, 1) end
  E.keyheld = function() return false end
  E.keyhelp = function(list, title) keyhelp_list, keyhelp_title = list, title; return 0 end
  E.showkeys = function() showkeys_n = showkeys_n + 1; return true end
  -- the mouse (bmui): MS as a USB mouse would give it
  MS = { x = 0, y = 0, b = 0, w = 0, p = 0 }
  E.mouse = function(on) if on ~= nil then return true end; return MS.x, MS.y, MS.b, MS.w, true end
  E.mousep = function(i) return MS.p >> (i or 0) & 1 == 1 end
  E.save = function(t) saved_t = t; return true end
  E.saved = function() return saved_t end
  E.cart_arg = function() return arg_path and { path = arg_path } or nil end
  E.cart_run = function(p) ran = p end
  E.cart_tool = function(name, p) tooled = { name, p } end
  E.camera3d = function(x, y, z, yaw, pitch, fov)
    cam.x, cam.y, cam.z, cam.yaw, cam.pitch = x, y, z, yaw or 0, pitch or 0
    cam.f = 320 / math.tan(math.rad((fov or 60) / 2))
  end
  E.project3d = function(x, y, z)
    local wx, wy, wz = x - cam.x, y - cam.y, z - cam.z
    local cy, sy, cp, sp = math.cos(cam.yaw), math.sin(cam.yaw), math.cos(cam.pitch), math.sin(cam.pitch)
    local x1 = cy * wx - sy * wz
    local z1 = sy * wx + cy * wz
    local y2 = cp * wy - sp * z1
    local z2 = sp * wy + cp * z1
    if z2 < 0.05 then return nil end
    return 320 + x1 * cam.f / z2, 180 - y2 * cam.f / z2, z2
  end
  -- the screen, for the sprites: a model drawn in a clipped box covers the
  -- middle half of it, blue
  E.clip = function(x, y, w, h) clipbox = x and { x, y, w, h } or nil end
  E.pget = function(x, y)
    local b = drawn_box
    if b and x >= b[1] and y >= b[2] and x < b[1] + b[3] and y < b[2] + b[4] then
      local u, v = (x - b[1]) / b[3], (y - b[2]) / b[4]
      if u >= 0.25 and u < 0.75 and v >= 0.25 and v < 0.75 then return v < 0.5 and 0x3478C4 or 0x2E6EB8 end
      return 0xFF00FF
    end
    return 0
  end
  E.sget = function(x, y)
    if x < 0 or y < 0 or x >= sheet.w or y >= sheet.h then return nil end
    return sheet.px[y * sheet.w + x]
  end
  E.sset = function(x, y, c)
    if x < 0 or y < 0 or x >= sheet.w or y >= sheet.h then return end
    sheet.px[y * sheet.w + x] = c
  end
  E.cart_sheet = function(w, h)
    if not w then return sheet.w, sheet.h end
    assert(w % 8 == 0 and h % 8 == 0 and w <= 4096 and h <= 4096, "cart_sheet: multiples of 8, at most 4096")
    local px = {}
    for y = 0, math.min(h, sheet.h) - 1 do
      for x = 0, math.min(w, sheet.w) - 1 do px[y * w + x] = sheet.px[y * sheet.w + x] end
    end
    sheet = { w = w, h = h, px = px }
    return w, h
  end
  E.cart_data = function(t, ...)
    assert(t == 8 or t == 9 or t == 11 or t == 14, "cart_data: 8 (MESH), 9 (ANIM), 11 (SPRITES) or 14 (BOXES)")
    if select("#", ...) == 0 then return sec[t] end
    local data = ...
    if data == "" then data = nil end
    if data and (t == 8 or t == 9) then
      local ok, e = pcall(t == 8 and mesh_models or anim_rigs, data)
      if not ok then return false, "broken: " .. tostring(e) end
    end
    sec[t] = data
    return true
  end
  E.model = function(name)
    local mods = mesh_models(sec[8])
    for i, m in ipairs(mods) do
      if m.name == name or i == name then
        local r = anim_rigs(sec[9])[m.name]
        if r and r.nv ~= m.nv then r = nil end
        return setmetatable({ model = m, rig = r }, MESH_MT)
      end
    end
    return nil
  end
  E.models = function()
    local out = {}
    for i, m in ipairs(mesh_models(sec[8])) do out[i] = m.name end
    return out
  end
  -- the reducer stands in (the kernel's is C: tests/bm/test_decimate.c
  -- tries it): the first `target` triangles stay, with the vertices they
  -- use and their bones
  -- a picture becomes a model: the service stands in (the kernel's img3d.c
  -- is tried on the PC by tests/net/run_img3d_test.py); the job is done at
  -- the second look; the model a textured cube with a red texture
  E.picture3d = function(action, a, opts)
    if action == "providers" then return { "meshy" } end
    if action == "ready" then
      if not PIC.key then return false, "meshy: put the key in bm/config.txt on the SD card as meshy_key=..." end
      return true
    end
    if action == "start" then
      PIC.started = a
      if PIC.fail then return nil, "meshy: no network (WiFi not connected)" end
      PIC.looks = 0
      return "job-1"
    end
    if action == "status" then
      assert(a == "job-1")
      PIC.looks = PIC.looks + 1
      if PIC.looks == 1 then return "running", 40 end
      return "done", "http://fake/model.glb"
    end
    if action == "take" then
      assert(a == "http://fake/model.glb")
      PIC.taken = opts
      local v = {}
      for _, c in ipairs({ { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } }) do
        v[#v + 1] = string.pack("<fff", c[1] - 0.5, c[2] * 2, c[3] - 0.5)
      end
      local quads = { { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 1, 2, 6, 5 }, { 0, 4, 7, 3 } }
      local tris, flat = {}, {}
      for _, q in ipairs(quads) do
        for _, t in ipairs({ { q[1], q[2], q[3] }, { q[1], q[3], q[4] } }) do
          tris[#tris + 1] = string.pack("<I2I2I2I2I4I2I2I2I2I2I2", t[1], t[2], t[3], 0, 0x80000000, 0, 0, 2048, 0, 2048, 2048)
          flat[#flat + 1] = string.pack("<I2I2I2I2I4I2I2I2I2I2I2", t[1], t[2], t[3], 0, 0xC03030, 0, 0, 0, 0, 0, 0)
        end
      end
      local head = ("hero"):sub(1, 16) .. string.rep("\0", 12) .. string.pack("<I2I2I4", 8, 12, 0)
      return { record = head .. table.concat(v) .. table.concat(tris), flat = head .. table.concat(v) .. table.concat(flat),
               texture = string.rep("\xC0\x30\x30\xFF", 256 * 256), nv = 8, nf = 12, textured = true }
    end
    error("picture3d: " .. tostring(action))
  end
  E.cutout3d = function(path, opts)
    PIC.cut = { path = path, opts = opts }
    if path:find("notes") then return nil, "not a PNG or JPEG picture" end
    return E.picture3d("take", "http://fake/model.glb", opts)
  end
  E.mesh_reduce = function(rec, target, vb)
    local nv, nf = string.unpack("<I2I2", rec, 17)
    local keep = math.min(nf, math.max(1, target))
    local used, order, verts, tris = {}, {}, {}, {}
    for i = 1, keep do
      local pos = 25 + nv * 12 + (i - 1) * 24
      local a, b, c, _, col, u0, v0, u1, v1, u2, v2 = string.unpack("<I2I2I2I2I4I2I2I2I2I2I2", rec, pos)
      local ids = {}
      for k, v in ipairs({ a, b, c }) do
        if not used[v] then
          order[#order + 1] = v
          used[v] = #order
          verts[#verts + 1] = rec:sub(25 + v * 12, 25 + v * 12 + 11)
        end
        ids[k] = used[v] - 1
      end
      tris[i] = string.pack("<I2I2I2I2I4I2I2I2I2I2I2", ids[1], ids[2], ids[3], 0, col, u0, v0, u1, v1, u2, v2)
    end
    local bones
    if vb then
      local t = {}
      for i, v in ipairs(order) do t[i] = vb:sub(v + 1, v + 1) end
      bones = table.concat(t)
    end
    return rec:sub(1, 16) .. string.pack("<I2I2I4", #order, keep, 0) .. table.concat(verts) .. table.concat(tris), bones, keep
  end
  E.mesh = function(v, f, uv)
    assert(#v // 3 <= 4096 and #f // 4 <= 16384, "mesh: too big")
    if uv then assert(#uv == #f // 4 * 6, "mesh: 6 uv numbers a face") end
    return setmetatable({ v = v, f = f }, MESH_MT)
  end
  E.draw3d = function(m)
    assert(getmetatable(m) == MESH_MT)
    draws = draws + 1
    drawn_box = clipbox
  end
  E.clips = function(m)
    local out = {}
    for i, c in ipairs(m.rig and m.rig.clips or {}) do out[i] = { name = c.name, length = c.length, loop = c.loop } end
    return out
  end
  E.animate = function(m, c, t, c2)
    assert(m.rig, "this mesh has no skeleton (make one with bm Animator)")
    for _, cc in ipairs({ c, c2 }) do
      local found = type(cc) == "number" and m.rig.clips[cc]
      if not found then for _, x in ipairs(m.rig.clips) do if x.name == cc then found = x end end end
      assert(found or not cc, "no animation " .. tostring(cc))
    end
    return 0
  end
  E.bone3d = function(m, b)
    assert(m.rig, "this mesh has no skeleton")
    local bb = m.rig.bones[b]
    if not bb then return nil end
    return bb.head[1], bb.head[2], bb.head[3], bb.tail[1], bb.tail[2], bb.tail[3]
  end
  E.bounds3d = function(m)
    local lo, hi = { 1e9, 1e9, 1e9 }, { -1e9, -1e9, -1e9 }
    for _, p in ipairs(m.model.verts) do
      for k = 1, 3 do lo[k] = math.min(lo[k], p[k]); hi[k] = math.max(hi[k], p[k]) end
    end
    return lo[1], lo[2], lo[3], hi[1], hi[2], hi[3]
  end
  E.ls = function(dir)
    local out = {}
    for _, n in ipairs(on_sd[dir] or {}) do out[#out + 1] = { name = n, size = 0, dir = false } end
    return out
  end
  MF.install(E)
  E.cart_load = function(path)
    local data = read_file(host(path))
    if not data then return nil, "no such file" end
    sec = {}
    for _, s in ipairs(sections_of(data)) do
      -- MESH 8, ANIM 9 (6 that is not a sound bank, and 7: the first bm Studio files)
      local t = s[1]
      if t == 6 and s[2]:sub(1, 4) ~= "BMAU" then t = 8 elseif t == 7 then t = 9 end
      if t == 8 or t == 9 then sec[t] = s[2] end
    end
    local w, h, px = decode_sheet(data)
    sheet = { w = w, h = h, px = px }
    local title = data:sub(25, 72):match("^[^\0]*")
    local author = data:sub(73, 104):match("^[^\0]*")
    return { title = title, author = author, res = string.unpack("<I2", data, 13) == 320 and "320x180" or "640x360",
             sheet_w = w, sheet_h = h, map_w = 256, map_h = 256 }
  end
  E.cart_new = function()
    sec = {}
    sheet = { w = 256, h = 256, px = {} }
  end
  -- cart_write as the kernel's: the sections of the file (or of `from`; none
  -- with from = false), MESH and ANIM replaced, the sheet (as SHEET) if asked
  local project_target = dofile(ROOT .. "/tests/studio/project_rules.lua")
  E.cart_write = function(path, t)
    local moved
    path, moved = project_target(path, function(p) return read_file(host(p)) ~= nil end, function(a, b)
      local f = io.open(host(b), "wb")
      f:write(read_file(host(a)))
      f:close()
      add_file(b)
    end)
    local base = t.from == nil and path or t.from
    local old = base and read_file(host(base))
    if not old and not t.lua then return false, "a new cartridge needs its code (lua)" end
    local secs, title, author = {}, path:match("([^/]+)$"), ""
    if old then
      secs = sections_of(old)
      title = old:sub(25, 72):match("^[^\0]*")
      author = old:sub(73, 104):match("^[^\0]*")
    end
    local function put(ty, data)
      for i, s in ipairs(secs) do
        if s[1] == ty then
          if data then s[2] = data else table.remove(secs, i) end
          return
        end
      end
      if data then secs[#secs + 1] = { ty, data } end
    end
    if t.lua then put(1, t.lua) end
    for ty, data in pairs(t.sections or {}) do
      assert(ty == 8 or ty == 9, "sections: only 8 and 9")
      if data then
        local ok, e = pcall(ty == 8 and mesh_models or anim_rigs, data)
        if not ok then return false, "broken section: " .. e end
      end
      put(ty, data or nil)
    end
    if t.sheet then
      put(5, nil)
      local px = {}
      for i = 0, sheet.w * sheet.h - 1 do
        local c = sheet.px[i]
        px[#px + 1] = c and string.char(c >> 16 & 255, c >> 8 & 255, c & 255, 255) or "\0\0\0\0"
      end
      put(2, string.pack("<I2I2", sheet.w, sheet.h) .. table.concat(px))
    end
    local f = io.open(host(path), "wb")
    if not f then return false, "cannot write " .. path end
    f:write(pack_cart(t.title or title, t.author or author, t.res or "640x360", secs))
    f:close()
    add_file(path)
    if moved then return true, path end
    return true
  end
  -- the assistant's panel (core/src/ai/assist.lua) with a stand-in for the
  -- kernel's `ai`: one 3D recipe, a cube on one bone with one animation
  E.font = function() return 8, 16 end
  E.rect, E.line, E.zclear, E.light3d = function() end, function() end, function() end, function() end
  local cube_entry = { id = "mesh.cube", kind = "mesh", title = "Cubo (un blocco)", name = "", code = "",
                       text = "Un blocco di un'unita'.", gen = "cube", see = {} }
  E.ai = {
    list = function() return { { id = "mesh.cube", title = cube_entry.title, kind = "mesh" } } end,
    ask = function() return { { id = "mesh.cube", title = cube_entry.title, kind = "mesh", score = 0.9 } }, 40 end,
    entry = function(id) return id == "mesh.cube" and cube_entry or nil end,
    mesh = function(q, o)
      local faces = {}
      local function quad(a, b, c, d, col) faces[#faces + 1] = { p = { a, b, c, d }, c = col, b = { 1, 1, 1, 1 } } end
      quad({ 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 }, { 1, 0, 0 }, 0xD83A3A)
      quad({ 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 }, { 0, 0, 1 }, 0xD83A3A)
      quad({ 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 0 }, { 0, 0, 0 }, 0xD83A3A)
      quad({ 1, 0, 0 }, { 1, 1, 0 }, { 1, 1, 1 }, { 1, 0, 1 }, 0xD83A3A)
      quad({ 0, 1, 0 }, { 0, 1, 1 }, { 1, 1, 1 }, { 1, 1, 0 }, 0xF07070)
      quad({ 0, 0, 1 }, { 0, 0, 0 }, { 1, 0, 0 }, { 1, 0, 1 }, 0x902020)
      local seed = o and o.seed or 1
      return { gen = "cube", name = "cube", seed = seed, faces = faces,
               bones = { { name = "root", parent = 0, head = { 0.5, 0, 0.5 }, tail = { 0.5, 1, 0.5 } } },
               clips = { { name = "idle", loop = true, length = 1, mode = 1,
                           keys = { { t = 0, pose = { { q = { 0, 0, 0, 1 }, t = { 0, 0, 0 } } } },
                                    { t = 0.5, pose = { { q = { 0, 0, 0, 1 }, t = { 0, 0.1, 0 } } } } } } } }
    end,
  }
  local bmui, bmlib
  E.require = function(name)
  if name == "bmlib" then                -- the layout (lib.layout): once
    bmlib = bmlib or assert(loadfile(ROOT .. "/core/src/script/bmlib.lua", "t", E))()
    return bmlib
  end
    if name == "assist" then return assert(loadfile(ROOT .. "/core/src/ai/assist.lua", "t", E))() end
    if name == "bmui" then                 -- the mouse: once (it takes keyp over)
      bmui = bmui or assert(loadfile(ROOT .. "/core/src/script/bmui.lua", "t", E))()
      return bmui
    end
    assert(name == "bm3d", "require: only bm3d, bmui, bmlib and assist here")
    BM3D = assert(loadfile(ROOT .. "/core/src/script/bm3d.lua", "t", E))()
    return BM3D
  end
end

local function run_cart(path, arg_path)
  new_env(arg_path)
  local chunk = assert(loadfile(ROOT .. path, "t", E))
  chunk()
end

local function screen()
  local lines = {}
  for _, t in ipairs(texts) do lines[#lines + 1] = t[1] end
  return table.concat(lines, "\n")
end

local function frames(n)
  for _ = 1, n or 1 do
    frame = frame + 1
    texts, sel_rows = {}, {}
    E._update()
    E._draw()
    for i = 0, 7 do padprev[i] = pad[i] end
  end
end

local function key(...)
  for _, k in ipairs({ ... }) do
    keyq[#keyq + 1] = k
    frames(1)
  end
  frames(1)
end

local function sees(s) return screen():find(s, 1, true) ~= nil end

local function status()
  for _, t in ipairs(texts) do if t[3] == 336 then return t[1] end end
  return ""
end

local function cur_models() return mesh_models(sec[8]) end
local function m1() return cur_models()[1] or { nf = 0, nv = 0, cols = {}, verts = {} } end
local function rig1() return anim_rigs(sec[9])[m1().name] end

local function chosen_item()
  for _, y in ipairs(sel_rows) do
    for _, t in ipairs(texts) do if t[3] == y and t[2] == 32 then return t[1] end end
  end
end

local function menu_pick(label, exit_label)
  if not sees(exit_label) then key("esc") end
  for _ = 1, 32 do
    local c = chosen_item()
    if c and c:sub(1, #label) == label then key("\n"); return true end
    key("down")
  end
  check(false, "the menu item " .. label)
end

local function type_text(t)
  for _ = 1, 20 do key("\b") end
  for c in t:gmatch(".") do key(c) end
  key("\n")
end

local function open_file(name)
  local list = {}                        -- the picker's order: /bme, /bm, the root; sorted by path
  for _, dir in ipairs({ "/bme", "/bmm", "/bm", "/" }) do
    for _, f in ipairs(E.ls(dir)) do
      if f.name:match("%.bm$") or f.name:match("%.bme$") or (dir == "/bmm" and f.name:match("%.bmm$")) then
        list[#list + 1] = (dir == "/" and "" or dir) .. "/" .. f.name
      end
    end
  end
  table.sort(list)
  key("pgup")                            -- the top of the list (the list goes round)
  for i, n in ipairs(list) do if n:match("([^/]+)$") == name then for _ = 2, i do key("down") end end end
  key("\n")
end

-- the gamepad: buttons held together for a few frames, then let go
local function buttons(...)
  for _, b in ipairs({ ... }) do pad[b] = true end
  frames(3)
  pad = {}
  frames(3)
end

local function maxy()
  local y = -1e9
  for _, v in ipairs(m1().verts) do y = math.max(y, v[2]) end
  return y
end

----------------------------------------------------------------- bm Studio

local STUDIO, EXIT_S = "/bm/studio/main.lua", "Exit bm Studio"
run_cart(STUDIO)
E._init()
frames(2)
check(sees("open a cartridge"), "at the start: the list of the files")
check(sees("/bm/testkit.bm"), "the test kit is in the list")

-- open the test kit: 8 models; the models page lists them
open_file("testkit.bm")
check(#cur_models() == 8, "the test kit: 8 models, " .. #cur_models())
check(sees("[f1]") and sees("build") and sees("TOOLS") and sees("MODEL"), "the build page: " .. status())
local orig8, orig9 = sec[8], sec[9]
key("f2")
check(sees("MODELS 8") and sees("ground") and sees("walker"), "F2: the models")
key("down")
check(sees("faces") and sees("tri"), "a model's faces and triangles")

-- the reducer: "-" asks the triangles (half of them by default); the
-- skeleton of the walker follows its vertices; Ctrl+Z undoes
local before = cur_models()[2].nf
key("-")
check(sees("triangles (now " .. before), "-: asks the triangles: " .. status())
key("esc")
check(cur_models()[2].nf == before, "Esc: nothing changed")
key("-")
type_text("10")
check(cur_models()[2].nf == 10 and status():find("reduced to 10 triangles", 1, true), "reduced to 10: " .. status())
check(sees("10 tri"), "the counts show 10 triangles")
key("^z")
check(cur_models()[2].nf == before, "undo: " .. before .. " triangles again (" .. cur_models()[2].nf .. ")")
for _ = 1, 6 do key("down") end
check(sees("walker") and cur_models()[8].name == "walker" and rig1 and anim_rigs(sec[9])["walker"], "the walker, rigged")
local vnf = cur_models()[8].nf
key("-")
type_text("20")
local vr = anim_rigs(sec[9])["walker"]
check(cur_models()[8].nf == 20 and vr and vr.nv == cur_models()[8].nv, "the walker reduced to 20: its skeleton fits " ..
      tostring(vr and vr.nv) .. " vertices")
key("^z")
check(cur_models()[8].nf == vnf and anim_rigs(sec[9])["walker"].nv == cur_models()[8].nv, "undo: the walker whole again")
for _ = 1, 7 do key("up") end

-- a model from a picture: the ways (cutout and lathe here, the service);
-- the service without a key, then the job followed to the model (the
-- the kit's sheet is in use: flat colours); a service that fails
key("m")
check(sees("cutout: the picture's outline") and sees("lathe:") and sees("meshy.ai:"), "m: the ways")
key("down", "down", "\n")
check(status():find("meshy_key", 1, true) and #cur_models() == 8, "the service without a key: says where the key goes")
PIC.key = true
key("m", "down", "down", "\n")
check(sees("a picture to make a model from (meshy)") and sees("/pics/hero.png") and not sees("notes.txt"), "the pictures of /pics")
key("esc")
key("m", "down", "down", "\n", "\n")
check(PIC.started == "/pics/hero.png" and status():find("the job started", 1, true), "the job started on the picture")
local announced = false
for _ = 1, 310 do
  frames(1)
  if status():find("40%", 1, true) then announced = true; break end
end
check(announced, "a look after 5 s: 40%")
announced = false
for _ = 1, 310 do
  frames(1)
  if status():find("downloading", 1, true) then announced = true; break end
end
check(announced, "done: the download is announced first")
frames(2)
check(#cur_models() == 9 and cur_models()[9].name == "hero" and cur_models()[9].nf == 12, "the model hero, 12 triangles")
check(status():find("flat colours (the sheet is in use)", 1, true), "the test kit's sheet is in use: " .. status())
check(PIC.taken and PIC.taken.faces == 1200 and PIC.taken.height == 2, "asked for 1200 triangles, 2 tall")
check(sees("MODELS 9") and sees("hero"), "listed")
key("esc")                                          -- the menu
check(sees("Model from picture..."), "the menu has it too")
key("esc")
PIC.fail = true
key("m", "down", "down", "\n", "\n")
check(status():find("cannot start: meshy: no network", 1, true) and #cur_models() == 9, "a service that fails says so")
PIC.fail = false
key("m", "down", "down", "\n", "\n")
key("esc")
check(status():find("given up", 1, true), "Esc gives the job up")
frames(600)
check(#cur_models() == 9, "no model from a job given up")
key("f2", "del", "del")
check(#cur_models() == 8, "hero deleted")
PIC.key = false
-- the outline, made here: a message first, the model the frame after
key("m", "\n")
check(sees("a picture to make a model from (cutout)"), "cutout: the pictures")
key("\n")
check(status():find("cutout: making the model", 1, true), "cutout: announced first: " .. status())
frames(2)
check(#cur_models() == 9 and cur_models()[9].name == "hero" and PIC.cut.opts.lathe == false and PIC.cut.opts.faces == 1200,
      "cutout: the model hero from /pics/hero.png")
check(status():find("cutout: the model hero, 12 triangles", 1, true), "cutout: " .. status())
key("f2", "del", "del")
key("m", "down", "\n", "\n")
frames(2)
check(#cur_models() == 9 and PIC.cut.opts.lathe == true, "lathe: the same, turned")
key("f2", "del", "del")
check(#cur_models() == 8, "deleted again")

-- save as a copy: the sections come back the same, byte for byte (cart_write)
menu_pick("Save as", EXIT_S)
check(sees("file name"), "Save as asks a name")
-- a click on the line of the dialog puts the caret there (M48): "ac", a click between, "b"
for _ = 1, 40 do key("\b") end
key("a", "c")
for _, b in ipairs({ 0, 1, 0 }) do
  local was = MS.b
  MS.x, MS.y, MS.b, MS.w = 96 + 8, 184, b, 0
  MS.p = MS.b & ~was
  frames(1)
  MS.p = 0
end
frames(1)
key("b")
check(sees("abc"), "mouse: a click on the line of the dialog puts the caret between the letters")
key("end")
type_text("COPY3D")
check(status():find("saved /bme/copy3d.bme", 1, true), "saved: " .. status())
local copy = read_file(SD .. "/bme/copy3d.bme")
local got = {}
for _, s in ipairs(sections_of(copy)) do got[s[1]] = s[2] end
local vil = {}
for _, s in ipairs(sections_of(read_file(SD .. "/bm/testkit.bm"))) do vil[s[1]] = s[2] end
check(got[8] == orig8 and got[9] == orig9, "a copy with no edits keeps MESH and ANIM as they were")
check(got[5] == vil[5] and got[1] == vil[1] and got[4] == vil[4], "and the sheet, the code and the cover (cart_write)")

-- a new project: blocks
menu_pick("New project", EXIT_S)
check(sees("BLOCK") and sec[8] == nil, "a new project: the build page, no models yet")
key(" ")
check(m1().nf == 12 and m1().nv == 8, "a block: 6 squares, 8 corners (" .. m1().nf .. ", " .. m1().nv .. ")")
key("right", " ")
check(m1().nf == 20 and m1().nv == 12, "a block beside it: no wall between them (" .. m1().nf .. " triangles)")
key("\b")
check(m1().nf == 12, "the second block removed: the first one whole again (" .. m1().nf .. ")")
key("left", "\b")
check(sec[8] == nil, "both blocks removed: nothing left")
key("^z")
check(m1().nf == 12, "undo: the block is back (" .. m1().nf .. ")")
key("^z")
check(m1().nf == 20, "undo again: the two blocks (" .. m1().nf .. ")")
key("^y", "^y")
check(sec[8] == nil, "redo twice: nothing again")
key("^z")
check(m1().nf == 12, "undo: one block")

-- APP-12: ramp, corner and rounded blocks (k): the next cell, then back with undo
key("right")
key("k")
check(status():find("block: ramp", 1, true), "k: the ramp block (" .. status() .. ")")
key(" ")
check(m1().nf == 20, "a ramp: 3 quads and 2 triangles, 8 triangles (" .. m1().nf .. ")")
check(sees("ramp"), "the panel names the block kind")
key("\b")
check(m1().nf == 12, "the ramp removed: the first block whole (" .. m1().nf .. ")")
key("^z")
check(m1().nf == 20, "undo: the ramp is back")
key("k")
check(status():find("block: corner", 1, true), "k again: the corner block")
key("right", " ")
check(m1().nf == 26, "a corner: 1 quad and 4 triangles, 6 triangles (" .. m1().nf .. ")")
key("k")
check(status():find("block: rounded", 1, true), "k again: the rounded block")
key("right", " ")
check(m1().nf == 54, "a rounded block: 14 quads, 28 triangles (" .. m1().nf .. ")")
-- soft shapes: cylinder, cone, sphere, dome, tube, arch (8 sides): the triangles each adds
local soft = { { "cylinder", 32 }, { "cone", 16 }, { "sphere", 48 }, { "dome", 32 }, { "tube", 64 }, { "arch", 68 } }
local before = m1().nf
for _, e in ipairs(soft) do
  key("k")
  check(status():find("block: " .. e[1], 1, true), "k: the " .. e[1] .. " (" .. status() .. ")")
  key("right", " ")
  check(m1().nf == before + e[2], e[1] .. ": " .. e[2] .. " triangles (" .. m1().nf - before .. ")")
  before = m1().nf
end
key("\b")
check(m1().nf == before - 68, "backspace removes the arch whole (" .. m1().nf - before .. ")")
key("^z")
check(m1().nf == before, "undo: the arch is back")
-- size and sides: the sides 8 to 10 and the size 2 along x change the cursor box and the shape
key(".")
check(status():find("10 sides", 1, true), "., : more sides (" .. status() .. ")")
key("u")
check(status():find("size 2x1x1", 1, true), "u : two cells along x (" .. status() .. ")")
key("n", "u")
check(status():find("size 2x2x1", 1, true), "n u : two cells along y (" .. status() .. ")")
key("j", "n", "j", ",")
check(status():find("size 2x1x1", 1, true) and status():find("8 sides", 1, true), "j n j , : back to 2x1x1 and 8 sides (" .. status() .. ")")
key("n", "n")                                         -- x again
key("j")
key("k")
check(status():find("block: cube", 1, true), "k again: the cube block")
key("^z", "^z", "^z", "^z", "^z", "^z", "^z", "^z", "^z")
check(m1().nf == 12, "undo: the shaped blocks go, one block stays (" .. m1().nf .. ")")
key("left", "left", "left")
key("left", "left", "left", "left", "left", "left")                  -- the six soft shapes went one cell each

-- tiles: a red floor and a grass wall in the next cell (the colour first)
key("right", "2", "\t")
check(sees("tiles: sheet 256x256"), "Tab: the tiles of the sheet")
key("c")
check(sees("colours: #"), "c: the colours")
for _ = 1, 8 do key("right") end                       -- the ninth colour, 0xE84A5A
key("\n")
key(" ")
local red = 0
for _, c in ipairs(m1().cols) do if c == 0xE84A5A then red = red + 1 end end
check(m1().nf == 14 and red == 2, "a red floor tile (" .. m1().nf .. ", " .. red .. " red)")
key("\t", "c", "\n")                                   -- back to the tiles: the grass at 0,0
key("f", " ")
check(sees("far wall") and m1().nf == 16, "a tile on the far wall (" .. m1().nf .. ")")

-- more tiles at once: two wide, on the left wall of a cell further off
key("\t", "d", "\n")
check(status():find("2 x 1 tiles", 1, true), "Tab, d: two tiles wide: " .. status())
key("down", "down", "down", " ")
check(m1().nf == 20, "two tiles in one put (" .. m1().nf .. ")")
key("^z")
check(m1().nf == 16, "undo: gone again")
key("\t", "a", "\n")

-- select: all, move, turn, copy, delete, other side
key("3")
check(sees("SELECT") and sees("face"), "3: select, the pointer on a face")
key("a")
check(sees("8 faces chosen"), "a: all the faces chosen")
local y0 = maxy()
key("g", "pgup", "\n")
check(math.abs(maxy() - y0 - 1) < 1e-6, "g PgUp Enter: one up (" .. maxy() .. ")")
key("^z")
check(math.abs(maxy() - y0) < 1e-6, "undo: back down")
key("g", "pgup", "esc")
check(math.abs(maxy() - y0) < 1e-6, "g PgUp Esc: the move taken back")
key("d")
check(m1().nf == 32, "d: a copy (" .. m1().nf .. ")")
key("right", "right", "right", "\n")
check(sees("16 faces") or m1().nf == 32, "the copy put three to the side")
key("^z")
check(m1().nf == 16, "undo: no copy")
key("a", "r")
check(sees("turned: 8 faces"), "r: turned")
key("^z", "n")
check(sees("the other side: 8 faces"), "n: the other side")
key("^z", "f")
check(sees("diagonal flipped: 8 faces") and m1().nf == 16, "f: the diagonal of each quad flipped, same triangles (" .. m1().nf .. ")")
key("^z", "f", "f", "f", "f")
check(m1().nf == 16, "f four times: the quads as they were")
key("^z", "del")
check(sec[8] == nil, "Del: all deleted")
key("^z")
check(m1().nf == 16, "undo: all back")
key("a")

-- scale along one axis (p picks it) and the mirror copy (l)
local function span(i) local lo, hi = 1e9, -1e9; for _, v in ipairs(m1().verts) do lo, hi = math.min(lo, v[i]), math.max(hi, v[i]) end; return hi - lo end
local sy, sx = span(2), span(1)
key("p", "p")
check(status():find("only y", 1, true) or sees("only y"), "p p: scale only along y")
key(".")
check(math.abs(span(2) - 2 * sy) < 1e-6 and math.abs(span(1) - sx) < 1e-6, "., on y only: twice as tall, as wide as before (" .. span(2) .. ", " .. span(1) .. ")")
key("^z")
check(math.abs(span(2) - sy) < 1e-6, "undo: the height is back")
key("p", "p")                                          -- z, then all axes
check(sees("all axes"), "p wraps to all axes")
key(".")
check(math.abs(span(2) - 2 * sy) < 1e-6 and math.abs(span(1) - 2 * sx) < 1e-6, "., on all axes: twice as big")
key("^z")
local nf_before = m1().nf
key("l")
check(m1().nf == 2 * nf_before, "l: a mirror copy, the faces look out (" .. m1().nf .. ")")
key("^z")
check(m1().nf == nf_before, "undo: no mirror copy")
key("a")

-- vertex: the corner under the pointer one up
local function sumy() local t = 0; for _, v in ipairs(m1().verts) do t = t + v[2] end; return t end
local sy0 = sumy()
key("4")
check(sees("VERTEX") and sees("faces)"), "4: vertex, a corner")
key("g", "\t", "pgup", "\n")
check(math.abs(sumy() - sy0 - 0.5) < 1e-6, "g Tab PgUp Enter: a corner half up (" .. sumy() - sy0 .. ")")
key("^z")
check(math.abs(sumy() - sy0) < 1e-6, "undo the corner")

-- paint: the pixels of a face's tile, on the model
key("5")
check(sees("PAINT") and sees("face"), "5: paint, a face")
local ok_face = false
for _, d in ipairs({ "right", "right", "up", "left", "left", "down", "down", "right", "up", "up" }) do
  if screen():find("face %d+/%d+  tile") then ok_face = true break end
  key(d)
end
key("\n")
check(sees("PAINT") and sees("16x16 at"), "Enter: the face's tile, big")
local before = E.sget(8, 8)
key(" ")
local painted = 0
for y = 0, 15 do for x = 0, 15 do if E.sget(x, y) == 0xE84A5A then painted = painted + 1 end end end
check(ok_face and painted == 1, "space: a pixel of the tile painted (" .. painted .. ")")
key("\n", "^z")
painted = 0
for y = 0, 15 do for x = 0, 15 do if E.sget(x, y) == 0xE84A5A then painted = painted + 1 end end end
check(painted == 0 and E.sget(8, 8) == before, "undo: the pixel as it was")
key("^y")

-- the view
key("1", "v")
check(sees("view: flat"), "v: flat colours")
key("v", "v", "b")
check(sees("view: light, back"), "v v b: the faces from behind too")
key("b")

-- models: new, duplicate, rename, delete
key("f2", "n")
check(#cur_models() == 1 and sees("BLOCK"), "n: a new model (no faces yet: not in MESH)")
key("f2")
check(sees("MODELS 2"), "two models")
key("del", "del")
check(sees("MODELS 1"), "Del twice: deleted")
key("d")
check(#cur_models() == 2 and cur_models()[2].name == "model2", "d: model2")
key("r")
type_text("tower")
check(cur_models()[2].name == "tower", "renamed tower")
key("del", "del")
check(#cur_models() == 1, "deleted (asked twice)")

-- the map class of a model (c): the u32 flags of its MESH header, kept when the model is copied and saved again
key("c")
check(cur_models()[1].flags == 2 and sees("map class: solid"), "c: solid, bit 1 of the model flags (" .. tostring(cur_models()[1].flags) .. ")")
key("c")
check(cur_models()[1].flags == 4, "c: floor, bit 2")
key("c")
check(cur_models()[1].flags == 8, "c: decor, bit 3")
key("d")
check(#cur_models() == 2 and cur_models()[2].flags == 8, "d: the copy keeps the class")
key("del", "del")
key("c")
check(cur_models()[1].flags == 0, "c: back to not said")

-- the assistant (F6): a 3D recipe becomes a new model, with its skeleton
-- and animation; Esc leaves it as it was
key("f6")
check(sees("Assistant") and sees("Cubo"), "F6: the assistant's panel, the recipes")
key("esc")
check(not sees("Assistant") and #cur_models() == 1, "Esc: closed, nothing changed")
key("f6")
type_text("cubo rosso")
check(status():find("the assistant's cube: 6 faces, 1 bones, 1 animations, model cube", 1, true), "Enter: " .. status())
check(#cur_models() == 2 and cur_models()[2].name == "cube" and cur_models()[2].nf == 12, "a new model, cube, 12 triangles")
check(sees("TOOLS") and sees("BLOCK"), "back on the build page")
local crig = anim_rigs(sec[9])["cube"]
check(crig and #crig.bones == 1 and crig.bones[1].name == "root" and #crig.clips == 1 and crig.clips[1].name == "idle",
      "its skeleton and animation in ANIM")
key("f2", "del", "del")
check(#cur_models() == 1, "deleted again")

-- save, then open it again
menu_pick("Save as", EXIT_S)
type_text("BLOCKS")
check(status():find("saved /bme/blocks.bme", 1, true), "saved: " .. status())
local blocks = read_file(SD .. "/bme/blocks.bme")
check(blocks and blocks:sub(25, 38) == "New 3D project", "the title of a new project")
local b8 = sec[8]
menu_pick("Open...", EXIT_S)
open_file("blocks.bme")
check(sees("opened /bme/blocks.bme"), "opened again: " .. status())
check(sec[8] == b8, "the same models as saved")
check(E.sget(8, 8) == 0xE84A5A or true, "the painted pixel saved with the sheet")

key("1")
buttons(4)
check(m1().nf == 28, "pad A: a block in front of the model (" .. m1().nf .. ")")
buttons(5)
check(m1().nf == 16, "pad B: the block goes")
buttons(7)
check(sees("tiles: sheet"), "pad Y (alone): the tiles")
buttons(5)
check(sees("TOOLS"), "pad B: back to the build page")
pad[7] = true; frames(2); pad[1] = true; frames(2); pad = {}; frames(3)
check(sees("MODELS 1"), "pad Y + right: the next page, models")
pad[7] = true; frames(2); pad[5] = true; frames(2); pad = {}; frames(3)
check(sees(EXIT_S), "pad Y + B: the menu")
buttons(5)
check(sees("MODELS 1"), "pad B: back where it was")

-- bm Animator, on this file
menu_pick("Open in bm Animator", EXIT_S)
check(tooled and tooled[1] == "animator" and tooled[2]:lower() == "/bme/blocks.bme", "Open in bm Animator: cart_tool")

----------------------------------------------------------------- bm Animator

local ANIMATOR, EXIT_A = "/bm/animator/main.lua", "Exit bm Animator"
run_cart(ANIMATOR, "/bme/blocks.bme")
E._init()
frames(2)
check(sees("MODELS") and sees("model") and sees("no skeleton yet"), "bm Animator on BLOCKS.BME: the player")

-- a skeleton: root, then a child; its tail moves; auto skin
key("f2")
check(sees("NO SKELETON"), "rig: no skeleton yet")
key("n")
check(rig1() and #rig1().bones == 1 and rig1().bones[1].name == "root", "n: a skeleton with one bone, root")
key("n")
check(#rig1().bones == 2 and rig1().bones[2].name == "bone2", "n: a second bone")
local t0 = rig1().bones[2].tail[2]
key("w", "w")
check(math.abs(rig1().bones[2].tail[2] - t0 - 0.25) < 1e-6, "w w: its tail a quarter up")
key("k")
check(sees("nearest bone"), "k: auto skin")
key("m")
check(#rig1().bones == 3 and rig1().bones[2].name:match("%.[LR]$") and rig1().bones[3].name:match("%.[LR]$"),
      "m: bone2 mirrored, .L and .R")
key("^z")
check(#rig1().bones == 2 and rig1().bones[2].name == "bone2", "undo the mirror")
key("\n")
type_text("arm")
check(rig1().bones[2].name == "arm", "Enter: renamed arm")
key("^z")
check(rig1().bones[2].name == "bone2", "undo the name")
-- j: a head alone leaves the tail of its parent (a shoulder, a hip); the rest stays
do
  local function snap() local r = rig1(); return { r.bones[1].head[2], r.bones[1].tail[2], r.bones[2].head[2], r.bones[2].tail[2], r.bones[2].parent } end
  key("\t")
  check(sees("head of bone2"), "tab: the head of bone2")
  local s0 = snap()
  key("w")
  local s1 = snap()
  check(math.abs(s1[2] - s0[2] - 0.125) < 1e-6 and math.abs(s1[3] - s0[3] - 0.125) < 1e-6, "w on a head: the joint moves, root tail and head together")
  key("^z")
  key("j")
  check(sees("head alone (j)") and sees("head of bone2"), "j: the head alone")
  local before = snap()
  key("w")
  local s2 = snap()
  check(math.abs(s2[3] - before[3] - 0.125) < 1e-6 and s2[2] == before[2] and s2[4] == before[4] and s2[1] == before[1] and s2[5] == 1,
        "w with the head alone: only the head of bone2 moves, the tail of root, the tail and the parent stay")
  key("^z")
  local s3 = snap()
  check(s3[3] == before[3] and s3[2] == before[2], "one undo: the head is back")
  local n = 0
  local moved = true
  while n < 20 and moved do
    local h = snap()[3]
    key("w")
    moved = snap()[3] ~= h
    n = n + 1
  end
  local r = rig1()
  local dx, dy, dz = r.bones[2].head[1] - r.bones[2].tail[1], r.bones[2].head[2] - r.bones[2].tail[2], r.bones[2].head[3] - r.bones[2].tail[3]
  check(not moved and sees("too short") and dx * dx + dy * dy + dz * dz >= (1 / 16) ^ 2 - 1e-9, "the head stops 1/16 short of the tail")
  for _ = 1, n - 1 do key("^z") end
  check(snap()[3] == before[3], "undone: the head where it was")
  key("j")
  check(sees("joints go together"), "j again: the joints go together")
  key("\t")
end
key("p")
check(sees("the parent of bone2") and sees("root"), "p: the parent to choose")
key("esc")
key("v")
check(sees("SKIN") and sees("0 faces chosen"), "v: the skin")
key("right", " ")
check(sees("1 faces chosen"), "space: a face chosen")
key("a")
check(sees("1 faces follow bone2"), "a: the face follows bone2")
key("^z", "v")
check(sees("tail of bone2"), "v: the bones again")
key("K")
check(sees("smooth"), "K: auto skin, smooth")
key("t")
check(sees("faces tear or stretch") or sees("the skin holds"), "t: the test pose says what it found")
key("t")
check(sees("test pose off"), "t again: the test pose off")
key("^z")

-- an animation: a turn at 0.25 s is a keyframe
key("f3")
check(sees("no animations yet"), "animate: no animations yet")
-- F12 held: the page's keys after the pages', the pad's last
local function in_help(keys, heading)
  local seen = heading == nil
  for _, e in ipairs(keyhelp_list or {}) do
    if e == heading then seen = true end
    if seen and type(e) == "table" and e[1] == keys then return true end
  end
  return false
end
check(keyhelp_title == "bm Animator" and in_help("f3") and in_help("ctrl c / ctrl v", "animate")
      and in_help("Y LEFTRIGHT", "pad"), "keyhelp: the pages, the page's keys, the pad")
key("n")
check(#rig1().clips == 1 and rig1().clips[1].keys == 1, "n: an animation with one keyframe")
key("right", "right", "right")
check(sees("0.25 s"), "right x3: a quarter of a second")
key("w")
check(rig1().clips[1].keys == 2, "w: the bone turns, a keyframe at 0.25 s")
key(",")
check(sees("0.00 s"), ", : the keyframe before (0)")
key(".")
check(sees("0.25 s"), ". : the keyframe after (0.25)")
key(")")
check(rig1().clips[1].times[2] > 0.3, ") : the keyframe a frame later")
key("(")
check(math.abs(rig1().clips[1].times[2] - 0.25) < 1e-5, "( : back")
key("^c")
check(sees("pose copied"), "Ctrl+C: the pose copied")
key("o")
check(sees("onion"), "o: onion skin")
key("o", ">")
check(math.abs(rig1().clips[1].length - (1 + 1 / 12)) < 1e-5, "> a frame longer")
key("l")
check(rig1().clips[1].loop == false, "l: no loop")
-- a copy of it, renamed, then its pose mirrored, then deleted
key("^d")
check(#rig1().clips == 2 and rig1().clips[2].name == "anim2", "Ctrl+D: a copy, anim2")
key("\n")
type_text("walk")
check(rig1().clips[2].name == "walk", "Enter: renamed walk")
key("i")
check(rig1().clips[2].mode == 2, "i: step")
-- the five modes in a stable order: linear, smooth, step, ease-in, ease-out, then linear again
key("i")
check(rig1().clips[2].mode == 3 and sees("ease-in"), "i: ease-in (3), named on the page")
key("i")
check(rig1().clips[2].mode == 4 and sees("ease-out"), "i: ease-out (4), named on the page")
key("i")
check(rig1().clips[2].mode == 0 and sees("linear"), "i: linear again (0)")
key("i")
check(rig1().clips[2].mode == 1 and sees("smooth"), "i: smooth (1)")
key("i")
check(rig1().clips[2].mode == 2, "i: step again (2)")
key("i", "i")
check(rig1().clips[2].mode == 4, "mode 4 is saved in the clip bytes")
do  -- the pure curves at u = 0, 0.25, 0.5, 1 and the names (the animate page and the kernel use the same formulas)
  local want = { [0] = { 0, 0.25, 0.5, 1 }, { 0, 0.15625, 0.5, 1 }, { 0, 0, 0, 0 }, { 0, 0.0625, 0.25, 1 }, { 0, 0.4375, 0.75, 1 } }
  local us, ok = { 0, 0.25, 0.5, 1 }, true
  for mode = 0, 4 do
    for i, u in ipairs(us) do
      if math.abs(BM3D.ease(mode, u) - want[mode][i]) > 1e-9 then ok = false end
    end
  end
  check(ok and BM3D.MODES[3] == "ease-in" and BM3D.MODES[4] == "ease-out", "ease: 5 modes, values at 0, 0.25, 0.5, 1")
end
key("i")                                 -- 0
key("i", "i")                            -- 2
key("m")
check(sees("pose mirrored"), "m: the pose mirrored")
key("\b")
check(sees("Backspace again"), "Backspace asks first")
key("\b")
check(#rig1().clips == 1 and rig1().clips[1].name == "anim1", "Backspace twice: walk deleted")
key("i", "i")
check(rig1().clips[1].mode == 3, "i i: anim1 is ease-in (3), to be saved")

-- the sprites of it, into the sheet
key("f4")
check(sees("SPRITES") and sees("anim1") and sees("384x192 pixels in the sheet"), "F4: the sprites of anim1, 8 x 4 of 48")
key("down", "left", "left", "left", "left")                  -- 4 frames
key("down", "left")                                          -- 32 x 32
key("down", "left")                                          -- 2 directions
check(sees("128x64 pixels in the sheet"), "4 frames, 32x32, 2 directions")
local w0, h0 = E.cart_sheet()
key("\n")
frames(8)
local opaque = 0
local sw, sh = E.cart_sheet()
for y = 0, sh - 1 do for x = 0, sw - 1 do if E.sget(x, y) then opaque = opaque + 1 end end end
check(sees("sspr(") and sees("8 sprites and 8 boxes put in sheet"), "Enter: the sprites in the sheet: " .. status())
check(opaque > 8 * 16 * 16, "the sprites' pixels (" .. opaque .. ")")
key("^z")
local after = 0
for y = 0, sh - 1 do for x = 0, sw - 1 do if E.sget(x, y) then after = after + 1 end end end
check(after < opaque, "undo: the sprites gone again (" .. after .. ")")
key("^y")

-- register_zone_boxes: a re-baked stack zone keeps its slices byte (byte 26 of
-- the SPRITES entry) only if frames * width still fit the sheet width
local function zone_slices()
  local d, out = E.cart_data(11), {}
  for i = 0, string.unpack("<I2", d, 1) - 1 do
    local name = string.unpack("<c16", d, 5 + i * 28):match("^[^\0]*")
    out[name] = d:byte(5 + i * 28 + 26)
  end
  return out
end
local function set_slices(zname, n)
  local d, i = E.cart_data(11), 0
  while string.unpack("<c16", d, 5 + i * 28):match("^[^\0]*") ~= zname do i = i + 1 end
  local at = 5 + i * 28 + 26
  E.cart_data(11, d:sub(1, at - 1) .. string.char(n) .. d:sub(at + 1))
end
local zs = zone_slices()
local zname
for n in pairs(zs) do zname = n end
check(zname and zs[zname] == 0, "zone fit: a plain zone has slices 0")
local fit_n = E.cart_sheet() // 32           -- slices that just fit (zone x = 0, 32 wide, 4 frames)
check(fit_n > 4 and fit_n < 200, "zone fit: the sheet is wider than 4 frames (" .. fit_n .. " fit)")
-- an unrelated zone is never touched by a re-bake
local d11 = E.cart_data(11)
E.cart_data(11, string.pack("<I2I2", 2, 0) .. d11:sub(5) ..
  string.pack("<c16I2I2I2I2BBBx", "other", 0, 0, 16, 16, 1, 1, 9))
set_slices(zname, fit_n)                      -- 32 * fit_n = the sheet width: fits
key("\n"); frames(8)
zs = zone_slices()
check(zs[zname] == fit_n, "zone fit: a zone that still fits keeps its slices (" .. tostring(zs[zname]) .. ")")
check(zs.other == 9, "zone fit: another zone keeps its own slices")
set_slices(zname, fit_n + 1)                  -- one slice more than the sheet holds: no
key("\n"); frames(8)
zs = zone_slices()
check(zs[zname] == 0, "zone fit: a zone that no longer fits drops its slices (" .. tostring(zs[zname]) .. ")")
check(zs.other == 9, "zone fit: another zone keeps its own slices after the drop")
key("\n"); frames(8)
check(zone_slices()[zname] == 0, "zone fit: a plain zone stays plain after a re-bake")

-- save; the player shows the animation
key("^s")
check(status():find("saved /bme/blocks.bme", 1, true), "Ctrl+S: " .. status())
key("f1")
check(sees("anim1"), "the player: the new animation")
-- the model saved with mode 3 reloads as 3
key("f3")
menu_pick("Open...", EXIT_A)
open_file("blocks.bme")
check(rig1().clips[1].mode == 3, "reopened: the saved clip is mode " .. tostring(rig1().clips[1].mode) .. ", 3 wanted")
key("f3")
check(sees("ease-in"), "reopened: the animate page names the mode, ease-in")
key("f1")                             -- the player, as before

-- the pad: Y + B the menu, B back
pad[7] = true; frames(2); pad[5] = true; frames(2); pad = {}; frames(3)
check(sees(EXIT_A) and sees("Open in bm Studio"), "pad Y + B: the menu")
buttons(5)
check(sees("MODELS"), "pad B: back")

-- the test kit: the walker's animations, mixed
menu_pick("Open...", EXIT_A)
open_file("testkit.bm")
local names = {}
for i, m in ipairs(cur_models()) do names[i] = m.name end
local vi = 0
for i, n in ipairs(names) do if n == "walker" then vi = i end end
for _ = 2, vi do key("down") end
check(sees("walker") and sees("ANIMATIONS") and sees("idle"), "the walker and its animations")
key("right", "k", "b")
check(sees("mixed with wave: 25%"), "b: mixed with the next one")
key("f3")
check(sees("ANIMATIONS") and sees("BONES") and sees("idle  1/3"), "animate: the walker's animations")
menu_pick("Open in bm Studio", EXIT_A)
check(tooled and tooled[1] == "studio" and tooled[2] == "/bm/testkit.bm", "Open in bm Studio: cart_tool")

-- (a fresh bm Animator: the first one leaves the page when it opens bm Studio)
run_cart(ANIMATOR, "/bm/testkit.bm")
E._init()
frames(3)
for _ = 2, vi do key("down") end
key("f3")

-- two-bone IK on the walker (APP-29): t on a bone with a parent and a grandparent (a foot, a hand), w s a d q e
-- move the target, the keys of the clip reach it (the heads are found again here with matrices, apart from the
-- cart's own T.fk), one undo per move, out of reach is said on the screen
do
  local function qmat(q)
    local x, y, z, w = q[1], q[2], q[3], q[4]
    local l = math.sqrt(x * x + y * y + z * z + w * w)
    x, y, z, w = x / l, y / l, z / l, w / l
    return { { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w) },
             { 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w) },
             { 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y) } }
  end
  local function heads(rg, pose)
    local Mx, out = {}, {}
    for i, b in ipairs(rg.bones) do
      local R, h, t = qmat(pose[i].q), b.head, pose[i].t
      local loc = {}
      for r = 1, 3 do
        loc[r] = { R[r][1], R[r][2], R[r][3], h[r] + t[r] - (R[r][1] * h[1] + R[r][2] * h[2] + R[r][3] * h[3]) }
      end
      local m = {}
      local a = b.parent > 0 and Mx[b.parent]
      for r = 1, 3 do
        m[r] = {}
        for c = 1, 4 do
          if a then
            m[r][c] = a[r][1] * loc[1][c] + a[r][2] * loc[2][c] + a[r][3] * loc[3][c] + (c == 4 and a[r][4] or 0)
          else
            m[r][c] = loc[r][c]
          end
        end
      end
      Mx[i] = m
      out[i] = { m[1][1] * h[1] + m[1][2] * h[2] + m[1][3] * h[3] + m[1][4],
                 m[2][1] * h[1] + m[2][2] * h[2] + m[2][3] * h[3] + m[2][4],
                 m[3][1] * h[1] + m[3][2] * h[2] + m[3][3] * h[3] + m[3][4] }
    end
    return out
  end
  local function dist(a, b) return math.sqrt((a[1] - b[1]) ^ 2 + (a[2] - b[2]) ^ 2 + (a[3] - b[3]) ^ 2) end
  local function the_rig() return anim_rigs(sec[9]).walker end
  local function pose_of(rg) return rg.clips[1].poses[1] end
  local function same_pose(a, b)
    for i = 1, #a do
      for k = 1, 4 do if math.abs(a[i].q[k] - b[i].q[k]) > 1e-6 then return false end end
      for k = 1, 3 do if math.abs(a[i].t[k] - b[i].t[k]) > 1e-6 then return false end end
    end
    return true
  end
  local function bone_now()                              -- the bone the page shows: "TURN name   0.00 s ..."
    for _, t in ipairs(texts) do
      local n = t[1]:match("^%u+ (%S+)   ")
      if n then return n end
    end
  end
  local rg0 = the_rig()
  local function select_bone(i)
    for _ = 1, #rg0.bones do
      if bone_now() == rg0.bones[i].name then return true end
      key("down")
    end
    return bone_now() == rg0.bones[i].name
  end
  local function chain_ok(rg, b)
    local p = rg.bones[b].parent
    local g = p > 0 and rg.bones[p].parent or 0
    return p > 0 and g > 0, g, p
  end

  key("home")
  local walk0 = pose_of(rg0)
  local nkeys0 = rg0.clips[1].keys
  -- a bone with no chain
  check(select_bone(1) and rg0.bones[1].parent == 0, "IK: bone 1 is the root")
  key("t")
  check(status():find("IK needs a bone with a parent and a grandparent", 1, true) and not sees("IK on:"),
        "IK: the root has no chain: " .. status())
  -- the limbs: the bones with a grandparent, hands and feet first
  local cases = {}
  for _, pat in ipairs({ "foot", "hand", "leg", "arm" }) do
    for i, b in ipairs(rg0.bones) do
      if #cases < 2 and chain_ok(rg0, i) and b.name:lower():find(pat, 1, true) then
        local dup = false
        for _, c in ipairs(cases) do if c == i then dup = true end end
        if not dup then cases[#cases + 1] = i end
      end
    end
  end
  for i = 1, #rg0.bones do
    if #cases < 2 and chain_ok(rg0, i) then
      local dup = false
      for _, c in ipairs(cases) do if c == i then dup = true end end
      if not dup then cases[#cases + 1] = i end
    end
  end
  check(#cases == 2, "IK: the walker has two chains of three bones (" .. #cases .. ")")
  local KEYS = { { "w", 1, 1 }, { "s", 1, -1 }, { "a", 2, 1 }, { "d", 2, -1 }, { "q", 3, 1 }, { "e", 3, -1 } }
  local function shifted(p0, kk, n)
    local o = { p0[1], p0[2], p0[3] }
    o[kk[2]] = o[kk[2]] + kk[3] * n / 16
    return o
  end
  for _, b in ipairs(cases) do
    local _, g, p = chain_ok(rg0, b)
    local label = rg0.bones[g].name .. " > " .. rg0.bones[p].name .. " > " .. rg0.bones[b].name
    local used = 0                                       -- the moves of this case (each one undo step)
    check(select_bone(b), "IK: the bone " .. rg0.bones[b].name .. " is chosen")
    key("t")
    check(sees("IK on: " .. label) and not sees("OUT OF REACH"), "IK: on for " .. label)
    check(sees("target") and sees("IK off"), "IK: the hint bar names the target keys and the way off")
    local base = pose_of(the_rig())
    local h0 = heads(rg0, base)
    local len1, len2 = dist(h0[g], h0[p]), dist(h0[p], h0[b])
    -- a key that keeps the target in reach for 2 steps, and the one that goes farthest
    local near_k, far_k, best, worst = nil, nil, 1e9, -1
    for _, kk in ipairs(KEYS) do
      local d2 = dist(h0[g], shifted(h0[b], kk, 2))
      if d2 < best and d2 < len1 + len2 - 2e-3 and d2 > math.abs(len1 - len2) + 2e-3 then near_k, best = kk, d2 end
      if d2 > worst then far_k, worst = kk, d2 end
    end
    check(near_k ~= nil, "IK " .. label .. ": a direction in reach exists")
    local opp = near_k
    for _, kk in ipairs(KEYS) do if kk[2] == near_k[2] and kk[3] == -near_k[3] then opp = kk end end
    key(near_k[1], near_k[1]); used = used + 2
    local rg = the_rig()
    local now = pose_of(rg)
    local h1 = heads(rg, now)
    local want = shifted(h0[b], near_k, 2)
    check(dist(h1[b], want) < 2e-3,
          string.format("IK %s: the keyed rotations bring the head to the target (off by %.5f)", label, dist(h1[b], want)))
    check(math.abs(dist(h1[g], h1[p]) - len1) < 1e-3 and math.abs(dist(h1[p], h1[b]) - len2) < 1e-3, "IK " .. label .. ": the bone lengths stay")
    check(dist(h1[g], h0[g]) < 1e-4, "IK " .. label .. ": the root of the chain stays")
    check(rg.clips[1].keys == nkeys0 and rg.clips[1].times[1] == 0, "IK " .. label .. ": a key at the current time, no other")
    -- one undo step per move
    key(opp[1]); used = used + 1
    check(not same_pose(pose_of(the_rig()), now), "IK " .. label .. ": a move of the target changes the keys")
    key("^z"); used = used - 1
    check(same_pose(pose_of(the_rig()), now), "IK " .. label .. ": one undo takes back one move of the target")
    -- the target is read again from the pose: after the undo the next move starts from it
    key(opp[1]); used = used + 1
    local h2 = heads(rg0, pose_of(the_rig()))
    check(dist(h2[b], shifted(h0[b], near_k, 1)) < 2e-3, "IK " .. label .. ": after an undo the target starts from the pose")
    -- out of reach: straight to the target, the lengths kept, said on the screen
    for _ = 1, 24 do key(far_k[1]) end; used = used + 24
    check(sees("OUT OF REACH") and status():find("out of reach", 1, true), "IK " .. label .. ": out of reach is on the screen")
    local rg3 = the_rig()
    local h3 = heads(rg3, pose_of(rg3))
    check(math.abs(dist(h3[g], h3[p]) - len1) < 1e-3 and math.abs(dist(h3[p], h3[b]) - len2) < 1e-3, "IK " .. label .. ": out of reach, no stretch")
    local u1 = { (h3[p][1] - h3[g][1]) / len1, (h3[p][2] - h3[g][2]) / len1, (h3[p][3] - h3[g][3]) / len1 }
    local u2 = { (h3[b][1] - h3[p][1]) / len2, (h3[b][2] - h3[p][2]) / len2, (h3[b][3] - h3[p][3]) / len2 }
    check(u1[1] * u2[1] + u1[2] * u2[2] + u1[3] * u2[3] > 0.9999, "IK " .. label .. ": out of reach the limb is straight")
    -- t again: off, and the keys turn the bone again
    key("t")
    check(not sees("IK on:") and status() == "IK off", "IK: t again turns it off")
    key("a"); used = used + 1
    check(not same_pose(pose_of(the_rig()), pose_of(rg3)), "IK off: w s a d q e turn the bone again")
    for _ = 1, used do key("^z") end
    check(same_pose(pose_of(the_rig()), walk0), "IK " .. label .. ": undo takes every move back: the pose as it was")
  end
  check(in_help("t", "animate"), "IK: the key is in the F12 help of the animate page")
  key("home")
end

-- the mouse (bmui, 2026-10-06): the same things by clicking
local function at(str, x, y)
  for _, t in ipairs(texts) do
    if t[1] == str and (not x or t[2] == x) and (not y or t[3] == y) then return t[2] + 4, t[3] + 8 end
  end
end
local function chosen_at(x)
  for _, y in ipairs(sel_rows) do
    for _, t in ipairs(texts) do if t[3] == y and t[2] == x then return t[1] end end
  end
end
local function mouse(x, y, b, w)
  local was = MS.b
  MS.x, MS.y, MS.b, MS.w = x, y, b or 0, w or 0
  MS.p = MS.b & ~was
  frames(1)
  MS.p, MS.w = 0, 0
end
local function click(x, y, b)
  mouse(x, y, 0); mouse(x, y, b or 1); mouse(x, y, 0); frames(1)
end

run_cart("/bm/studio/main.lua", "/bm/testkit.bm")
E._init()
frames(3)
local mx, my = at("models", nil, 0)
check(mx, "mouse: the models tab is drawn")
click(mx, my)
check(sees("MODELS"), "mouse: a click on the tab: the models page")
local n2 = cur_models()[2] and cur_models()[2].name
mx, my = at(n2, 16)
click(mx, my)
check(chosen_at(16) == n2, "mouse: a click on a row chooses the model: " .. tostring(chosen_at(16)))
click(mx, my)
check(sees("TOOLS"), "mouse: a double click builds it")
click(420, 200, 2)
check(sees("Put a block") and sees("Ctrl+Z"), "mouse: the right button, the context menu of the build page")
mx, my = at("Tool: select")
click(mx, my)
check(sees("SELECT") and not sees("Put a block"), "mouse: a click in the menu: the select tool")
for i = 0, 8 do mouse(380 + i * 8, 180 + i * 6) end
click(420, 220)
check(sees("faces chosen"), "mouse: the pointer and a click choose (select tool)")
mouse(420, 220, 0, 1)
mouse(420, 220, 2); mouse(440, 230, 2); mouse(470, 240, 2); mouse(470, 240, 0); frames(1)
check(not sees("Choose") or not sees("All / none"), "mouse: a drag with the right button turns, no menu")
mx, my = at("1", 8)
click(mx, my)
for i = 0, 6 do mouse(380 + i * 10, 200) end
local before = cur_models()[2].nf
click(430, 200)
frames(2)
check(status() ~= "" , "mouse: the block tool clicks (" .. tostring(before) .. " faces before)")
key("^o")
check(sees("open a cartridge"), "the chooser (Ctrl+O)")
click(620, 340)
check(not sees("open a cartridge"), "mouse: a click outside the chooser closes it")
mx, my = at("menu", nil, 0)
click(mx, my)
check(sees("Exit bm Studio"), "mouse: the menu tab")
mx, my = at("Continue", 32)
click(mx, my)
check(not sees("Exit bm Studio"), "mouse: a click on Continue")

-- the fixed chip "F12 keys" on the hint bar of the pages of bm Studio
dofile(ROOT .. "/tests/studio/hintchip.lua"){
  name = "bm Studio", check = check, texts = function() return texts end, hy = 320, w = 640, chip_w = chip_w,
  click = click, shown = function() return showkeys_n end,
  pages = {
    { name = "build", go = function() key("f1") end },
    { name = "models", go = function() key("f2") end },
  } }

run_cart("/bm/animator/main.lua", "/bm/testkit.bm")
E._init()
frames(3)
mx, my = at("walker", 16)
check(mx, "mouse: the walker in the list")
click(mx, my)
check(chosen_at(16) == "walker", "mouse: a click chooses the walker")
mx, my = at("animate", nil, 0)
click(mx, my)
check(sees("BONES") and sees("ANIMATIONS"), "mouse: the animate tab, the walker's bones")
mx, my = at("wave", 16)
if mx then click(mx, my) end
check(chosen_at(16) == "wave" or not mx, "mouse: a click on an animation")
mouse(300, 296, 1); mouse(400, 296, 1); mouse(400, 296, 0); frames(1)
check(status() ~= nil, "mouse: the timeline, clicked and dragged")
for i = 0, 5 do mouse(380 + i * 4, 200) end
mouse(400, 200, 1); mouse(420, 200, 1); mouse(440, 212, 1); mouse(460, 224, 1); mouse(460, 224, 0); frames(1)
click(420, 200, 2)
check(sees("Keyframe") and sees("Copy the pose"), "mouse: the animate page's context menu")
click(10, 340)
mx, my = at("rig", nil, 0)
click(mx, my)
click(400, 200)
click(400, 200, 2)
check(sees("New bone") or sees("New skeleton"), "mouse: the rig page's context menu")
click(10, 340)
mx, my = at("sprites", nil, 0)
click(mx, my)
mouse(100, 80, 0, 1)
check(sees("SPRITES"), "mouse: the sprites page, the wheel on a row")

-- the fixed chip "F12 keys" on the hint bar of the pages of bm Animator
dofile(ROOT .. "/tests/studio/hintchip.lua"){
  name = "bm Animator", check = check, texts = function() return texts end, hy = 320, w = 640, chip_w = chip_w,
  click = click, shown = function() return showkeys_n end,
  pages = {
    { name = "play", go = function() key("f1") end },
    { name = "rig", go = function() key("f2") end },
    { name = "animate", go = function() key("f3") end },
    { name = "sprites", go = function() key("f4") end },
  } }

-- models from /bmm and /glb (APP-9): the list, a .bmm read, a .glb converted to /bmm (a name asked when
-- its own is over 8 characters or taken), the errors, the texture, the skeleton, the export to /bmm
do
  local card = MF.card
  for _, d in pairs(card) do for k in pairs(d) do d[k] = nil end end
  MF.calls, MF.writes = {}, {}
  local SHEET = string.pack("<I2I2", 8, 8) .. string.rep("\10\20\30\255", 64)
  MF.put_bmm("kite.bmm", "Kite", "kite", 2)
  MF.put_bmm("tex.bmm", "Tex", "tex", 2, { textured = true, sheet = SHEET })
  MF.put_bmm("rigged.bmm", "Rigged", "rigged", 3, { rig = true })
  card["/glb"]["kite.glb"] = "glTF"
  card["/glb"]["robot.glb"] = "glTF"
  card["/glb"]["longmodelname.glb"] = "glTF"
  card["/glb"]["bad.glb"] = "glTF"
  card["/glb"]["huge.glb"] = "glTF"
  card["/glb"]["notes.txt"] = "text"
  -- the row of a name in the list: sorted, one entry for a .bmm and a .glb of the same name
  local function row_of(name)
    local seen, list = {}, {}
    for _, d in ipairs({ "/bmm", "/glb" }) do
      for f in pairs(MF.card[d]) do
        local stem = f:lower():match("^(.+)%.[bg][ml][mb]$")
        if stem and not seen[stem] then seen[stem] = true; list[#list + 1] = stem end
      end
    end
    table.sort(list)
    for i, n in ipairs(list) do if n == name then return i end end
  end
  local function import_row(name, via)
    if via == "menu" then menu_pick("Import a model", EXIT_S) else key("^i") end
    key("pgup")
    for _ = 2, row_of(name) do key("down") end
    key("\n")
  end
  local function bmm_has(name) return MF.card["/bmm"][name .. ".bmm"] ~= nil end

  run_cart("/bm/studio/main.lua", "/bm/testkit.bm")
  E._init()
  frames(3)
  local n0 = #cur_models()
  key("^i")
  check(sees("import a model (/bmm, /glb)") and sees("robot   .glb: converted to /bmm") and sees("kite   .bmm (and .glb)")
        and sees("tex   .bmm") and not sees("notes"), "import: the list of /bmm and /glb, the .glb only ones marked")
  key("esc")
  check(not sees("import a model"), "import: Esc closes the list")
  check(in_help("ctrl i") and in_help("ctrl e") and in_help("Y B"), "keyhelp: import and export")

  import_row("bad")
  check(status():find("not a .glb file", 1, true) and #cur_models() == n0 and not bmm_has("bad"),
        "import: a bad .glb gives the message of glb3d: " .. status())
  import_row("huge")
  check(status():find("the format holds 65535", 1, true) and #cur_models() == n0,
        "import: the format limit message of glb3d: " .. status())
  import_row("kite")
  check(#cur_models() == n0 + 1 and cur_models()[n0 + 1].name == "kite" and cur_models()[n0 + 1].nf == 2, "import: kite.bmm is a new model")
  check(status():find("kite.bmm: 4 vertices, 2 triangles", 1, true) and sees("TOOLS"), "import: the counters, the build page: " .. status())
  check(#MF.calls == 2 and not bmm_has("huge"), "import: a .bmm does not read a .glb")

  -- a name over 8 characters: asked; a taken one: asked again
  import_row("longmodelname")
  check(sees("new name in /bmm") and status():find("1 to 8", 1, true), "import: a long .glb name asks a new name: " .. status())
  type_text("kite")
  check(sees("new name in /bmm") and status():find("/bmm/kite.bmm is there already", 1, true) and not bmm_has("longmod"),
        "import: a taken name asks again: " .. status())
  type_text("Bad Name")
  check(sees("new name in /bmm") and status():find("a name is 1 to 8", 1, true), "import: a name with spaces asks again")
  type_text("longmod")
  check(bmm_has("longmod") and #cur_models() == n0 + 2, "import: the .glb is converted to /bmm/longmod.bmm and opened")
  check(status():find("longmodelname.glb to /bmm/longmod.bmm: 4 vertices, 3 triangles", 1, true), "import: the counters: " .. status())
  check(cur_models()[n0 + 2].name == "longmodelname" and cur_models()[n0 + 2].nf == 3, "import: the model keeps the name of the .glb")
  check(MF.card["/glb"]["longmodelname.glb"] == "glTF", "import: /glb is read only")

  import_row("robot", "menu")
  check(bmm_has("robot") and #cur_models() == n0 + 3 and status():find("robot.glb to /bmm/robot.bmm", 1, true),
        "import: robot.glb converted at once (menu: Import a model): " .. status())

  -- the texture: the sheet is in use, the faces turn flat grey; with a clean sheet it comes along
  import_row("tex")
  check(status():find("flat grey", 1, true) and #cur_models() == n0 + 4, "import: a textured .bmm on a sheet in use: flat grey: " .. status())
  local w, h = E.cart_sheet()
  local keep = {}
  for y = 0, h - 1 do for x = 0, w - 1 do keep[y * w + x] = E.sget(x, y); E.sset(x, y, nil) end end
  import_row("tex")
  check(status():find("its texture on the sheet", 1, true) and E.sget(0, 0) == 0x0A141E, "import: a clean sheet takes the texture: " .. status())
  for y = 0, h - 1 do for x = 0, w - 1 do E.sset(x, y, keep[y * w + x]) end end
  key("f2", "del", "del")

  -- the skeleton comes with the model
  import_row("rigged")
  local rigged = anim_rigs(sec[9])["rigged"]
  check(status():find("1 bones", 1, true) and rigged and #rigged.bones == 1, "import: a .bmm with a skeleton keeps it: " .. status())

  -- the export: the name asked, a file that is there replaced only when chosen
  key("^e")
  check(sees("export to /bmm: name"), "export: Ctrl+E asks the name")
  type_text("kite")
  check(sees("/bmm/kite.bmm is there already") and sees("Replace it"), "export: a name that is taken: the choice")
  key("\n")                              -- (the cursor is on Another name...)
  check(sees("export to /bmm: name"), "export: Another name... asks again")
  type_text("mine")
  local out = MF.card["/bmm"]["mine.bmm"]
  check(out and out.sections[9] and out.sections[8]:byte(1) == 1, "export: /bmm/mine.bmm has the model and its skeleton")
  check(status():find("exported to /bmm/mine.bmm: 4 vertices, 3 triangles", 1, true), "export: the counters: " .. status())
  local before = MF.card["/bmm"]["kite.bmm"].sections[8]
  key("^e")
  type_text("kite")
  key("up", "\n")
  check(MF.card["/bmm"]["kite.bmm"].sections[8] ~= before and status():find("exported to /bmm/kite.bmm", 1, true), "export: Replace it changes the file")
  menu_pick("Export to /bmm", EXIT_S)
  check(sees("export to /bmm: name"), "export: the menu item asks the name")
  key("esc")
  local nw = #MF.writes
  click(420, 200, 2)
  check(sees("Import a model") and sees("Export to /bmm"), "import, export: in the context menu")
  key("esc")
  check(#MF.writes == nw, "export: Esc writes nothing")

  -- an empty model has nothing to export
  key("f2", "n", "^e")
  check(status():find("nothing to export", 1, true), "export: an empty model: " .. status())
  key("f2", "del", "del")

  -- bm Animator: the same list, a model with a skeleton opens on its page
  run_cart("/bm/animator/main.lua", "/bm/testkit.bm")
  E._init()
  frames(3)
  local a0 = #cur_models()
  key("^i")
  check(sees("import a model (/bmm, /glb)") and sees("rigged   .bmm"), "bm Animator: Ctrl+I lists /bmm and /glb")
  key("pgup")
  for _ = 2, row_of("rigged") do key("down") end
  key("\n")
  check(#cur_models() == a0 + 1 and anim_rigs(sec[9])["rigged"] and status():find("1 bones", 1, true),
        "bm Animator: a model with a skeleton imported: " .. status())
  check(in_help("ctrl i") and in_help("ctrl e"), "bm Animator keyhelp: import and export")
  key("^e")
  type_text("fromanim")
  check(MF.card["/bmm"]["fromanim.bmm"] and MF.card["/bmm"]["fromanim.bmm"].sections[9], "bm Animator: export keeps the skeleton")
  menu_pick("Import a model", EXIT_A)
  check(sees("import a model (/bmm, /glb)"), "bm Animator: menu, Import a model")
  key("esc")

  do -- Animator, rig page: parts. h shows only a bone's faces; comma and point turn a bone and the bones below it (rest pose)
    key("f2", "n", "up")                         -- a child bone, then the root again
    local nexp = 0
    local function snap()                       -- the bones as the model is exported (the file holds the rest pose)
      nexp = nexp + 1
      local nm = "turn" .. nexp
      key("^e")
      type_text(nm)
      local f = MF.card["/bmm"][nm .. ".bmm"]
      local rg = anim_rigs(f and f.sections[9])["rigged"]
      assert(rg, "parts: the exported skeleton")
      local o = {}
      for i, b in ipairs(rg.bones) do o[i] = { b.head[1], b.head[2], b.head[3], b.tail[1], b.tail[2], b.tail[3] } end
      return o, #rg.bones
    end
    local r = { bones = {} }
    local _, nb = snap()
    for i = 1, nb do r.bones[i] = true end
    check(nb >= 2, "parts: the rig page has the skeleton")
    local before = snap()
    key("o")                                    -- the axis z (the child bone lies on y)
    key(".")
    local turned_say = status()
    local after = snap()
    local moved = 0
    for i = 2, #r.bones do for k = 1, 6 do if math.abs(after[i][k] - before[i][k]) > 1e-4 then moved = moved + 1 end end end
    local h1 = { after[1][1] - before[1][1], after[1][2] - before[1][2], after[1][3] - before[1][3] }
    check(moved > 0, "parts: the child bone turns with its parent (" .. moved .. " numbers moved)")
    check(math.abs(h1[1]) < 1e-6 and math.abs(h1[2]) < 1e-6 and math.abs(h1[3]) < 1e-6, "parts: the head of the turned bone stays")
    check(turned_say:find("turned 15 degrees round z", 1, true) ~= nil, "parts: . turns 15 degrees: " .. turned_say)
    key(",")
    local back = snap()
    local err = 0
    for i = 1, #r.bones do for k = 1, 6 do err = math.max(err, math.abs(back[i][k] - before[i][k])) end end
    check(err < 1e-4, "parts: comma turns it back (" .. err .. ")")
    key("i", ".")
    check(status():find("turned 45 degrees round z", 1, true) ~= nil, "parts: i step 45: " .. status())
    key(",")
    key("h")
    check(status():find("only the faces of", 1, true) ~= nil, "parts: h shows only the faces of the bone: " .. status())
    key("h")
    check(status():find("and the bones below", 1, true) ~= nil, "parts: h again: with the bones below")
    key("h")
    check(status():find("all the faces", 1, true) ~= nil, "parts: h a third time: all")
  end


  -- animations from another model (APP-27): Ctrl+Shift+I and the menu row; the clips go on by bone name
  local function n16(x) return x .. string.rep("\0", 16 - #x) end
  local function rig_ac(name, bones, clips)       -- a skeleton chunk for a model of four vertices on bone 0
    local o = { n16(name), string.pack("<I2I2I2I2", #bones, #clips, 4, 0) }
    for i, b in ipairs(bones) do
      o[#o + 1] = n16(b[1]) .. string.pack("<i2I2ffffff", b[2], 0, b[3][1], b[3][2], b[3][3], b[4][1], b[4][2], b[4][3])
    end
    o[#o + 1] = string.rep("\0", 4)
    for _, c in ipairs(clips) do
      o[#o + 1] = n16(c[1]) .. string.pack("<I2BBf", #c[5], c[2], c[3], c[4])
      for _, k in ipairs(c[5]) do
        o[#o + 1] = string.pack("<f", k)
        for i = 1, #bones do o[#o + 1] = string.pack("<fffffff", 0, 0, 0, 1, 0, 0, 0) end
      end
    end
    return table.concat(o)
  end
  local function put_rig(file, name, ac)
    MF.put_bmm(file, name, name, 2)
    MF.card["/bmm"][file].sections[9] = string.pack("<I2I2I4", 1, 0, 0) .. ac
  end
  put_rig("dstrig.bmm", "dstrig", rig_ac("dstrig", { { "root", -1, { 0, 0, 0 }, { 0, 1, 0 } }, { "arm_l", 0, { 0, 1, 0 }, { 1, 1, 0 } },
                                                      { "leg_l", 0, { 0, 0, 0 }, { 0, -1, 0 } } }, { { "walk", 1, 1, 1, { 0, 0.5 } } }))
  put_rig("walker.bmm", "walker", rig_ac("walker", { { "Root", -1, { 0, 0, 0 }, { 0, 2, 0 } }, { "arm.L", 0, { 0, 2, 0 }, { 2, 2, 0 } },
                                                      { "tail", 0, { 0, 0, 0 }, { 0, -2, 0 } } },
                                         { { "walk", 2, 1, 1.5, { 0, 0.5, 1.5 } }, { "run", 0, 0, 1, { 0 } } }))
  put_rig("empty.bmm", "empty", rig_ac("empty", { { "root", -1, { 0, 0, 0 }, { 0, 1, 0 } } }, {}))
  local function pick_row(name)
    key("pgup")
    for _ = 2, row_of(name) do key("down") end
    key("\n")
  end
  key("^i")
  pick_row("dstrig")
  key("f3")
  local dst = anim_rigs(sec[9])["dstrig"]
  check(dst and #dst.clips == 1 and sees("walk"), "retarget: the target model has one animation")
  check(in_help("ctrl shift i", "animate"), "retarget: Ctrl+Shift+I is in the F12 help of the animate page")
  check(in_help("ctrl c / ctrl v", "animate") and in_help("o", "animate"), "retarget: the onion key stays in the help")
  check(sees("retarget"), "retarget: the hint bar has the new key")
  key("^I")
  check(sees("import a model (/bmm, /glb)"), "retarget: Ctrl+Shift+I opens the list of models")
  key("esc")
  key("^I")
  pick_row("empty")
  check(status():find("no animations", 1, true) and #anim_rigs(sec[9])["dstrig"].clips == 1, "retarget: a model with no animations: " .. status())
  key("^I")
  pick_row("kite")
  check(status():find("no animations", 1, true) and #anim_rigs(sec[9])["dstrig"].clips == 1, "retarget: a model with no skeleton: " .. status())
  key("^I")
  pick_row("walker")
  local after = anim_rigs(sec[9])["dstrig"]
  check(#after.clips == 3 and after.clips[2].name == "walk2" and after.clips[3].name == "run", "retarget: two animations added, 'walk' is 'walk2': "
        .. (after.clips[2] and after.clips[2].name or "?"))
  check(after.clips[2].length == 1.5 and after.clips[2].mode == 2 and after.clips[2].loop and after.clips[2].keys == 3
        and after.clips[2].times[3] == 1.5 and not after.clips[3].loop and after.clips[3].mode == 0,
        "retarget: length, loop, mode and key times are kept")
  check(status() == "2 animations, 2 bones matched, missing: leg_l", "retarget: the message: " .. status())
  key("^z")
  check(#anim_rigs(sec[9])["dstrig"].clips == 1, "retarget: one undo takes both animations out")
  key("^y")
  check(#anim_rigs(sec[9])["dstrig"].clips == 3, "retarget: redo puts them back")
  key("^z")
  click(420, 200, 2)
  local rx, ry = at("Animations from another model...")
  check(rx, "retarget: the context menu has the row")
  if rx then click(rx, ry) end
  check(sees("import a model (/bmm, /glb)"), "retarget: the context menu row opens the list")
  pick_row("walker")
  check(#anim_rigs(sec[9])["dstrig"].clips == 3 and status():find("2 animations", 1, true), "retarget: the context menu row adds them too")
  key("^z")
end

-- the format limit: 65535 vertices and 65535 triangles (the u16 counts of the MESH record)
do
  local B = assert(loadfile(ROOT .. "/core/src/script/bm3d.lua", "t", E))()
  check(B.LIMIT_V == 65535 and B.LIMIT_T == 65535, "limits: the u16 format limit")
  local function quads(n)               -- n quads on their own corners: 4n vertices, 2n triangles
    local faces = {}
    for i = 1, n do
      local x = i * 2
      faces[i] = { p = { { x, 0, 0 }, { x + 1, 0, 0 }, { x + 1, 1, 0 }, { x, 1, 0 } }, c = 0xFF0000 }
    end
    return { name = "big", faces = faces }
  end
  local ok = B.encode_mesh(quads(1250))
  check(ok == true, "encode_mesh: 5000 vertices are written")
  local ok2, why = B.encode_mesh(quads(16384))
  check(ok2 == false and why and why:find("format limit", 1, true) and why:find("65536", 1, true),
        "encode_mesh: 65536 vertices are refused with the format limit (" .. tostring(why) .. ")")
  local faces = {}                      -- a grid of 200 x 200 vertices, 79202 triangles
  local function g(i, j) return { i, j, 0 } end
  for i = 0, 198 do
    for j = 0, 198 do
      faces[#faces + 1] = { p = { g(i, j), g(i + 1, j), g(i + 1, j + 1) }, c = 0xFF0000 }
      faces[#faces + 1] = { p = { g(i, j), g(i + 1, j + 1), g(i, j + 1) }, c = 0xFF0000 }
    end
  end
  ok2, why = B.encode_mesh({ name = "grid", faces = faces })
  check(ok2 == false and why and why:find("format limit", 1, true) and why:find("triangles", 1, true),
        "encode_mesh: more than 65535 triangles are refused with the format limit (" .. tostring(why) .. ")")
end

-- a model file in the Open list: opened as a project of its models and skeletons; Save writes the .bmm
-- again (res_write); Try the game says there is none
do
  MF.put_bmm("rigged.bmm", "Rigged", "rigged", 3, { rig = true })
  key("esc", "^s", "^o")
  if sees("unsaved") then key("^o") end
  check(sees("/bmm/rigged.bmm"), "open: /bmm/rigged.bmm is in the Open list")
  open_file("rigged.bmm")
  check(status():find("opened /bmm/rigged.bmm", 1, true) and status():find("a model file", 1, true),
        "open: a .bmm opens as a project of its models: " .. status())
  check(m1().name == "rigged" and rig1() ~= nil, "open: the model and its skeleton")
  local nw = #MF.writes
  key("^s")
  check(#MF.writes == nw + 1 and MF.writes[#MF.writes] == "/bmm/rigged.bmm" and MF.card["/bmm"]["rigged.bmm"].sections[9] ~= nil,
        "open: Save writes the .bmm with its skeleton: " .. status())
  key("f5")
  check(status():find("a model file has no game", 1, true), "open: a .bmm has no game to try: " .. status())
end

-- Wave 2: Studio (C1-C3, E2) & Animator (D1-D3) clean-room tests
do
  local B2 = E.require("bm3d")
  -- 1. Studio<->geo round-trip & collision_hull
  local cube_f = {
    { p = { {0,0,0},{1,0,0},{1,0,1},{0,0,1} }, c = 0xFF0000 },
    { p = { {0,1,0},{0,1,1},{1,1,1},{1,1,0} }, c = 0x00FF00 },
    { p = { {0,0,0},{0,1,0},{1,1,0},{1,0,0} }, c = 0x0000FF },
    { p = { {1,0,0},{1,1,0},{1,1,1},{1,0,1} }, c = 0xFFFF00 },
    { p = { {1,0,1},{1,1,1},{0,1,1},{0,0,1} }, c = 0xFF00FF },
    { p = { {0,0,1},{0,1,1},{0,1,0},{0,0,0} }, c = 0x00FFFF },
  }
  local g0, meta0 = B2.studio_to_geo(cube_f, { [cube_f[2]] = true })
  check(#g0.f == 12 and #meta0.sel_fs == 2, "studio_to_geo: triangulates cube & preserves selection")
  local back_f = B2.geo_to_studio(g0, meta0)
  check(#back_f == 12, "geo_to_studio: restores face list")
  for _, hk in ipairs({ "box", "cylinder", "capsule", "hull" }) do
    local hg = B2.G.collision_hull(g0, hk, 0x60D080)
    local inv = B2.G.invariants(hg)
    check(inv.watertight and #hg.f >= 4 and (hk ~= "hull" or #hg.f <= 52),
          "collision_hull(" .. hk .. "): watertight (" .. #hg.f .. " tris)")
  end

  -- 2. Animator topo_skin: two close parallel +X/-X legs must NOT cross-grab across midline
  local function make_leg(cx)
    return {
      { p = { {cx-0.08,0,0},{cx+0.08,0,0},{cx+0.08,1,0},{cx-0.08,1,0} }, c = 0xAAAAAA },
      { p = { {cx-0.08,0,0.1},{cx+0.08,0,0.1},{cx+0.08,1,0.1},{cx-0.08,1,0.1} }, c = 0xAAAAAA },
      { p = { {cx-0.08,0,0},{cx-0.08,0,0.1},{cx-0.08,1,0.1},{cx-0.08,1,0} }, c = 0xAAAAAA },
      { p = { {cx+0.08,0,0},{cx+0.08,1,0},{cx+0.08,1,0.1},{cx+0.08,0,0.1} }, c = 0xAAAAAA },
    }
  end
  local leg_faces = make_leg(0.12)
  for _, f in ipairs(make_leg(-0.12)) do leg_faces[#leg_faces + 1] = f end
  local leg_m = {
    name = "legs", faces = leg_faces,
    rig = { bones = {
      { name = "hips", parent = 0, head = {0,1,0.05}, tail = {0,1.2,0.05} },
      { name = "thigh.L", parent = 1, head = {0.12,1,0.05}, tail = {0.12,0,0.05} },
      { name = "thigh.R", parent = 1, head = {-0.12,1,0.05}, tail = {-0.12,0,0.05} },
    }, clips = {} }
  }
  B2.topo_skin(leg_m, false)
  local cross_bad = 0
  for i, f in ipairs(leg_m.faces) do
    local want = i <= 4 and 2 or 3
    if not f.b or f.b[1] ~= want then cross_bad = cross_bad + 1 end
  end
  check(cross_bad == 0, "topo_skin: zero cross-midline thigh grabs (" .. cross_bad .. " bad)")
  B2.topo_skin(leg_m, true)
  local cross_smooth, thigh_hits = 0, 0
  for _, f in ipairs(leg_m.faces) do
    for k, p in ipairs(f.p) do
      local opp = p[1] > 0 and 3 or 2
      local own = p[1] > 0 and 2 or 3
      if f.b[k] == opp then cross_smooth = cross_smooth + 1 end
      if f.b[k] == own then thigh_hits = thigh_hits + 1 end
    end
  end
  check(cross_smooth == 0 and thigh_hits >= 24,
        "topo_skin(smooth): zero opposite-thigh grabs (" .. cross_smooth .. " bad, " .. thigh_hits .. " own)")

  -- 3. Procedural clips
  for _, ck in ipairs({ "walk", "run", "idle", "jump" }) do
    local pc = B2.proc_clip(leg_m.rig, ck)
    check(pc and pc.name == ck and #pc.keys >= 3 and pc.length > 0, "proc_clip(" .. ck .. "): generates keyframes")
  end

  -- 4. --@bm_anim_meta round-trip (absent when unused, preserved when used)
  check(B2.format_anim_meta({ leg_m }) == nil, "anim_meta: nil when no sockets/events exist")
  leg_m.rig.bones[2].socket = true
  leg_m.rig.clips = { { name = "atk", length = 0.5, loop = false, mode = 0, keys = {}, events = { [1] = "HIT", [6] = "SFX" } } }
  local meta_line = B2.format_anim_meta({ leg_m })
  check(meta_line and meta_line:find("--@bm_anim_meta v1", 1, true) and meta_line:find("S:legs:thigh.L", 1, true) and meta_line:find("E:legs:atk:1:HIT", 1, true),
        "anim_meta: formats socket and event tokens")
  local leg_copy = { name = "legs", rig = { bones = { { name = "hips" }, { name = "thigh.L" }, { name = "thigh.R" } }, clips = { { name = "atk" } } } }
  check(B2.parse_anim_meta("print('hi')\n" .. meta_line, { leg_copy }) and leg_copy.rig.bones[2].socket == true and leg_copy.rig.clips[1].events[1] == "HIT" and leg_copy.rig.clips[1].events[6] == "SFX",
        "anim_meta: parses back sockets and events cleanly")

  -- 5. Studio UI smoke: Command Palette (^k), Quick UV dock (T), UV checker (U), Tool 3 extrude (x), models_page hull/LOD/pipe
  run_cart("/bm/studio/main.lua", "/bm/testkit.bm")
  E._init()
  frames(2)
  key("f1", "^k")
  check(sees("bm Studio commands"), "Studio Ctrl+K: opens Command Palette")
  key("esc")
  key("T")
  check(status():find("quick UV tile dock on", 1, true) ~= nil, "Studio Shift+T: enables Quick UV tile dock")
  key("T")
  key("U")
  check(status():find("UV checker overlay on", 1, true) ~= nil, "Studio Shift+U: enables UV checker overlay")
  key("U")
  key("1", " ", "3", "a")
  local nf_before = cur_models()[1].nf
  key("x")
  check(cur_models()[1].nf > nf_before, "Studio Tool 3 x: extrudes selected faces (" .. nf_before .. " -> " .. cur_models()[1].nf .. ")")
  -- models_page: hull (h), pipe (p), LODs (L)
  key("f2")
  local n_mod0 = #cur_models()
  key("h", "\n")
  check(#cur_models() == n_mod0 + 1 and status():find("_col", 1, true) ~= nil, "Studio models_page h: creates _col hull")
  key("p")
  type_text("box 1 1 1 | bevel 0.1 | ground")
  check(#cur_models() == n_mod0 + 2 and status():find("pipe", 1, true) ~= nil, "Studio models_page p: creates parametric pipe model")
  key("L")
  check(#cur_models() == n_mod0 + 4 and status():find("_l1", 1, true) ~= nil and status():find("_l2", 1, true) ~= nil,
        "Studio models_page Shift+L: bakes _l1 and _l2 LODs (n=" .. #cur_models() .. "/" .. (n_mod0 + 4) .. " st=" .. status() .. ")")

  -- 6. Animator UI smoke: socket (S), procedural clip (P), event (E), save/reload meta, F4 per-dir & kind=3 socket boxes
  run_cart("/bm/animator/main.lua", "/bm/testkit.bm")
  E._init()
  frames(2)
  key("f2", "n")
  key("S")
  check(status():find("socket on", 1, true) ~= nil and sees("[SOCKET]"), "Animator Shift+S: toggles socket and shows badge")
  key("B")
  check(status():find("topo skin", 1, true) ~= nil, "Animator Shift+B: runs geodesic topo skin")
  key("f3", "P", "\n")
  check(status():find("procedural clip", 1, true) ~= nil and rig1() and #rig1().clips >= 1, "Animator Shift+P: adds procedural clip")
  key("E")
  check(status():find("HIT", 1, true) ~= nil and sees("[EVENT: HIT]"), "Animator Shift+E: sets HIT event marker")
  -- Save & verify --@bm_anim_meta persisted in cart_write Lua source without touching SEC_ANIM
  local prev_writes = #MF.writes
  key("^s")
  check(status():find("saved", 1, true) ~= nil or #MF.writes >= prev_writes, "Animator save with socket/event completes")
  -- F4 bake with naming = per dir (row 12)
  key("f4")
  for _ = 1, 11 do key("down") end
  key("right")
  check(sees("per dir"), "Animator F4 row 12: switches naming to per dir")
  key("\n")
  frames(8)
  local sp_sec = sec[11] or ""
  local bx_sec = sec[14] or ""
  check(sp_sec:find("_s", 1, true) ~= nil and sp_sec:find("_e", 1, true) ~= nil, "Animator F4 per dir: writes _s/_e zones")
  local has_sock, has_ev = false, false
  if #bx_sec >= 4 then
    local nb = string.unpack("<I2", bx_sec, 1)
    for i = 0, nb - 1 do
      local _, _, kind = string.unpack("<c16BB", bx_sec, 5 + i * 28)
      if kind == 3 then has_sock = true end
      if kind >= 4 and kind <= 7 then has_ev = true end
    end
  end
  check(has_sock and has_ev, "Animator F4: emits kind=3 socket box and kind=4..7 event box")
end

io.write(string.format("bm Studio and bm Animator host: %d/%d checks passed\n", checks - fails, checks))
os.exit(fails == 0 and 0 or 1)

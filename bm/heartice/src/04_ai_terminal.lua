-- 04_ai_terminal.lua: 2400-baud Retro CRT AI Terminal (real ai_ask + offline PROMETHEUS-7 core)

AI_TERM = {
  presets = {
    "Analizza il capitolo attuale e dammi un indizio tattico.",
    "Come ottengo il codice PROMETHEUS in Assembly 68000?",
    "Spiega il ruolo del Cuore di Volent e di Gaia.",
    "Quali chip vintage servono per hackerare Oymyakon K-7?",
  },
  preset_idx = 1,
  req_id = nil,
  busy = false,
  full_reply = "PROMETHEUS-7 [NODO PRE-COLLASSO] PRONTO.\nSeleziona una query o premi [T] per scrivere da tastiera.",
  shown_chars = 999,
  baud_timer = 0,
  typing = false,
  input_buf = "",
  online_mode = false,
}

local function offline_ai_answer(prompt)
  local p = string.lower(prompt)
  local ch = BOOK[G.chapter]
  if string.find(p, "68000") or string.find(p, "prometheus") or string.find(p, "assembly") then
    return "PROMETHEUS-7 [OFFLINE]: Per l'uplink 68000 (Cap. 417) imposta SR = #$2700 (Supervisor Mode) e carica D0 = #$47414941 ('GAIA'). Richiede CPU 68000 (Deposito 0-K, Cap. 402) e 512 KB SIMM (Cap. 406)."
  elseif string.find(p, "oymyakon") or string.find(p, "k%-7") or string.find(p, "basic") then
    return "PROMETHEUS-7 [OFFLINE]: La Torre K-7 trasmette a 2400 baud su portante Bell 2125 Hz. Modifica GAIA_DEMOD.BAS in [2] Rig & Soft: gira anche su un modesto MOS 6502 con 16 KB!"
  elseif string.find(p, "cuore") or string.find(p, "gaia") or string.find(p, "volent") then
    return "PROMETHEUS-7 [OFFLINE]: Gaia e' una rete orbitale di controllo climatico del XXIII secolo. Il Cuore di Volent a Du-En ne e' il catalizzatore. Con la chiave PROMETHEUS puoi riprogrammare Gaia al Cap. 398."
  else
    local area = ch and ch.area or "Distese"
    local title = ch and ch.title or "Sconosciuto"
    return string.format(
      "PROMETHEUS-7 [OFFLINE]: Sei al Cap. %d (%s - %s). Vita: %d/20, Scads: %d. Consiglio: esplora i nodi rossi (0-K, Vostok-9, K-7) per recuperare 68000, 512KB RAM e modem 2400b.",
      G.chapter, area, title, G.hp, G.scads
    )
  end
end

function ai_term_send(prompt)
  if AI_TERM.busy then return end
  local info = ai_info and ai_info()
  if info and info.ready and ai_ask then
    AI_TERM.online_mode = true
    local ch = BOOK[G.chapter]
    local sys = "Sei PROMETHEUS-7, un'AI pre-Collasso su terminale CRT retro-cyberpunk nell'universo di Heart of Ice (Dave Morris). Rispondi in italiano conciso (max 3 frasi). Capitolo attuale: " .. tostring(G.chapter) .. " (" .. (ch and ch.title or "") .. ")."
    local id, err = ai_ask({ { role = "user", content = prompt } }, { system = sys, max_tokens = 220 })
    if id then
      AI_TERM.req_id = id
      AI_TERM.busy = true
      AI_TERM.full_reply = "CONNESSIONE PORTANTE IN CORSO..."
      AI_TERM.shown_chars = #AI_TERM.full_reply
      return
    end
  end
  -- Fallback offline retro-LLM
  AI_TERM.online_mode = false
  AI_TERM.full_reply = offline_ai_answer(prompt)
  AI_TERM.shown_chars = 0
  sfx_beep(760, 50)
end

function ai_term_update()
  -- Poll active cloud AI request if any
  if AI_TERM.req_id then
    local st = web_poll(AI_TERM.req_id)
    if st == "done" or st == "error" then
      local txt, info = ai_reply(AI_TERM.req_id)
      web_cancel(AI_TERM.req_id)
      AI_TERM.req_id = nil
      AI_TERM.busy = false
      if txt then
        AI_TERM.full_reply = "PROMETHEUS-7 [CLOUD]: " .. txt
      else
        AI_TERM.full_reply = offline_ai_answer(AI_TERM.presets[AI_TERM.preset_idx]) .. "\n(Fallback offline: " .. tostring(info) .. ")"
      end
      AI_TERM.shown_chars = 0
      sfx_beep(880, 60)
    end
    return
  end

  -- Baud-rate streaming animation
  if AI_TERM.shown_chars < #AI_TERM.full_reply then
    local comm = HW_PARTS[G.rig.comm]
    local step = (comm and comm.baud >= 2400) and 4 or 2
    AI_TERM.shown_chars = math.min(#AI_TERM.full_reply, AI_TERM.shown_chars + step)
  end

  if AI_TERM.typing then
    for _, k in ipairs(KEYS_QUEUE) do
      if k == "esc" then
        AI_TERM.typing = false
        return
      elseif k == "\n" then
        if #AI_TERM.input_buf > 0 then
          local q = AI_TERM.input_buf
          AI_TERM.input_buf = ""
          AI_TERM.typing = false
          ai_term_send(q)
        end
        return
      elseif k == "\b" then
        if #AI_TERM.input_buf > 0 then
          AI_TERM.input_buf = string.sub(AI_TERM.input_buf, 1, #AI_TERM.input_buf - 1)
        end
      elseif #k == 1 and string.byte(k) >= 32 and string.byte(k) < 127 and #AI_TERM.input_buf < 80 then
        AI_TERM.input_buf = AI_TERM.input_buf .. k
      end
    end
    return
  end

  if act_up() then
    AI_TERM.preset_idx = ((AI_TERM.preset_idx - 2) % #AI_TERM.presets) + 1
    sfx_beep(420, 20)
  elseif act_down() then
    AI_TERM.preset_idx = (AI_TERM.preset_idx % #AI_TERM.presets) + 1
    sfx_beep(420, 20)
  elseif act_ok() then
    ai_term_send(AI_TERM.presets[AI_TERM.preset_idx])
  elseif k_hit("t") or btnp("x") then
    AI_TERM.typing = true
    sfx_beep(600, 30)
  end
end

function ai_term_draw()
  font("6x12")
  draw_panel(8, 34, 624, 298, COL.BLACK, COL.GREEN)
  local comm = HW_PARTS[G.rig.comm]
  local info = ai_info and ai_info()
  local status = (info and info.ready) and "CLOUD AI PRONTA" or "CORE OFFLINE (PROMETHEUS-7)"
  print("TERMINALE AI // " .. status .. " // MODEM: " .. (comm and comm.name or "?"), 18, 42, COL.GREEN)

  -- Presets
  for i, q in ipairs(AI_TERM.presets) do
    local y = 62 + (i - 1) * 18
    local sel = (not AI_TERM.typing and AI_TERM.preset_idx == i)
    if sel then rectfill(16, y - 2, 606, 15, COL.DIM_GREEN) end
    print((sel and "> " or "  ") .. q, 20, y, sel and COL.ICE_WHITE or COL.GREEN)
  end

  -- Custom prompt line
  rectfill(16, 138, 606, 20, COL.VOID)
  rect(16, 138, 606, 20, AI_TERM.typing and COL.AMBER or COL.DIM_GREEN)
  local cur = (AI_TERM.typing and (math.floor(frame_cnt / 20) % 2 == 0)) and "_" or ""
  print("[T] Prompt manuale: " .. AI_TERM.input_buf .. cur, 22, 142, AI_TERM.typing and COL.AMBER or COL.MIST)

  -- CRT Output window
  rectfill(16, 166, 606, 156, COL.VOID)
  rect(16, 166, 606, 156, COL.GREEN)
  local sub = string.sub(AI_TERM.full_reply, 1, AI_TERM.shown_chars)
  print_wrapped(sub, 24, 174, 590, COL.AMBER)
end

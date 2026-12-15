-- 01_data_hw.lua: Vintage salvaged hardware, software IDE scripts, and AI node lore

HW_PARTS = {
  -- CPUs (nessuna manifattura moderna: tutto recuperato da rottami pre-Collasso)
  cpu_6502 = {
    id = "cpu_6502", slot = "cpu", icon = 0,
    name = "MOS 6502 (1 MHz)",
    desc = "8-bit recuperato da un terminale Apple II corroso. Bus 16-bit, zero protezioni.",
    tier = 1, mhz = 1, bits = 8,
  },
  cpu_z80 = {
    id = "cpu_z80", slot = "cpu", icon = 2,
    name = "Zilog Z80A (4 MHz)",
    desc = "Estratto da un vecchio controller industriale di Oymyakon. Ottimo per I/O seriale.",
    tier = 2, mhz = 4, bits = 8,
  },
  cpu_68000 = {
    id = "cpu_68000", slot = "cpu", icon = 1,
    name = "Motorola 68000 (8 MHz)",
    desc = "16/32-bit intatto, dissaldato da una workstation Sun-1 sepolta nel ghiaccio.",
    tier = 3, mhz = 8, bits = 16,
  },

  -- RAM
  ram_16k = {
    id = "ram_16k", slot = "ram", icon = 3,
    name = "16 KB SRAM (recupero)",
    desc = "Otto chip statici su basetta millefori. Sufficiente per BASIC e piccoli routine ASM.",
    kb = 16,
  },
  ram_64k = {
    id = "ram_64k", slot = "ram", icon = 3,
    name = "64 KB DRAM (8x 4164)",
    desc = "Banco riparato con ponticelli in rame. Permette compilazione Small-C.",
    kb = 64,
  },
  ram_512k = {
    id = "ram_512k", slot = "ram", icon = 4,
    name = "512 KB SIMM (ossidata)",
    desc = "Modulo 30-pin pulito con alcol isopropilico. Regge buffer AI e decodifica telemetria.",
    kb = 512,
  },

  -- Storage / ROM
  rom_cass = {
    id = "rom_cass", slot = "rom", icon = 5,
    name = "Registratore Cassette",
    desc = "Nastro magnetico 1200 baud. Lento ma immune al gelo estremo.",
    tier = 1,
  },
  rom_floppy = {
    id = "rom_floppy", slot = "rom", icon = 5,
    name = "Floppy 5.25\" Shugart",
    desc = "Testina riallineata a mano. Legge dischetti bootleg di Vostok-9.",
    tier = 2,
  },
  rom_eprom = {
    id = "rom_eprom", slot = "rom", icon = 6,
    name = "UV-EPROM 27C256",
    desc = "Memoria con finestra al quarzo. Cancellabile con luce UV, ideale per patch firmware.",
    tier = 3,
  },

  -- Comms
  comm_none = {
    id = "comm_none", slot = "comm", icon = 7,
    name = "Nessun Modem",
    desc = "Solo bus locale. Nessun accesso a linee telefoniche o nodi radio.",
    baud = 0,
  },
  comm_acoust = {
    id = "comm_acoust", slot = "comm", icon = 7,
    name = "Accoppiatore 300 baud",
    desc = "Coppe in gomma per cornette telefoniche d'epoca. Fischio portante a 1270 Hz.",
    baud = 300,
  },
  comm_rs232 = {
    id = "comm_rs232", slot = "comm", icon = 7,
    name = "Modem RS-232 (2400b)",
    desc = "Hayes-compatibile recuperato. Puo' interrogare nodi AI sopravvissuti.",
    baud = 2400,
  },
  comm_tnc = {
    id = "comm_tnc", slot = "comm", icon = 7,
    name = "Packet Radio TNC",
    desc = "Ricetrasmettitore AX.25 modificato. Aggancia i ripetitori di Gaia e Vostok-9.",
    baud = 9600,
  },
}

-- Software programs that can be edited/patched and compiled to hack targets
SCRIPTS = {
  {
    id = "cryo_asm",
    title = "CRYO_UNLOCK.ASM",
    lang = "ASM 6502",
    target = "Serratura Crio-Vault 0-K (Cap. 403)",
    req_cpu = 1, req_ram = 16,
    codeword = "CRYO_OPEN",
    desc = "Bypassa il rele' elettromagnetico del Bunker 0-K saturando il registro $D020.",
    lines = {
      "; 6502 - Sblocco Porta Bunker 0-K",
      "ORG  $C000",
      "LDA  #$00      ; [PATCH 1] Carica codice impulso",
      "STA  $D020     ; Scrivi su porta rele'",
      "LDX  #$0F      ; [PATCH 2] Ritardo watchdog",
      "LOOP: DEX",
      "BNE  LOOP",
      "JMP  $FCE2     ; Esegui sblocco",
    },
    patches = {
      { line = 3, label = "Impulso $D020", opts = { "LDA  #$00", "LDA  #$A9", "LDA  #$FF" }, correct = 2 },
      { line = 5, label = "Timer Watchdog", opts = { "LDX  #$0F", "LDX  #$40", "LDX  #$FF" }, correct = 3 },
    },
    hint = "Il rele' richiede il byte di handshake #$A9 e il ritardo massimo #$FF per evitare il reset.",
  },
  {
    id = "clinic_c",
    title = "KIROV_MED.C",
    lang = "Small-C",
    target = "Terminale Medico Vostok-9 (Cap. 409)",
    req_cpu = 2, req_ram = 64,
    codeword = "KIROV_ALLY",
    desc = "Riallinea il bus IRQ del dosatore di ossigeno nella clinica di Doc Kirov.",
    lines = {
      "/* Small-C (Z80/68K) - Patch Clinica */",
      "#define PORT_O2 0xFF04",
      "main() {",
      "  int irq_mask = 0x00; /* [PATCH 1] */",
      "  int flow_rate = 10;  /* [PATCH 2] */",
      "  outp(PORT_O2, irq_mask | flow_rate);",
      "  return 1;",
      "}",
    },
    patches = {
      { line = 4, label = "Maschera IRQ", opts = { "int irq_mask = 0x00;", "int irq_mask = 0x80;", "int irq_mask = 0x1F;" }, correct = 2 },
      { line = 5, label = "Flusso O2 (L/m)", opts = { "int flow_rate = 10;", "int flow_rate = 42;", "int flow_rate = 99;" }, correct = 2 },
    },
    hint = "Il bit 7 (0x80) abilita l'IRQ della valvola; il flusso sicuro per l'uomo e' 42.",
  },
  {
    id = "gaia_bas",
    title = "GAIA_DEMOD.BAS",
    lang = "BASIC V2",
    target = "Ripetitore Oymyakon K-7 (Cap. 414)",
    req_cpu = 1, req_ram = 16,
    codeword = "GAIA_KEY",
    desc = "Demodula la portante orbitale di Gaia per estrarre le coordinate di Du-En.",
    lines = {
      "10 REM DEMODULATORE TELEMETRIA GAIA",
      "20 POKE 53281, 0 : PRINT \"SCAN...\"",
      "30 BAUD = 300   : REM [PATCH 1]",
      "40 FREQ = 1200  : REM [PATCH 2]",
      "50 IF BAUD=2400 AND FREQ=2125 THEN GOTO 80",
      "60 PRINT \"ERRORE PORTANTE\" : END",
      "80 PRINT \"OK: DU-EN CORRIDOIO SUD\"",
    },
    patches = {
      { line = 3, label = "Velocita' Baud", opts = { "30 BAUD = 300", "30 BAUD = 1200", "30 BAUD = 2400" }, correct = 3 },
      { line = 4, label = "Frequenza Bell", opts = { "40 FREQ = 1200", "40 FREQ = 2125", "40 FREQ = 440" }, correct = 2 },
    },
    hint = "Leggi la riga 50 del listato BASIC: servono BAUD=2400 e FREQ=2125!",
  },
  {
    id = "oracle_68k",
    title = "PROMETHEUS.S",
    lang = "ASM 68000",
    target = "Uplink AI Pre-Collasso (Cap. 417)",
    req_cpu = 3, req_ram = 512,
    codeword = "PROMETHEUS",
    desc = "Sblocca il supervisor mode sul mainframe 68000 per interrogare l'AI Prometheus-7.",
    lines = {
      "* Motorola 68000 Assembly - Uplink",
      "        ORG     $001000",
      "        MOVE.W  #$0000,SR   ; [PATCH 1] Supervisor",
      "        LEA     $E00000,A0  ; Indirizzo Modem",
      "        MOVE.L  #$414900,D0 ; [PATCH 2] Magic AI",
      "        TRAP    #15         ; Chiama Kernel",
      "        RTS",
    },
    patches = {
      { line = 3, label = "Status Register", opts = { "MOVE.W  #$0000,SR", "MOVE.W  #$2700,SR", "MOVE.W  #$0700,SR" }, correct = 2 },
      { line = 5, label = "Magic Token AI", opts = { "MOVE.L  #$414900,D0", "MOVE.L  #$47414941,D0", "MOVE.L  #$DEADBEEF,D0" }, correct = 2 },
    },
    hint = "Sul 68000 #$2700 imposta Supervisor + Interrupt Mask; 'GAIA' in ASCII hex e' $47414941.",
  },
}

SKILLS_CATALOG = {
  { id = "combat",  name = "Combattimento", desc = "Lotta corpo a corpo e armi bianche." },
  { id = "shoot",   name = "Armi da Fuoco", desc = "Precisione con pistole e fucili." },
  { id = "cyber",   name = "Cibernetica",   desc = "Hardware 6502/68000, saldatura e hacking." },
  { id = "surv",    name = "Sopravvivenza", desc = "Resistenza al gelo e orientamento." },
  { id = "rogue",   name = "Furtivita'",    desc = "Muoversi nell'ombra e scassinare." },
  { id = "cunning", name = "Astuzia",       desc = "Mercanteggiare, bluff e contatti." },
  { id = "pilot",   name = "Pilotaggio",    desc = "Slitte a reazione e veicoli polari." },
  { id = "psi",     name = "Psionica",      desc = "Percezione anomala e risonanza." },
}

ITEMS_INFO = {
  medkit  = { name = "Kit Medico",      icon = 8,  desc = "Ripristina +8 Punti Vita." },
  pistol  = { name = "Pistola a Proiettili", icon = 9, desc = "Arma da fuoco affidabile." },
  solder  = { name = "Saldatore & Tester", icon = 10, desc = "Ripara piste e chip recuperati." },
  keycard = { name = "Scheda Magnetica 0-K", icon = 11, desc = "Accesso ai livelli inferiori." },
  flare   = { name = "Razzo Segnalazione", icon = 12, desc = "Luce e calore d'emergenza." },
}

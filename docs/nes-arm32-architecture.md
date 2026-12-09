# Nota Architetturale: Giochi Nativi ARM32 in Stile NES su Kernel `bm` (Pi Zero W)

Questa nota analizza come è strutturato il kernel bare-metal **`bm`** per sviluppare giochi nativi in **C + Assembly ARMv6 (ARM1176JZF-S)** in stile NES (come il port nativo 1:1 di *Super Mario Bros.*), confrontando:
1. L'architettura di `bm` e il modello **Native Software PPU**
2. I vincoli imposti per restare fedeli alle capacità tecniche di un NES
3. I limiti reali dell'hardware Pi Zero W / `bm` rispetto a una PPU 2C02 dedicata
4. Gli accorgimenti legittimi su Pi Zero per massimizzare velocità e pulizia **senza superare ciò che un vero NES può fare**

---

## 1. Architettura di `bm` per Giochi Nativi ARM32 (stile NES)

Su `bm` il gioco viene compilato direttamente dentro il kernel (`build/kernel.img`) ed eseguito a 1 GHz in bare-metal su ARM1176JZF-S (senza Linux, senza OS intermedio e senza emulazione 6502):

- **Ingresso e Menu**: il launcher nel menu **Games** ([carts.c](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/carts.c)) o il comando da shell `:nesppu` ([monitor.c](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/monitor.c)) passano direttamente il puntatore al framebuffer HDMI `framebuffer_t *fb`.
- **Loop deterministico a 60 Hz**: [nes_ppu.c](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_ppu.c) usa il timer hardware a 1 MHz (`timer_ticks()`) per scandire frame da `16667` microsecondi (~60 Hz).
- **Native Software PPU** ([nes_ppu.h](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_ppu.h)): invece di emulare i registri seriali `$2000-$2007` della PPU 2C02, la grafica vive in struct C dirette:
  - `nametable[2][960]`: 2 nametable da `32×30` tile (vertical mirroring, come SMB1)
  - `attr[2][64]`: attribute table (2 bit di palette per ogni blocco `2×2` tile)
  - `pal_bg[4][4]` e `pal_sp[4][4]`: indici nella palette master `nes_master_pal[64]`
  - `oam[64]`: 64 sprite OAM (`y, tile, attr, x`)
  - `scroll_x` e `split_y`: scroll orizzontale e split-screen hardware-free per la status bar
- **Hot-path in Assembly ARMv6** ([nes_ppu_asm.S](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_ppu_asm.S)): le routine critiche (blit tile `8×8`, span per scroll fine, fisica `24.8` fixed-point, collisioni AABB e clear OAM) sono scritte in ARMv6 A32 sfruttando i 16 registri a 32 bit, l'indirizzamento post-indicizzato (`[r2], #1`, `[r7], #2`) e l'esecuzione condizionale (`MOVGT`, `RSBLT`).
- **Dati estratti 1:1 dalla ROM**: livelli, metatile, nemici e musiche sono memorizzati in `const` array in RAM/flash ([nes_smb_data.h](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_smb_data.h), [nes_smb_music.h](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_smb_music.h)), decodificati in [nes_level.c](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_level.c) e gestiti in [nes_entities.c](file:///c:/Users/ROCKET/Documents/GitHub/bm/core/src/kernel/nes_entities.c).

---

## 2. Vincoli imposti per operare tecnicamente come un NES

Per garantire che il gioco resti autenticamente "in stile NES" e non degeneri in un gioco moderno a 16/32-bit travestito da pixel art, si impongono i limiti della macchina originale:

| Risorsa / Parametro | Limite NES (NROM-256) | Applicazione su `bm` |
|---|---|---|
| **Risoluzione** | `256 × 240` px (`32 × 30` tile) | `NES_SCREEN_W = 256`, `NES_SCREEN_H = 240` |
| **Pattern Table (CHR)** | `512` tile `8×8` (256 BG + 256 SP), 2bpp (4 colori per tile) | `nes_chr_tiles[512][64]` con indici `0..3` |
| **Colori per tile** | 3 colori + 1 trasparenza (`0` = sfondo universale) | `pal_bg[4][4]`, `pal_sp[4][4]` da `nes_master_pal[64]` |
| **Attribute granularity** | 1 palette ogni `16×16` px (quadrante `2×2` tile) | `attr[2][64]` identica al layout NES |
| **OAM Sprites** | Massimo `64` sprite contemporanei | `nes_oam_entry_t oam[64]` |
| **Nametable** | 2 schermi (`512 × 240` px) in mirroring verticale | `nametable[2][960]` con streaming colonna per colonna |
| **Spawning entità** | Attivazione solo all'ingresso nella finestra camera | Flag `spawned` attivato a `cam_x + 272` |
| **Audio** | 2 Pulse + 1 Triangle + 1 Noise (+ DPCM) | Sequencer a frame su `audio_note()` con le tracce PRG-ROM |

---

## 3. Limiti tecnici reali di `bm` / Pi Zero W rispetto a un NES

Anche se l'ARM1176 @ 1 GHz è ordini di grandezza più veloce di un 6502 @ 1.79 MHz, ci sono differenze architetturali importanti:

1. **Assenza di PPU hardware scanline-driven**:
   - Sul NES, la 2C02 disegna BG e sprite in hardware mentre il fascio video scansiona la TV; alla CPU costa `0` cicli disegnare `256×240` pixel.
   - Su Pi Zero W, `nes_ppu_render_frame()` deve comporre via software tutti i `61.440` pixel RGB565 in RAM ogni frame (`120 KB`/frame) e copiarli sul framebuffer HDMI (`blit_rgb565_to_fb`).
2. **Assenza di registro hardware di scrolling e Sprite 0 Hit**:
   - La 2C02 ha latch interni (`$2005`, `$2006`) e un comparatore hardware per lo **Sprite 0 Hit** (usato da SMB1 per tenere ferma la status bar in alto mentre il livello scorre sotto).
   - Su `bm` il software compositor deve gestire esplicitamente `split_y` e lo span fine (`scroll_x % 8`) su ogni riga.
3. **Niente APU 2A03 hardware (sweep, envelope, DPCM)**:
   - Su `bm` l'audio passa per `audio_note(ch, hz, ms, wave, vol)`: non abbiamo i registri hardware di hardware frequency sweep o il campionamento DPCM 1-bit nativo del 2A03, quindi gli effetti sonori complessi vanno pilotati frame-per-frame dal codice C.
4. **Polling vs NMI**:
   - Sul NES, il VBlank genera un interrupt hardware (`NMI`) sincronizzato al TV. Su `bm` il loop usa polling del timer a 1 MHz (`while ((timer_ticks() - t0) < 16667u)`), quindi tutto il calcolo + rendering + blit deve stare comodamente sotto i `16.6 ms` per non perdere frame.

---

## 4. Accorgimenti su Pi Zero dentro i limiti di un vero NES

Questi accorgimenti sfruttano l'architettura ARMv6 e la RAM di `bm` per rendere il codice **più pulito, deterministico e veloce**, senza mai produrre risultati grafici o di gameplay impossibili su un vero NES:

1. **Pre-decodifica CHR-ROM 2bpp → byte lineari (`nes_chr.h`)**:
   - Sul NES i 2 bitplane di un tile `8×8` sono separati di 8 byte. Su ARM li pre-decodifichiamo in 64 byte (`0..3`), così `nes_asm_draw_bg_tile_8x8` legge 1 pixel con una sola istruzione `LDRB r6, [r2], #1` senza shift/maschere bitplane a runtime. *Risultato visivo identico al NES.*
2. **`split_y` al posto dello Sprite 0 Hit**:
   - Invece di sprecare lo slot `oam[0]` e fare busy-wait sul bit 6 di `$2002` alla scanline 32, `ppu.split_y = 32` applica `scroll = 0` sopra `y = 32` e `scroll = ppu.scroll_x` sotto. *Risultato visivo identico a SMB1 su NES.*
3. **Decodifica dell'intera area in RAM (`grid[13][256]`)**:
   - Il 6502 decodifica una colonna per volta perché ha solo 2 KB di RAM. Su `bm` decodifichiamo l'area compressa (`~100 byte`) una volta sola all'avvio dello stage in `6.5 KB` (`grid` + `meta`), mantenendo comunque lo streaming a colonne verso la nametable `2×32×30` per rispettare il mirroring verticale NES. *Comportamento identico al NES, codice molto più semplice.*
4. **Fixed-point 24.8 e istruzioni condizionali ARMv6**:
   - Sostituire le somme multi-byte `CLC / ADC` del 6502 con aritmetica 32-bit in registri (`r0..r3`) e clamp branchless (`CMP` + `MOVGT` / `MOVLT` in `nes_asm_player_apply_gravity` e `nes_asm_player_move_x`). La fisica resta identica al pixel/sub-pixel del NES, ma gira in poche decine di cicli.
5. **Post-indexed load/store e unrolling nei loop critici**:
   - Usare `ldrb ... [r2], #1` e `strh ... [r7], #2` per azzerare il costo di incremento dei puntatori durante il rendering software dei tile, e `strb r1, [r0], #4` in `nes_asm_clear_oam` per pulire i 64 sprite in un ciclo minimo.
6. **Palette lookup table RGB565 in stack/L1 cache**:
   - Convertire i 4 indici `pal_bg[p][0..3]` in `uint16_t pal4[4]` una sola volta per tile (o per riga di metatile) prima di chiamare l'assembly, così l'inner loop lavora interamente in cache L1 su `uint16_t`.
7. **Sfruttare i 32 KB/256 KB di dati senza mapper complessi**:
   - Anche restando nello spirito NROM-256 (32 KB PRG + 8 KB CHR), su `bm` possiamo tenere le tabelle di decompressione, gli atlanti di test e il debug HUD fuori dallo schermo `256×240` (es. il foglio CHR-ROM a destra sul framebuffer `640×360` di `bm`) per verificare visivamente ogni sprite e tile in tempo reale senza alterare il gioco NES.

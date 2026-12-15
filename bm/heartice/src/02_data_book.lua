-- 02_data_book.lua: Original Heart of Ice chapters + Red-numbered Retro-Cyberpunk Extension

BOOK_ORDER = {
  -- Originali (numeri bianco/ciano)
  1, 8, 12, 19, 24, 37, 42, 55, 68, 84, 102, 115, 134, 150, 178, 200, 245, 301, 350, 398, 400,
  -- Estensione Retro-Cyberpunk (numeri ROSSI)
  401, 402, 403, 404, 405, 406, 407, 408, 409, 410, 411, 412, 413, 414, 415, 416, 417, 418,
}

BOOK = {
  -- ==========================================
  -- CAPITOLI ORIGINALI (ext = false)
  -- ==========================================
  [1] = {
    id = 1, ext = false, area = "New Hope", scene = "wastes",
    title = "Il Messaggio di Gaia",
    text = "Ventitreesimo secolo. La Terra e' sepolta sotto un'era glaciale eterna, causata dal satellite climatico impazzito Gaia. All'improvviso, ogni radio gracchiante di New Hope trasmette un segnale orbitale: il Cuore di Volent giace tra le rovine di Du-En. Chi lo raggiungera' potra' riscrivere la realta'.\n\nControlli il tuo cyber-deck portatile assemblato con un vecchio 6502 recuperato e 16 KB di SRAM. Nessuna fabbrica produce piu' chip da decenni: cio' che trovi tra i ghiacci e' tutto cio' che hai.",
    choices = {
      { label = "Entra al Frostbite Bar per cercare indizi e ingaggi", to = 8 },
      { label = "Esplora la periferia ghiacciata verso il Deposito 0-K", to = 401 },
      { label = "Parti subito verso le Distese Polari con la slitta", to = 24 },
    },
  },

  [8] = {
    id = 8, ext = false, area = "New Hope", scene = "bazaar",
    title = "Il Frostbite Bar",
    text = "Il fumo di tabacco sintetico e ozono riempie il locale. Al bancone siede Balthus, un mercenario dalla mascella d'acciaio, che studia una mappa sbiadita di Du-En. Un vecchio tecnico armeggia con un accoppiatore acustico vicino alla stufa.",
    choices = {
      { label = "Avvicinati a Balthus per stringere una tregua", to = 12 },
      { label = "Usa Astuzia per carpire informazioni al mercante", to = 19, req_skill = "cunning" },
      { label = "Parla con il tecnico dei nodi sotterranei di Vostok-9", to = 407 },
      { label = "Esci nella tormenta verso i Ghiacci", to = 24 },
    },
  },

  [12] = {
    id = 12, ext = false, area = "New Hope", scene = "bazaar",
    title = "Il Patto con Balthus",
    text = "Balthus ti squadra con sospetto, poi annuisce. 'La strada per Du-En e' piena di predoni e droni impazziti di Gaia. Ti lascio passare per il Passo Nord, ma se ci incontriamo al Cratere, sara' ognuno per se'.' Ti lancia 10 scads per le scorte.",
    on_enter = { scads = 10, add_code = "BALTHUS_MET" },
    choices = {
      { label = "Accetta e dirigiti verso le Distese Polari", to = 24 },
      { label = "Devi'a verso il Deposito Silicio di Anchorage", to = 401 },
    },
  },

  [19] = {
    id = 19, ext = false, area = "New Hope", scene = "bazaar",
    title = "Sussurri al Bancone",
    text = "Offri da bere al mercante e scopri che una carovana e' precipitata vicino a un vecchio bunker pre-Collasso. 'C'e' roba buona la' sotto: schede con chip Motorola 68000 intatti e un kit di saldatura.' Ti segna le coordinate sul terminale.",
    on_enter = { add_item = "solder", add_code = "BUNKER_MAP" },
    choices = {
      { label = "Segui la mappa verso il Deposito Silicio 0-K", to = 401 },
      { label = "Torna sulla rotta principale delle Distese", to = 24 },
    },
  },

  [24] = {
    id = 24, ext = false, area = "Distese Polari", scene = "wastes",
    title = "Le Distese di Ghiaccio",
    text = "Il vento ulula a sessanta nodi sotto un'aurora verde smeraldo. Le torri dell'autostrada pre-Collasso spuntano come scheletri dalla neve. In lontananza vedi una pattuglia di razziatori e, piu' a est, l'antenna della Torre K-7.",
    choices = {
      { label = "Usa Sopravvivenza per aggirare i razziatori nel canyon", to = 37, req_skill = "surv" },
      { label = "Affronta i razziatori sulla cresta", to = 42 },
      { label = "Devi'a verso la Torre Ripetitrice di Oymyakon K-7", to = 412 },
      { label = "Prosegui verso la Stazione del Cratere", to = 68 },
    },
  },

  [37] = {
    id = 37, ext = false, area = "Distese Polari", scene = "wastes",
    title = "Il Passo Nascosto",
    text = "Leggi le increspature del ghiaccio e guidi la slitta lungo una fenditura riparata dal vento. Eviti l'imboscata senza sprecare un solo proiettile e trovi un kit medico abbandonato vicino a un relitto.",
    on_enter = { add_item = "medkit" },
    choices = {
      { label = "Raggiungi la Stazione del Cratere", to = 68 },
      { label = "Scendi nel Mercato Nero di Vostok-9", to = 407 },
    },
  },

  [42] = {
    id = 42, ext = false, area = "Distese Polari", scene = "combat",
    title = "Imboscata sulla Cresta",
    text = "Tre razziatori con visori termici incrinati sbucano dietro un pilone di cemento! Uno di loro alza una carabina arrugginita.",
    choices = {
      { label = "Usa Armi da Fuoco per abbattere il capobanda", to = 55, req_skill = "shoot", req_item = "pistol" },
      { label = "Usa Combattimento per disarmarli nel corpo a corpo", to = 55, req_skill = "combat" },
      { label = "Fuggi sotto il fuoco nemico (-4 Punti Vita)", to = 68, hp_delta = -4 },
    },
  },

  [55] = {
    id = 55, ext = false, area = "Distese Polari", scene = "combat",
    title = "Vittoria nella Bufera",
    text = "Con movimenti fulminei metti fuori combattimento gli assalitori. Tra i loro rottami recuperi 15 scads e una memoria RAM da 64 KB estratta da un vecchio terminale bancario.",
    on_enter = { scads = 15, add_part = "ram_64k" },
    choices = {
      { label = "Prosegui verso la Stazione del Cratere", to = 68 },
      { label = "Ispeziona la Torre K-7 di Oymyakon", to = 412 },
    },
  },

  [68] = {
    id = 68, ext = false, area = "Cratere", scene = "wastes",
    title = "La Stazione del Cratere",
    text = "Un enorme cratere d'impatto ospita i resti di una cupola geodetica. Qui si incrociano le piste verso la citta' proibita di Du-En. Sulla soglia, Vane l'Incappucciato sorveglia un ponte sospeso sopra l'abisso.",
    choices = {
      { label = "Usa Furtivita' per attraversare le passerelle inferiori", to = 84, req_skill = "rogue" },
      { label = "Usa Psionica per percepire le intenzioni di Vane", to = 102, req_skill = "psi" },
      { label = "Usa il codice GAIA_KEY per aprire il passaggio tecnico", to = 115, req_code = "GAIA_KEY" },
      { label = "Affronta direttamente Vane sul ponte", to = 134 },
    },
  },

  [84] = {
    id = 84, ext = false, area = "Cratere", scene = "wastes",
    title = "Le Passerelle d'Ombra",
    text = "Scivoli lungo le travi ghiacciate sotto il ponte, evitando lo sguardo di Vane. Sul lato opposto trovi una scala di manutenzione che conduce alle porte di Du-En.",
    choices = {
      { label = "Entra nelle rovine di Du-En", to = 150 },
    },
  },

  [102] = {
    id = 102, ext = false, area = "Cratere", scene = "heart",
    title = "Risonanza Mentale",
    text = "La tua mente sfiora quella di Vane: non e' un nemico comune, ma un ex ricercatore che teme l'uso improprio del Cuore. Ti lascia passare e ti avvisa delle trappole laser di Du-En.",
    on_enter = { add_code = "VANE_ALLY" },
    choices = {
      { label = "Entra nelle rovine di Du-En", to = 150 },
    },
  },

  [115] = {
    id = 115, ext = false, area = "Cratere", scene = "terminal",
    title = "Il Condotto Dimenticato",
    text = "Grazie alla telemetria estratta con il tuo BASIC a Oymyakon, inserisci il codice di servizio nel tastierino del Cratere. Un montacarichi pre-Collasso si attiva e ti porta direttamente sotto Du-En, evitando ogni guardia.",
    on_enter = { hp = 2 },
    choices = {
      { label = "Raggiungi la Sala del Nodo di Gaia", to = 416 },
      { label = "Sali verso le rovine centrali di Du-En", to = 150 },
    },
  },

  [134] = {
    id = 134, ext = false, area = "Cratere", scene = "combat",
    title = "Duello sul Ponte",
    text = "Vane estrae una lama ad alta frequenza. Lo scontro e' brutale sul ghiaccio vivo: riesci a farlo arretrare, ma riporti profonde ferite (-5 Punti Vita).",
    on_enter = { hp = -5 },
    choices = {
      { label = "Attraversa il ponte verso Du-En", to = 150 },
    },
  },

  [150] = {
    id = 150, ext = false, area = "Du-En", scene = "heart",
    title = "Le Rovine di Du-En",
    text = "Guglie di cristallo e acciaio contorto si innalzano sotto una volta di ghiaccio traslucido. Al centro della piazza, una porta blindata sigilla l'accesso alla Guglia di Gaia. Senti passi pesanti alle tue spalle: e' Balthus, deciso a prendersi il Cuore.",
    choices = {
      { label = "Usa Cibernetica per forzare la porta blindata", to = 178, req_skill = "cyber" },
      { label = "Usa il passaggio segreto rivelato da PROMETHEUS", to = 245, req_code = "PROMETHEUS" },
      { label = "Affronta Balthus davanti alla porta", to = 200 },
    },
  },

  [178] = {
    id = 178, ext = false, area = "Du-En", scene = "terminal",
    title = "Bypass del Sigillo",
    text = "Colleghi il tuo cyber-deck al bus di manutenzione della porta. I pin del vecchio microprocessore rispondono al segnale: i pistoni idraulici si sbloccano prima che Balthus possa sparare.",
    choices = {
      { label = "Scendi verso la Camera del Cuore", to = 301 },
    },
  },

  [200] = {
    id = 200, ext = false, area = "Du-En", scene = "combat",
    title = "La Resa dei Conti con Balthus",
    text = "Balthus solleva il suo fucile a pompa. Se hai stretto il patto a New Hope esita un istante; altrimenti fa fuoco senza pieta'!",
    choices = {
      { label = "Sfrutta la tregua (BALTHUS_MET) e disarma il rivale", to = 301, req_code = "BALTHUS_MET" },
      { label = "Combatti disperatamente (-6 Punti Vita)", to = 301, hp_delta = -6 },
    },
  },

  [245] = {
    id = 245, ext = false, area = "Du-En", scene = "heart",
    title = "L'Archivio di Prometheus",
    text = "Con i dati ottenuti dall'AI pre-Collasso, apri una botola nascosta che aggira le difese di Du-En. Trovi una fiala rigenerante (+5 PV) e giungi indisturbato davanti al Cuore.",
    on_enter = { hp = 5 },
    choices = {
      { label = "Avvicinati al Cuore di Volent", to = 350 },
    },
  },

  [301] = {
    id = 301, ext = false, area = "Du-En", scene = "heart",
    title = "La Camera del Cuore",
    text = "Il Cuore di Volent pulsa di luce ciano e magenta, sospeso sopra un altare di ghiaccio. I cavi di Gaia scendono dal soffitto per assorbirne l'energia. Hai un solo istante per decidere il destino della Terra.",
    choices = {
      { label = "Connetti il tuo rig 68000 per riprogrammare Gaia", to = 398, req_code = "PROMETHEUS" },
      { label = "Afferra il Cuore di Volent a mani nude", to = 350 },
      { label = "Distruggi i cavi di Gaia per liberare il pianeta", to = 400 },
    },
  },

  [350] = {
    id = 350, ext = false, area = "Finale", scene = "heart",
    title = "Il Dominio del Ghiaccio",
    text = "Stringi il Cuore di Volent. Un'onda di potere cosmico attraversa le tue vene: puoi piegare la realta', ma il prezzo e' la tua umanita'. Diventi il nuovo signore silenzioso di un mondo congelato.\n\n[FINALE ORIGINALE A - IL SIGNORE DEL CUORE]",
    is_ending = true,
    choices = {
      { label = "Ricomincia una nuova partita", to = 1, restart = true },
    },
  },

  [398] = {
    id = 398, ext = false, area = "Finale", scene = "terminal",
    title = "Rinascita Cibernetica",
    text = "Colleghi il tuo Motorola 68000 al bus principale di Gaia e inietti la patch decodificata con Prometheus-7. Le orbite climatiche si stabilizzano: dopo due secoli, i ghiacciai cominciano a sciogliersi lentamente. La vecchia tecnologia salvata dai rottami ha salvato il futuro.\n\n[FINALE SEGRETO CYBER - LA PRIMAVERA DI SILICIO]",
    is_ending = true,
    choices = {
      { label = "Ricomincia una nuova partita", to = 1, restart = true },
    },
  },

  [400] = {
    id = 400, ext = false, area = "Finale", scene = "wastes",
    title = "Alba su New Hope",
    text = "Recidi i condotti principali. Il Cuore di Volent si dissolve in una scia di luce che squarcia le nubi polari. Gaia si spegne per sempre: la strada sara' lunga, ma l'umanita' e' finalmente libera.\n\n[FINALE ORIGINALE B - LIBERTA']",
    is_ending = true,
    choices = {
      { label = "Ricomincia una nuova partita", to = 1, restart = true },
    },
  },

  -- ==========================================
  -- ESTENSIONE RETRO-CYBERPUNK (ext = true -> NUMERI ROSSI)
  -- ==========================================
  [401] = {
    id = 401, ext = true, area = "Deposito 0-K", scene = "boneyard",
    title = "Anchorage: Deposito Silicio 0-K",
    text = "Sotto trenta metri di ghiaccio affiora un bunker anni '80 dell'era pre-Collasso. File di mainframe impolverati e schede madri corrose riposano nel silenzio criogenico. Nessuno produce piu' silicio da secoli: questo e' un santuario per chi cerca chip autentici.",
    choices = {
      { label = "Perquisisci i rack alla ricerca di CPU e memorie", to = 402 },
      { label = "Esamina il Crio-Vault sigillato (richiede hack ASM 6502)", to = 403 },
      { label = "Torna verso New Hope o le Distese", to = 24 },
    },
  },

  [402] = {
    id = 402, ext = true, area = "Deposito 0-K", scene = "boneyard",
    title = "Rottami Preziosi",
    text = "Con il tester verifichi decine di schede ossidate. Tra i resti di una workstation Sun-1 trovi una CPU Motorola 68000 (8 MHz) intatta e un lettore Floppy 5.25\" Shugart! Un drone di manutenzione si attiva nel corridoio vicino.",
    on_enter = { add_part = "cpu_68000", add_part2 = "rom_floppy" },
    choices = {
      { label = "Usa Cibernetica per disattivare il drone via seriale", to = 404, req_skill = "cyber" },
      { label = "Affronta il drone di manutenzione", to = 405 },
      { label = "Corri al Crio-Vault", to = 403 },
    },
  },

  [403] = {
    id = 403, ext = true, area = "Deposito 0-K", scene = "terminal",
    title = "Il Crio-Vault 0-K",
    text = "Una pesante porta blindata blocca l'archivio firmware. Sul pannello c'e' una presa di debug per processori 6502. Apri la scheda [2] Rig & Soft, compila ed esegui 'CRYO_UNLOCK.ASM' per ottenere il codice CRYO_OPEN!",
    on_enter = { unlock_script = "cryo_asm" },
    choices = {
      { label = "Apri il Crio-Vault (richiede CRYO_OPEN)", to = 406, req_code = "CRYO_OPEN" },
      { label = "Torna ai rack del Deposito 0-K", to = 401 },
    },
  },

  [404] = {
    id = 404, ext = true, area = "Deposito 0-K", scene = "terminal",
    title = "Cortocircuito Pulito",
    text = "Colleghi i morsetti al bus del drone e mandi un segnale di halt sul pin NMI. Il robot si accascia silenzioso. Recuperi una UV-EPROM 27C256 con finestra al quarzo e 12 scads.",
    on_enter = { add_part = "rom_eprom", scads = 12 },
    choices = {
      { label = "Vai al Crio-Vault 0-K", to = 403 },
      { label = "Raggiungi il Mercato Nero di Vostok-9", to = 407 },
    },
  },

  [405] = {
    id = 405, ext = true, area = "Deposito 0-K", scene = "combat",
    title = "Il Drone Impazzito",
    text = "Il drone lancia scariche ad arco dai bracci saldatori! Riesci a distruggerlo colpendone il nucleo ottico, ma subisci bruciature (-3 Punti Vita).",
    on_enter = { hp = -3, scads = 8 },
    choices = {
      { label = "Procedi verso il Crio-Vault", to = 403 },
      { label = "Esci verso le Distese Polari", to = 24 },
    },
  },

  [406] = {
    id = 406, ext = true, area = "Deposito 0-K", scene = "boneyard",
    title = "L'Archivio Sigillato",
    text = "Il rele' scatta con un tonfo metallico! All'interno trovi un Modem RS-232 (2400 baud) perfettamente conservato nel gelo secco, una Scheda Magnetica 0-K e un banco da 512 KB SIMM.",
    on_enter = { add_part = "comm_rs232", add_part2 = "ram_512k", add_item = "keycard" },
    choices = {
      { label = "Scendi nei tunnel geotermici verso Vostok-9", to = 407 },
      { label = "Risali in superficie verso Oymyakon K-7", to = 412 },
    },
  },

  [407] = {
    id = 407, ext = true, area = "Vostok-9", scene = "bazaar",
    title = "Vostok-9: Mercato Sotto-Ghiaccio",
    text = "Tubi geotermici arrugginiti riscaldano questa caverna brulicante di mercanti di rottami. Monitor CRT color ambra illuminano bancarelle piene di condensatori, flussante per saldatura e nastri magnetici. Doc Kirov ti fa cenno dalla sua clinica.",
    choices = {
      { label = "Visita la clinica di Doc Kirov (Side Quest: Il Chip Fantasma)", to = 408 },
      { label = "Commercia con il rigattiere di silicio", to = 410 },
      { label = "Risali verso la Torre Ripetitrice K-7", to = 412 },
      { label = "Torna alle Distese Polari", to = 24 },
    },
  },

  [408] = {
    id = 408, ext = true, area = "Vostok-9", scene = "bazaar",
    title = "La Clinica di Doc Kirov",
    text = "'Il nostro regolatore d'ossigeno basato su Z80 sta andando in tilt,' spiega Kirov. 'Nessuno fabbrica piu' schede nuove. Se mi aiuti a riscrivere il driver in Small-C e ad alzare la RAM a 64 KB, ti ricompensero' con un Packet Radio TNC.'",
    on_enter = { unlock_script = "clinic_c", add_part = "cpu_z80" },
    choices = {
      { label = "Collega il rig e patcha KIROV_MED.C in [2] Rig & Soft", to = 409 },
      { label = "Torna al mercato di Vostok-9", to = 407 },
    },
  },

  [409] = {
    id = 409, ext = true, area = "Vostok-9", scene = "terminal",
    title = "Diagnostica Clinica",
    text = "Il terminale medico attende la patch Small-C compilata su CPU Z80/68K con almeno 64 KB di RAM. Apri [2] Rig & Soft, seleziona 'KIROV_MED.C', correggi IRQ e flusso O2, ed esegui!",
    choices = {
      { label = "Consegna il terminale riparato (richiede KIROV_ALLY)", to = 411, req_code = "KIROV_ALLY" },
      { label = "Torna al mercato di Vostok-9", to = 407 },
    },
  },

  [410] = {
    id = 410, ext = true, area = "Vostok-9", scene = "bazaar",
    title = "Bancarella dei Recuperi",
    text = "Il rigattiere accarezza una scatola di vecchi EPROM e accoppiatori telefonici. 'Roba d'annata, garantita col tester.' Puoi acquistare componenti essenziali se hai scads.",
    choices = {
      { label = "Compra Accoppiatore 300b + 64KB DRAM (12 scads)", to = 407, cost_scads = 12, reward_part = "comm_acoust", reward_part2 = "ram_64k" },
      { label = "Compra Kit Medico + Saldatore (10 scads)", to = 407, cost_scads = 10, reward_item = "medkit" },
      { label = "Torna alla piazza di Vostok-9", to = 407 },
    },
  },

  [411] = {
    id = 411, ext = true, area = "Vostok-9", scene = "bazaar",
    title = "La Ricompensa di Kirov",
    text = "Le valvole dell'ossigeno riprendono a sibilare con regolarita'! Kirov ti cura le ferite (+6 Punti Vita) e ti consegna un prezioso Packet Radio TNC modificato e 20 scads.",
    on_enter = { hp = 6, scads = 20, add_part = "comm_tnc" },
    choices = {
      { label = "Dirigiti verso la Torre Ripetitrice K-7", to = 412 },
      { label = "Torna alle Distese verso il Cratere", to = 68 },
    },
  },

  [412] = {
    id = 412, ext = true, area = "Oymyakon K-7", scene = "relay",
    title = "Torre Ripetitrice K-7",
    text = "Sotto la neve battente, l'enorme parabola di Oymyakon K-7 scricchiola ancora. All'interno della cabina di controllo, un vecchio ricevitore a valvole capta impulsi digitali provenienti da Gaia. Puoi scrivere un demodulatore BASIC!",
    on_enter = { unlock_script = "gaia_bas" },
    choices = {
      { label = "Ispeziona il ricevitore di telemetria", to = 413 },
      { label = "Cerca l'ingresso segreto del Nodo Dimenticato", to = 415, req_item = "keycard" },
      { label = "Torna verso il Cratere", to = 68 },
    },
  },

  [413] = {
    id = 413, ext = true, area = "Oymyakon K-7", scene = "terminal",
    title = "Intercettazione Orbitale",
    text = "Il ricevitore sputa byte grezzi su seriale. Apri [2] Rig & Soft, modifica e lancia 'GAIA_DEMOD.BAS' per sintonizzare BAUD e FREQ ed estrarre la chiave di accesso GAIA_KEY!",
    choices = {
      { label = "Decodifica le coordinate di Du-En (richiede GAIA_KEY)", to = 414, req_code = "GAIA_KEY" },
      { label = "Torna alla cabina di K-7", to = 412 },
    },
  },

  [414] = {
    id = 414, ext = true, area = "Oymyakon K-7", scene = "relay",
    title = "La Frequenza Perduta",
    text = "Sullo schermo verde lampeggia il percorso di servizio sotto il Cratere, piu' le coordinate di un bunker AI pre-Collasso ancora attivo nella rete sotterranea: il Nodo Prometheus!",
    on_enter = { add_code = "NODE_LOCATED" },
    choices = {
      { label = "Scendi nel Nodo Dimenticato di Gaia", to = 416 },
      { label = "Vai alla Stazione del Cratere", to = 68 },
    },
  },

  [415] = {
    id = 415, ext = true, area = "Oymyakon K-7", scene = "boneyard",
    title = "Il Pozzo di Servizio",
    text = "La tua Scheda Magnetica 0-K apre un portello nascosto sotto la torre. Una scala a pioli scende verso un bunker schermato dal ghiaccio.",
    choices = {
      { label = "Scendi nel Nodo Dimenticato di Gaia", to = 416 },
    },
  },

  [416] = {
    id = 416, ext = true, area = "Nodo Gaia", scene = "terminal",
    title = "Il Nodo Dimenticato di Gaia",
    text = "Un caveau sotterraneo ospita un terminale collegato a PROMETHEUS-7, un'intelligenza artificiale precedente al Collasso. Per sbloccare il canale di dialogo devi prima compilare l'uplink in Assembly 68000 (richiede Motorola 68000 e 512 KB RAM).",
    on_enter = { unlock_script = "oracle_68k" },
    choices = {
      { label = "Apri il terminale di uplink (Cap. 417)", to = 417 },
      { label = "Raggiungi Du-En attraverso il tunnel di servizio", to = 150 },
    },
  },

  [417] = {
    id = 417, ext = true, area = "Nodo Gaia", scene = "terminal",
    title = "Uplink Assembly 68000",
    text = "Compila ed esegui 'PROMETHEUS.S' in [2] Rig & Soft con Motorola 68000 + 512 KB SIMM per ottenere la parola chiave PROMETHEUS. Poi potrai interrogare liberamente l'AI nella scheda [3] AI Node!",
    choices = {
      { label = "Attiva la connessione AI Prometheus-7 (richiede PROMETHEUS)", to = 418, req_code = "PROMETHEUS" },
      { label = "Torna al caveau", to = 416 },
    },
  },

  [418] = {
    id = 418, ext = true, area = "Nodo Gaia", scene = "heart",
    title = "L'Oracolo di Silicio",
    text = "La portante a 2400 baud aggancia! I fosfori verdi mostrano il prompt di PROMETHEUS-7. Ora puoi usare la scheda [3] AI Node in qualsiasi momento per porre domande sull'estensione, su Gaia o su Du-En, e hai sbloccato la chiave per il Finale Segreto!",
    on_enter = { hp = 4 },
    choices = {
      { label = "Dirigiti verso le Rovine di Du-En per il finale", to = 150 },
    },
  },
}

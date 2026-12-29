//
// i18n.cpp - EssenceX Rails-style I18n translation tables (EN / FR / ITA / DE / ES)
//            100% ASCII-safe for Circle 8x16 bitmap font.
//
#include "i18n.h"

static const char *const s_LangCodes[LangCount] = { "EN", "FR", "ITA", "DE", "ES" };

// Indexed by [TUILang][TI18nKey]
static const char *const s_Dict[LangCount][K_COUNT] = {
	// =========================================================================
	// EN - English
	// =========================================================================
	{
		// tab.*
		"LIVE", "MULTI", "PERF", "PATCH", "BRWS", "OSC", "FILT", "ENV", "LFO", "MOD", "FX", "ARP", "SEQ", "GLO", "CRED",
		// common.*
		"ON", "OFF", "YES", "NO", "INIT", "OK", "ERR", "Empty",
		"PART", "CORE", "FACT",
		// home.*
		"OSCILLATORS", "FILTER", "ENVELOPES", "LFO / FX / ENGINE",
		"VOICES", "MIDI OK", "WAIT",
		// multi.*
		"CH", "OUT", "TR", "PAN", "VOL", "M",
		// brws.*
		"BANK", "BNK", "< PG UP", "PG DN >",
		"PREVIEW", "SAVE / COPY / RESTORE",
		"< PREV", "NEXT >", "SAVE", "RESTR",
		"SAVE ACTIVE PATCH TO:", "SAVE PATCH",
		"COPY BANK", "CLR PTCH", "CLR BANK", "RESTR A/B",
		"COPY RANGE", "SRC", "DST", "ST", "EN",
		"LOAD USB .SYX", "NO USB DRIVE", "A-B Factory | C-Z User (SD)",
		// osc.*
		"MIX / SUB / FM", "SHAPE", "PW", "WAVE", "SEMI",
		"DETUNE", "FM AMT", "OSC BAL", "SUB LVL", "NOISE", "DRIVE",
		// filt.*
		"DUAL FILTER", "ROUTING", "FILTER 1", "FILTER 2 / SATURATION",
		"CUTOFF", "CUTOFF OFS", "RESO", "ENV AMT",
		"KEY TRK", "F BAL", "DRIVE/SAT",
		// env.*
		"AMPLIFIER ENVELOPE (ADSR)", "FILTER ENVELOPE (ADSR)",
		// lfo.*
		"RATE", "SHAPE", "DEST", "SYM ", "AMT",
		// mod.*
		"MODULATION MATRIX (6 SLOTS / 9 ASSIGNMENTS)", "SELECTED", "SRC", "DST",
		// fx.*
		"DELAY / REVERB / SHIM", "CHORUS", "PHASER / DRIVE",
		"MODE", "SEND", "TIME", "FDBK",
		"MIX", "RATE", "DEPTH", "DRIVE",
		// arp.*
		"ARPEGGIATOR & GROOVE", "MODE", "PTRN", "OCTAVE", "HOLD",
		"SWING", "LENGTH", "TEMPO", "UNISON",
		// seq.*
		"PLAY", "STOP", "REC", "REC ON", "CLR",
		"DIV", "PLAY OVER", "KEY LATCH", "REC QUANT", "PATCH ARP",
		// glo.*
		"AUDIO", "MIDI IN", "USB MIDI", "DEVICES", "SYSTEM",
		"Connected (umidi1)", "Not attached", "(waiting)", "(none)",
		"LANG", "SAVER", "REBOOT", "Last", "Wheel",
		// cred.*
		"ESSENCEX v12.0  -  CREDITS",
		"Open-source bare-metal firmware for Kodamo EssenceFM MK1  |  GPL v3",
		"LEAD DEVELOPER & PORT", "EssenceFM HAL, 4-Core Performance & UI", "26 Banks, SD Save, .SYX & Dual-Boot",
		"INFEKT-FM1 SYNTH ENGINE", "Virtual Analog / Virus-compat DSP", "Circle bare-metal lib by R. Stange",
		"SOUND DESIGNERS - SPECIAL THANKS",
		"Special thanks go to three sound designers. With their sound designs a synth",
		"like this is particularly great fun:",
		"- legendary soundsets, producer packs & VST plug-ins",
		"- sound designer and trance producer",
		"- sound designer",
		// modal.*
		"CANCEL", "CONFIRM",
		"CONFIRM REBOOT", "Reboot synthesizer back to bootloader?",
		"OVERWRITE PATCH?", "CONFIRM COPY BANK", "CONFIRM COPY RANGE",
		"RESTORE FACTORY?", "CLEAR PATCH?", "CLEAR BANK?", "IMPORT VIRUS .SYX",
		// save.*
		"SAVING - DON'T POWER OFF", "Writing banks to microSD...", "Please wait...",
		// toast.*
		"Saved in RAM (SD not ready)", "SD Error: partition failed", "SD Error: device not found", "SD Error: mount failed",
		"SD Error: cannot create file", "SD Error: write failed!", "Loaded banks from SD:/ESSOSBNK.BIN",
		"No USB drive found (umsd1)", "USB mount failed", "No .SYX file on USB:/",
		"Cannot open .SYX file", "Out of memory", "No Virus patches in .SYX",
		// v8.3..v8.7
		"CLOSE", "APPLY", "RENAME", "LOAD", "CLEAR", "COPY", "ALL",
		"PERFORMANCE BANK (32)", "(empty slot)", "COPY", "Saves automatically to SD:/ESSOSPRF.BIN (keeps Kodamo safe)",
		"SELECT PATCH",
		"SWIPE TO SELECT", "FULL 88", "LOW HALF", "UP HALF",
		"RENAME PERFORMANCE", "RENAME PATCH (10 CHARS)", "SPACE", "BACK", "CLR",
		"MIDI NO-SAVER: ON", "MIDI NO-SAVER: OFF",
		// v9.1 complete sweep
		"SOFT THRU", "DIG OUT LVL", "BACKLIGHT", "ANGLE COMP", "KEY LED",
		"DAC SYNC", "OS -> SD",
		"DAC SYNC CHECK", "Press SYNC until sound is correct from both channels", "Play a MIDI note or press NOTE button to listen", "SYNC (PRESS TILL OK)",
		"SINGLE", "BYPASS", "ARP OFF",
		"STATE", "ACT VOL", "ACT PAN", "ACT TR", "ACT OUT", "ACT CH",
		"DIG LVL", "BACKLT", "ANGLE", "SAVER", "UNISON",
		"< PG", "PG >",
		"MIDI CHANNEL", "AUDIO OUTPUT", "TRANSPOSE", "PAN",
		"MOD SOURCE", "MOD DESTINATION", "MOD AMOUNT",
		"STEP EDIT", "NOTE", "MODAL",
		"GLOBAL", "MICRO", "MIDI", "VEL", "SAVE", "RESET", "Drag graph to draw", "RENAME CURVE", "SMOOTH", "LINEAR", "SOFT", "HARD", "LOG", "EXP", "FIXED", "ROOT", "LOAD .SCL (USB)", "CUSTOM .SCL", "MICROTONAL SCALE",
		"NOTE", "CC", "PC", "PB", "AT", "CLK", "SYS",
		"CH", "SRC", "PAUSE", "LIVE", "CLEAR",
		"LOG USB", "STOP+SAVE", "HEX", "PANIC",
		"STUCK", "HELD", "No MIDI events matching filters", "No stuck notes",
		"MAIN", "EXTRA", "ADV", "MOD", "CLK", "VOICE", "VEL",
		"SEQ", "LIBRARIAN",
		"PREVIEW", "STOP",
		"LOAD", "SAVE", "DUPL", "RENAME", "DEL",
		"PRESETS", "USER 1-8", "USER 9-16", "USER 17-24", "USER 25-32",
		"(empty)", "SEQ SAVED TO SD", "SEQ LOADED", "SEQ DUPLICATED",
		"SEQ RENAMED", "SEQ DELETED", "ALL USER SLOTS FULL", "PRESET IS READ-ONLY",
		"RENAME SEQUENCE",
		"DRUM SEQ", "DRUM KIT",
		"MELODIC", "DRUM",
		"LEN", "ACCENT", "TIE", "SLIDE", "GATE", "PROB", "RATCH",
		"LEVEL", "TUNE", "DECAY", "CLICK", "TONE", "MODEL", "PAN",
		"BUS LVL", "DRIVE", "COMP", "OUT", "HIT", "RESET",
		"DRUM SAVED TO SD", "DRUM LOADED",
		"FLAT", "DN", "UP",
		"EVEN", "ACC", "DEC",
		"MASTER BUS", "808 METAL/NOISE",
		"PAGE", "USR 1", "USR 2",
		"SONG",
		"ROW", "REPS", "BLK", "TR", "ADD", "UP", "DN",
		"SONG SAVED TO SD", "SONG LOADED", "LOOP", "PREV", "NEXT",
		"ROLL", "FILL", "MUTE", "JUMP", "SECTIONS",
		"ROLL", "DEF SONG",
		"CLR", "COPY", "PASTE",
		"SONG CLEARED", "SONG COPIED", "SONG PASTED",
		"SEQ MIDI",
		"LEARN",
		"MAPPINGS", "SETS (LIB)", "MOVE MIDI CTRL...", "SYS",
		"UNMAP", "FULL", "TOUCH A CONTROL TO LEARN",
		"MIDI LEARN SAVED", "MAPPING DELETED", "ALL MAPPINGS CLEARED",
		"LEARN SET LOADED", "LEARN SET SAVED", "LEARN SET COPIED", "LEARN SET PASTED", "LEARN SET DELETED",
		"ACTIVE", "ANY", "CLEAR ALL", "RE-LEARN"
	},
	// =========================================================================
	// FR - Francais
	// =========================================================================
	{
		// tab.*
		"LIVE", "MULTI", "PERF", "PATCH", "BANC", "OSC", "FILT", "ENV", "LFO", "MOD", "FX", "ARP", "SEQ", "GLO", "CRED",
		// common.*
		"ON", "OFF", "OUI", "NON", "INIT", "OK", "ERR", "Vide",
		"PART", "CORE", "USIN",
		// home.*
		"OSCILLATEURS", "FILTRE", "ENVELOPPES", "LFO / FX / MOTEUR",
		"VOIX", "MIDI OK", "ATT.",
		// multi.*
		"CH", "SOR", "TR", "PAN", "VOL", "M",
		// brws.*
		"BANC", "BNC", "< PREC", "SUIV >",
		"APERCU", "SAUV / COPIER / REST.",
		"< PREC", "SUIV >", "SAUV", "RESTR",
		"SAUVEGARDER PATCH VERS:", "SAUV PATCH",
		"COPIE BANC", "EFF PTCH", "EFF BANC", "RESTR A/B",
		"COPIE PLG", "SRC", "DST", "DB", "FN",
		"CHARGER .SYX", "AUCUNE CLE USB", "A-B Usine | C-Z Util. (SD)",
		// osc.*
		"MIX / SUB / FM", "FORME", "PW", "ONDE", "SEMI",
		"DETUNE", "FM AMT", "BAL OSC", "NIV SUB", "BRUIT", "DRIVE",
		// filt.*
		"DOUBLE FILTRE", "ROUTAGE", "FILTRE 1", "FILTRE 2 / SATURATION",
		"COUPURE", "DEC. COUP.", "RESO", "ENV AMT",
		"SUIVI", "BAL F", "DRIVE/SAT",
		// env.*
		"ENVELOPPE AMPLITUDE (ADSR)", "ENVELOPPE FILTRE (ADSR)",
		// lfo.*
		"VITES.", "FORME", "DEST", "SYM ", "AMT",
		// mod.*
		"MATRICE DE MOD. (6 SLOTS / 9 AFFECT.)", "SELECT.", "SRC", "DST",
		// fx.*
		"DELAY / REVERB / SHIM", "CHORUS", "PHASER / DRIVE",
		"MODE", "ENVOI", "TEMPS", "FDBK",
		"MIX", "VITES.", "PROF.", "DRIVE",
		// arp.*
		"ARPEGIATEUR & GROOVE", "MODE", "MOTIF", "OCTAVE", "TENIR",
		"SWING", "LONG.", "TEMPO", "UNISSON",
		// seq.*
		"LECT", "STOP", "ENR", "ENR ON", "EFF",
		"DIV", "JOUER SUR", "VERR CLAV", "QUANT ENR", "ARP PATCH",
		// glo.*
		"AUDIO", "MIDI IN", "USB MIDI", "PERIPH.", "SYSTEME",
		"Connecte (umidi1)", "Non connecte", "(attente)", "(aucun)",
		"LANG", "VEILLE", "REDEM.", "Dern", "Molet",
		// cred.*
		"ESSENCEX v12.0  -  CREDITS",
		"Firmware bare-metal open-source pour Kodamo EssenceFM MK1  |  GPL v3",
		"DEVELOPPEUR PRINCIPAL & PORT", "HAL EssenceFM, Perf 4-Core & UI", "26 Bancs, SD, .SYX & Dual-Boot",
		"MOTEUR SYNTH INFEKT-FM1", "DSP Virtual Analog / compat. Virus", "Lib bare-metal Circle par R. Stange",
		"DESIGNERS SONORES - MERCI",
		"Merci tout particulierement a trois designers sonores grace auxquels ce",
		"synthetiseur est un vrai plaisir:",
		"- banques legendaires, packs & plug-ins VST",
		"- designer sonore et producteur trance",
		"- designer sonore",
		// modal.*
		"ANNULER", "VALIDER",
		"REDEMARRER ?", "Redemarrer vers le bootloader ?",
		"ECRASER PATCH ?", "COPIER BANC ?", "COPIER PLAGE ?",
		"RESTAURER USINE ?", "EFFACER PATCH ?", "EFFACER BANC ?", "IMPORTER .SYX",
		// save.*
		"SAUVEGARDE - NE PAS ETEINDRE", "Ecriture des bancs sur microSD...", "Veuillez patienter...",
		// toast.*
		"Sauve en RAM (SD non prete)", "Err SD: partition echouee", "Err SD: periph. introuvable", "Err SD: montage echoue",
		"Err SD: creation impossible", "Err SD: ecriture echouee!", "Bancs charges depuis SD:/ESSOSBNK.BIN",
		"Aucune cle USB (umsd1)", "Montage USB echoue", "Aucun .SYX sur USB:/",
		"Ouverture .SYX impossible", "Memoire insuffisante", "Aucun patch Virus dans .SYX",
		// v8.3..v8.7
		"FERMER", "APPLIQUER", "RENOMMER", "CHARGER", "EFFACER", "COPIER", "TOUT",
		"BANQUE PERF (32)", "(slot vide)", "COPIER", "Sauvegarde auto sur SD:/ESSOSPRF.BIN (Kodamo intact)",
		"CHOISIR PATCH",
		"GLISSER POUR CHOISIR", "88 TOUCHES", "MOITIE BAS", "MOITIE HAUT",
		"RENOMMER PERFORMANCE", "RENOMMER PATCH (10 CAR.)", "ESPACE", "EFF", "VID",
		"VEILLE MIDI: NON", "VEILLE MIDI: OUI",
		// v9.1 complete sweep
		"SOFT THRU", "NIV SORTIE", "LUMINOSITE", "ANGLE VUE", "LED TOUCHES",
		"SYNC DAC", "OS -> SD",
		"CONTROLE SYNC DAC", "Appuyez SYNC jusqu'a un son correct", "Jouez une note MIDI ou NOTE pour ecouter", "SYNC (APPUYER)",
		"SIMPLE", "BYPASS", "ARP OFF",
		"ETAT", "VOL ACT", "PAN ACT", "TR ACT", "SORTIE", "CANAL",
		"NIV DIG", "LUMIN.", "ANGLE", "VEILLE", "UNISON",
		"< PG", "PG >",
		"CANAL MIDI", "SORTIE AUDIO", "TRANSPOSITION", "PANORAMIQUE",
		"SOURCE MOD", "DESTINATION MOD", "QUANTITE MOD",
		"EDITER STEP", "NOTE", "MODALE",
		"GLOBAL", "MICRO", "MIDI", "VEL", "SAUVER", "RESET", "Glissez pour dessiner", "NOMMER COURBE", "LISSER", "LINEAIRE", "DOUX", "DUR", "LOG", "EXP", "FIXE", "TONIQUE", "CHARGER .SCL", "PERSO .SCL", "GAMME MICROTONALE",
		"NOTE", "CC", "PC", "PB", "AT", "CLK", "SYS",
		"CH", "SRC", "PAUSE", "LIVE", "EFF.",
		"LOG USB", "STOP+SAUV", "HEX", "PANIC",
		"BLOQ.", "TEN.", "Aucun message MIDI filtre", "Aucune note bloquee",
		"PRINC", "EXTRA", "AVANC", "MOD", "CLK", "VOIX", "VEL",
		"SEQ", "LIBRAIRIE",
		"ECOUTER", "STOP",
		"CHARGER", "SAUVER", "DUPLIQ", "RENOM", "SUPPR",
		"PRESETS", "UTIL 1-8", "UTIL 9-16", "UTIL 17-24", "UTIL 25-32",
		"(vide)", "SEQ SAUVEE SD", "SEQ CHARGEE", "SEQ DUPLIQUEE",
		"SEQ RENOMMEE", "SEQ SUPPRIMEE", "MEMOIRE PLEINE", "PRESET LECTURE SEULE",
		"RENOMMER SEQUENCE",
		"DRUM SEQ", "DRUM KIT",
		"MELODIC", "DRUM",
		"LONG", "ACCENT", "LIER", "GLISS", "GATE", "PROB", "RATCH",
		"NIVEAU", "ACCORD", "DECAY", "CLIC", "TIMBRE", "MODELE", "PAN",
		"BUS NIV", "DRIVE", "COMP", "SORT", "FRAP", "RESET",
		"DRUM SAUVEE SD", "DRUM CHARGEE",
		"PLAT", "BAS", "HAUT",
		"EGAL", "ACC", "DEC",
		"BUS MASTER", "808 METAL/BRUIT",
		"PAGE", "UTIL 1", "UTIL 2",
		"SONG",
		"LIG", "REPS", "BLK", "TR", "AJT", "HT", "BS",
		"SONG SAUVEE SD", "SONG CHARGEE", "BOUCLE", "PREC", "SUIV",
		"ROLL", "FILL", "MUTE", "SAUT", "SECTIONS",
		"ROLL", "DEF SONG",
		"EFF", "COPI", "COLL",
		"SONG EFFACEE", "SONG COPIEE", "SONG COLLEE",
		"SEQ MIDI",
		"LEARN",
		"MAPPAGES", "SETS (LIB)", "BOUGER CTRL MIDI...", "SYS",
		"EFFACER", "PLEIN", "TOUCHER UN CONTROLE",
		"MIDI LEARN SAUVE", "MAPPAGE SUPPRIME", "MAPPAGES EFFACES",
		"SET LEARN CHARGE", "SET LEARN SAUVE", "SET LEARN COPIE", "SET LEARN COLLE", "SET LEARN SUPPRIME",
		"ACTIF", "TOUS", "EFF. TOUT", "RE-LEARN"
	},
	// =========================================================================
	// ITA - Italiano
	// =========================================================================
	{
		// tab.*
		"LIVE", "MULTI", "PERF", "PATCH", "BRWS", "OSC", "FILT", "INV", "LFO", "MOD", "FX", "ARP", "SEQ", "GLO", "CRED",
		// common.*
		"ON", "OFF", "SI", "NO", "INIT", "OK", "ERR", "Vuota",
		"PAR.", "CORE", "FABB",
		// home.*
		"OSCILLATORI", "FILTRO", "INVILUPPI", "LFO / FX / MOTORE",
		"VOCI", "MIDI OK", "ATT.",
		// multi.*
		"CH", "USC", "TR", "PAN", "VOL", "M",
		// brws.*
		"BANC", "BNC", "< PG SU", "PG GIU>",
		"ANTEPR.", "SALVA / COPIA / RIPR.",
		"< PREC", "SUCC >", "SALVA", "RIPR",
		"SALVA PATCH ATTIVA IN:", "SALVA PTCH",
		"COPIA BNC", "PUL PTCH", "PUL BANC", "RIPR A/B",
		"COPIA INT", "SRC", "DST", "IN", "FN",
		"CARICA .SYX", "NO CHIAV. USB", "A-B Fabbrica | C-Z Utente (SD)",
		// osc.*
		"MIX / SUB / FM", "FORMA", "PW", "ONDA", "SEMI",
		"DETUNE", "FM AMT", "BIL OSC", "LIV SUB", "RUMORE", "DRIVE",
		// filt.*
		"DOPPIO FILTRO", "ROUTING", "FILTRO 1", "FILTRO 2 / SATURAZIONE",
		"TAGLIO", "OFFS. TAG.", "RESO", "ENV AMT",
		"KEY TRK", "BIL F", "DRIVE/SAT",
		// env.*
		"INVILUPPO AMPIEZZA (ADSR)", "INVILUPPO FILTRO (ADSR)",
		// lfo.*
		"VELOC.", "FORMA", "DEST", "SIM ", "AMT",
		// mod.*
		"MATRICE MOD. (6 SLOT / 9 ASSEGN.)", "SELEZ.", "SRC", "DST",
		// fx.*
		"DELAY / REVERB / SHIM", "CHORUS", "PHASER / DRIVE",
		"MODO", "INVIO", "TEMPO", "FDBK",
		"MIX", "VELOC.", "PROF.", "DRIVE",
		// arp.*
		"ARPEGGIATORE & GROOVE", "MODO", "PTRN", "OTTAVA", "HOLD",
		"SWING", "LUNGH.", "TEMPO", "UNISON",
		// seq.*
		"PLAY", "STOP", "REC", "REC ON", "PUL",
		"DIV", "SUONA SOPRA", "LATCH TASTI", "QUANT REC", "ARP PATCH",
		// glo.*
		"AUDIO", "MIDI IN", "USB MIDI", "DISPOS.", "SISTEMA",
		"Connesso (umidi1)", "Non collegato", "(attesa)", "(nessuno)",
		"LING", "SAVER", "RIAVVIA", "Ult.", "Ruota",
		// cred.*
		"ESSENCEX v12.0  -  CREDITI",
		"Firmware bare-metal open-source per Kodamo EssenceFM MK1  |  GPL v3",
		"SVILUPPATORE PRINCIPALE & PORT", "HAL EssenceFM, Perf 4-Core & UI", "26 Banchi, SD, .SYX & Dual-Boot",
		"MOTORE SINT INFEKT-FM1", "DSP Virtual Analog / compat. Virus", "Lib bare-metal Circle di R. Stange",
		"SOUND DESIGNER - RINGRAZIAMENTI",
		"Un ringraziamento speciale a tre sound designer. Con i loro suoni un synth",
		"come questo e particolarmente divertente:",
		"- soundset leggendari, producer pack & VST plug-in",
		"- sound designer e produttore trance",
		"- sound designer",
		// modal.*
		"ANNULLA", "CONFERMA",
		"CONFERMA RIAVVIO", "Riavviare il synth al bootloader?",
		"SOVRASCRIVERE?", "COPIARE BANCO?", "COPIARE INTERVALLO?",
		"RIPRISTINA FABBR.?", "PULIRE PATCH?", "PULIRE BANCO?", "IMPORTA .SYX",
		// save.*
		"SALVATAGGIO - NON SPEGNERE", "Scrittura banchi su microSD...", "Attendere prego...",
		// toast.*
		"Salvato in RAM (SD non pronta)", "Err SD: partizione fallita", "Err SD: dispos. non trovato", "Err SD: mount fallito",
		"Err SD: creazione file fallita", "Err SD: scrittura fallita!", "Banchi caricati da SD:/ESSOSBNK.BIN",
		"Nessuna chiav. USB (umsd1)", "Mount USB fallito", "Nessun .SYX su USB:/",
		"Impossibile aprire .SYX", "Memoria esaurita", "Nessuna patch Virus nel .SYX",
		// v8.3..v8.7
		"CHIUDI", "APPLICA", "RINOMINA", "CARICA", "SVUOTA", "COPIA", "TUTTE",
		"BANCO PERFORMANCE (32)", "(slot vuoto)", "COPIA", "Salva in auto su SD:/ESSOSPRF.BIN (Kodamo sicuro)",
		"SCEGLI PATCH",
		"SCORRI PER SCEGLIERE", "88 TASTI", "META BASSA", "META ALTA",
		"RINOMINA PERFORMANCE", "RINOMINA PATCH (10 CAR.)", "SPAZIO", "CANC", "AZZ",
		"MIDI NO-SAVER: ON", "MIDI NO-SAVER: OFF",
		// v9.1 complete sweep
		"SOFT THRU", "LIV. USCITA", "RETROILLUM.", "COMP. ANGOLO", "LED TASTI",
		"SYNC DAC", "OS -> SD",
		"VERIFICA SYNC DAC", "Premi SYNC finche il suono e' corretto su entrambi", "Suona una nota MIDI o premi NOTE per ascoltare", "SYNC (PREMI FINO A OK)",
		"SINGOLO", "BYPASS", "ARP OFF",
		"STATO", "VOL ATT", "PAN ATT", "TR ATT", "USCITA", "CANALE",
		"LIV DIG", "LUMIN.", "ANGOLO", "SAVER", "UNISON",
		"< PG", "PG >",
		"CANALE MIDI", "USCITA AUDIO", "TRASPOSIZIONE", "PANORAMA",
		"SORGENTE MOD", "DESTINAZIONE MOD", "QUANTITA MOD",
		"MODIFICA STEP", "NOTA", "MODALI",
		"GLOBAL", "MICRO", "MIDI", "VEL", "SALVA", "RESET", "Trascina per disegnare", "RINOMINA CURVA", "LISCIA", "LINEARE", "MORBIDA", "DURA", "LOG", "EXP", "FISSA", "TONICA", "CARICA .SCL (USB)", "PERS. .SCL", "SCALA MICROTONALE",
		"NOTE", "CC", "PC", "PB", "AT", "CLK", "SYS",
		"CH", "SRC", "PAUSA", "LIVE", "SVUOTA",
		"LOG USB", "STOP+SALVA", "HEX", "PANIC",
		"STUCK", "ATT.", "Nessun messaggio MIDI filtrato", "Nessuna nota bloccata",
		"PRINC", "EXTRA", "AVANZ", "MOD", "CLK", "VOCE", "VEL",
		"SEQ", "LIBRERIA",
		"ASCOLTA", "STOP",
		"CARICA", "SALVA", "DUPLICA", "RINOM", "ELIM",
		"PRESET", "UTENTE 1-8", "UTENTE 9-16", "UTENTE 17-24", "UTENTE 25-32",
		"(vuoto)", "SEQ SALVATA SD", "SEQ CARICATA", "SEQ DUPLICATA",
		"SEQ RINOMINATA", "SEQ ELIMINATA", "SLOT UTENTE PIENI", "PRESET SOLA LETTURA",
		"RINOMINA SEQUENZA",
		"DRUM SEQ", "DRUM KIT",
		"MELODIC", "DRUM",
		"LUNG", "ACCENT", "LEGATO", "SLIDE", "GATE", "PROB", "RATCH",
		"LIVELLO", "INTON", "DECAY", "CLICK", "TONO", "MODEL", "PAN",
		"BUS LVL", "DRIVE", "COMP", "USC", "COLPO", "RESET",
		"DRUM SALVATA SD", "DRUM CARICATA",
		"PIAT", "GIU", "SU",
		"PARI", "ACC", "DEC",
		"BUS MASTER", "808 METAL/RUMORE",
		"PAG", "UTE 1", "UTE 2",
		"SONG",
		"RIGA", "RIP", "BLK", "TR", "AGG", "SU", "GIU",
		"SONG SALVATA SD", "SONG CARICATA", "LOOP", "PREC", "SUCC",
		"ROLL", "FILL", "MUTE", "SALTO", "SEZIONI",
		"ROLL", "DEF SONG",
		"AZZ", "COPIA", "INCOL",
		"SONG AZZERATA", "SONG COPIATA", "SONG INCOLLATA",
		"SEQ MIDI",
		"LEARN",
		"COMANDI", "SET (LIB)", "MUOVI CTRL MIDI...", "SIS",
		"RIMUOVI", "TUTTO", "TOCCA UN CONTROLLO",
		"MIDI LEARN SALVATO", "COMANDO ELIMINATO", "COMANDI AZZERATI",
		"SET LEARN CARICATO", "SET LEARN SALVATO", "SET LEARN COPIATO", "SET LEARN INCOLLATO", "SET LEARN ELIMINATO",
		"ATTIVA", "TUTTI", "SVUOTA", "RE-LEARN"
	},
	// =========================================================================
	// DE - Deutsch
	// =========================================================================
	{
		// tab.*
		"LIVE", "MULTI", "PERF", "PATCH", "BANK", "OSC", "FILT", "HULL", "LFO", "MOD", "FX", "ARP", "SEQ", "GLO", "CRED",
		// common.*
		"AN", "AUS", "JA", "NEIN", "INIT", "OK", "ERR", "Leer",
		"TEIL", "KERN", "WERK",
		// home.*
		"OSZILLATOREN", "FILTER", "HUELLKURVEN", "LFO / FX / ENGINE",
		"STIM.", "MIDI OK", "WART.",
		// multi.*
		"CH", "AUS", "TR", "PAN", "VOL", "M",
		// brws.*
		"BANK", "BNK", "< SEITE", "SEITE >",
		"VORSCH.", "SPEICH / KOP / WIEDER.",
		"< ZUR", "VOR >", "SPEIC", "RESET",
		"AKTIVES PATCH SPEICHERN:", "SPEICHERN",
		"KOP BANK", "LOSC PTC", "LOSC BNK", "RESET A/B",
		"KOP BER.", "QUL", "ZIL", "AN", "EN",
		"USB .SYX LAD.", "KEIN USB-STICK", "A-B Werk | C-Z User (SD)",
		// osc.*
		"MIX / SUB / FM", "FORM", "PW", "WELLE", "HALBT.",
		"DETUNE", "FM AMT", "OSC BAL", "SUB PEG", "RAUSCH", "DRIVE",
		// filt.*
		"DUAL FILTER", "ROUTING", "FILTER 1", "FILTER 2 / SAETTIGUNG",
		"CUTOFF", "CUTOFF OFS", "RESO", "ENV AMT",
		"KEY TRK", "F BAL", "DRIVE/SAT",
		// env.*
		"AMPLITUDEN-HUELLKURVE (ADSR)", "FILTER-HUELLKURVE (ADSR)",
		// lfo.*
		"RATE", "FORM", "ZIEL", "SYM ", "AMT",
		// mod.*
		"MOD-MATRIX (6 SLOTS / 9 ZUWEIS.)", "GEWAEHLT", "QUL", "ZIL",
		// fx.*
		"DELAY / REVERB / SHIM", "CHORUS", "PHASER / DRIVE",
		"MODUS", "SEND", "ZEIT", "FDBK",
		"MIX", "RATE", "TIEFE", "DRIVE",
		// arp.*
		"ARPEGGIATOR & GROOVE", "MODUS", "PTRN", "OKTAVE", "HOLD",
		"SWING", "LAENGE", "TEMPO", "UNISON",
		// seq.*
		"PLAY", "STOP", "REC", "REC AN", "LOS",
		"DIV", "DARUEBER", "TAST.HOLD", "REC QUANT", "PATCH ARP",
		// glo.*
		"AUDIO", "MIDI IN", "USB MIDI", "GERAETE", "SYSTEM",
		"Verbunden (umidi1)", "Nicht verb.", "(warten)", "(keine)",
		"SPR", "SCHON.", "NEUST.", "Ltz.", "Rad",
		// cred.*
		"ESSENCEX v12.0  -  CREDITS",
		"Open-source Bare-Metal-Firmware fuer Kodamo EssenceFM MK1  |  GPL v3",
		"HAUPTENTWICKLER & PORT", "EssenceFM HAL, 4-Core & UI", "26 Baenke, SD, .SYX & Dual-Boot",
		"INFEKT-FM1 SYNTH ENGINE", "Virtual Analog / Virus-komp. DSP", "Circle Bare-Metal-Lib v. R. Stange",
		"SOUND DESIGNER - BESOND. DANK",
		"Besonderer Dank gilt drei Sounddesignern. Mit ihren Sounds macht so ein",
		"Synthesizer besonders viel Spass:",
		"- legendaere Soundsets, Producer-Packs & VST-Plugins",
		"- Sounddesigner und Trance-Produzent",
		"- Sounddesigner",
		// modal.*
		"ABBRECH", "OK",
		"NEUSTART ?", "Synth zum Bootloader neu starten?",
		"UEBERSCHREIBEN?", "BANK KOPIEREN?", "BEREICH KOPIEREN?",
		"WERK LADEN?", "PATCH LOESCHEN?", "BANK LOESCHEN?", ".SYX IMPORT.",
		// save.*
		"SPEICHERN - NICHT AUSSCHALTEN", "Schreibe Baenke auf microSD...", "Bitte warten...",
		// toast.*
		"Im RAM gesp. (SD nicht ber.)", "SD-Fehler: Partition", "SD-Fehler: Geraet fehlt", "SD-Fehler: Mount",
		"SD-Fehler: Datei erstellen", "SD-Fehler: Schreiben!", "Baenke geladen: SD:/ESSOSBNK.BIN",
		"Kein USB-Stick (umsd1)", "USB-Mount fehlgeschlagen", "Keine .SYX auf USB:/",
		".SYX nicht oeffenbar", "Zu wenig Speicher", "Keine Virus-Patches in .SYX",
		// v8.3..v8.7
		"SCHLIESS", "UEBERNEHM", "UMBENENN", "LADEN", "LOESCHEN", "KOPIEREN", "ALLE",
		"PERFORMANCE BANK (32)", "(leerer Slot)", "KOPIEREN", "Auto-Speicher auf SD:/ESSOSPRF.BIN (Kodamo sicher)",
		"PATCH WAEHLEN",
		"WISCHEN ZUR AUSWAHL", "88 TASTEN", "UNTERE", "OBERE",
		"PERF UMBENENNEN", "PATCH UMBENENNEN (10)", "LEER", "RUECK", "CLR",
		"MIDI WACH: AN", "MIDI WACH: AUS",
		// v9.1 complete sweep
		"SOFT THRU", "AUSGANG PEG", "HELLIGKEIT", "BLICKWINKEL", "TASTEN-LED",
		"DAC SYNC", "OS -> SD",
		"DAC SYNC PRUEFUNG", "Druecke SYNC bis der Ton auf beiden Kanaelen stimmt", "Spiele eine MIDI-Note oder NOTE zum Hoeren", "SYNC (DRUECKEN)",
		"EINZELN", "BYPASS", "ARP AUS",
		"STATUS", "AKT VOL", "AKT PAN", "AKT TR", "AUSG.", "KANAL",
		"DIG PEG", "HELLIG.", "WINKEL", "SAVER", "UNISON",
		"< S.", "S. >",
		"MIDI-KANAL", "AUDIO-AUSGANG", "TRANSPOSE", "PANORAMA",
		"MOD-QUELLE", "MOD-ZIEL", "MOD-INTENSITAET",
		"STEP EDIT", "NOTE", "MODALE",
		"GLOBAL", "MICRO", "MIDI", "VEL", "SPEICH", "RESET", "Ziehen zum Zeichnen", "KURVE BENENNEN", "GLAETT", "LINEAR", "WEICH", "HART", "LOG", "EXP", "FEST", "GRUNDTON", ".SCL LADEN (USB)", "EIGEN .SCL", "MIKROTON-SKALA",
		"NOTE", "CC", "PC", "PB", "AT", "CLK", "SYS",
		"CH", "SRC", "PAUSE", "LIVE", "LEEREN",
		"LOG USB", "STOP+SPEI.", "HEX", "PANIC",
		"HANG.", "AKT.", "Keine gefilterten MIDI-Events", "Keine haengenden Noten",
		"HAUPT", "EXTRA", "ERW.", "MOD", "CLK", "STIMME", "VEL",
		"SEQ", "BIBLIOTHEK",
		"VORHOER", "STOP",
		"LADEN", "SPEICH", "DUPLIZ", "UMBEN", "LOESCH",
		"PRESETS", "USER 1-8", "USER 9-16", "USER 17-24", "USER 25-32",
		"(leer)", "SEQ GESPEICHERT", "SEQ GELADEN", "SEQ DUPLIZIERT",
		"SEQ UMBENANNT", "SEQ GELOESCHT", "ALLE SLOTS VOLL", "PRESET SCHREIBGESCH.",
		"SEQUENZ UMBENENNEN",
		"DRUM SEQ", "DRUM KIT",
		"MELODIC", "DRUM",
		"LAENG", "AKZENT", "BINDG", "SLIDE", "GATE", "WAHRS", "RATCH",
		"PEGEL", "STIMM", "DECAY", "KLICK", "KLANG", "MODELL", "PAN",
		"BUS LVL", "DRIVE", "COMP", "AUSG", "TEST", "RESET",
		"DRUM GESPEICHERT", "DRUM GELADEN",
		"GLEI", "AB", "AUF",
		"EBEN", "BE", "VERZ",
		"MASTER-BUS", "808 METALL/RAUSCH",
		"SEIT", "USR 1", "USR 2",
		"SONG",
		"ZEI", "WDH", "BLK", "TR", "NEU", "AUF", "AB",
		"SONG GESPEICHERT", "SONG GELADEN", "LOOP", "ZUR", "VOR",
		"ROLL", "FILL", "MUTE", "SPRNG", "SEKTIONEN",
		"ROLL", "STD SONG",
		"LER", "KOPI", "EINF",
		"SONG GELEERT", "SONG KOPIERT", "SONG EINGEFUGT",
		"SEQ MIDI",
		"LEARN",
		"ZUORDN.", "SETS (LIB)", "MIDI-REGLER BEW...", "SYS",
		"LOESCHEN", "VOLL", "REGLER ANTIPPEN",
		"MIDI LEARN GESPEICH.", "EINTRAG GELOESCHT", "ALLE GELOESCHT",
		"LEARN-SET GELADEN", "LEARN-SET GESPEICH.", "LEARN-SET KOPIERT", "LEARN-SET EINGEF.", "LEARN-SET GELOESCHT",
		"AKTIV", "ALLE", "ALLE LOES.", "NEU LERN"
	},
	// =========================================================================
	// ES - Espanol
	// =========================================================================
	{
		// tab.*
		"LIVE", "MULTI", "PERF", "PATCH", "BANC", "OSC", "FILT", "ENV", "LFO", "MOD", "FX", "ARP", "SEQ", "GLO", "CRED",
		// common.*
		"ON", "OFF", "SI", "NO", "INIT", "OK", "ERR", "Vacio",
		"PAR.", "CORE", "FABR",
		// home.*
		"OSCILADORES", "FILTRO", "ENVOLVENTES", "LFO / FX / MOTOR",
		"VOCES", "MIDI OK", "ESP.",
		// multi.*
		"CH", "SAL", "TR", "PAN", "VOL", "M",
		// brws.*
		"BANC", "BNC", "< PG AR", "PG ABJ>",
		"VISTA", "GUARD / COPIAR / REST.",
		"< ANT", "SIG >", "GUARD", "RESTR",
		"GUARDAR PATCH ACTIVO EN:", "GUARDAR",
		"COP BANCO", "BOR PTCH", "BOR BANC", "RESTR A/B",
		"COP RANGO", "ORG", "DST", "IN", "FN",
		"CARGAR .SYX", "SIN UNIDAD USB", "A-B Fabrica | C-Z Usuario (SD)",
		// osc.*
		"MIX / SUB / FM", "FORMA", "PW", "ONDA", "SEMI",
		"DETUNE", "FM AMT", "BAL OSC", "NIV SUB", "RUIDO", "DRIVE",
		// filt.*
		"FILTRO DOBLE", "RUTEO", "FILTRO 1", "FILTRO 2 / SATURACION",
		"CORTE", "OFS. CORTE", "RESO", "ENV AMT",
		"KEY TRK", "BAL F", "DRIVE/SAT",
		// env.*
		"ENVOLVENTE AMPLITUD (ADSR)", "ENVOLVENTE FILTRO (ADSR)",
		// lfo.*
		"VELOC.", "FORMA", "DEST", "SIM ", "AMT",
		// mod.*
		"MATRIZ MOD. (6 SLOTS / 9 ASIGN.)", "SELEC.", "ORG", "DST",
		// fx.*
		"DELAY / REVERB / SHIM", "CHORUS", "PHASER / DRIVE",
		"MODO", "ENVIO", "TIEMPO", "FDBK",
		"MIX", "VELOC.", "PROF.", "DRIVE",
		// arp.*
		"ARPEGIADOR & GROOVE", "MODO", "PTRN", "OCTAVA", "HOLD",
		"SWING", "LONG.", "TEMPO", "UNISON",
		// seq.*
		"PLAY", "STOP", "REC", "REC ON", "BOR",
		"DIV", "TOCAR ENC.", "RET. TECLA", "QUANT REC", "ARP PATCH",
		// glo.*
		"AUDIO", "MIDI IN", "USB MIDI", "DISPOS.", "SISTEMA",
		"Conectado (umidi1)", "No conectado", "(espera)", "(ninguno)",
		"IDIO", "AHORRO", "REINIC.", "Ult.", "Rueda",
		// cred.*
		"ESSENCEX v12.0  -  CREDITOS",
		"Firmware bare-metal open-source para Kodamo EssenceFM MK1  |  GPL v3",
		"DESARROLLADOR PRINCIPAL & PORT", "HAL EssenceFM, Perf 4-Core & UI", "26 Bancos, SD, .SYX & Dual-Boot",
		"MOTOR SINT INFEKT-FM1", "DSP Virtual Analog / compat. Virus", "Lib bare-metal Circle de R. Stange",
		"DISENADORES SONIDO - GRACIAS",
		"Agradecimiento especial a tres disenadores. Con sus sonidos un sinte asi",
		"es especialmente divertido:",
		"- soundsets legendarios, packs y plug-ins VST",
		"- disenador de sonido y productor trance",
		"- disenador de sonido",
		// modal.*
		"CANCEL", "CONFIRMAR",
		"REINICIAR?", "Reiniciar el sinte al bootloader?",
		"SOBRESCRIBIR?", "COPIAR BANCO?", "COPIAR RANGO?",
		"RESTAURAR FABR.?", "BORRAR PATCH?", "BORRAR BANCO?", "IMPORTAR .SYX",
		// save.*
		"GUARDANDO - NO APAGAR", "Escribiendo bancos en microSD...", "Espere por favor...",
		// toast.*
		"Guardado en RAM (SD no lista)", "Err SD: fallo particion", "Err SD: dispos. no hallado", "Err SD: fallo montaje",
		"Err SD: no se pudo crear", "Err SD: fallo escritura!", "Bancos cargados de SD:/ESSOSBNK.BIN",
		"Sin unidad USB (umsd1)", "Fallo montaje USB", "Sin .SYX en USB:/",
		"No se puede abrir .SYX", "Sin memoria", "Sin patches Virus en .SYX",
		// v8.3..v8.7
		"CERRAR", "APLICAR", "RENOMBRAR", "CARGAR", "BORRAR", "COPIAR", "TODAS",
		"BANCO PERF (32)", "(vacio)", "COPIAR", "Guarda auto en SD:/ESSOSPRF.BIN (Kodamo seguro)",
		"ELEGIR PATCH",
		"DESLIZA PARA ELEGIR", "88 TECLAS", "MITAD BAJA", "MITAD ALTA",
		"RENOMBRAR PERF", "RENOMBRAR PATCH (10)", "ESPACIO", "ATR", "CLR",
		"MIDI NO-SAVER: ON", "MIDI NO-SAVER: OFF",
		// v9.1 complete sweep
		"SOFT THRU", "NIV. SALIDA", "BRILLO PANT", "ANGULO VIS.", "LED TECLAS",
		"SYNC DAC", "OS -> SD",
		"TEST SYNC DAC", "Pulsa SYNC hasta que ambos canales suenen bien", "Toca una nota MIDI o pulsa NOTE para oir", "SYNC (HASTA OK)",
		"SOLO 1", "BYPASS", "ARP OFF",
		"ESTADO", "VOL ACT", "PAN ACT", "TR ACT", "SALIDA", "CANAL",
		"NIV DIG", "BRILLO", "ANGULO", "SAVER", "UNISON",
		"< PG", "PG >",
		"CANAL MIDI", "SALIDA AUDIO", "TRANSPOSICION", "PANORAMA",
		"FUENTE MOD", "DESTINO MOD", "CANTIDAD MOD",
		"EDITAR STEP", "NOTA", "MODALES",
		"GLOBAL", "MICRO", "MIDI", "VEL", "GUARD", "RESET", "Arrastra para dibujar", "NOMBRAR CURVA", "SUAVIZ", "LINEAL", "SUAVE", "DURA", "LOG", "EXP", "FIJA", "TONICA", "CARGAR .SCL (USB)", "PERS. .SCL", "ESCALA MICROTONAL",
		"NOTA", "CC", "PC", "PB", "AT", "CLK", "SYS",
		"CH", "SRC", "PAUSA", "LIVE", "LIMPIAR",
		"LOG USB", "STOP+GUARD", "HEX", "PANIC",
		"ATASC.", "ACT.", "Sin eventos MIDI filtrados", "Sin notas atascadas",
		"PRINC", "EXTRA", "AVANZ", "MOD", "CLK", "VOZ", "VEL",
		"SEQ", "LIBRERIA",
		"ESCUCHAR", "STOP",
		"CARGAR", "GUARD", "DUPLIC", "RENOM", "BORRAR",
		"PRESETS", "USUAR 1-8", "USUAR 9-16", "USUAR 17-24", "USUAR 25-32",
		"(vacio)", "SEQ GUARDADA SD", "SEQ CARGADA", "SEQ DUPLICADA",
		"SEQ RENOMBRADA", "SEQ BORRADA", "MEMORIA LLENA", "PRESET SOLO LECTURA",
		"RENOMBRAR SECUENCIA",
		"DRUM SEQ", "DRUM KIT",
		"MELODIC", "DRUM",
		"LONG", "ACENTO", "LIGADO", "SLIDE", "GATE", "PROB", "RATCH",
		"NIVEL", "AFINAC", "DECAY", "CLICK", "TONO", "MODELO", "PAN",
		"BUS LVL", "DRIVE", "COMP", "SAL", "GOLPE", "RESET",
		"DRUM GUARDADA SD", "DRUM CARGADA",
		"PLAN", "BAJ", "SUB",
		"IGUA", "ACC", "DEC",
		"BUS MASTER", "808 METAL/RUIDO",
		"PAG", "USU 1", "USU 2",
		"SONG",
		"FILA", "REPS", "BLK", "TR", "AÑAD", "SUB", "BAJ",
		"SONG GUARDADA SD", "SONG CARGADA", "BUCLE", "ANT", "SIG",
		"ROLL", "FILL", "MUTE", "SALTO", "SECCIONES",
		"ROLL", "DEF SONG",
		"BOR", "COPI", "PEG",
		"SONG BORRADA", "SONG COPIADA", "SONG PEGADA",
		"SEQ MIDI",
		"LEARN",
		"MAPEOS", "SETS (LIB)", "MUEVE CTRL MIDI...", "SIS",
		"QUITAR", "TODO", "TOCA UN CONTROL",
		"MIDI LEARN GUARDADO", "MAPEO ELIMINADO", "MAPEOS BORRADOS",
		"SET LEARN CARGADO", "SET LEARN GUARDADO", "SET LEARN COPIADO", "SET LEARN PEGADO", "SET LEARN BORRADO",
		"ACTIVA", "TODOS", "BORR. TODO", "RE-APREN"
	}
};

const char *I18nLangCode (TUILang Lang)
{
	unsigned l = (unsigned) Lang;
	if (l >= (unsigned) LangCount) l = 0;
	return s_LangCodes[l];
}

const char *I18nT (TUILang Lang, TI18nKey Key)
{
	unsigned l = (unsigned) Lang;
	unsigned k = (unsigned) Key;
	if (l >= (unsigned) LangCount) l = 0;
	if (k >= (unsigned) K_COUNT) return "";
	return s_Dict[l][k];
}

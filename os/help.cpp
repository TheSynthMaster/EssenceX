#include "help.h"
#include <circle/util.h>

static void CopyTxt (char *pDst, const char *pSrc, unsigned nMax)
{
	if (nMax == 0) return;
	unsigned i = 0;
	while (pSrc && pSrc[i] && i < nMax - 1u) { pDst[i] = pSrc[i]; i++; }
	pDst[i] = '\0';
}

struct THelpText5
{
	const char *pTitle;
	const char *pEn;
	const char *pFr;
	const char *pIt;
	const char *pDe;
	const char *pEs;
};

static const char *PickLang (const THelpText5 &h, TUILang L)
{
	switch (L)
	{
	case LangFR: return h.pFr;
	case LangIT: return h.pIt;
	case LangDE: return h.pDe;
	case LangES: return h.pEs;
	default:     return h.pEn;
	}
}

static void SetHelp (const THelpText5 &h, TUILang L, char *pT, unsigned nT, char *pB, unsigned nB)
{
	CopyTxt (pT, h.pTitle, nT);
	CopyTxt (pB, PickLang (h, L), nB);
}

// Helper: index inside the exact 2-column grid drawn by DrawSubParamGrid()
static int HitSubIdx (unsigned nCount, unsigned nX, unsigned nY)
{
	unsigned rows = (nCount + 1u) >> 1u;
	unsigned rowH = (rows > 7u) ? 35u : ((rows > 5u) ? 40u : 48u);
	unsigned y0 = 84;
	for (unsigned i = 0; i < nCount; i++)
	{
		int x = ((i & 1u) == 0) ? 14 : 406;
		int y = (int) (y0 + (i >> 1u) * rowH);
		if ((int) nX >= x && (int) nX <= x + 380 && (int) nY >= y && (int) nY <= y + (int) rowH - 5)
			return (int) i;
	}
	return -1;
}

// =============================================================================
// Global Header, Encoder Strip & 14 Bottom Tabs
// =============================================================================
static const THelpText5 H_HELP_BTN = { "HELP (?)",
	"Help Mode active. Tap any button, slider, tab or encoder to read its exact purpose. Tap (?) again to exit.",
	"Mode Aide actif. Touchez un bouton, curseur ou onglet pour lire son role exact. (?) pour quitter.",
	"Modalita Help attiva. Tocca qualsiasi tasto, slider, tab o encoder per leggerne lo scopo esatto. (?) per uscire.",
	"Hilfe-Modus aktiv. Tippe auf ein Element fuer dessen exakte Funktion. (?) beendet den Modus.",
	"Modo Ayuda activo. Toca cualquier boton, slider o pestana para leer su funcion exacta. (?) para salir." };
static const THelpText5 H_HEADER_LOGO = { "EssenceX",
	"Open-source bare-metal alternative firmware for the Kodamo EssenceFM MK1 with a 4-core polyphonic engine.",
	"Firmware alternatif open-source bare-metal pour Kodamo EssenceFM MK1 avec moteur 4 coeurs.",
	"Firmware alternativo open-source bare-metal per Kodamo EssenceFM MK1 con motore polifonico 4 core.",
	"Open-Source Bare-Metal-Firmware fuer Kodamo EssenceFM MK1 mit 4-Kern-Synth-Engine.",
	"Firmware alternativo open-source bare-metal para Kodamo EssenceFM MK1 con motor de 4 nucleos." };
static const THelpText5 H_HEADER_PATCH = { "ACTIVE PATCH",
	"Displays active Bank/Slot and patch name. Tap to open the Bank & Patch Picker modal.",
	"Affiche banque/slot/nom du patch actif. Touchez pour ouvrir le selecteur de patch.",
	"Mostra banco, slot e nome della patch attiva. Tocca per aprire il selettore completo banco/patch.",
	"Zeigt Bank, Slot und Patchnamen. Tippen oeffnet die Patch-Auswahl.",
	"Muestra banco, slot y nombre del patch activo. Toca para abrir el selector." };
static const THelpText5 H_HEADER_PART = { "PART 1..4",
	"Switches active multitimbral part (1-4). Green LED indicates enabled status.",
	"Change la partie multitimbrale active (1-4). La LED verte indique si elle est active.",
	"Seleziona la parte multitimbrica attiva (1-4). Il LED verde indica se la parte e' accesa.",
	"Waehlt den aktiven Part (1-4). Die gruene LED zeigt den Aktivstatus.",
	"Selecciona la parte activa (1-4). El LED verde indica si esta activada." };
static const THelpText5 H_HEADER_BPM = { "BPM & VU METERS",
	"Shows current sequencer tempo in BPM and real-time stereo L/R output peak meters.",
	"Affiche le tempo BPM du sequenceur et les vu-metres stereo L/R en temps reel.",
	"Mostra i BPM del sequencer e i VU meter stereo L/R in tempo reale (rosso vicino al clip).",
	"Zeigt Sequencer-BPM und Echtzeit-Stereo-Pegel L/R.",
	"Muestra el tempo BPM y los vumetros estereo L/R." };
static const THelpText5 H_STRIP = { "ENCODER STRIP [1..6]",
	"Shows the 6 parameters mapped to hardware encoders 1-6. Turn a knob or drag horizontally to edit.",
	"Affiche les 6 parametres des encodeurs 1-6. Tournez un bouton ou glissez horizontalement.",
	"Mostra i 6 parametri assegnati agli encoder fisici 1-6. Ruota la manopola o trascina in orizzontale.",
	"Zeigt die 6 Parameter der physischen Encoder 1-6. Drehen oder ziehen zum Editieren.",
	"Muestra los 6 parametros de los encoders 1-6. Gira o arrastra para editar." };
static const THelpText5 H_SUB_SWITCH = { "SUB-TAB",
	"Switches between sub-pages of the current tab so every engine parameter stays cleanly accessible.",
	"Bascule entre les sous-pages de l'onglet actif pour acceder a tous les parametres.",
	"Cambia sottotab nella pagina corrente per accedere in modo pulito a tutti i parametri del motore.",
	"Wechselt zwischen den Unterseiten des aktuellen Tabs.",
	"Cambia entre subpestanas de la pagina actual." };

static const THelpText5 H_TABS[14] = {
	{ "MULTI", "4-part multitimbral mixer.", "Mixeur multitimbral 4 parties.", "Mixer multitimbrico a 4 parti.", "4-Part-Mixer.", "Mezclador 4 partes." },
	{ "PERF", "32-slot Performance Bank Manager (SD).", "Gestionnaire de 32 performances (SD).", "Gestore 32 Performance su SD.", "32-Slot Performance-Manager.", "Gestor 32 Performances." },
	{ "PATCH", "Single patch overview & quick actions.", "Vue patch actif & actions rapides.", "Panoramica patch e azioni rapide.", "Patch-Uebersicht & Aktionen.", "Vista patch y acciones." },
	{ "BANK", "Bank browser A-B Factory / C-Z User & .SYX import.", "Banques A-B/C-Z et import .SYX.", "Browser banchi A-Z e import .SYX da USB.", "Bank-Browser & .SYX-Import.", "Navegador bancos e import .SYX." },
	{ "OSC", "Oscillators 1, 2, 3, Sub, Noise, Ring & FM.", "Oscillateurs 1-3, Sub, Noise, Ring & FM.", "Oscillatori 1-3, Sub, Noise, Ring Mod e FM.", "Oszillatoren 1-3, Sub, Noise, Ring, FM.", "Osciladores 1-3, Sub, Noise, Ring y FM." },
	{ "FILT", "Dual filters (SVF + analog ladder), Link & Saturation.", "Double filtre (SVF + ladder), Link & Sat.", "Doppio filtro (SVF + ladder), Link e Sat.", "Dual-Filter (SVF + Ladder), Link, Sat.", "Doble filtro (SVF + ladder), Link y Sat." },
	{ "ENV", "Amp & Filter ADSST/R envelopes.", "Enveloppes Amp & Filtre ADSST/R.", "Inviluppi Amp e Filtro ADSST/R.", "Amp- & Filter-Huellkurven.", "Envolventes Amp y Filtro." },
	{ "LFO", "3 LFOs, fixed/free targets & clock sync.", "3 LFO, cibles & synchro clock.", "3 LFO, destinazioni e clock sync.", "3 LFOs, Ziele & Clock-Sync.", "3 LFOs, destinos y clock." },
	{ "MOD", "9-slot modulation matrix.", "Matrice de modulation 9 slots.", "Matrice di modulazione a 9 slot.", "9-Slot-Modulationsmatrix.", "Matriz de modulacion 9 slots." },
	{ "FX", "Master FX: Delay/Reverb, Chorus, Phaser, Drive, EQ.", "Effets: Delay/Rev, Chorus, Phaser, Drive.", "Effetti: Delay/Reverb, Chorus, Phaser, Drive, EQ.", "Effekte: Delay/Rev, Chorus, Phaser, Drive.", "Efectos: Delay/Rev, Chorus, Phaser, Drive." },
	{ "ARP", "Arpeggiator, Voice globals & Velocity.", "Arpegiateur, Voix globales & Velocite.", "Arpeggiatore, parametri Voce e Velocity.", "Arpeggiator, Voice & Velocity.", "Arpegiador, Voz y Velocity." },
	{ "SEQ", "16-step live sequencer.", "Sequenceur live 16 pas.", "Sequencer live 16 step.", "16-Step-Sequencer.", "Secuenciador 16 pasos." },
	{ "GLO", "Global prefs, Microtonality & MIDI Monitor.", "Prefs globales, Microtonalite & MIDI.", "Preferenze globali, Microtonalita e MIDI Monitor.", "Globale Prefs, Mikroton & MIDI.", "Ajustes, Microtonalidad y MIDI." },
	{ "CRED", "Version, credits & hardware info.", "Version, credits & materiel.", "Versione, crediti e info hardware.", "Version, Credits & Hardware.", "Version, creditos y hardware." }
};

// =============================================================================
// OSC -> MAIN (every single slider & FM Mode box)
// =============================================================================
static const THelpText5 H_O1_SHP = { "O1 SHAPE (byte 17)",
	"Morphs Oscillator 1 waveform continuously from sawtooth (0) through triangle to square/pulse (127).",
	"Fait varier la forme d'onde Osc 1 de dent de scie (0) a triangle puis carre (127).",
	"Trasforma la forma d'onda di Osc 1 con continuita' da dente di sega (0) a triangolare fino a quadra/pulse (127).",
	"Morpht Oszillator 1 von Saegezahn (0) ueber Dreieck zu Rechteck/Puls (127).",
	"Transforma Osc 1 de sierra (0) a triangulo y pulso/cuadrada (127)." };
static const THelpText5 H_O1_PW = { "O1 PW (byte 18)",
	"Pulse Width for Oscillator 1 when using square/pulse shapes; modulates harmonic content.",
	"Largeur d'impulsion d'Osc 1 pour les ondes carrees/pulse.",
	"Pulse Width (larghezza impulso) di Osc 1: cambia drasticamente le armoniche con onde quadre/pulse.",
	"Pulsbreite von Oszillator 1 fuer Rechteck/Puls-Wellenformen.",
	"Ancho de pulso de Osc 1 para ondas cuadradas/pulso." };
static const THelpText5 H_O1_WAV = { "O1 WAVE (byte 19)",
	"Selects the spectral wavetable / wave index for Oscillator 1 when using wavetable shapes.",
	"Choisit la table d'ondes de l'Oscillateur 1.",
	"Seleziona la wavetable/forma spettrale di base per l'Oscillatore 1.",
	"Waehlt die Wavetable fuer Oszillator 1.",
	"Selecciona la wavetable del Oscilador 1." };
static const THelpText5 H_O1_SEM = { "O1 SEMI (byte 20)",
	"Coarse tuning of Oscillator 1 in semitones (bipolar, centered at 0).",
	"Accordage grossier d'Osc 1 en demi-tons (bipolaire, centre a 0).",
	"Intonazione in semitoni di Osc 1 (bipolare, centrato su 0).",
	"Grobstimmung von Oszillator 1 in Halbtoenen (bipolar, Mitte 0).",
	"Afinacion en semitonos de Osc 1 (bipolar, centro 0)." };
static const THelpText5 H_O2_SHP = { "O2 SHAPE (byte 22)",
	"Morphs Oscillator 2 waveform continuously from sawtooth (0) to square/pulse (127).",
	"Fait varier la forme d'onde Osc 2 de dent de scie (0) a carre (127).",
	"Trasforma la forma d'onda di Osc 2 da dente di sega (0) a quadra/pulse (127).",
	"Morpht Oszillator 2 von Saegezahn (0) zu Rechteck/Puls (127).",
	"Transforma Osc 2 de sierra (0) a cuadrada/pulso (127)." };
static const THelpText5 H_O2_PW = { "O2 PW (byte 23)",
	"Pulse Width for Oscillator 2 pulse/square waves.",
	"Largeur d'impulsion d'Osc 2.",
	"Pulse Width (larghezza impulso) dell'Oscillatore 2.",
	"Pulsbreite von Oszillator 2.",
	"Ancho de pulso de Osc 2." };
static const THelpText5 H_O2_DET = { "O2 DETUNE (byte 26)",
	"Fine detuning of Oscillator 2 against Oscillator 1 for chorus-like beating and thickness.",
	"Desaccord fin d'Osc 2 par rapport a Osc 1 pour epaissir le son.",
	"Detune fine di Osc 2 rispetto a Osc 1 per creare battimenti e spessore analogico.",
	"Feinverstimmung von Oszillator 2 gegen Oszillator 1 fuer fetteren Klang.",
	"Desafinacion fina de Osc 2 respecto a Osc 1." };
static const THelpText5 H_O2_FM = { "O2 FM AMT (byte 27)",
	"Frequency Modulation depth applied to Oscillator 2. Modulator source is set by FM MODE (POS-TRI/TRI/WAVE/NOISE).",
	"Profondeur de modulation FM appliquee a Osc 2. La source est reglee par FM MODE.",
	"Quantita' di modulazione FM applicata a Osc 2. La sorgente si sceglie nel box FM MODE.",
	"FM-Modulationstiefe auf Oszillator 2. Quelle wird ueber FM MODE gewaehlt.",
	"Profundidad FM aplicada a Osc 2. La fuente se elige en FM MODE." };
static const THelpText5 H_OSC_FMMODE = { "FM MODE (byte 162)",
	"Cycles FM modulator source feeding Osc 2: 0=POS-TRI, 1=TRI, 2=WAVE (Osc 1 wave), 3=NOISE -> FM -> OSC2. Also mapped to Encoder 6.",
	"Change la source FM vers Osc 2 : 0=POS-TRI, 1=TRI, 2=WAVE (Osc 1), 3=NOISE. Encodeur 6.",
	"Cicla la sorgente FM verso Osc 2: 0=POS-TRI, 1=TRI, 2=WAVE (onda Osc 1), 3=NOISE -> FM -> OSC2. Anche su Encoder 6.",
	"Waehlt FM-Quelle fuer Osc 2: 0=POS-TRI, 1=TRI, 2=WAVE (Osc 1), 3=NOISE. Auch Encoder 6.",
	"Cambia la fuente FM hacia Osc 2: 0=POS-TRI, 1=TRI, 2=WAVE (Osc 1), 3=NOISE. Tambien Encoder 6." };
static const THelpText5 H_OSC_BAL = { "OSC BAL (byte 33)",
	"Crossfades volume balance between Oscillator 1 (-64 = full Osc 1) and Oscillator 2 (+63 = full Osc 2).",
	"Balance de volume entre Osc 1 (-64) et Osc 2 (+63).",
	"Bilanciamento volume tra Osc 1 (-64 = solo Osc 1) e Osc 2 (+63 = solo Osc 2).",
	"Lautstaerke-Balance zwischen Oszillator 1 (-64) und Oszillator 2 (+63).",
	"Balance de volumen entre Osc 1 (-64) y Osc 2 (+63)." };
static const THelpText5 H_OSC_SUB = { "SUB LVL (byte 34)",
	"Volume of the Sub Oscillator one octave below Osc 1. Set waveform in EXTRA -> SUB SHAPE.",
	"Volume du Sub-Oscillateur une octave sous Osc 1. Forme dans EXTRA -> SUB SHAPE.",
	"Volume del Sub Oscillatore (un'ottava sotto Osc 1). Forma d'onda in EXTRA -> SUB SHAPE.",
	"Lautstaerke des Sub-Oszillators (-1 Oktave). Wellenform unter EXTRA -> SUB SHAPE.",
	"Volumen del Sub Oscilador (-1 octava). Forma en EXTRA -> SUB SHAPE." };
static const THelpText5 H_OSC_NZ = { "NOISE LVL (byte 37)",
	"Noise generator level mixed into the filters. Color/tilt is controlled in EXTRA -> NOISE COL.",
	"Niveau du generateur de bruit. Couleur reglee dans EXTRA -> NOISE COL.",
	"Livello del generatore di rumore inviato ai filtri. Il colore si regola in EXTRA -> NOISE COL.",
	"Rauschpegel vor dem Filter. Klangfarbe unter EXTRA -> NOISE COL.",
	"Nivel del generador de ruido. Color en EXTRA -> NOISE COL." };
static const THelpText5 H_OSC_DRV = { "DRIVE / OSC VOL (byte 36)",
	"Oscillator mixer level into the filters; above 64 it drives the saturation stage (SAT TYPE in FILT -> ADV).",
	"Niveau d'entree vers les filtres; au-dela de 64 active la saturation (SAT TYPE).",
	"Livello del mix oscillatori verso i filtri; sopra 64 spinge la saturazione (SAT TYPE in FILT -> ADV).",
	"Oszillator-Pegel ins Filter; ueber 64 steuert er die Saettigung (SAT TYPE).",
	"Nivel de mezcla hacia los filtros; sobre 64 activa la saturacion (SAT TYPE)." };

// =============================================================================
// OSC -> EXTRA (10 individual params)
// =============================================================================
static const THelpText5 H_OSC_EXTRA[10] = {
	{ "O1 KEYTRK (21)", "Oscillator 1 pitch keyboard tracking (-64..+63). 0=fixed pitch, +32=normal 1V/oct tracking.", "Suivi clavier pitch Osc 1.", "Key tracking intonazione Osc 1 (-64..+63). +32=normale, 0=nota fissa.", "Tonhoehen-Keytracking fuer Osc 1.", "Seguimiento de teclado de Osc 1." },
	{ "O2 WAVE (24)", "Selects the spectral wavetable / wave index for Oscillator 2.", "Table d'ondes de l'Oscillateur 2.", "Seleziona la wavetable/forma spettrale di base per l'Oscillatore 2.", "Wavetable fuer Oszillator 2.", "Wavetable de Oscilador 2." },
	{ "O2 SEMI (25)", "Coarse pitch offset of Oscillator 2 in semitones (bipolar).", "Accordage Osc 2 en demi-tons.", "Intonazione grossolana di Osc 2 in semitoni (bipolare).", "Grobstimmung Osc 2 in Halbtoenen.", "Afinacion en semitonos de Osc 2." },
	{ "O2 KEYTRK (31)", "Oscillator 2 pitch keyboard tracking (-64..+63).", "Suivi clavier pitch Osc 2.", "Key tracking intonazione Osc 2 (-64..+63).", "Tonhoehen-Keytracking fuer Osc 2.", "Seguimiento de teclado de Osc 2." },
	{ "O2 SYNC (28)", "Hard Sync: resets Oscillator 2 phase whenever Oscillator 1 completes a cycle for classic aggressive sync leads.", "Hard Sync: reinitialise Osc 2 sur le cycle d'Osc 1.", "Hard Sync: riazzera la fase di Osc 2 ad ogni ciclo di Osc 1 per suoni lead taglienti.", "Hard Sync: setzt Osc 2 bei jedem Zyklus von Osc 1 zurueck.", "Hard Sync: reinicia Osc 2 en cada ciclo de Osc 1." },
	{ "O2 FE->PCH (29)", "Bipolar modulation amount from the Filter Envelope to Oscillator 2 pitch.", "Modulation de l'enveloppe filtre vers le pitch Osc 2.", "Modulazione bipolare dell'inviluppo Filtro sul pitch di Osc 2.", "Filter-Huellkurve auf Tonhoehe von Osc 2.", "Envolvente de filtro al pitch de Osc 2." },
	{ "O2 FE->FM (30)", "Bipolar modulation amount from the Filter Envelope to Oscillator 2 FM depth.", "Modulation de l'enveloppe filtre vers la profondeur FM.", "Modulazione bipolare dell'inviluppo Filtro sulla profondita' FM di Osc 2.", "Filter-Huellkurve auf FM-Tiefe von Osc 2.", "Envolvente de filtro a la profundidad FM." },
	{ "SUB SHAPE (35)", "Morphs the Sub Oscillator waveform (square to triangle/sine character).", "Forme d'onde du Sub-Oscillateur.", "Cambia la forma d'onda del Sub Oscillatore (da quadra a triangolare).", "Wellenform des Sub-Oszillators.", "Forma de onda del Sub Oscilador." },
	{ "RING MOD (38)", "Ring Modulator level multiplying Osc 1 x Osc 2 for metallic, bell-like and inharmonic tones.", "Niveau du modulateur en anneau (Osc 1 x Osc 2).", "Livello Ring Modulator (Osc 1 x Osc 2): crea timbri metallici, campane e armoniche inarmoniche.", "Ringmodulator-Pegel (Osc 1 x Osc 2) fuer metallische Klaenge.", "Nivel Ring Modulator (Osc 1 x Osc 2)." },
	{ "NOISE COL (39)", "Noise color tilt filter (darker low-passed noise to bright high-passed hiss).", "Couleur/filtre du bruit (grave a brillant).", "Colore del rumore: da scuro (passa-basso) a brillante (passa-alto).", "Klangfarbe des Rauschens (dunkel bis hell).", "Color del ruido (oscuro a brillante)." }
};

// =============================================================================
// OSC -> OSC 3 (4 individual params)
// =============================================================================
static const THelpText5 H_OSC3[4] = {
	{ "O3 MODE (169)", "Selects Oscillator 3 mode/waveform (0 = OFF, 1..7 = active slave/wave oscillator modes).", "Mode/onde du 3e oscillateur (0=OFF, 1..7=actif).", "Modalita'/forma d'onda del 3° oscillatore (0 = OFF, 1..7 = attivo).", "Modus/Wellenform von Oszillator 3 (0=AUS, 1..7=aktiv).", "Modo/forma del oscilador 3 (0=OFF, 1..7=activo)." },
	{ "O3 VOL (170)", "Output volume of Oscillator 3 mixed with Osc 1 and Osc 2.", "Volume de l'Oscillateur 3.", "Volume di uscita di Oscillator 3 miscelato con Osc 1 e Osc 2.", "Lautstaerke von Oszillator 3.", "Volumen del Oscilador 3." },
	{ "O3 SEMI (171)", "Coarse semitone offset of Oscillator 3 (bipolar).", "Accordage Osc 3 en demi-tons.", "Trasposizione in semitoni di Oscillator 3 (bipolare).", "Grobstimmung von Oszillator 3 in Halbtoenen.", "Afinacion en semitonos de Osc 3." },
	{ "O3 DETUNE (172)", "Fine detuning of Oscillator 3 (bipolar) for huge triple-oscillator unison stacks.", "Desaccord fin d'Osc 3 (bipolaire).", "Detune fine di Oscillator 3 (bipolare) per suoni corposi a 3 oscillatori.", "Feinverstimmung von Oszillator 3 (bipolar).", "Desafinacion fina de Osc 3." }
};

// =============================================================================
// FILT -> MAIN (all pills + all 8 individual sliders)
// =============================================================================
static const THelpText5 H_FILT_LINK = { "FILTER LINK (160)",
	"ON: Filter 2 Cutoff tracks Filter 1 Cutoff as a relative offset. OFF: Filter 1 and Filter 2 cutoffs are independent.",
	"ON : Cutoff 2 suit Cutoff 1 en offset. OFF : filtres independants.",
	"ON: il Cutoff di Filtro 2 segue Filtro 1 come offset relativo. OFF: i due cutoff sono indipendenti.",
	"ON: Cutoff 2 folgt Cutoff 1 als Offset. OFF: beide Filter unabhaengig.",
	"ON: Cutoff 2 sigue a Cutoff 1. OFF: ambos filtros independientes." };
static const THelpText5 H_FILT_MODE1 = { "F1 MODE (51)",
	"All 8 real modes: LP/HP/BP/BS (2-pole SVF), ATT (-25dB), AN2 (2-pole analog ladder), BYP (bypass F1), AN4 (4-pole analog ladder).",
	"8 modes : LP/HP/BP/BS (SVF), ATT (-25dB), AN2 (ladder 2 poles), BYP (bypass), AN4 (ladder 4 poles).",
	"Tutte le 8 modalita': LP/HP/BP/BS (SVF digitale), ATT (-25dB), AN2 (ladder 2 poli), BYP (bypass F1), AN4 (ladder 4 poli).",
	"Alle 8 Modi: LP/HP/BP/BS (SVF), ATT (-25dB), AN2 (2-Pol-Ladder), BYP, AN4 (4-Pol-Ladder).",
	"8 modos: LP/HP/BP/BS (SVF), ATT (-25dB), AN2 (ladder 2p), BYP, AN4 (ladder 4p)." };
static const THelpText5 H_FILT_MODE2 = { "F2 MODE (52)",
	"Filter 2 response: LP (low-pass), HP (high-pass), BP (band-pass), BS (band-stop / notch).",
	"Mode Filtre 2 : LP, HP, BP ou BS (notch).",
	"Risposta del Filtro 2: LP (passa-basso), HP (passa-alto), BP (passa-banda) o BS (notch).",
	"Modus von Filter 2: LP, HP, BP oder BS (Notch).",
	"Modo del Filtro 2: LP, HP, BP o BS (notch)." };
static const THelpText5 H_FILT_ROUTE = { "ROUTING (53)",
	"SER4: serial 4-pole. SER6: steeper serial 6-pole. PAR4: parallel mix. SPLT: stereo split (F1 Left, F2 Right).",
	"SER4 : serie 4 poles. SER6 : serie 6 poles. PAR4 : parallele. SPLT : stereo split.",
	"SER4: seriale 4 poli. SER6: seriale 6 poli. PAR4: parallelo. SPLT: stereo split (F1 sin, F2 des).",
	"SER4: seriell 4p. SER6: seriell 6p. PAR4: parallel. SPLT: Stereo-Split.",
	"SER4: serie 4p. SER6: serie 6p. PAR4: paralelo. SPLT: estereo split." };
static const THelpText5 H_F1_CUT = { "F1 CUTOFF (40)", "Filter 1 cutoff frequency. If LINK is ON, moving this shifts Filter 2 too.", "Frequence de coupure Filtre 1.", "Frequenza di taglio Filtro 1. Se LINK e' ON sposta anche Filtro 2.", "Cutoff-Frequenz von Filter 1.", "Frecuencia de corte Filtro 1." };
static const THelpText5 H_F1_RES = { "F1 RESO (42)", "Filter 1 resonance emphasis at the cutoff frequency.", "Resonance du Filtre 1.", "Risonanza del Filtro 1 attorno alla frequenza di taglio.", "Resonanz von Filter 1.", "Resonancia Filtro 1." };
static const THelpText5 H_F1_ENV = { "F1 ENV AMT (44)", "Filter Envelope modulation depth on Filter 1 cutoff (polarity in FILT -> ADV).", "Quantite d'enveloppe sur Filtre 1.", "Intensita' inviluppo filtro sul cutoff del Filtro 1 (polarita' in ADV).", "Huellkurven-Tiefe auf Filter 1.", "Intensidad envolvente en Filtro 1." };
static const THelpText5 H_F1_KF  = { "F1 KEY TRK (46)", "Keyboard tracking for Filter 1 cutoff (bipolar, base note in FILT -> ADV).", "Suivi clavier Filtre 1.", "Key tracking del cutoff di Filtro 1 (nota base in FILT -> ADV).", "Keytracking fuer Filter 1.", "Seguimiento teclado Filtro 1." };
static const THelpText5 H_F2_CUT = { "F2 CUT / OFS (41)", "Filter 2 cutoff frequency (direct when LINK=OFF, relative offset from F1 when LINK=ON).", "Cutoff Filtre 2 (direct ou offset selon LINK).", "Cutoff Filtro 2 (diretto se LINK=OFF, offset relativo da F1 se LINK=ON).", "Cutoff Filter 2 (direkt oder Offset je nach LINK).", "Corte Filtro 2 (directo u offset segun LINK)." };
static const THelpText5 H_F2_RES = { "F2 RESO (43)", "Filter 2 resonance emphasis at the cutoff frequency.", "Resonance du Filtre 2.", "Risonanza del Filtro 2.", "Resonanz von Filter 2.", "Resonancia Filtro 2." };
static const THelpText5 H_F_BAL  = { "FILTER BAL (48)", "Balance between Filter 1 (-64) and Filter 2 (+63). In SER4/6 at -64 bypasses F2.", "Balance entre Filtre 1 (-64) et Filtre 2 (+63).", "Bilanciamento tra Filtro 1 (-64) e Filtro 2 (+63). In SER4/6 a -64 esclude F2.", "Balance zwischen Filter 1 (-64) und Filter 2 (+63).", "Balance entre Filtro 1 (-64) y Filtro 2 (+63)." };

// =============================================================================
// FILT -> ADV (6 individual params)
// =============================================================================
static const THelpText5 H_FILT_ADV[6] = {
	{ "SAT TYPE (49)", "Selects waveshaper/saturation algorithm (0=OFF, 1..14 = soft, hard, tube, digital, sine fold, rectifier, etc.).", "Algorithme de saturation/waveshaper (0..14).", "Seleziona il tipo di saturazione/waveshaper tra i filtri (0=OFF, 1..14).", "Saettigungs-/Waveshaper-Typ (0..14).", "Tipo de saturacion/waveshaper (0..14)." },
	{ "F2 ENV AMT (45)", "Filter Envelope depth sent to Filter 2 cutoff.", "Quantite d'enveloppe vers Filtre 2.", "Quantita' dell'inviluppo Filtro inviata al cutoff del Filtro 2.", "Huellkurven-Tiefe fuer Filter 2.", "Intensidad envolvente en Filtro 2." },
	{ "F2 KEYTRK (47)", "Keyboard tracking for Filter 2 cutoff (bipolar).", "Suivi clavier du Filtre 2.", "Key tracking per il cutoff di Filtro 2 (bipolare).", "Keytracking fuer Filter 2.", "Seguimiento teclado Filtro 2." },
	{ "F1 ENV POL (158)", "Filter 1 envelope polarity: ON (+, upward sweep) or OFF (-, inverted sweep).", "Polarite enveloppe Filtre 1 (+/-).", "Polarita' inviluppo Filtro 1: ON (positivo) o OFF (invertito).", "Polaritaet Filter-1-Huellkurve (+/-).", "Polaridad envolvente Filtro 1 (+/-)." },
	{ "F2 ENV POL (159)", "Filter 2 envelope polarity: ON (+, upward sweep) or OFF (-, inverted sweep).", "Polarite enveloppe Filtre 2 (+/-).", "Polarita' inviluppo Filtro 2: ON (positivo) o OFF (invertito).", "Polaritaet Filter-2-Huellkurve (+/-).", "Polaridad envolvente Filtro 2 (+/-)." },
	{ "FILT BASE (161)", "MIDI key note used as the 0-offset pivot for Filter 1 & 2 keyboard tracking.", "Note de reference pour le suivi clavier des filtres.", "Nota MIDI di riferimento (pivot) per il key tracking dei filtri.", "Basisnote fuer das Filter-Keytracking.", "Nota base para seguimiento de teclado." }
};

// =============================================================================
// ENV (all 10 individual sliders)
// =============================================================================
static const THelpText5 H_ENV_ATK = { "ENV ATTACK", "Time from note-on to peak level.", "Temps d'attaque.", "Tempo di salita da nota premuta al picco.", "Anstiegszeit.", "Tiempo de ataque." };
static const THelpText5 H_ENV_DEC = { "ENV DECAY", "Time to fall from peak to sustain level.", "Temps de declin vers le sustain.", "Tempo di discesa dal picco al livello di sustain.", "Abfallzeit zum Sustain.", "Tiempo de caida." };
static const THelpText5 H_ENV_SUS = { "ENV SUSTAIN", "Held level while a key stays pressed.", "Niveau maintenu pendant la note.", "Livello mantenuto finche' il tasto resta premuto.", "Haltepegel waehrend der Note.", "Nivel mantenido." };
static const THelpText5 H_ENV_ST  = { "ENV SUSTAIN TIME (ST)", "Bipolar slope during sustain: negative decays toward 0, 0 holds flat, positive rises toward peak.", "Pente bipolaire pendant le sustain (- chute, 0 plat, + monte).", "Pendenza bipolare durante il sustain: negativo scende a 0, 0 resta piatto, positivo sale verso il picco.", "Bipolare Sustain-Neigung (- abfallend, 0 flach, + steigend).", "Pendiente bipolar en sustain (- cae, 0 plano, + sube)." };
static const THelpText5 H_ENV_REL = { "ENV RELEASE", "Fade-out time after note-off.", "Temps de relachement apres note-off.", "Tempo di estinzione dopo il rilascio del tasto.", "Ausklingzeit nach Note-Off.", "Tiempo de liberacion." };

// =============================================================================
// LFO -> MOD (16) & CLK (13)
// =============================================================================
static const THelpText5 H_LFO_MOD[16] = {
	{ "L1 ENV (69)", "LFO 1 single-cycle envelope mode (ON=plays once like an envelope, OFF=free cyclic).", "LFO 1 mode enveloppe (1 cycle).", "LFO 1 in modalita' inviluppo (ON=un solo ciclo, OFF=ciclico).", "LFO 1 Huellkurven-Modus (einmalig).", "LFO 1 modo envolvente (1 ciclo)." },
	{ "L2 ENV (81)", "LFO 2 single-cycle envelope mode.", "LFO 2 mode enveloppe.", "LFO 2 in modalita' inviluppo (un solo ciclo).", "LFO 2 Huellkurven-Modus.", "LFO 2 modo envolvente." },
	{ "L1 MODE (70)", "LFO 1 voice mode: ON=Poly (per voice), OFF=Mono (shared across voices).", "LFO 1 Poly / Mono.", "Modalita' LFO 1: ON=Polifonico (per voce), OFF=Monofonico (condiviso).", "LFO 1 Poly / Mono.", "LFO 1 Poly / Mono." },
	{ "L2 MODE (82)", "LFO 2 voice mode: Poly or Mono.", "LFO 2 Poly / Mono.", "Modalita' LFO 2: Polifonico o Monofonico.", "LFO 2 Poly / Mono.", "LFO 2 Poly / Mono." },
	{ "L1 KEYTRK (72)", "LFO 1 rate keyboard tracking.", "Suivi clavier vitesse LFO 1.", "Key tracking sulla velocita' di LFO 1.", "Keytracking fuer LFO-1-Tempo.", "Seguimiento teclado velocidad LFO 1." },
	{ "L2 KEYTRK (84)", "LFO 2 rate keyboard tracking.", "Suivi clavier vitesse LFO 2.", "Key tracking sulla velocita' di LFO 2.", "Keytracking fuer LFO-2-Tempo.", "Seguimiento teclado velocidad LFO 2." },
	{ "L1 TRIG (73)", "LFO 1 retrigger start phase on note-on (0=free running).", "Phase de retrigger LFO 1.", "Fase iniziale di retrigger di LFO 1 al note-on (0=free).", "Trigger-Startphase LFO 1.", "Fase inicial trigger LFO 1." },
	{ "L2 TRIG (85)", "LFO 2 retrigger start phase on note-on (0=free running).", "Phase de retrigger LFO 2.", "Fase iniziale di retrigger di LFO 2 al note-on (0=free).", "Trigger-Startphase LFO 2.", "Fase inicial trigger LFO 2." },
	{ "L1->OSC2 (75)", "Fixed LFO 1 depth to Oscillator 2 pitch.", "Modulation LFO 1 vers pitch Osc 2.", "Modulazione fissa di LFO 1 sul pitch di Osc 2.", "LFO 1 auf Tonhoehe Osc 2.", "LFO 1 al pitch de Osc 2." },
	{ "L2->FM (87)", "Fixed LFO 2 depth to Oscillator 2 FM amount.", "Modulation LFO 2 vers FM.", "Modulazione fissa di LFO 2 sulla profondita' FM.", "LFO 2 auf FM-Tiefe.", "LFO 2 a la profundidad FM." },
	{ "L1->PW (76)", "Fixed LFO 1 depth to Pulse Width.", "Modulation LFO 1 vers PW.", "Modulazione fissa di LFO 1 sulla Pulse Width.", "LFO 1 auf Pulsbreite.", "LFO 1 a ancho de pulso." },
	{ "L2->CUT1 (88)", "Fixed LFO 2 depth to Filter 1 Cutoff.", "Modulation LFO 2 vers Cutoff 1.", "Modulazione fissa di LFO 2 sul Cutoff del Filtro 1.", "LFO 2 auf Cutoff 1.", "LFO 2 al corte Filtro 1." },
	{ "L1->RESO (77)", "Fixed LFO 1 depth to Filter Resonance.", "Modulation LFO 1 vers Resonance.", "Modulazione fissa di LFO 1 sulla Risonanza filtri.", "LFO 1 auf Resonanz.", "LFO 1 a la resonancia." },
	{ "L2->CUT2 (89)", "Fixed LFO 2 depth to Filter 2 Cutoff.", "Modulation LFO 2 vers Cutoff 2.", "Modulazione fissa di LFO 2 sul Cutoff del Filtro 2.", "LFO 2 auf Cutoff 2.", "LFO 2 al corte Filtro 2." },
	{ "L1->FGAIN (78)", "Fixed LFO 1 depth to Filter Gain / Drive.", "Modulation LFO 1 vers Filter Gain.", "Modulazione fissa di LFO 1 sul Filter Gain.", "LFO 1 auf Filter-Gain.", "LFO 1 a ganancia de filtro." },
	{ "L2->PAN (90)", "Fixed LFO 2 depth to Stereo Pan (auto-pan).", "Modulation LFO 2 vers Pan.", "Modulazione fissa di LFO 2 sul Pan stereo (auto-pan).", "LFO 2 auf Panorama.", "LFO 2 al panorama." }
};

static const THelpText5 H_LFO_CLK[13] = {
	{ "L1 DEST (207)", "Assignable destination index (0..119) for LFO 1.", "Destination assignable pour LFO 1.", "Indice destinazione assegnabile (0..119) per LFO 1.", "Freies Modulationsziel fuer LFO 1.", "Destino asignable para LFO 1." },
	{ "L1 AMT (208)", "Depth sent by LFO 1 to its assignable destination (bipolar).", "Intensite assignable de LFO 1.", "Intensita' bipolare di LFO 1 verso la destinazione assegnata.", "Staerke von LFO 1 auf sein freies Ziel.", "Profundidad asignable de LFO 1." },
	{ "L2 DEST (209)", "Assignable destination index (0..119) for LFO 2.", "Destination assignable pour LFO 2.", "Indice destinazione assegnabile (0..119) per LFO 2.", "Freies Modulationsziel fuer LFO 2.", "Destino asignable para LFO 2." },
	{ "L2 AMT (210)", "Depth sent by LFO 2 to its assignable destination (bipolar).", "Intensite assignable de LFO 2.", "Intensita' bipolare di LFO 2 verso la destinazione assegnata.", "Staerke von LFO 2 auf sein freies Ziel.", "Profundidad asignable de LFO 2." },
	{ "L3 MODE (137)", "LFO 3 voice mode: Poly or Mono.", "LFO 3 Poly / Mono.", "Modalita' LFO 3: Polifonico o Monofonico.", "LFO 3 Poly / Mono.", "LFO 3 Poly / Mono." },
	{ "L3 KEYTRK (138)", "LFO 3 rate keyboard tracking.", "Suivi clavier vitesse LFO 3.", "Key tracking sulla velocita' di LFO 3.", "Keytracking fuer LFO-3-Tempo.", "Seguimiento teclado velocidad LFO 3." },
	{ "L3 FADE (141)", "Fade-in delay time before LFO 3 reaches full modulation depth.", "Temps de fade-in de LFO 3.", "Tempo di fade-in prima che LFO 3 raggiunga la piena intensita'.", "Einblendzeit (Fade-In) fuer LFO 3.", "Tiempo de fade-in de LFO 3." },
	{ "PATCH TEMPO (144)", "Per-patch internal clock tempo used when no external MIDI clock is present.", "Tempo interne du patch.", "Tempo interno della patch usato quando non arriva clock MIDI esterno.", "Internes Patch-Tempo.", "Tempo interno del patch." },
	{ "CLK ARP (145)", "Arpeggiator clock sync divider (0=off, 1..16 = note divisions).", "Diviseur clock de l'arpegiateur.", "Divisore di sincronizzazione al clock per l'arpeggiatore.", "Clock-Teiler fuer den Arpeggiator.", "Divisor de clock para el arpegiador." },
	{ "CLK LFO1 (146)", "LFO 1 clock sync divider (0=free rate, 1..16 = synced).", "Diviseur clock LFO 1.", "Divisore clock per LFO 1 (0=libero).", "Clock-Teiler fuer LFO 1.", "Divisor de clock LFO 1." },
	{ "CLK LFO2 (147)", "LFO 2 clock sync divider (0=free rate, 1..16 = synced).", "Diviseur clock LFO 2.", "Divisore clock per LFO 2 (0=libero).", "Clock-Teiler fuer LFO 2.", "Divisor de clock LFO 2." },
	{ "CLK DELAY (148)", "Delay effect clock sync divider (0=free ms, 1..16 = synced).", "Diviseur clock du Delay.", "Divisore clock per il tempo del Delay (0=ms liberi).", "Clock-Teiler fuer das Delay.", "Divisor de clock para Delay." },
	{ "CLK LFO3 (149)", "LFO 3 clock sync divider (0=free rate, 1..16 = synced).", "Diviseur clock LFO 3.", "Divisore clock per LFO 3 (0=libero).", "Clock-Teiler fuer LFO 3.", "Divisor de clock LFO 3." }
};

// =============================================================================
// ARP -> VOICE (14) & VEL (10)
// =============================================================================
static const THelpText5 H_VOICE[14] = {
	{ "PORTAMENTO (5)", "Pitch glide time between consecutive played notes.", "Temps de glissando entre deux notes.", "Tempo di portamento/glide tra una nota e la successiva.", "Gleitzeit (Portamento) zwischen Noten.", "Tiempo de portamento entre notas." },
	{ "PATCH PAN (10)", "Stereo panorama position of the patch (-64 left, 0 center, +63 right).", "Panorama stereo du patch.", "Posizione stereo del suono (-64 sx, 0 centro, +63 dx).", "Stereo-Panorama des Patches.", "Panorama estereo del patch." },
	{ "PATCH VOL (91)", "Master output level of this patch.", "Volume principal de ce patch.", "Livello generale di uscita della patch.", "Gesamtlautstaerke dieses Patches.", "Volumen maestro del patch." },
	{ "TRANSPOSE (93)", "Global patch pitch transposition in semitones (bipolar).", "Transposition globale en demi-tons.", "Trasposizione globale in semitoni della patch (bipolare).", "Globale Transposition in Halbtoenen.", "Transposicion global en semitonos." },
	{ "KEY MODE (94)", "Voice allocation mode (0=Poly, 1=Mono1, 2=Mono2, 3=Mono3/Legato).", "Mode de jeu (Poly / Mono / Legato).", "Modalita' allocazione voci (0=Poly, 1..3 = varianti Mono/Legato).", "Stimmenmodus (Poly / Mono / Legato).", "Modo de voces (Poly / Mono / Legato)." },
	{ "UNISON (97)", "Number of stacked voices played per note (0=OFF, 1..16).", "Nombre de voix empilees par note.", "Numero di voci sovrapposte per ogni nota suonata (0=OFF, 1..16).", "Anzahl gestapelter Unison-Stimmen.", "Numero de voces unison por nota." },
	{ "UNI DETUNE (98)", "Pitch spread between stacked unison voices.", "Desaccord entre voix d'unisson.", "Quantita' di detune tra le voci unison sovrapposte.", "Verstimmung der Unison-Stimmen.", "Desafinacion de voces unison." },
	{ "UNI SPREAD (99)", "Stereo width across unison voices.", "Largeur stereo de l'unisson.", "Apertura stereo delle voci unison.", "Stereo-Breite der Unison-Stimmen.", "Anchura estereo unison." },
	{ "UNI PHASE (100)", "LFO phase offset across unison voices for wider animated movement.", "Decalage de phase LFO entre voix d'unisson.", "Sfasamento LFO tra le voci unison per maggiore movimento stereo.", "LFO-Phasenversatz der Unison-Stimmen.", "Desfase LFO entre voces unison." },
	{ "SMOOTH (153)", "Parameter smoothing speed for zipper-free realtime tweaks.", "Lissage des changements de parametres.", "Velocita' di smoothing dei parametri per evitare scatti audio.", "Parameter-Glaettung.", "Suavizado de parametros." },
	{ "BEND UP (154)", "Pitch bend upward range in semitones (0..48).", "Plage de pitch bend vers le haut (demi-tons).", "Estensione pitch bend verso l'alto in semitoni (0..48).", "Pitchbend-Bereich nach oben (Halbtoene).", "Rango pitch bend arriba (semitonos)." },
	{ "BEND DN (155)", "Pitch bend downward range in semitones (0..48).", "Plage de pitch bend vers le bas (demi-tons).", "Estensione pitch bend verso il basso in semitoni (0..48).", "Pitchbend-Bereich nach unten (Halbtoene).", "Rango pitch bend abajo (semitonos)." },
	{ "INIT PHASE (163)", "Free-running vs reset initial oscillator phase on every note-on.", "Phase initiale des oscillateurs (libre/fixe).", "Fase iniziale degli oscillatori (libera oppure azzerata ad ogni nota).", "Startphase der Oszillatoren (frei/fest).", "Fase inicial de osciladores." },
	{ "PUNCH (164)", "Adds a snappy transient boost at the beginning of each note attack.", "Boost transitoire a l'attaque de la note.", "Aggiunge incisivita' transiente all'attacco iniziale della nota.", "Transienten-Punch beim Notenanschlag.", "Impulso transitorio en el ataque." }
};

static const THelpText5 H_VEL[10] = {
	{ "V:O1 SHAPE (175)", "MIDI velocity sensitivity to Oscillator 1 Shape.", "Velocite vers forme Osc 1.", "Sensibilita' velocity verso la forma d'onda di Osc 1.", "Velocity auf Osc-1-Shape.", "Velocidad a forma Osc 1." },
	{ "V:O2 SHAPE (176)", "MIDI velocity sensitivity to Oscillator 2 Shape.", "Velocite vers forme Osc 2.", "Sensibilita' velocity verso la forma d'onda di Osc 2.", "Velocity auf Osc-2-Shape.", "Velocidad a forma Osc 2." },
	{ "V:PW (177)", "MIDI velocity sensitivity to Pulse Width.", "Velocite vers largeur d'impulsion.", "Sensibilita' velocity verso la Pulse Width.", "Velocity auf Pulsbreite.", "Velocidad a ancho de pulso." },
	{ "V:FM (178)", "MIDI velocity sensitivity to FM modulation amount.", "Velocite vers profondeur FM.", "Sensibilita' velocity verso la profondita' FM.", "Velocity auf FM-Tiefe.", "Velocidad a profundidad FM." },
	{ "V:FENV 1 (182)", "MIDI velocity sensitivity to Filter 1 Envelope amount.", "Velocite vers enveloppe Filtre 1.", "Sensibilita' velocity verso l'inviluppo del Filtro 1.", "Velocity auf Filter-1-Env.", "Velocidad a envolvente Filtro 1." },
	{ "V:FENV 2 (183)", "MIDI velocity sensitivity to Filter 2 Envelope amount.", "Velocite vers enveloppe Filtre 2.", "Sensibilita' velocity verso l'inviluppo del Filtro 2.", "Velocity auf Filter-2-Env.", "Velocidad a envolvente Filtro 2." },
	{ "V:RESO 1 (184)", "MIDI velocity sensitivity to Filter 1 Resonance.", "Velocite vers resonance Filtre 1.", "Sensibilita' velocity verso la risonanza del Filtro 1.", "Velocity auf Filter-1-Reso.", "Velocidad a resonancia Filtro 1." },
	{ "V:RESO 2 (185)", "MIDI velocity sensitivity to Filter 2 Resonance.", "Velocite vers resonance Filtre 2.", "Sensibilita' velocity verso la risonanza del Filtro 2.", "Velocity auf Filter-2-Reso.", "Velocidad a resonancia Filtro 2." },
	{ "V:AMP (188)", "MIDI velocity sensitivity to overall note volume.", "Velocite vers volume global.", "Sensibilita' velocity verso il volume della nota.", "Velocity auf Lautstaerke.", "Velocidad a volumen." },
	{ "V:PAN (189)", "MIDI velocity sensitivity to stereo pan position.", "Velocite vers panorama stereo.", "Sensibilita' velocity verso il pan stereo.", "Velocity auf Panorama.", "Velocidad a panorama." }
};

// =============================================================================
// GLO -> MIDI Monitor controls
// =============================================================================
static const THelpText5 H_MM_FILT = { "MIDI FILTER PILL",
	"Toggles visibility and USB log capture for this message type (NOTE, CC, PC, PB, AT, CLK, SYS).",
	"Active/desactive l'affichage et le log USB pour ce type de message MIDI.",
	"Attiva/disattiva la visibilita' e il salvataggio nel log USB per questo tipo di messaggio MIDI.",
	"Schaltet Anzeige und USB-Log fuer diesen MIDI-Typ um.",
	"Activa/desactiva vista y log USB para este tipo MIDI." };
static const THelpText5 H_MM_CH   = { "MIDI CH FILTER", "Filters view & USB log to ALL channels or one specific channel (1..16).", "Filtre par canal MIDI (ALL ou 1..16).", "Filtra vista e log USB su TUTTI i canali oppure un solo canale (1..16).", "Filtert nach MIDI-Kanal (ALL oder 1..16).", "Filtra por canal MIDI (ALL o 1..16)." };
static const THelpText5 H_MM_SRC  = { "MIDI SOURCE FILTER", "Filters view & USB log: ALL (DIN+USB only), DIN, USB, SEQ (internal sequencers/drums/clock), or ALL+SEQ.", "Filtre source : ALL (DIN+USB), DIN, USB, SEQ ou ALL+SEQ.", "Filtra vista e log USB: ALL (solo DIN+USB), DIN, USB, SEQ (sequencer/drum/clock interni) oppure ALL+SEQ.", "Quellenfilter: ALL (DIN+USB), DIN, USB, SEQ oder ALL+SEQ.", "Filtro fuente: ALL (DIN+USB), DIN, USB, SEQ o ALL+SEQ." };
static const THelpText5 H_GLO_SEQ_OUT = { "SEQ MIDI OUT", "Enables sending internal melodic sequencers, 808/909 drum seq (Ch 10 GM), 24 PPQN MIDI clock and DIN->USB thru to both DIN OUT and USB MIDI OUT.", "Active l'envoi des sequenceurs, drum seq (Ch 10 GM), horloge MIDI et thru DIN->USB vers DIN OUT et USB OUT.", "Attiva l'invio dei sequencer melodici, drum seq (Ch 10 GM), MIDI clock 24 PPQN e thru DIN->USB verso DIN OUT e USB MIDI OUT.", "Sendet Sequenzer, Drum Seq (Ch 10 GM), MIDI-Clock und DIN->USB Thru an DIN OUT & USB OUT.", "Activa el envio de secuenciadores, drum seq (Ch 10 GM), reloj MIDI y thru DIN->USB a DIN OUT y USB OUT." };
static const THelpText5 H_MM_HEX  = { "HEX BYTES TOGGLE", "Shows or hides raw hexadecimal MIDI bytes next to each parsed event.", "Affiche/masque les octets hexadecimaux bruts.", "Mostra o nasconde i byte esadecimali RAW accanto ad ogni evento.", "Zeigt/versteckt rohe HEX-Bytes.", "Muestra/oculta bytes HEX." };
static const THelpText5 H_MM_PAUSE = { "PAUSE / LIVE", "Freezes the scrolling window so you can inspect a burst of MIDI events.", "Fige la fenetre pour inspecter les messages.", "Mette in pausa lo scorrimento per ispezionare una raffica di messaggi MIDI.", "Friert die Liste zur Analyse ein.", "Pausa la ventana para inspeccionar." };
static const THelpText5 H_MM_CLR   = { "CLEAR", "Wipes the event ring buffer and resets relative timestamp to 000.000.", "Efface la liste et remet le timer a 000.000.", "Svuota il buffer messaggi e azzera il timestamp a 000.000.", "Leert den Puffer und setzt den Timer auf 0.", "Limpia la lista y reinicia el timer." };
static const THelpText5 H_MM_LOG   = { "LOG USB / STOP+SAVE", "Records filtered MIDI events into RAM (64 KB) and writes USB:/MIDILOG.TXT when stopped or full.", "Enregistre en RAM puis ecrit USB:/MIDILOG.TXT.", "Registra in RAM i soli eventi filtrati e li salva su USB:/MIDILOG.TXT quando premi STOP+SALVA.", "Zeichnet gefilterte Events auf und speichert USB:/MIDILOG.TXT.", "Graba eventos filtrados y guarda USB:/MIDILOG.TXT." };
static const THelpText5 H_MM_PANIC = { "PANIC / ALL NOTES OFF", "Sends All Notes Off immediately to silence all voices and clears the stuck-note tracker.", "Envoie All Notes Off et vide la liste stuck.", "Invia subito All Notes Off per silenziare ogni voce e azzera il tracker delle note stuck.", "Sendet sofort All Notes Off und leert Stuck-Tracker.", "Envia All Notes Off y limpia notas atascadas." };
static const THelpText5 H_MM_LIST  = { "MIDI EVENT LOG WINDOW", "Shows the last 10 filtered events (newest at bottom) with ms timestamp, DIN/USB, channel, parsed text and HEX.", "10 derniers messages filtres avec timestamp ms, source, canal, texte et HEX.", "Mostra gli ultimi 10 messaggi filtrati (piu' recente in basso) con ms, DIN/USB, canale, testo ed HEX.", "Zeigt die letzten 10 gefilterten Events mit Zeitstempel, Quelle, Kanal und HEX.", "Muestra los ultimos 10 eventos filtrados con tiempo, fuente, canal y HEX." };

// Fallback generic entries
static const THelpText5 H_MULTI_CARD = { "MULTI PART STRIP", "First tap selects the part. When active, tap patch name for Bank/Patch Picker or VOL/PAN/TR/OUT/CH/KEY for quick modals.", "1er appui selectionne la partie. Active, touchez le patch ou VOL/PAN/TR/OUT/CH/KEY.", "Primo tocco seleziona la parte. Da attiva, tocca nome patch o VOL/PAN/TR/OUT/CH/KEY per aprire le modali rapide.", "Erstes Tippen waehlt Part. Dann oeffnen Patchname oder VOL/PAN/TR/OUT/CH/KEY Schnellwahl.", "1er toque elige la parte. Activa, toca patch o VOL/PAN/TR/OUT/CH/KEY." };
static const THelpText5 H_MOD_SLOT = { "MOD MATRIX SLOT", "First tap selects the slot. Tap SRC, DST or AMT to open quick-select modals for that modulation route.", "1er appui choisit le slot. SRC/DST/AMT ouvrent la selection rapide.", "Primo tocco seleziona lo slot. Tocca SRC, DST o AMT per aprire le modali rapide.", "Erstes Tippen waehlt Slot. SRC/DST/AMT oeffnen Schnellwahl.", "1er toque elige el slot. SRC/DST/AMT abren modales rapidas." };
static const THelpText5 H_FX_BOX = { "EFFECTS CHAIN", "Tap an effect box to select it and map encoders 1-6 to all its parameters (Delay/Reverb/Shim, Chorus, Phaser/Drive).", "Touchez un effet pour assigner les encodeurs 1-6.", "Tocca un box effetto per selezionarlo e assegnare tutti gli encoder 1-6 ai suoi parametri.", "Tippe ein Effektfeld an, um Encoder 1-6 zuzuordnen.", "Toca un efecto para asignar los encoders 1-6." };
static const THelpText5 H_ARP_CTRL = { "ARPEGGIATOR & GROOVE", "Mode pills (OFF..CHD), Hold, Octave 1-4, Unison, Pattern (0-63), Swing (-64..+63) and Gate length.", "Mode, Hold, Octave 1-4, Unisson, Pattern, Swing et Gate.", "Modi (OFF..CHD), Hold, Ottava 1-4, Unison, Pattern (0-63), Swing (-64..+63) e durata Gate.", "Modus, Hold, Oktave 1-4, Unison, Pattern, Swing und Gate.", "Modo, Hold, Octava 1-4, Unison, Patron, Swing y Gate." };
static const THelpText5 H_SEQ_CTRL = { "16-STEP SEQUENCER", "Short tap toggles step ON/OFF. Long press opens the Step Editor modal (velocity & note offset sliders).", "Appui court : ON/OFF. Appui long : editeur velocite & note.", "Tocco breve accende/spegne lo step. Tocco lungo apre l'editor slider per velocity e nota.", "Kurz: Step EIN/AUS. Lang: Velocity- und Noten-Editor.", "Corto: ON/OFF. Largo: editor de velocidad y nota." };
static const THelpText5 H_GLO_VEL = { "VELOCITY CURVES", "Choose from 6 preset curves (LINEAR/SOFT/HARD/LOG/EXP/FIXED), drag on the graph to draw a custom curve, rename and save to SD:/ESSOSVEL.BIN.", "6 courbes integrees, glissez sur le graphe pour dessiner, nommez et sauvez sur SD.", "Scegli tra 6 curve pronte, trascina sul grafico per disegnare una curva custom, rinomina e salva su SD:/ESSOSVEL.BIN.", "6 Preset-Kurven, im Graphen frei zeichnen, benennen und auf SD speichern.", "6 curvas integradas, arrastra para dibujar, renombra y guarda en SD." };
static const THelpText5 H_GLO_GLOBAL = { "GLOBAL SETTINGS", "Master Tune (A4 415-444 Hz), MIDI wake saver, Soft Thru, output gain, backlight, angle, modal timeout, DAC sync & language.", "Master Tune, reveil MIDI, Soft Thru, niveau sortie, backlight, angle, delai modales, sync DAC et langue.", "Master Tune (A4 415-444 Hz), MIDI no-saver, Soft Thru, volume uscita, backlight, timeout modali, DAC sync e lingua.", "Master-Tune, MIDI-Wach, Soft Thru, Ausgangspegel, Helligkeit, Winkel, Modaldauer, DAC-Sync, Sprache.", "Master Tune, despertar MIDI, Soft Thru, salida, brillo, angulo, tiempo modales, sync DAC, idioma." };
static const THelpText5 H_GLO_MICRO = { "MICROTONALITY (.SCL)", "12 built-in scales, tonic ROOT (C..B), LOAD .SCL from USB:/, CUSTOM .SCL slot and 12-note cent deviation readout.", "12 gammes integrees, tonique ROOT, LOAD .SCL USB:/ et deviation en cents.", "12 scale integrate, tonica ROOT (C..B), CARICA .SCL da USB:/, slot CUSTOM e lettura deviazione in cent.", "12 Skalen, Grundton, .SCL-Laden von USB:/ und Cent-Anzeige.", "12 escalas, tonica ROOT, cargar .SCL de USB:/ y desviacion en cents." };
static const THelpText5 H_DEFAULT = { "CONTROL", "Interactive synth control. Tap (?) again to exit Help Mode.", "Controle interactif. (?) pour quitter l'aide.", "Controllo interattivo. Tocca (?) per uscire dalla modalita Help.", "Interaktive Steuerung. (?) beendet Hilfe.", "Control interactivo. (?) para salir." };

// LIVE & SEQ targeted contextual help (all 5 languages)
static const THelpText5 H_TAB_LIVE     = { "LIVE TAB", "Safe performance screen: quantized section jumps, live mutes, ROLL & FILL without risk of editing.", "Ecran live securise : sauts quantifies, mutes, ROLL et FILL.", "Schermata Live sicura: salti quantizzati tra sezioni, mute live, ROLL e FILL senza rischi di modifica.", "Sichere Live-Ansicht: quantisierte Sprunge, Mutes, ROLL & FILL.", "Pantalla Live segura: saltos cuantizados, mutes, ROLL y FILL." };
static const THelpText5 H_LIVE_TRANS   = { "LIVE TRANSPORT & SYNC", "4 beat LEDs (mirrored on front-panel PERF/PATCH/VOICE/GLOBAL LEDs). Hold -/+ to nudge phase, tap TAP for tempo. PREV/LOOP/NEXT/PLAY control the song.", "4 LEDs de temps (reprises sur les LEDs facade). -/+ ajustent la phase, TAP regle le BPM. PREV/LOOP/NEXT/PLAY controlent la song.", "4 LED di beat (replicati sui 4 LED fisici PERF/PATCH/VOICE/GLOBAL). Tieni -/+ per allineare la fase, premi TAP per il tempo. PREV/LOOP/NEXT/PLAY controllano la song.", "4 Beat-LEDs (auch auf den Front-LEDs). -/+ halten fur Phase-Nudge, TAP fur BPM. PREV/LOOP/NEXT/PLAY steuern den Song.", "4 LEDs de pulso (replicados en el panel). Manten -/+ para fase, TAP para BPM. PREV/LOOP/NEXT/PLAY controlan la song." };
static const THelpText5 H_LIVE_BAR2    = { "TRANSPOSE & MACRO [6]", "-12/-1/+1/+12 shift all melodic parts (quantized to bar when QNT is ON; tap center TR to reset to 0). [6] switches encoder 6 between SPACE, DECAY and BPM.", "-12/-1/+1/+12 transposent tout (quantifie si QNT ON; TR remet a 0). [6] bascule l'encodeur 6 entre SPACE, DECAY et BPM.", "-12/-1/+1/+12 traspongono tutte le parti melodiche (a fine battuta se QNT attivo; tocca TR per azzerare). [6] cambia l'encoder 6 tra SPACE, DECAY e BPM.", "-12/-1/+1/+12 transponieren alle Parts (taktquantisiert bei QNT; TR = 0). [6] schaltet Regler 6 zwischen SPACE, DECAY und BPM.", "-12/-1/+1/+12 transponen todo (al compas con QNT; TR = 0). [6] cambia el encoder 6 entre SPACE, DECAY y BPM." };
static const THelpText5 H_LIVE_PADS    = { "SECTION JUMP PADS", "Tap any pad to queue a quantized jump to that song row at the next bar boundary (amber = queued, green = playing).", "Touchez un pad pour programmer un saut quantifie a la mesure suivante.", "Tocca un pad per mettere in coda un salto quantizzato alla riga scelta a fine battuta (ambra = in coda, verde = in play).", "Pad antippen fur quantisierten Sprung am nachsten Taktende.", "Toca un pad para programar un salto cuantizado al siguiente compas." };
static const THelpText5 H_LIVE_MUTES   = { "MUTES, KICK KILL & M.QNT", "Toggle P1..P4, BD (Kick Kill only!) and DRUM. With M.QNT ON (BAR), toggles arm in amber and switch together on the next bar downbeat.", "Active/coupe P1..P4, BD (Kick Kill) et DRUM. Avec M.QNT (BAR), les mutes s'arment en ambre et commutent ensemble au debut de mesure.", "Attiva/silenzia P1..P4, BD (solo cassa / Kick Kill!) e DRUM. Con M.QNT attivo (BAR) i mute si armano in ambra e scattano insieme all'inizio della battuta.", "Schaltet P1..P4, BD (nur Kick) und DRUM stumm. Mit M.QNT (BAR) wechseln alle gemeinsam am nachsten Taktbeginn.", "Silencia P1..P4, BD (solo bombo) y DRUM. Con M.QNT (BAR) se arman en ambar y cambian juntos al inicio del compas." };
static const THelpText5 H_LIVE_FX      = { "ROLL, FILL & RST FX", "Hold ROLL for BPM-synced DJ stutter (1/4->1/32, completes active stage on release). Hold FILL for row fills or auto-fill. RST FX resets all live offsets/FX/BD-kill/TR (next bar downbeat with QNT).", "Maintenez ROLL pour stutter DJ, FILL pour les fills. RST FX remet tous les offsets live, DJ FLT, SPACE, DECAY, BD et TR a zero (debut de mesure si QNT).", "Tieni ROLL per stutter DJ sincronizzato (1/4->1/32, chiude la fase al rilascio). Tieni FILL per i fill della riga o auto-fill. RST FX azzera tutti i cutoff, DJ FLT, SPACE, DECAY, BD-kill e TR (a inizio battuta con QNT).", "ROLL halten fur DJ-Stutter, FILL fur Fills. RST FX setzt alle Live-Offsets, DJ FLT, SPACE, DECAY, BD und TR zuruck (am Taktbeginn mit QNT).", "Manten ROLL para stutter DJ, FILL para fills. RST FX resetea cutoffs, DJ FLT, SPACE, DECAY, BD y TR (al inicio del compas con QNT)." };
static const THelpText5 H_LIVE_STRIP   = { "LIVE ENCODERS (TAP=0)", "[1..4] P1..P4 CUT: non-destructive offset tracking composite F1+F2 filters. [5] DJ FLT: master LP<-0->HP post-mix. [6] SPACE dub wash / DECAY macro / BPM. Tap any cell to snap back to 0!", "[1..4] CUT relatif F1+F2. [5] DJ FLT master LP<-0->HP. [6] SPACE / DECAY / BPM. Touchez une case pour remettre a 0.", "[1..4] P1..P4 CUT: offset relativo non distruttivo sui filtri compositi F1+F2. [5] DJ FLT master LP<-0->HP su tutto il mix. [6] SPACE (dub wash) / DECAY / BPM. Tocca una casella per tornare a 0!", "[1..4] relatives F1+F2 CUT. [5] Master DJ FLT LP<-0->HP. [6] SPACE / DECAY / BPM. Antippen setzt auf 0.", "[1..4] CUT relativo F1+F2. [5] DJ FLT master LP<-0->HP. [6] SPACE / DECAY / BPM. Toca una celda para volver a 0." };

static const THelpText5 H_SEQ_SUBS     = { "SEQ SUB-TABS", "Switch between SONG, SEQ, DRUM SEQ, DRUM KIT and LIBRARIAN. Re-tapping the SEQ bottom tab cycles all sub-tabs and lib modes.", "Changez entre SONG, SEQ, DRUM SEQ, DRUM KIT et LIB. Re-appuyer sur SEQ cycle tout.", "Passa tra SONG, SEQ, DRUM SEQ, DRUM KIT e LIBRERIA. Ripremendo il tab SEQ in basso cicli tutti i sottotab e i modi libreria.", "Wechselt SONG/SEQ/DRUM/KIT/LIB. Erneutes Tippen auf SEQ zyklisiert alle.", "Cambia SONG/SEQ/DRUM/KIT/LIB. Volver a pulsar SEQ recorre todos." };
static const THelpText5 H_SONG_HDR     = { "SONG ROLL SPEED & PLAY", "R:2BAR..R:1BT sets how fast DJ ROLL steps 1/4->1/8->1/16->1/32 (synced to BPM). PLAY/STOP starts from the selected row.", "R:2BAR..R:1BT regle la vitesse du ROLL synchro BPM. PLAY/STOP demarre la song.", "R:2BAR..R:1BT imposta la velocita con cui ROLL accelera 1/4->1/8->1/16->1/32 (sincronizzata al BPM). PLAY/STOP avvia dalla riga scelta.", "R:2BAR..R:1BT stellt ROLL-Geschwindigkeit ein. PLAY/STOP startet Song.", "R:2BAR..R:1BT ajusta velocidad de ROLL sync BPM. PLAY/STOP inicia." };
static const THelpText5 H_SONG_PATCH   = { "SONG PART PATCHES", "Tap P1..P4 to assign each part's Bank/Patch. These patches are saved and recalled automatically with the song.", "Touchez P1..P4 pour choisir banque/patch sauvegardes avec la song.", "Tocca P1..P4 per assegnare Banco/Patch di ogni parte. Le patch sono salvate e richiamate automaticamente insieme alla song.", "Tippe P1..P4 fur Bank/Patch je Part (wird mit Song gespeichert).", "Toca P1..P4 para asignar banco/patch (se guarda con la song)." };
static const THelpText5 H_SONG_TABLE   = { "SONG ARRANGER TABLE", "1st tap selects a row; 2nd tap on the selected row opens the Row Editor modal. Table auto-scrolls during playback.", "1er appui selectionne la ligne, 2e ouvre l'editeur. Defilement auto en lecture.", "1o tocco seleziona la riga; 2o tocco sulla riga selezionata apre la modale di edit. La tabella scorre da sola durante il play.", "1. Tippen wahlt Zeile, 2. offnet Editor. Auto-Scroll bei Wiedergabe.", "1er toque elige fila, 2o abre editor. Auto-scroll al reproducir." };
static const THelpText5 H_SONG_ACTS    = { "SONG ACTIONS", "ADD/DUPL/DEL/UP/DN edit rows. CLR resets, COPY/PASTE clone a song with patches, RENAME/LOAD/SAVE manage ESSOSSNG.BIN.", "ADD/DUPL/DEL/UP/DN editent. CLR vide, COPY/PASTE clone avec patchs, LOAD/SAVE SD.", "AGG/DUPL/ELIM/SU/GIU gestiscono righe. AZZ azzera, COPIA/INCOL duplica la song con patch, RIN/CAR/SALV gestiscono SD:/ESSOSSNG.BIN.", "ADD/DUPL/DEL/UP/DN bearbeiten. LER/KOPI/EINF kopieren Song+Patch, LOAD/SAVE SD.", "ADD/DUPL/DEL/UP/DN editan. BOR/COPI/PEG copian song+patches, LOAD/SAVE SD." };

static const THelpText5 H_SEQ_GRID     = { "MELODIC SEQ (PER-PART)", "1st short tap selects step; 2nd tap toggles ON/OFF. Long press opens Step Editor (NOTE/VEL/PROB/ACC/TIE/SLIDE/RATCHET).", "1er appui selectionne, 2e ON/OFF. Appui long ouvre l'editeur de step.", "1o tocco breve seleziona lo step; 2o tocco ON/OFF. Tocco lungo apre l'editor step (NOTA/VEL/PROB/ACC/TIE/SLIDE/RATCHET).", "1. Kurz wahlt Step, 2. EIN/AUS. Lang offnet Step-Editor.", "1er toque elige paso, 2o ON/OFF. Largo abre editor de paso." };
static const THelpText5 H_SEQ_BAR      = { "SEQ TIMING & TRANSPORT", "PLAY/REC/CLR control transport. Tap BPM, DIV or LEN to open the quick timing modal. BPM is global; DIV & LEN are per part.", "PLAY/REC/CLR. Touchez BPM, DIV ou LEN pour la modale rapide.", "PLAY/REC/CLR controllano il trasporto. Tocca BPM, DIV o LUNG per la modale rapida. BPM e globale; DIV e LUNG sono per parte.", "PLAY/REC/CLR. BPM/DIV/LEN offnen Schnell-Modal. BPM global, DIV/LEN je Part.", "PLAY/REC/CLR. Toca BPM/DIV/LEN para modal rapida. BPM global." };
static const THelpText5 H_DRUM_GRID    = { "DRUM SEQ (11 TRACKS)", "Short tap toggles hit ON/OFF. Long press opens the Drum Step Editor (ACCENT, PROB, RATCHET, VEL CURVE, SPREAD).", "Appui court ON/OFF. Appui long ouvre l'editeur (ACCENT, PROB, RATCHET).", "Tocco breve accende/spegne il colpo. Tocco lungo apre l'editor (ACCENTO, PROB, RATCHET, CURVA VEL, SPREAD).", "Kurz: Schlag EIN/AUS. Lang: Editor (ACCENT, PROB, RATCHET).", "Corto: golpe ON/OFF. Largo: editor (ACCENT, PROB, RATCHET)." };
static const THelpText5 H_DRUM_KIT     = { "808/909 DRUM KIT", "Select BD..CB above, toggle 808/909 model, drag the 6 voice sliders (LEV..PAN) or Master Bus sliders. Encoders 1-6 control them too.", "Choisissez BD..CB, modele 808/909, glissez les 6 sliders et le Master Bus.", "Seleziona BD..CB, alterna 808/909, trascina i 6 slider voce (LEV..PAN) e il Master Bus. Anche gli encoder 1-6 li controllano.", "Wahle BD..CB, 808/909-Modell, ziehe die 6 Regler und Master-Bus.", "Elige BD..CB, modelo 808/909, arrastra los 6 sliders y Master Bus." };
static const THelpText5 H_SEQ_LIB      = { "SHARED LIBRARIAN", "MELODIC/DRUM: fixed page buttons for PRESETS 1-8 / 9-16 and USER 1-8 / 9-16 / 17-24 / 25-32. SONG: PRESETS 1-8 and USER 1-8 / 9-16.", "MELODIC/DRUM: boutons fixes PRESETS 1-8 / 9-16 et UTIL 1-8 .. 25-32. SONG: PRESETS 1-8 et UTIL 1-8 / 9-16.", "MELODIC/DRUM: tasti fissi PRESET 1-8 / 9-16 e UTENTE 1-8 / 9-16 / 17-24 / 25-32. SONG: PRESET 1-8 e UTENTE 1-8 / 9-16.", "MELODIC/DRUM: feste Tasten PRESETS 1-8 / 9-16 und USER 1-8 .. 25-32. SONG: PRESETS 1-8 und USER 1-8 / 9-16.", "MELODIC/DRUM: botones fijos PRESETS 1-8 / 9-16 y USUAR 1-8 .. 25-32. SONG: PRESETS 1-8 y USUAR 1-8 / 9-16." };

static const THelpText5 H_MOD_SONGROW  = { "SONG ROW EDITOR MODAL", "1st tap on P1..P4/DRM selects the part; 2nd tap opens the preset list modal. Use -/+ to step, MUTE, BLK/REPS/TR/BPM below. FILL button: edit the row's FILL patterns (AUTO = automatic fill) played while FILL is held on LIVE.", "1er appui selectionne, 2e ouvre la liste des presets. -/+, MUTE, BLK/REPS/TR/BPM.", "1o tocco su P1..P4/DRM seleziona la parte; 2o tocco apre la lista preset. Usa -/+ per scorrere, MUTE, BLK/RIP/TR/BPM in basso. Tasto FILL: modifica i pattern FILL della riga (AUTO = fill automatico) suonati tenendo FILL in LIVE.", "1. Tippen wahlt Part, 2. offnet Preset-Liste. -/+, MUTE, BLK/WDH/TR/BPM.", "1er toque elige parte, 2o abre lista de presets. -/+, MUTE, BLK/REPS/TR/BPM." };
static const THelpText5 H_MOD_PATPICK  = { "PATTERN LIST PICKER", "Switch PRESET | U1 | U2 to browse all 48 slots (16 per bank), tap a pattern to assign it, or tap OFF to silence this part in the row.", "PRESET | U1 | U2 pour parcourir les 48 slots (16 par banque), OFF pour couper.", "Usa PRESET | U1 | U2 per sfogliare tutti i 48 slot (16 per banco), tocca un pattern per assegnarlo oppure OFF per disattivare la parte.", "PRESET | U1 | U2 zeigt alle 48 Slots (16 je Bank). Tippen weist zu, OFF aus.", "PRESET | U1 | U2 muestra 48 slots (16 por banco). Toca para asignar u OFF." };
static const THelpText5 H_MOD_TIMING   = { "TIMING MODAL", "Drag or tap BPM (40-240, synced globally), pick DIV (0.25x..4x) and LEN (1..64, per part/drum).", "Glissez/touchez BPM (global), DIV (0.25x..4x) et LEN (1..64).", "Trascina o tocca i BPM (40-240, globali), scegli DIV (0.25x..4x) e LUNG (1..64, per singola parte/drum).", "BPM ziehen/tippen (global), DIV (0.25x..4x) und LEN (1..64) wahlen.", "Arrastra/toca BPM (global), elige DIV (0.25x..4x) y LEN (1..64)." };
static const THelpText5 H_MOD_STEP     = { "STEP EDITOR MODAL", "Fine-tune NOTE/VEL/GATE/PROB/ACC/TIE/SLIDE and Ratchet (count, velocity curve, spread). Editing auto-enables the step.", "Reglez NOTE/VEL/GATE/PROB/ACC/TIE/SLIDE et Ratchet. Active le step.", "Regola NOTA/VEL/GATE/PROB/ACC/TIE/SLIDE e Ratchet (conteggio, curva vel, spread). Modificando un parametro lo step si attiva.", "Stellt NOTE/VEL/GATE/PROB/ACC/TIE/SLIDE & Ratchet ein. Aktiviert Step.", "Ajusta NOTE/VEL/GATE/PROB/ACC/TIE/SLIDE y Ratchet. Activa el paso." };
static const THelpText5 H_LEARN_BTN    = { "MIDI LEARN (L)", "Tap (L) to enter MIDI Learn mode: already-mapped controls flash and stay outlined in magenta. Tap any control to bind or edit a CC. Learn mode turns off automatically after saving.", "Appuyez sur (L) pour activer MIDI Learn. Les controles deja mappes clignotent puis restent entoures en magenta. Mode desactive apres sauvegarde.", "Tocca (L) per attivare MIDI Learn: i controlli gia' mappati lampeggiano e restano evidenziati in viola. Tocca un controllo per associare o modificare un CC. La modalita' Learn si spegne automaticamente dopo ogni salvataggio.", "Tippe (L) fur MIDI Learn: belegte Regler blinken und bleiben in Magenta umrandet. Learn endet nach dem Speichern automatisch.", "Toca (L) para activar MIDI Learn: los controles mapeados parpadean y quedan en magenta. Se desactiva automaticamente al guardar." };
static const THelpText5 H_GLO_LEARN    = { "MIDI LEARN & SETS", "MAPPINGS: live value slider per row. 1st tap selects, 2nd tap edits. RE-LEARN reassigns the CC on the fly. ON/OFF toggles bypass, DEL/CLEAR ALL removes. SETS: 16-slot Librarian (SD:/ESSOSMLN.BIN).", "MAPPINGS: curseur valeur temps reel. 1er appui selectionne, 2e edite. RE-LEARN reapprend le CC. ON/OFF desactive, DEL efface. SETS: 16 slots.", "MAPPINGS: slider del valore in tempo reale per ogni riga. 1o tocco seleziona, 2o modifica. RE-LEARN riesegue il mapping al volo. ON/OFF disabilita, DEL/SVUOTA elimina. SETS: librarian a 16 slot (SD:/ESSOSMLN.BIN).", "MAPPINGS: Echtzeit-Wertschieber je Zeile. 1. Tippen wahlt, 2. bearbeitet. RE-LEARN lernt CC neu. ON/OFF Bypass, DEL loscht. SETS: 16-Slot-Librarian.", "MAPPINGS: slider de valor en tiempo real. 1er toque elige, 2o edita. RE-LEARN reasigna el CC. ON/OFF bypass, DEL borra. SETS: libreria 16 slots." };
static const THelpText5 H_MOD_LEARN    = { "MIDI LEARN MODAL", "Move a MIDI CC to capture it (or tap RE-LEARN to replace an existing CC on the fly). Adjust CH/PART, narrow MIN/MAX sliders, toggle ON/OFF, UNMAP, or SAVE (auto-exits Learn mode).", "Bougez un CC MIDI pour capturer (ou RE-LEARN pour remplacer un CC). Reglez CH/PART, MIN/MAX, ON/OFF, UNMAP ou SAVE (quitte Learn).", "Muovi un CC MIDI per catturarlo (o tocca RE-LEARN per sostituire al volo un CC gia' assegnato). Regola CH/PARTE, gli slider MIN/MAX, ON/OFF, UNMAP o SALVA (esce automaticamente da Learn).", "MIDI-CC bewegen (oder RE-LEARN zum Ersetzen). CH/PART, MIN/MAX, ON/OFF, UNMAP oder SAVE (beendet Learn).", "Mueve un CC MIDI (o pulsa RE-LEARN para reemplazarlo). Ajusta CH/PART, MIN/MAX, ON/OFF, UNMAP o SAVE (sale de Learn)." };

void HelpResolve (const TUIState &State, unsigned nX, unsigned nY,
		  char *pTitleOut, unsigned nTitleMax,
		  char *pBodyOut, unsigned nBodyMax)
{
	TUILang L = State.Lang;

	// 0) Active modals get priority targeted help
	if (State.Modal == ModalMidiLearn)     { SetHelp (H_MOD_LEARN,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
	if (State.Modal == ModalSongRow)       { SetHelp (H_MOD_SONGROW, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
	if (State.Modal == ModalSongPatPicker) { SetHelp (H_MOD_PATPICK, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
	if (State.Modal == ModalSeqTiming)     { SetHelp (H_MOD_TIMING,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
	if (State.Modal == ModalSeqStep || State.Modal == ModalDrumStep)
	{
		SetHelp (H_MOD_STEP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;
	}

	// 1) Top header bar (0..43)
	if (nY < 44)
	{
		if (nX >= 760) { SetHelp (H_HELP_BTN,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (nX >= 726) { SetHelp (H_LEARN_BTN, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (nX < 84)   { SetHelp (H_HEADER_LOGO, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (nX >= 620) { SetHelp (H_HEADER_BPM, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (State.Page == PageGlo && nX >= 242 && nX <= 620) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		boolean bHideParts = (State.Page == PageGlo || State.Page == PageCredits ||
				      (State.Page == PageSeq && (State.nSeqSub == 2 || State.nSeqSub == 3)));
		if (!bHideParts && nX >= 318 && nX <= 620) { SetHelp (H_HEADER_PART, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		SetHelp (H_HEADER_PATCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;
	}

	// 2) Bottom 15 tabs (434..479): 0=LIVE, 1..14=H_TABS[0..13]
	if (nY >= 434)
	{
		unsigned idx = (nX >= 10) ? (nX - 10) / 52 : 0;
		if (idx >= PageCount) idx = PageCount - 1;
		if (idx == 0) SetHelp (H_TAB_LIVE,      L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		else          SetHelp (H_TABS[idx - 1], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;
	}

	// 3) Encoder strip (373..433)
	if (nY >= 373)
	{
		SetHelp (State.Page == PageLive ? H_LIVE_STRIP : H_STRIP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;
	}

	switch (State.Page)
	{
	case PageLive:
		if (nY <= 92)       SetHelp (H_LIVE_TRANS, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		else if (nY <= 124) SetHelp (H_LIVE_BAR2,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		else if (nY <= 228) SetHelp (H_LIVE_PADS,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		else if (nY <= 292) SetHelp (H_LIVE_MUTES, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		else                SetHelp (H_LIVE_FX,    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;

	case PagePerf:    SetHelp (H_MULTI_CARD, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	case PagePerfMgr: SetHelp (H_TABS[1],    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	case PageHome:    SetHelp (H_TABS[2],    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	case PagePatch:   SetHelp (H_TABS[3],    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;

	case PageOsc:
		if (State.nOscSub > 0)
		{
			if (nY <= 78) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
			unsigned cnt = (State.nOscSub == 1) ? 10u : 4u;
			int idx = HitSubIdx (cnt, nX, nY);
			if (idx >= 0) SetHelp (State.nOscSub == 1 ? H_OSC_EXTRA[idx] : H_OSC3[idx], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else          SetHelp (H_DEFAULT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (nY >= 50 && nY <= 78 && nX >= 86 && nX <= 254) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (nX >= 18 && nX <= 254)
		{
			if (nY >= 166 && nY <= 202) SetHelp (H_O1_SHP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 203 && nY <= 240) SetHelp (H_O1_PW, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 241 && nY <= 278) SetHelp (H_O1_WAV, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 279 && nY <= 318) SetHelp (H_O1_SEM, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else SetHelp (H_O1_SHP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (nX >= 282 && nX <= 518)
		{
			if (nY >= 166 && nY <= 202) SetHelp (H_O2_SHP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 203 && nY <= 240) SetHelp (H_O2_PW, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 241 && nY <= 278) SetHelp (H_O2_DET, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 279 && nY <= 318) SetHelp (H_O2_FM, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else SetHelp (H_O2_SHP, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else
		{
			if (nY >= 86 && nY <= 134)       SetHelp (H_OSC_FMMODE, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 166 && nY <= 202) SetHelp (H_OSC_BAL,    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 203 && nY <= 240) SetHelp (H_OSC_SUB,    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 241 && nY <= 278) SetHelp (H_OSC_NZ,     L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY >= 279 && nY <= 318) SetHelp (H_OSC_DRV,    L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                             SetHelp (H_OSC_FMMODE, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		return;

	case PageFilt:
		if (State.nFiltSub == 1)
		{
			if (nY <= 78) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
			int idx = HitSubIdx (6u, nX, nY);
			if (idx >= 0) SetHelp (H_FILT_ADV[idx], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else          SetHelp (H_DEFAULT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (nY >= 50 && nY <= 80)
		{
			if (nX >= 154 && nX <= 270)      SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX >= 278 && nX <= 372) SetHelp (H_FILT_LINK,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX >= 380 && nX <= 490) SetHelp (H_FILT_MODE1, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX >= 500 && nX <= 610) SetHelp (H_FILT_MODE2, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX >= 620 && nX <= 774) SetHelp (H_FILT_ROUTE, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else SetHelp (H_F1_CUT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (nY >= 266 && nY <= 302)
		{
			if (nX <= 198)      SetHelp (H_F1_CUT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX <= 382) SetHelp (H_F1_RES, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX <= 594) SetHelp (H_F2_CUT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_F2_RES, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (nY >= 306 && nY <= 346)
		{
			if (nX <= 198)      SetHelp (H_F1_ENV, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX <= 382) SetHelp (H_F1_KF,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nX <= 594) SetHelp (H_F_BAL,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_OSC_DRV, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else SetHelp (nX < 400 ? H_F1_CUT : H_F2_CUT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;

	case PageEnv:
		{
			int baseY = (nY < 210) ? 72 : 234;
			int k = ((int) nY - baseY) / 24;
			if (k < 0) k = 0;
			if (k > 4) k = 4;
			const THelpText5 *envH[5] = { &H_ENV_ATK, &H_ENV_DEC, &H_ENV_SUS, &H_ENV_ST, &H_ENV_REL };
			SetHelp (*envH[k], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		return;

	case PageLfo:
		if (State.nLfoSub > 0)
		{
			if (nY <= 78) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
			unsigned cnt = (State.nLfoSub == 1) ? 16u : 13u;
			int idx = HitSubIdx (cnt, nX, nY);
			if (idx >= 0) SetHelp (State.nLfoSub == 1 ? H_LFO_MOD[idx] : H_LFO_CLK[idx], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else          SetHelp (H_DEFAULT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (nY >= 50 && nY <= 78 && nX >= 86 && nX <= 254) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		SetHelp (H_TABS[7], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;

	case PageMod: SetHelp (H_MOD_SLOT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	case PageFx:  SetHelp (H_FX_BOX,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;

	case PageArp:
		if (State.nArpSub > 0)
		{
			if (nY <= 78) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
			unsigned cnt = (State.nArpSub == 1) ? 14u : 10u;
			int idx = HitSubIdx (cnt, nX, nY);
			if (idx >= 0) SetHelp (State.nArpSub == 1 ? H_VOICE[idx] : H_VEL[idx], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else          SetHelp (H_DEFAULT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (nY >= 50 && nY <= 78 && nX >= 20 && nX <= 212) { SetHelp (H_SUB_SWITCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		SetHelp (H_ARP_CTRL, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;

	case PageSeq:
		if (nY <= 78)
		{
			if (State.nSeqSub == 0 && nX >= 516) SetHelp (H_SONG_HDR, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                                 SetHelp (H_SEQ_SUBS, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (State.nSeqSub == 0)
		{
			if (nY <= 109)      SetHelp (H_SONG_PATCH, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else if (nY <= 320) SetHelp (H_SONG_TABLE, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_SONG_ACTS,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (State.nSeqSub == 1)
		{
			if (nY <= 114)      SetHelp (H_SEQ_BAR,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_SEQ_GRID, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (State.nSeqSub == 2)
		{
			if (nY <= 114)      SetHelp (H_SEQ_BAR,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_DRUM_GRID, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else if (State.nSeqSub == 3)
		{
			SetHelp (H_DRUM_KIT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		else
		{
			SetHelp (H_SEQ_LIB, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		}
		return;

	case PageGlo:
		if (State.nGloSub == 4) { SetHelp (H_GLO_LEARN, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (State.nGloSub == 1) { SetHelp (H_GLO_MICRO, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (State.nGloSub == 3) { SetHelp (H_GLO_VEL,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return; }
		if (State.nGloSub == 2)
		{
			if (nY >= 48 && nY <= 76)
			{
				if (nX <= 440)      SetHelp (H_MM_FILT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else if (nX <= 536) SetHelp (H_MM_CH,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else if (nX <= 644) SetHelp (H_MM_SRC,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else                SetHelp (H_MM_HEX,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			}
			else if (nY >= 82 && nY <= 112)
			{
				if (nX <= 102)      SetHelp (H_MM_PAUSE, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else if (nX <= 200) SetHelp (H_MM_CLR,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else if (nX <= 354) SetHelp (H_MM_LOG,   L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
				else                SetHelp (H_MM_PANIC, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			}
			else if (nY >= 336) SetHelp (H_MM_PANIC, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			else                SetHelp (H_MM_LIST,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		if (State.nGloSub == 0 && nY >= 134 && nY <= 170 && nX >= 348 && nX <= 560)
		{
			SetHelp (H_GLO_SEQ_OUT, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
			return;
		}
		SetHelp (H_GLO_GLOBAL, L, pTitleOut, nTitleMax, pBodyOut, nBodyMax);
		return;

	case PageCredits: SetHelp (H_TABS[13], L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	default:          SetHelp (H_DEFAULT,  L, pTitleOut, nTitleMax, pBodyOut, nBodyMax); return;
	}
}

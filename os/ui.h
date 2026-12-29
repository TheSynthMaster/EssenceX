//
// ui.h - EssenceX v3.0 (Virus TI-inspired UI, 800x480 native)
//        Persistent PART 1..4 selector + Contextual 6-Encoder Strip [1]..[6]
//
#ifndef _essence_ui_h
#define _essence_ui_h

#include <circle/2dgraphics.h>
#include <circle/types.h>
#include "seq.h"
#include "drums.h"
#include "song.h"
#include "midi_learn.h"
#include "i18n.h"

enum TUIPage
{
	PageLive = 0,	// LIVE  (Safe Performance Mode: Mutes / Quantized Jump / Loop / Roll / Fill)
	PagePerf,	// MULTI (4-Part / 4-Core Console Mixer) - Default boot page!
	PagePerfMgr,	// PERF  (Performance Bank Manager: Load / Save / Rename / Selective Copy)
	PageHome,	// PATCH (Active part 2x2 live overview dashboard)
	PagePatch,	// BRWS  (26-Bank A-Z Browser + Save / Copy / Restore)
	PageOsc,	// OSC   (OSC 1-3 + FM + Sub/Noise)
	PageFilt,	// FILT  (F1/F2 + Live Response Curve)
	PageEnv,	// ENV   (AMP/FILT ADSR + Curves)
	PageLfo,	// LFO   (LFO 1-3 + Waveforms)
	PageMod,	// MOD   (6-Slot / 9-Assign Modulation Matrix)
	PageFx,		// FX    (Delay/Rev/Chorus/Phaser/Dist)
	PageArp,	// ARP   (Mode/Pattern/Groove/Unison)
	PageSeq,	// SEQ   (16-step Hybrid Sequencer)
	PageGlo,	// GLO   (System/MIDI/Screensaver/Reboot/I2C1)
	PageCredits,	// CRED  (Credits & Special Thanks)
	PageCount
};

#define PERF_BANK_COUNT	32

enum TModalType
{
	ModalNone = 0,
	ModalReboot,
	ModalOverwritePatch,
	ModalCopyBank,
	ModalCopyRange,
	ModalRestoreFactory,
	ModalImportUSBSyx,
	ModalClearPatch,
	ModalClearBank,
	ModalPasteConfirm,
	ModalRecallConfirm,
	ModalCopyScope,
	ModalInstallSD,
	ModalKeyRange,
	ModalRename,
	ModalBootSync,
	ModalPatchPicker,
	ModalPickCh,
	ModalPickOut,
	ModalPickTr,
	ModalPickPan,
	ModalPickModSrc,
	ModalPickModDst,
	ModalPickModAmt,
	ModalSeqStep,
	ModalDrumStep,
	ModalSeqTiming,
	ModalSongRow,
	ModalSongPatPicker,
	ModalMidiLearn,
	ModalClearLearnAll,
	ModalDeleteLearnSet
};

enum TRenameTarget
{
	RenameNone = 0,
	RenamePatch,
	RenamePerf,
	RenameVelCurve,
	RenameSeqLib,
	RenameSong,
	RenameLearnSet
};

struct TKnobDef
{
	const char *pLabel;
	u8	    ucByte;
	u8	    ucMin;
	u8	    ucMax;
	boolean	    bBipolar;
};

struct TPerfPartUI
{
	boolean		bEnabled;
	boolean		bSolo;
	unsigned	nBank;
	unsigned	nPatchIdx;
	u8		ucVol;
	u8		ucPan;		// 0..127 (64 = C)
	u8		ucOutput;	// 0 = 1-2, 1 = 3-4, 2 = 5-6, 3 = 7-8
	u8		ucMIDICh;	// 0 = OMNI, 1..16
	u8		ucKeyLo;	// 0..127
	u8		ucKeyHi;	// 0..127
	s8		cTranspose;	// -24..+24
	unsigned	nCPU;
	int		nVoices;
	unsigned	nPeakL;		// 0..100 live per-core peak L
	unsigned	nPeakR;		// 0..100 live per-core peak R
};

#define MIDI_MON_CAP     128
#define MIDI_MON_LOG_MAX 262144

enum EMidiMonFilterBit
{
	MMF_NOTE  = (1u << 0),
	MMF_CC    = (1u << 1),
	MMF_PC    = (1u << 2),
	MMF_PB    = (1u << 3),
	MMF_AT    = (1u << 4),
	MMF_CLK   = (1u << 5),
	MMF_SYS   = (1u << 6)
};

struct TMidiMonEntry
{
	unsigned nTimeMs;
	u8       ucSource;  // 0 = DIN, 1 = USB
	u8       ucStatus;
	u8       ucData1;
	u8       ucData2;
	u8       ucLen;     // 1, 2, or 3
	u8       ucFilter;  // MMF_* bit
};

struct TMidiStuckInfo
{
	u8       ucCh;      // 1..16
	u8       ucNote;    // 0..127
	unsigned nAgeSec;
};

struct TUIState
{
	TUIPage		Page;
	u8		Patch[256];
	int		nSelectedKnob;	// 0..5 active cell in [1]..[6] strip
	int		nDragKnob;	// -1 or 0..5 when dragging on strip
	int		nDragPart;	// -1 or 0..3 when dragging MULTI fader
	int		nDragBarByte;	// -1 or patch byte when dragging ANY horizontal bar gauge
	int		nDragBarX;	// left edge X of active bar gauge
	int		nDragBarW;	// track width of active bar gauge
	int		nDragBarMin;	// min value of active bar gauge
	int		nDragBarMax;	// max value of active bar gauge
	u8		FxSaved[4];	// last non-zero bypass value for DRIVE/PHASER/CHORUS/DRS
	int		nDragStartY;
	int		nDragStartVal;
	int		nModSlot;	// 0..8 selected matrix assignment
	int		nSelOsc;	// 0=OSC1, 1=OSC2, 2=MIX/SUB/FM
	int		nSelFilt;	// 0=FILTER 1, 1=FILTER 2/SAT
	int		nSelEnv;	// 0=AMP ENV, 1=FILT ENV
	int		nSelLfo;	// 0=LFO 1, 1=LFO 2, 2=LFO 3
	int		nSelFx;		// 0=D/R/S, 1=CHORUS, 2=PHASER, 3=DRIVE
	char		ToastMsg[48];	// Global transient editing feedback banner
	boolean		bToastWarn;	// TRUE = amber/red warning toast
	boolean		bMouseActive;	// USB mouse connected & moved
	int		nMouseX;
	int		nMouseY;

	// Live telemetry
	int		nVoicesActive;
	unsigned	nCPUPercent;
	unsigned	nPeakL;
	unsigned	nPeakR;
	boolean		bUSBMIDIOK;
	boolean		bSoftThru;
	boolean		bSeqMidiOut;
	boolean		bMidiPreventSaver;
	boolean		bUSBDriveOK;
	boolean		bMIDIActivity;
	unsigned	nMIDICount;
	char		LastMIDI[64];
	unsigned	nBPM;
	int		nTranspose;
	unsigned	nUnisonMode;

	// Patch bank selector (active part, 26 banks A..Z!)
	unsigned	nBank;		// 0..25 (A..Z)
	unsigned	nPatchIdx;	// 0..127
	unsigned	nBrowserTop;	// first visible patch in browser list
	const char	*(*pGetPatchName)(unsigned nBank, unsigned nIdx, char *pBuf);
	boolean		(*pIsSlotUsed)(unsigned nBank, unsigned nIdx);

	// Browser Copy / Save / Restore tool state
	unsigned	nBrwsMode;	// 0 = BROWSE, 1 = SAVE/COPY
	unsigned	nSrcBank;	// 0..25 (A..Z) source bank for Copy (independent!)
	unsigned	nDstBank;	// 0..25 (A..Z) target bank for Save/Copy
	unsigned	nDstSlot;	// 0..127 target slot for Save
	unsigned	nRangeStart;	// 0..127 (n) for copy range
	unsigned	nRangeEnd;	// 0..127 (m) for copy range
	char		StatusMsg[48];	// Short toast feedback on BRWS

	// Modal confirmation dialog
	TModalType	Modal;
	char		ModalTitle[40];
	char		ModalBody[64];
	char		ModalBtn1[24];
	char		ModalBtn2[24];

	// 88-key Piano Range Picker (ModalKeyRange)
	unsigned	nKeyRangePart;		// 0..3
	u8		ucKeyRangeLo;		// working low MIDI note (21..108)
	u8		ucKeyRangeHi;		// working high MIDI note (21..108)
	u8		ucKeyDragAnchor;	// anchor note during swipe
	boolean		bKeyDragging;

	// Virtual QWERTY Keyboard (ModalRename)
	TRenameTarget	RenameTarget;
	char		RenameBuf[20];
	unsigned	nRenameMaxLen;		// 10 for Virus patch, 16 for performance
	boolean		bRenameShift;

	// Performance Bank Manager (PERF tab, SD:/ESSOSPRF.BIN)
	unsigned	nPerfSlot;		// 0..31 currently selected slot
	unsigned	nPerfTop;		// scroll offset in list
	unsigned	nPerfDstSlot;		// 0..31 copy destination slot
	unsigned	nPerfCopyMask;		// bit 0..3 = Parts 1..4 selected for copy

	// MULTI Patch Picker Modal (ModalPatchPicker)
	unsigned	nPickPart;		// 0..3 target part
	unsigned	nPickBank;		// 0..25 (A..Z)
	unsigned	nPickIdx;		// 0..127 selected patch slot
	unsigned	nPickTop;		// scroll offset (multiple of 16)
	unsigned	nQuickModSlot;		// 0..8 target mod slot for SRC/DST/AMT modals
	unsigned	nModDstTop;		// 0,24,48,72,96 pagination for ModalPickModDst
	unsigned	nSeqEditStep;		// 0..15 step edited in ModalSeqStep
	int		nSeqDragSlider;		// -1 = none, 0 = vel, 1 = note offset
	const char	*(*pGetPerfName)(unsigned nIdx, char *pBuf);
	boolean		(*pIsPerfUsed)(unsigned nIdx);
	const TPerfPartUI *(*pGetPerfPart)(unsigned nIdx, unsigned nPart);
	const char	*(*pGetPerfPartPatchName)(unsigned nIdx, unsigned nPart, char *pBuf);

	// Live I2C1 (0x08) encoder diagnostic
	boolean		bI2COK;
	int		nI2CLastRet;
	s8		I2CLastBuf[7];
	s8		I2CMaxBuf[7];
	unsigned	nI2CEvents;
	int		nLastKeyCol;	// Last pressed 4x4 matrix col (-1 = none)
	int		nLastKeyRow;	// Last pressed 4x4 matrix row (-1 = none)
	char		DeviceList[96];

	// 4-Part Multi-Core Performance state
	unsigned	nActivePart;	// 0..3 currently edited part
	unsigned	nPerfView;	// 0 = MAIN, 1 = SPLIT/MIDI/PAN
	boolean		bPerfEnc6IsTR;	// Temporary assign of encoder [6] to active part TR
	unsigned	nScreenSaverMin; // 0 = OFF, 1, 3, 5, 10 minutes
	unsigned	nModalTimeoutDs; // 10, 15, 20, 25, 30 deciseconds (1.0..3.0 s)
	unsigned	nGloSub;	 // 0 = GLOBAL, 1 = MICROTONALITY, 2 = MIDI MONITOR, 3 = VELOCITY CURVE
	unsigned	nOscSub;	 // 0 = MAIN, 1 = EXTRA, 2 = OSC 3
	unsigned	nFiltSub;	 // 0 = MAIN, 1 = ADV
	unsigned	nLfoSub;	 // 0 = MAIN, 1 = MOD, 2 = CLK
	unsigned	nArpSub;	 // 0 = ARP, 1 = VOICE, 2 = VEL
	unsigned	nSubCol;	 // 0 = left column box, 1 = right column box (for multi-column sub-tabs)
	boolean		bHelpMode;	 // TRUE when circular (?) help button is active
	boolean		bHelpOpen;	 // TRUE when contextual help popup is visible
	char		HelpTitle[48];
	char		HelpBody[320];
	unsigned	nMasterTuneIdx;	 // 0=415, 1=432, 2=440, 3=442, 4=444 Hz
	unsigned	nMicroScale;	 // 0..11 built-in, 12 = custom .SCL
	unsigned	nMicroRoot;	 // 0..11 (C..B)
	char		MicroCustomName[24];
	float		MicroCents12[12]; // active 12-note cent deviations (C..B) for display

	// Velocity Curves (GLO -> VEL, SD:/ESSOSVEL.BIN)
	unsigned	nVelCurveIdx;       // 0..5 built-in, 6..9 custom slot 0..3
	unsigned	nVelCustomSel;      // 0..3 selected custom slot
	u8		VelActiveLUT[128];  // live LUT applied to incoming MIDI NoteOn velocity
	u8		VelCustomLUT[4][128]; // 4 saved custom drawable curves
	char		VelCustomNames[4][16];
	boolean		bVelDrawing;        // TRUE while finger is dragging on the curve graph
	int		nVelLastX;          // last drawn MIDI in (0..127) for smooth interpolation
	u8		nLastVelIn;         // last incoming MIDI NoteOn velocity (live dot)
	u8		nLastVelOut;        // mapped output velocity (live dot)

	// MIDI Monitor (GLO -> MIDI)
	unsigned	nMidiMonFilterMask; // bitmask of MMF_* (default: all except MMF_CLK)
	unsigned	nMidiMonChFilter;   // 0 = ALL, 1..16 = specific MIDI channel
	unsigned	nMidiMonSrcFilter;  // 0 = ALL, 1 = DIN, 2 = USB
	boolean		bMidiMonPaused;
	boolean		bMidiMonShowHex;
	boolean		bMidiMonLogging;
	unsigned	nMidiMonLogBytes;
	unsigned	nMidiMonLogEvents;
	unsigned	nMidiMonTotalRx;
	unsigned	nMidiMonClockBPM;   // estimated BPM from incoming 0xF8 (0 = none)
	unsigned	nMidiMonActiveNotes;
	unsigned	nMidiMonStuckCount;
	TMidiStuckInfo	MidiMonStuck[4];    // first 4 stuck notes (>5s held) for display
	unsigned	nMidiMonCount;      // valid entries in pMidiMonBuf (0..MIDI_MON_CAP)
	unsigned	nMidiMonHead;       // next write index in pMidiMonBuf
	TMidiMonEntry	*pMidiMonBuf;       // ring buffer owned by CKernel
	unsigned	nTDMShift;	// 0..7 live 32-bit word shift for 192 kHz 4-out TDM alignment
	boolean		bOutCopy4x;	// A/B test: FALSE = 4-out TDM, TRUE = mirror OUT 1-2 to all 4 slots
	unsigned	nOutGainPct;	// 0..100% digital master output level (default 60%)
	unsigned	nBacklightPct;	// 10..100% DSI screen backlight (default 100%)
	unsigned	nAngleComp;	// 0..6 viewing angle compensation (matches Kodamo)
	unsigned	nKeyLedLevel;	// Key backlight level (GPIO 24)
	boolean		bDragOutGain;	// TRUE while dragging OUT GAIN slider on GLO
	boolean		bDragBacklight;	// TRUE while dragging BACKLIGHT slider on GLO
	TUILang		Lang;		// UI language (EN/FR/ITA/DE/ES)
	TPerfPartUI	Parts[4];
	boolean		bPartPolyLimit[4];	// TRUE while part is hitting CPU/polyphony safeguard
	boolean		bPolyBlinkOn;		// fast (~7.7 Hz) blink phase for MULTI red border alert

	// Sequencer snapshot & Shared Librarian (MELODIC | DRUM) + Drum Engine + Song Arranger
	CArpSequencer	*pSeq;
	CDrumEngine	*pDrums;
	CSongEngine	*pSong;
	unsigned	nSeqSub;		// 0 = SONG, 1 = SEQ, 2 = DRUM SEQ, 3 = DRUM KIT, 4 = LIBRARIAN
	unsigned	nSongSelRow;		// 0..31 selected row in SONG editor
	unsigned	nSongTopRow;		// scroll offset for SONG editor table
	unsigned	nSongModalPart;		// 0..4 selected part inside ModalSongRow
	unsigned	nSongModalBank;		// 0 = PRESET, 1 = U1 (1-8), 2 = U2 (9-16)
	boolean		bSongModalFill;		// TRUE = ModalSongRow/PatPicker edit the row's FILL patterns
	unsigned	nLiveTopRow;		// scroll offset for LIVE section pads

	// Live Performance Toolset (non-destructive offsets & FX)
	s8		cLiveCut[4];		// -64..+63 per-part composite cutoff offset
	s8		cLiveDJFilter;		// -64..+63 master post-mix DJ filter (LP<-0->HP)
	u8		ucLiveSpace;		// 0..100% dotted-8th dub wash space send
	s8		cLiveDecay;		// -64..+63 global synth+drum decay offset
	u8		ucLiveEnc6Mode;		// 0 = SPACE, 1 = DECAY, 2 = BPM
	s8		nLiveNudgeDir;		// -1, 0, +1 momentary beat phase nudge
	u8		nLiveBeat;		// 0..3 current beat for LED chaser
	boolean		bLiveTransportPlaying;
	unsigned	nSeqBlock;		// 0..3 (16-step page for 1..64 length)
	unsigned	nSeqSelStep;		// 0..63 encoder-selected melodic step
	unsigned	nDrumBlock;		// 0..3 (16-step page for 1..64 length)
	unsigned	nDrumSelIns;		// 0..10 selected instrument in DRUM KIT / DRUM SEQ
	unsigned	nDrumSelStep;		// 0..63 encoder-selected drum step
	int		nDrumDragSlider;	// -1 = none, 0..5 = voice sliders, 6 = bus lvl, 7 = bus drv
	unsigned	nSeqTimingTarget;	// 0 = melodic SEQ, 1 = DRUM SEQ
	boolean		bSeqTimingDragBPM;	// TRUE while dragging BPM slider in ModalSeqTiming
	unsigned	nSeqLibMode;		// 0 = MELODIC, 1 = DRUM, 2 = SONG
	unsigned	nSeqLibSel;		// 0..23 (or 0..7 for SONG)
	unsigned	nSeqLibPage;		// 0 = presets, 1 = user 1-8, 2 = user 9-16
	boolean		bSeqLibPreview;		// TRUE when previewing from librarian
	int		nSeqLibPreviewIdx;	// -1 or index currently previewed
	unsigned	nSeqLibPreviewMode;	// 0 = MELODIC, 1 = DRUM, 2 = SONG
	char		SeqCurName[4][20];	// name of loaded melodic sequence per part (0..3)
	char		DrumCurName[20];	// name of loaded drum pattern
	const TSeqLibEntry *pSeqLib;		// owned by CKernel (SEQ_LIB_TOTAL_COUNT entries)
	const TDrumPattern *pDrumLib;		// owned by CKernel (DR_LIB_TOTAL_COUNT entries)
	const TSong        *pSongLib;		// owned by CKernel (SONG_LIB_COUNT entries)

	// MIDI Learn Mode & GLO -> LEARN / Librarian state
	boolean              bMidiLearnMode;	// TRUE when header (L) icon is active
	boolean              bLearnFlashActive;	// TRUE during initial flash when Learn turns ON
	boolean              bLearnFlashOn;	// flash phase toggle
	boolean              bLearnArmed;	// TRUE when ModalMidiLearn is listening for a new/replacement CC
	s16                  nLearnRowVal[MIDI_LEARN_MAX_ENTRIES]; // live values for MAPPINGS mini-sliders
	unsigned             nLearnSub;		// 0 = MAPPINGS, 1 = SETS (Librarian)
	unsigned             nLearnSel;		// selected mapping index (0..31)
	unsigned             nLearnTop;		// scroll top in MAPPINGS (0, 7, 14, ...)
	unsigned             nLearnLibSlot;	// selected Librarian slot (0..15)
	unsigned             nLearnLibPage;	// 0 = slots 1-8, 1 = slots 9-16
	unsigned             nLearnActiveSlot;	// currently loaded Librarian slot (0..15)
	boolean              bLearnHasClip;	// TRUE if a set is in the copy clipboard
	int                  nLearnEditIdx;	// -1 = new/upsert, 0..31 = editing existing row
	TMidiLearnEntry      LearnEdit;		// working entry inside ModalMidiLearn
	int                  nLearnLiveCCVal;	// -1 = none yet, 0..127 last received CC value
	int                  nLearnLiveMapped;	// last mapped value in [sUserMin..sUserMax]
	int                  nLearnDragSlider;	// -1 = none, 0 = MIN slider, 1 = MAX slider
	const TMidiLearnSet *pLearnActive;	// read-only ptr to CKernel::m_LearnActive
	const TMidiLearnSet *pLearnLib;		// read-only ptr to CKernel::m_LearnLib[16]
};

// Action codes returned by HandleTouchDown / HandleTouchMove / HandleEncoder
enum TUIAction
{
	UIActNone = 0,
	UIActRedraw = 1,
	UIActParam = 2,
	UIActReboot = 3,
	UIActUnison = 4,
	UIActSeqPlay = 5,
	UIActSeqRec = 6,
	UIActSeqClear = 7,
	UIActBPM = 8,
	UIActPatchPrev = 9,
	UIActPatchNext = 10,
	UIActBankToggle = 11,
	UIActPatchSelect = 12,
	UIActPatchInit = 13,
	UIActPerfToggle = 14,
	UIActPerfSelect = 15,
	UIActPerfPatchPrev = 16,
	UIActPerfPatchNext = 17,
	UIActPerfBankToggle = 18,
	UIActPerfVolDec = 19,
	UIActPerfVolInc = 20,
	UIActPerfSolo = 21,
	UIActPerfChNext = 22,
	UIActPerfLoDec = 23,
	UIActPerfLoInc = 24,
	UIActPerfHiDec = 25,
	UIActPerfHiInc = 26,
	UIActPerfTrDec = 27,
	UIActPerfTrInc = 28,
	UIActPerfPanDec = 29,
	UIActPerfPanInc = 30,
	UIActScreenSaver = 31,
	UIActAskReboot = 32,
	UIActSavePatch = 33,
	UIActCopyBank = 34,
	UIActCopyRange = 35,
	UIActRestoreFactory = 36,
	UIActModalConfirm = 37,
	UIActModalCancel = 38,
	UIActBankPrev = 39,
	UIActBankNext = 40,
	UIActPerfVolSet = 41,
	UIActPerfOutNext = 42,
	UIActLoadUSBSyx = 43,
	UIActClearPatch = 44,
	UIActClearBank = 45,
	UIActLangNext = 46,
	UIActTDMShiftNext = 47,
	UIActOutGainSet = 48,
	UIActOutCopy4xToggle = 49,
	UIActBacklightSet = 50,
	UIActAngleCompNext = 51,
	UIActDACSync = 52,
	UIActPerfStateNext = 53,
	UIActPerfPanSet = 54,
	UIActPerfTrSet = 55,
	UIActKeyBacklightToggle = 56,
	UIActCopySingle = 57,
	UIActCopyAll = 58,
	UIActSoftThruToggle = 59,
	UIActInstallSD = 60,
	UIActKeyRangeApply = 61,
	UIActRenameApply = 62,
	UIActPerfLoad = 63,
	UIActPerfSave = 64,
	UIActPerfClear = 65,
	UIActPerfCopy = 66,
	UIActMidiSaverToggle = 67,
	UIActPerfPickPatchApply = 68,
	UIActPerfPickOpen = 69,
	UIActPerfChSet = 70,
	UIActPerfOutSet = 71,
	UIActModalTimeoutNext = 72,
	UIActMasterTuneNext = 73,
	UIActMicroScaleSet = 74,
	UIActMicroRootNext = 75,
	UIActMicroLoadSCL = 76,
	UIActMidiMonFilterToggle = 77,
	UIActMidiMonChNext = 78,
	UIActMidiMonSrcNext = 79,
	UIActMidiMonPauseToggle = 80,
	UIActMidiMonClear = 81,
	UIActMidiMonLogToggle = 82,
	UIActMidiMonHexToggle = 83,
	UIActMidiMonPanic = 84,
	UIActVelCurveSet = 85,
	UIActVelCustomSave = 86,
	UIActVelCustomReset = 87,
	UIActVelCustomDraw = 88,
	UIActVelCustomSmooth = 89,
	UIActSeqLibPreview = 90,
	UIActSeqLibLoad = 91,
	UIActSeqLibSave = 92,
	UIActSeqLibDupl = 93,
	UIActSeqLibRename = 94,
	UIActSeqLibDelete = 95,
	UIActDrumPlay = 96,
	UIActDrumClear = 97,
	UIActDrumHit = 98,
	UIActDrumKitReset = 99,
	UIActDrumKitSave = 100,
	UIActSeqAllPlay = 101,
	UIActSongPlay = 102,
	UIActSongSave = 103,
	UIActSongLoad = 104,
	UIActSongRename = 105,
	UIActLiveJump = 106,
	UIActLiveMute = 107,
	UIActLiveRollDown = 108,
	UIActLiveRollUp = 109,
	UIActLiveFillDown = 110,
	UIActLiveFillUp = 111,
	UIActSongDefault = 112,
	UIActSongClear = 113,
	UIActSongCopy = 114,
	UIActSongPaste = 115,
	UIActLiveCutChanged = 116,
	UIActLiveDJFilterChanged = 117,
	UIActLiveSpaceChanged = 118,
	UIActLiveDecayChanged = 119,
	UIActLiveResetFX = 120,
	UIActLiveTapTempo = 121,
	UIActLiveNudgeStart = 122,
	UIActLiveTranspose = 123,
	UIActSeqMidiOutToggle = 124,
	UIActMidiLearnSave = 125,
	UIActMidiLearnUnmap = 126,
	UIActMidiLearnDeleteRow = 127,
	UIActMidiLearnClearAllAsk = 128,
	UIActMidiLearnSetLoad = 129,
	UIActMidiLearnSetSave = 130,
	UIActMidiLearnSetCopy = 131,
	UIActMidiLearnSetPaste = 132,
	UIActMidiLearnSetDeleteAsk = 133,
	UIActMidiLearnHint = 134,
	UIActMidiLearnToggleRow = 135
};

class CEssenceUI
{
public:
	typedef void (*TUITickFn) (void *pArg);

	CEssenceUI (C2DGraphics *pGraphics);

	void SetTickCallback (TUITickFn pFn, void *pArg) { m_pTickFn = pFn; m_pTickArg = pArg; }
	void Draw (const TUIState &State);
	void DrawSavingBanner (const char *pSub, TUILang Lang = LangEN);

	int HandleTouchDown (TUIState &State, unsigned nX, unsigned nY, int &outByte, int &outVal);
	int HandleTouchMove (TUIState &State, unsigned nX, unsigned nY, int &outByte, int &outVal);
	void HandleTouchUp (TUIState &State);

	// Maps physical I2C1 encoder index 0..5 -> contextual strip [1]..[6]
	int HandleStripEncoder (TUIState &State, unsigned nEncIdx, int nDelta, int &outByte, int &outVal);
	boolean NudgeSelectedKnob (TUIState &State, int nDelta, int &outByte, int &outVal);

	static unsigned GetPageKnobCount (TUIPage Page);
	static const TKnobDef *GetPageKnobs (TUIPage Page);

private:
	void DrawModal (const TUIState &State);
	void DrawToast (const TUIState &State);
	void DrawMouseCursor (const TUIState &State);
	void DrawSelCard (int x, int y, int w, int h, boolean bSel, T2DColor Accent);
	void DrawHeader (const TUIState &State);
	void DrawEncoderStrip (const TUIState &State);
	void DrawTabBar (const TUIState &State);

	void DrawBadge (int x, int y, unsigned nNum, boolean bActive);
	void DrawBarGauge (int x, int y, int w, int h, int val, int minV, int maxV,
			   boolean bBipolar, T2DColor Col);
	void DrawOscWave (int x, int y, int w, int h, u8 ucShape, u8 ucPW, T2DColor Col);
	void DrawFilterCurve (int x, int y, int w, int h, u8 ucCut, u8 ucRes, u8 ucMode, T2DColor Col);
	void DrawADSRCurve (int x, int y, int w, int h, u8 a, u8 d, u8 s, u8 r, T2DColor Col);
	void DrawLFOWave (int x, int y, int w, int h, u8 ucShape, T2DColor Col);
	void DrawPillButton (int x, int y, int w, int h, const char *pLabel, boolean bActive, T2DColor Col);

	void DrawHomePage (const TUIState &State);
	void DrawLivePage (const TUIState &State);
	void DrawPerfPage (const TUIState &State);
	void DrawPerfMgrPage (const TUIState &State);
	void DrawPatchPage (const TUIState &State);
	void DrawKeyRangeModal (const TUIState &State);
	void DrawRenameModal (const TUIState &State);
	void DrawPatchPickerModal (const TUIState &State);
	void DrawOscPage (const TUIState &State);
	void DrawFiltPage (const TUIState &State);
	void DrawEnvPage (const TUIState &State);
	void DrawLfoPage (const TUIState &State);
	void DrawModPage (const TUIState &State);
	void DrawFxPage (const TUIState &State);
	void DrawArpPage (const TUIState &State);
	void DrawSeqPage (const TUIState &State);
	void DrawGloPage (const TUIState &State);
	void DrawGloLearnPage (const TUIState &State);
	void DrawMidiLearnModal (const TUIState &State);
	void DrawLearnMappedOverlay (const TUIState &State);
	boolean ResolveLearnTouch (TUIState &State, unsigned nX, unsigned nY, TMidiLearnEntry &outEntry);
	void DrawCreditsPage (const TUIState &State);

	void GetStripItem (const TUIState &State, unsigned idx,
			   const char *&pLabel, char *pValBuf,
			   int &val, int &minV, int &maxV, boolean &bBipolar) const;

private:
	C2DGraphics *m_pG;
	TUITickFn    m_pTickFn;
	void        *m_pTickArg;
};

#endif

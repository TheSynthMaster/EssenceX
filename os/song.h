//
// song.h - EssenceX Row-Based Song Arranger & Live Performance Engine
//
#ifndef _essence_song_h
#define _essence_song_h

#include <circle/types.h>
#include "seq.h"
#include "drums.h"

#define SONG_MAX_ROWS		32u
#define SONG_LIB_PRESET_COUNT	8u
#define SONG_LIB_USER_COUNT	16u
#define SONG_LIB_TOTAL_COUNT	(SONG_LIB_PRESET_COUNT + SONG_LIB_USER_COUNT)
#define SONG_LIB_COUNT		SONG_LIB_TOTAL_COUNT

// Block filter per song row
#define SONG_BLK_ALL		0u
#define SONG_BLK_1_16		1u
#define SONG_BLK_17_32		2u
#define SONG_BLK_33_48		3u
#define SONG_BLK_49_64		4u

// Mute mask bits
#define SONG_MUTE_P1		(1u << 0)
#define SONG_MUTE_P2		(1u << 1)
#define SONG_MUTE_P3		(1u << 2)
#define SONG_MUTE_P4		(1u << 3)
#define SONG_MUTE_DRUM		(1u << 4)
#define SONG_MUTE_BD		(1u << 5)	// Live-only Kick Kill (not stored in TSongRow)

// ROLL acceleration speed (bits 0..1: beats per ratchet stage) + quantize flag (bit 2)
#define SONG_ROLL_VSLOW		0u	// 2 bars (8 beats) per stage
#define SONG_ROLL_SLOW		1u	// 1 bar  (4 beats) per stage (default)
#define SONG_ROLL_MED		2u	// 1/2 bar (2 beats) per stage
#define SONG_ROLL_FAST		3u	// 1 beat per stage
#define SONG_ROLL_QNT		4u	// bit 2: 1 = snap ROLL start to next beat, 0 = instant (FREE)

struct TSongRow
{
	s8  cMelPat[4];		// -1 = keep/off, 0..47 = melodic library slot
	s8  cDrumPat;		// -1 = keep/off, 0..47 = drum library slot
	u8  ucBlock;		// SONG_BLK_* (0=ALL, 1=1-16, 2=17-32, 3=33-48, 4=49-64)
	u8  ucReps;		// 0 = infinite LOOP, 1..32 repetitions
	s8  cTranspose;		// -24..+24 semitones
	u8  ucBPM;		// 0 = keep current, 40..240 override
	u8  ucMuteMask;		// SONG_MUTE_* bits (1 = muted)
	u8  ucPad[2];
	s8  cFillMel[4];	// FILL pattern per melodic part: -1 = AUTO fill, 0..47 = library slot
	s8  cFillDrum;		// FILL drum pattern: -1 = AUTO fill, 0..47 = library slot
	u8  ucPad2;
};

// Legacy v6 on-disk layout (before FILL fields), converted on load
struct TSongRowV6
{
	s8  cMelPat[4];
	s8  cDrumPat;
	u8  ucBlock;
	u8  ucReps;
	s8  cTranspose;
	u8  ucBPM;
	u8  ucMuteMask;
	u8  ucPad[2];
};

struct TSong
{
	u8       ucUsed;
	u8       ucRowCount;	// 1..SONG_MAX_ROWS
	u8       ucHasPatches;	// 1 = part patch/mixer snapshot stored in song
	u8       ucRollSpeed;	// SONG_ROLL_* (0=2 bars, 1=1 bar, 2=1/2 bar, 3=1 beat per stage)
	u8       ucPartEnabled[4];
	u8       ucPartBank[4];	// 0..25 (A..Z)
	u8       ucPartSlot[4];	// 0..127
	u8       ucPartVol[4];	// 0..127
	char     Name[20];
	TSongRow Rows[SONG_MAX_ROWS];
};

struct TSongV6
{
	u8       ucUsed;
	u8       ucRowCount;
	u8       ucHasPatches;
	u8       ucRollSpeed;
	u8       ucPartEnabled[4];
	u8       ucPartBank[4];
	u8       ucPartSlot[4];
	u8       ucPartVol[4];
	char     Name[20];
	TSongRowV6 Rows[SONG_MAX_ROWS];
};

class CSongEngine
{
public:
	CSongEngine (void);

	void InitDemoSong (void);
	static void InitGenreSongs (TSong *pLib);
	static void ConvertV6 (const TSongV6 &in, TSong &out);
	void Clear (void);

	TSong &GetSong (void) { return m_Song; }
	const TSong &GetSong (void) const { return m_Song; }

	boolean IsPlaying (void) const { return m_bPlaying; }
	unsigned GetCurrentRow (void) const { return m_nCurRow; }
	unsigned GetCurrentRep (void) const { return m_nCurRep; }
	unsigned GetPendingJump (void) const { return (m_nJumpRow >= 0) ? (unsigned) m_nJumpRow : 0xFFu; }
	boolean HasPendingJump (void) const { return m_nJumpRow >= 0; }
	boolean IsRowLoop (void) const { return m_bLoopRow; }
	void ToggleRowLoop (void) { m_bLoopRow = !m_bLoopRow; }
	void SetRowLoop (boolean bOn) { m_bLoopRow = bOn; }

	unsigned GetLiveMuteMask (void) const { return m_nLiveMuteMask; }
	void ToggleLiveMute (unsigned nBit) { m_nLiveMuteMask ^= (1u << (nBit & 7u)); m_nLiveMuteMask &= 0x3Fu; }
	void SetLiveMuteMask (unsigned nMask) { m_nLiveMuteMask = nMask & 0x3Fu; }

	// Bar-quantized Live Mutes (M.QNT)
	boolean IsMuteQuantized (void) const { return m_bMuteQuant; }
	void ToggleMuteQuant (void) { m_bMuteQuant = !m_bMuteQuant; if (!m_bMuteQuant) m_nPendingMuteToggle = 0u; }
	unsigned GetPendingMuteToggle (void) const { return m_nPendingMuteToggle; }
	void TriggerLiveMutePad (unsigned nBit, boolean bAnyTransportPlaying);

	// Live Performance Transpose (-24..+24 semitones, non-destructive)
	int GetLiveTranspose (void) const { return (int) m_cLiveTranspose; }
	int GetTargetLiveTranspose (void) const { return m_bLiveTrPending ? (int) m_cPendingLiveTr : (int) m_cLiveTranspose; }
	boolean HasPendingLiveTranspose (void) const { return m_bLiveTrPending; }
	void SetLiveTransposeTarget (int nSemis, CArpSequencer pSeq[4], const TSeqLibEntry *pSeqLib);
	void RefreshLiveTranspose (CArpSequencer pSeq[4], const TSeqLibEntry *pSeqLib);

	// Quantized RST FX arming & live state reset
	void ArmResetFX (boolean bArm) { m_bResetFXArmed = bArm; if (!bArm) m_bResetFXFired = FALSE; }
	boolean IsResetFXWaiting (void) const { return m_bResetFXArmed; }
	boolean ConsumeResetFXFired (void) { boolean f = m_bResetFXFired; m_bResetFXFired = FALSE; return f; }
	void ResetLivePerfState (CArpSequencer pSeq[4], CDrumEngine &Drums, const TSeqLibEntry *pSeqLib);

	// Beat readout (0..3) for on-screen & front-panel LED chaser
	unsigned GetCurrentBeat (unsigned nBPM, const CArpSequencer pSeq[4], const CDrumEngine &Drums) const;

	// Momentary DJ Loop Roll (1/4 -> 1/8 -> 1/16 -> 1/32 acceleration)
	boolean IsRollActive (void) const { return m_bRoll || m_bReleaseDropWait; }
	boolean IsRollApplied (void) const { return (m_bRoll || m_bReleaseDropWait) && m_bRollApplied; }
	boolean IsRollWaiting (void) const { return m_bRoll && !m_bRollApplied; }
	boolean IsRollReleasing (void) const { return !m_bRoll && m_bReleaseDropWait && m_bRollApplied; }
	boolean IsRollQuantized (void) const { return (m_Song.ucRollSpeed & SONG_ROLL_QNT) != 0; }
	unsigned GetRollSpeed (void) const { return m_Song.ucRollSpeed & 3u; }
	void ToggleRollQuant (void) { m_Song.ucRollSpeed ^= SONG_ROLL_QNT; }
	void CycleRollSpeed (void) { m_Song.ucRollSpeed = (u8) ((m_Song.ucRollSpeed & SONG_ROLL_QNT) | ((m_Song.ucRollSpeed + 1u) & 3u)); }
	unsigned GetRollStage (void) const { return m_nRollStage; }
	void SetRoll (boolean bOn);

	// Momentary Fill (held): beat-quantized variation of the playing row (assigned fill patterns or AUTO fill)
	boolean IsFillActive (void) const { return m_bFill; }
	boolean IsFillApplied (void) const { return m_bFillApplied; }
	boolean IsFillWaiting (void) const { return m_bFill && !m_bFillApplied && m_bPlaying; }
	void SetFill (boolean bOn) { m_bFill = bOn; }

	// Row editing helpers
	unsigned AddRow (void);
	void DeleteRow (unsigned nRow);
	void DuplicateRow (unsigned nRow);
	void MoveRow (unsigned nRow, int nDir);

	// Playback control (called from CKernel with live engine pointers)
	void Start (CArpSequencer pSeq[4], CDrumEngine &Drums,
		    const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
		    unsigned nStartRow = 0, sy_synth *pSynths[4] = 0);
	void Stop (CArpSequencer pSeq[4], CDrumEngine &Drums, sy_synth *pSynths[4] = 0);
	void QueueJump (unsigned nRow);
	void NextRow (void);
	void PrevRow (void);

	// Periodic update from main loop (single authoritative transport pump)
	void Update (unsigned nDeltaUs, CArpSequencer pSeq[4], CDrumEngine &Drums,
		     const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
		     unsigned &inoutBPM, sy_synth *pSynths[4] = 0);

private:
	void ApplyRow (unsigned nRow, CArpSequencer pSeq[4], CDrumEngine &Drums,
		       const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
		       unsigned &inoutBPM, unsigned nInitialElapsedUs, sy_synth *pSynths[4] = 0);
	void AdvanceSlipClock (unsigned nUs, unsigned nBarUs);
	void ApplyFillLoad (unsigned nRow, CArpSequencer pSeq[4], CDrumEngine &Drums,
			    const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
			    unsigned nBPM, boolean bFill, boolean bSync, unsigned nRowTotalUs,
			    sy_synth *pSynths[4]);
	void UpdateAllEngines (unsigned nUs, CArpSequencer pSeq[4], CDrumEngine &Drums, sy_synth *pSynths[4]);

private:
	TSong    m_Song;
	boolean  m_bPlaying;
	boolean  m_bLoopRow;
	boolean  m_bRoll;
	boolean  m_bFill;
	unsigned m_nCurRow;
	unsigned m_nCurRep;
	int      m_nJumpRow;
	unsigned m_nLiveMuteMask;
	unsigned m_nRowAccumUs;
	unsigned m_nRollAccumUs;
	unsigned m_nRollStage;	// 0=1/4, 1=1/8, 2=1/16, 3=1/32
	boolean  m_bRollApplied;
	unsigned m_nBarInRow;
	unsigned m_nLastBPM;
	unsigned m_nRollAnchorSeq[4];
	unsigned m_nRollAnchorDrum;
	boolean  m_bRollJustPressed;
	boolean  m_bSlipRowPending;
	unsigned m_nSlipNextRow;
	boolean  m_bReleaseDropWait;
	boolean  m_bFillApplied;
	unsigned m_nFillRow;
	boolean  m_bMuteQuant;
	unsigned m_nPendingMuteToggle;
	s8       m_cLiveTranspose;
	s8       m_cPendingLiveTr;
	boolean  m_bLiveTrPending;
	boolean  m_bResetFXArmed;
	boolean  m_bResetFXFired;
};

#endif

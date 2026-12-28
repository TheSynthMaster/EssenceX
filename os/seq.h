//
// seq.h - EssenceX ARP Sequencer & PLAY OVER (faithful to InfeKt-FM1 app.c)
//
#ifndef _essence_seq_h
#define _essence_seq_h

#include <circle/types.h>

extern "C" {
#include "synth.h"
}

#ifndef _ESSENCE_TIMING_QUANT_H
#define _ESSENCE_TIMING_QUANT_H
static inline unsigned EssenceQuantUs (unsigned nBPM)
{
	unsigned bpm = (nBPM == 0u) ? 120u : (nBPM < 40u ? 40u : (nBPM > 240u ? 240u : nBPM));
	unsigned den = bpm * 128u;
	unsigned q = (60000000u + (den >> 1)) / den;
	return (q < 64u) ? 64u : q;
}

static inline unsigned EssenceTickUs (unsigned nBPM, unsigned nDiv)
{
	static const unsigned s_Shift[5] = { 4u, 3u, 2u, 1u, 0u };
	return EssenceQuantUs (nBPM) << s_Shift[nDiv % 5u];
}

static inline unsigned EssenceStepUs (unsigned nBPM, unsigned nDiv)
{
	return EssenceTickUs (nBPM, nDiv) << 3;
}
#endif

#define SQ_MAX_STEPS	64
#define SQ_MAX_LIVE	16

#define SEQ_LIB_PRESET_COUNT	16
#define SEQ_LIB_USER_COUNT	32
#define SEQ_LIB_TOTAL_COUNT	(SEQ_LIB_PRESET_COUNT + SEQ_LIB_USER_COUNT)

// Pattern flags (matching InfeKt-FM1 SQ_PARP / SQ_NLAT / SQ_NRQ / SQ_POV)
#define SQ_FLAG_PATCH_ARP	(1u << 0)
#define SQ_FLAG_KEY_LATCH	(1u << 1)
#define SQ_FLAG_REC_QUANT	(1u << 2)
#define SQ_FLAG_PLAY_OVER	(1u << 3)

enum TSQEvent
{
	SQEvPoly = 0,	// play all held/latched fingers
	SQEvNote = 1,	// base note + offset
	SQEvFing1 = 2,	// 1st held finger + offset (2..9 = FING 1..8)
	SQEvFing8 = 9
};

// Per-step expression flags
#define SQ_STEP_ACCENT	(1u << 0)	// +30 velocity boost (clamped to 127)
#define SQ_STEP_TIE	(1u << 1)	// legato overlap with next step (no envelope gap)
#define SQ_STEP_SLIDE	(1u << 2)	// portamento glide (CC #65 = 127) + legato

// Ratchet velocity curve & timing spread
#define SQ_RVEL_FLAT	0u
#define SQ_RVEL_DOWN	1u	// fade-out
#define SQ_RVEL_UP	2u	// fade-in

#define SQ_RSPR_EVEN	0u	// equal spacing
#define SQ_RSPR_ACCEL	1u	// accelerating roll
#define SQ_RSPR_DECEL	2u	// decelerating roll

struct TSQStep
{
	u8 ucActive;	// 0 = rest, 1 = active
	u8 ucEvent;	// TSQEvent
	s8 cOffset;	// -48..+48 semitones
	u8 ucLength;	// 1..32 (in 1/8-step ticks; 4 = half step, 8 = 1 step)
	u8 ucVelocity;	// 1..127
	u8 ucFlags;	// SQ_STEP_* bitmask
	s8 cAlign;	// -7..+7 microtiming in 1/8-step ticks
	u8 ucProb;	// 1..100 % probability (0 = treated as 100%)
	u8 ucRatchet;	// 1..4 repeats inside step (0 = treated as 1)
	u8 ucRatchVel;	// SQ_RVEL_*
	u8 ucRatchSpread; // SQ_RSPR_*
};

struct TSeqLibEntry
{
	u8      ucUsed;		// 1 = populated, 0 = empty
	u8      ucLength;	// 16, 32, or 64
	u8      ucDivision;	// 0..4
	u8      ucBPM;		// 40..240
	u8      ucBaseNote;	// 0..127
	u8      ucFlags;	// SQ_FLAG_*
	char    Name[20];	// Sequence name
	TSQStep Steps[SQ_MAX_STEPS];
};

struct TSQLiveNote
{
	boolean  bLive;
	u8	 ucNote;
	unsigned nTicksLeft;
};

class CArpSequencer
{
public:
	CArpSequencer (void);

	void InitDemoPattern (void);
	void ClearPattern (void);

	typedef void (*TMIDIOutFn)(void *pArg, u8 ucStatus, u8 ucD1, u8 ucD2, boolean bAllOff);
	void SetMIDIOutput (TMIDIOutFn pFn, void *pArg) { m_pMIDIOut = pFn; m_pMIDIArg = pArg; }

	void SetPlaying (boolean bPlay, sy_synth *pSynth);
	void SetRecording (boolean bRec);
	boolean IsPlaying (void) const { return m_bPlaying; }
	boolean IsRecording (void) const { return m_bRecording; }

	void SetFlag (unsigned nFlag, boolean bOn);
	boolean GetFlag (unsigned nFlag) const { return (m_nFlags & nFlag) != 0; }

	void SetLength (unsigned nSteps);	// 1..64
	unsigned GetLength (void) const { return m_nLength; }

	void SetDivision (unsigned nDiv);	// 0=0.25x, 1=0.5x, 2=1x, 3=2x, 4=4x
	unsigned GetDivision (void) const { return m_nDivision; }
	void ResetPhase (boolean bFireNow = FALSE)
	{
		m_nRatchetLeft = 0;
		m_nRatchetAccUs = 0;
		if (bFireNow)
		{
			unsigned nTickUs = EssenceTickUs (m_nBPM, m_bRollMode ? m_nRollDiv : m_nDivision);
			m_nStep = m_nLength ? (m_nLength - 1u) : 0u;
			m_nSubTick = 7u;
			m_nAccumUs = nTickUs;
		}
		else
		{
			m_nAccumUs = 0;
			m_nSubTick = 0;
			m_nStep = 0;
		}
	}

	boolean IsRollMode (void) const { return m_bRollMode; }
	unsigned ResolveRollStep (unsigned nRelPos) const;
	void EngageRollInPhase (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedInBeatUs);
	void StartRollStage (sy_synth *pSynth, unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedAfterUs);
	void DisengageRollToSlip (sy_synth *pSynth, unsigned nRowTotalUs, boolean bFireBoundaryStep = FALSE);
	void SyncPlayInPhase (sy_synth *pSynth, boolean bPlay, unsigned nRowTotalUs);
	void SetFillAuto (boolean bOn) { m_bFillAuto = bOn; }
	boolean IsFillAuto (void) const { return m_bFillAuto; }

	void SetBPM (unsigned nBPM);
	unsigned GetBPM (void) const { return m_nBPM; }

	void SetBaseNote (u8 ucNote) { m_ucBaseNote = ucNote; }
	u8 GetBaseNote (void) const { return m_ucBaseNote; }

	unsigned GetCurrentStep (void) const { return m_nStep; }
	TSQStep &GetStep (unsigned idx) { return m_Steps[idx & 63]; }
	const TSQStep &GetStep (unsigned idx) const { return m_Steps[idx & 63]; }

	void ExportPattern (TSeqLibEntry &out) const;
	void ImportPattern (const TSeqLibEntry &in);
	void LoadSliceAndSync (const TSeqLibEntry &in, unsigned nStepOff, unsigned nStepLen,
			       unsigned nBPM, u8 ucBaseNote, boolean bPlay);

	// Routes incoming MIDI/key note respecting PLAY OVER (SY_PLAIN + sq_own[4]) and REC
	void HandleNote (sy_synth *pSynth, u8 ucStatus, u8 ucNote, u8 ucVel);

	// Called periodically (pass elapsed microseconds since last call)
	void Update (sy_synth *pSynth, unsigned nDeltaUs);

	// Panic: clears solo & sequencer live notes
	void AllNotesOff (sy_synth *pSynth);

private:
	u8 WrapSeqNote (u8 ucNote) const
	{
		return (m_nFlags & SQ_FLAG_PATCH_ARP) ? (u8) (ucNote & 0x7Fu) : (u8) ((ucNote & 0x7Fu) | SY_PLAIN);
	}
	void FireStep (sy_synth *pSynth, unsigned nStepIdx);
	void TriggerSeqNote (sy_synth *pSynth, u8 ucNote, u8 ucVel, unsigned nTicks, boolean bForceRetrig = FALSE);
	void StopAllSeqNotes (sy_synth *pSynth);
	void SendSoloNote (sy_synth *pSynth, u8 ucChBits, u8 ucNote, u8 ucVel);
	boolean IsSoloOwned (u8 ucNote) const;
	void SetSoloOwned (u8 ucNote, boolean bOn);
	boolean IsSeqSounding (u8 ucNote) const;
	void AddFinger (u8 ucNote);
	void RemoveFinger (u8 ucNote);

private:
	TMIDIOutFn	m_pMIDIOut;
	void		*m_pMIDIArg;

	TSQStep		m_Steps[SQ_MAX_STEPS];
	TSQLiveNote	m_Live[SQ_MAX_LIVE];

	// 128-bit solo note ownership mask (InfeKt-FM1 sq_own[4])
	u32		m_SoloOwn[4];

	// Held / latched input fingers (sorted ascending)
	u8		m_Fingers[8];
	unsigned	m_nFingerCount;
	u8		m_Latched[8];
	unsigned	m_nLatchedCount;

	boolean		m_bPlaying;
	boolean		m_bRecording;
	unsigned	m_nFlags;
	unsigned	m_nLength;	// 16, 32, 64
	unsigned	m_nDivision;	// 0..4 (default 2 = 1x = 1/16)
	unsigned	m_nBPM;		// 40..240
	u8		m_ucBaseNote;

	unsigned	m_nStep;
	unsigned	m_nSubTick;	// 0..7 (1/8 step)
	unsigned	m_nAccumUs;
	unsigned	m_nRng;
	boolean		m_bSlideOn;
	unsigned	m_nRatchetLeft;
	unsigned	m_nRatchetIdx;
	unsigned	m_nRatchetAccUs;
	unsigned	m_nRatchetGapUs[3];
	u8		m_ucRatchetVel[3];
	u8		m_ucRatchetNote;
	unsigned	m_nRatchetLen;
	unsigned	m_nLastStepUs;

	boolean		m_bRollMode;
	unsigned	m_nRollAnchor;
	boolean		m_bFillAuto;
	unsigned	m_nRollWinLen;
	unsigned	m_nRollDiv;
	unsigned	m_nRollPos;
};

#endif

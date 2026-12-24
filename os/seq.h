//
// seq.h - EssenceX ARP Sequencer & PLAY OVER (faithful to InfeKt-FM1 app.c)
//
#ifndef _essence_seq_h
#define _essence_seq_h

#include <circle/types.h>

extern "C" {
#include "synth.h"
}

#define SQ_MAX_STEPS	64
#define SQ_MAX_LIVE	16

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

struct TSQStep
{
	u8 ucActive;	// 0 = rest, 1 = active
	u8 ucEvent;	// TSQEvent
	s8 cOffset;	// -48..+48 semitones
	u8 ucLength;	// 1..32 (in 1/8-step ticks; 4 = half step, 8 = 1 step)
	u8 ucVelocity;	// 1..127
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

	void SetLength (unsigned nSteps);	// 16, 32, or 64
	unsigned GetLength (void) const { return m_nLength; }

	void SetDivision (unsigned nDiv);	// 0=0.25x, 1=0.5x, 2=1x, 3=2x, 4=4x
	unsigned GetDivision (void) const { return m_nDivision; }

	void SetBPM (unsigned nBPM);
	unsigned GetBPM (void) const { return m_nBPM; }

	void SetBaseNote (u8 ucNote) { m_ucBaseNote = ucNote; }
	u8 GetBaseNote (void) const { return m_ucBaseNote; }

	unsigned GetCurrentStep (void) const { return m_nStep; }
	TSQStep &GetStep (unsigned idx) { return m_Steps[idx & 63]; }
	const TSQStep &GetStep (unsigned idx) const { return m_Steps[idx & 63]; }

	// Routes incoming MIDI/key note respecting PLAY OVER (SY_PLAIN + sq_own[4]) and REC
	void HandleNote (sy_synth *pSynth, u8 ucStatus, u8 ucNote, u8 ucVel);

	// Called periodically (pass elapsed microseconds since last call)
	void Update (sy_synth *pSynth, unsigned nDeltaUs);

	// Panic: clears solo & sequencer live notes
	void AllNotesOff (sy_synth *pSynth);

private:
	void FireStep (sy_synth *pSynth, unsigned nStepIdx);
	void TriggerSeqNote (sy_synth *pSynth, u8 ucNote, u8 ucVel, unsigned nTicks);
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
};

#endif

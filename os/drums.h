//
// drums.h - EssenceX 808/909 Drum Engine & 11-Track Sequencer (ported from InfeKt-FM1)
//
#ifndef _essence_drums_h
#define _essence_drums_h

#include <circle/types.h>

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

#define DR_NI			11u
#define DR_MAX_STEPS		64u
#define DR_LIB_PRESET_COUNT	16u
#define DR_LIB_USER_COUNT	32u
#define DR_LIB_TOTAL_COUNT	(DR_LIB_PRESET_COUNT + DR_LIB_USER_COUNT)

enum EDrumInst
{
	DR_BD = 0,	// Kick
	DR_SD,		// Snare
	DR_LT,		// Low Tom
	DR_MT,		// Mid Tom
	DR_HT,		// High Tom
	DR_RS,		// Rimshot
	DR_CP,		// Handclap
	DR_CH,		// Closed Hi-Hat (chokes OH)
	DR_OH,		// Open Hi-Hat
	DR_CY,		// Cymbal
	DR_CB		// Cowbell
};

struct TDrumKitParam
{
	u8 ucLev;	// 0..127 (default 100)
	u8 ucTune;	// 0..24 (-12..+12 semitones, default 12)
	u8 ucDecay;	// 0..24 (0.25x..4x, default 12)
	u8 ucAtt;	// 0..25 (fade-in / click, default 0)
	u8 ucTone;	// 0..24 (-12..+12, default 12)
	u8 ucModel;	// 0 = 808, 1 = 909 (BD/SD/LT/MT/HT)
	u8 ucSend;	// 0..127 FX send
	s8 cPan;	// -50..+50 (0 = center)
};

struct TDrumKit
{
	TDrumKitParam Ins[DR_NI];
	u8 ucBusLevel;	// 0..127 (default 80)
	u8 ucBusDrive;	// 0..100 (default 15)
	u8 ucBusComp;	// 0..3 (0=OFF, 1=LIGHT, 2=MED, 3=HEAVY)
	u8 ucBusOut;	// 0..3 (stereo output pair 1-2..7-8)
};

struct TDrumPattern
{
	u8   ucUsed;
	u8   ucLength;		// 1..64
	u8   ucDivision;	// 0..4 (0=0.25x, 1=0.5x, 2=1x, 3=2x, 4=4x)
	u8   ucBPM;		// 40..240
	char Name[20];
	// 11 instruments x 64 steps: bitmask, accent (0..2), probability (1..100, 0=100%), ratchet (1..4, 0=1)
	u64  OnMask[DR_NI];
	u8   Accent[DR_NI][DR_MAX_STEPS];
	u8   Prob[DR_NI][DR_MAX_STEPS];
	u8   Ratchet[DR_NI][DR_MAX_STEPS];
	u8   RatchVel[DR_NI][DR_MAX_STEPS];    // 0=FLAT, 1=DOWN (fade-out), 2=UP (fade-in)
	u8   RatchSpread[DR_NI][DR_MAX_STEPS]; // 0=EVEN, 1=ACCEL, 2=DECEL
};

struct TDrumVoiceState
{
	boolean bActive;
	u8      ucIns;		// last triggered instrument
	u8      ucModel;	// 0 = 808, 1 = 909
	float   fPhase;
	float   fPhase2;
	float   fEnvA;
	float   fEnvB;
	float   fDecA;
	float   fDecB;
	float   fFreq;
	float   fSweep;
	float   fGain;
	float   fPanL;
	float   fPanR;
	float   fClick;
	float   fTone;
	float   fLp1;
	float   fHp1;
	float   fBp1;
	float   fBp2;
	unsigned nSample;
};

class CDrumEngine
{
public:
	CDrumEngine (void);

	void ResetKit (void);
	void ClearPattern (void);

	TDrumKit &GetKit (void) { return m_Kit; }
	const TDrumKit &GetKit (void) const { return m_Kit; }

	TDrumPattern &GetPattern (void) { return m_Pat; }
	const TDrumPattern &GetPattern (void) const { return m_Pat; }

	void ExportPattern (TDrumPattern &out) const;
	void ImportPattern (const TDrumPattern &in);
	void LoadSliceAndSync (const TDrumPattern &in, unsigned nStepOff, unsigned nStepLen,
			       unsigned nBPM, boolean bPlay);

	void SetPlaying (boolean bPlay);
	boolean IsPlaying (void) const { return m_bPlaying; }

	void SetLength (unsigned nSteps);	// 1..64
	unsigned GetLength (void) const { return m_Pat.ucLength; }

	void SetDivision (unsigned nDiv);	// 0..4
	unsigned GetDivision (void) const { return m_Pat.ucDivision; }
	void ResetPhase (boolean bFireNow = FALSE)
	{
		for (unsigned i = 0; i < DR_NI; i++) { m_nRatchetLeft[i] = 0; m_nRatchetAccUs[i] = 0; }
		if (bFireNow)
		{
			unsigned bpm = m_Pat.ucBPM ? (unsigned) m_Pat.ucBPM : 120u;
			unsigned div = (m_bRollMode ? m_nRollDiv : m_Pat.ucDivision) % 5u;
			unsigned nStepUs = EssenceStepUs (bpm, div);
			unsigned len = m_Pat.ucLength ? (unsigned) m_Pat.ucLength : 16u;
			m_nStep = len - 1u;
			m_nAccumUs = nStepUs;
		}
		else
		{
			m_nAccumUs = 0;
			m_nStep = 0;
		}
	}

	boolean IsRollMode (void) const { return m_bRollMode; }
	unsigned ResolveRollStep (unsigned nRelPos) const;
	void EngageRollInPhase (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedInBeatUs);
	void StartRollStage (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedAfterUs);
	void DisengageRollToSlip (unsigned nRowTotalUs, boolean bFireBoundaryStep = FALSE);
	void SyncPlayInPhase (boolean bPlay, unsigned nRowTotalUs);
	void SetFillAuto (boolean bOn) { m_bFillAuto = bOn; }
	boolean IsFillAuto (void) const { return m_bFillAuto; }

	void SetBPM (unsigned nBPM);
	unsigned GetBPM (void) const { return m_Pat.ucBPM; }

	// Non-destructive live performance controls
	void SetMuteBD (boolean bMute) { m_bMuteBD = bMute; }
	boolean IsMuteBD (void) const { return m_bMuteBD; }
	void SetLiveDecay (int nDecay)
	{
		if (nDecay < -64) nDecay = -64;
		if (nDecay > 63)  nDecay = 63;
		m_cLiveDecay = (s8) nDecay;
	}
	int GetLiveDecay (void) const { return (int) m_cLiveDecay; }

	unsigned GetCurrentStep (void) const { return m_nStep; }

	boolean GetStep (unsigned nIns, unsigned nStep) const;
	void ToggleStep (unsigned nIns, unsigned nStep);
	u8 GetStepAccent (unsigned nIns, unsigned nStep) const;
	void SetStepAccent (unsigned nIns, unsigned nStep, u8 ucAcc);
	u8 GetStepProb (unsigned nIns, unsigned nStep) const;
	void SetStepProb (unsigned nIns, unsigned nStep, u8 ucProb);
	u8 GetStepRatchet (unsigned nIns, unsigned nStep) const;
	void SetStepRatchet (unsigned nIns, unsigned nStep, u8 ucRatch);
	u8 GetStepRatchVel (unsigned nIns, unsigned nStep) const;
	void SetStepRatchVel (unsigned nIns, unsigned nStep, u8 ucVelCurve);
	u8 GetStepRatchSpread (unsigned nIns, unsigned nStep) const;
	void SetStepRatchSpread (unsigned nIns, unsigned nStep, u8 ucSpread);

	// Thread-safe one-shot trigger (for audition / preview / MIDI)
	typedef void (*TDrumMIDIOutFn) (void *pArg, unsigned nIns, u8 ucAccent);
	void SetMIDIOutCallback (TDrumMIDIOutFn pFn, void *pArg) { m_pMIDIOutFn = pFn; m_pMIDIOutArg = pArg; }
	void Trigger (unsigned nIns, u8 ucAccent = 2);

	// Called periodically from main loop (microseconds since last call)
	void Update (unsigned nDeltaUs);

	// Called from audio thread (48 kHz float stereo additive mix)
	void RenderBlock (float *pOutL, float *pOutR, unsigned nFrames);

	static const char *GetInstName (unsigned nIns);
	static void InitPresets (TDrumPattern *pLib);
	static void InitDefaultUserPresets (TDrumPattern *pLib);

private:
	void FireDrumStep (unsigned stIdx, unsigned nStepUs);
	void HitVoice (unsigned nIns, u8 ucAccent);
	float NextNoise (void);
	float NextMetal (void);

private:
	TDrumKit        m_Kit;
	TDrumPattern    m_Pat;
	TDrumVoiceState m_Voices[10]; // CH & OH share voice 7 (choke)

	boolean         m_bPlaying;
	unsigned        m_nStep;
	unsigned        m_nAccumUs;
	unsigned        m_nRatchetLeft[DR_NI];
	unsigned        m_nRatchetIdx[DR_NI];
	unsigned        m_nRatchetGapUs[DR_NI][3];
	u8              m_ucRatchetAcc[DR_NI][3];
	unsigned        m_nRatchetAccUs[DR_NI];
	volatile u32    m_nPendingTrig;
	u8              m_PendingAcc[DR_NI];

	u32             m_nNoise;
	u32             m_MetalPh[6];
	float           m_fCompEnv;

	boolean         m_bRollMode;
	unsigned        m_nRollAnchor;
	boolean         m_bFillAuto;
	unsigned        m_nRollWinLen;
	unsigned        m_nRollDiv;
	unsigned        m_nRollPos;

	boolean         m_bMuteBD;
	s8              m_cLiveDecay;
	TDrumMIDIOutFn  m_pMIDIOutFn;
	void           *m_pMIDIOutArg;
};

#endif

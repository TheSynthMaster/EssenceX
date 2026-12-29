//
// drums.cpp - EssenceX 808/909 Drum Engine & 11-Track Sequencer (ported from InfeKt-FM1)
//
#include "drums.h"
#include <circle/util.h>

static inline float FastFabs (float x) { return (x < 0.0f) ? -x : x; }

// Compact Bhaskara-refined sine approximation (valid for x in [0, 2*pi])
static inline float FastSin (float x)
{
	const float pi = 3.14159265f;
	float s = 1.0f;
	if (x > pi) { x -= pi; s = -1.0f; }
	float y = (16.0f * x * (pi - x)) / (5.0f * pi * pi - 4.0f * x * (pi - x));
	return s * y;
}

// Fast expf(x) via exp2 approximation (valid for decay arguments x <= 0)
static inline float FastExp (float x)
{
	if (x < -20.0f) return 0.0f;
	// 2^(x * log2(e)) using 2nd-order Padé / polynomial on fractional part
	float t = x * 1.44269504f;
	int i = (int) (t >= 0.0f ? t : (t - 0.999999f));
	float f = t - (float) i; // [0..1)
	float p = 1.0f + f * (0.693147f + f * (0.240227f + f * 0.066626f));
	union { float f; u32 u; } v;
	int expBits = i + 127;
	if (expBits < 1) return 0.0f;
	if (expBits > 254) expBits = 254;
	v.u = (u32) (expBits << 23);
	return v.f * p;
}

static const float s_SampleRate = 48000.0f;
static const float s_TwoPi = 6.28318530718f;

static const char *const s_InstNames[DR_NI] = {
	"BD", "SD", "LT", "MT", "HT", "RS", "CP", "CH", "OH", "CY", "CB"
};

// Semitone LUT: 2^((i - 12) / 12)
static const float s_Semi[25] = {
	0.500000f, 0.529732f, 0.561231f, 0.594604f, 0.629961f,
	0.667420f, 0.707107f, 0.749154f, 0.793701f, 0.840896f,
	0.890899f, 0.943874f, 1.000000f, 1.059463f, 1.122462f,
	1.189207f, 1.259921f, 1.334840f, 1.414214f, 1.498307f,
	1.587401f, 1.681793f, 1.781797f, 1.887749f, 2.000000f
};

// Metal square oscillator frequencies from InfeKt-FM1 app.c
static const float s_MetalHz[6] = {
	205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f
};

struct TDrumSpec
{
	float f0;
	float f1;
	float sw;
	float tb;
	float ta;
	float g;
};

static const TDrumSpec s_808[DR_NI] = {
	{   48.0f,    0.0f, 5.00f, 0.028f, 0.500f, 0.90f }, // BD
	{  180.0f, 1900.0f, 0.00f, 0.200f, 0.100f, 0.85f }, // SD
	{   88.0f,    0.0f, 0.70f, 0.100f, 0.450f, 0.75f }, // LT
	{  128.0f,    0.0f, 0.60f, 0.090f, 0.380f, 0.72f }, // MT
	{  180.0f,    0.0f, 0.55f, 0.080f, 0.320f, 0.68f }, // HT
	{ 1650.0f,  460.0f, 0.00f, 0.004f, 0.045f, 0.68f }, // RS
	{ 1150.0f,    0.0f, 0.00f, 0.300f, 0.012f, 0.82f }, // CP
	{ 7200.0f,    0.0f, 0.00f, 0.000f, 0.055f, 0.56f }, // CH
	{ 7200.0f,    0.0f, 0.00f, 0.000f, 0.420f, 0.50f }, // OH
	{ 3600.0f,    0.0f, 0.00f, 0.000f, 1.300f, 0.42f }, // CY
	{  540.0f,  800.0f, 0.00f, 0.035f, 0.300f, 0.52f }  // CB
};

static const TDrumSpec s_909[5] = {
	{   50.0f,    0.0f, 4.50f, 0.140f, 0.400f, 0.92f }, // BD 909
	{  195.0f, 2400.0f, 0.00f, 0.170f, 0.075f, 0.90f }, // SD 909
	{  100.0f,    0.0f, 0.90f, 0.060f, 0.380f, 0.78f }, // LT 909
	{  144.0f,    0.0f, 0.80f, 0.055f, 0.320f, 0.74f }, // MT 909
	{  202.0f,    0.0f, 0.75f, 0.050f, 0.270f, 0.70f }  // HT 909
};

static const u8 s_VoiceMap[DR_NI] = { 0, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9 };
static const float s_AccGain[3] = { 0.62f, 0.82f, 1.00f };

static inline float CalcDecay (float t)
{
	if (t < 0.004f) t = 0.004f;
	return FastExp (-6.907755f / (t * s_SampleRate));
}

static inline float FastTanh (float x)
{
	if (x > 3.0f) return 1.0f;
	if (x < -3.0f) return -1.0f;
	float x2 = x * x;
	return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

CDrumEngine::CDrumEngine (void)
:	m_bPlaying (FALSE),
	m_nStep (0),
	m_nAccumUs (0),
	m_nPendingTrig (0),
	m_nNoise (0x5A3C9E17u),
	m_fCompEnv (0.0f),
	m_bRollMode (FALSE),
	m_nRollAnchor (0),
	m_bFillAuto (FALSE),
	m_nRollWinLen (4),
	m_nRollDiv (2),
	m_nRollPos (0),
	m_bMuteBD (FALSE),
	m_cLiveDecay (0),
	m_pMIDIOutFn (0),
	m_pMIDIOutArg (0)
{
	memset (m_Voices, 0, sizeof (m_Voices));
	memset (m_PendingAcc, 2, sizeof (m_PendingAcc));
	memset (m_MetalPh, 0, sizeof (m_MetalPh));
	memset (m_nRatchetLeft, 0, sizeof (m_nRatchetLeft));
	memset (m_nRatchetIdx, 0, sizeof (m_nRatchetIdx));
	memset (m_nRatchetGapUs, 0, sizeof (m_nRatchetGapUs));
	memset (m_ucRatchetAcc, 1, sizeof (m_ucRatchetAcc));
	memset (m_nRatchetAccUs, 0, sizeof (m_nRatchetAccUs));
	ResetKit ();
	ClearPattern ();
	// Default playable 4-on-the-floor groove
	m_Pat.ucUsed = 1;
	strncpy (m_Pat.Name, "FOUR ON FLOOR", 19);
	m_Pat.OnMask[DR_BD] = 0x1111u;
	m_Pat.OnMask[DR_SD] = 0x1010u;
	m_Pat.OnMask[DR_CH] = 0x5555u;
	m_Pat.OnMask[DR_OH] = 0x0404u;
}

const char *CDrumEngine::GetInstName (unsigned nIns)
{
	return (nIns < DR_NI) ? s_InstNames[nIns] : "--";
}

void CDrumEngine::ResetKit (void)
{
	for (unsigned i = 0; i < DR_NI; i++)
	{
		m_Kit.Ins[i].ucLev   = 100;
		m_Kit.Ins[i].ucTune  = 12;
		m_Kit.Ins[i].ucDecay = 12;
		m_Kit.Ins[i].ucAtt   = (i == DR_BD) ? 4 : 0;
		m_Kit.Ins[i].ucTone  = 12;
		m_Kit.Ins[i].ucModel = 0;
		m_Kit.Ins[i].ucSend  = 0;
		m_Kit.Ins[i].cPan    = 0;
	}
	m_Kit.Ins[DR_CH].cPan = -12;
	m_Kit.Ins[DR_OH].cPan = 14;
	m_Kit.Ins[DR_LT].cPan = -18;
	m_Kit.Ins[DR_HT].cPan = 18;
	m_Kit.Ins[DR_CY].cPan = 22;
	m_Kit.ucBusLevel = 80;
	m_Kit.ucBusDrive = 15;
	m_Kit.ucBusComp  = 1;
	m_Kit.ucBusOut   = 0;
}

void CDrumEngine::ClearPattern (void)
{
	m_bRollMode = FALSE;
	memset (&m_Pat, 0, sizeof (m_Pat));
	m_Pat.ucUsed     = 1;
	m_Pat.ucLength   = 16;
	m_Pat.ucDivision = 2;
	m_Pat.ucBPM      = 126;
	for (unsigned i = 0; i < DR_NI; i++)
	{
		for (unsigned s = 0; s < DR_MAX_STEPS; s++)
		{
			m_Pat.Accent[i][s]  = 1;
			m_Pat.Prob[i][s]    = 100;
			m_Pat.Ratchet[i][s] = 1;
		}
	}
}

void CDrumEngine::ExportPattern (TDrumPattern &out) const
{
	out = m_Pat;
	out.ucUsed = 1;
}

void CDrumEngine::ImportPattern (const TDrumPattern &in)
{
	m_bRollMode = FALSE;
	m_Pat = in;
	if (m_Pat.ucLength < 1) m_Pat.ucLength = 16;
	if (m_Pat.ucLength > DR_MAX_STEPS) m_Pat.ucLength = DR_MAX_STEPS;
	if (m_Pat.ucBPM < 40) m_Pat.ucBPM = 120;
	if (m_Pat.ucBPM > 240) m_Pat.ucBPM = 240;
	m_Pat.ucDivision %= 5u;
	if (m_nStep >= m_Pat.ucLength) m_nStep = 0;
}

void CDrumEngine::LoadSliceAndSync (const TDrumPattern &in, unsigned nStepOff, unsigned nStepLen,
				    unsigned nBPM, boolean bPlay)
{
	m_bRollMode = FALSE;
	m_Pat = in;
	unsigned srcLen = (in.ucLength >= 1u && in.ucLength <= DR_MAX_STEPS) ? (unsigned) in.ucLength : 16u;
	if (nStepLen == 16u && srcLen > 16u)
	{
		unsigned off = (nStepOff < srcLen) ? nStepOff : (nStepOff % srcLen);
		for (unsigned i = 0; i < DR_NI; i++)
		{
			u64 mask16 = 0ull;
			for (unsigned s = 0; s < 16u; s++)
			{
				unsigned srcIdx = (off + s) % srcLen;
				if ((in.OnMask[i] >> srcIdx) & 1ull) mask16 |= (1ull << s);
				m_Pat.Accent[i][s]      = in.Accent[i][srcIdx];
				m_Pat.Prob[i][s]        = in.Prob[i][srcIdx];
				m_Pat.Ratchet[i][s]     = in.Ratchet[i][srcIdx];
				m_Pat.RatchVel[i][s]    = in.RatchVel[i][srcIdx];
				m_Pat.RatchSpread[i][s] = in.RatchSpread[i][srcIdx];
			}
			m_Pat.OnMask[i] = mask16;
		}
		m_Pat.ucLength = 16u;
	}
	else
	{
		m_Pat.ucLength = (u8) srcLen;
	}
	SetBPM (nBPM);
	m_Pat.ucDivision %= 5u;
	m_bPlaying = bPlay;
	ResetPhase (bPlay);
}

void CDrumEngine::SetPlaying (boolean bPlay)
{
	if (bPlay == m_bPlaying) return;
	m_bPlaying = bPlay;
	if (bPlay)
	{
		m_nStep = 0;
		m_nAccumUs = 0;
		for (unsigned i = 0; i < DR_NI; i++)
		{
			if ((m_Pat.OnMask[i] >> m_nStep) & 1ull)
			{
				Trigger (i, m_Pat.Accent[i][m_nStep]);
			}
		}
	}
	else
	{
		m_bRollMode = FALSE;
		for (unsigned i = 0; i < DR_NI; i++) { m_nRatchetLeft[i] = 0; m_nRatchetAccUs[i] = 0; }
	}
}

void CDrumEngine::SetLength (unsigned nSteps)
{
	if (nSteps < 1) nSteps = 1;
	if (nSteps > DR_MAX_STEPS) nSteps = DR_MAX_STEPS;
	m_Pat.ucLength = (u8) nSteps;
	if (m_nStep >= m_Pat.ucLength) m_nStep = 0;
}

void CDrumEngine::SetDivision (unsigned nDiv)
{
	m_Pat.ucDivision = (u8) (nDiv % 5u);
}

void CDrumEngine::SetBPM (unsigned nBPM)
{
	if (nBPM < 40) nBPM = 40;
	if (nBPM > 240) nBPM = 240;
	m_Pat.ucBPM = (u8) nBPM;
}

boolean CDrumEngine::GetStep (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return FALSE;
	return ((m_Pat.OnMask[nIns] >> nStep) & 1ull) != 0ull;
}

void CDrumEngine::ToggleStep (unsigned nIns, unsigned nStep)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	m_Pat.OnMask[nIns] ^= (1ull << nStep);
}

u8 CDrumEngine::GetStepAccent (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return 1;
	return m_Pat.Accent[nIns][nStep] % 3u;
}

void CDrumEngine::SetStepAccent (unsigned nIns, unsigned nStep, u8 ucAcc)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	m_Pat.Accent[nIns][nStep] = (u8) (ucAcc % 3u);
}

u8 CDrumEngine::GetStepProb (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return 100;
	u8 p = m_Pat.Prob[nIns][nStep];
	return (p == 0 || p > 100) ? 100 : p;
}

void CDrumEngine::SetStepProb (unsigned nIns, unsigned nStep, u8 ucProb)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	if (ucProb < 10) ucProb = 10;
	if (ucProb > 100) ucProb = 100;
	m_Pat.Prob[nIns][nStep] = ucProb;
}

u8 CDrumEngine::GetStepRatchet (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return 1;
	u8 r = m_Pat.Ratchet[nIns][nStep];
	return (r >= 1 && r <= 4) ? r : 1;
}

void CDrumEngine::SetStepRatchet (unsigned nIns, unsigned nStep, u8 ucRatch)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	if (ucRatch < 1) ucRatch = 1;
	if (ucRatch > 4) ucRatch = 4;
	m_Pat.Ratchet[nIns][nStep] = ucRatch;
}

u8 CDrumEngine::GetStepRatchVel (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return 0;
	return m_Pat.RatchVel[nIns][nStep] % 3u;
}

void CDrumEngine::SetStepRatchVel (unsigned nIns, unsigned nStep, u8 ucVelCurve)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	m_Pat.RatchVel[nIns][nStep] = (u8) (ucVelCurve % 3u);
}

u8 CDrumEngine::GetStepRatchSpread (unsigned nIns, unsigned nStep) const
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return 0;
	return m_Pat.RatchSpread[nIns][nStep] % 3u;
}

void CDrumEngine::SetStepRatchSpread (unsigned nIns, unsigned nStep, u8 ucSpread)
{
	if (nIns >= DR_NI || nStep >= DR_MAX_STEPS) return;
	m_Pat.RatchSpread[nIns][nStep] = (u8) (ucSpread % 3u);
}

void CDrumEngine::Trigger (unsigned nIns, u8 ucAccent)
{
	if (nIns >= DR_NI) return;
	m_PendingAcc[nIns] = (u8) (ucAccent % 3u);
	__atomic_fetch_or (&m_nPendingTrig, (1u << nIns), __ATOMIC_RELEASE);
	if (m_pMIDIOutFn) m_pMIDIOutFn (m_pMIDIOutArg, nIns, (u8) (ucAccent % 3u));
}

unsigned CDrumEngine::ResolveRollStep (unsigned nRelPos) const
{
	unsigned len = m_Pat.ucLength ? (unsigned) m_Pat.ucLength : 16u;
	if (len > DR_MAX_STEPS) len = DR_MAX_STEPS;
	unsigned base = m_nRollAnchor % len;
	unsigned win = m_nRollWinLen ? m_nRollWinLen : 1u;
	if (win > len) win = len;

	u64 anyMask = 0ull;
	for (unsigned i = 0; i < DR_NI; i++) anyMask |= m_Pat.OnMask[i];

	for (unsigned k = 0; k < win; k++)
	{
		if ((anyMask >> ((base + k) % len)) & 1ull)
			return (base + (nRelPos % win)) % len;
	}
	if (win == 2u && len >= 4u)
	{
		for (unsigned k = 2u; k < 4u; k++)
		{
			if ((anyMask >> ((base + k) % len)) & 1ull)
				return (base + 2u + (nRelPos & 1u)) % len;
		}
	}
	if (win == 1u)
	{
		for (unsigned k = 1u; k < 4u && k < len; k++)
		{
			if ((anyMask >> ((base + k) % len)) & 1ull)
				return (base + k) % len;
		}
	}
	return (base + (nRelPos % win)) % len;
}

void CDrumEngine::EngageRollInPhase (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedInBeatUs)
{
	m_bRollMode = TRUE;
	m_nRollAnchor = nAnchorStep;
	m_nRollWinLen = nWinLen ? nWinLen : 1u;
	m_nRollDiv = nDiv % 5u;
	for (unsigned i = 0; i < DR_NI; i++) { m_nRatchetLeft[i] = 0; m_nRatchetAccUs[i] = 0; }

	unsigned bpm = m_Pat.ucBPM ? (unsigned) m_Pat.ucBPM : 120u;
	unsigned nStepUs = EssenceStepUs (bpm, m_nRollDiv);
	m_nRollPos = (nElapsedInBeatUs / nStepUs) % m_nRollWinLen;
	m_nStep = ResolveRollStep (m_nRollPos);
	m_nAccumUs = nElapsedInBeatUs % nStepUs;
}

void CDrumEngine::StartRollStage (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedAfterUs)
{
	for (unsigned i = 0; i < DR_NI; i++) { m_nRatchetLeft[i] = 0; m_nRatchetAccUs[i] = 0; }
	m_bRollMode = TRUE;
	m_nRollAnchor = nAnchorStep;
	m_nRollWinLen = nWinLen ? nWinLen : 1u;
	m_nRollDiv = nDiv % 5u;
	m_nRollPos = 0u;
	m_nStep = ResolveRollStep (0u);
	m_nAccumUs = 0u;

	if (m_bPlaying)
	{
		unsigned bpm = m_Pat.ucBPM ? (unsigned) m_Pat.ucBPM : 120u;
		unsigned nStepUs = EssenceStepUs (bpm, m_nRollDiv);
		FireDrumStep (m_nStep & (DR_MAX_STEPS - 1u), nStepUs);
		if (nElapsedAfterUs > 0u)
			Update (nElapsedAfterUs);
	}
}

void CDrumEngine::DisengageRollToSlip (unsigned nRowTotalUs, boolean bFireBoundaryStep)
{
	m_bRollMode = FALSE;
	for (unsigned i = 0; i < DR_NI; i++) { m_nRatchetLeft[i] = 0; m_nRatchetAccUs[i] = 0; }

	unsigned bpm = m_Pat.ucBPM ? (unsigned) m_Pat.ucBPM : 120u;
	unsigned div = m_Pat.ucDivision % 5u;
	unsigned nStepUs = EssenceStepUs (bpm, div);
	unsigned len = m_Pat.ucLength ? (unsigned) m_Pat.ucLength : 16u;
	if (len > DR_MAX_STEPS) len = DR_MAX_STEPS;
	m_nStep = (nRowTotalUs / nStepUs) % len;
	unsigned stepRem = nRowTotalUs % nStepUs;
	m_nAccumUs = stepRem;
	if (bFireBoundaryStep && m_bPlaying && stepRem < (nStepUs >> 3))
	{
		FireDrumStep (m_nStep & (DR_MAX_STEPS - 1u), nStepUs);
	}
}

void CDrumEngine::SyncPlayInPhase (boolean bPlay, unsigned nRowTotalUs)
{
	if (bPlay == m_bPlaying) return;
	if (bPlay)
	{
		m_bPlaying = TRUE;
		DisengageRollToSlip (nRowTotalUs);
	}
	else
	{
		SetPlaying (FALSE);
	}
}

void CDrumEngine::FireDrumStep (unsigned stIdx, unsigned nStepUs)
{
	stIdx &= (DR_MAX_STEPS - 1u);
	boolean bFA = m_bFillAuto && !m_bRollMode;
	unsigned fp = stIdx & 15u;
	for (unsigned i = 0; i < DR_NI; i++)
	{
		m_nRatchetLeft[i] = 0;
		boolean bOn = ((m_Pat.OnMask[i] >> stIdx) & 1ull) != 0ull;
		boolean bForced = FALSE;
		unsigned fr = 1u;
		u8 facc = 1;
		if (bFA)
		{
			// AUTO FILL: kick drops out in the last beat, snare roll builds, toms walk down
			if (fp >= 12u && i == DR_BD) bOn = FALSE;
			if (i == DR_SD && fp >= 12u)
			{
				bOn = TRUE; bForced = TRUE;
				fr = (fp < 14u) ? 2u : ((fp == 14u) ? 3u : 4u);
				facc = (fp == 15u) ? 2 : 1;
			}
			else if ((i == DR_LT && fp == 10u) || (i == DR_MT && fp == 11u))
			{
				bOn = TRUE; bForced = TRUE; fr = 1u; facc = 2;
			}
		}
		if (i == DR_BD && m_bMuteBD) bOn = FALSE;
		if (bOn)
		{
			if (!m_bRollMode && !bForced)
			{
				unsigned prob = GetStepProb (i, stIdx);
				if (prob < 100u)
				{
					m_nNoise = m_nNoise * 1664525u + 1013904223u;
					if (((m_nNoise >> 16) % 100u) >= prob) continue;
				}
			}
			unsigned r = bForced ? fr : ((m_bRollMode && m_nRollWinLen <= 2u) ? 1u : GetStepRatchet (i, stIdx));
			u8 baseAcc = bForced ? facc : (u8) (m_Pat.Accent[i][stIdx] % 3u);
			u8 rVel = bForced ? (u8) (fr > 1u ? 2u : 0u) : GetStepRatchVel (i, stIdx);
			u8 rSpr = bForced ? 0u : GetStepRatchSpread (i, stIdx);
			u8 firstAcc = (r > 1u && rVel == 2u) ? 0u : baseAcc;
			Trigger (i, firstAcc);
			if (r > 1u)
			{
				unsigned baseGap = nStepUs / r;
				unsigned nRep = r - 1u;
				for (unsigned k = 0; k < nRep; k++)
				{
					u8 ra = baseAcc;
					if (rVel == 1u) // fade-out
						ra = (k + 1u >= nRep) ? 0u : (baseAcc > 0 ? (u8) (baseAcc - 1u) : 0u);
					else if (rVel == 2u) // fade-in
						ra = (k + 1u >= nRep) ? baseAcc : (baseAcc > 1 ? 1u : 0u);
					m_ucRatchetAcc[i][k] = ra;

					unsigned g = baseGap;
					if (rSpr == 1u)      g = (baseGap * (135u - k * 32u)) / 100u;
					else if (rSpr == 2u) g = (baseGap * (68u + k * 32u)) / 100u;
					if (g < 4000u) g = 4000u;
					m_nRatchetGapUs[i][k] = g;
				}
				m_nRatchetIdx[i]   = 0;
				m_nRatchetLeft[i]  = nRep;
				m_nRatchetAccUs[i] = 0;
			}
		}
	}
}

void CDrumEngine::Update (unsigned nDeltaUs)
{
	if (!m_bPlaying) return;

	unsigned bpm = m_Pat.ucBPM ? (unsigned) m_Pat.ucBPM : 120u;
	unsigned div = (m_bRollMode ? m_nRollDiv : m_Pat.ucDivision) % 5u;
	unsigned nStepUs = EssenceStepUs (bpm, div);

	// Process pending ratchets inside current step (velocity curve + spread)
	for (unsigned i = 0; i < DR_NI; i++)
	{
		if (m_nRatchetLeft[i] > 0)
		{
			m_nRatchetAccUs[i] += nDeltaUs;
			unsigned rIdx = m_nRatchetIdx[i];
			if (rIdx < 3u && m_nRatchetAccUs[i] >= m_nRatchetGapUs[i][rIdx])
			{
				m_nRatchetAccUs[i] -= m_nRatchetGapUs[i][rIdx];
				Trigger (i, m_ucRatchetAcc[i][rIdx]);
				m_nRatchetIdx[i]++;
				m_nRatchetLeft[i]--;
			}
		}
	}

	m_nAccumUs += nDeltaUs;
	while (m_nAccumUs >= nStepUs)
	{
		m_nAccumUs -= nStepUs;
		if (m_bRollMode)
		{
			unsigned win = m_nRollWinLen ? m_nRollWinLen : 1u;
			m_nRollPos = (m_nRollPos + 1u) % win;
			m_nStep = ResolveRollStep (m_nRollPos);
		}
		else
		{
			unsigned len = m_Pat.ucLength ? (unsigned) m_Pat.ucLength : 16u;
			if (len > DR_MAX_STEPS) len = DR_MAX_STEPS;
			m_nStep = (m_nStep + 1u) % len;
		}
		FireDrumStep (m_nStep & (DR_MAX_STEPS - 1u), nStepUs);
	}
}

float CDrumEngine::NextNoise (void)
{
	m_nNoise = m_nNoise * 1664525u + 1013904223u;
	return ((float) (s32) m_nNoise) * (1.0f / 2147483648.0f);
}

float CDrumEngine::NextMetal (void)
{
	float sum = 0.0f;
	for (unsigned k = 0; k < 6; k++)
	{
		u32 inc = (u32) (s_MetalHz[k] * (4294967296.0f / s_SampleRate));
		m_MetalPh[k] += inc;
		sum += (m_MetalPh[k] & 0x80000000u) ? 1.0f : -1.0f;
	}
	return sum * (1.0f / 6.0f);
}

void CDrumEngine::HitVoice (unsigned nIns, u8 ucAccent)
{
	if (nIns >= DR_NI) return;
	const TDrumKitParam &kp = m_Kit.Ins[nIns];
	boolean b909 = (nIns < 5 && kp.ucModel != 0);
	const TDrumSpec &sp = b909 ? s_909[nIns] : s_808[nIns];

	unsigned vi = s_VoiceMap[nIns];
	TDrumVoiceState &v = m_Voices[vi];

	float fTune  = s_Semi[kp.ucTune <= 24 ? kp.ucTune : 12];
	float fDecMul = s_Semi[kp.ucDecay <= 24 ? kp.ucDecay : 12];
	fDecMul *= fDecMul; // 0.25x .. 4.0x
	if (m_cLiveDecay != 0)
	{
		float lm = (m_cLiveDecay < 0)
			? (1.0f + ((float) m_cLiveDecay / 64.0f) * 0.68f)
			: (1.0f + ((float) m_cLiveDecay / 63.0f) * 1.25f);
		fDecMul *= lm;
	}
	float fTone  = s_Semi[kp.ucTone <= 24 ? kp.ucTone : 12];
	float fLev   = ((float) kp.ucLev / 100.0f);
	fLev *= fLev;
	float fGain  = sp.g * fLev * s_AccGain[ucAccent % 3u];
	float fPan   = (float) kp.cPan * 0.02f; // -1..+1
	if (fPan < -1.0f) fPan = -1.0f;
	if (fPan >  1.0f) fPan =  1.0f;

	v.bActive = TRUE;
	v.ucIns   = (u8) nIns;
	v.ucModel = b909 ? 1 : 0;
	v.fPhase  = 0.0f;
	v.fPhase2 = 0.0f;
	v.fEnvA   = 1.0f;
	v.fEnvB   = 1.0f;
	v.fDecA   = CalcDecay (sp.ta * fDecMul);
	v.fDecB   = CalcDecay (sp.tb * fDecMul);
	v.fFreq   = sp.f0 * fTune;
	v.fSweep  = sp.sw;
	v.fGain   = fGain;
	v.fPanL   = (fPan <= 0.0f) ? 1.0f : (1.0f - fPan);
	v.fPanR   = (fPan >= 0.0f) ? 1.0f : (1.0f + fPan);
	v.fClick  = (float) kp.ucAtt * 0.04f;
	v.fTone   = fTone;
	v.fLp1    = 0.0f;
	v.fHp1    = 0.0f;
	v.nSample = 0;
}

void CDrumEngine::RenderBlock (float *pOutL, float *pOutR, unsigned nFrames)
{
	u32 trig = __atomic_exchange_n (&m_nPendingTrig, 0u, __ATOMIC_ACQ_REL);
	if (trig)
	{
		for (unsigned i = 0; i < DR_NI; i++)
		{
			if (trig & (1u << i)) HitVoice (i, m_PendingAcc[i]);
		}
	}

	float busGain = ((float) m_Kit.ucBusLevel / 100.0f);
	float drive   = 1.0f + ((float) m_Kit.ucBusDrive * 0.03f);
	boolean bUseComp = (m_Kit.ucBusComp > 0);
	float compThr  = (m_Kit.ucBusComp == 1) ? 0.55f : (m_Kit.ucBusComp == 2 ? 0.38f : 0.25f);
	float compRatio = (m_Kit.ucBusComp == 1) ? 0.35f : (m_Kit.ucBusComp == 2 ? 0.55f : 0.72f);

	for (unsigned k = 0; k < nFrames; k++)
	{
		float sumL = 0.0f;
		float sumR = 0.0f;
		boolean bNeedMetal = FALSE;
		for (unsigned vi = 7; vi <= 9; vi++)
		{
			if (m_Voices[vi].bActive) { bNeedMetal = TRUE; break; }
		}
		float metal = bNeedMetal ? NextMetal () : 0.0f;
		float nz = NextNoise ();

		for (unsigned vi = 0; vi < 10; vi++)
		{
			TDrumVoiceState &v = m_Voices[vi];
			if (!v.bActive) continue;

			float s = 0.0f;
			unsigned ins = v.ucIns;

			if (ins == DR_BD || ins == DR_LT || ins == DR_MT || ins == DR_HT)
			{
				float instFreq = v.fFreq * (1.0f + v.fSweep * v.fEnvB);
				v.fPhase += instFreq * (s_TwoPi / s_SampleRate);
				if (v.fPhase >= s_TwoPi) v.fPhase -= s_TwoPi;
				float body = FastSin (v.fPhase);
				if (v.ucModel)
				{
					// 909 punch: soft-clipped triangle/sine + transient click
					body = FastTanh (body * 1.45f);
				}
				float clk = (v.nSample < 120) ? (nz * v.fClick * (1.0f - (float) v.nSample / 120.0f)) : 0.0f;
				s = (body * v.fEnvA + clk) * v.fGain;
			}
			else if (ins == DR_SD)
			{
				v.fPhase += v.fFreq * (s_TwoPi / s_SampleRate);
				if (v.fPhase >= s_TwoPi) v.fPhase -= s_TwoPi;
				float tone = FastSin (v.fPhase) * v.fEnvA;
				if (v.ucModel)
				{
					v.fPhase2 += (v.fFreq * 1.68f) * (s_TwoPi / s_SampleRate);
					if (v.fPhase2 >= s_TwoPi) v.fPhase2 -= s_TwoPi;
					tone = 0.65f * tone + 0.35f * FastSin (v.fPhase2) * v.fEnvA;
				}
				// High-pass noise
				float cut = 0.12f * v.fTone;
				if (cut > 0.7f) cut = 0.7f;
				v.fLp1 += cut * (nz - v.fLp1);
				float hp = (nz - v.fLp1) * v.fEnvB;
				s = (0.55f * tone + 0.75f * hp) * v.fGain;
			}
			else if (ins == DR_RS)
			{
				v.fPhase += 1650.0f * (s_TwoPi / s_SampleRate);
				v.fPhase2 += 460.0f * (s_TwoPi / s_SampleRate);
				if (v.fPhase >= s_TwoPi) v.fPhase -= s_TwoPi;
				if (v.fPhase2 >= s_TwoPi) v.fPhase2 -= s_TwoPi;
				float click = (v.nSample < 80) ? (nz * 0.5f) : 0.0f;
				s = ((FastSin (v.fPhase) * 0.6f + FastSin (v.fPhase2) * 0.5f) * v.fEnvA + click * v.fEnvB) * v.fGain;
			}
			else if (ins == DR_CP)
			{
				// 3 clap bursts spaced 9.5 ms (456 samples) + filtered noise tail
				float burst = 0.0f;
				if (v.nSample < 456 * 3)
				{
					unsigned pos = v.nSample % 456;
					burst = FastExp (-(float) pos * 0.008f);
				}
				float cut = 0.25f * v.fTone;
				if (cut > 0.75f) cut = 0.75f;
				v.fLp1 += cut * (nz - v.fLp1);
				v.fHp1 += 0.05f * (v.fLp1 - v.fHp1);
				float bp = v.fLp1 - v.fHp1;
				s = bp * (burst * 0.9f + v.fEnvB * 0.75f) * v.fGain;
			}
			else if (ins == DR_CH || ins == DR_OH || ins == DR_CY)
			{
				float raw = 0.68f * metal + 0.32f * nz;
				float cut = 0.32f * v.fTone;
				if (cut > 0.85f) cut = 0.85f;
				v.fLp1 += cut * (raw - v.fLp1);
				s = (raw - v.fLp1) * v.fEnvA * v.fGain;
			}
			else if (ins == DR_CB)
			{
				v.fPhase += (540.0f * v.fTone) * (s_TwoPi / s_SampleRate);
				v.fPhase2 += (800.0f * v.fTone) * (s_TwoPi / s_SampleRate);
				if (v.fPhase >= s_TwoPi) v.fPhase -= s_TwoPi;
				if (v.fPhase2 >= s_TwoPi) v.fPhase2 -= s_TwoPi;
				float sq1 = (v.fPhase < 3.14159f) ? 0.5f : -0.5f;
				float sq2 = (v.fPhase2 < 3.14159f) ? 0.5f : -0.5f;
				float raw = (sq1 + sq2) * 0.5f;
				v.fLp1 += 0.18f * (raw - v.fLp1);
				s = v.fLp1 * (v.fEnvA + v.fEnvB * 0.35f) * v.fGain;
			}

			sumL += s * v.fPanL;
			sumR += s * v.fPanR;

			v.fEnvA *= v.fDecA;
			v.fEnvB *= v.fDecB;
			v.nSample++;
			if (v.fEnvA < 0.0005f && v.fEnvB < 0.0005f)
			{
				v.bActive = FALSE;
			}
		}

		// Bus Compressor + Drive + Master Level
		float p = FastFabs (sumL) > FastFabs (sumR) ? FastFabs (sumL) : FastFabs (sumR);
		m_fCompEnv += (p > m_fCompEnv ? 0.02f : 0.0008f) * (p - m_fCompEnv);
		if (bUseComp && m_fCompEnv > compThr)
		{
			float over = (m_fCompEnv - compThr) / m_fCompEnv;
			float cg = 1.0f - over * compRatio;
			sumL *= cg;
			sumR *= cg;
		}

		pOutL[k] += FastTanh (sumL * drive) * busGain;
		pOutR[k] += FastTanh (sumR * drive) * busGain;
	}
}

void CDrumEngine::InitPresets (TDrumPattern *pLib)
{
	if (!pLib) return;
	memset (pLib, 0, sizeof (TDrumPattern) * DR_LIB_TOTAL_COUNT);

	auto SetPat = [&](unsigned idx, const char *pName, u8 bpm, u8 len,
			  u64 bd, u64 sd, u64 ch, u64 oh, u64 cp, u64 rs, u64 lt, u64 mt, u64 ht, u64 cy, u64 cb)
	{
		TDrumPattern &p = pLib[idx];
		p.ucUsed = 1;
		p.ucLength = len;
		p.ucDivision = 2;
		p.ucBPM = bpm;
		strncpy (p.Name, pName, 19);
		p.Name[19] = '\0';
		p.OnMask[DR_BD] = bd;
		p.OnMask[DR_SD] = sd;
		p.OnMask[DR_CH] = ch;
		p.OnMask[DR_OH] = oh;
		p.OnMask[DR_CP] = cp;
		p.OnMask[DR_RS] = rs;
		p.OnMask[DR_LT] = lt;
		p.OnMask[DR_MT] = mt;
		p.OnMask[DR_HT] = ht;
		p.OnMask[DR_CY] = cy;
		p.OnMask[DR_CB] = cb;
		for (unsigned i = 0; i < DR_NI; i++)
		{
			for (unsigned s = 0; s < DR_MAX_STEPS; s++)
			{
				p.Accent[i][s]  = (s % 4 == 0) ? 2 : 1;
				p.Prob[i][s]    = 100;
				p.Ratchet[i][s] = 1;
			}
		}
	};

	// Classic iconic grooves (bit 0 = step 1)
	SetPat (0, "FOUR ON FLOOR", 126, 16, 0x1111, 0x1010, 0x5555, 0x0404, 0x1010, 0x0000, 0, 0, 0, 0x0001, 0);
	SetPat (1, "808 ELECTRO",   128, 16, 0x0841, 0x1010, 0xFFFF, 0x4000, 0x1010, 0x0200, 0, 0, 0, 0, 0x2404);
	SetPat (2, "BOOM BAP",       92, 16, 0x0481, 0x1010, 0x5555, 0x8000, 0x0000, 0x0000, 0, 0, 0, 0, 0);
	SetPat (3, "ACID HOUSE",    130, 16, 0x1111, 0x0000, 0x5555, 0x4444, 0x1010, 0x2080, 0, 0, 0, 0, 0);
	SetPat (4, "DISCO GROOVE",  120, 16, 0x1111, 0x1010, 0x1111, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0, 0);
	SetPat (5, "BOSSA NOVA",    114, 16, 0x0919, 0x0000, 0x5555, 0x0000, 0x0000, 0x4949, 0, 0, 0, 0, 0);
	SetPat (6, "3/4 WALTZ",     116, 12, 0x0001, 0x0110, 0x0555, 0x0000, 0x0000, 0x0000, 0x0100, 0, 0, 0, 0);
	SetPat (7, "BREAKBEAT",     134, 16, 0x0441, 0x1090, 0x5555, 0x0004, 0x0000, 0x0000, 0x8000, 0x4000, 0, 0x0001, 0);

	InitDefaultUserPresets (pLib);
}

void CDrumEngine::InitDefaultUserPresets (TDrumPattern *pLib)
{
	if (!pLib) return;
	static const char *const s_Names[8] = {
		"DRM INTRO A", "DRM GROOVE A", "DRM PEAK A", "DRM BREAK A",
		"DRM INTRO B", "DRM GROOVE B", "DRM PEAK B", "DRM BREAK B"
	};
	for (unsigned k = 0; k < 8; k++)
	{
		TDrumPattern &p = pLib[8u + k];
		memset (&p, 0, sizeof (TDrumPattern));
		p.ucUsed     = 1;
		p.ucLength   = 64;
		p.ucDivision = 2;
		p.ucBPM      = (k < 4) ? 132 : 148;
		strncpy (p.Name, s_Names[k], 19);
		p.Name[19] = '\0';
		for (unsigned i = 0; i < DR_NI; i++)
		{
			for (unsigned s = 0; s < DR_MAX_STEPS; s++)
			{
				p.Accent[i][s]  = 1;
				p.Prob[i][s]    = 100;
				p.Ratchet[i][s] = 1;
			}
		}
	}

	// Helper to write a 16-step bitmask into block blk (0..3 -> steps 0..15, 16..31, 32..47, 48..63)
	auto SetBlk = [&](unsigned libIdx, unsigned blk,
			  u16 bd, u16 sd, u16 ch, u16 oh, u16 cp, u16 rs, u16 lt, u16 mt, u16 ht, u16 cy, u16 cb)
	{
		TDrumPattern &p = pLib[libIdx];
		unsigned sh = (blk & 3u) * 16u;
		p.OnMask[DR_BD] |= ((u64) bd << sh);
		p.OnMask[DR_SD] |= ((u64) sd << sh);
		p.OnMask[DR_CH] |= ((u64) ch << sh);
		p.OnMask[DR_OH] |= ((u64) oh << sh);
		p.OnMask[DR_CP] |= ((u64) cp << sh);
		p.OnMask[DR_RS] |= ((u64) rs << sh);
		p.OnMask[DR_LT] |= ((u64) lt << sh);
		p.OnMask[DR_MT] |= ((u64) mt << sh);
		p.OnMask[DR_HT] |= ((u64) ht << sh);
		p.OnMask[DR_CY] |= ((u64) cy << sh);
		p.OnMask[DR_CB] |= ((u64) cb << sh);
	};
	auto SetAcc = [&](unsigned libIdx, unsigned ins, unsigned step, u8 acc, u8 ratch = 1, u8 rvel = 0)
	{
		pLib[libIdx].Accent[ins][step & 63u]   = acc;
		pLib[libIdx].Ratchet[ins][step & 63u]  = ratch;
		pLib[libIdx].RatchVel[ins][step & 63u] = rvel;
	};

	// ================= GROUP A (P09..P12 = indices 8..11) =================
	// Blk 0 (1-16): HOUSE (4-on-floor, clap 4/12, offbeat OH 2/6/10/14, groovy CH)
	SetBlk (8,  0, 0x0000, 0x0000, 0x5555, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0001, 0);
	SetBlk (9,  0, 0x1111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0000, 0);
	SetBlk (10, 0, 0x9111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0402, 0, 0, 0, 0x0001, 0);
	SetBlk (11, 0, 0x0000, 0x8000, 0x4444, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0000, 0);
	SetAcc (10, DR_BD, 15, 0); SetAcc (10, DR_CP, 4, 2); SetAcc (10, DR_CP, 12, 2);

	// Blk 1 (17-32): TECHNO (driving 4/4 + step 15 push kick, sharp CP/SD, 16th CH + offbeat OH, peak ride+rumble)
	SetBlk (8,  1, 0x1111, 0x0000, 0x5555, 0x0000, 0x0000, 0x0000, 0x0808, 0, 0, 0, 0);
	SetBlk (9,  1, 0x9111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0000, 0x0808, 0, 0, 0, 0);
	SetBlk (10, 1, 0x9111, 0x9010, 0xFFFF, 0x4444, 0x1010, 0x0208, 0x0808, 0, 0, 0x1111, 0);
	SetBlk (11, 1, 0x0000, 0xD000, 0xFFFF, 0x4444, 0x1010, 0x0208, 0, 0, 0, 0x0001, 0);
	SetAcc (9,  DR_BD, 31, 0); SetAcc (10, DR_BD, 31, 0);
	SetAcc (10, DR_SD, 31, 2, 2, 2); SetAcc (11, DR_SD, 30, 1, 2, 2); SetAcc (11, DR_SD, 31, 2, 3, 2);

	// Blk 2 (33-48): ACID RAVE (punchy 4/4, snappy CP+SD, driving 909 OH, peak ride + snare roll)
	SetBlk (8,  2, 0x0000, 0x0000, 0xFFFF, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0001, 0);
	SetBlk (9,  2, 0x1111, 0x1010, 0x5555, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0, 0);
	SetBlk (10, 2, 0x1111, 0x9010, 0xFFFF, 0x4444, 0x9010, 0x0000, 0, 0, 0, 0x4445, 0);
	SetBlk (11, 2, 0x0441, 0xD090, 0x5555, 0x0004, 0x1010, 0, 0x8000, 0x4000, 0, 0x0001, 0);
	SetAcc (10, DR_SD, 47, 2, 2, 2); SetAcc (11, DR_SD, 47, 2, 3, 2);

	// Blk 3 (49-64): TRANCE (driving 4/4, crisp 2&4, offbeat OH, ethereal break + snare build)
	SetBlk (8,  3, 0x1111, 0x0000, 0x1111, 0x0000, 0x0000, 0x0000, 0, 0, 0, 0, 0);
	SetBlk (9,  3, 0x1111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0001, 0);
	SetBlk (10, 3, 0x1111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x1111, 0);
	SetBlk (11, 3, 0x0000, 0xF000, 0x5555, 0x4444, 0x5010, 0x0000, 0, 0, 0, 0x0001, 0);
	SetAcc (11, DR_SD, 62, 1, 2, 2); SetAcc (11, DR_SD, 63, 2, 4, 2);

	// ================= GROUP B (P13..P16 = indices 12..15) =================
	// Blk 0 (1-16): ELECTRO 808 (syncopated kick 0,3,7,10! SD+CP 4/12, 16th CH, OH 14, CB/RS)
	SetBlk (12, 0, 0x0489, 0x0000, 0xFFFF, 0x4000, 0x0000, 0x0200, 0, 0, 0, 0, 0x0404);
	SetBlk (13, 0, 0x0489, 0x1010, 0xFFFF, 0x4000, 0x1010, 0x2204, 0, 0, 0, 0, 0x2404);
	SetBlk (14, 0, 0x0489, 0x9010, 0xFFFF, 0x4000, 0x1010, 0x2204, 0x8000, 0x4000, 0x2000, 0x0001, 0x2404);
	SetBlk (15, 0, 0x0000, 0x1010, 0x5555, 0x4000, 0x1010, 0x2204, 0, 0, 0, 0, 0x2404);

	// Blk 1 (17-32): INDUSTRIAL EBM (heavy 4/4 march, brutal SD+CP 4/12, metallic RS 8ths, peak double-kick)
	SetBlk (12, 1, 0x1111, 0x0000, 0x5555, 0x0000, 0x0000, 0x5555, 0, 0, 0, 0, 0);
	SetBlk (13, 1, 0x1111, 0x1010, 0x5555, 0x0000, 0x1010, 0x5555, 0, 0, 0, 0, 0);
	SetBlk (14, 1, 0x9311, 0x9010, 0xFFFF, 0x4444, 0x1010, 0xFFFF, 0x8000, 0, 0, 0x0001, 0);
	SetBlk (15, 1, 0x0000, 0x9010, 0x5555, 0x0000, 0x1010, 0xAAAA, 0, 0, 0, 0, 0);
	SetAcc (14, DR_SD, 31, 2, 2, 2);

	// Blk 2 (33-48): HARDCORE (172 BPM accented 4/4 kick, slamming SD+CP, offbeat OH + quarter CY ride)
	SetBlk (12, 2, 0x1111, 0x0000, 0x0000, 0x4444, 0x0000, 0x0000, 0, 0, 0, 0, 0);
	SetBlk (13, 2, 0x1111, 0x1010, 0xFFFF, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x1111, 0);
	SetBlk (14, 2, 0x9111, 0xD010, 0xFFFF, 0x4444, 0x9010, 0x0000, 0, 0, 0, 0x5555, 0);
	SetBlk (15, 2, 0x0000, 0xF000, 0x5555, 0x4444, 0x1010, 0x0000, 0, 0, 0, 0x0001, 0);
	for (unsigned s = 32; s < 48; s += 4) { SetAcc (13, DR_BD, s, 2); SetAcc (14, DR_BD, s, 2); }
	SetAcc (14, DR_SD, 47, 2, 2, 2); SetAcc (15, DR_SD, 47, 2, 4, 2);

	// Blk 3 (49-64): DRUM & BASS (authentic 2-Step & Amen break: kick 0 & 10, snare 4 & 12, ghost 7/9, rolling hats!)
	SetBlk (12, 3, 0x0401, 0x0000, 0x5555, 0x0040, 0x0000, 0x0280, 0, 0, 0, 0x0001, 0);
	SetBlk (13, 3, 0x0401, 0x1010, 0xFFFF, 0x0040, 0x0000, 0x0280, 0, 0, 0, 0x0001, 0);
	SetBlk (14, 3, 0x0405, 0x9010, 0xFFFF, 0x0040, 0x1010, 0x4280, 0, 0, 0, 0x1001, 0);
	SetBlk (15, 3, 0x0000, 0x1010, 0xFFFF, 0x0040, 0x0000, 0x0280, 0, 0, 0, 0x0001, 0);
	SetAcc (13, DR_SD, 52, 2); SetAcc (13, DR_SD, 60, 2);
	SetAcc (14, DR_SD, 52, 2); SetAcc (14, DR_SD, 60, 2); SetAcc (14, DR_SD, 63, 2, 2, 2);
}

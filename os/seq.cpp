//
// seq.cpp - EssenceX ARP Sequencer & PLAY OVER (faithful to InfeKt-FM1 app.c)
//
#include "seq.h"

CArpSequencer::CArpSequencer (void)
:	m_pMIDIOut (0),
	m_pMIDIArg (0),
	m_nFingerCount (0),
	m_nLatchedCount (0),
	m_bPlaying (FALSE),
	m_bRecording (FALSE),
	m_nFlags (SQ_FLAG_KEY_LATCH | SQ_FLAG_REC_QUANT),
	m_nLength (16),
	m_nDivision (2),	// 1x (16th notes)
	m_nBPM (126),
	m_ucBaseNote (48),	// C3
	m_nStep (0),
	m_nSubTick (0),
	m_nAccumUs (0),
	m_nRng (0x12345678u),
	m_bSlideOn (FALSE),
	m_nRatchetLeft (0),
	m_nRatchetIdx (0),
	m_nRatchetAccUs (0),
	m_ucRatchetNote (48),
	m_nRatchetLen (4),
	m_nLastStepUs (120000),
	m_bRollMode (FALSE),
	m_nRollAnchor (0),
	m_bFillAuto (FALSE),
	m_nRollWinLen (4),
	m_nRollDiv (2),
	m_nRollPos (0)
{
	for (unsigned i = 0; i < 4; i++) m_SoloOwn[i] = 0;
	for (unsigned i = 0; i < SQ_MAX_LIVE; i++) m_Live[i].bLive = FALSE;
	InitDemoPattern ();
}

void CArpSequencer::InitDemoPattern (void)
{
	ClearPattern ();

	// Playable classic 16-step minor bass/arp pattern
	static const s8 s_DemoOff[16] = {
		 0,  0, 12,  0,  3,  0, 10,  0,
		 7,  0, 12,  7,  5,  3,  0, -2
	};
	static const u8 s_DemoOn[16] = {
		 1,  0,  1,  1,  1,  0,  1,  0,
		 1,  1,  1,  0,  1,  1,  1,  0
	};
	for (unsigned i = 0; i < 16; i++)
	{
		m_Steps[i].ucActive   = s_DemoOn[i];
		m_Steps[i].ucEvent    = SQEvNote;
		m_Steps[i].cOffset    = s_DemoOff[i];
		m_Steps[i].ucLength   = 5;
		m_Steps[i].ucVelocity = (i % 4 == 0) ? 115 : 88;
		m_Steps[i].ucFlags    = (i % 4 == 0) ? SQ_STEP_ACCENT : 0;
		m_Steps[i].cAlign     = 0;
		m_Steps[i].ucProb     = 100;
		m_Steps[i].ucRatchet  = 1;
		m_Steps[i].ucRatchVel = 0;
		m_Steps[i].ucRatchSpread = 0;
	}
}

void CArpSequencer::ClearPattern (void)
{
	m_bRollMode = FALSE;
	for (unsigned i = 0; i < SQ_MAX_STEPS; i++)
	{
		m_Steps[i].ucActive   = 0;
		m_Steps[i].ucEvent    = SQEvNote;
		m_Steps[i].cOffset    = 0;
		m_Steps[i].ucLength   = 4;
		m_Steps[i].ucVelocity = 100;
		m_Steps[i].ucFlags    = 0;
		m_Steps[i].cAlign     = 0;
		m_Steps[i].ucProb     = 100;
		m_Steps[i].ucRatchet  = 1;
		m_Steps[i].ucRatchVel = 0;
		m_Steps[i].ucRatchSpread = 0;
	}
}

void CArpSequencer::ExportPattern (TSeqLibEntry &out) const
{
	out.ucUsed     = 1;
	out.ucLength   = (u8) m_nLength;
	out.ucDivision = (u8) m_nDivision;
	out.ucBPM      = (u8) m_nBPM;
	out.ucBaseNote = m_ucBaseNote;
	out.ucFlags    = (u8) (m_nFlags & 0x0Fu);
	for (unsigned i = 0; i < SQ_MAX_STEPS; i++)
	{
		out.Steps[i] = m_Steps[i];
	}
}

void CArpSequencer::ImportPattern (const TSeqLibEntry &in)
{
	m_bRollMode = FALSE;
	SetLength (in.ucLength ? in.ucLength : 16);
	SetDivision (in.ucDivision);
	SetBPM (in.ucBPM ? in.ucBPM : 120);
	m_ucBaseNote = (in.ucBaseNote <= 127) ? in.ucBaseNote : 48;
	m_nFlags = (unsigned) (in.ucFlags & 0x0Fu);
	for (unsigned i = 0; i < SQ_MAX_STEPS; i++)
	{
		m_Steps[i] = in.Steps[i];
	}
	if (m_nStep >= m_nLength) m_nStep = 0;
}

void CArpSequencer::LoadSliceAndSync (const TSeqLibEntry &in, unsigned nStepOff, unsigned nStepLen,
				      unsigned nBPM, u8 ucBaseNote, boolean bPlay)
{
	m_bRollMode = FALSE;
	StopAllSeqNotes (0);
	m_nRatchetLeft = 0;
	if (m_bSlideOn)
	{
		m_bSlideOn = FALSE;
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0xB0, 65, 0, FALSE);
	}

	unsigned srcLen = in.ucLength ? (unsigned) in.ucLength : 16u;
	if (srcLen > SQ_MAX_STEPS) srcLen = SQ_MAX_STEPS;

	if (nStepLen == 0u || nStepLen >= srcLen)
	{
		for (unsigned i = 0; i < SQ_MAX_STEPS; i++) m_Steps[i] = in.Steps[i];
		m_nLength = srcLen;
	}
	else
	{
		unsigned off = (nStepOff < srcLen) ? nStepOff : (nStepOff % srcLen);
		for (unsigned s = 0; s < 16u; s++)
			m_Steps[s] = in.Steps[(off + s) % srcLen];
		for (unsigned s = 16u; s < SQ_MAX_STEPS; s++)
		{
			m_Steps[s] = in.Steps[s];
			m_Steps[s].ucActive = 0;
		}
		m_nLength = 16u;
	}

	SetDivision (in.ucDivision);
	SetBPM (nBPM);
	m_ucBaseNote = ucBaseNote & 0x7Fu;
	m_nFlags = (unsigned) (in.ucFlags & 0x0Fu);
	m_bPlaying = bPlay;
	ResetPhase (bPlay);
}

void CArpSequencer::SetFlag (unsigned nFlag, boolean bOn)
{
	if (bOn) m_nFlags |= nFlag;
	else     m_nFlags &= ~nFlag;
}

void CArpSequencer::SetLength (unsigned nSteps)
{
	if (nSteps < 1) nSteps = 1;
	if (nSteps > SQ_MAX_STEPS) nSteps = SQ_MAX_STEPS;
	m_nLength = nSteps;
	if (m_nStep >= m_nLength) m_nStep = 0;
}

void CArpSequencer::SetDivision (unsigned nDiv)
{
	m_nDivision = nDiv % 5;
}

void CArpSequencer::SetBPM (unsigned nBPM)
{
	if (nBPM < 40)  nBPM = 40;
	if (nBPM > 240) nBPM = 240;
	m_nBPM = nBPM;
}

void CArpSequencer::SetPlaying (boolean bPlay, sy_synth *pSynth)
{
	if (bPlay == m_bPlaying) return;
	m_bPlaying = bPlay;
	if (bPlay)
	{
		m_nStep = 0;
		m_nSubTick = 0;
		m_nAccumUs = 0;
		FireStep (pSynth, 0);
	}
	else
	{
		m_bPlaying = FALSE;
		m_bRecording = FALSE;
		m_bRollMode = FALSE;
		m_nRatchetLeft = 0;
		if (m_bSlideOn)
		{
			m_bSlideOn = FALSE;
			if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0xB0, 65, 0, FALSE);
			else sy_midi (pSynth, 0xB0, 65, 0);
		}
		StopAllSeqNotes (pSynth);
	}
}

void CArpSequencer::SetRecording (boolean bRec)
{
	m_bRecording = bRec;
}

boolean CArpSequencer::IsSoloOwned (u8 ucNote) const
{
	return ((m_SoloOwn[(ucNote >> 5) & 3] >> (ucNote & 31)) & 1u) != 0;
}

void CArpSequencer::SetSoloOwned (u8 ucNote, boolean bOn)
{
	u32 mask = 1u << (ucNote & 31);
	if (bOn) m_SoloOwn[(ucNote >> 5) & 3] |= mask;
	else     m_SoloOwn[(ucNote >> 5) & 3] &= ~mask;
}

boolean CArpSequencer::IsSeqSounding (u8 ucNote) const
{
	for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
	{
		if (m_Live[i].bLive && m_Live[i].ucNote == ucNote)
		{
			return TRUE;
		}
	}
	return FALSE;
}

// Faithful to InfeKt-FM1 sq_so_eng() (app.c:2413)
void CArpSequencer::SendSoloNote (sy_synth *pSynth, u8 ucChBits, u8 ucNote, u8 ucVel)
{
	u8 ch = ucChBits & 0x0Fu;
	boolean bSeqHolds = (m_bPlaying && IsSeqSounding (ucNote));
	SetSoloOwned (ucNote, ucVel != 0);

	// Retrigger if sequencer already holds this pitch; send off only if sequencer does not hold it
	if (bSeqHolds ? (ucVel != 0) : (ucVel == 0))
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, (u8) (0x80u | ch), (u8) (ucNote | SY_PLAIN), 0, FALSE);
		else sy_midi (pSynth, (u8) (0x80u | ch), (u8) (ucNote | SY_PLAIN), 0);
	}
	if (ucVel != 0)
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, (u8) (0x90u | ch), (u8) (ucNote | SY_PLAIN), ucVel, FALSE);
		else sy_midi (pSynth, (u8) (0x90u | ch), (u8) (ucNote | SY_PLAIN), ucVel);
	}
}

// Faithful to InfeKt-FM1 sq_out() (app.c:2428) + legato tie & retrigger safety
void CArpSequencer::TriggerSeqNote (sy_synth *pSynth, u8 ucNote, u8 ucVel, unsigned nTicks, boolean bForceRetrig)
{
	u8 raw = ucNote & 0x7Fu;
	u8 outN = WrapSeqNote (raw);
	unsigned dur = (nTicks > 0) ? nTicks : 1u;

	// If this exact pitch is already sounding from a previous step:
	// - Under TIE/SLIDE (gate >= 9 or slide active), extend sustain seamlessly without NoteOff/retrigger
	// - Otherwise retrigger cleanly on the same slot so the old slot never cuts the new note early
	for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
	{
		if (m_Live[i].bLive && m_Live[i].ucNote == raw)
		{
			if (!bForceRetrig && (m_bSlideOn || dur >= 9u))
			{
				m_Live[i].nTicksLeft = dur;
				return;
			}
			if (!IsSoloOwned (raw))
			{
				if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, outN, 0, FALSE);
				else if (pSynth) sy_midi (pSynth, 0x80, outN, 0);
			}
			if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x90, outN, ucVel, FALSE);
			else if (pSynth) sy_midi (pSynth, 0x90, outN, ucVel);
			m_Live[i].nTicksLeft = dur;
			return;
		}
	}

	if (IsSoloOwned (raw))
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, outN, 0, FALSE);
		else if (pSynth) sy_midi (pSynth, 0x80, outN, 0);	// retrigger cleanly: 1 voice
	}
	if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x90, outN, ucVel, FALSE);
	else if (pSynth) sy_midi (pSynth, 0x90, outN, ucVel);

	for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
	{
		if (!m_Live[i].bLive)
		{
			m_Live[i].bLive = TRUE;
			m_Live[i].ucNote = raw;
			m_Live[i].nTicksLeft = dur;
			return;
		}
	}
}

void CArpSequencer::StopAllSeqNotes (sy_synth *pSynth)
{
	for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
	{
		if (m_Live[i].bLive)
		{
			u8 n = m_Live[i].ucNote;
			m_Live[i].bLive = FALSE;
			if (!IsSoloOwned (n))
			{
				u8 outN = WrapSeqNote (n);
				if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, outN, 0, FALSE);
				else if (pSynth) sy_midi (pSynth, 0x80, outN, 0);
			}
		}
	}
}

void CArpSequencer::AllNotesOff (sy_synth *pSynth)
{
	for (unsigned i = 0; i < 4; i++) m_SoloOwn[i] = 0;
	for (unsigned i = 0; i < SQ_MAX_LIVE; i++) m_Live[i].bLive = FALSE;
	m_nFingerCount = 0;
	if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0, 0, 0, TRUE);
	else sy_all_off (pSynth);
}

void CArpSequencer::AddFinger (u8 ucNote)
{
	for (unsigned i = 0; i < m_nFingerCount; i++)
	{
		if (m_Fingers[i] == ucNote) return;
	}
	if (m_nFingerCount < 8)
	{
		m_Fingers[m_nFingerCount++] = ucNote;
	}
	// Copy to latched buffer
	m_nLatchedCount = m_nFingerCount;
	for (unsigned i = 0; i < m_nLatchedCount; i++)
	{
		m_Latched[i] = m_Fingers[i];
	}
	m_ucBaseNote = m_Latched[0];
}

void CArpSequencer::RemoveFinger (u8 ucNote)
{
	for (unsigned i = 0; i < m_nFingerCount; i++)
	{
		if (m_Fingers[i] == ucNote)
		{
			for (unsigned j = i; j + 1 < m_nFingerCount; j++)
			{
				m_Fingers[j] = m_Fingers[j + 1];
			}
			m_nFingerCount--;
			return;
		}
	}
}

void CArpSequencer::HandleNote (sy_synth *pSynth, u8 ucStatus, u8 ucNote, u8 ucVel)
{
	u8 ucType = ucStatus & 0xF0;
	boolean bOn = (ucType == 0x90 && ucVel > 0);
	boolean bOff = (ucType == 0x80 || (ucType == 0x90 && ucVel == 0));

	if (!bOn && !bOff)
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, ucStatus, ucNote, ucVel, FALSE);
		else sy_midi (pSynth, ucStatus, ucNote, ucVel);
		return;
	}

	// Recording into live step
	if (m_bPlaying && m_bRecording && bOn)
	{
		unsigned nTarget = m_nStep;
		if ((m_nFlags & SQ_FLAG_REC_QUANT) && m_nSubTick >= 4)
		{
			nTarget = (m_nStep + 1) % m_nLength;
		}
		int nOff = (int) ucNote - (int) m_ucBaseNote;
		while (nOff >  48) nOff -= 12;
		while (nOff < -48) nOff += 12;

		TSQStep &St = m_Steps[nTarget];
		St.ucActive   = 1;
		St.ucEvent    = SQEvNote;
		St.cOffset    = (s8) nOff;
		St.ucLength   = 5;
		St.ucVelocity = ucVel;
	}

	// PLAY OVER mode while running: keys become solo plain notes (SY_PLAIN)
	if (m_bPlaying && (m_nFlags & SQ_FLAG_PLAY_OVER))
	{
		SendSoloNote (pSynth, (u8) (ucStatus & 0x0Fu), ucNote, bOn ? ucVel : 0);
		return;
	}

	// Otherwise track fingers for sequencer transpose / FING / POLY
	if (bOn) AddFinger (ucNote);
	else     RemoveFinger (ucNote);

	// Always forward NoteOff even if sequencer started while a key was held
	if (!m_bPlaying || bOff)
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, ucStatus, ucNote, ucVel, FALSE);
		else sy_midi (pSynth, ucStatus, ucNote, ucVel);
	}
}

void CArpSequencer::FireStep (sy_synth *pSynth, unsigned nStepIdx)
{
	unsigned nIdx = nStepIdx % m_nLength;
	TSQStep FillSt;
	const TSQStep *pStep = &m_Steps[nIdx];
	if (m_bFillAuto && !m_bRollMode)
	{
		// AUTO FILL: last beat of every bar turns into an accelerating ratchet build
		FillSt = *pStep;
		unsigned fp = nIdx & 15u;
		if (fp >= 12u)
		{
			if (!FillSt.ucActive && fp >= 14u)
			{
				s8 off = 0;
				for (unsigned k = 1; k <= 3u; k++)
				{
					const TSQStep &Pv = m_Steps[(nIdx + m_nLength - k) % m_nLength];
					if (Pv.ucActive) { off = Pv.cOffset; break; }
				}
				FillSt.ucActive = 1;
				FillSt.ucEvent = SQEvNote;
				FillSt.cOffset = off;
				FillSt.ucLength = 4;
				FillSt.ucVelocity = 96;
				FillSt.ucFlags = 0;
				FillSt.ucProb = 100;
			}
			if (FillSt.ucActive)
			{
				FillSt.ucProb = 100;
				FillSt.ucFlags = (u8) (FillSt.ucFlags & ~(SQ_STEP_TIE | SQ_STEP_SLIDE));
				FillSt.ucRatchet = (fp < 14u) ? 2u : ((fp == 14u) ? 3u : 4u);
				FillSt.ucRatchVel = SQ_RVEL_UP;
				FillSt.ucRatchSpread = SQ_RSPR_EVEN;
				if (fp == 15u) FillSt.ucFlags |= SQ_STEP_ACCENT;
			}
		}
		pStep = &FillSt;
	}
	const TSQStep &St = *pStep;
	if (!St.ucActive)
	{
		if (m_bSlideOn)
		{
			m_bSlideOn = FALSE;
			if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0xB0, 65, 0, FALSE);
			else sy_midi (pSynth, 0xB0, 65, 0);
		}
		return;
	}

	// Probability check (0 treated as 100% for backwards compatibility; bypassed during Roll)
	unsigned prob = m_bRollMode ? 100u : ((St.ucProb == 0) ? 100u : (unsigned) St.ucProb);
	if (prob < 100u)
	{
		m_nRng = m_nRng * 1664525u + 1013904223u;
		if (((m_nRng >> 16) % 100u) >= prob) return;
	}

	// Velocity with optional Accent boost (+30, clamped to 127)
	int vel = (int) St.ucVelocity;
	if (St.ucFlags & SQ_STEP_ACCENT) vel += 30;
	if (vel < 1) vel = 1;
	if (vel > 127) vel = 127;

	// Slide (portamento CC #65) & Legato/Tie (extended gate overlap)
	boolean bShortRoll = m_bRollMode && (m_nRollWinLen <= 1u);
	boolean bSlide = !bShortRoll && ((St.ucFlags & SQ_STEP_SLIDE) != 0);
	boolean bTie   = !bShortRoll && ((St.ucFlags & SQ_STEP_TIE) != 0 || bSlide);
	if (bSlide != m_bSlideOn)
	{
		m_bSlideOn = bSlide;
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0xB0, 65, bSlide ? 127 : 0, FALSE);
		else if (pSynth) sy_midi (pSynth, 0xB0, 65, bSlide ? 127 : 0);
	}

	unsigned nGate = (St.ucLength > 0) ? (unsigned) St.ucLength : 4u;
	if (bTie && nGate < 9u) nGate = 9u; // overlap past next step's NoteOn (8 ticks)
	if (bShortRoll && nGate > 5u) nGate = 5u; // crisp stutter envelope on 1/16 & 1/32 roll

	unsigned nRatchet = (m_bRollMode && m_nRollWinLen <= 2u)
		? 1u
		: ((St.ucRatchet >= 2u && St.ucRatchet <= 4u) ? (unsigned) St.ucRatchet : 1u);
	unsigned nFirstVel = (unsigned) vel;
	if (nRatchet > 1u)
	{
		nGate = 8u / nRatchet;
		if (nGate > 1u) nGate--;
		if (St.ucRatchVel == SQ_RVEL_UP)
		{
			nFirstVel = (nFirstVel * 45u) / 100u;
			if (nFirstVel < 1u) nFirstVel = 1u;
		}
	}

	boolean bForceRetrig = m_bRollMode && (m_nRollWinLen <= 1u || m_nRollPos == 0u);
	const u8 *pSrc = (m_nFlags & SQ_FLAG_KEY_LATCH) ? m_Latched : m_Fingers;
	unsigned nCnt = (m_nFlags & SQ_FLAG_KEY_LATCH) ? m_nLatchedCount : m_nFingerCount;

	if (St.ucEvent == SQEvPoly && nCnt > 0)
	{
		for (unsigned i = 0; i < nCnt; i++)
		{
			TriggerSeqNote (pSynth, pSrc[i], (u8) nFirstVel, nGate, bForceRetrig);
		}
	}
	else if (St.ucEvent >= SQEvFing1 && St.ucEvent <= SQEvFing8)
	{
		unsigned fIdx = (unsigned) (St.ucEvent - SQEvFing1);
		if (nCnt > 0)
		{
			int nNote = (int) pSrc[fIdx % nCnt] + (int) St.cOffset;
			if (nNote >= 0 && nNote <= 127)
			{
				TriggerSeqNote (pSynth, (u8) nNote, (u8) nFirstVel, nGate, bForceRetrig);
			}
		}
	}
	else
	{
		int nNote = (int) m_ucBaseNote + (int) St.cOffset;
		if (nNote >= 0 && nNote <= 127)
		{
			TriggerSeqNote (pSynth, (u8) nNote, (u8) nFirstVel, nGate, bForceRetrig);
			if (nRatchet > 1u)
			{
				// Build velocity & timing schedules for repeats 1..(nRatchet-1)
				static const unsigned s_VelDn[4] = { 100, 75, 52, 32 };
				static const unsigned s_VelUp[4] = {  45, 65, 84, 100 };
				unsigned baseGap = m_nLastStepUs / nRatchet;
				unsigned nRep = nRatchet - 1u;
				for (unsigned r = 0; r < nRep; r++)
				{
					unsigned rv = (unsigned) vel;
					if (St.ucRatchVel == SQ_RVEL_DOWN) rv = (rv * s_VelDn[r + 1u]) / 100u;
					else if (St.ucRatchVel == SQ_RVEL_UP) rv = (rv * s_VelUp[r + 1u]) / 100u;
					if (rv < 1u) rv = 1u;
					if (rv > 127u) rv = 127u;
					m_ucRatchetVel[r] = (u8) rv;

					unsigned g = baseGap;
					if (St.ucRatchSpread == SQ_RSPR_ACCEL)
						g = (baseGap * (135u - r * 32u)) / 100u;
					else if (St.ucRatchSpread == SQ_RSPR_DECEL)
						g = (baseGap * (68u + r * 32u)) / 100u;
					if (g < 4000u) g = 4000u;
					m_nRatchetGapUs[r] = g;
				}
				m_ucRatchetNote = (u8) nNote;
				m_nRatchetLen   = nGate;
				m_nRatchetIdx   = 0;
				m_nRatchetAccUs = 0;
				m_nRatchetLeft  = nRep;
			}
		}
	}
}

unsigned CArpSequencer::ResolveRollStep (unsigned nRelPos) const
{
	unsigned len = m_nLength ? m_nLength : 16u;
	unsigned base = m_nRollAnchor % len;
	unsigned win = m_nRollWinLen ? m_nRollWinLen : 1u;
	if (win > len) win = len;

	for (unsigned k = 0; k < win; k++)
	{
		if (m_Steps[(base + k) % len].ucActive)
			return (base + (nRelPos % win)) % len;
	}
	if (win == 2u && len >= 4u)
	{
		for (unsigned k = 2u; k < 4u; k++)
		{
			if (m_Steps[(base + k) % len].ucActive)
				return (base + 2u + (nRelPos & 1u)) % len;
		}
	}
	if (win == 1u)
	{
		for (unsigned k = 1u; k < 4u && k < len; k++)
		{
			if (m_Steps[(base + k) % len].ucActive)
				return (base + k) % len;
		}
	}
	return (base + (nRelPos % win)) % len;
}

void CArpSequencer::EngageRollInPhase (unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedInBeatUs)
{
	m_bRollMode = TRUE;
	m_nRollAnchor = nAnchorStep;
	m_nRollWinLen = nWinLen ? nWinLen : 1u;
	m_nRollDiv = nDiv % 5u;
	m_nRatchetLeft = 0;
	m_nRatchetAccUs = 0;

	unsigned nTickUs = EssenceTickUs (m_nBPM, m_nRollDiv);
	unsigned nStepUs = nTickUs << 3;
	m_nLastStepUs = nStepUs;
	m_nRollPos = (nElapsedInBeatUs / nStepUs) % m_nRollWinLen;
	m_nStep = ResolveRollStep (m_nRollPos);
	unsigned stepRem = nElapsedInBeatUs % nStepUs;
	m_nSubTick = stepRem / nTickUs;
	if (m_nSubTick > 7u) m_nSubTick = 7u;
	m_nAccumUs = stepRem % nTickUs;
}

void CArpSequencer::StartRollStage (sy_synth *pSynth, unsigned nAnchorStep, unsigned nWinLen, unsigned nDiv, unsigned nElapsedAfterUs)
{
	StopAllSeqNotes (pSynth);
	m_nRatchetLeft = 0;
	m_nRatchetAccUs = 0;
	if (nWinLen <= 1u && m_bSlideOn)
	{
		m_bSlideOn = FALSE;
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0xB0, 65, 0, FALSE);
		else if (pSynth) sy_midi (pSynth, 0xB0, 65, 0);
	}

	m_bRollMode = TRUE;
	m_nRollAnchor = nAnchorStep;
	m_nRollWinLen = nWinLen ? nWinLen : 1u;
	m_nRollDiv = nDiv % 5u;
	m_nRollPos = 0u;
	m_nStep = ResolveRollStep (0u);
	m_nSubTick = 0u;
	m_nAccumUs = 0u;
	m_nLastStepUs = EssenceStepUs (m_nBPM, m_nRollDiv);

	if (m_bPlaying)
	{
		FireStep (pSynth, m_nStep);
		if (nElapsedAfterUs > 0u)
			Update (pSynth, nElapsedAfterUs);
	}
}

void CArpSequencer::DisengageRollToSlip (sy_synth *pSynth, unsigned nRowTotalUs, boolean bFireBoundaryStep)
{
	if (bFireBoundaryStep) StopAllSeqNotes (pSynth);
	m_bRollMode = FALSE;
	m_nRatchetLeft = 0;
	m_nRatchetAccUs = 0;

	unsigned nTickUs = EssenceTickUs (m_nBPM, m_nDivision);
	unsigned nStepUs = nTickUs << 3;
	unsigned len = m_nLength ? m_nLength : 16u;
	m_nLastStepUs = nStepUs;
	m_nStep = (nRowTotalUs / nStepUs) % len;
	unsigned stepRem = nRowTotalUs % nStepUs;
	m_nSubTick = stepRem / nTickUs;
	if (m_nSubTick > 7u) m_nSubTick = 7u;
	m_nAccumUs = stepRem % nTickUs;
	if (bFireBoundaryStep && m_bPlaying && stepRem < nTickUs)
	{
		FireStep (pSynth, m_nStep);
	}
}

void CArpSequencer::SyncPlayInPhase (sy_synth *pSynth, boolean bPlay, unsigned nRowTotalUs)
{
	if (bPlay == m_bPlaying) return;
	if (bPlay)
	{
		m_bPlaying = TRUE;
		DisengageRollToSlip (pSynth, nRowTotalUs);
	}
	else
	{
		SetPlaying (FALSE, pSynth);
	}
}

void CArpSequencer::Update (sy_synth *pSynth, unsigned nDeltaUs)
{
	if (!m_bPlaying) return;

	unsigned nTickUs = EssenceTickUs (m_nBPM, m_bRollMode ? m_nRollDiv : m_nDivision);
	m_nLastStepUs = nTickUs << 3;

	// High-resolution microsecond ratchet scheduler (supports EVEN / ACCEL / DECEL + vel curves)
	if (m_nRatchetLeft > 0)
	{
		m_nRatchetAccUs += nDeltaUs;
		while (m_nRatchetLeft > 0 && m_nRatchetAccUs >= m_nRatchetGapUs[m_nRatchetIdx])
		{
			m_nRatchetAccUs -= m_nRatchetGapUs[m_nRatchetIdx];
			TriggerSeqNote (pSynth, m_ucRatchetNote, m_ucRatchetVel[m_nRatchetIdx], m_nRatchetLen);
			m_nRatchetIdx++;
			m_nRatchetLeft--;
		}
	}

	m_nAccumUs += nDeltaUs;
	while (m_nAccumUs >= nTickUs)
	{
		m_nAccumUs -= nTickUs;

		// Decrement live note durations
		for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
		{
			if (m_Live[i].bLive)
			{
				if (m_Live[i].nTicksLeft > 0) m_Live[i].nTicksLeft--;
				if (m_Live[i].nTicksLeft == 0)
				{
					u8 n = m_Live[i].ucNote;
					m_Live[i].bLive = FALSE;
					if (!IsSoloOwned (n))
					{
						u8 outN = WrapSeqNote (n);
						if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, outN, 0, FALSE);
						else if (pSynth) sy_midi (pSynth, 0x80, outN, 0);
					}
				}
			}
		}

		// Advance sub-tick
		m_nSubTick++;
		if (m_nSubTick >= 8)
		{
			m_nSubTick = 0;
			if (m_bRollMode)
			{
				unsigned win = m_nRollWinLen ? m_nRollWinLen : 1u;
				m_nRollPos = (m_nRollPos + 1u) % win;
				if (m_nRollPos == 0u) StopAllSeqNotes (pSynth);
				m_nStep = ResolveRollStep (m_nRollPos);
			}
			else
			{
				m_nStep = (m_nStep + 1) % m_nLength;
			}
			FireStep (pSynth, m_nStep);
		}
	}
}

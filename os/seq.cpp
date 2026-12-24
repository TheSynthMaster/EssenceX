//
// seq.cpp - EssenceX ARP Sequencer & PLAY OVER (faithful to InfeKt-FM1 app.c)
//
#include "seq.h"

CArpSequencer::CArpSequencer (void)
:	m_nFingerCount (0),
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
	m_pMIDIOut (0),
	m_pMIDIArg (0)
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
	}
}

void CArpSequencer::ClearPattern (void)
{
	for (unsigned i = 0; i < SQ_MAX_STEPS; i++)
	{
		m_Steps[i].ucActive   = 0;
		m_Steps[i].ucEvent    = SQEvNote;
		m_Steps[i].cOffset    = 0;
		m_Steps[i].ucLength   = 4;
		m_Steps[i].ucVelocity = 100;
	}
}

void CArpSequencer::SetFlag (unsigned nFlag, boolean bOn)
{
	if (bOn) m_nFlags |= nFlag;
	else     m_nFlags &= ~nFlag;
}

void CArpSequencer::SetLength (unsigned nSteps)
{
	if (nSteps <= 16)      m_nLength = 16;
	else if (nSteps <= 32) m_nLength = 32;
	else                   m_nLength = 64;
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
		m_bRecording = FALSE;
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

// Faithful to InfeKt-FM1 sq_out() (app.c:2428)
void CArpSequencer::TriggerSeqNote (sy_synth *pSynth, u8 ucNote, u8 ucVel, unsigned nTicks)
{
	if (ucNote > 127) return;

	if (IsSoloOwned (ucNote))
	{
		if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, ucNote, 0, FALSE);
		else sy_midi (pSynth, 0x80, ucNote, 0);	// retrigger cleanly: 1 voice
	}
	if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x90, ucNote, ucVel, FALSE);
	else sy_midi (pSynth, 0x90, ucNote, ucVel);

	for (unsigned i = 0; i < SQ_MAX_LIVE; i++)
	{
		if (!m_Live[i].bLive)
		{
			m_Live[i].bLive = TRUE;
			m_Live[i].ucNote = ucNote;
			m_Live[i].nTicksLeft = (nTicks > 0) ? nTicks : 1;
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
				if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, n, 0, FALSE);
				else sy_midi (pSynth, 0x80, n, 0);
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
	const TSQStep &St = m_Steps[nStepIdx % m_nLength];
	if (!St.ucActive) return;

	const u8 *pSrc = (m_nFlags & SQ_FLAG_KEY_LATCH) ? m_Latched : m_Fingers;
	unsigned nCnt = (m_nFlags & SQ_FLAG_KEY_LATCH) ? m_nLatchedCount : m_nFingerCount;

	if (St.ucEvent == SQEvPoly && nCnt > 0)
	{
		for (unsigned i = 0; i < nCnt; i++)
		{
			TriggerSeqNote (pSynth, pSrc[i], St.ucVelocity, St.ucLength);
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
				TriggerSeqNote (pSynth, (u8) nNote, St.ucVelocity, St.ucLength);
			}
		}
	}
	else
	{
		int nNote = (int) m_ucBaseNote + (int) St.cOffset;
		if (nNote >= 0 && nNote <= 127)
		{
			TriggerSeqNote (pSynth, (u8) nNote, St.ucVelocity, St.ucLength);
		}
	}
}

void CArpSequencer::Update (sy_synth *pSynth, unsigned nDeltaUs)
{
	if (!m_bPlaying) return;

	// 1/8-step tick duration in microseconds (at 1x = 16th note = quarter/4)
	// Dividers: 0=0.25x, 1=0.5x, 2=1x, 3=2x, 4=4x
	static const unsigned s_DivNum[5] = { 4, 2, 1, 1, 1 };
	static const unsigned s_DivDen[5] = { 1, 1, 1, 2, 4 };

	unsigned nStepUs = (60000000u / (m_nBPM * 4u));
	nStepUs = (nStepUs * s_DivNum[m_nDivision]) / s_DivDen[m_nDivision];
	unsigned nTickUs = nStepUs / 8u;
	if (nTickUs < 500) nTickUs = 500;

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
						if (m_pMIDIOut) m_pMIDIOut (m_pMIDIArg, 0x80, n, 0, FALSE);
				else sy_midi (pSynth, 0x80, n, 0);
					}
				}
			}
		}

		// Advance sub-tick
		m_nSubTick++;
		if (m_nSubTick >= 8)
		{
			m_nSubTick = 0;
			m_nStep = (m_nStep + 1) % m_nLength;
			FireStep (pSynth, m_nStep);
		}
	}
}

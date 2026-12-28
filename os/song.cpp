//
// song.cpp - EssenceX Row-Based Song Arranger & Live Performance Engine
//
#include "song.h"
#include <circle/util.h>

CSongEngine::CSongEngine (void)
:	m_bPlaying (FALSE),
	m_bLoopRow (FALSE),
	m_bRoll (FALSE),
	m_bFill (FALSE),
	m_nCurRow (0),
	m_nCurRep (0),
	m_nJumpRow (-1),
	m_nLiveMuteMask (0),
	m_nRowAccumUs (0),
	m_nRollAccumUs (0),
	m_nRollStage (0),
	m_bRollApplied (FALSE),
	m_nBarInRow (0),
	m_nLastBPM (124),
	m_nRollAnchorDrum (0),
	m_bRollJustPressed (FALSE),
	m_bSlipRowPending (FALSE),
	m_nSlipNextRow (0),
	m_bReleaseDropWait (FALSE),
	m_bFillApplied (FALSE),
	m_nFillRow (0),
	m_bMuteQuant (FALSE),
	m_nPendingMuteToggle (0),
	m_cLiveTranspose (0),
	m_cPendingLiveTr (0),
	m_bLiveTrPending (FALSE),
	m_bResetFXArmed (FALSE),
	m_bResetFXFired (FALSE)
{
	for (unsigned i = 0; i < 4; i++) m_nRollAnchorSeq[i] = 0;
	InitDemoSong ();
}

void CSongEngine::Clear (void)
{
	memset (&m_Song, 0, sizeof (m_Song));
	m_Song.ucUsed = 1;
	m_Song.ucRowCount = 1;
	m_Song.ucRollSpeed = (u8) (SONG_ROLL_SLOW | SONG_ROLL_QNT);
	strncpy (m_Song.Name, "NEW SONG", 19);
	m_Song.Name[19] = '\0';
	for (unsigned r = 0; r < SONG_MAX_ROWS; r++)
	{
		for (unsigned p = 0; p < 4; p++) m_Song.Rows[r].cMelPat[p] = -1;
		m_Song.Rows[r].cDrumPat = -1;
		for (unsigned p = 0; p < 4; p++) m_Song.Rows[r].cFillMel[p] = -1;
		m_Song.Rows[r].cFillDrum = -1;
		m_Song.Rows[r].ucBlock  = SONG_BLK_ALL;
		m_Song.Rows[r].ucReps   = 2;
	}
	m_nCurRow = 0;
	m_nCurRep = 0;
	m_nJumpRow = -1;
	m_nBarInRow = 0;
	m_nRowAccumUs = 0;
	m_nRollAccumUs = 0;
	m_nRollStage = 0;
	m_bRollApplied = FALSE;
	m_bRollJustPressed = FALSE;
	m_bSlipRowPending = FALSE;
	m_bReleaseDropWait = FALSE;
}

static void BuildGenreSong (TSong &s, unsigned idx)
{
	struct TGenreDef
	{
		const char *pName;
		u8 bpm;
		u8 rollSpd;   // SONG_ROLL_* | SONG_ROLL_QNT
		u8 bank[4];   // 0=A, 1=B
		u8 slot[4];   // 0..127 (1-indexed - 1)
		u8 vol[4];
		u8 blk;       // SONG_BLK_1_16..SONG_BLK_49_64 (1..4)
		u8 grpOff;    // 0 for Group A (mel 8..11, drm 8..11), 4 for Group B (mel 12..15, drm 12..15)
		s8 liftTr;    // Row 4 transpose
		s8 brkTr;     // Row 5 transpose
	};

	// Audited against all 256 rendered Bank A/B patch WAVs (2026-12-28)
	static const TGenreDef s_Genres[SONG_LIB_PRESET_COUNT] = {
		{ // P01: CLASSIC HOUSE - A091 UK'Bass, B031 UK-Pikes1, A088 Pulsar, A115 Smoothy
			"CLASSIC HOUSE", 124, (u8)(SONG_ROLL_SLOW | SONG_ROLL_QNT),
			{ 0, 1, 0, 0 }, { 90, 30, 87, 114 }, { 108, 102, 88, 72 },
			SONG_BLK_1_16, 0, 0, 5
		},
		{ // P02: PEAK TECHNO - A079 ClubSub, B102 Tekknitzer, B063 Kult Lead, A066 X-Flange
			"PEAK TECHNO", 134, (u8)(SONG_ROLL_SLOW | SONG_ROLL_QNT),
			{ 0, 1, 1, 0 }, { 78, 101, 62, 65 }, { 114, 98, 92, 68 },
			SONG_BLK_17_32, 0, 0, 0
		},
		{ // P03: ACID RAVE - A126 Tb303Clone, A127 HearMy 303, A019 KoolSaws, B001 AM Andrmda
			"ACID RAVE", 136, (u8)(SONG_ROLL_MED | SONG_ROLL_QNT),
			{ 0, 0, 0, 1 }, { 125, 126, 18, 0 }, { 108, 96, 86, 68 },
			SONG_BLK_33_48, 0, 0, 0
		},
		{ // P04: TRANCE - B043 TranceBass, B060 DreamPick, A030 EuroSaw2, B017 AylasDream
			"TRANCE", 138, (u8)(SONG_ROLL_VSLOW | SONG_ROLL_QNT),
			{ 1, 1, 0, 1 }, { 42, 59, 29, 16 }, { 112, 104, 88, 74 },
			SONG_BLK_49_64, 0, -4, -2
		},
		{ // P05: ELECTRO 808 - A015 PunchBss, A107 CoolBlip, B087 PowerSID, B049 JunoMoon
			"ELECTRO 808", 126, (u8)(SONG_ROLL_SLOW | SONG_ROLL_QNT),
			{ 0, 0, 1, 1 }, { 14, 106, 86, 48 }, { 112, 96, 92, 66 },
			SONG_BLK_1_16, 4, 0, 5
		},
		{ // P06: INDUSTRIAL EBM - A094 RawBline, A014 TubeDstx, B089 Aggressor, A036 Darkside
			"INDUSTRIAL EBM", 122, (u8)(SONG_ROLL_SLOW | SONG_ROLL_QNT),
			{ 0, 0, 1, 0 }, { 93, 13, 88, 35 }, { 112, 94, 96, 66 },
			SONG_BLK_17_32, 4, 0, 0
		},
		{ // P07: HARDCORE - B128 Basstation, B046 Beasty, B028 Overkill, A028 PowerPad
			"HARDCORE", 172, (u8)(SONG_ROLL_MED | SONG_ROLL_QNT),
			{ 1, 1, 1, 0 }, { 127, 45, 27, 27 }, { 114, 96, 90, 72 },
			SONG_BLK_33_48, 4, 0, 0
		},
		{ // P08: DRUM & BASS - B059 DreamBass, B120 X Focus, B062 Kult ARP, A100 Crystals
			"DRUM & BASS", 174, (u8)(SONG_ROLL_MED | SONG_ROLL_QNT),
			{ 1, 1, 1, 0 }, { 58, 119, 61, 99 }, { 116, 92, 92, 74 },
			SONG_BLK_49_64, 4, 0, 0
		}
	};

	const TGenreDef &g = s_Genres[idx % SONG_LIB_PRESET_COUNT];
	memset (&s, 0, sizeof (TSong));
	s.ucUsed       = 1;
	s.ucRowCount   = 8;
	s.ucHasPatches = 1;
	s.ucRollSpeed  = g.rollSpd;
	strncpy (s.Name, g.pName, 19);
	s.Name[19] = '\0';
	for (unsigned p = 0; p < 4; p++)
	{
		s.ucPartEnabled[p] = 1;
		s.ucPartBank[p]    = g.bank[p];
		s.ucPartSlot[p]    = g.slot[p];
		s.ucPartVol[p]     = g.vol[p];
	}
	for (unsigned r = 0; r < SONG_MAX_ROWS; r++)
	{
		for (unsigned p = 0; p < 4; p++) s.Rows[r].cMelPat[p] = -1;
		s.Rows[r].cDrumPat = -1;
		for (unsigned p = 0; p < 4; p++) s.Rows[r].cFillMel[p] = -1;
		s.Rows[r].cFillDrum = -1;
		s.Rows[r].ucBlock  = g.blk;
		s.Rows[r].ucReps   = 2;
	}

	s8 mB = (s8) (8u + g.grpOff);
	s8 mS = (s8) (9u + g.grpOff);
	s8 mL = (s8) (10u + g.grpOff);
	s8 mP = (s8) (11u + g.grpOff);
	s8 dIntro = (s8) (8u + g.grpOff);
	s8 dMain  = (s8) (9u + g.grpOff);
	s8 dPeak  = (s8) (10u + g.grpOff);
	s8 dBreak = (s8) (11u + g.grpOff);

	// Row 1: INTRO — Stab/Pluck + Pad + Intro Drum
	s.Rows[0].cMelPat[1] = mS;
	s.Rows[0].cMelPat[3] = mP;
	s.Rows[0].cDrumPat   = dIntro;
	s.Rows[0].ucReps     = 2;
	s.Rows[0].ucBPM      = g.bpm;
	s.Rows[0].cFillMel[0] = mB;
	s.Rows[0].cFillMel[3] = mP;
	s.Rows[0].cFillDrum   = dBreak;

	// Row 2: BASS IN — Bass + Stab + Intro Drum
	s.Rows[1].cMelPat[0] = mB;
	s.Rows[1].cMelPat[1] = mS;
	s.Rows[1].cDrumPat   = dIntro;
	s.Rows[1].ucReps     = 2;
	s.Rows[1].cFillMel[3] = mP;
	s.Rows[1].cFillDrum   = dBreak;

	// Row 3: GROOVE — Bass + Stab + Pad + Main Drum
	s8 dFillGroove = (idx == 4u) ? dPeak : dBreak; // Electro 808 peak has 3-tom walkdown
	s.Rows[2].cMelPat[0] = mB;
	s.Rows[2].cMelPat[1] = mS;
	s.Rows[2].cMelPat[3] = mP;
	s.Rows[2].cDrumPat   = dMain;
	s.Rows[2].ucReps     = 4;
	s.Rows[2].cFillMel[2] = mL;
	s.Rows[2].cFillMel[3] = mP;
	s.Rows[2].cFillDrum   = dFillGroove;

	// Row 4: HOOK / LIFT — Bass + Stab + Lead + Main Drum
	s.Rows[3].cMelPat[0] = mB;
	s.Rows[3].cMelPat[1] = mS;
	s.Rows[3].cMelPat[2] = mL;
	s.Rows[3].cDrumPat   = dMain;
	s.Rows[3].ucReps     = 2;
	s.Rows[3].cTranspose = g.liftTr;
	s.Rows[3].cFillMel[3] = mP;
	s.Rows[3].cFillDrum   = dBreak;

	// Row 5: BREAKDOWN — Stab + Lead + Pad + Break Drum (Bass muted)
	s.Rows[4].cMelPat[0] = mB;
	s.Rows[4].cMelPat[1] = mS;
	s.Rows[4].cMelPat[2] = mL;
	s.Rows[4].cMelPat[3] = mP;
	s.Rows[4].cDrumPat   = dBreak;
	s.Rows[4].ucReps     = 2;
	s.Rows[4].cTranspose = g.brkTr;
	s.Rows[4].ucMuteMask = SONG_MUTE_P1;
	s.Rows[4].cFillMel[3] = mP;
	s.Rows[4].cFillDrum   = -1; // AUTO FILL adds tom walkdown + snare ratchet crescendo

	// Row 6: BUILD — Bass + Stab + Pad + Break Drum (w/ end build)
	s.Rows[5].cMelPat[0] = mB;
	s.Rows[5].cMelPat[1] = mS;
	s.Rows[5].cMelPat[3] = mP;
	s.Rows[5].cDrumPat   = dBreak;
	s.Rows[5].ucReps     = 2;
	s.Rows[5].cFillMel[2] = mL;
	s.Rows[5].cFillMel[3] = mP;
	s.Rows[5].cFillDrum   = -1; // AUTO FILL ascending snare/tom build into Drop

	// Row 7: DROP PEAK — All 4 melodic parts + Peak Drum
	s.Rows[6].cMelPat[0] = mB;
	s.Rows[6].cMelPat[1] = mS;
	s.Rows[6].cMelPat[2] = mL;
	s.Rows[6].cMelPat[3] = mP;
	s.Rows[6].cDrumPat   = dPeak;
	s.Rows[6].ucReps     = 4;
	s.Rows[6].cFillMel[3] = mP;
	s.Rows[6].cFillDrum   = (idx == 4u) ? (s8) -1 : dBreak;

	// Row 8: DJ OUTRO — Bass + Intro Drum before looping back to Row 1
	s.Rows[7].cMelPat[0] = mB;
	s.Rows[7].cDrumPat   = dIntro;
	s.Rows[7].ucReps     = 2;
	s.Rows[7].cFillMel[1] = mS;
	s.Rows[7].cFillDrum   = dBreak;
}

void CSongEngine::InitGenreSongs (TSong *pLib)
{
	if (!pLib) return;
	for (unsigned i = 0; i < SONG_LIB_PRESET_COUNT; i++)
		BuildGenreSong (pLib[i], i);
}

void CSongEngine::ConvertV6 (const TSongV6 &in, TSong &out)
{
	memset (&out, 0, sizeof (TSong));
	out.ucUsed       = in.ucUsed;
	out.ucRowCount   = in.ucRowCount;
	out.ucHasPatches = in.ucHasPatches;
	out.ucRollSpeed  = in.ucRollSpeed;
	memcpy (out.ucPartEnabled, in.ucPartEnabled, 4);
	memcpy (out.ucPartBank,    in.ucPartBank,    4);
	memcpy (out.ucPartSlot,    in.ucPartSlot,    4);
	memcpy (out.ucPartVol,     in.ucPartVol,     4);
	memcpy (out.Name, in.Name, sizeof (out.Name));
	for (unsigned r = 0; r < SONG_MAX_ROWS; r++)
	{
		const TSongRowV6 &s = in.Rows[r];
		TSongRow &d = out.Rows[r];
		memcpy (d.cMelPat, s.cMelPat, 4);
		d.cDrumPat   = s.cDrumPat;
		d.ucBlock    = s.ucBlock;
		d.ucReps     = s.ucReps;
		d.cTranspose = s.cTranspose;
		d.ucBPM      = s.ucBPM;
		d.ucMuteMask = s.ucMuteMask;
		for (unsigned p = 0; p < 4; p++) d.cFillMel[p] = -1;
		d.cFillDrum  = -1;
	}
}

void CSongEngine::InitDemoSong (void)
{
	BuildGenreSong (m_Song, 0); // S01: CLASSIC HOUSE
	m_nCurRow = 0;
	m_nCurRep = 0;
	m_nJumpRow = -1;
	m_nBarInRow = 0;
	m_nRowAccumUs = 0;
	m_nRollAccumUs = 0;
	m_nRollStage = 0;
	m_bRollApplied = FALSE;
	m_bRollJustPressed = FALSE;
	m_bSlipRowPending = FALSE;
	m_bReleaseDropWait = FALSE;
}

unsigned CSongEngine::AddRow (void)
{
	if (m_Song.ucRowCount >= SONG_MAX_ROWS) return m_Song.ucRowCount - 1u;
	unsigned idx = m_Song.ucRowCount++;
	TSongRow &r = m_Song.Rows[idx];
	memset (&r, 0, sizeof (r));
	for (unsigned p = 0; p < 4; p++) r.cMelPat[p] = -1;
	r.cDrumPat = -1;
	for (unsigned p = 0; p < 4; p++) r.cFillMel[p] = -1;
	r.cFillDrum = -1;
	r.ucBlock  = SONG_BLK_ALL;
	r.ucReps   = 2;
	return idx;
}

void CSongEngine::DeleteRow (unsigned nRow)
{
	if (m_Song.ucRowCount <= 1u || nRow >= m_Song.ucRowCount) return;
	for (unsigned i = nRow; i + 1u < m_Song.ucRowCount; i++)
	{
		m_Song.Rows[i] = m_Song.Rows[i + 1u];
	}
	m_Song.ucRowCount--;
	if (m_nCurRow >= m_Song.ucRowCount) m_nCurRow = m_Song.ucRowCount - 1u;
}

void CSongEngine::DuplicateRow (unsigned nRow)
{
	if (m_Song.ucRowCount >= SONG_MAX_ROWS || nRow >= m_Song.ucRowCount) return;
	for (unsigned i = m_Song.ucRowCount; i > nRow + 1u; i--)
	{
		m_Song.Rows[i] = m_Song.Rows[i - 1u];
	}
	m_Song.Rows[nRow + 1u] = m_Song.Rows[nRow];
	m_Song.ucRowCount++;
}

void CSongEngine::MoveRow (unsigned nRow, int nDir)
{
	int dst = (int) nRow + nDir;
	if (nRow >= m_Song.ucRowCount || dst < 0 || dst >= (int) m_Song.ucRowCount) return;
	TSongRow tmp = m_Song.Rows[nRow];
	m_Song.Rows[nRow] = m_Song.Rows[dst];
	m_Song.Rows[dst] = tmp;
}

void CSongEngine::SetRoll (boolean bOn)
{
	if (bOn == m_bRoll) return;
	m_bRoll = bOn;
	if (bOn)
	{
		m_bRollJustPressed = TRUE;
		m_bReleaseDropWait = FALSE;
	}
}

void CSongEngine::QueueJump (unsigned nRow)
{
	if (nRow < m_Song.ucRowCount)
		m_nJumpRow = (int) nRow;
}

void CSongEngine::NextRow (void)
{
	if (m_Song.ucRowCount == 0) return;
	unsigned base = (m_nJumpRow >= 0) ? (unsigned) m_nJumpRow : m_nCurRow;
	m_nJumpRow = (int) ((base + 1u) % m_Song.ucRowCount);
}

void CSongEngine::PrevRow (void)
{
	if (m_Song.ucRowCount == 0) return;
	unsigned base = (m_nJumpRow >= 0) ? (unsigned) m_nJumpRow : m_nCurRow;
	m_nJumpRow = (int) ((base + m_Song.ucRowCount - 1u) % m_Song.ucRowCount);
}

void CSongEngine::TriggerLiveMutePad (unsigned nBit, boolean bAnyTransportPlaying)
{
	unsigned mask = (1u << (nBit & 7u)) & 0x3Fu;
	if (m_bMuteQuant && (m_bPlaying || bAnyTransportPlaying))
	{
		m_nPendingMuteToggle ^= mask;
		m_nPendingMuteToggle &= 0x3Fu;
	}
	else
	{
		m_nLiveMuteMask ^= mask;
		m_nLiveMuteMask &= 0x3Fu;
		m_nPendingMuteToggle &= ~mask;
	}
}

void CSongEngine::SetLiveTransposeTarget (int nSemis, CArpSequencer pSeq[4], const TSeqLibEntry *pSeqLib)
{
	if (nSemis < -24) nSemis = -24;
	if (nSemis > 24)  nSemis = 24;
	if (IsRollQuantized () && m_bPlaying)
	{
		m_cPendingLiveTr = (s8) nSemis;
		m_bLiveTrPending = (m_cPendingLiveTr != m_cLiveTranspose);
	}
	else
	{
		m_cLiveTranspose = (s8) nSemis;
		m_cPendingLiveTr = (s8) nSemis;
		m_bLiveTrPending = FALSE;
		RefreshLiveTranspose (pSeq, pSeqLib);
	}
}

void CSongEngine::RefreshLiveTranspose (CArpSequencer pSeq[4], const TSeqLibEntry *pSeqLib)
{
	if (!pSeq) return;
	if (m_bPlaying && m_nCurRow < m_Song.ucRowCount && pSeqLib)
	{
		const TSongRow &r = m_Song.Rows[m_nCurRow];
		for (unsigned p = 0; p < 4; p++)
		{
			s8 pat = (m_bFillApplied && r.cFillMel[p] >= 0) ? r.cFillMel[p] : r.cMelPat[p];
			if (pat >= 0 && (unsigned) pat < SEQ_LIB_TOTAL_COUNT && pSeqLib[(unsigned) pat].ucUsed)
			{
				int bn = (int) pSeqLib[(unsigned) pat].ucBaseNote + (int) r.cTranspose + (int) m_cLiveTranspose;
				if (bn < 0) bn = 0;
				if (bn > 127) bn = 127;
				pSeq[p].SetBaseNote ((u8) bn);
			}
		}
	}
	else
	{
		int bn = 48 + (int) m_cLiveTranspose;
		if (bn < 0) bn = 0;
		if (bn > 127) bn = 127;
		for (unsigned p = 0; p < 4; p++) pSeq[p].SetBaseNote ((u8) bn);
	}
}

void CSongEngine::ResetLivePerfState (CArpSequencer pSeq[4], CDrumEngine &Drums, const TSeqLibEntry *pSeqLib)
{
	m_bResetFXArmed = FALSE;
	m_bResetFXFired = FALSE;
	m_nPendingMuteToggle = 0u;
	m_cLiveTranspose = 0;
	m_cPendingLiveTr = 0;
	m_bLiveTrPending = FALSE;
	m_nLiveMuteMask = (m_bPlaying && m_nCurRow < m_Song.ucRowCount)
		? (m_Song.Rows[m_nCurRow].ucMuteMask & 0x1Fu)
		: 0u;
	Drums.SetMuteBD (FALSE);
	RefreshLiveTranspose (pSeq, pSeqLib);
}

unsigned CSongEngine::GetCurrentBeat (unsigned nBPM, const CArpSequencer pSeq[4], const CDrumEngine &Drums) const
{
	if (m_bPlaying)
	{
		unsigned nBeatUs = EssenceStepUs (nBPM ? nBPM : 120u, 2u) * 4u;
		return nBeatUs ? ((m_nRowAccumUs / nBeatUs) & 3u) : 0u;
	}
	if (Drums.IsPlaying ()) return (Drums.GetCurrentStep () / 4u) & 3u;
	if (pSeq)
	{
		for (unsigned p = 0; p < 4; p++)
			if (pSeq[p].IsPlaying ()) return (pSeq[p].GetCurrentStep () / 4u) & 3u;
	}
	return 0u;
}

void CSongEngine::UpdateAllEngines (unsigned nUs, CArpSequencer pSeq[4], CDrumEngine &Drums, sy_synth *pSynths[4])
{
	for (unsigned p = 0; p < 4; p++)
	{
		pSeq[p].Update (pSynths ? pSynths[p] : 0, nUs);
	}
	Drums.Update (nUs);
}

void CSongEngine::AdvanceSlipClock (unsigned nUs, unsigned nBarUs)
{
	unsigned nBeatUs = nBarUs >> 2;
	unsigned prevBeat = nBeatUs ? (m_nRowAccumUs / nBeatUs) : 0u;
	m_nRowAccumUs += nUs;
	unsigned curBeat = nBeatUs ? (m_nRowAccumUs / nBeatUs) : 0u;
	if (m_bResetFXArmed && curBeat != prevBeat)
	{
		m_bResetFXArmed = FALSE;
		m_bResetFXFired = TRUE;
	}
	while (m_nRowAccumUs >= nBarUs)
	{
		m_nRowAccumUs -= nBarUs;
		m_nBarInRow++;
		if (m_bResetFXArmed)
		{
			m_bResetFXArmed = FALSE;
			m_bResetFXFired = TRUE;
		}
		if (m_nPendingMuteToggle != 0u)
		{
			m_nLiveMuteMask = (m_nLiveMuteMask ^ m_nPendingMuteToggle) & 0x3Fu;
			m_nPendingMuteToggle = 0u;
		}
		if (m_bLiveTrPending)
		{
			m_cLiveTranspose = m_cPendingLiveTr;
			m_bLiveTrPending = FALSE;
		}
		if (m_bPlaying && (m_bRoll || m_bRollApplied || m_bReleaseDropWait) && m_Song.ucRowCount > 0)
		{
			const TSongRow &curR = m_Song.Rows[m_nCurRow];
			if (!m_bLoopRow && curR.ucReps > 0 && !m_bSlipRowPending)
			{
				m_nCurRep++;
				if (m_nCurRep >= curR.ucReps)
				{
					m_nCurRep = 0;
					m_bSlipRowPending = TRUE;
					m_nSlipNextRow = (m_nCurRow + 1u) % m_Song.ucRowCount;
				}
			}
		}
	}
}

void CSongEngine::ApplyFillLoad (unsigned nRow, CArpSequencer pSeq[4], CDrumEngine &Drums,
				 const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
				 unsigned nBPM, boolean bFill, boolean bSync, unsigned nRowTotalUs,
				 sy_synth *pSynths[4])
{
	if (nRow >= m_Song.ucRowCount) return;
	const TSongRow &r = m_Song.Rows[nRow];
	unsigned sliceLen = (r.ucBlock == SONG_BLK_ALL) ? 0u : 16u;
	unsigned sliceOff = (r.ucBlock >= 1u && r.ucBlock <= 4u) ? ((unsigned) (r.ucBlock - 1u) * 16u) : 0u;

	for (unsigned p = 0; p < 4; p++)
	{
		boolean bRowOK = pSeqLib && r.cMelPat[p] >= 0 && (unsigned) r.cMelPat[p] < SEQ_LIB_TOTAL_COUNT &&
				 pSeqLib[(unsigned) r.cMelPat[p]].ucUsed;
		boolean bFillOK = pSeqLib && r.cFillMel[p] >= 0 && (unsigned) r.cFillMel[p] < SEQ_LIB_TOTAL_COUNT &&
				  pSeqLib[(unsigned) r.cFillMel[p]].ucUsed;
		boolean bAudible = (m_nLiveMuteMask & (1u << p)) == 0;
		if (bFill)
		{
			if (bFillOK)
			{
				pSeq[p].SetFillAuto (FALSE);
				const TSeqLibEntry &e = pSeqLib[(unsigned) r.cFillMel[p]];
				int bn = (int) e.ucBaseNote + (int) r.cTranspose + (int) m_cLiveTranspose;
				if (bn < 0) bn = 0;
				if (bn > 127) bn = 127;
				pSeq[p].LoadSliceAndSync (e, sliceOff, sliceLen, nBPM, (u8) bn, bSync ? FALSE : bAudible);
				if (bSync && bAudible) pSeq[p].SyncPlayInPhase (pSynths ? pSynths[p] : 0, TRUE, nRowTotalUs);
			}
			else if (bRowOK)
			{
				pSeq[p].SetFillAuto (TRUE);
			}
			else
			{
				pSeq[p].SetFillAuto (FALSE);
			}
		}
		else
		{
			pSeq[p].SetFillAuto (FALSE);
			if (bFillOK)
			{
				if (bRowOK)
				{
					const TSeqLibEntry &e = pSeqLib[(unsigned) r.cMelPat[p]];
					int bn = (int) e.ucBaseNote + (int) r.cTranspose + (int) m_cLiveTranspose;
					if (bn < 0) bn = 0;
					if (bn > 127) bn = 127;
					pSeq[p].LoadSliceAndSync (e, sliceOff, sliceLen, nBPM, (u8) bn, bSync ? FALSE : bAudible);
					if (bSync && bAudible) pSeq[p].SyncPlayInPhase (pSynths ? pSynths[p] : 0, TRUE, nRowTotalUs);
				}
				else
				{
					pSeq[p].SetPlaying (FALSE, pSynths ? pSynths[p] : 0);
				}
			}
		}
	}

	boolean bDrumRowOK = pDrumLib && r.cDrumPat >= 0 && (unsigned) r.cDrumPat < DR_LIB_TOTAL_COUNT &&
			     pDrumLib[(unsigned) r.cDrumPat].ucUsed;
	boolean bDFillOK = pDrumLib && r.cFillDrum >= 0 && (unsigned) r.cFillDrum < DR_LIB_TOTAL_COUNT &&
			   pDrumLib[(unsigned) r.cFillDrum].ucUsed;
	boolean bDAudible = (m_nLiveMuteMask & SONG_MUTE_DRUM) == 0;
	if (bFill)
	{
		if (bDFillOK)
		{
			Drums.SetFillAuto (FALSE);
			Drums.LoadSliceAndSync (pDrumLib[(unsigned) r.cFillDrum], sliceOff, sliceLen, nBPM, bSync ? FALSE : bDAudible);
			if (bSync && bDAudible) Drums.SyncPlayInPhase (TRUE, nRowTotalUs);
		}
		else if (bDrumRowOK)
		{
			Drums.SetFillAuto (TRUE);
		}
		else
		{
			Drums.SetFillAuto (FALSE);
		}
	}
	else
	{
		Drums.SetFillAuto (FALSE);
		if (bDFillOK)
		{
			if (bDrumRowOK)
			{
				Drums.LoadSliceAndSync (pDrumLib[(unsigned) r.cDrumPat], sliceOff, sliceLen, nBPM, bSync ? FALSE : bDAudible);
				if (bSync && bDAudible) Drums.SyncPlayInPhase (TRUE, nRowTotalUs);
			}
			else
			{
				Drums.SetPlaying (FALSE);
			}
		}
	}
}

void CSongEngine::ApplyRow (unsigned nRow, CArpSequencer pSeq[4], CDrumEngine &Drums,
			    const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
			    unsigned &inoutBPM, unsigned nInitialElapsedUs, sy_synth *pSynths[4])
{
	if (nRow >= m_Song.ucRowCount) return;
	const TSongRow &r = m_Song.Rows[nRow];
	unsigned keepBD = m_nLiveMuteMask & SONG_MUTE_BD;
	m_nLiveMuteMask = (r.ucMuteMask & 0x1Fu) | keepBD;
	if (m_nPendingMuteToggle != 0u)
	{
		m_nLiveMuteMask = (m_nLiveMuteMask ^ m_nPendingMuteToggle) & 0x3Fu;
		m_nPendingMuteToggle = 0u;
	}
	if (m_bLiveTrPending)
	{
		m_cLiveTranspose = m_cPendingLiveTr;
		m_bLiveTrPending = FALSE;
	}
	Drums.SetMuteBD ((m_nLiveMuteMask & SONG_MUTE_BD) != 0);
	m_bSlipRowPending = FALSE;
	m_nBarInRow = 0;
	m_nRowAccumUs = nInitialElapsedUs;

	if (r.ucBPM >= 40 && r.ucBPM <= 240)
	{
		inoutBPM = r.ucBPM;
		m_nLastBPM = r.ucBPM;
		for (unsigned p = 0; p < 4; p++) pSeq[p].SetBPM (r.ucBPM);
		Drums.SetBPM (r.ucBPM);
	}

	unsigned sliceLen = (r.ucBlock == SONG_BLK_ALL) ? 0u : 16u;
	unsigned sliceOff = (r.ucBlock >= 1u && r.ucBlock <= 4u) ? ((unsigned) (r.ucBlock - 1u) * 16u) : 0u;

	for (unsigned p = 0; p < 4; p++)
	{
		boolean bMuted = (m_nLiveMuteMask & (1u << p)) != 0 || (r.cMelPat[p] < 0);
		if (pSeqLib && r.cMelPat[p] >= 0 && (unsigned) r.cMelPat[p] < SEQ_LIB_TOTAL_COUNT &&
		    pSeqLib[(unsigned) r.cMelPat[p]].ucUsed)
		{
			const TSeqLibEntry &e = pSeqLib[(unsigned) r.cMelPat[p]];
			int bn = (int) e.ucBaseNote + (int) r.cTranspose + (int) m_cLiveTranspose;
			if (bn < 0) bn = 0;
			if (bn > 127) bn = 127;
			pSeq[p].LoadSliceAndSync (e, sliceOff, sliceLen, inoutBPM, (u8) bn, !bMuted);
		}
		else
		{
			pSeq[p].SetPlaying (FALSE, pSynths ? pSynths[p] : 0);
		}
	}

	boolean bDrumMuted = (m_nLiveMuteMask & SONG_MUTE_DRUM) != 0 || (r.cDrumPat < 0);
	if (pDrumLib && r.cDrumPat >= 0 && (unsigned) r.cDrumPat < DR_LIB_TOTAL_COUNT &&
	    pDrumLib[(unsigned) r.cDrumPat].ucUsed)
	{
		Drums.LoadSliceAndSync (pDrumLib[(unsigned) r.cDrumPat], sliceOff, sliceLen, inoutBPM, !bDrumMuted);
	}
	else
	{
		Drums.SetPlaying (FALSE);
	}

	if (m_bFillApplied)
	{
		m_nFillRow = nRow;
		ApplyFillLoad (nRow, pSeq, Drums, pSeqLib, pDrumLib, inoutBPM, TRUE, FALSE, 0u, pSynths);
	}

	UpdateAllEngines (nInitialElapsedUs, pSeq, Drums, pSynths);
}

void CSongEngine::Start (CArpSequencer pSeq[4], CDrumEngine &Drums,
			 const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
			 unsigned nStartRow, sy_synth *pSynths[4])
{
	if (m_Song.ucRowCount == 0) return;
	m_bPlaying = TRUE;
	m_bRoll = FALSE;
	m_bFill = FALSE;
	m_bRollApplied = FALSE;
	m_bRollJustPressed = FALSE;
	m_bSlipRowPending = FALSE;
	m_bReleaseDropWait = FALSE;
	m_bFillApplied = FALSE;
	m_nLiveMuteMask &= ~SONG_MUTE_BD;
	m_nPendingMuteToggle = 0u;
	m_bResetFXArmed = FALSE;
	m_bResetFXFired = FALSE;
	Drums.SetMuteBD (FALSE);
	m_nRollStage = 0;
	m_nRollAccumUs = 0;
	m_nCurRow = (nStartRow < m_Song.ucRowCount) ? nStartRow : 0u;
	m_nCurRep = 0;
	m_nBarInRow = 0;
	m_nJumpRow = -1;
	unsigned bpm = pSeq[0].GetBPM ();
	m_nLastBPM = bpm ? bpm : 120u;
	ApplyRow (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, bpm, 0u, pSynths);
}

void CSongEngine::Stop (CArpSequencer pSeq[4], CDrumEngine &Drums, sy_synth *pSynths[4])
{
	m_bPlaying = FALSE;
	m_bRoll = FALSE;
	m_bFill = FALSE;
	m_bRollApplied = FALSE;
	m_bRollJustPressed = FALSE;
	m_bSlipRowPending = FALSE;
	m_bReleaseDropWait = FALSE;
	m_bFillApplied = FALSE;
	m_nPendingMuteToggle = 0u;
	m_bResetFXArmed = FALSE;
	m_bResetFXFired = FALSE;
	m_nRollStage = 0;
	m_nRollAccumUs = 0;
	m_nRowAccumUs = 0;
	m_nBarInRow = 0;
	m_nJumpRow = -1;
	for (unsigned p = 0; p < 4; p++)
	{
		pSeq[p].SetFillAuto (FALSE);
		pSeq[p].SetPlaying (FALSE, pSynths ? pSynths[p] : 0);
	}
	Drums.SetMuteBD (FALSE);
	Drums.SetFillAuto (FALSE);
	Drums.SetPlaying (FALSE);
}

void CSongEngine::Update (unsigned nDeltaUs, CArpSequencer pSeq[4], CDrumEngine &Drums,
			  const TSeqLibEntry *pSeqLib, const TDrumPattern *pDrumLib,
			  unsigned &inoutBPM, sy_synth *pSynths[4])
{
	boolean bAnyStandalone = Drums.IsPlaying ();
	for (unsigned p = 0; p < 4; p++)
	{
		if (pSeq[p].IsPlaying ()) bAnyStandalone = TRUE;
	}
	if (!m_bPlaying && !bAnyStandalone)
	{
		if (m_bRollApplied)
		{
			for (unsigned p = 0; p < 4; p++)
				pSeq[p].DisengageRollToSlip (pSynths ? pSynths[p] : 0, 0u);
			Drums.DisengageRollToSlip (0u);
			m_bRollApplied = FALSE;
		}
		m_bRollJustPressed = FALSE;
		m_bReleaseDropWait = FALSE;
		m_nRollStage = 0;
		m_nRollAccumUs = 0;
		m_nRowAccumUs = 0;
		m_nBarInRow = 0;
		return;
	}

	unsigned bpm = inoutBPM ? inoutBPM : (m_bPlaying ? 120u : (Drums.IsPlaying () ? Drums.GetBPM () : pSeq[0].GetBPM ()));
	if (bpm < 40u) bpm = 40u;
	if (bpm > 240u) bpm = 240u;
	if (m_nLastBPM != bpm)
	{
		unsigned oldQ = EssenceQuantUs (m_nLastBPM ? m_nLastBPM : bpm);
		unsigned newQ = EssenceQuantUs (bpm);
		if (oldQ > 0u)
		{
			m_nRowAccumUs  = (unsigned) (((u64) m_nRowAccumUs  * newQ) / oldQ);
			m_nRollAccumUs = (unsigned) (((u64) m_nRollAccumUs * newQ) / oldQ);
		}
		m_nLastBPM = bpm;
	}
	if (m_bPlaying)
	{
		for (unsigned p = 0; p < 4; p++) pSeq[p].SetBPM (bpm);
		Drums.SetBPM (bpm);
	}

	unsigned n16Us   = EssenceStepUs (bpm, 2u);
	unsigned nBeatUs = n16Us * 4u;
	unsigned nBarUs  = n16Us * 16u;

	// Sync live Kick Kill flag every tick (works in both Song & standalone Drum mode)
	Drums.SetMuteBD ((m_nLiveMuteMask & SONG_MUTE_BD) != 0);

	// Live Mute sync in phase (also locks into active Roll Window if unmuted mid-roll)
	if (m_bPlaying && m_Song.ucRowCount > 0)
	{
		const TSongRow &curR = m_Song.Rows[m_nCurRow];
		unsigned nRowTotalUs = m_nBarInRow * nBarUs + (m_nRowAccumUs % nBarUs);
		for (unsigned p = 0; p < 4; p++)
		{
			s8 activePat = (m_bFillApplied && curR.cFillMel[p] >= 0) ? curR.cFillMel[p] : curR.cMelPat[p];
			boolean bMuted = (m_nLiveMuteMask & (1u << p)) != 0 || (activePat < 0);
			if (pSeq[p].IsPlaying () == bMuted)
			{
				pSeq[p].SyncPlayInPhase (pSynths ? pSynths[p] : 0, !bMuted, nRowTotalUs);
				if (!bMuted && m_bRollApplied)
				{
					unsigned winLen = (m_nRollStage == 0u) ? 4u : ((m_nRollStage == 1u) ? 2u : 1u);
					unsigned rollDiv = (m_nRollStage >= 3u) ? 3u : 2u;
					unsigned winUs = EssenceStepUs (bpm, rollDiv) * winLen;
					pSeq[p].EngageRollInPhase (m_nRollAnchorSeq[p], winLen, rollDiv, m_nRollAccumUs % winUs);
				}
			}
		}
		s8 activeDrumPat = (m_bFillApplied && curR.cFillDrum >= 0) ? curR.cFillDrum : curR.cDrumPat;
		boolean bDrumMuted = (m_nLiveMuteMask & SONG_MUTE_DRUM) != 0 || (activeDrumPat < 0);
		if (Drums.IsPlaying () == bDrumMuted)
		{
			Drums.SyncPlayInPhase (!bDrumMuted, nRowTotalUs);
			if (!bDrumMuted && m_bRollApplied)
			{
				unsigned winLen = (m_nRollStage == 0u) ? 4u : ((m_nRollStage == 1u) ? 2u : 1u);
				unsigned rollDiv = (m_nRollStage >= 3u) ? 3u : 2u;
				unsigned winUs = EssenceStepUs (bpm, rollDiv) * winLen;
				Drums.EngageRollInPhase (m_nRollAnchorDrum, winLen, rollDiv, m_nRollAccumUs % winUs);
			}
		}
	}

	// True Pro-DJ Slip Roll (1/4 -> 1/8 -> 1/16 -> 1/32, non-destructive beat-anchored window)
	if (m_bRoll)
	{
		boolean bJustPressed = m_bRollJustPressed;
		m_bRollJustPressed = FALSE;

		if (!m_bRollApplied)
		{
			if (!IsRollQuantized ())
			{
				for (unsigned p = 0; p < 4; p++) m_nRollAnchorSeq[p] = pSeq[p].GetCurrentStep ();
				m_nRollAnchorDrum = Drums.GetCurrentStep ();
				AdvanceSlipClock (nDeltaUs, nBarUs);
				m_bRollApplied = TRUE;
				m_nRollStage = 0u;
				m_nRollAccumUs = nDeltaUs;
				for (unsigned p = 0; p < 4; p++)
					pSeq[p].StartRollStage (pSynths ? pSynths[p] : 0, m_nRollAnchorSeq[p], 4u, 2u, nDeltaUs);
				Drums.StartRollStage (m_nRollAnchorDrum, 4u, 2u, nDeltaUs);
				return;
			}

			unsigned beatPos = m_nRowAccumUs % nBeatUs;
			if (bJustPressed && beatPos <= ((n16Us * 5u) >> 3))
			{
				// Retroactive flam-free capture of the beat that just occurred
				for (unsigned p = 0; p < 4; p++)
				{
					unsigned len = pSeq[p].GetLength ();
					unsigned cur = pSeq[p].GetCurrentStep ();
					m_nRollAnchorSeq[p] = (pSeq[p].GetDivision () == 2u && len >= 4u) ? (cur & ~3u) : cur;
					pSeq[p].EngageRollInPhase (m_nRollAnchorSeq[p], 4u, 2u, beatPos);
				}
				unsigned dLen = Drums.GetLength ();
				unsigned dCur = Drums.GetCurrentStep ();
				m_nRollAnchorDrum = (Drums.GetDivision () == 2u && dLen >= 4u) ? (dCur & ~3u) : dCur;
				Drums.EngageRollInPhase (m_nRollAnchorDrum, 4u, 2u, beatPos);

				AdvanceSlipClock (nDeltaUs, nBarUs);
				m_bRollApplied = TRUE;
				m_nRollStage = 0u;
				m_nRollAccumUs = beatPos + nDeltaUs;
				UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
				return;
			}

			unsigned toNextBeat = nBeatUs - beatPos;
			if (nDeltaUs < toNextBeat)
			{
				AdvanceSlipClock (nDeltaUs, nBarUs);
				UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
				return;
			}

			// Exact beat boundary reached within this delta: split before/after
			unsigned usBefore = toNextBeat;
			unsigned usAfter = nDeltaUs - usBefore;
			if (usBefore > 1u) UpdateAllEngines (usBefore - 1u, pSeq, Drums, pSynths);
			AdvanceSlipClock (usBefore, nBarUs);

			unsigned nBeatTotalUs = m_nBarInRow * nBarUs + (m_nRowAccumUs % nBarUs);
			for (unsigned p = 0; p < 4; p++)
			{
				unsigned len = pSeq[p].GetLength () ? pSeq[p].GetLength () : 16u;
				unsigned stepUs = EssenceStepUs (bpm, pSeq[p].GetDivision ());
				m_nRollAnchorSeq[p] = (nBeatTotalUs / stepUs) % len;
			}
			{
				unsigned dLen = Drums.GetLength () ? Drums.GetLength () : 16u;
				unsigned dStepUs = EssenceStepUs (bpm, Drums.GetDivision ());
				m_nRollAnchorDrum = (nBeatTotalUs / dStepUs) % dLen;
			}
			AdvanceSlipClock (usAfter, nBarUs);
			m_bRollApplied = TRUE;
			m_nRollStage = 0u;
			m_nRollAccumUs = usAfter;
			for (unsigned p = 0; p < 4; p++)
				pSeq[p].StartRollStage (pSynths ? pSynths[p] : 0, m_nRollAnchorSeq[p], 4u, 2u, usAfter);
			Drums.StartRollStage (m_nRollAnchorDrum, 4u, 2u, usAfter);
			return;
		}

		// Already rolling: advance Slip Clock & check stage progression
		AdvanceSlipClock (nDeltaUs, nBarUs);
		static const unsigned s_RollSteps[4] = { 32u, 16u, 8u, 4u };
		unsigned nStageUs = n16Us * s_RollSteps[m_Song.ucRollSpeed & 3u];
		if (m_nRollStage < 3u && m_nRollAccumUs + nDeltaUs >= nStageUs)
		{
			unsigned usBefore = nStageUs - m_nRollAccumUs;
			unsigned usAfter = nDeltaUs - usBefore;
			if (usBefore > 1u) UpdateAllEngines (usBefore - 1u, pSeq, Drums, pSynths);
			m_nRollStage++;
			m_nRollAccumUs = usAfter;
			unsigned winLen = (m_nRollStage == 1u) ? 2u : 1u;
			unsigned rollDiv = (m_nRollStage == 3u) ? 3u : 2u;
			for (unsigned p = 0; p < 4; p++)
				pSeq[p].StartRollStage (pSynths ? pSynths[p] : 0, m_nRollAnchorSeq[p], winLen, rollDiv, usAfter);
			Drums.StartRollStage (m_nRollAnchorDrum, winLen, rollDiv, usAfter);
		}
		else
		{
			m_nRollAccumUs += nDeltaUs;
			while (m_nRollAccumUs >= nStageUs) m_nRollAccumUs -= nStageUs;
			UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
		}
		return;
	}
	else if (m_bRollApplied)
	{
		m_bRollJustPressed = FALSE;
		static const unsigned s_RollSteps[4] = { 32u, 16u, 8u, 4u };
		unsigned nStageUs = n16Us * s_RollSteps[m_Song.ucRollSpeed & 3u];
		unsigned toStageEnd = (m_nRollAccumUs < nStageUs) ? (nStageUs - m_nRollAccumUs) : 0u;
		if (nDeltaUs < toStageEnd)
		{
			// Finish current Roll stage (1/4, 1/8, 1/16, or 1/32) without advancing to the next
			m_bReleaseDropWait = TRUE;
			AdvanceSlipClock (nDeltaUs, nBarUs);
			m_nRollAccumUs += nDeltaUs;
			UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
			return;
		}

		// Current Roll stage completed at exact boundary: split before/after
		unsigned usBefore = toStageEnd;
		unsigned usAfter = nDeltaUs - usBefore;
		if (usBefore > 1u) UpdateAllEngines (usBefore - 1u, pSeq, Drums, pSynths);
		AdvanceSlipClock (usBefore, nBarUs);
		m_bReleaseDropWait = FALSE;
		m_bRollApplied = FALSE;
		m_nRollStage = 0u;
		m_nRollAccumUs = 0u;

		// Preselected section jump takes priority on exact stage boundary
		if (m_bPlaying && m_nJumpRow >= 0)
		{
			m_bSlipRowPending = FALSE;
			m_nCurRow = (unsigned) m_nJumpRow;
			m_nCurRep = 0;
			m_nJumpRow = -1;
			ApplyRow (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, inoutBPM, usAfter, pSynths);
			return;
		}

		// Normal Slip Release: resume seamlessly on the background Slip Timeline
		if (m_bPlaying && m_bSlipRowPending && m_Song.ucRowCount > 0)
		{
			m_nCurRow = m_nSlipNextRow % m_Song.ucRowCount;
			m_nCurRep = 0;
			m_bSlipRowPending = FALSE;
			unsigned nTargetRowUs = m_nRowAccumUs;
			if (nTargetRowUs < n16Us)
			{
				ApplyRow (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, inoutBPM, nTargetRowUs + usAfter, pSynths);
			}
			else
			{
				// Mid-bar slip landing into next row: load slices & sync phase
				const TSongRow &nr = m_Song.Rows[m_nCurRow];
				unsigned keepBD = m_nLiveMuteMask & SONG_MUTE_BD;
				m_nLiveMuteMask = (nr.ucMuteMask & 0x1Fu) | keepBD;
				if (m_nPendingMuteToggle != 0u)
				{
					m_nLiveMuteMask = (m_nLiveMuteMask ^ m_nPendingMuteToggle) & 0x3Fu;
					m_nPendingMuteToggle = 0u;
				}
				if (m_bLiveTrPending)
				{
					m_cLiveTranspose = m_cPendingLiveTr;
					m_bLiveTrPending = FALSE;
				}
				Drums.SetMuteBD ((m_nLiveMuteMask & SONG_MUTE_BD) != 0);
				m_nBarInRow = 0;
				if (nr.ucBPM >= 40 && nr.ucBPM <= 240)
				{
					inoutBPM = nr.ucBPM;
					m_nLastBPM = nr.ucBPM;
					for (unsigned p = 0; p < 4; p++) pSeq[p].SetBPM (nr.ucBPM);
					Drums.SetBPM (nr.ucBPM);
				}
				unsigned sliceLen = (nr.ucBlock == SONG_BLK_ALL) ? 0u : 16u;
				unsigned sliceOff = (nr.ucBlock >= 1u && nr.ucBlock <= 4u) ? ((unsigned) (nr.ucBlock - 1u) * 16u) : 0u;
				for (unsigned p = 0; p < 4; p++)
				{
					boolean bMuted = (m_nLiveMuteMask & (1u << p)) != 0 || (nr.cMelPat[p] < 0);
					if (pSeqLib && nr.cMelPat[p] >= 0 && (unsigned) nr.cMelPat[p] < SEQ_LIB_TOTAL_COUNT &&
					    pSeqLib[(unsigned) nr.cMelPat[p]].ucUsed)
					{
						const TSeqLibEntry &e = pSeqLib[(unsigned) nr.cMelPat[p]];
						int bn = (int) e.ucBaseNote + (int) nr.cTranspose + (int) m_cLiveTranspose;
						if (bn < 0) bn = 0;
						if (bn > 127) bn = 127;
						pSeq[p].LoadSliceAndSync (e, sliceOff, sliceLen, inoutBPM, (u8) bn, FALSE);
						if (!bMuted)
						{
							pSeq[p].SyncPlayInPhase (pSynths ? pSynths[p] : 0, TRUE, nTargetRowUs);
							pSeq[p].DisengageRollToSlip (pSynths ? pSynths[p] : 0, nTargetRowUs, TRUE);
						}
					}
					else
					{
						pSeq[p].SetPlaying (FALSE, pSynths ? pSynths[p] : 0);
					}
				}
				boolean bDrumMuted = (m_nLiveMuteMask & SONG_MUTE_DRUM) != 0 || (nr.cDrumPat < 0);
				if (pDrumLib && nr.cDrumPat >= 0 && (unsigned) nr.cDrumPat < DR_LIB_TOTAL_COUNT &&
				    pDrumLib[(unsigned) nr.cDrumPat].ucUsed)
				{
					Drums.LoadSliceAndSync (pDrumLib[(unsigned) nr.cDrumPat], sliceOff, sliceLen, inoutBPM, FALSE);
					if (!bDrumMuted)
					{
						Drums.SyncPlayInPhase (TRUE, nTargetRowUs);
						Drums.DisengageRollToSlip (nTargetRowUs, TRUE);
					}
				}
				else
				{
					Drums.SetPlaying (FALSE);
				}
				if (usAfter > 0u)
				{
					AdvanceSlipClock (usAfter, nBarUs);
					UpdateAllEngines (usAfter, pSeq, Drums, pSynths);
				}
			}
		}
		else
		{
			unsigned nRowTotalUs = m_nBarInRow * nBarUs + m_nRowAccumUs;
			for (unsigned p = 0; p < 4; p++)
				pSeq[p].DisengageRollToSlip (pSynths ? pSynths[p] : 0, nRowTotalUs, TRUE);
			Drums.DisengageRollToSlip (nRowTotalUs, TRUE);
			if (usAfter > 0u)
			{
				AdvanceSlipClock (usAfter, nBarUs);
				UpdateAllEngines (usAfter, pSeq, Drums, pSynths);
			}
		}
		return;
	}

	m_bRollJustPressed = FALSE;
	if (!m_bPlaying)
	{
		// Standalone SEQ / DRUM SEQ mode
		AdvanceSlipClock (nDeltaUs, nBarUs);
		UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
		return;
	}

	// Normal Song Mode bar progression with exact sub-interval splitting
	// FILL: momentary variation held while pressed (beat-quantized in QNT mode)
	if (m_bFillApplied && m_bFill && m_nFillRow != m_nCurRow && m_Song.ucRowCount > 0)
	{
		// Row changed through a path that does not reload fill (e.g. slip landing): re-apply in phase
		m_nFillRow = m_nCurRow;
		ApplyFillLoad (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, bpm, TRUE, TRUE,
			       m_nBarInRow * nBarUs + m_nRowAccumUs, pSynths);
	}
	if (m_bFill != m_bFillApplied && m_Song.ucRowCount > 0)
	{
		boolean bQnt = IsRollQuantized ();
		unsigned beatPos = m_nRowAccumUs % nBeatUs;
		unsigned toNext = nBeatUs - beatPos;
		if (!bQnt || nDeltaUs >= toNext)
		{
			// Stop 1 us short of the beat so the new pattern fires the beat step itself
			unsigned before = bQnt ? (toNext - 1u) : 0u;
			if (before > 0u)
			{
				m_nRowAccumUs += before;
				UpdateAllEngines (before, pSeq, Drums, pSynths);
			}
			ApplyFillLoad (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, bpm, m_bFill, TRUE,
				       m_nBarInRow * nBarUs + m_nRowAccumUs, pSynths);
			m_bFillApplied = m_bFill;
			m_nFillRow = m_nCurRow;
			nDeltaUs -= before;
		}
	}

	// Normal Song Mode bar progression with exact sub-interval splitting
	if (m_nRowAccumUs + nDeltaUs < nBarUs)
	{
		unsigned prevBeat = nBeatUs ? (m_nRowAccumUs / nBeatUs) : 0u;
		m_nRowAccumUs += nDeltaUs;
		unsigned curBeat = nBeatUs ? (m_nRowAccumUs / nBeatUs) : 0u;
		if (m_bResetFXArmed && curBeat != prevBeat)
		{
			m_bResetFXArmed = FALSE;
			m_bResetFXFired = TRUE;
		}
		UpdateAllEngines (nDeltaUs, pSeq, Drums, pSynths);
		return;
	}

	unsigned usBefore = (m_nRowAccumUs < nBarUs) ? (nBarUs - m_nRowAccumUs) : 0u;
	unsigned usAfter = nDeltaUs - usBefore;
	m_nRowAccumUs = usAfter;

	if (m_bResetFXArmed)
	{
		m_bResetFXArmed = FALSE;
		m_bResetFXFired = TRUE;
	}

	// Quantized jump takes priority at bar boundary
	if (m_nJumpRow >= 0)
	{
		if (usBefore > 1u) UpdateAllEngines (usBefore - 1u, pSeq, Drums, pSynths);
		m_nCurRow = (unsigned) m_nJumpRow;
		m_nCurRep = 0;
		m_nJumpRow = -1;
		ApplyRow (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, inoutBPM, usAfter, pSynths);
		return;
	}

	const TSongRow &curR = m_Song.Rows[m_nCurRow];
	if (m_bLoopRow || curR.ucReps == 0)
	{
		if (usBefore > 0u) UpdateAllEngines (usBefore, pSeq, Drums, pSynths);
		m_nBarInRow++;
		if (m_nPendingMuteToggle != 0u)
		{
			m_nLiveMuteMask = (m_nLiveMuteMask ^ m_nPendingMuteToggle) & 0x3Fu;
			m_nPendingMuteToggle = 0u;
			Drums.SetMuteBD ((m_nLiveMuteMask & SONG_MUTE_BD) != 0);
		}
		if (m_bLiveTrPending)
		{
			m_cLiveTranspose = m_cPendingLiveTr;
			m_bLiveTrPending = FALSE;
			RefreshLiveTranspose (pSeq, pSeqLib);
		}
		if (usAfter > 0u) UpdateAllEngines (usAfter, pSeq, Drums, pSynths);
		return;
	}

	m_nCurRep++;
	if (m_nCurRep >= curR.ucReps)
	{
		if (usBefore > 1u) UpdateAllEngines (usBefore - 1u, pSeq, Drums, pSynths);
		m_nCurRep = 0;
		m_nCurRow = (m_nCurRow + 1u) % m_Song.ucRowCount;
		ApplyRow (m_nCurRow, pSeq, Drums, pSeqLib, pDrumLib, inoutBPM, usAfter, pSynths);
	}
	else
	{
		if (usBefore > 0u) UpdateAllEngines (usBefore, pSeq, Drums, pSynths);
		m_nBarInRow++;
		if (m_nPendingMuteToggle != 0u)
		{
			m_nLiveMuteMask = (m_nLiveMuteMask ^ m_nPendingMuteToggle) & 0x3Fu;
			m_nPendingMuteToggle = 0u;
			Drums.SetMuteBD ((m_nLiveMuteMask & SONG_MUTE_BD) != 0);
		}
		if (m_bLiveTrPending)
		{
			m_cLiveTranspose = m_cPendingLiveTr;
			m_bLiveTrPending = FALSE;
			RefreshLiveTranspose (pSeq, pSeqLib);
		}
		if (usAfter > 0u) UpdateAllEngines (usAfter, pSeq, Drums, pSynths);
	}
}

//
// kernel.cpp - EssenceX v2.0 (4-Core Performance Engine + InfeKt-FM1 + Virus-Style 800x480 Touch UI)
//
#include "kernel.h"
#include <circle/bcm2835.h>
#include <circle/bcmpropertytags.h>
#include <circle/fs/partitionmanager.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/string.h>
#include <circle/synchronize.h>
#include <circle/util.h>
#include <circle/types.h>
#include <assert.h>

extern "C" {
#include "init_patch.h"
extern const unsigned sy_synth_size;
}
#include "banks_data.h"

#define ENGINE_RATE	48000
#define I2S_RATE	192000
#define CHUNK_SIZE	4096	// 10.67 ms DMA headroom (4 x SY_BLOCK) prevents UI redraw underruns/DAC desync

extern "C" {
struct TUSBMIDIDiag
{
	unsigned nSpeed;
	unsigned nIsSplit;
	unsigned nHubAddr;
	unsigned nEpType;
	unsigned nMaxPkt;
	unsigned nInterval;
	unsigned nUrbOK;
	unsigned nUrbEmpty;
	unsigned nUrbErr;
	unsigned nLastErr;
	unsigned nPktTotal;
	unsigned nPktRejected;
	u8       ucLastRej[4];
};
extern volatile TUSBMIDIDiag g_USBMIDIDiag;
}

static volatile unsigned s_nUSBMIDIRxMax = 0;
static volatile unsigned s_nUSBMIDIRxDrop = 0;
static volatile unsigned s_nUSBMIDISysDrop = 0;
static volatile unsigned s_nEvtQMax = 0;
static volatile unsigned s_nEvtQDrop = 0;
static volatile unsigned s_nSyEvqPause = 0;
static volatile unsigned s_nMaxChunkUs = 0;
static char s_LastStuckSnap[256] = "";

static const unsigned s_RowGPIO[4] = { 20, 16, 12, 25 };
static const unsigned s_ColGPIO[4] = {  5,  6, 13, 26 };

// ============================================================================
// CPerfWorkers - Lock-free 4-Core Audio Engine (1 synth part per Cortex-A53 core)
// ============================================================================

CPerfWorkers::CPerfWorkers (CMemorySystem *pMemorySystem)
:	CMultiCoreSupport (pMemorySystem),
	m_nMasterFPCR (0),
	m_nJobSeq (0),
	m_bStop (FALSE)
{
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		m_pSynth[p] = 0;
		m_bPartEnabled[p] = (p == 0) ? TRUE : FALSE;
		m_bPartSolo[p] = FALSE;
		m_ucPartVol[p] = 100;
		m_ucPartPan[p] = 64;
		m_ucPartOut[p] = 0;		// Default: stereo output 1-2
		m_ucPartMIDICh[p] = 0;
		m_ucPartKeyLo[p] = 0;
		m_ucPartKeyHi[p] = 127;
		m_cPartTranspose[p] = 0;
		m_bPendingPatch[p] = FALSE;
		m_nCoreCPU[p] = 0;
		m_nCoreVoices[p] = 0;
		m_nCorePeakL[p] = 0;
		m_nCorePeakR[p] = 0;
		m_nCorePolyLimitHold[p] = 0;
		m_nDoneSeq[p] = 0;
		m_bWorkerReady[p] = FALSE;
		m_nQHead[p] = 0;
		m_nQTail[p] = 0;
		m_nShedCooldown[p] = 0;
		m_nCalmBlocks[p] = 0;
		for (unsigned i = 0; i < SY_BLOCK; i++)
		{
			m_PartL[p][i] = 0.0f;
			m_PartR[p][i] = 0.0f;
		}
	}
}

boolean CPerfWorkers::InitPart (unsigned nPart)
{
	assert (sizeof (sy_synth) == sy_synth_size);
	if (sizeof (sy_synth) != sy_synth_size) return FALSE;
	if (nPart >= PERF_PARTS || m_pSynth[nPart] == 0) return FALSE;
	sy_init (m_pSynth[nPart], (float) ENGINE_RATE);
	m_pSynth[nPart]->channel = -1; // OMNI inside InfeKt; EssenceX performs per-part MIDI channel filtering
	sy_start_budget = 4; // Spread simultaneous chord onsets smoothly across 2.67 ms blocks
	return TRUE;
}

static inline boolean IsReleaseCriticalMIDI (u8 ucStatus, u8 ucD1, u8 ucD2)
{
	if (ucStatus < 0xF0u)
	{
		u8 ty = ucStatus & 0xF0u;
		if (ty == 0x80u) return TRUE;
		if (ty == 0x90u && ucD2 == 0u) return TRUE;
		if (ty == 0xB0u && (ucD1 == 64u || ucD1 == 66u || ucD1 >= 120u)) return TRUE;
		return FALSE;
	}
	return (ucStatus == 0xFCu || ucStatus == 0xFFu) ? TRUE : FALSE;
}

void CPerfWorkers::PushEvent (unsigned nPart, u8 ucType, u8 ucStatus, u8 ucData1, u8 ucData2)
{
	if (nPart >= PERF_PARTS) return;
	unsigned h = __atomic_load_n (&m_nQHead[nPart], __ATOMIC_RELAXED);
	unsigned t = __atomic_load_n (&m_nQTail[nPart], __ATOMIC_ACQUIRE);
	unsigned next = (h + 1u) & (EVT_QUEUE_SIZE - 1u);
	if (next == t)
	{
		s_nEvtQDrop++;
		return; // queue full
	}
	unsigned used = (h - t) & (EVT_QUEUE_SIZE - 1u);
	if (used > s_nEvtQMax) s_nEvtQMax = used;
	boolean bCrit = (ucType == PartEvtAllNotesOff) ||
			(ucType == PartEvtMIDI && IsReleaseCriticalMIDI (ucStatus, ucData1, ucData2));
	if (!bCrit && used >= (EVT_QUEUE_SIZE - 64u))
	{
		s_nEvtQDrop++;
		return; // reserve last 64 slots strictly for NoteOff / Sustain-up / Panic
	}
	m_EvtQ[nPart][h].ucType   = ucType;
	m_EvtQ[nPart][h].ucStatus = ucStatus;
	m_EvtQ[nPart][h].ucData1  = ucData1;
	m_EvtQ[nPart][h].ucData2  = ucData2;
	__atomic_store_n (&m_nQHead[nPart], next, __ATOMIC_RELEASE);
}

void CPerfWorkers::PushPatch (unsigned nPart, const u8 *pPatch256)
{
	if (nPart >= PERF_PARTS || pPatch256 == 0) return;
	memcpy (m_PendingPatchData[nPart], pPatch256, 256);
	__atomic_store_n (&m_bPendingPatch[nPart], TRUE, __ATOMIC_RELEASE);
}

void CPerfWorkers::DrainEvents (unsigned nPart)
{
	if (nPart >= PERF_PARTS || m_pSynth[nPart] == 0) return;
	sy_synth *pS = m_pSynth[nPart];

	if (__atomic_load_n (&m_bPendingPatch[nPart], __ATOMIC_ACQUIRE))
	{
		u8 LocalPatch[256];
		memcpy (LocalPatch, m_PendingPatchData[nPart], 256);
		__atomic_store_n (&m_bPendingPatch[nPart], FALSE, __ATOMIC_RELEASE);
		sy_load_patch (pS, LocalPatch);
		pS->max_voices = SY_MAX_VOICES;
		m_nCalmBlocks[nPart] = 0;
		m_nCorePolyLimitHold[nPart] = 0;
	}

	unsigned t = __atomic_load_n (&m_nQTail[nPart], __ATOMIC_RELAXED);
	unsigned h = __atomic_load_n (&m_nQHead[nPart], __ATOMIC_ACQUIRE);
	while (t != h)
	{
		const TPartEvt &e = m_EvtQ[nPart][t];
		if (e.ucType == PartEvtMIDI || e.ucType == PartEvtParam)
		{
			uint32_t evUsed = pS->ev_w - pS->ev_r;
			boolean bRel = (e.ucType == PartEvtMIDI) && IsReleaseCriticalMIDI (e.ucStatus, e.ucData1, e.ucData2);
			if (evUsed >= (bRel ? (uint32_t) SY_EVQ : (uint32_t) (SY_EVQ - 8u)))
			{
				s_nSyEvqPause++;
				break; // keep remaining events in m_EvtQ[512] for the next 2.67 ms audio block
			}
		}
		if (e.ucType == PartEvtMIDI)
		{
			sy_midi (pS, e.ucStatus, e.ucData1, e.ucData2);
		}
		else if (e.ucType == PartEvtParam)
		{
			sy_set_param_queued (pS, (int) e.ucStatus, (int) e.ucData1);
		}
		else if (e.ucType == PartEvtAllNotesOff)
		{
			sy_all_off (pS);
		}
		else if (e.ucType == PartEvtClock)
		{
			sy_clock (pS, e.ucStatus);
		}
		t = (t + 1) & (EVT_QUEUE_SIZE - 1);
	}
	__atomic_store_n (&m_nQTail[nPart], t, __ATOMIC_RELEASE);
}

void CPerfWorkers::RenderPart (unsigned nPart)
{
	DrainEvents (nPart);

	if (!m_bPartEnabled[nPart] || m_pSynth[nPart] == 0)
	{
		m_nCoreCPU[nPart] = 0;
		m_nCoreVoices[nPart] = 0;
		m_nCorePeakL[nPart] = 0;
		m_nCorePeakR[nPart] = 0;
		m_nCorePolyLimitHold[nPart] = 0;
		return;
	}

	unsigned t0 = CTimer::GetClockTicks ();
	sy_render (m_pSynth[nPart], m_PartL[nPart], m_PartR[nPart], 0, 0);
	unsigned dt = CTimer::GetClockTicks () - t0;

	// Compute live per-core L/R peaks for the MULTI console meters
	float fMaxL = 0.0f, fMaxR = 0.0f;
	for (unsigned k = 0; k < SY_BLOCK; k++)
	{
		float aL = (m_PartL[nPart][k] < 0.0f) ? -m_PartL[nPart][k] : m_PartL[nPart][k];
		float aR = (m_PartR[nPart][k] < 0.0f) ? -m_PartR[nPart][k] : m_PartR[nPart][k];
		if (aL > fMaxL) fMaxL = aL;
		if (aR > fMaxR) fMaxR = aR;
	}
	unsigned pL = (unsigned) (fMaxL * 100.0f); if (pL > 100) pL = 100;
	unsigned pR = (unsigned) (fMaxR * 100.0f); if (pR > 100) pR = 100;
	unsigned curL = m_nCorePeakL[nPart];
	unsigned curR = m_nCorePeakR[nPart];
	m_nCorePeakL[nPart] = (pL > curL) ? pL : (curL > 3 ? curL - 3 : 0);
	m_nCorePeakR[nPart] = (pR > curR) ? pR : (curR > 3 ? curR - 3 : 0);

	// Block budget at 48 kHz: 128 / 48000 = 2667 us
	unsigned pct = (dt * 100u) / 2667u;
	if (pct > 199) pct = 199;
	m_nCoreCPU[nPart] = (m_nCoreCPU[nPart] * 3u + pct) >> 2;

	// Proactive per-core CPU governor: smoothly fade quietest release tails / voices
	// and clamp max_voices before a core can overrun a DMA chunk
	int nActV = sy_voices_active (m_pSynth[nPart]);
	if (m_nCorePolyLimitHold[nPart] > 0u)
	{
		m_nCorePolyLimitHold[nPart]--;
	}
	if (m_nShedCooldown[nPart] > 0u)
	{
		m_nShedCooldown[nPart]--;
	}
	boolean bEmergency = (pct >= 93u);
	boolean bNormal    = (m_nShedCooldown[nPart] == 0u && (pct >= 82u || m_nCoreCPU[nPart] >= 77u));
	if (bEmergency || bNormal)
	{
		int nShed = bEmergency ? 3 : 2;
		int nFadeBlocks = bEmergency ? 1 : 3;
		int k = sy_shed (m_pSynth[nPart], nShed, nFadeBlocks);
		int nNewCap = nActV - (k > 0 ? k : 1);
		if (nNewCap < 6) nNewCap = 6;
		if (m_pSynth[nPart]->max_voices > nNewCap)
			m_pSynth[nPart]->max_voices = nNewCap;
		m_nShedCooldown[nPart] = (unsigned) nFadeBlocks;
		m_nCalmBlocks[nPart] = 0u;
		m_nCorePolyLimitHold[nPart] = 150u; // ~400 ms visible alert hold
	}
	else if (pct < 66u && m_nCoreCPU[nPart] < 66u)
	{
		if (m_pSynth[nPart]->max_voices < SY_MAX_VOICES)
		{
			m_nCalmBlocks[nPart]++;
			if (m_nCalmBlocks[nPart] >= 12u)
			{
				m_nCalmBlocks[nPart] = 0u;
				m_pSynth[nPart]->max_voices++;
			}
		}
	}
	else
	{
		m_nCalmBlocks[nPart] = 0u;
	}
	if (m_pSynth[nPart]->max_voices < SY_MAX_VOICES && nActV >= m_pSynth[nPart]->max_voices)
	{
		m_nCorePolyLimitHold[nPart] = 150u;
	}
	m_nCoreVoices[nPart] = nActV;
}

void CPerfWorkers::Run (unsigned nCore)
{
	if (nCore == 0 || nCore >= PERF_PARTS) return;

	// Mirror Core 0's exact FPCR (rounding mode & flush-to-zero) onto this core!
	u64 fpcr = __atomic_load_n (&m_nMasterFPCR, __ATOMIC_ACQUIRE);
	asm volatile ("msr fpcr, %0" :: "r" (fpcr));
	asm volatile ("isb");

	// Initialize this core's synth instance ON this core (per-core TLS!)
	InitPart (nCore);
	__atomic_store_n (&m_bWorkerReady[nCore], TRUE, __ATOMIC_RELEASE);

	unsigned lastSeq = 0;
	while (!__atomic_load_n (&m_bStop, __ATOMIC_ACQUIRE))
	{
		unsigned seq = __atomic_load_n (&m_nJobSeq, __ATOMIC_ACQUIRE);
		if (seq == lastSeq)
		{
			asm volatile ("yield");
			continue;
		}
		lastSeq = seq;
		RenderPart (nCore);
		__atomic_store_n (&m_nDoneSeq[nCore], seq, __ATOMIC_RELEASE);
	}
}

void CPerfWorkers::RequestBlock (unsigned nSeq)
{
	__atomic_store_n (&m_nJobSeq, nSeq, __ATOMIC_RELEASE);
}

void CPerfWorkers::WaitWorkers (unsigned nSeq)
{
	unsigned tStart = CTimer::GetClockTicks ();
	for (unsigned c = 1; c < PERF_PARTS; c++)
	{
		if (!__atomic_load_n (&m_bWorkerReady[c], __ATOMIC_ACQUIRE))
		{
			continue;
		}
		while (__atomic_load_n (&m_nDoneSeq[c], __ATOMIC_ACQUIRE) != nSeq)
		{
			if (__atomic_load_n (&m_bStop, __ATOMIC_ACQUIRE)) break;
			// Real 10 ms safety timeout (prevents premature bailout that caused distortion/dropped notes!)
			if ((unsigned) (CTimer::GetClockTicks () - tStart) > 10000u) break;
			asm volatile ("yield");
		}
	}
}

void CPerfWorkers::StopWorkers (void)
{
	__atomic_store_n (&m_bStop, TRUE, __ATOMIC_RELEASE);
}

// ============================================================================
// CInfeKtI2S - Self-contained Clock-Last Hardware-Armed 192 kHz TDM Driver
// ============================================================================

#define PCM_CS_A_STBY		(1u << 25)
#define PCM_CS_A_TXE		(1u << 21)
#define PCM_CS_A_RXERR		(1u << 16)
#define PCM_CS_A_TXERR		(1u << 15)
#define PCM_CS_A_DMAEN		(1u << 9)
#define PCM_CS_A_RXCLR		(1u << 4)
#define PCM_CS_A_TXCLR		(1u << 3)
#define PCM_CS_A_TXON		(1u << 2)
#define PCM_CS_A_EN		(1u << 0)

#define PCM_MODE_A_CLKI		(1u << 22)
#define PCM_MODE_A_FLEN_SHIFT	10
#define PCM_MODE_A_FSLEN_SHIFT	0

#define PCM_TXC_A_CH1WEX	(1u << 31)
#define PCM_TXC_A_CH1EN		(1u << 30)
#define PCM_TXC_A_CH1POS_SHIFT	20
#define PCM_TXC_A_CH2WEX	(1u << 15)
#define PCM_TXC_A_CH2EN		(1u << 14)
#define PCM_TXC_A_CH2POS_SHIFT	4

#define CM_PCMCTL_REG		(ARM_CM_BASE + (GPIOClockPCM * 8))
#define CM_CTL_BUSY		(1u << 7)

static void StopPCMClockGraceful (void)
{
	PeripheralEntry ();
	// Clear ENAB bit without KILL so the clock generator finishes its cycle without a runt pulse
	u32 ctl = read32 (CM_PCMCTL_REG);
	if (ctl & (1u << 4))
	{
		write32 (CM_PCMCTL_REG, ARM_CM_PASSWD | (ctl & ~((1u << 4) | (1u << 5))));
		unsigned t0 = CTimer::GetClockTicks ();
		while ((read32 (CM_PCMCTL_REG) & CM_CTL_BUSY) && (CTimer::GetClockTicks () - t0) < 200u)
		{
		}
	}
	PeripheralExit ();
}

static inline float SoftClipMaster (float x)
{
	// Guard against NaN before 24-bit PCM conversion
	if (!(x == x)) return 0.0f;
	// Transparent 1:1 below +-0.85, C1-continuous soft knee asymptotically approaching +-1.0
	const float kKnee = 0.85f;
	if (x > kKnee)
	{
		float d = (x - kKnee) / (1.0f - kKnee);
		return kKnee + (1.0f - kKnee) * (d / (1.0f + d));
	}
	if (x < -kKnee)
	{
		float d = (-x - kKnee) / (1.0f - kKnee);
		return -kKnee - (1.0f - kKnee) * (d / (1.0f + d));
	}
	return x;
}

static inline float LiveFastExp (float x)
{
	if (x < -12.0f) x = -12.0f;
	if (x >  12.0f) x =  12.0f;
	union { u32 i; float f; } u;
	u.i = (u32) (int) (12102203.0f * x + 1065353216.0f);
	return u.f;
}

static inline float LiveFastTanPi (float fcOverFs)
{
	if (fcOverFs < 0.0005f) fcOverFs = 0.0005f;
	if (fcOverFs > 0.44f)   fcOverFs = 0.44f;
	float x = 3.14159265f * fcOverFs;
	float x2 = x * x;
	// Pade(3,2) approximation accurate across 20 Hz .. 18 kHz @ 48 kHz
	float num = x * (15.0f - x2);
	float den = 15.0f - 6.0f * x2;
	return (den > 0.05f) ? (num / den) : 3.5f;
}

CInfeKtI2S::CInfeKtI2S (CInterruptSystem *pInterrupt, CPerfWorkers *pWorkers,
			unsigned nOutSampleRate, unsigned nChunkSize)
:	m_nSampleRate (nOutSampleRate),
	m_nChunkSize (nChunkSize),
	m_PCMCLKPin (),
	m_PCMFSPin (),
	m_PCMDOUTPin (),
	m_Clock (GPIOClockPCM, GPIOClockSourcePLLD),
	m_TXBuffers (TRUE, ARM_PCM_FIFO_A, DREQSourcePCMTX, nChunkSize, pInterrupt),
	m_pWorkers (pWorkers),
	m_pDrums (0),
	m_nBlockPos (SY_BLOCK),
	m_nSeq (0),
	m_nTDMShift (2),
	m_fOutGain (0.60f),
	m_bOutCopy4x (FALSE),
	m_fPrevL (0.0f),
	m_fPrevR (0.0f),
	m_nPeakL (0),
	m_nPeakR (0),
	m_nCPUPercent (0),
	m_nDJFilter (0),
	m_nSpacePct (0),
	m_nLiveBPM (124),
	m_bSpaceClearReq (FALSE),
	m_bDJFltWasOn (FALSE),
	m_fSmoothedG (0.5f),
	m_pSpaceBufL (0),
	m_pSpaceBufR (0),
	m_nSpacePos (0),
	m_fSpaceHpL (0.0f),
	m_fSpaceHpR (0.0f),
	m_fSpaceLpL (0.0f),
	m_fSpaceLpR (0.0f),
	m_fSpaceTailGain (0.0f)
{
	for (unsigned o = 0; o < 4; o++)
	{
		m_FltIc1L[o] = 0.0f;
		m_FltIc2L[o] = 0.0f;
		m_FltIc1R[o] = 0.0f;
		m_FltIc2R[o] = 0.0f;
		m_Flt2Ic1L[o] = 0.0f;
		m_Flt2Ic2L[o] = 0.0f;
		m_Flt2Ic1R[o] = 0.0f;
		m_Flt2Ic2R[o] = 0.0f;
		for (unsigned i = 0; i < SY_BLOCK; i++)
		{
			m_OutL[o][i] = 0.0f;
			m_OutR[o][i] = 0.0f;
		}
	}
	m_pSpaceBufL = new float[65536];
	m_pSpaceBufR = new float[65536];
	if (m_pSpaceBufL) memset (m_pSpaceBufL, 0, sizeof (float) * 65536);
	if (m_pSpaceBufR) memset (m_pSpaceBufR, 0, sizeof (float) * 65536);

	m_PCMCLKPin.AssignPin (18);
	m_PCMFSPin.AssignPin (19);
	m_PCMDOUTPin.AssignPin (21);
	InitPCMHardware ();
}

void CInfeKtI2S::InitPCMHardware (void)
{
	// Keep PCM clock at 0 Hz while configuring GPIO mux and BCM2837 PCM registers
	StopPCMClockGraceful ();

	m_PCMCLKPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMFSPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMDOUTPin.SetMode (GPIOModeAlternateFunction0);

	PeripheralEntry ();
	write32 (ARM_PCM_CS_A, 0);
	CTimer::Get ()->usDelay (10);
	write32 (ARM_PCM_CS_A, PCM_CS_A_TXCLR | PCM_CS_A_RXCLR | PCM_CS_A_TXERR | PCM_CS_A_RXERR);
	CTimer::Get ()->usDelay (10);
	write32 (ARM_PCM_TXC_A,   PCM_TXC_A_CH1WEX | PCM_TXC_A_CH1EN | (1u << PCM_TXC_A_CH1POS_SHIFT)
				| PCM_TXC_A_CH2WEX | PCM_TXC_A_CH2EN | (33u << PCM_TXC_A_CH2POS_SHIFT));
	// Master mode, CLKI=1, FSI=0, FLEN=63, FSLEN=32 (FSI=0 from the very start — never flipped live!)
	write32 (ARM_PCM_MODE_A, PCM_MODE_A_CLKI | (63u << PCM_MODE_A_FLEN_SHIFT) | (32u << PCM_MODE_A_FSLEN_SHIFT));
	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | PCM_CS_A_STBY);
	CTimer::Get ()->usDelay (50);
	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | PCM_CS_A_EN);
	CTimer::Get ()->usDelay (10);
	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | PCM_CS_A_TXON);
	CTimer::Get ()->usDelay (10);
	PeripheralExit ();
}

CInfeKtI2S::~CInfeKtI2S (void)
{
	StopCleanAligned ();
	delete[] m_pSpaceBufL; m_pSpaceBufL = 0;
	delete[] m_pSpaceBufR; m_pSpaceBufR = 0;
}

void CInfeKtI2S::SetLiveFX (int nDJFilter, unsigned nSpacePct, boolean bClearTail)
{
	if (nDJFilter < -64) nDJFilter = -64;
	if (nDJFilter >  63) nDJFilter =  63;
	if (nSpacePct > 100u) nSpacePct = 100u;
	m_nDJFilter = nDJFilter;
	m_nSpacePct = nSpacePct;
	if (bClearTail) m_bSpaceClearReq = TRUE;
}

boolean CInfeKtI2S::Start (void)
{
	unsigned nClockFreq = CMachineInfo::Get ()->GetGPIOClockSourceRate (GPIOClockSourcePLLD);
	if (nClockFreq == 0) return FALSE;
	unsigned nDivI = (nClockFreq / 64u) / m_nSampleRate;
	unsigned nTemp = (nClockFreq / 64u) % m_nSampleRate;
	unsigned nDivF = (nTemp * 4096u + m_nSampleRate / 2u) / m_nSampleRate;
	if (nDivF > 4095u)
	{
		nDivI++;
		nDivF = 0;
	}
	unsigned nMASH = (nDivF > 0) ? 1u : 0u;

	// Arm PCM DMA request while PCM clock is still 0 Hz
	PeripheralEntry ();
	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | PCM_CS_A_DMAEN);
	PeripheralExit ();

	// Allocate & fill BOTH DMA buffers (including 4-core render of buffer 1) and
	// pre-fill the 64-word hardware PCM TX FIFO while PCM clock is still 0 Hz!
	if (!m_TXBuffers.Start (TXCompletedHandler, this))
	{
		return FALSE;
	}

	// Start PCM clock LAST: first FS edge and word[0] launch locked in hardware
	boolean bStarted = m_Clock.Start (nDivI, nDivF, nMASH);
	PeripheralEntry ();
	write32 (ARM_PCM_CS_A, (read32 (ARM_PCM_CS_A) & ~(PCM_CS_A_TXCLR | PCM_CS_A_RXCLR)) | PCM_CS_A_TXERR | PCM_CS_A_RXERR);
	PeripheralExit ();
	return bStarted;
}

boolean CInfeKtI2S::HardwareResync (void)
{
	float fSavedGain = m_fOutGain;
	m_fOutGain = 0.0f;
	if (m_TXBuffers.IsActive ())
	{
		m_TXBuffers.Cancel ();
		unsigned t0 = CTimer::GetClockTicks ();
		while (m_TXBuffers.IsActive () && (CTimer::GetClockTicks () - t0) < 100000u)
		{
		}
		if (m_TXBuffers.IsActive ())
		{
			// Safety abort: never call Start() if DMA did not reach StateIdle
			m_fOutGain = fSavedGain;
			return FALSE;
		}
	}
	StopCleanAligned ();
	m_nBlockPos = SY_BLOCK;
	InitPCMHardware ();
	m_fOutGain = fSavedGain;
	return Start ();
}

void CInfeKtI2S::StopCleanAligned (void)
{
	if (m_TXBuffers.IsActive ())
	{
		m_TXBuffers.Cancel ();
		unsigned t0 = CTimer::GetClockTicks ();
		while (m_TXBuffers.IsActive () && (CTimer::GetClockTicks () - t0) < 60000u)
		{
			// Wait for current 2048-word (256 x 4 frames) DMA chunk to finish cleanly
		}
	}

	// Drain remaining FIFO words (exact multiple of 4 stereo frames total) with IRQs masked
	EnterCritical (IRQ_LEVEL);
	PeripheralEntry ();
	unsigned t1 = CTimer::GetClockTicks ();
	while (!(read32 (ARM_PCM_CS_A) & PCM_CS_A_TXE) && (CTimer::GetClockTicks () - t1) < 500u)
	{
	}
	// Let the final stereo pair in the serializer complete its 5.2 us frame
	unsigned t2 = CTimer::GetClockTicks ();
	while ((CTimer::GetClockTicks () - t2) < 6u)
	{
	}
	write32 (ARM_PCM_CS_A, 0);
	write32 (ARM_GPIO_GPCLR0, (1u << 18) | (1u << 19) | (1u << 21));
	PeripheralExit ();

	// Switch to Output mode FIRST (Circle asserts if Write() is called on an ALT0 pin!)
	m_PCMDOUTPin.SetMode (GPIOModeOutput, TRUE);
	m_PCMFSPin.SetMode (GPIOModeOutput, TRUE);
	m_PCMCLKPin.SetMode (GPIOModeOutput, TRUE);
	m_PCMDOUTPin.Write (LOW);
	m_PCMFSPin.Write (LOW);
	m_PCMCLKPin.Write (LOW);

	StopPCMClockGraceful ();
	LeaveCritical ();
}

unsigned CInfeKtI2S::TXCompletedHandler (boolean bStatus, u32 *pBuffer,
					 unsigned nChunkSize, void *pParam)
{
	if (!bStatus || pParam == 0) return 0;
	return ((CInfeKtI2S *) pParam)->GetChunk (pBuffer, nChunkSize);
}

unsigned CInfeKtI2S::GetAndResetPeakL (void)
{
	unsigned v = m_nPeakL;
	m_nPeakL = (v > 4) ? (v - 4) : 0;
	return v;
}

unsigned CInfeKtI2S::GetAndResetPeakR (void)
{
	unsigned v = m_nPeakR;
	m_nPeakR = (v > 4) ? (v - 4) : 0;
	return v;
}

unsigned CInfeKtI2S::GetChunk (u32 *pBuffer, unsigned nChunkSize)
{
	unsigned tChunk0 = CTimer::GetClockTicks ();
	unsigned nFrames = nChunkSize / 2;
	float fScale = (float) (((1 << 23) - 1) / 2);

	float fMaxL = 0.0f;
	float fMaxR = 0.0f;

	unsigned i = 0;
	while (i < nFrames)
	{
		if (m_nBlockPos >= SY_BLOCK)
		{
			m_nSeq++;
			m_pWorkers->RequestBlock (m_nSeq);
			m_pWorkers->RenderPart (0);		// Core 0 renders Part 1 in parallel
			m_pWorkers->WaitWorkers (m_nSeq);	// Wait for Cores 1, 2, 3

			// Count audible parts per output bus for clean per-bus headroom scaling
			boolean bAnySolo = FALSE;
			unsigned nBusCount[4] = { 0, 0, 0, 0 };
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				if (m_pWorkers->m_bPartSolo[p]) bAnySolo = TRUE;
			}
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				if (m_pWorkers->m_bPartEnabled[p] && (!bAnySolo || m_pWorkers->m_bPartSolo[p]))
					nBusCount[m_pWorkers->m_ucPartOut[p] & 3]++;
			}

			for (unsigned o = 0; o < 4; o++)
			{
				for (unsigned k = 0; k < SY_BLOCK; k++)
				{
					m_OutL[o][k] = 0.0f;
					m_OutR[o][k] = 0.0f;
				}
			}

			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				if (!m_pWorkers->m_bPartEnabled[p]) continue;
				if (bAnySolo && !m_pWorkers->m_bPartSolo[p]) continue;
				unsigned o = (unsigned) (m_pWorkers->m_ucPartOut[p] & 3);
				unsigned na = nBusCount[o];
				float fHeadroom = (na <= 1) ? 1.0f : (na == 2 ? 0.78f : (na == 3 ? 0.65f : 0.56f));
				float g = ((float) m_pWorkers->m_ucPartVol[p] / 127.0f) * fHeadroom;
				unsigned pan = (unsigned) m_pWorkers->m_ucPartPan[p];
				float panL = (pan <= 64) ? 1.0f : (float) (127 - pan) / 63.0f;
				float panR = (pan >= 64) ? 1.0f : (float) pan / 64.0f;
				float gL = g * panL;
				float gR = g * panR;
				for (unsigned k = 0; k < SY_BLOCK; k++)
				{
					m_OutL[o][k] += m_pWorkers->m_PartL[p][k] * gL;
					m_OutR[o][k] += m_pWorkers->m_PartR[p][k] * gR;
				}
			}

			if (m_pDrums)
			{
				unsigned dBus = m_pDrums->GetKit ().ucBusOut & 3u;
				m_pDrums->RenderBlock (m_OutL[dBus], m_OutR[dBus], SY_BLOCK);
			}

			// Stage 1: Master Post-Mix DJ Filter (24 dB/oct bipolar ZDF SVF: LP <- 0 -> HP)
			int djF = m_nDJFilter;
			if (djF != 0)
			{
				float fc;
				boolean bHP = (djF > 0);
				if (!bHP)
				{
					float t = (float) (-djF) / 64.0f;
					// 18 kHz -> ~75 Hz exponentially
					fc = 18000.0f * LiveFastExp (-5.4806f * t);
				}
				else
				{
					float t = (float) djF / 63.0f;
					// 25 Hz -> ~3800 Hz exponentially
					fc = 25.0f * LiveFastExp (5.02388f * t);
				}
				float gTarget = LiveFastTanPi (fc / 48000.0f);
				if (!m_bDJFltWasOn)
				{
					m_fSmoothedG = gTarget;
					m_bDJFltWasOn = TRUE;
				}
				else
				{
					m_fSmoothedG += 0.25f * (gTarget - m_fSmoothedG);
				}
				float g = m_fSmoothedG;
				const float k1 = 0.90f;
				const float k2 = 0.72f;
				float a1_1 = 1.0f / (1.0f + g * (g + k1));
				float a2_1 = g * a1_1;
				float a3_1 = g * a2_1;
				float a1_2 = 1.0f / (1.0f + g * (g + k2));
				float a2_2 = g * a1_2;
				float a3_2 = g * a2_2;
				for (unsigned o = 0; o < 4; o++)
				{
					float ic1L = m_FltIc1L[o], ic2L = m_FltIc2L[o];
					float ic1R = m_FltIc1R[o], ic2R = m_FltIc2R[o];
					float j1L = m_Flt2Ic1L[o], j2L = m_Flt2Ic2L[o];
					float j1R = m_Flt2Ic1R[o], j2R = m_Flt2Ic2R[o];
					for (unsigned s = 0; s < SY_BLOCK; s++)
					{
						// Stage 1 (L/R)
						float v0L = m_OutL[o][s];
						float v3L = v0L - ic2L;
						float v1L = a1_1 * ic1L + a2_1 * v3L;
						float v2L = ic2L + a2_1 * ic1L + a3_1 * v3L;
						ic1L = 2.0f * v1L - ic1L;
						ic2L = 2.0f * v2L - ic2L;
						float midL = bHP ? (v0L - k1 * v1L - v2L) : v2L;

						float v0R = m_OutR[o][s];
						float v3R = v0R - ic2R;
						float v1R = a1_1 * ic1R + a2_1 * v3R;
						float v2R = ic2R + a2_1 * ic1R + a3_1 * v3R;
						ic1R = 2.0f * v1R - ic1R;
						ic2R = 2.0f * v2R - ic2R;
						float midR = bHP ? (v0R - k1 * v1R - v2R) : v2R;

						// Stage 2 (L/R) -> 24 dB/oct DJ slope
						float w3L = midL - j2L;
						float w1L = a1_2 * j1L + a2_2 * w3L;
						float w2L = j2L + a2_2 * j1L + a3_2 * w3L;
						j1L = 2.0f * w1L - j1L;
						j2L = 2.0f * w2L - j2L;
						m_OutL[o][s] = bHP ? (midL - k2 * w1L - w2L) : w2L;

						float w3R = midR - j2R;
						float w1R = a1_2 * j1R + a2_2 * w3R;
						float w2R = j2R + a2_2 * j1R + a3_2 * w3R;
						j1R = 2.0f * w1R - j1R;
						j2R = 2.0f * w2R - j2R;
						m_OutR[o][s] = bHP ? (midR - k2 * w1R - w2R) : w2R;
					}
					m_FltIc1L[o] = ic1L; m_FltIc2L[o] = ic2L;
					m_FltIc1R[o] = ic1R; m_FltIc2R[o] = ic2R;
					m_Flt2Ic1L[o] = j1L; m_Flt2Ic2L[o] = j2L;
					m_Flt2Ic1R[o] = j1R; m_Flt2Ic2R[o] = j2R;
				}
			}
			else
			{
				m_bDJFltWasOn = FALSE;
				for (unsigned o = 0; o < 4; o++)
				{
					m_FltIc1L[o] = 0.0f; m_FltIc2L[o] = 0.0f;
					m_FltIc1R[o] = 0.0f; m_FltIc2R[o] = 0.0f;
					m_Flt2Ic1L[o] = 0.0f; m_Flt2Ic2L[o] = 0.0f;
					m_Flt2Ic1R[o] = 0.0f; m_Flt2Ic2R[o] = 0.0f;
				}
			}

			// Stage 2: Tempo-Synced Dotted-8th Stereo Dub Wash (SPACE macro)
			unsigned sp = m_nSpacePct;
			if (m_bSpaceClearReq)
			{
				m_bSpaceClearReq = FALSE;
				if (m_pSpaceBufL) memset (m_pSpaceBufL, 0, sizeof (float) * 65536);
				if (m_pSpaceBufR) memset (m_pSpaceBufR, 0, sizeof (float) * 65536);
				m_fSpaceHpL = 0.0f; m_fSpaceHpR = 0.0f;
				m_fSpaceLpL = 0.0f; m_fSpaceLpR = 0.0f;
				m_fSpaceTailGain = 0.0f;
			}
			if (m_pSpaceBufL && m_pSpaceBufR && (sp > 0u || m_fSpaceTailGain > 0.002f))
			{
				unsigned bpm = m_nLiveBPM ? m_nLiveBPM : 124u;
				unsigned dSamp = (48000u * 60u * 3u) / (bpm * 4u); // dotted 8th
				if (dSamp < 2400u) dSamp = 2400u;
				if (dSamp > 65000u) dSamp = 65000u;
				float spNorm = (float) sp * 0.01f;
				float send = spNorm * 0.55f;
				float fb = 0.28f + spNorm * 0.52f;
				float wetTarget = (sp > 0u) ? (0.35f + spNorm * 0.50f) : 0.0f;
				unsigned pos = m_nSpacePos;
				float hpL = m_fSpaceHpL, hpR = m_fSpaceHpR;
				float lpL = m_fSpaceLpL, lpR = m_fSpaceLpR;
				float tg = m_fSpaceTailGain;
				for (unsigned s = 0; s < SY_BLOCK; s++)
				{
					tg += 0.004f * (wetTarget - tg);
					unsigned rIdx = (pos - dSamp) & 65535u;
					float dL = m_pSpaceBufL[rIdx];
					float dR = m_pSpaceBufR[rIdx];
					// Clean dub feedback filter: HP ~180 Hz + LP ~4.5 kHz
					hpL += 0.023f * (dL - hpL);
					hpR += 0.023f * (dR - hpR);
					float fL = dL - hpL;
					float fR = dR - hpR;
					lpL += 0.45f * (fL - lpL);
					lpR += 0.45f * (fR - lpR);
					float inL = m_OutL[0][s] * send;
					float inR = m_OutR[0][s] * send;
					m_pSpaceBufL[pos] = inL + lpR * fb;
					m_pSpaceBufR[pos] = inR + lpL * fb;
					m_OutL[0][s] += lpL * tg;
					m_OutR[0][s] += lpR * tg;
					pos = (pos + 1u) & 65535u;
				}
				m_nSpacePos = pos;
				m_fSpaceHpL = hpL; m_fSpaceHpR = hpR;
				m_fSpaceLpL = lpL; m_fSpaceLpR = lpR;
				m_fSpaceTailGain = tg;
			}

			m_nCPUPercent = m_pWorkers->m_nCoreCPU[0];
			m_nBlockPos = 0;
		}

		// Interleave 4 independent stereo outputs (OUT 1-2, 3-4, 5-6, 7-8)
		// into 8 consecutive 32-bit words (4 x 48 kHz = 192 kHz TDM)
		// A/B test mode: when m_bOutCopy4x is TRUE, mirror OUT 1-2 to all 4 stereo slots.
		float fWords[8];
		float fG = m_fOutGain;
		if (m_bOutCopy4x)
		{
			float fL0 = m_OutL[0][m_nBlockPos] * fG;
			float fR0 = m_OutR[0][m_nBlockPos] * fG;
			for (unsigned o = 0; o < 4; o++)
			{
				fWords[o * 2 + 0] = fL0;
				fWords[o * 2 + 1] = fR0;
			}
		}
		else
		{
			for (unsigned o = 0; o < 4; o++)
			{
				fWords[o * 2 + 0] = m_OutL[o][m_nBlockPos] * fG;
				fWords[o * 2 + 1] = m_OutR[o][m_nBlockPos] * fG;
			}
		}
		unsigned sh = m_nTDMShift & 7u;
		for (unsigned o = 0; o < 4 && i < nFrames; o++)
		{
			float fL = fWords[(o * 2 + 0 + sh) & 7u];
			float fR = fWords[(o * 2 + 1 + sh) & 7u];
			float fAL = (fL < 0.0f) ? -fL : fL;
			float fAR = (fR < 0.0f) ? -fR : fR;
			if (fAL > fMaxL) fMaxL = fAL;
			if (fAR > fMaxR) fMaxR = fAR;

			fL = SoftClipMaster (fL);
			fR = SoftClipMaster (fR);

			*pBuffer++ = (u32) (s32) (fL * fScale);
			*pBuffer++ = (u32) (s32) (fR * fScale);
			i++;
		}
		m_nBlockPos++;
	}

	unsigned pL = (unsigned) (fMaxL * 100.0f);
	unsigned pR = (unsigned) (fMaxR * 100.0f);
	if (pL > 100) pL = 100;
	if (pR > 100) pR = 100;
	if (pL > m_nPeakL) m_nPeakL = pL;
	if (pR > m_nPeakR) m_nPeakR = pR;

	unsigned dtChunk = CTimer::GetClockTicks () - tChunk0;
	if (dtChunk > s_nMaxChunkUs) s_nMaxChunkUs = dtChunk;

	return nChunkSize;
}

// ============================================================================
// USB Mass-Storage skip wrapper (keeps EssenceX boot stick non-blocking)
// ============================================================================

static volatile boolean s_bAllowUSBMassStorage = FALSE;

extern "C" void *__real__ZN17CUSBDeviceFactory9GetDeviceEP12CUSBFunctionP7CString (void *pParent, CString *pName);
extern "C" void *__wrap__ZN17CUSBDeviceFactory9GetDeviceEP12CUSBFunctionP7CString (void *pParent, CString *pName)
{
	if (!s_bAllowUSBMassStorage && pName != 0 && pName->Compare ("int8-6-50") == 0)
	{
		return 0;
	}
	return __real__ZN17CUSBDeviceFactory9GetDeviceEP12CUSBFunctionP7CString (pParent, pName);
}

static boolean EnumDevCallback (CDevice *, const char *pName, boolean, void *pArg)
{
	char *pBuf = (char *) pArg;
	size_t nCur = strlen (pBuf);
	size_t nAdd = strlen (pName);
	if (nCur + nAdd + 2 < 95)
	{
		if (nCur > 0) pBuf[nCur++] = ' ';
		strcpy (pBuf + nCur, pName);
	}
	return TRUE;
}

static u8 *s_pAllBanks = 0;
static u8 (*s_pBankUsed)[128] = 0;

static const u8 *GetBankPtr (unsigned nBank, unsigned nIdx)
{
	if (s_pAllBanks != 0)
	{
		return s_pAllBanks + (((nBank % 26) * 128u + (nIdx & 127u)) * 256u);
	}
	return (nBank == 0) ? s_BankA[nIdx & 127] : s_BankB[nIdx & 127];
}

static boolean IsBankSlotUsed (unsigned nBank, unsigned nIdx)
{
	if (s_pBankUsed != 0)
	{
		return s_pBankUsed[nBank % 26][nIdx & 127] != 0;
	}
	return nBank < 2;
}

static const char *GetBankPatchName (unsigned nBank, unsigned nIdx, char *pBuf)
{
	const u8 *pSrc = GetBankPtr (nBank, nIdx);
	for (unsigned i = 0; i < 16; i++)
	{
		u8 c = pSrc[240 + i];
		pBuf[i] = (c >= 32 && c < 127) ? (char) c : '\0';
	}
	pBuf[16] = '\0';
	return pBuf[0] ? pBuf : "Init";
}

static const u8 s_GMDrumNotes[DR_NI] = { 36, 38, 45, 47, 50, 37, 39, 42, 46, 49, 56 };
static const u8 s_DrumAccVel[3]      = { 72, 100, 127 };

void CKernel::DrumMIDIOutStub (void *pArg, unsigned nIns, u8 ucAccent)
{
	CKernel *pK = (CKernel *) pArg;
	if (!pK || nIns >= DR_NI) return;
	u8 note = s_GMDrumNotes[nIns];
	if (pK->m_nDrumNoteOffUs[nIns] > 0u)
		pK->SendSeqExtMIDI (0x89u, note, 0u, TRUE);
	pK->SendSeqExtMIDI (0x99u, note, s_DrumAccVel[ucAccent % 3u], TRUE);
	pK->m_nDrumNoteOffUs[nIns] = 35000u; // 35 ms clean drum gate
}

void CKernel::FlushPendingDrumNoteOffs (void)
{
	for (unsigned i = 0; i < DR_NI; i++)
	{
		if (m_nDrumNoteOffUs[i] > 0u)
		{
			m_nDrumNoteOffUs[i] = 0u;
			SendSeqExtMIDI (0x89u, s_GMDrumNotes[i], 0u, TRUE);
		}
	}
}

u8 CKernel::GetPartOutMIDICh (unsigned nPart) const
{
	nPart &= 3u;
	u8 ch = m_UIState.Parts[nPart].ucMIDICh;
	return (ch > 0u && ch <= 16u) ? (u8) ((ch - 1u) & 0x0Fu) : (u8) nPart;
}

static void SeqMIDIOutStub (void *pArg, u8 ucStatus, u8 ucD1, u8 ucD2, boolean bAllOff)
{
	CKernel::TSeqOutCtx *pCtx = (CKernel::TSeqOutCtx *) pArg;
	if (pCtx == 0 || pCtx->pKernel == 0) return;
	CKernel *pK = pCtx->pKernel;
	if (bAllOff)
	{
		pK->BroadcastAllNotesOff ();
		if (pK->IsSeqMidiOut ())
		{
			u8 ch = pK->GetPartOutMIDICh (pCtx->nPart);
			pK->SendSeqExtMIDI ((u8) (0xB0u | ch), 0x7Bu, 0x00u, FALSE);
		}
	}
	else
	{
		pK->SendPartMIDI (pCtx->nPart, ucStatus, ucD1, ucD2);
		u8 ch = pK->GetPartOutMIDICh (pCtx->nPart);
		pK->SendSeqExtMIDI ((u8) ((ucStatus & 0xF0u) | ch), (u8) (ucD1 & 0x7Fu), ucD2, TRUE);
	}
}

// ============================================================================
// CKernel
// ============================================================================

CKernel *CKernel::s_pThis = 0;

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Graphics (m_Options.GetWidth (), m_Options.GetHeight (), FALSE),
	m_Serial (&m_Interrupt, FALSE, 0),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_bSDReady (FALSE),
	m_pTouchDevice (0),
	m_pMouseDevice (0),
	m_pUSBMIDI (0),
	m_Workers (CMemorySystem::Get ()),
	m_pSound (0),
	m_UI (&m_Graphics),
	m_I2C (1, TRUE, 0),
	m_bI2COK (FALSE),
	m_bUIChanged (TRUE),
	m_bMidiMonDirty (FALSE),
	m_nLastMidiMonDrawUs (0),
	m_bInUITick (FALSE),
	m_ucRunningStatus (0),
	m_nMIDIBufIdx (0),
	m_nMIDILedTicks (0),
	m_nUSBMIDIHead (0),
	m_nUSBMIDITail (0),
	m_bTouchAvailable (FALSE),
	m_bScreenBlanked (FALSE),
	m_nIdleMs (0),
	m_nScreenSaverMin (5),
	m_nModalTimeoutDs (20),
	m_nMasterTuneIdx (2),	// 440 Hz default
	m_nMicroScale (0),	// 12-TET default
	m_nMicroRoot (0),	// C default
	m_bHasCustomSCL (FALSE),
	m_nTDMShift (2),
	m_nOutGainPct (60),
	m_nBacklightPct (100),
	m_nAngleComp (0),
	m_nKeyLedLevel (1),	// 0 = OFF (HIGH), 1 = ON (LOW) — active-LOW verified!
	m_bOutCopy4x (FALSE),
	m_bSoftThru (TRUE),
	m_bSeqMidiOut (FALSE),
	m_bUSBMIDIOutOK (FALSE),
	m_nUSBMIDITxLen (0),
	m_bMidiClkOutRunning (FALSE),
	m_nMidiClkOutAccUs (0),
	m_bMidiPreventSaver (TRUE),
	m_Lang (LangEN),
	m_bRequestReboot (FALSE),
	m_pBanks (0),
	m_nPendingDstBank (0),
	m_nPendingDstSlot (0),
	m_nPendingRangeFrom (0),
	m_nPendingRangeTo (15),
	m_nToastTicks (0),
	m_nAutoModalUs (0),
	m_nSeqHoldStep (-1),
	m_nSeqHoldUs (0),
	m_bSeqHoldOpened (FALSE),
	m_nDrumHoldIns (-1),
	m_nDrumHoldStep (-1),
	m_nDrumHoldUs (0),
	m_bDrumHoldOpened (FALSE),
	m_nEditClockMs (0),
	m_NoteAuditionPart (0),
	m_bNoteAuditionActive (FALSE),
	m_PendingPasteType (EE_NONE),
	m_PendingPasteIdx (0),
	m_bClipHasPartMeta (FALSE),
	m_bHasSongClip (FALSE),
	m_nRollFingerID (-1),
	m_nFillFingerID (-1),
	m_nNudgeFingerID (-1),
	m_nTapCount (0),
	m_nLastTransportUs (0),
	m_bInTransportPump (FALSE),
	m_pLearnLib (0),
	m_bLearnHasClip (FALSE),
	m_nLearnActiveSlot (0),
	m_bLearnUIDirty (FALSE),
	m_nLastLearnDrawUs (0),
	m_bLearnRstFxPrev (FALSE),
	m_bPrevLearnMode (FALSE),
	m_nLearnFlashRemUs (0)
{
	s_pThis = this;
	memset (&m_UIState, 0, sizeof (m_UIState));
	memset (&m_Clipboard, 0, sizeof (m_Clipboard));
	memset (m_ShadowPatch, 0, sizeof (m_ShadowPatch));
	memset (m_PartPatch, 0, sizeof (m_PartPatch));
	memset (&m_ClipPartMeta, 0, sizeof (m_ClipPartMeta));
	m_UIState.Page = PagePerf;	// MULTI is now tab 1 & default startup page!
	m_UIState.nSelectedKnob = 0;
	m_UIState.nDragKnob = -1;
	m_UIState.nDragPart = -1;
	m_UIState.nDragBarByte = -1;
	m_UIState.nBPM = 126;
	m_UIState.nTranspose = 0;
	m_UIState.nUnisonMode = 0;
	m_UIState.nBank = 0;
	m_UIState.nPatchIdx = 0;
	m_UIState.nBrowserTop = 0;
	m_UIState.nActivePart = 0;
	m_UIState.nScreenSaverMin = 5;
	m_UIState.nModalTimeoutDs = 20;
	m_UIState.nMasterTuneIdx = 2;
	m_UIState.nMicroScale = 0;
	m_UIState.nMicroRoot = 0;
	m_UIState.nVelCurveIdx = 0; // LINEAR default
	m_UIState.nVelCustomSel = 0;
	m_UIState.bVelDrawing = FALSE;
	m_UIState.nVelLastX = -1;
	m_UIState.nLastVelIn = 0;
	m_UIState.nLastVelOut = 0;
	for (unsigned i = 0; i < 4; i++)
	{
		CString nm; nm.Format ("Custom %u", i + 1u);
		strncpy (m_UIState.VelCustomNames[i], (const char *) nm, 15);
		m_UIState.VelCustomNames[i][15] = '\0';
		for (unsigned v = 0; v < 128; v++) m_UIState.VelCustomLUT[i][v] = (u8) v;
	}
	BuildVelCurveLUT (0, m_UIState.VelActiveLUT);
	m_CustomSCLName[0] = '\0';
	memset (m_CustomSCLCents, 0, sizeof (m_CustomSCLCents));
	m_UIState.nMidiMonFilterMask = MMF_NOTE | MMF_CC | MMF_PC | MMF_PB | MMF_AT | MMF_SYS; // CLK off by default
	m_UIState.nMidiMonChFilter = 0;   // ALL
	m_UIState.nMidiMonSrcFilter = 0;  // ALL
	m_UIState.bMidiMonPaused = FALSE;
	m_UIState.bMidiMonShowHex = TRUE;
	m_UIState.bMidiMonLogging = FALSE;
	m_UIState.nMidiMonLogBytes = 0;
	m_UIState.nMidiMonLogEvents = 0;
	m_UIState.nMidiMonTotalRx = 0;
	m_UIState.nMidiMonClockBPM = 0;
	m_UIState.nMidiMonActiveNotes = 0;
	m_UIState.nMidiMonStuckCount = 0;
	m_UIState.nMidiMonCount = 0;
	m_UIState.nMidiMonHead = 0;
	m_UIState.pMidiMonBuf = 0;
	m_nMidiMonLastUs = CTimer::GetClockTicks ();
	m_nMidiMonNowMs = 0;
	m_nMidiClkLastUs = 0;
	m_nMidiClkAvgUs = 0;
	m_nMidiClkCount = 0;
	m_UIState.bSoftThru = TRUE;
	m_UIState.bMidiPreventSaver = TRUE;
	m_UIState.nSrcBank = 0;		// Default copy source: Bank A
	m_UIState.nDstBank = 2;		// Default save/copy target: Bank C
	m_UIState.nDstSlot = 0;
	m_UIState.nRangeStart = 0;
	m_UIState.nRangeEnd = 15;
	m_UIState.pGetPatchName = GetBankPatchName;
	m_UIState.pIsSlotUsed = IsBankSlotUsed;
	m_UIState.pGetPerfName = GetPerfName;
	m_UIState.pIsPerfUsed = IsPerfUsed;
	m_UIState.pGetPerfPart = GetPerfPart;
	m_UIState.pGetPerfPartPatchName = GetPerfPartPatchName;
	m_UIState.nPerfSlot = 0;
	m_UIState.nPerfTop = 0;
	m_UIState.nPerfDstSlot = 1;
	m_UIState.nPerfCopyMask = 0x0Fu;
	m_UIState.nSeqDragSlider = -1;
	m_pPerfs = new TPerformance[PERF_BANK_COUNT];
	InitDefaultPerfs ();
	m_pSeqLib = new TSeqLibEntry[SEQ_LIB_TOTAL_COUNT];
	InitSeqLibrary ();
	m_pDrumLib = new TDrumPattern[DR_LIB_TOTAL_COUNT];
	CDrumEngine::InitPresets (m_pDrumLib);
	m_pSongLib = new TSong[SONG_LIB_COUNT];
	memset (m_pSongLib, 0, sizeof (TSong) * SONG_LIB_COUNT);
	CSongEngine::InitGenreSongs (m_pSongLib);
	m_Song.GetSong () = m_pSongLib[0];
	m_UIState.pSongLib = m_pSongLib;
	m_UIState.pSeq = &m_Seq[0];
	m_UIState.pDrums = &m_Drums;
	m_UIState.pSong = &m_Song;
	m_UIState.nSeqSub = 1; // Default to SEQ melodic sub-tab (0=SONG, 1=SEQ, 2=DRUM, 3=KIT, 4=LIB)
	m_UIState.nSongSelRow = 0;
	m_UIState.nSongTopRow = 0;
	m_UIState.nLiveTopRow = 0;
	for (unsigned p = 0; p < 4; p++) m_UIState.cLiveCut[p] = 0;
	m_UIState.cLiveDJFilter = 0;
	m_UIState.ucLiveSpace = 0;
	m_UIState.cLiveDecay = 0;
	m_UIState.ucLiveEnc6Mode = 0;
	m_UIState.nLiveNudgeDir = 0;
	m_UIState.nLiveBeat = 0;
	m_UIState.bLiveTransportPlaying = FALSE;
	m_UIState.nSeqBlock = 0;
	m_UIState.nDrumBlock = 0;
	m_UIState.nDrumSelStep = 0;
	m_UIState.nDrumDragSlider = -1;
	m_UIState.nSeqLibMode = 0;
	m_UIState.nSeqLibSel = 0;
	m_UIState.nSeqLibPage = 0;
	m_UIState.bSeqLibPreview = FALSE;
	m_UIState.nSeqLibPreviewIdx = -1;
	m_UIState.nSeqLibPreviewMode = 0;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		strncpy (m_UIState.SeqCurName[p], "INIT DEMO", 19);
		m_UIState.SeqCurName[p][19] = '\0';
	}
	strncpy (m_UIState.DrumCurName, "FOUR ON FLOOR", 19);
	m_UIState.DrumCurName[19] = '\0';
	m_UIState.pSeqLib = m_pSeqLib;
	m_UIState.pDrumLib = m_pDrumLib;
	memset (&m_LearnActive, 0, sizeof (m_LearnActive));
	memset (&m_LearnClipboard, 0, sizeof (m_LearnClipboard));
	m_pLearnLib = new TMidiLearnSet[MIDI_LEARN_LIB_SLOTS];
	MidiLearnInitLibrary (m_pLearnLib);
	m_LearnActive = m_pLearnLib[0];
	m_UIState.pLearnActive = &m_LearnActive;
	m_UIState.pLearnLib = m_pLearnLib;
	m_UIState.nLearnEditIdx = -1;
	m_UIState.nLearnLiveCCVal = -1;
	m_UIState.nLearnDragSlider = -1;
	m_UIState.bLearnFlashActive = FALSE;
	m_UIState.bLearnFlashOn = FALSE;
	m_UIState.bLearnArmed = FALSE;
	memset (m_UIState.nLearnRowVal, 0, sizeof (m_UIState.nLearnRowVal));
	m_UI.SetTickCallback (UITickStub, this);
	for (unsigned i = 0; i < DR_NI; i++) m_nDrumNoteOffUs[i] = 0u;
	m_Drums.SetMIDIOutCallback (DrumMIDIOutStub, this);
	m_UIState.bSeqMidiOut = m_bSeqMidiOut;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		m_SeqOutCtx[p].pKernel = this;
		m_SeqOutCtx[p].nPart   = p;
		m_Seq[p].SetMIDIOutput (SeqMIDIOutStub, &m_SeqOutCtx[p]);
	}

	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		memset (m_NoteHeld[p], 0xFF, 128);
		m_UIState.Parts[p].bEnabled   = (p == 0) ? TRUE : FALSE;
		m_UIState.Parts[p].bSolo      = FALSE;
		m_UIState.Parts[p].nBank      = 0;
		m_UIState.Parts[p].nPatchIdx  = p;	// P1=A001, P2=A002, P3=A003, P4=A004
		m_UIState.Parts[p].ucVol      = 100;
		m_UIState.Parts[p].ucPan      = 64;
		m_UIState.Parts[p].ucMIDICh   = 0;	// OMNI
		m_UIState.Parts[p].ucKeyLo    = 0;	// C-1
		m_UIState.Parts[p].ucKeyHi    = 127;	// G9
		m_UIState.Parts[p].cTranspose = 0;
		m_UIState.Parts[p].nCPU       = 0;
		m_UIState.Parts[p].nVoices    = 0;
	}

	for (unsigned c = 0; c < 4; c++)
	{
		for (unsigned r = 0; r < 4; r++)
		{
			m_bMatrixState[c][r] = FALSE;
		}
	}
	m_ActLED.Blink (2);
}

CKernel::~CKernel (void)
{
	m_Workers.StopWorkers ();
	s_pThis = 0;
	delete m_pSound;
	delete[] m_pBanks;
	m_pBanks = 0;
	delete[] m_pPerfs;
	m_pPerfs = 0;
	delete[] m_pLearnLib;
	m_pLearnLib = 0;
	s_pAllBanks = 0;
	s_pBankUsed = 0;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		delete m_Workers.m_pSynth[p];
		m_Workers.m_pSynth[p] = 0;
	}
}

void CKernel::SendPartMIDI (unsigned nPart, u8 ucStatus, u8 ucData1, u8 ucData2)
{
	if (nPart >= PERF_PARTS) return;
	if (!m_UIState.Parts[nPart].bEnabled) return;
	u8 ucType = ucStatus & 0xF0u;
	if (ucType == 0x90u || ucType == 0x80u)
	{
		u8 plain = ucData1 & 0x80u;
		int nNote = (int) (ucData1 & 0x7Fu) + (int) m_UIState.Parts[nPart].cTranspose;
		if (nNote < 0) nNote = 0;
		if (nNote > 127) nNote = 127;
		m_Workers.PushEvent (nPart, PartEvtMIDI, ucStatus, (u8) ((u8) nNote | plain), ucData2);
	}
	else
	{
		m_Workers.PushEvent (nPart, PartEvtMIDI, ucStatus, ucData1, ucData2);
	}
}

void CKernel::BroadcastMIDI (u8 ucStatus, u8 ucData1, u8 ucData2)
{
	u8 ucType = ucStatus & 0xF0;
	u8 ucCh = (ucStatus & 0x0F) + 1;
	boolean bNoteOn  = (ucType == 0x90 && ucData2 > 0);
	boolean bNoteOff = (ucType == 0x80 || (ucType == 0x90 && ucData2 == 0));

	u8 ucVelMapped = ucData2;
	if (bNoteOn)
	{
		// Apply active Velocity Curve LUT once (1..127 so NoteOn never turns into NoteOff)
		u8 vIn = (u8) (ucData2 & 127u);
		u8 vOut = m_UIState.VelActiveLUT[vIn];
		if (vOut == 0u) vOut = 1u;
		if (vOut > 127u) vOut = 127u;
		m_UIState.nLastVelIn = vIn;
		m_UIState.nLastVelOut = vOut;
		ucVelMapped = vOut;
	}

	boolean bAnySolo = FALSE;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		if (m_Workers.m_bPartSolo[p]) bAnySolo = TRUE;
	}

	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		if (bNoteOn)
		{
			if (!m_Workers.m_bPartEnabled[p]) continue;
			if (bAnySolo && !m_Workers.m_bPartSolo[p]) continue;
		}

		// Per-part MIDI channel filter (0 = OMNI)
		u8 pCh = m_Workers.m_ucPartMIDICh[p];
		if (bNoteOn && pCh != 0 && pCh != ucCh) continue;

		if (bNoteOn || bNoteOff)
		{
			u8 plain = ucData1 & 0x80; // Preserve SY_PLAIN from PLAY OVER
			int rawNote = (int) (ucData1 & 0x7F);

			if (bNoteOn)
			{
				if (rawNote < (int) m_Workers.m_ucPartKeyLo[p] ||
				    rawNote > (int) m_Workers.m_ucPartKeyHi[p]) continue;
			}
			else if (!m_Workers.m_bPartEnabled[p] && pCh != 0 && pCh != ucCh)
			{
				continue;
			}

			int tNote = rawNote + (int) m_Workers.m_cPartTranspose[p];
			if (tNote < 0) tNote = 0;
			if (tNote > 127) tNote = 127;
			if (bNoteOn)
			{
				// Release previous pitch if re-triggered under a different transpose
				u8 prev = m_NoteHeld[p][rawNote];
				if (prev != 0xFF && prev != (u8) tNote)
				{
					m_Workers.PushEvent (p, PartEvtMIDI, (u8) (0x80u | (ucStatus & 0x0Fu)), (u8) (prev | plain), 0);
				}
				m_NoteHeld[p][rawNote] = (u8) tNote;
				m_Workers.PushEvent (p, PartEvtMIDI, ucStatus, (u8) (tNote | plain), ucVelMapped);
			}
			else
			{
				// Release the EXACT transposed pitch that was started on NoteOn
				u8 held = m_NoteHeld[p][rawNote];
				u8 offNote = (held != 0xFF) ? held : (u8) tNote;
				m_NoteHeld[p][rawNote] = 0xFF;
				m_Workers.PushEvent (p, PartEvtMIDI, (u8) (0x80u | (ucStatus & 0x0Fu)), (u8) (offNote | plain), 0);
			}
		}
		else
		{
			boolean bSafeCC = (ucType == 0xB0 && (ucData1 == 64 || ucData1 == 120 || ucData1 == 123));
			if (!bSafeCC && !m_Workers.m_bPartEnabled[p]) continue;
			if (!bSafeCC && pCh != 0 && pCh != ucCh) continue;
			if (bSafeCC && !m_Workers.m_bPartEnabled[p] && pCh != 0 && pCh != ucCh) continue;
			m_Workers.PushEvent (p, PartEvtMIDI, ucStatus, ucData1, ucData2);
		}
	}
}

void CKernel::RecordParamHistory (int nByte, u8 ucOldVal, u8 ucNewVal)
{
	if (nByte < 0 || nByte >= 256 || ucOldVal == ucNewVal) return;
	unsigned p = m_UIState.nActivePart & 3;
	u8 before[256];
	u8 after[256];
	memcpy (after, m_UIState.Patch, 256);
	after[nByte] = ucNewVal;
	memcpy (before, after, 256);
	before[nByte] = ucOldVal;
	char lbl[24];
	// Short human label for toast
	EEditElemType eType = EE_NONE;
	int nIdx = 0;
	GetEditContext (eType, nIdx);
	EditElemLabel (eType, nIdx, CS_ELEMENT, lbl, sizeof (lbl));
	m_History.Push (p, before, after, lbl, (ec_u32) m_nEditClockMs, nByte);
}

void CKernel::BroadcastParam (int nByte, int nVal)
{
	// Apply parameter edit to the currently selected edit part
	unsigned p = m_UIState.nActivePart & 3;
	if (nByte >= 0 && nByte < 256)
	{
		if (nVal < 0) nVal = 0;
		if (nVal > 127) nVal = 127;
		u8 oldV = m_ShadowPatch[nByte];
		u8 newV = (u8) nVal;
		m_UIState.Patch[nByte] = newV;
		m_PartPatch[p][nByte] = newV;
		if (oldV != newV)
		{
			m_ShadowPatch[nByte] = newV;
			RecordParamHistory (nByte, oldV, newV);
		}
	}
	m_Workers.PushEvent (p, PartEvtParam, (u8) nByte, (u8) nVal, 0);
	if (m_UIState.cLiveCut[p] != 0 || m_UIState.cLiveDecay != 0)
	{
		if (nByte == 40 || nByte == 41 || nByte == 51 || nByte == 55 ||
		    nByte == 58 || nByte == 60 || nByte == 63 || nByte == 160)
		{
			ApplyLivePartOffsets (p);
		}
	}
}

void CKernel::ApplyLivePartOffsets (unsigned nPart)
{
	nPart &= 3u;
	const u8 *pBase = m_PartPatch[nPart];
	int cutDelta = (int) m_UIState.cLiveCut[nPart] * 2; // full -128..+126 sweep across 0..127
	boolean bLink = (pBase[160] != 0);
	u8 f1Mode = pBase[51] & 7u;

	int c1 = (int) pBase[40] + ((bLink || f1Mode != 6u) ? cutDelta : 0);
	if (c1 < 0) c1 = 0;
	if (c1 > 127) c1 = 127;
	m_Workers.PushEvent (nPart, PartEvtParam, 40u, (u8) c1, 0);

	int c2 = (int) pBase[41] + (bLink ? 0 : cutDelta);
	if (c2 < 0) c2 = 0;
	if (c2 > 127) c2 = 127;
	m_Workers.PushEvent (nPart, PartEvtParam, 41u, (u8) c2, 0);

	int decDelta = (int) m_UIState.cLiveDecay * 2; // full -128..+126 decay sweep (-64..+63 rel)
	static const u8 s_DecBytes[4] = { 60, 55, 63, 58 };
	for (unsigned k = 0; k < 4; k++)
	{
		int d = (k < 2) ? decDelta : (decDelta / 2);
		int nv = (int) pBase[s_DecBytes[k]] + d;
		if (nv < 0) nv = 0;
		if (nv > 127) nv = 127;
		m_Workers.PushEvent (nPart, PartEvtParam, s_DecBytes[k], (u8) nv, 0);
	}
}

void CKernel::ExecuteLiveResetFX (void)
{
	for (unsigned p = 0; p < PERF_PARTS; p++) m_UIState.cLiveCut[p] = 0;
	m_UIState.cLiveDecay = 0;
	m_UIState.cLiveDJFilter = 0;
	m_UIState.ucLiveSpace = 0;
	m_Drums.SetLiveDecay (0);
	for (unsigned p = 0; p < PERF_PARTS; p++) ApplyLivePartOffsets (p);
	if (m_pSound) m_pSound->SetLiveFX (0, 0, TRUE);
	m_Song.ResetLivePerfState (m_Seq, m_Drums, m_pSeqLib);
}

void CKernel::GetEditContext (EEditElemType &outType, int &outIdx) const
{
	switch (m_UIState.Page)
	{
	case PagePerf: outType = EE_PART;     outIdx = (int) (m_UIState.nActivePart & 3); break;
	case PageOsc:  outType = EE_OSC;      outIdx = m_UIState.nSelOsc;  break;
	case PageFilt: outType = EE_FILTER;   outIdx = m_UIState.nSelFilt; break;
	case PageEnv:  outType = EE_ENV;      outIdx = m_UIState.nSelEnv;  break;
	case PageLfo:  outType = EE_LFO;      outIdx = m_UIState.nSelLfo;  break;
	case PageMod:  outType = EE_MOD_SLOT; outIdx = m_UIState.nModSlot; break;
	case PageFx:   outType = EE_FX;       outIdx = (m_UIState.nSelFx == 3) ? 2 : m_UIState.nSelFx; break;
	case PageArp:  outType = EE_ARP;      outIdx = 0;                  break;
	case PageSeq:  outType = EE_SEQ;      outIdx = 0;                  break;
	default:       outType = EE_NONE;     outIdx = 0;                  break;
	}
}

void CKernel::ShowToast (const char *pMsg, boolean bWarn)
{
	if (!pMsg) return;
	strncpy (m_UIState.ToastMsg, pMsg, sizeof (m_UIState.ToastMsg) - 1);
	m_UIState.ToastMsg[sizeof (m_UIState.ToastMsg) - 1] = '\0';
	m_UIState.bToastWarn = bWarn;
	m_nToastTicks = 400; // ~2.0s at 5ms loop tick
	m_bUIChanged = TRUE;
}

void CKernel::ApplyPatchSnapshot (unsigned nPart, const u8 pPatch[256])
{
	nPart &= 3;
	memcpy (m_PartPatch[nPart], pPatch, 256);
	m_Workers.PushPatch (nPart, pPatch);
	if (nPart == m_UIState.nActivePart)
	{
		memcpy (m_UIState.Patch, pPatch, 256);
		memcpy (m_ShadowPatch, pPatch, 256);
		m_UIState.nUnisonMode = m_UIState.Patch[97] % 3;
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteCopyScope (EClipScope eScope)
{
	EEditElemType eType = EE_NONE;
	int nIdx = 0;
	GetEditContext (eType, nIdx);
	if (eType == EE_NONE)
	{
		ShowToast ("NOTHING TO COPY ON THIS PAGE", TRUE);
		return;
	}
	if (eType == EE_PART) eScope = CS_PAGE;

	if (EditClipboardCopy (m_Clipboard, eType, nIdx, eScope, m_UIState.nActivePart, m_PartPatch[m_UIState.nActivePart & 3]))
	{
		if (eType == EE_PART)
		{
			m_ClipPartMeta = m_UIState.Parts[m_UIState.nActivePart & 3];
			m_bClipHasPartMeta = TRUE;
		}
		else
		{
			m_bClipHasPartMeta = FALSE;
		}
		CString msg;
		msg.Format ("%s COPIED", m_Clipboard.Label);
		ShowToast ((const char *) msg, FALSE);
	}
	else
	{
		ShowToast ("COPY NOT SUPPORTED HERE", TRUE);
	}
}

void CKernel::ExecutePaste (void)
{
	EEditElemType eType = m_PendingPasteType;
	int nIdx = m_PendingPasteIdx;
	unsigned dstP = m_UIState.nActivePart & 3;
	if (m_Clipboard.eScope == CS_EMPTY)
	{
		ShowToast ("CLIPBOARD EMPTY", TRUE);
		return;
	}
	u8 before[256], after[256];
	memcpy (before, m_PartPatch[dstP], 256);
	memcpy (after,  m_PartPatch[dstP], 256);
	unsigned nCopied = 0;
	if (!EditClipboardPaste (m_Clipboard, eType, nIdx, after, &nCopied))
	{
		ShowToast ("INCOMPATIBLE COPY TYPE", TRUE);
		return;
	}
	CString lbl;
	lbl.Format ("PASTE %s", m_Clipboard.Label);
	m_History.Push (dstP, before, after, (const char *) lbl, (ec_u32) m_nEditClockMs, -1);
	ApplyPatchSnapshot (dstP, after);

	// Full Part copy in MULTI also duplicates patch bank/slot & mixer settings so MULTI updates immediately!
	if (eType == EE_PART && m_bClipHasPartMeta)
	{
		TPerfPartUI &dst = m_UIState.Parts[dstP];
		dst.nBank      = m_ClipPartMeta.nBank;
		dst.nPatchIdx  = m_ClipPartMeta.nPatchIdx;
		dst.ucVol      = m_ClipPartMeta.ucVol;
		dst.ucPan      = m_ClipPartMeta.ucPan;
		dst.ucOutput   = m_ClipPartMeta.ucOutput;
		dst.ucMIDICh   = m_ClipPartMeta.ucMIDICh;
		dst.ucKeyLo    = m_ClipPartMeta.ucKeyLo;
		dst.ucKeyHi    = m_ClipPartMeta.ucKeyHi;
		dst.cTranspose = m_ClipPartMeta.cTranspose;

		m_Workers.m_ucPartVol[dstP]       = dst.ucVol;
		m_Workers.m_ucPartPan[dstP]       = dst.ucPan;
		m_Workers.m_ucPartOut[dstP]       = dst.ucOutput;
		m_Workers.m_ucPartMIDICh[dstP]    = dst.ucMIDICh;
		m_Workers.m_ucPartKeyLo[dstP]     = dst.ucKeyLo;
		m_Workers.m_ucPartKeyHi[dstP]     = dst.ucKeyHi;
		m_Workers.m_cPartTranspose[dstP]  = dst.cTranspose;

		m_UIState.nBank = dst.nBank;
		m_UIState.nPatchIdx = dst.nPatchIdx;
		m_UIState.nBrowserTop = (dst.nPatchIdx & ~7u);
	}
	ShowToast ("PASTE COMPLETED", FALSE);
}

void CKernel::ExecuteRecallPatch (void)
{
	unsigned nb = m_UIState.nBank % 26;
	unsigned ni = m_UIState.nPatchIdx & 127;
	const u8 *pStored = GetBankPtr (nb, ni);
	if (!pStored)
	{
		ShowToast ("RECALL FAILED", TRUE);
		return;
	}
	u8 before[256];
	memcpy (before, m_UIState.Patch, 256);
	CString lbl;
	lbl.Format ("RECALL %c%03u", (char) ('A' + nb), ni + 1);
	m_History.Push (m_UIState.nActivePart & 3, before, pStored, (const char *) lbl, (ec_u32) m_nEditClockMs, -1);
	ApplyPatchSnapshot (m_UIState.nActivePart & 3, pStored);
	CString msg;
	msg.Format ("RECALLED %c%03u", (char) ('A' + nb), ni + 1);
	ShowToast ((const char *) msg, FALSE);
}

static unsigned s_NoteOnMs[16][128];

void CKernel::BroadcastAllNotesOff (void)
{
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		memset (m_NoteHeld[p], 0xFF, 128);
		m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
	}
	memset (s_NoteOnMs, 0, sizeof (s_NoteOnMs));
}

void CKernel::BroadcastClock (u8 ucByte)
{
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		if (m_Workers.m_bPartEnabled[p])
		{
			m_Workers.PushEvent (p, PartEvtClock, ucByte, 0, 0);
		}
	}
}

void CKernel::InitPanelGPIO (void)
{
	for (unsigned i = 0; i < 4; i++)
	{
		m_RowPins[i].AssignPin (s_RowGPIO[i]);
		m_RowPins[i].SetMode (GPIOModeInputPullUp, TRUE);

		m_ColPins[i].AssignPin (s_ColGPIO[i]);
		m_ColPins[i].SetMode (GPIOModeInput, TRUE);
	}

	m_Pin22.AssignPin (22);
	m_Pin22.SetMode (GPIOModeOutput, TRUE);
	m_Pin22.Write (HIGH);	// Off during init; ScanPanelMatrix lights only active mode LED

	m_Pin24.AssignPin (24);
	m_Pin24.SetMode (GPIOModeOutput, TRUE);
	m_Pin24.Write (m_nKeyLedLevel ? LOW : HIGH);	// Active-LOW key backlight LEDs

	m_Pin27.AssignPin (27);
	m_Pin27.SetMode (GPIOModeOutput, TRUE);
	m_Pin27.Write (LOW);	// MIDI LED off initially
}

void CKernel::SetStatusToast (const char *pMsg)
{
	strncpy (m_UIState.StatusMsg, pMsg, sizeof (m_UIState.StatusMsg) - 1);
	m_UIState.StatusMsg[sizeof (m_UIState.StatusMsg) - 1] = '\0';
}

void CKernel::OpenModal (TModalType Type, const char *pTitle, const char *pBody)
{
	m_UIState.Modal = Type;
	strncpy (m_UIState.ModalTitle, pTitle, sizeof (m_UIState.ModalTitle) - 1);
	m_UIState.ModalTitle[sizeof (m_UIState.ModalTitle) - 1] = '\0';
	strncpy (m_UIState.ModalBody, pBody, sizeof (m_UIState.ModalBody) - 1);
	m_UIState.ModalBody[sizeof (m_UIState.ModalBody) - 1] = '\0';
	m_bUIChanged = TRUE;
}

boolean CKernel::LoadPrefsFromSD (void)
{
	if (!m_bSDReady) return FALSE;

	CPartitionManager PM (&m_EMMC, "emmc1");
	if (!PM.Initialize ()) return FALSE;

	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSCFG.BIN");
	if (h == 0)
	{
		FS.UnMount ();
		return FALSE;
	}

	u8 buf[24];
	unsigned nr = FS.FileRead (h, buf, sizeof (buf));
	FS.FileClose (h);
	FS.UnMount ();

	if (nr < 16 || memcmp (buf, "ESOSCFG1", 8) != 0) return FALSE;

	if (nr >= 17 && buf[8] >= 5)
	{
		m_bSoftThru = (buf[16] != 0) ? TRUE : FALSE;
		m_UIState.bSoftThru = m_bSoftThru;
	}
	if (nr >= 24 && buf[8] >= 10)
	{
		m_bSeqMidiOut = (buf[23] != 0) ? TRUE : FALSE;
		m_UIState.bSeqMidiOut = m_bSeqMidiOut;
	}
	if (nr >= 18 && buf[8] >= 6)
	{
		m_bMidiPreventSaver = (buf[17] != 0) ? TRUE : FALSE;
		m_UIState.bMidiPreventSaver = m_bMidiPreventSaver;
	}
	if (nr >= 19 && buf[8] >= 7)
	{
		u8 d = buf[18];
		if (d == 10 || d == 15 || d == 20 || d == 25 || d == 30)
		{
			m_nModalTimeoutDs = (unsigned) d;
			m_UIState.nModalTimeoutDs = m_nModalTimeoutDs;
		}
	}
	if (nr >= 22 && buf[8] >= 8)
	{
		if (buf[19] < 5u) { m_nMasterTuneIdx = (unsigned) buf[19]; m_UIState.nMasterTuneIdx = m_nMasterTuneIdx; }
		if (buf[20] < 12u) { m_nMicroScale = (unsigned) buf[20]; m_UIState.nMicroScale = m_nMicroScale; }
		if (buf[21] < 12u) { m_nMicroRoot = (unsigned) buf[21]; m_UIState.nMicroRoot = m_nMicroRoot; }
	}
	LoadVelCurvesFromSD ();
	LoadMidiLearnFromSD ();
	if (nr >= 23 && buf[8] >= 9 && buf[22] < 10u)
	{
		m_UIState.nVelCurveIdx = (unsigned) buf[22];
		if (m_UIState.nVelCurveIdx >= 6u) m_UIState.nVelCustomSel = m_UIState.nVelCurveIdx - 6u;
	}
	ApplyVelCurve (m_UIState.nVelCurveIdx);

	if (buf[9] < (u8) LangCount)
	{
		m_Lang = (TUILang) buf[9];
		m_UIState.Lang = m_Lang;
	}
	if (buf[10] == 0 || buf[10] == 1 || buf[10] == 3 || buf[10] == 5 || buf[10] == 10)
	{
		m_nScreenSaverMin = (unsigned) buf[10];
		m_UIState.nScreenSaverMin = m_nScreenSaverMin;
	}
	if (buf[11] < 8)
	{
		m_nTDMShift = 2;
		m_UIState.nTDMShift = m_nTDMShift;
	}
	if (buf[12] <= 100 && buf[8] >= 2)
	{
		m_nOutGainPct = (unsigned) buf[12];
		m_UIState.nOutGainPct = m_nOutGainPct;
	}
	if (buf[8] >= 3)
	{
		if (buf[13] >= 10 && buf[13] <= 100)
		{
			m_nBacklightPct = (unsigned) buf[13];
			m_UIState.nBacklightPct = m_nBacklightPct;
		}
		if (buf[14] <= 6)
		{
			m_nAngleComp = (unsigned) buf[14];
			m_UIState.nAngleComp = m_nAngleComp;
		}
	}
	if (buf[8] >= 4)
	{
		m_nKeyLedLevel = (buf[15] != 0) ? 1u : 0u;
		m_UIState.nKeyLedLevel = m_nKeyLedLevel;
	}
	return TRUE;
}

void CKernel::ApplyBacklight (unsigned nPct)
{
	if (nPct > 100u) nPct = 100u;
	CBcmPropertyTags Tags;
	TPropertyTagSimple Tag;
	Tag.nValue = (nPct * 255u) / 100u;
	Tags.GetTag (PROPTAG_SET_BACKLIGHT, &Tag, sizeof Tag);
}

void CKernel::ResyncDAC (void)
{
	// Toggle between proven alignments (2 <-> 6) AND perform full DMA + PCM FIFO Clock-Last resync
	m_nTDMShift = (m_nTDMShift == 2u) ? 6u : 2u;
	m_UIState.nTDMShift = m_nTDMShift;
	if (m_pSound != 0)
	{
		BroadcastAllNotesOff ();
		m_pSound->SetTDMShift (m_nTDMShift);
		m_pSound->HardwareResync ();
	}
	CString msg; msg.Format ("DAC SYNC: %u", m_nTDMShift);
	ShowToast ((const char *) msg, FALSE);
}

void CKernel::SilenceDACForReboot (void)
{
	// Smooth 25-step ramp down to 0 before pure digital zeros, then clamp DOUT (GPIO 21) LOW.
	if (m_pSound != 0)
	{
		unsigned g = m_nOutGainPct;
		while (g > 0)
		{
			g = (g > 4u) ? (g - 4u) : 0u;
			m_pSound->SetOutGainPct (g);
			m_Timer.MsDelay (1);
		}
		m_pSound->SetOutGainPct (0);
	}
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		m_Workers.m_bPartEnabled[p] = FALSE;
	}
	m_Timer.MsDelay (80);
	if (m_pSound != 0)
	{
		m_pSound->StopCleanAligned ();
	}
	// Mark warm software reboot so next boot selects DAC SYNC = 6 (cold boot uses 2)
	if (m_bSDReady)
	{
		CPartitionManager PM (&m_EMMC, "emmc1");
		if (PM.Initialize ())
		{
			CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
			if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
			if (pPart != 0)
			{
				CFATFileSystem FS;
				if (FS.Mount (pPart))
				{
					unsigned h = FS.FileCreate ("ESSOSRBT.FLG");
					if (h != 0)
					{
						u8 flg = 'R';
						FS.FileWrite (h, &flg, 1);
						FS.FileClose (h);
					}
					FS.UnMount ();
				}
			}
		}
	}
	m_Timer.MsDelay (15);
}

boolean CKernel::SavePrefsToSD (void)
{
	if (!m_bSDReady) return FALSE;

	CPartitionManager PM (&m_EMMC, "emmc1");
	if (!PM.Initialize ()) return FALSE;

	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileCreate ("ESSOSCFG.BIN");
	if (h == 0)
	{
		FS.UnMount ();
		return FALSE;
	}

	u8 buf[24];
	memset (buf, 0, sizeof (buf));
	memcpy (buf, "ESOSCFG1", 8);
	buf[8] = 10; // version 10 (adds SeqMidiOut)
	buf[9] = (u8) m_Lang;
	buf[10] = (u8) m_nScreenSaverMin;
	buf[11] = (u8) (m_nTDMShift & 7u);
	buf[12] = (u8) (m_nOutGainPct > 100u ? 100u : m_nOutGainPct);
	buf[13] = (u8) (m_nBacklightPct > 100u ? 100u : m_nBacklightPct);
	buf[14] = (u8) (m_nAngleComp <= 6u ? m_nAngleComp : 0u);
	buf[15] = m_nKeyLedLevel ? 1 : 0;
	buf[16] = m_bSoftThru ? 1 : 0;
	buf[17] = m_bMidiPreventSaver ? 1 : 0;
	buf[18] = (u8) m_nModalTimeoutDs;
	buf[19] = (u8) (m_nMasterTuneIdx < 5u ? m_nMasterTuneIdx : 2u);
	buf[20] = (u8) (m_nMicroScale < 12u ? m_nMicroScale : 0u);
	buf[21] = (u8) (m_nMicroRoot % 12u);
	buf[22] = (u8) (m_UIState.nVelCurveIdx < 10u ? m_UIState.nVelCurveIdx : 0u);
	buf[23] = m_bSeqMidiOut ? 1 : 0;

	boolean bOK = (FS.FileWrite (h, buf, 24) == 24);
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

static float FastSqrtf (float x)
{
	if (x <= 0.0f) return 0.0f;
	float r = x;
	for (int i = 0; i < 6; i++) r = 0.5f * (r + x / r);
	return r;
}

void CKernel::BuildVelCurveLUT (unsigned nIdx, u8 outLUT[128])
{
	outLUT[0] = 0;
	if (nIdx >= 6u && nIdx < 10u)
	{
		unsigned slot = nIdx - 6u;
		memcpy (outLUT, m_UIState.VelCustomLUT[slot], 128);
		return;
	}
	for (unsigned i = 1; i < 128; i++)
	{
		float x = (float) i / 127.0f;
		float y = x;
		switch (nIdx)
		{
		case 1: y = FastSqrtf (x); break;                         // SOFT
		case 2: y = x * x; break;                                 // HARD
		case 3: y = FastSqrtf (FastSqrtf (x)); break;             // LOG (fast initial rise)
		case 4: y = x * x * x; break;                             // EXP (steep top)
		case 5: y = 100.0f / 127.0f; break;                       // FIXED 100
		default: y = x; break;                                    // LINEAR
		}
		int iv = (int) (y * 127.0f + 0.5f);
		if (iv < 1) iv = 1;
		if (iv > 127) iv = 127;
		outLUT[i] = (u8) iv;
	}
}

void CKernel::ApplyVelCurve (unsigned nIdx)
{
	if (nIdx >= 10u) nIdx = 0u;
	m_UIState.nVelCurveIdx = nIdx;
	if (nIdx >= 6u) m_UIState.nVelCustomSel = nIdx - 6u;
	BuildVelCurveLUT (nIdx, m_UIState.VelActiveLUT);
}

boolean CKernel::LoadVelCurvesFromSD (void)
{
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;
	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;
	unsigned h = FS.FileOpen ("ESSOSVEL.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }
	u8 hdr[8];
	if (FS.FileRead (h, hdr, 8) != 8 || memcmp (hdr, "ESOSVEL1", 8) != 0)
	{
		FS.FileClose (h); FS.UnMount (); return FALSE;
	}
	for (unsigned i = 0; i < 4; i++)
	{
		FS.FileRead (h, m_UIState.VelCustomNames[i], 16);
		m_UIState.VelCustomNames[i][15] = '\0';
		FS.FileRead (h, m_UIState.VelCustomLUT[i], 128);
	}
	FS.FileClose (h);
	FS.UnMount ();
	return TRUE;
}

boolean CKernel::SaveVelCurvesToSD (void)
{
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;
	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;
	unsigned h = FS.FileCreate ("ESSOSVEL.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }
	const char *hdr = "ESOSVEL1";
	boolean bOK = (FS.FileWrite (h, hdr, 8) == 8);
	for (unsigned i = 0; i < 4 && bOK; i++)
	{
		bOK = (FS.FileWrite (h, m_UIState.VelCustomNames[i], 16) == 16)
		   && (FS.FileWrite (h, m_UIState.VelCustomLUT[i], 128) == 128);
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::LoadMidiLearnFromSD (void)
{
	if (!m_pLearnLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;
	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;
	unsigned h = FS.FileOpen ("ESSOSMLN.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }
	u8 hdr[12];
	if (FS.FileRead (h, hdr, 12) != 12 || memcmp (hdr, "ESOSMLN1", 8) != 0 || hdr[8] != 1u)
	{
		FS.FileClose (h); FS.UnMount (); return FALSE;
	}
	boolean bOK = (FS.FileRead (h, &m_LearnActive, sizeof (m_LearnActive)) == sizeof (m_LearnActive));
	if (bOK)
	{
		unsigned libBytes = sizeof (TMidiLearnSet) * MIDI_LEARN_LIB_SLOTS;
		bOK = (FS.FileRead (h, m_pLearnLib, libBytes) == libBytes);
	}
	FS.FileClose (h);
	FS.UnMount ();
	if (!bOK)
	{
		MidiLearnInitLibrary (m_pLearnLib);
		m_LearnActive = m_pLearnLib[0];
		m_nLearnActiveSlot = 0;
		m_UIState.nLearnActiveSlot = 0;
		return FALSE;
	}
	m_nLearnActiveSlot = (unsigned) (hdr[9] & 0x0Fu);
	m_UIState.nLearnActiveSlot = m_nLearnActiveSlot;
	for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
	{
		if (m_LearnActive.Entries[i].ucUsed) MidiLearnClampEntry (m_LearnActive.Entries[i]);
	}
	m_LearnActive.szName[sizeof (m_LearnActive.szName) - 1u] = '\0';
	MidiLearnSetRecount (m_LearnActive);
	for (unsigned s = 0; s < MIDI_LEARN_LIB_SLOTS; s++)
	{
		for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
		{
			if (m_pLearnLib[s].Entries[i].ucUsed) MidiLearnClampEntry (m_pLearnLib[s].Entries[i]);
		}
		m_pLearnLib[s].szName[sizeof (m_pLearnLib[s].szName) - 1u] = '\0';
		MidiLearnSetRecount (m_pLearnLib[s]);
	}
	if (!m_pLearnLib[0].ucUsed)
	{
		m_pLearnLib[0].ucUsed = 1;
		strncpy (m_pLearnLib[0].szName, "DEFAULT", 16);
		m_pLearnLib[0].szName[16] = '\0';
	}
	return TRUE;
}

boolean CKernel::SaveMidiLearnToSD (void)
{
	if (!m_pLearnLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;
	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;
	unsigned h = FS.FileCreate ("ESSOSMLN.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }
	u8 hdr[12];
	memcpy (hdr, "ESOSMLN1", 8);
	hdr[8]  = 1u;
	hdr[9]  = (u8) (m_nLearnActiveSlot & 0x0Fu);
	hdr[10] = 0u;
	hdr[11] = 0u;
	unsigned libBytes = sizeof (TMidiLearnSet) * MIDI_LEARN_LIB_SLOTS;
	boolean bOK = (FS.FileWrite (h, hdr, 12) == 12)
		   && (FS.FileWrite (h, &m_LearnActive, sizeof (m_LearnActive)) == sizeof (m_LearnActive))
		   && (FS.FileWrite (h, m_pLearnLib, libBytes) == libBytes);
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

void CKernel::ApplyMidiLearnTarget (const TMidiLearnEntry &e, int nMapped)
{
	unsigned p = (e.ucPart == 0) ? (m_UIState.nActivePart & 3u) : ((e.ucPart - 1u) & 3u);
	switch (e.ucTarget)
	{
	case MLT_SYNTH_PARAM:
		{
			if (nMapped < 0) nMapped = 0;
			if (nMapped > 127) nMapped = 127;
			u8 newV = (u8) nMapped;
			m_PartPatch[p][e.ucParam] = newV;
			if (p == (m_UIState.nActivePart & 3u))
			{
				m_UIState.Patch[e.ucParam] = newV;
				m_ShadowPatch[e.ucParam] = newV;
				if (e.ucParam == 97u)
					m_UIState.nUnisonMode = (newV == 0) ? 0u : (newV == 1 ? 1u : 2u);
			}
			m_Workers.PushEvent (p, PartEvtParam, e.ucParam, newV, 0);
			if (m_UIState.cLiveCut[p] != 0 || m_UIState.cLiveDecay != 0)
			{
				if (e.ucParam == 40 || e.ucParam == 41 || e.ucParam == 51 || e.ucParam == 55 ||
				    e.ucParam == 58 || e.ucParam == 60 || e.ucParam == 63 || e.ucParam == 160)
				{
					ApplyLivePartOffsets (p);
				}
			}
		}
		break;
	case MLT_PART_VOL:
		if (nMapped < 0) nMapped = 0;
		if (nMapped > 127) nMapped = 127;
		m_UIState.Parts[p].ucVol = (u8) nMapped;
		m_Workers.m_ucPartVol[p] = (u8) nMapped;
		break;
	case MLT_PART_PAN:
		if (nMapped < 0) nMapped = 0;
		if (nMapped > 127) nMapped = 127;
		m_UIState.Parts[p].ucPan = (u8) nMapped;
		m_Workers.m_ucPartPan[p] = (u8) nMapped;
		break;
	case MLT_PART_MUTE:
		{
			boolean bEn = (nMapped == 0);
			boolean bWas = m_Workers.m_bPartEnabled[p];
			m_Workers.m_bPartEnabled[p] = bEn;
			m_UIState.Parts[p].bEnabled = bEn;
			if (bWas && !bEn) m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
		}
		break;
	case MLT_PART_SOLO:
		{
			boolean bS = (nMapped != 0);
			m_Workers.m_bPartSolo[p] = bS;
			m_UIState.Parts[p].bSolo = bS;
		}
		break;
	case MLT_LIVE_CUT:
		if (nMapped < -64) nMapped = -64;
		if (nMapped > 63) nMapped = 63;
		m_UIState.cLiveCut[p] = (s8) nMapped;
		ApplyLivePartOffsets (p);
		break;
	case MLT_LIVE_DJFLT:
		if (nMapped < -64) nMapped = -64;
		if (nMapped > 63) nMapped = 63;
		m_UIState.cLiveDJFilter = (s8) nMapped;
		if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, FALSE);
		break;
	case MLT_LIVE_SPACE:
		if (nMapped < 0) nMapped = 0;
		if (nMapped > 100) nMapped = 100;
		m_UIState.ucLiveSpace = (u8) nMapped;
		if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, FALSE);
		break;
	case MLT_LIVE_DECAY:
		if (nMapped < -64) nMapped = -64;
		if (nMapped > 63) nMapped = 63;
		m_UIState.cLiveDecay = (s8) nMapped;
		m_Drums.SetLiveDecay (nMapped);
		for (unsigned k = 0; k < PERF_PARTS; k++) ApplyLivePartOffsets (k);
		break;
	case MLT_LIVE_BPM:
		if (nMapped < 40) nMapped = 40;
		if (nMapped > 240) nMapped = 240;
		m_UIState.nBPM = (unsigned) nMapped;
		for (unsigned k = 0; k < PERF_PARTS; k++) m_Seq[k].SetBPM (m_UIState.nBPM);
		m_Drums.SetBPM (m_UIState.nBPM);
		if (m_pSound) m_pSound->SetLiveBPM (m_UIState.nBPM);
		break;
	case MLT_LIVE_MUTE:
		{
			unsigned bit = e.ucParam % 6u;
			unsigned mask = m_Song.GetLiveMuteMask ();
			if (nMapped != 0) mask |= (1u << bit);
			else              mask &= ~(1u << bit);
			m_Song.SetLiveMuteMask (mask);
		}
		break;
	case MLT_LIVE_ROLL:
		m_Song.SetRoll (nMapped != 0);
		break;
	case MLT_LIVE_FILL:
		m_Song.SetFill (nMapped != 0);
		break;
	case MLT_LIVE_RST_FX:
		{
			boolean bHi = (nMapped != 0);
			if (bHi && !m_bLearnRstFxPrev)
			{
				if (m_Song.IsRollQuantized () && m_Song.IsPlaying ())
					m_Song.ArmResetFX (!m_Song.IsResetFXWaiting ());
				else
					ExecuteLiveResetFX ();
			}
			m_bLearnRstFxPrev = bHi;
		}
		break;
	case MLT_OUT_GAIN:
		if (nMapped < 0) nMapped = 0;
		if (nMapped > 100) nMapped = 100;
		m_nOutGainPct = (unsigned) nMapped;
		m_UIState.nOutGainPct = m_nOutGainPct;
		if (m_pSound) m_pSound->SetOutGainPct (m_nOutGainPct);
		break;
	default:
		break;
	}
}

int CKernel::GetMidiLearnCurrentValue (const TMidiLearnEntry &e) const
{
	unsigned p = (e.ucPart == 0) ? (m_UIState.nActivePart & 3u) : ((unsigned) (e.ucPart - 1u) & 3u);
	switch (e.ucTarget)
	{
	case MLT_SYNTH_PARAM: return (int) m_PartPatch[p][e.ucParam];
	case MLT_PART_VOL:    return (int) m_UIState.Parts[p].ucVol;
	case MLT_PART_PAN:    return (int) m_UIState.Parts[p].ucPan;
	case MLT_PART_MUTE:   return m_UIState.Parts[p].bEnabled ? 0 : 1;
	case MLT_PART_SOLO:   return m_UIState.Parts[p].bSolo ? 1 : 0;
	case MLT_LIVE_CUT:    return (int) m_UIState.cLiveCut[p];
	case MLT_LIVE_DJFLT:  return (int) m_UIState.cLiveDJFilter;
	case MLT_LIVE_SPACE:  return (int) m_UIState.ucLiveSpace;
	case MLT_LIVE_DECAY:  return (int) m_UIState.cLiveDecay;
	case MLT_LIVE_BPM:    return (int) m_UIState.nBPM;
	case MLT_LIVE_MUTE:   return (m_Song.GetLiveMuteMask () & (1u << (e.ucParam % 6u))) ? 1 : 0;
	case MLT_LIVE_ROLL:   return m_Song.IsRollActive () ? 1 : 0;
	case MLT_LIVE_FILL:   return m_Song.IsFillActive () ? 1 : 0;
	case MLT_LIVE_RST_FX: return m_Song.IsResetFXWaiting () ? 1 : 0;
	case MLT_OUT_GAIN:    return (int) m_nOutGainPct;
	default:              return (int) e.sSysMin;
	}
}

boolean CKernel::ApplyMidiLearnCC (u8 ucCh, u8 ucCC, u8 ucVal)
{
	boolean bConsumed = FALSE;
	for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
	{
		const TMidiLearnEntry &e = m_LearnActive.Entries[i];
		if (!e.ucUsed || e.ucDisabled || e.ucCC >= 120u) continue;
		if (e.ucCC == ucCC && (e.ucMidiCh == 0 || e.ucMidiCh == ucCh))
		{
			int nMapped = MidiLearnMapCC (e, ucVal);
			ApplyMidiLearnTarget (e, nMapped);
			bConsumed = TRUE;
		}
	}
	if (bConsumed) m_bLearnUIDirty = TRUE;
	return bConsumed;
}

static float FastLog2f (float x)
{
	if (x <= 0.0f) return 0.0f;
	float res = 0.0f;
	while (x >= 2.0f) { x *= 0.5f; res += 1.0f; }
	while (x < 1.0f)  { x *= 2.0f; res -= 1.0f; }
	// x in [1, 2): log2(x) = ln(x) / ln(2) via atanh series on y = (x-1)/(x+1)
	float y = (x - 1.0f) / (x + 1.0f);
	float y2 = y * y;
	float ln = 2.0f * y * (1.0f + y2 * (0.3333333f + y2 * (0.2f + y2 * 0.1428571f)));
	return res + ln * 1.44269504f;
}

static const float s_MicroScales[12][12] = {
	// 0: 12-TET
	{ 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f },
	// 1: Just Intonation (Ptolemy 5-limit)
	{ 0.f, 11.73f, 3.91f, 15.64f, -13.69f, -1.96f, -9.78f, 1.96f, 13.69f, -15.64f, -3.91f, -11.73f },
	// 2: Pythagorean (3-limit)
	{ 0.f, -9.78f, 3.91f, -5.87f, 7.82f, -1.96f, 11.73f, 1.96f, -7.82f, 5.87f, -3.91f, 9.78f },
	// 3: Quarter-Comma Meantone
	{ 0.f, -24.0f, -6.84f, 10.26f, -13.69f, 3.42f, -20.53f, -3.42f, -27.37f, -10.26f, 6.84f, -17.11f },
	// 4: Werckmeister III
	{ 0.f, -9.78f, -7.82f, -5.87f, -9.78f, -1.96f, -11.73f, -3.91f, -7.82f, -11.73f, -3.91f, -7.82f },
	// 5: Kirnberger III
	{ 0.f, -9.78f, -6.84f, -5.87f, -13.69f, -1.96f, -9.78f, -3.42f, -7.82f, -10.26f, -3.91f, -11.73f },
	// 6: Vallotti & Young
	{ 0.f, -5.87f, -3.91f, -1.96f, -7.82f, 1.96f, -7.82f, -1.96f, -3.91f, -5.87f, 0.f, -5.87f },
	// 7: Young (1799)
	{ 0.f, -9.78f, -3.91f, -5.87f, -7.82f, -1.96f, -11.73f, -1.96f, -7.82f, -5.87f, -3.91f, -9.78f },
	// 8: Arabic Maqam Rast (E half-flat, B half-flat)
	{ 0.f, 0.f, 3.91f, 0.f, -50.0f, -1.96f, 0.f, 1.96f, 0.f, 0.f, 0.f, -50.0f },
	// 9: Arabic Maqam Bayati (D half-flat, Bb)
	{ 0.f, 0.f, -50.0f, 0.f, 0.f, -1.96f, 0.f, 1.96f, 0.f, -50.0f, -3.91f, 0.f },
	// 10: Pelog Gamelan inspired 12-note mapping
	{ 0.f, 20.f, -35.f, 0.f, 15.f, -25.f, 30.f, -15.f, 10.f, -40.f, -5.f, 25.f },
	// 11: Harry Partch 12-tone subset
	{ 0.f, -2.0f, 3.91f, 15.64f, -13.69f, -1.96f, -48.68f, 1.96f, 40.53f, -15.64f, -3.91f, -11.73f }
};

void CKernel::ApplyMicroTuning (void)
{
	static const float s_Hz[5] = { 415.0f, 432.0f, 440.0f, 442.0f, 444.0f };
	unsigned tIdx = (m_nMasterTuneIdx < 5u) ? m_nMasterTuneIdx : 2u;
	sy_set_master_tune (s_Hz[tIdx]);

	float cents128[128];
	unsigned root = m_nMicroRoot % 12u;
	if (m_nMicroScale == 12u && m_bHasCustomSCL)
	{
		for (unsigned n = 0; n < 128; n++) cents128[n] = m_CustomSCLCents[n];
		for (unsigned k = 0; k < 12; k++) m_UIState.MicroCents12[k] = m_CustomSCLCents[60u + k];
	}
	else
	{
		unsigned sc = (m_nMicroScale < 12u) ? m_nMicroScale : 0u;
		for (unsigned n = 0; n < 128; n++)
		{
			unsigned deg = (n + 12u - root) % 12u;
			cents128[n] = s_MicroScales[sc][deg];
		}
		for (unsigned k = 0; k < 12; k++)
		{
			unsigned deg = (k + 12u - root) % 12u;
			m_UIState.MicroCents12[k] = s_MicroScales[sc][deg];
		}
	}
	sy_set_micro_cents (cents128);
}

static boolean EndsWithSCL (const char *pName)
{
	unsigned len = strlen (pName);
	if (len < 4) return FALSE;
	char a = pName[len - 4], b = pName[len - 3], c = pName[len - 2], d = pName[len - 1];
	if (b >= 'a' && b <= 'z') b = (char) (b - 32);
	if (c >= 'a' && c <= 'z') c = (char) (c - 32);
	if (d >= 'a' && d <= 'z') d = (char) (d - 32);
	return (a == '.' && b == 'S' && c == 'C' && d == 'L');
}

static float ParseFloatSimple (const char *&p)
{
	while (*p == ' ' || *p == '\t') p++;
	float sign = 1.0f;
	if (*p == '-') { sign = -1.0f; p++; }
	else if (*p == '+') p++;
	float v = 0.0f;
	while (*p >= '0' && *p <= '9') { v = v * 10.0f + (float) (*p - '0'); p++; }
	if (*p == '.')
	{
		p++;
		float f = 0.1f;
		while (*p >= '0' && *p <= '9') { v += (float) (*p - '0') * f; f *= 0.1f; p++; }
	}
	return sign * v;
}

boolean CKernel::LoadSCLFromUSB (void)
{
	CDevice *pUSB = AcquireUSBDrive ();
	if (pUSB == 0) { ShowToast ("No USB drive found", TRUE); return FALSE; }

	CFATFileSystem FS;
	if (!FS.Mount (pUSB)) { ShowToast ("USB mount failed", TRUE); return FALSE; }

	TDirentry Entry;
	TFindCurrentEntry Cur;
	char foundName[16]; foundName[0] = '\0';
	for (unsigned ok = FS.RootFindFirst (&Entry, &Cur); ok != 0; ok = FS.RootFindNext (&Entry, &Cur))
	{
		if (EndsWithSCL (Entry.chTitle))
		{
			strncpy (foundName, Entry.chTitle, sizeof (foundName) - 1);
			foundName[sizeof (foundName) - 1] = '\0';
			break;
		}
	}
	if (!foundName[0])
	{
		FS.UnMount ();
		ShowToast ("No .SCL file on USB:/", TRUE);
		return FALSE;
	}

	unsigned h = FS.FileOpen (foundName);
	if (h == 0) { FS.UnMount (); ShowToast ("Cannot open .SCL", TRUE); return FALSE; }

	static char s_SCLBuf[4096];
	unsigned nr = FS.FileRead (h, s_SCLBuf, sizeof (s_SCLBuf) - 1);
	FS.FileClose (h);
	FS.UnMount ();
	if (nr == 0 || nr >= sizeof (s_SCLBuf)) { ShowToast ("Invalid .SCL file", TRUE); return FALSE; }
	s_SCLBuf[nr] = '\0';

	// Parse Scala format: skip '!' comment lines; line 0 = desc, line 1 = count, next N = cents/ratios
	float degrees[128];
	unsigned nDeg = 0;
	unsigned stage = 0; // 0=desc, 1=count, 2=values
	unsigned expected = 0;
	const char *p = s_SCLBuf;
	while (*p)
	{
		const char *ls = p;
		while (*p && *p != '\n' && *p != '\r') p++;
		const char *le = p;
		while (*p == '\n' || *p == '\r') p++;
		while (ls < le && (*ls == ' ' || *ls == '\t')) ls++;
		if (ls >= le || *ls == '!') continue;

		if (stage == 0) { stage = 1; continue; }
		if (stage == 1)
		{
			const char *q = ls;
			expected = (unsigned) ParseFloatSimple (q);
			if (expected == 0 || expected > 128) { ShowToast ("Bad .SCL note count", TRUE); return FALSE; }
			stage = 2;
			continue;
		}
		if (nDeg < expected && nDeg < 128)
		{
			const char *q = ls;
			boolean hasDot = FALSE, hasSlash = FALSE;
			for (const char *t = ls; t < le && *t != ' ' && *t != '\t'; t++)
			{
				if (*t == '.') hasDot = TRUE;
				else if (*t == '/') hasSlash = TRUE;
			}
			float cents = 0.0f;
			if (hasDot)
			{
				cents = ParseFloatSimple (q);
			}
			else if (hasSlash)
			{
				float num = ParseFloatSimple (q);
				if (*q == '/') q++;
				float den = ParseFloatSimple (q);
				if (den > 0.0f && num > 0.0f) cents = 1200.0f * FastLog2f (num / den);
			}
			else
			{
				float num = ParseFloatSimple (q);
				if (num > 0.0f) cents = 1200.0f * FastLog2f (num);
			}
			degrees[nDeg++] = cents;
		}
	}
	if (nDeg == 0) { ShowToast ("Empty .SCL scale", TRUE); return FALSE; }

	float period = degrees[nDeg - 1];
	if (period <= 0.0f) period = 1200.0f;
	int rootNote = 60 + (int) (m_nMicroRoot % 12u);
	for (int n = 0; n < 128; n++)
	{
		int rel = n - rootNote;
		int oct = 0;
		while (rel < 0) { rel += (int) nDeg; oct--; }
		while (rel >= (int) nDeg) { rel -= (int) nDeg; oct++; }
		float degCents = (rel == 0) ? 0.0f : degrees[rel - 1];
		float totalCents = (float) oct * period + degCents;
		float eqCents = (float) (n - rootNote) * 100.0f;
		m_CustomSCLCents[n] = totalCents - eqCents;
	}
	m_bHasCustomSCL = TRUE;
	strncpy (m_CustomSCLName, foundName, sizeof (m_CustomSCLName) - 1);
	m_CustomSCLName[sizeof (m_CustomSCLName) - 1] = '\0';
	strncpy (m_UIState.MicroCustomName, m_CustomSCLName, sizeof (m_UIState.MicroCustomName) - 1);
	m_UIState.MicroCustomName[sizeof (m_UIState.MicroCustomName) - 1] = '\0';
	m_nMicroScale = 12u;
	m_UIState.nMicroScale = 12u;
	ApplyMicroTuning ();
	CString msg; msg.Format ("Loaded %s (%u notes)", foundName, nDeg);
	ShowToast ((const char *) msg, FALSE);
	return TRUE;
}

boolean CKernel::LoadBanksFromSD (void)
{
	if (!m_bSDReady || m_pBanks == 0) return FALSE;

	CPartitionManager PM (&m_EMMC, "emmc1");
	if (!PM.Initialize ()) return FALSE;

	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSBNK.BIN");
	if (h == 0)
	{
		FS.UnMount ();
		return FALSE;
	}

	u8 hdr[16];
	unsigned nr = FS.FileRead (h, hdr, 16);
	boolean bOK = (nr == 16 && memcmp (hdr, "ESOSBNK1", 8) == 0);
	if (bOK)
	{
		unsigned nUsed = FS.FileRead (h, m_BankUsed, sizeof (m_BankUsed));
		bOK = (nUsed == sizeof (m_BankUsed));
	}
	if (bOK)
	{
		const unsigned nTotal = 26u * 128u * 256u;
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned got = FS.FileRead (h, m_pBanks + nDone, nChunk);
			if (got == 0 || got == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += got;
		}
	}

	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::SaveBanksToSD (const char *pSubMsg)
{
	if (!m_bSDReady || m_pBanks == 0)
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_SAVED_RAM));
		return FALSE;
	}

	// Show blocking warning banner BEFORE touching the microSD!
	m_UI.DrawSavingBanner (pSubMsg, m_Lang);

	CPartitionManager PM (&m_EMMC, "emmc1");
	if (!PM.Initialize ())
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_SD_PART));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0)
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_SD_DEV));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	CFATFileSystem FS;
	if (!FS.Mount (pPart))
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_SD_MOUNT));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	unsigned h = FS.FileCreate ("ESSOSBNK.BIN");
	if (h == 0)
	{
		FS.UnMount ();
		SetStatusToast (I18nT (m_Lang, K_TOAST_SD_CREATE));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	u8 hdr[16];
	memset (hdr, 0, sizeof (hdr));
	memcpy (hdr, "ESOSBNK1", 8);
	hdr[8] = 2; // version 1

	boolean bOK = (FS.FileWrite (h, hdr, 16) == 16);
	if (bOK)
	{
		bOK = (FS.FileWrite (h, m_BankUsed, sizeof (m_BankUsed)) == sizeof (m_BankUsed));
	}
	if (bOK)
	{
		const unsigned nTotal = 26u * 128u * 256u;
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned wr = FS.FileWrite (h, m_pBanks + nDone, nChunk);
			if (wr == 0 || wr == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += wr;
		}
	}

	FS.FileClose (h);
	FS.UnMount ();

	if (!bOK) SetStatusToast (I18nT (m_Lang, K_TOAST_SD_WRITE));
	m_bUIChanged = TRUE;
	return bOK;
}

// ============================================================================
// Performance Bank Manager (32 slots, SD:/ESSOSPRF.BIN)
// ============================================================================
void CKernel::InitDefaultPerfs (void)
{
	if (!m_pPerfs) return;
	memset (m_pPerfs, 0, sizeof (TPerformance) * PERF_BANK_COUNT);
	for (unsigned i = 0; i < PERF_BANK_COUNT; i++)
	{
		CString nm;
		nm.Format ("--- Empty ---");
		strncpy (m_pPerfs[i].szName, (const char *) nm, 16);
		m_pPerfs[i].szName[16] = 0;
		m_pPerfs[i].nBPM = 120;
	}
}

const char *CKernel::GetPerfName (unsigned nIdx, char *pBuf)
{
	if (!s_pThis || !s_pThis->m_pPerfs || nIdx >= PERF_BANK_COUNT)
	{
		strcpy (pBuf, "---");
		return pBuf;
	}
	memcpy (pBuf, s_pThis->m_pPerfs[nIdx].szName, 17);
	return pBuf;
}

boolean CKernel::IsPerfUsed (unsigned nIdx)
{
	if (!s_pThis || !s_pThis->m_pPerfs || nIdx >= PERF_BANK_COUNT) return FALSE;
	return s_pThis->m_pPerfs[nIdx].ucUsed != 0;
}

const TPerfPartUI *CKernel::GetPerfPart (unsigned nIdx, unsigned nPart)
{
	if (!s_pThis || !s_pThis->m_pPerfs || nIdx >= PERF_BANK_COUNT || nPart >= PERF_PARTS) return 0;
	if (!s_pThis->m_pPerfs[nIdx].ucUsed) return 0;
	return &s_pThis->m_pPerfs[nIdx].Parts[nPart];
}

const char *CKernel::GetPerfPartPatchName (unsigned nIdx, unsigned nPart, char *pBuf)
{
	if (!s_pThis || !s_pThis->m_pPerfs || nIdx >= PERF_BANK_COUNT || nPart >= PERF_PARTS || !s_pThis->m_pPerfs[nIdx].ucUsed)
	{
		strcpy (pBuf, "---");
		return pBuf;
	}
	const u8 *p = s_pThis->m_pPerfs[nIdx].Patch[nPart];
	for (int i = 0; i < 10; i++)
	{
		u8 c = p[240 + i];
		pBuf[i] = (c >= 32 && c < 127) ? (char) c : ' ';
	}
	pBuf[10] = 0;
	return pBuf;
}

boolean CKernel::LoadPerfsFromSD (void)
{
	if (!m_bSDReady || !m_pPerfs) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSPRF.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	boolean bOK = (FS.FileRead (h, hdr, 16) == 16) && (memcmp (hdr, "ESOSPRF1", 8) == 0);
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TPerformance) * PERF_BANK_COUNT);
		u8 *pDst = (u8 *) m_pPerfs;
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned rd = FS.FileRead (h, pDst + nDone, nChunk);
			if (rd == 0 || rd == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += rd;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	if (!bOK) InitDefaultPerfs ();
	return bOK;
}

boolean CKernel::LoadSongFromSD (void)
{
	if (!m_bSDReady) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSSNG.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	boolean bOK = (FS.FileRead (h, hdr, 16) == 16) && (memcmp (hdr, "ESOSSNG1", 8) == 0) && (hdr[8] >= 6);
	if (bOK && hdr[8] == 6)
	{
		// Legacy v6 (no FILL fields): convert song by song, FILL = AUTO
		TSong &sg = m_Song.GetSong ();
		TSongV6 old;
		bOK = (FS.FileRead (h, &old, sizeof (TSongV6)) == sizeof (TSongV6));
		if (bOK)
		{
			CSongEngine::ConvertV6 (old, sg);
			sg.ucRollSpeed &= 7u;
			if (m_pSongLib)
			{
				for (unsigned i = 0; i < SONG_LIB_COUNT; i++)
				{
					if (FS.FileRead (h, &old, sizeof (TSongV6)) != sizeof (TSongV6)) break;
					CSongEngine::ConvertV6 (old, m_pSongLib[i]);
					m_pSongLib[i].ucRollSpeed &= 7u;
				}
				CSongEngine::InitGenreSongs (m_pSongLib);
			}
			ApplySongPatches (sg);
		}
	}
	else if (bOK)
	{
		TSong &sg = m_Song.GetSong ();
		bOK = (FS.FileRead (h, &sg, sizeof (TSong)) == sizeof (TSong));
		if (bOK)
		{
			sg.ucRollSpeed &= 7u; // keep bits 0..1 (speed) + bit 2 (QNT)
			if (m_pSongLib)
			{
				const unsigned libBytes = sizeof (TSong) * SONG_LIB_COUNT;
				if (FS.FileRead (h, m_pSongLib, libBytes) == libBytes)
				{
					for (unsigned i = 0; i < SONG_LIB_COUNT; i++)
						m_pSongLib[i].ucRollSpeed &= 7u;
				}
				// Keep read-only genre presets P01..P08 always synced to firmware (preserving U01..U16)
				CSongEngine::InitGenreSongs (m_pSongLib);
			}
			ApplySongPatches (sg);
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::SaveSongToSD (void)
{
	if (!m_bSDReady) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileCreate ("ESSOSSNG.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	memset (hdr, 0, sizeof (hdr));
	memcpy (hdr, "ESOSSNG1", 8);
	hdr[8] = 7; // v7: v6 + per-row FILL patterns (cFillMel/cFillDrum)
	boolean bOK = (FS.FileWrite (h, hdr, 16) == 16);
	if (bOK)
	{
		TSong &sg = m_Song.GetSong ();
		sg.ucHasPatches = 1;
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			sg.ucPartEnabled[p] = m_UIState.Parts[p].bEnabled ? 1 : 0;
			sg.ucPartBank[p]    = (u8) (m_UIState.Parts[p].nBank % 26u);
			sg.ucPartSlot[p]    = (u8) (m_UIState.Parts[p].nPatchIdx & 127u);
			sg.ucPartVol[p]     = m_UIState.Parts[p].ucVol;
		}
		bOK = (FS.FileWrite (h, &sg, sizeof (TSong)) == sizeof (TSong));
		if (bOK && m_pSongLib)
		{
			const unsigned libBytes = sizeof (TSong) * SONG_LIB_COUNT;
			bOK = (FS.FileWrite (h, m_pSongLib, libBytes) == libBytes);
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

void CKernel::InitSeqLibrary (void)
{
	if (!m_pSeqLib) return;
	memset (m_pSeqLib, 0, sizeof (TSeqLibEntry) * SEQ_LIB_TOTAL_COUNT);

	struct TSeqPresetDef
	{
		const char *pName;
		u8          ucBPM;
		u8          ucBaseNote;
		u8          ucDiv;
		u8          ucGate;
		s8          Off[16];
		u8          On[16];
		u8          Vel[16];
	};

	static const TSeqPresetDef s_Presets[8] = {
		{
			// Pink Floyd - On The Run (EMS Synthi AKS, E2 G2 A2 G2 D3 C3 D3 E3 @ 165 BPM)
			"ON THE RUN", 165, 40, 2, 4,
			{  0,  3,  5,  3, 10,  8, 10, 12,  0,  3,  5,  3, 10,  8, 10, 12 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{118, 92,102, 86,115, 90,100,112,118, 92,102, 86,115, 90,100,112 }
		},
		{
			// Donna Summer / Giorgio Moroder - I Feel Love (C2 bassline w/ octave + b7 @ 126 BPM)
			"I FEEL LOVE", 126, 36, 2, 5,
			{  0,  0, 12, 10,  7, 12,  7, 10,  0,  0, 12, 10,  7, 12,  7, 10 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{118, 86,112, 98, 92,112, 94, 96,118, 86,112, 98, 92,112, 94, 96 }
		},
		{
			// The Who - Baba O'Riley (Lowrey organ pattern in F @ 117 BPM)
			"BABA O'RILEY", 117, 53, 2, 4,
			{  0,  7, 12,  7,  0,  7, 12,  7,  0, 12,  7, 12,  0, 12,  7, 12 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{116, 94,110, 92,108, 94,112, 92,104,114, 90,108,104,114, 90,108 }
		},
		{
			// Kyle Dixon & Michael Stein - Stranger Things (CMaj7 arp @ 84 BPM)
			"STRANGER THGS", 84, 48, 2, 6,
			{  0,  4,  7, 11, 12, 11,  7,  4,  0,  4,  7, 11, 12, 11,  7,  4 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{110, 92,100,106,114, 98, 90, 96,110, 92,100,106,114, 98, 90, 96 }
		},
		{
			// Gershon Kingsley / Hot Butter - Popcorn (A minor: A4 G4 A4 E4 C4 E4 A3 rest @ 138 BPM)
			"POPCORN", 138, 57, 2, 3,
			{ 12, 10, 12,  7,  3,  7,  0,  0, 12, 10, 12,  7,  3,  7,  0,  0 },
			{  1,  1,  1,  1,  1,  1,  1,  0,  1,  1,  1,  1,  1,  1,  1,  0 },
			{116,104,112, 98,106, 96,110, 90,116,104,112, 98,106, 96,110, 90 }
		},
		{
			// Jean-Michel Jarre - Oxygene IV (C minor hypnotic arp @ 118 BPM)
			"OXYGENE IV", 118, 48, 2, 4,
			{  0,  0,  7, 10, 12, 10,  7,  3,  0,  0,  7, 10, 12,  7,  5,  3 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{118, 82,104, 92,114, 96,100, 88,118, 82,106, 92,114, 98, 94, 88 }
		},
		{
			// Classic TB-303 Acid Line (C2 minor @ 132 BPM)
			"ACID 303", 132, 36, 2, 4,
			{  0,  0, 12,  3,  0,  7,  0, 12, 10,  0,  0,  3,  7, 12,  0, 10 },
			{  1,  0,  1,  1,  1,  1,  0,  1,  1,  1,  0,  1,  1,  1,  0,  1 },
			{124, 90,120, 88,102,118, 90,122,112, 86, 90, 96,114,124, 90,104 }
		},
		{
			// New Order - Blue Monday (D2-D3 octave bass: D -> F -> G @ 130 BPM)
			"BLUE MONDAY", 130, 38, 2, 5,
			{  0, 12,  0, 12,  0, 12,  0, 12,  3, 15,  3, 15,  5, 17,  5, 17 },
			{  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1 },
			{118,100,114, 98,116,100,114, 98,118,102,114, 98,120,104,116,100 }
		}
	};

	for (unsigned p = 0; p < 8; p++)
	{
		TSeqLibEntry &e = m_pSeqLib[p];
		e.ucUsed     = 1;
		e.ucLength   = 16;
		e.ucDivision = s_Presets[p].ucDiv;
		e.ucBPM      = s_Presets[p].ucBPM;
		e.ucBaseNote = s_Presets[p].ucBaseNote;
		e.ucFlags    = (u8) (SQ_FLAG_KEY_LATCH | SQ_FLAG_REC_QUANT);
		strncpy (e.Name, s_Presets[p].pName, 19);
		e.Name[19] = '\0';
		for (unsigned s = 0; s < 16; s++)
		{
			e.Steps[s].ucActive   = s_Presets[p].On[s];
			e.Steps[s].ucEvent    = SQEvNote;
			e.Steps[s].cOffset    = s_Presets[p].Off[s];
			e.Steps[s].ucLength   = s_Presets[p].ucGate;
			e.Steps[s].ucVelocity = s_Presets[p].Vel[s];
			e.Steps[s].ucProb     = 100;
			e.Steps[s].ucRatchet  = 1;
			if (p == 6) // ACID 303 accents & slides
			{
				if (s == 0 || s == 2 || s == 7 || s == 13) e.Steps[s].ucFlags |= SQ_STEP_ACCENT;
				if (s == 2 || s == 5 || s == 12)           e.Steps[s].ucFlags |= SQ_STEP_SLIDE;
			}
		}
	}

	InitDefaultUserSeqs ();
}

void CKernel::InitDefaultUserSeqs (void)
{
	if (!m_pSeqLib) return;

	// Read-only preset slots P09..P16 (indices 8..15): 64-step 4-block genre suites!
	// Group A (P09..P12): Blk1=House (Cm), Blk2=Techno (Fm), Blk3=Acid (Cm), Blk4=Trance (Am)
	// Group B (P13..P16): Blk1=Electro (Cm), Blk2=Industrial (Dm), Blk3=Hardcore (Em), Blk4=DnB (Fm)
	static const char *const s_Names[8] = {
		"GENRE BASS A", "GENRE STAB A", "GENRE LEAD A", "GENRE PAD A",
		"GENRE BASS B", "GENRE STAB B", "GENRE LEAD B", "GENRE PAD B"
	};
	for (unsigned i = 0; i < 8; i++)
	{
		TSeqLibEntry &e = m_pSeqLib[8u + i];
		memset (&e, 0, sizeof (TSeqLibEntry));
		e.ucUsed     = 1;
		e.ucLength   = 64;
		e.ucDivision = 2;
		e.ucBPM      = (i < 4) ? 132 : 148;
		e.ucBaseNote = 48; // C3
		e.ucFlags    = (u8) (SQ_FLAG_KEY_LATCH | SQ_FLAG_REC_QUANT); // PATCH ARP OFF -> SY_PLAIN!
		strncpy (e.Name, s_Names[i], 19);
		e.Name[19] = '\0';
		for (unsigned s = 0; s < 64; s++)
		{
			e.Steps[s].ucEvent   = SQEvNote;
			e.Steps[s].ucProb    = 100;
			e.Steps[s].ucRatchet = 1;
		}
	}

	auto S = [&](unsigned libIdx, unsigned blk, unsigned st, s8 off, u8 gate, u8 vel, u8 flags = 0)
	{
		TSQStep &x = m_pSeqLib[libIdx].Steps[(blk & 3u) * 16u + (st & 15u)];
		x.ucActive   = 1;
		x.ucEvent    = SQEvNote;
		x.cOffset    = off;
		x.ucLength   = gate;
		x.ucVelocity = vel;
		x.ucFlags    = flags;
	};
	auto Pad = [&](unsigned libIdx, unsigned blk, s8 off, u8 vel)
	{
		// Full 16-step sustained note (124 ticks = 15.5 steps, tied cleanly)
		S (libIdx, blk, 0, off, 124, vel, SQ_STEP_TIE);
	};

	// ================= GROUP A (P09=8 Bass, P10=9 Stab, P11=10 Lead, P12=11 Pad) =================
	// Blk 0: CLASSIC HOUSE (124 BPM, C minor)
	// P1 Bass: A091 UK'Bass MS (TR=-12 -> cOff 0 = C2)
	S (8, 0, 0,   0, 5, 118, SQ_STEP_ACCENT); S (8, 0, 3,   0, 4, 96);
	S (8, 0, 6,   3, 4, 108);                 S (8, 0, 8,   7, 5, 112);
	S (8, 0, 10, 10, 4, 104);                 S (8, 0, 12,  7, 4, 100);
	S (8, 0, 14,  3, 4,  96);
	// P2 Stab: B031 UK-Pikes1 (TR=0 -> cOff 0 = C3; dotted-8th house chord stab!)
	S (9, 0, 0,   0, 4, 110, SQ_STEP_ACCENT); S (9, 0, 3,   3, 4, 104);
	S (9, 0, 6,   7, 4, 108);                 S (9, 0, 10,  3, 4, 100);
	S (9, 0, 12,  0, 4, 106);
	// P3 Lead: A088 Pulsar MS (TR=0 -> cOff +12 = C4)
	S (10, 0, 2,  19, 4, 100); S (10, 0, 6,  15, 4, 106);
	S (10, 0, 10, 12, 4,  98); S (10, 0, 14, 19, 5, 112);
	// P4 Pad: A115 Smoothy MS (TR=0 -> cOff 0 = C3)
	Pad (11, 0, 0, 92);

	// Blk 1: PEAK TECHNO (134 BPM, F minor)
	// P1 Bass: A079 ClubSub MS (TR=-24 -> cOff +5 = F1, +17 = F2; off-kick rolling sub!)
	for (unsigned b = 0; b < 4; b++)
	{
		unsigned s0 = b * 4u;
		S (8, 1, s0 + 1u, 5, 4,  92);
		S (8, 1, s0 + 2u, 5, 4, 110);
		S (8, 1, s0 + 3u, (b == 3u) ? 8 : 5, 4, 102);
	}
	// P2 Stab: B102 Tekknitzer (TR=0 -> cOff +5 = F3 sparse dub chord stab)
	S (9, 1, 2,   5, 5, 110, SQ_STEP_ACCENT);
	S (9, 1, 11,  8, 5, 100);
	// P3 Lead: B063 Kult Lead (TR=0 -> cOff +5 = F3 hypnotic 3-note Berlin motif)
	S (10, 1, 0,  17, 4, 106); S (10, 1, 3,  12, 4, 96);
	S (10, 1, 6,  13, 4, 104); S (10, 1, 8,  17, 4, 108);
	S (10, 1, 11, 12, 4,  96); S (10, 1, 14,  5, 4, 102);
	// P4 Pad: A066 X-FlangeMS (TR=-12 -> cOff +17 = F3 dark drone)
	Pad (11, 1, 17, 88);

	// Blk 2: ACID RAVE (136 BPM, C minor)
	// P1 Bass: A126 Tb303Clone (TR=-24 -> cOff +12 = C2)
	S (8, 2, 0,  12, 5, 116, SQ_STEP_ACCENT);
	S (8, 2, 1,  12, 4,  92);
	S (8, 2, 2,  24, 6, 112, SQ_STEP_SLIDE);
	S (8, 2, 3,  15, 4,  94);
	S (8, 2, 4,  12, 4, 102);
	S (8, 2, 5,  19, 6, 114, SQ_STEP_SLIDE);
	S (8, 2, 7,  24, 5, 118, SQ_STEP_ACCENT);
	S (8, 2, 8,  22, 4, 104);
	S (8, 2, 9,  12, 4,  90);
	S (8, 2, 11, 15, 4,  98);
	S (8, 2, 12, 19, 6, 114, SQ_STEP_SLIDE);
	S (8, 2, 13, 24, 5, 120, SQ_STEP_ACCENT);
	S (8, 2, 15, 22, 4, 102);
	// P2 Stab: A127 HearMy 303 (TR=-12 -> cOff +12 = C3)
	S (9, 2, 0,  12, 4, 104); S (9, 2, 6,  15, 4, 100);
	S (9, 2, 8,  19, 4, 108); S (9, 2, 14, 15, 4,  98);
	// P3 Lead: A019 KoolSawsMS (TR=0 -> cOff +12 = C4)
	S (10, 2, 0,  24, 6, 110); S (10, 2, 6,  27, 5, 104);
	S (10, 2, 8,  24, 6, 108); S (10, 2, 12, 22, 5, 102);
	// P4 Pad: B001 AM Andrmda (TR=0 -> cOff 0 = C3)
	Pad (11, 2, 0, 86);

	// Blk 3: TRANCE (138 BPM, A minor; interval-safe root/5th/oct for Am(0) -> F(-4) -> G(-2)!)
	// P1 Bass: B043 TranceBass (TR=-12 -> cOff -3 = A1, +9 = A2)
	for (unsigned b = 0; b < 4; b++)
	{
		unsigned s0 = b * 4u;
		S (8, 3, s0 + 1u, -3, 4, 104);
		S (8, 3, s0 + 2u,  9, 4, 114);
		S (8, 3, s0 + 3u, -3, 4, 108);
	}
	// P2 Pluck Arp: B060 DreamPick (TR=0 -> cOff +9 = A3; root/5th/oct only!)
	static const s8 s_TrPlk[16] = { 9, 16, 21, 16,  9, 16, 21, 28,  21, 16, 9, 16,  21, 16, 28, 21 };
	for (unsigned s = 0; s < 16; s++) S (9, 3, s, s_TrPlk[s], 4, (s % 4 == 0) ? 114 : 96);
	// P3 Lead: A030 EuroSaw2MS (TR=0 -> cOff +9 = A3; anthemic root/5th/oct!)
	S (10, 3, 0,  21, 7, 114); S (10, 3, 6,  28, 5, 110);
	S (10, 3, 8,  21, 7, 112); S (10, 3, 12, 16, 7, 108);
	// P4 Pad: B017 AylasDream (TR=0 -> cOff +9 = A3)
	Pad (11, 3, 9, 90);

	// ================= GROUP B (P13=12 Bass, P14=13 Stab, P15=14 Lead, P16=15 Pad) =================
	// Blk 0: ELECTRO 808 (126 BPM, C minor; locks to kick 0,3,7,10!)
	// P1 Bass: A015 PunchBssMS (TR=-12 -> cOff 0 = C2)
	S (12, 0, 0,   0, 5, 120, SQ_STEP_ACCENT); S (12, 0, 3,   0, 4, 110);
	S (12, 0, 6,  12, 4, 104);                 S (12, 0, 7,   0, 5, 116);
	S (12, 0, 10,  3, 4, 112);                 S (12, 0, 12,  7, 4, 108);
	S (12, 0, 14, 10, 4, 106);
	// P2 Stab: A107 CoolBlipMS (TR=0 -> cOff +12 = C4)
	S (13, 0, 2,  12, 3, 104); S (13, 0, 4,  15, 3, 100);
	S (13, 0, 9,  19, 3, 106); S (13, 0, 11, 15, 3,  98);
	S (13, 0, 14, 12, 3, 108);
	// P3 Lead: B087 PowerSID (TR=0 -> cOff +12 = C4)
	S (14, 0, 0,  12, 4, 106); S (14, 0, 2,  19, 4, 102);
	S (14, 0, 4,  15, 4, 108); S (14, 0, 7,  24, 4, 112);
	S (14, 0, 10, 22, 4, 104); S (14, 0, 12, 19, 4, 100);
	S (14, 0, 14, 15, 4,  98);
	// P4 Pad: B049 JunoMoon (TR=-12 -> cOff +12 = C3)
	Pad (15, 0, 12, 86);

	// Blk 1: INDUSTRIAL EBM (122 BPM, D minor / Phrygian)
	// P1 Bass: A094 RawBlineMS (TR=-12 -> cOff +2 = D2)
	static const s8 s_EbmB[16] = { 2, 2, 14, 2,  2, 14, 5, 2,  2, 2, 14, 2,  3, 2, 14, 2 };
	for (unsigned s = 0; s < 16; s++) S (12, 1, s, s_EbmB[s], 4, (s % 4 == 0) ? 120 : 102);
	// P2 Stab: A014 TubeDstxMS (TR=-12 -> cOff +14 = D3)
	S (13, 1, 0,  14, 4, 114, SQ_STEP_ACCENT); S (13, 1, 4,  14, 4, 110);
	S (13, 1, 8,  15, 4, 114);                 S (13, 1, 12, 14, 4, 110);
	// P3 Lead: B089 Aggressor (TR=+12 -> cOff -10 = D3)
	S (14, 1, 2,  -10, 5, 110); S (14, 1, 6,   -9, 5, 114);
	S (14, 1, 10,  -5, 5, 108); S (14, 1, 14,  -9, 5, 112);
	// P4 Pad: A036 DarksideMS (TR=-12 -> cOff +2 = D2 dark drone)
	Pad (15, 1, 2, 84);

	// Blk 2: HARDCORE (172 BPM, E minor / Phrygian)
	// P1 Bass: B128 Basstation (TR=-12 -> cOff +4 = E2; heavy offbeat gabber bass!)
	S (12, 2, 2,   4, 5, 118); S (12, 2, 6,   4, 5, 118);
	S (12, 2, 10,  4, 5, 118); S (12, 2, 14,  5, 5, 120);
	// P2 Stab: B046 Beasty (TR=-12 -> cOff +16 = E3 rave chord riff!)
	S (13, 2, 0,  16, 6, 116); S (13, 2, 3,  17, 5, 112);
	S (13, 2, 6,  16, 5, 110); S (13, 2, 8,  19, 6, 116);
	S (13, 2, 12, 17, 5, 112); S (13, 2, 14, 16, 5, 110);
	// P3 Lead: B028 Overkill (TR=0 -> cOff +4 = E3)
	S (14, 2, 0,  16, 6, 112); S (14, 2, 6,  17, 5, 108);
	S (14, 2, 8,  19, 6, 114); S (14, 2, 14, 17, 5, 108);
	// P4 Pad: A028 PowerPadMS (TR=0 -> cOff +4 = E3 break pad)
	Pad (15, 2, 4, 88);

	// Blk 3: DRUM & BASS (174 BPM, F minor; Reese bass locked to 2-step kick 0 & 10!)
	// P1 Bass: B059 DreamBass (TR=-12 -> cOff +5 = F2; long sustained Reese notes!)
	S (12, 3, 0,   5, 12, 120, SQ_STEP_ACCENT);
	S (12, 3, 10,  8,  9, 116, SQ_STEP_SLIDE);
	S (12, 3, 14, 12,  5, 110, SQ_STEP_SLIDE);
	// P2 Stab: B120 X Focus (TR=0 -> cOff +5 = F3 neuro impact)
	S (13, 3, 0,   5, 4, 112); S (13, 3, 10,  8, 4, 106);
	// P3 Lead: B062 Kult ARP (TR=0 -> cOff +17 = F4 liquid arp!)
	S (14, 3, 0,  17, 4, 102); S (14, 3, 2,  24, 4, 96);
	S (14, 3, 4,  20, 4, 100); S (14, 3, 6,  29, 4, 106);
	S (14, 3, 8,  24, 4,  98); S (14, 3, 10, 20, 4, 102);
	S (14, 3, 12, 17, 4,  96); S (14, 3, 14, 27, 4, 104);
	// P4 Pad: A100 CrystalsMS (TR=0 -> cOff +5 = F3 liquid pad)
	Pad (15, 3, 5, 92);
}

void CKernel::ApplySongPatches (const TSong &sg)
{
	if (!sg.ucHasPatches) return;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		m_UIState.Parts[p].bEnabled = (sg.ucPartEnabled[p] != 0);
		m_UIState.Parts[p].ucVol    = sg.ucPartVol[p];
		m_Workers.m_bPartEnabled[p] = m_UIState.Parts[p].bEnabled;
		m_Workers.m_ucPartVol[p]    = sg.ucPartVol[p];
		LoadPartPatch (p, sg.ucPartBank[p] % 26u, sg.ucPartSlot[p] & 127u);
	}
}

boolean CKernel::LoadSeqLibFromSD (void)
{
	if (!m_bSDReady || !m_pSeqLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSSEQ.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	boolean bOK = (FS.FileRead (h, hdr, 16) == 16) && (memcmp (hdr, "ESOSSEQ1", 8) == 0) && (hdr[8] >= 3);
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TSeqLibEntry) * SEQ_LIB_USER_COUNT);
		u8 *pDst = (u8 *) &m_pSeqLib[SEQ_LIB_PRESET_COUNT];
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned rd = FS.FileRead (h, pDst + nDone, nChunk);
			if (rd == 0 || rd == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += rd;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::SaveSeqLibToSD (void)
{
	if (!m_bSDReady || !m_pSeqLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileCreate ("ESSOSSEQ.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	memset (hdr, 0, sizeof (hdr));
	memcpy (hdr, "ESOSSEQ1", 8);
	hdr[8] = 3;
	boolean bOK = (FS.FileWrite (h, hdr, 16) == 16);
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TSeqLibEntry) * SEQ_LIB_USER_COUNT);
		const u8 *pSrc = (const u8 *) &m_pSeqLib[SEQ_LIB_PRESET_COUNT];
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned wr = FS.FileWrite (h, pSrc + nDone, nChunk);
			if (wr == 0 || wr == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += wr;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

void CKernel::StopSeqLibPreview (boolean bRestore)
{
	if (!m_UIState.bSeqLibPreview) return;
	if (m_UIState.nSeqLibPreviewMode == 2)
	{
		m_Song.Stop (m_Seq, m_Drums);
		if (bRestore) m_Song.GetSong () = m_SongPreviewBackup;
	}
	else if (m_UIState.nSeqLibPreviewMode == 1)
	{
		m_Drums.SetPlaying (FALSE);
		if (bRestore) m_Drums.ImportPattern (m_DrumPreviewBackup);
	}
	else
	{
		ActiveSeq ().SetPlaying (FALSE, 0);
		if (bRestore) ActiveSeq ().ImportPattern (m_SeqPreviewBackup);
	}
	m_UIState.bSeqLibPreview = FALSE;
	m_UIState.nSeqLibPreviewIdx = -1;
}

boolean CKernel::LoadDrumLibFromSD (void)
{
	if (!m_bSDReady || !m_pDrumLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileOpen ("ESSOSDRM.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	boolean bOK = (FS.FileRead (h, hdr, 16) == 16) && (memcmp (hdr, "ESOSDRM1", 8) == 0) && (hdr[8] >= 3);
	if (bOK)
	{
		bOK = (FS.FileRead (h, &m_Drums.GetKit (), sizeof (TDrumKit)) == sizeof (TDrumKit));
	}
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TDrumPattern) * DR_LIB_USER_COUNT);
		u8 *pDst = (u8 *) &m_pDrumLib[DR_LIB_PRESET_COUNT];
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned rd = FS.FileRead (h, pDst + nDone, nChunk);
			if (rd == 0 || rd == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += rd;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::SaveDrumLibToSD (void)
{
	if (!m_bSDReady || !m_pDrumLib) return FALSE;
	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileCreate ("ESSOSDRM.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	memset (hdr, 0, sizeof (hdr));
	memcpy (hdr, "ESOSDRM1", 8);
	hdr[8] = 3;
	boolean bOK = (FS.FileWrite (h, hdr, 16) == 16);
	if (bOK)
	{
		bOK = (FS.FileWrite (h, &m_Drums.GetKit (), sizeof (TDrumKit)) == sizeof (TDrumKit));
	}
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TDrumPattern) * DR_LIB_USER_COUNT);
		const u8 *pSrc = (const u8 *) &m_pDrumLib[DR_LIB_PRESET_COUNT];
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned wr = FS.FileWrite (h, pSrc + nDone, nChunk);
			if (wr == 0 || wr == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += wr;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	return bOK;
}

boolean CKernel::SavePerfsToSD (const char *pSubMsg)
{
	if (!m_bSDReady || !m_pPerfs) return FALSE;
	m_UI.DrawSavingBanner (pSubMsg ? pSubMsg : "Saving Performances to SD:/ESSOSPRF.BIN...", m_Lang);

	CDevice *pPart = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pPart == 0) pPart = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pPart == 0) return FALSE;

	CFATFileSystem FS;
	if (!FS.Mount (pPart)) return FALSE;

	unsigned h = FS.FileCreate ("ESSOSPRF.BIN");
	if (h == 0) { FS.UnMount (); return FALSE; }

	u8 hdr[16];
	memset (hdr, 0, sizeof (hdr));
	memcpy (hdr, "ESOSPRF1", 8);
	hdr[8] = 2;
	boolean bOK = (FS.FileWrite (h, hdr, 16) == 16);
	if (bOK)
	{
		const unsigned nTotal = (unsigned) (sizeof (TPerformance) * PERF_BANK_COUNT);
		const u8 *pSrc = (const u8 *) m_pPerfs;
		unsigned nDone = 0;
		while (nDone < nTotal)
		{
			unsigned nChunk = (nTotal - nDone > 32768u) ? 32768u : (nTotal - nDone);
			unsigned wr = FS.FileWrite (h, pSrc + nDone, nChunk);
			if (wr == 0 || wr == 0xFFFFFFFF) { bOK = FALSE; break; }
			nDone += wr;
		}
	}
	FS.FileClose (h);
	FS.UnMount ();
	m_bUIChanged = TRUE;
	return bOK;
}

void CKernel::ExecuteLoadPerf (unsigned nSlot)
{
	if (!m_pPerfs || nSlot >= PERF_BANK_COUNT || !m_pPerfs[nSlot].ucUsed)
	{
		ShowToast ("PERF SLOT EMPTY!", TRUE);
		return;
	}
	const TPerformance &pf = m_pPerfs[nSlot];
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		m_UIState.Parts[p] = pf.Parts[p];
		m_Workers.m_bPartEnabled[p] = pf.Parts[p].bEnabled;
		m_Workers.m_bPartSolo[p]    = pf.Parts[p].bSolo;
		m_Workers.m_ucPartVol[p]    = pf.Parts[p].ucVol;
		m_Workers.m_ucPartPan[p]    = pf.Parts[p].ucPan;
		m_Workers.m_ucPartOut[p]    = pf.Parts[p].ucOutput;
		m_Workers.m_ucPartMIDICh[p] = pf.Parts[p].ucMIDICh;
		m_Workers.m_ucPartKeyLo[p]  = pf.Parts[p].ucKeyLo;
		m_Workers.m_ucPartKeyHi[p]  = pf.Parts[p].ucKeyHi;
		m_Workers.m_cPartTranspose[p] = pf.Parts[p].cTranspose;
		ApplyPatchSnapshot (p, pf.Patch[p]);
	}
	if (pf.nBPM >= 40 && pf.nBPM <= 240)
	{
		for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (pf.nBPM);
		m_UIState.nBPM = pf.nBPM;
	}
	SelectActivePart (m_UIState.nActivePart);
	CString msg; msg.Format ("LOADED P%02u: %s", nSlot + 1, pf.szName);
	ShowToast ((const char *) msg);
}

void CKernel::ExecuteSavePerf (unsigned nSlot)
{
	if (!m_pPerfs || nSlot >= PERF_BANK_COUNT) return;
	TPerformance &pf = m_pPerfs[nSlot];
	if (!pf.ucUsed || strncmp (pf.szName, "---", 3) == 0)
	{
		CString nm; nm.Format ("Perf %02u", nSlot + 1);
		strncpy (pf.szName, (const char *) nm, 16);
		pf.szName[16] = 0;
	}
	pf.ucUsed = 1;
	pf.nBPM = (u16) ActiveSeq ().GetBPM ();
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		pf.Parts[p] = m_UIState.Parts[p];
		memcpy (pf.Patch[p], m_PartPatch[p], 256);
	}
	CString sub; sub.Format ("Saving P%02u (%s) to SD:/ESSOSPRF.BIN...", nSlot + 1, pf.szName);
	SavePerfsToSD ((const char *) sub);
	CString msg; msg.Format ("SAVED P%02u: %s", nSlot + 1, pf.szName);
	ShowToast ((const char *) msg);
}

void CKernel::ExecuteClearPerf (unsigned nSlot)
{
	if (!m_pPerfs || nSlot >= PERF_BANK_COUNT) return;
	memset (&m_pPerfs[nSlot], 0, sizeof (TPerformance));
	strcpy (m_pPerfs[nSlot].szName, "--- Empty ---");
	m_pPerfs[nSlot].nBPM = 120;
	SavePerfsToSD ("Clearing performance slot...");
	CString msg; msg.Format ("CLEARED P%02u", nSlot + 1);
	ShowToast ((const char *) msg);
}

void CKernel::ExecuteCopyPerf (unsigned nSrcSlot, unsigned nDstSlot, unsigned nMask)
{
	if (!m_pPerfs || nSrcSlot >= PERF_BANK_COUNT || nDstSlot >= PERF_BANK_COUNT) return;
	if (!m_pPerfs[nSrcSlot].ucUsed)
	{
		ShowToast ("SOURCE PERF EMPTY!", TRUE);
		return;
	}
	if (nSrcSlot == nDstSlot)
	{
		ShowToast ("SRC == DST!", TRUE);
		return;
	}
	TPerformance &src = m_pPerfs[nSrcSlot];
	TPerformance &dst = m_pPerfs[nDstSlot];
	if (!dst.ucUsed)
	{
		memcpy (dst.szName, src.szName, 17);
		dst.nBPM = src.nBPM;
	}
	dst.ucUsed = 1;
	unsigned copied = 0;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		if (nMask & (1u << p))
		{
			dst.Parts[p] = src.Parts[p];
			memcpy (dst.Patch[p], src.Patch[p], 256);
			copied++;
		}
	}
	CString sub; sub.Format ("Copying P%02u -> P%02u (%u parts)...", nSrcSlot + 1, nDstSlot + 1, copied);
	SavePerfsToSD ((const char *) sub);
	CString msg; msg.Format ("COPIED P%02u -> P%02u (%uP)", nSrcSlot + 1, nDstSlot + 1, copied);
	ShowToast ((const char *) msg);
}

static boolean EndsWithSyx (const char *pName)
{
	size_t n = strlen (pName);
	if (n < 5) return FALSE;
	char c1 = pName[n - 3], c2 = pName[n - 2], c3 = pName[n - 1];
	if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
	if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
	if (c3 >= 'a' && c3 <= 'z') c3 -= 32;
	return (pName[n - 4] == '.' && c1 == 'S' && c2 == 'Y' && c3 == 'X');
}

boolean CKernel::LoadSyxBankFromUSB (unsigned nDstBank)
{
	if (m_pBanks == 0) return FALSE;
	nDstBank %= 26;

	m_UI.DrawSavingBanner ("Scanning USB:/ for Virus .SYX bank...");

	CDevice *pUSB = AcquireUSBDrive ();
	if (pUSB == 0)
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_NO_USB));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	CFATFileSystem FS;
	if (!FS.Mount (pUSB))
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_USB_MOUNT));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	// Find first .SYX file in USB root (prefer BANK.SYX if present)
	char Chosen[16];
	Chosen[0] = '\0';
	TDirentry Entry;
	TFindCurrentEntry Cur;
	unsigned nFound = FS.RootFindFirst (&Entry, &Cur);
	while (nFound != 0)
	{
		if (EndsWithSyx (Entry.chTitle))
		{
			if (Chosen[0] == '\0' || strcmp (Entry.chTitle, "BANK.SYX") == 0)
			{
				strncpy (Chosen, Entry.chTitle, sizeof (Chosen) - 1);
				Chosen[sizeof (Chosen) - 1] = '\0';
			}
		}
		nFound = FS.RootFindNext (&Entry, &Cur);
	}

	if (Chosen[0] == '\0')
	{
		FS.UnMount ();
		SetStatusToast (I18nT (m_Lang, K_TOAST_NO_SYX));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	unsigned h = FS.FileOpen (Chosen);
	if (h == 0)
	{
		FS.UnMount ();
		SetStatusToast (I18nT (m_Lang, K_TOAST_SYX_OPEN));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	const unsigned nMaxSyx = 131072u;
	u8 *pBuf = new u8[nMaxSyx];
	if (pBuf == 0)
	{
		FS.FileClose (h);
		FS.UnMount ();
		SetStatusToast (I18nT (m_Lang, K_TOAST_OOM));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	unsigned nTotal = 0;
	while (nTotal < nMaxSyx)
	{
		unsigned got = FS.FileRead (h, pBuf + nTotal, (nMaxSyx - nTotal > 16384u) ? 16384u : (nMaxSyx - nTotal));
		if (got == 0 || got == 0xFFFFFFFF) break;
		nTotal += got;
	}
	FS.FileClose (h);
	FS.UnMount ();

	// Parse Virus Single Dump SysEx messages:
	// F0 00 20 33 01 <dev> 10 <bank> <prog> <256 data bytes> <csum> F7 (267 bytes)
	unsigned nImported = 0;
	unsigned i = 0;
	while (i < nTotal)
	{
		if (pBuf[i] == 0xF0)
		{
			unsigned j = i + 1;
			while (j < nTotal && pBuf[j] != 0xF7) j++;
			if (j >= nTotal) break;
			unsigned msgLen = j - i + 1;
			if (msgLen == 267 &&
			    pBuf[i + 1] == 0x00 && pBuf[i + 2] == 0x20 &&
			    pBuf[i + 3] == 0x33 && pBuf[i + 4] == 0x01 &&
			    pBuf[i + 6] == 0x10)
			{
				unsigned slot = (unsigned) (pBuf[i + 8] & 127);
				if (nImported == 0 && msgLen == 267 && slot > 127) slot = 0;
				u8 *pDst = m_pBanks + ((nDstBank * 128u + slot) * 256u);
				memcpy (pDst, pBuf + i + 9, 256);
				m_BankUsed[nDstBank][slot] = 1;
				nImported++;
			}
			i = j + 1;
		}
		else
		{
			i++;
		}
	}
	delete[] pBuf;

	if (nImported == 0)
	{
		SetStatusToast (I18nT (m_Lang, K_TOAST_SYX_NONE));
		m_bUIChanged = TRUE;
		return FALSE;
	}

	// Persist imported bank straight to SD:/ESSOSBNK.BIN!
	CString sub;
	sub.Format ("Saving %u patches from %s -> %c...", nImported, Chosen, (char) ('A' + nDstBank));
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Imported %u -> %c (SD OK)!", nImported, (char) ('A' + nDstBank));
		SetStatusToast ((const char *) msg);
	}
	else
	{
		CString msg;
		msg.Format ("Imported %u -> %c (RAM)", nImported, (char) ('A' + nDstBank));
		SetStatusToast ((const char *) msg);
	}
	if (m_UIState.nBank == nDstBank)
	{
		LoadPartPatch (m_UIState.nActivePart, nDstBank, m_UIState.nPatchIdx);
	}
	m_bUIChanged = TRUE;
	return TRUE;
}

boolean CKernel::InstallEssenceImageToSD (void)
{
	if (!m_bSDReady)
	{
		ShowToast ("SD CARD NOT READY", TRUE);
		return FALSE;
	}

	// Because USB mass-storage is skipped at boot so it never blocks the UI,
	// if the stick was already plugged in at boot the user can unplug/replug it now.
	CDevice *pUSB = AcquireUSBDrive ();
	if (pUSB == 0)
	{
		ShowToast ("USB NOT DETECTED", TRUE);
		return FALSE;
	}

	m_UI.DrawSavingBanner ("Installing ESSENCE.IMG to SD...", m_Lang);

	CFATFileSystem USBFS;
	if (!USBFS.Mount (pUSB))
	{
		ShowToast ("USB MOUNT FAILED", TRUE);
		return FALSE;
	}

	unsigned hSrc = USBFS.FileOpen ("ESSENCE.IMG");
	if (hSrc == 0) hSrc = USBFS.FileOpen ("essence.img");
	if (hSrc == 0)
	{
		// Fallback: case-insensitive scan in USB root
		TDirentry Entry;
		TFindCurrentEntry Cur;
		unsigned nFound = USBFS.RootFindFirst (&Entry, &Cur);
		while (nFound != 0 && hSrc == 0)
		{
			if (!(Entry.nAttributes & 0x10))
			{
				char upper[16];
				unsigned j = 0;
				while (j < 15 && Entry.chTitle[j] != '\0')
				{
					char c = Entry.chTitle[j];
					if (c >= 'a' && c <= 'z') c = (char) (c - ('a' - 'A'));
					upper[j++] = c;
				}
				upper[j] = '\0';
				if (strcmp (upper, "ESSENCE.IMG") == 0)
				{
					hSrc = USBFS.FileOpen (Entry.chTitle);
				}
			}
			nFound = USBFS.RootFindNext (&Entry, &Cur);
		}
	}
	if (hSrc == 0)
	{
		USBFS.UnMount ();
		ShowToast ("USB:/ESSENCE.IMG NOT FOUND", TRUE);
		return FALSE;
	}

	CPartitionManager PM (&m_EMMC, "emmc1");
	if (!PM.Initialize ())
	{
		USBFS.FileClose (hSrc);
		USBFS.UnMount ();
		ShowToast ("SD PARTITION INIT FAILED", TRUE);
		return FALSE;
	}

	CDevice *pSD = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pSD == 0) pSD = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	if (pSD == 0)
	{
		USBFS.FileClose (hSrc);
		USBFS.UnMount ();
		ShowToast ("SD DEVICE NOT FOUND", TRUE);
		return FALSE;
	}

	CFATFileSystem SDFS;
	if (!SDFS.Mount (pSD))
	{
		USBFS.FileClose (hSrc);
		USBFS.UnMount ();
		ShowToast ("SD MOUNT FAILED", TRUE);
		return FALSE;
	}

	// Only write SD:/ESSENCE.IMG — NEVER touch KERNEL8.IMG or KODAMO.IMG!
	unsigned hDst = SDFS.FileCreate ("ESSENCE.IMG");
	if (hDst == 0)
	{
		SDFS.UnMount ();
		USBFS.FileClose (hSrc);
		USBFS.UnMount ();
		ShowToast ("CANNOT CREATE SD:/ESSENCE.IMG", TRUE);
		return FALSE;
	}

	static u8 s_CopyBuf[32768];
	unsigned nTotal = 0;
	boolean bOK = TRUE;
	while (TRUE)
	{
		unsigned got = USBFS.FileRead (hSrc, s_CopyBuf, sizeof (s_CopyBuf));
		if (got == 0xFFFFFFFF) { bOK = FALSE; break; }
		if (got == 0) break;
		unsigned put = SDFS.FileWrite (hDst, s_CopyBuf, got);
		if (put != got) { bOK = FALSE; break; }
		nTotal += put;
	}

	SDFS.FileClose (hDst);
	SDFS.Synchronize ();
	SDFS.UnMount ();
	USBFS.FileClose (hSrc);
	USBFS.UnMount ();

	if (bOK && nTotal > 0)
	{
		ShowToast ("SD:/ESSENCE.IMG INSTALLED!", FALSE);
		return TRUE;
	}
	ShowToast ("SD INSTALL WRITE FAILED", TRUE);
	return FALSE;
}

void CKernel::ExecuteSavePatch (unsigned nDstBank, unsigned nDstSlot)
{
	if (m_pBanks == 0) return;
	nDstBank %= 26;
	nDstSlot &= 127;
	u8 *pDst = m_pBanks + ((nDstBank * 128u + nDstSlot) * 256u);
	memcpy (pDst, m_UIState.Patch, 256);
	m_BankUsed[nDstBank][nDstSlot] = 1;
	CString sub;
	sub.Format ("Saving patch %c%03u to SD:/ESSOSBNK.BIN...", (char) ('A' + nDstBank), nDstSlot + 1);
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Saved to %c%03u (SD OK)!", (char) ('A' + nDstBank), nDstSlot + 1);
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteCopyBank (unsigned nSrcBank, unsigned nDstBank)
{
	if (m_pBanks == 0) return;
	nSrcBank %= 26;
	nDstBank %= 26;
	u8 *pSrc = m_pBanks + (nSrcBank * 128u * 256u);
	u8 *pDst = m_pBanks + (nDstBank * 128u * 256u);
	memcpy (pDst, pSrc, 128u * 256u);
	memcpy (m_BankUsed[nDstBank], m_BankUsed[nSrcBank], 128);
	CString sub;
	sub.Format ("Copying Bank %c -> %c to SD...", (char) ('A' + nSrcBank), (char) ('A' + nDstBank));
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Copied Bank %c -> %c (SD OK)!", (char) ('A' + nSrcBank), (char) ('A' + nDstBank));
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteCopyRange (unsigned nSrcBank, unsigned nDstBank, unsigned nFrom, unsigned nTo)
{
	if (m_pBanks == 0) return;
	nSrcBank %= 26;
	nDstBank %= 26;
	if (nFrom > 127) nFrom = 127;
	if (nTo > 127) nTo = 127;
	if (nTo < nFrom) nTo = nFrom;
	for (unsigned i = nFrom; i <= nTo; i++)
	{
		const u8 *pSrc = m_pBanks + ((nSrcBank * 128u + i) * 256u);
		u8 *pDst = m_pBanks + ((nDstBank * 128u + i) * 256u);
		memcpy (pDst, pSrc, 256);
		m_BankUsed[nDstBank][i] = m_BankUsed[nSrcBank][i];
	}
	CString sub;
	sub.Format ("Copying %c[%03u..%03u] -> %c to SD...",
		    (char) ('A' + nSrcBank), nFrom + 1, nTo + 1, (char) ('A' + nDstBank));
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Copied %c[%03u..%03u] -> %c (SD OK)!",
			    (char) ('A' + nSrcBank), nFrom + 1, nTo + 1, (char) ('A' + nDstBank));
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteClearPatch (unsigned nBank, unsigned nIdx)
{
	if (m_pBanks == 0) return;
	nBank %= 26;
	nIdx &= 127;
	u8 *pDst = m_pBanks + ((nBank * 128u + nIdx) * 256u);
	memcpy (pDst, INIT_PATCH, 256);
	m_BankUsed[nBank][nIdx] = 0;
	if (m_UIState.nBank == nBank && m_UIState.nPatchIdx == nIdx)
	{
		LoadPartPatch (m_UIState.nActivePart, nBank, nIdx);
	}
	CString sub;
	sub.Format ("Clearing %c%03u on SD...", (char) ('A' + nBank), nIdx + 1);
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Cleared %c%03u (SD OK)!", (char) ('A' + nBank), nIdx + 1);
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteClearBank (unsigned nBank)
{
	if (m_pBanks == 0) return;
	nBank %= 26;
	for (unsigned i = 0; i < 128; i++)
	{
		u8 *pDst = m_pBanks + ((nBank * 128u + i) * 256u);
		memcpy (pDst, INIT_PATCH, 256);
		m_BankUsed[nBank][i] = 0;
	}
	if (m_UIState.nBank == nBank)
	{
		LoadPartPatch (m_UIState.nActivePart, nBank, m_UIState.nPatchIdx);
	}
	CString sub;
	sub.Format ("Clearing Bank %c on SD...", (char) ('A' + nBank));
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Cleared Bank %c (SD OK)!", (char) ('A' + nBank));
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::ExecuteRestoreFactory (unsigned nBank, unsigned nIdx)
{
	if (m_pBanks == 0 || nBank >= 2) return;
	nIdx &= 127;
	const u8 *pFact = (nBank == 0) ? s_BankA[nIdx] : s_BankB[nIdx];
	u8 *pDst = m_pBanks + ((nBank * 128u + nIdx) * 256u);
	memcpy (pDst, pFact, 256);
	m_BankUsed[nBank][nIdx] = 1;
	LoadPartPatch (m_UIState.nActivePart, nBank, nIdx);
	CString sub;
	sub.Format ("Restoring %c%03u to SD...", (char) ('A' + nBank), nIdx + 1);
	if (SaveBanksToSD ((const char *) sub))
	{
		CString msg;
		msg.Format ("Restored %c%03u (SD OK)!", (char) ('A' + nBank), nIdx + 1);
		SetStatusToast ((const char *) msg);
	}
	m_bUIChanged = TRUE;
}

void CKernel::LoadPartPatch (unsigned nPart, unsigned nBank, unsigned nIdx)
{
	nPart &= 3;
	nBank %= 26;
	nIdx &= 127;

	m_UIState.Parts[nPart].nBank = nBank;
	m_UIState.Parts[nPart].nPatchIdx = nIdx;

	const u8 *pSrc = GetBankPtr (nBank, nIdx);
	memcpy (m_PartPatch[nPart], pSrc, 256);
	m_Workers.PushPatch (nPart, pSrc);
	if (m_UIState.cLiveCut[nPart] != 0 || m_UIState.cLiveDecay != 0)
		ApplyLivePartOffsets (nPart);

	if (nPart == m_UIState.nActivePart)
	{
		m_UIState.nBank = nBank;
		m_UIState.nPatchIdx = nIdx;
		if (nIdx < m_UIState.nBrowserTop) m_UIState.nBrowserTop = (nIdx & ~7u);
		else if (nIdx >= m_UIState.nBrowserTop + 8) m_UIState.nBrowserTop = (nIdx & ~7u);
		memcpy (m_UIState.Patch, pSrc, 256);
		memcpy (m_ShadowPatch, pSrc, 256);
		m_UIState.nUnisonMode = m_UIState.Patch[97] % 3;
	}
	m_bUIChanged = TRUE;
}

void CKernel::LoadBankPatch (unsigned nBank, unsigned nIdx)
{
	LoadPartPatch (m_UIState.nActivePart, nBank, nIdx);
}

void CKernel::SelectActivePart (unsigned nPart)
{
	nPart &= 3;
	m_UIState.nActivePart = nPart;
	m_UIState.pSeq = &m_Seq[nPart];
	unsigned nb = m_UIState.Parts[nPart].nBank;
	unsigned ni = m_UIState.Parts[nPart].nPatchIdx;
	m_UIState.nBank = nb;
	m_UIState.nPatchIdx = ni;
	m_UIState.nBrowserTop = (ni & ~7u);
	memcpy (m_UIState.Patch, m_PartPatch[nPart], 256);
	memcpy (m_ShadowPatch, m_PartPatch[nPart], 256);
	m_UIState.nUnisonMode = m_UIState.Patch[97] % 3;
	m_bUIChanged = TRUE;
}

void CKernel::ApplyPatchDefaults (void)
{
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		LoadPartPatch (p, 0, p);
	}
}

void CKernel::WakeScreen (void)
{
	m_nIdleMs = 0;
	if (m_bScreenBlanked)
	{
		m_bScreenBlanked = FALSE;
		ApplyBacklight (m_nBacklightPct);
		m_bUIChanged = TRUE;
	}
}

void CKernel::MouseEventStub (TMouseEvent Event, unsigned nButtons, unsigned nPosX, unsigned nPosY, int nWheelMove)
{
	CKernel *pK = s_pThis;
	if (pK == 0) return;

	pK->WakeScreen ();
	if (nPosX >= 800) nPosX = 799;
	if (nPosY >= 480) nPosY = 479;
	pK->m_UIState.bMouseActive = TRUE;
	pK->m_UIState.nMouseX = (int) nPosX;
	pK->m_UIState.nMouseY = (int) nPosY;
	pK->m_bUIChanged = TRUE;

	if (Event == MouseEventMouseDown && (nButtons & MOUSE_BUTTON_LEFT))
	{
		pK->OnTouchEvent (TouchScreenEventFingerDown, 0, nPosX, nPosY);
	}
	else if (Event == MouseEventMouseMove && (nButtons & MOUSE_BUTTON_LEFT))
	{
		pK->OnTouchEvent (TouchScreenEventFingerMove, 0, nPosX, nPosY);
	}
	else if (Event == MouseEventMouseUp)
	{
		pK->OnTouchEvent (TouchScreenEventFingerUp, 0, nPosX, nPosY);
	}
	else if (Event == MouseEventMouseWheel && nWheelMove != 0)
	{
		pK->HandleEncoderDelta (6, nWheelMove);
	}
}

void CKernel::HandleEncoderDelta (int nIndex, int nDelta)
{
	if (nDelta == 0) return;
	WakeScreen ();

	if (nIndex >= 0 && nIndex < 6)
	{
		// Physical encoders [1]..[6] under the screen map 1:1 to contextual strip!
		int outByte = 0, outVal = 0;
		unsigned prevBPM = m_UIState.nBPM;
		int nRes = m_UI.HandleStripEncoder (m_UIState, (unsigned) nIndex, nDelta, outByte, outVal);
		if (m_UIState.nBPM != prevBPM && m_UIState.nBPM >= 40 && m_UIState.nBPM <= 240)
		{
			for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (m_UIState.nBPM);
			m_Drums.SetBPM (m_UIState.nBPM);
			if (m_pSound) m_pSound->SetLiveBPM (m_UIState.nBPM);
		}
		if (nRes == UIActRedraw)
		{
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActParam)
		{
			BroadcastParam (outByte, outVal);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActUnison)
		{
			m_UIState.nUnisonMode = (m_UIState.nUnisonMode + 1) % 3;
			m_UIState.Patch[97] = (u8) m_UIState.nUnisonMode;
			BroadcastParam (97, (int) m_UIState.nUnisonMode);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPatchPrev) LoadBankPatch (m_UIState.nBank, (m_UIState.nPatchIdx + 127) & 127);
		else if (nRes == UIActPatchNext) LoadBankPatch (m_UIState.nBank, (m_UIState.nPatchIdx + 1) & 127);
		else if (nRes == UIActBankPrev)  LoadBankPatch ((m_UIState.nBank + 25) % 26, m_UIState.nPatchIdx);
		else if (nRes == UIActBankNext)  LoadBankPatch ((m_UIState.nBank + 1) % 26, m_UIState.nPatchIdx);
		else if (nRes == UIActBankToggle) LoadBankPatch ((m_UIState.nBank + 1) % 26, m_UIState.nPatchIdx);
		else if (nRes == UIActPerfVolDec)
		{
			unsigned p = (unsigned) outByte & 3;
			int v = (int) m_UIState.Parts[p].ucVol - 4;
			if (v < 0) v = 0;
			m_UIState.Parts[p].ucVol = (u8) v;
			m_Workers.m_ucPartVol[p] = (u8) v;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfVolInc)
		{
			unsigned p = (unsigned) outByte & 3;
			int v = (int) m_UIState.Parts[p].ucVol + 4;
			if (v > 127) v = 127;
			m_UIState.Parts[p].ucVol = (u8) v;
			m_Workers.m_ucPartVol[p] = (u8) v;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfPanDec)
		{
			unsigned p = (unsigned) outByte & 3;
			int v = (int) m_UIState.Parts[p].ucPan - 4;
			if (v < 0) v = 0;
			m_UIState.Parts[p].ucPan = (u8) v;
			m_Workers.m_ucPartPan[p] = (u8) v;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfPanInc)
		{
			unsigned p = (unsigned) outByte & 3;
			int v = (int) m_UIState.Parts[p].ucPan + 4;
			if (v > 127) v = 127;
			m_UIState.Parts[p].ucPan = (u8) v;
			m_Workers.m_ucPartPan[p] = (u8) v;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfTrDec)
		{
			unsigned p = (unsigned) outByte & 3;
			int t = (int) m_UIState.Parts[p].cTranspose + (nDelta < 0 ? nDelta : -1);
			if (t < -24) t = -24;
			if (t > 24) t = 24;
			m_UIState.Parts[p].cTranspose = (s8) t;
			m_Workers.m_cPartTranspose[p] = (s8) t;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfTrInc)
		{
			unsigned p = (unsigned) outByte & 3;
			int t = (int) m_UIState.Parts[p].cTranspose + (nDelta > 0 ? nDelta : 1);
			if (t < -24) t = -24;
			if (t > 24) t = 24;
			m_UIState.Parts[p].cTranspose = (s8) t;
			m_Workers.m_cPartTranspose[p] = (s8) t;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfStateNext)
		{
			// Cycle MUTE (0) -> ON (1) -> SOLO (2) cleanly with encoder [1]!
			unsigned p = (unsigned) outByte & 3;
			int st = m_UIState.Parts[p].bSolo ? 2 : (m_UIState.Parts[p].bEnabled ? 1 : 0);
			st = (st + (nDelta > 0 ? 1 : 2)) % 3;
			m_UIState.Parts[p].bEnabled = (st != 0);
			m_UIState.Parts[p].bSolo    = (st == 2);
			m_Workers.m_bPartEnabled[p] = (st != 0);
			m_Workers.m_bPartSolo[p]    = (st == 2);
			if (st == 0) m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfOutNext)
		{
			unsigned p = (unsigned) outByte & 3;
			u8 o = (u8) ((m_UIState.Parts[p].ucOutput + (nDelta > 0 ? 1 : 3)) & 3);
			m_UIState.Parts[p].ucOutput = o;
			m_Workers.m_ucPartOut[p] = o;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActPerfChNext)
		{
			unsigned p = (unsigned) outByte & 3;
			u8 ch = (u8) ((m_UIState.Parts[p].ucMIDICh + (nDelta > 0 ? 1 : 16)) % 17);
			m_UIState.Parts[p].ucMIDICh = ch;
			m_Workers.m_ucPartMIDICh[p] = ch;
			m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActOutGainSet)
		{
			unsigned pct = (unsigned) (outVal < 0 ? 0 : (outVal > 100 ? 100 : outVal));
			m_nOutGainPct = pct;
			m_UIState.nOutGainPct = pct;
			if (m_pSound) m_pSound->SetOutGainPct (pct);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActBacklightSet)
		{
			unsigned pct = (unsigned) (outVal < 10 ? 10 : (outVal > 100 ? 100 : outVal));
			m_nBacklightPct = pct;
			m_UIState.nBacklightPct = pct;
			ApplyBacklight (pct);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActAngleCompNext)
		{
			m_nAngleComp = (unsigned) (((int) m_nAngleComp + (nDelta > 0 ? 1 : 6)) % 7);
			m_UIState.nAngleComp = m_nAngleComp;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActScreenSaver)
		{
			static const unsigned s_Opts[5] = { 0, 1, 3, 5, 10 };
			unsigned curIdx = 0;
			for (unsigned i = 0; i < 5; i++) if (s_Opts[i] == m_nScreenSaverMin) { curIdx = i; break; }
			unsigned next = s_Opts[(curIdx + (nDelta > 0 ? 1 : 4)) % 5];
			m_nScreenSaverMin = next;
			m_UIState.nScreenSaverMin = next;
			m_nIdleMs = 0;
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActLiveCutChanged)
		{
			ApplyLivePartOffsets ((unsigned) outByte & 3u);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActLiveDJFilterChanged || nRes == UIActLiveSpaceChanged)
		{
			if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, FALSE);
			m_bUIChanged = TRUE;
		}
		else if (nRes == UIActLiveDecayChanged)
		{
			m_Drums.SetLiveDecay ((int) m_UIState.cLiveDecay);
			for (unsigned p = 0; p < PERF_PARTS; p++) ApplyLivePartOffsets (p);
			m_bUIChanged = TRUE;
		}

		// Quick-select modal sync with physical encoders:
		// - Touch-opened modal stays open when turning its OWN encoder.
		// - Turning a DIFFERENT encoder closes the open quick-select modal, and if the new
		//   encoder has a linked modal, opens it in encoder mode (auto-close after 300 ms).
		TModalType autoM = ModalNone;
		if (m_UIState.Page == PagePerf)
		{
			if      (nIndex == 2) autoM = ModalPickPan;
			else if (nIndex == 3) autoM = ModalPickTr;
			else if (nIndex == 4) autoM = ModalPickOut;
			else if (nIndex == 5) autoM = ModalPickCh;
		}
		else if (m_UIState.Page == PageMod)
		{
			if      (nIndex == 1) autoM = ModalPickModSrc;
			else if (nIndex == 2) autoM = ModalPickModDst;
			else if (nIndex == 3) autoM = ModalPickModAmt;
		}
		boolean bIsQuickModal = (m_UIState.Modal == ModalPickPan
				      || m_UIState.Modal == ModalPickTr
				      || m_UIState.Modal == ModalPickOut
				      || m_UIState.Modal == ModalPickCh
				      || m_UIState.Modal == ModalPickModSrc
				      || m_UIState.Modal == ModalPickModDst
				      || m_UIState.Modal == ModalPickModAmt
				      || (m_UIState.Modal == ModalPatchPicker && m_nAutoModalUs > 0));
		if (autoM == ModalPickModDst)
		{
			m_UIState.nQuickModSlot = (unsigned) (m_UIState.nModSlot % 9);
			unsigned dst = (unsigned) (outVal >= 0 ? outVal : 0);
			m_UIState.nModDstTop = (dst / 24u) * 24u;
			if (m_UIState.nModDstTop > 96u) m_UIState.nModDstTop = 96u;
		}
		else if (autoM != ModalNone && m_UIState.Page == PageMod)
		{
			m_UIState.nQuickModSlot = (unsigned) (m_UIState.nModSlot % 9);
		}
		if (m_UIState.Modal == ModalNone)
		{
			if (autoM != ModalNone)
			{
				m_UIState.Modal = autoM;
				m_nAutoModalUs = m_nModalTimeoutDs * 100000u;
				m_bUIChanged = TRUE;
			}
		}
		else if (bIsQuickModal)
		{
			if (m_UIState.Modal == autoM)
			{
				// Same encoder: keep manual (0) if opened via touch, else refresh configured timer
				if (m_nAutoModalUs > 0) m_nAutoModalUs = m_nModalTimeoutDs * 100000u;
				m_bUIChanged = TRUE;
			}
			else
			{
				// Different encoder: close current quick modal, open new one in encoder mode if any
				m_UIState.Modal = autoM;
				m_nAutoModalUs = (autoM != ModalNone) ? (m_nModalTimeoutDs * 100000u) : 0u;
				m_bUIChanged = TRUE;
			}
		}
		return;
	}

	// Buf[6]: Big central jog wheel!
	if (m_UIState.Modal == ModalMidiLearn) return;
	if (m_UIState.Page == PageHome || m_UIState.Page == PagePerf || m_UIState.Page == PagePatch)
	{
		int next = ((int) m_UIState.nPatchIdx + (nDelta > 0 ? 1 : -1)) & 127;
		LoadBankPatch (m_UIState.nBank, (unsigned) next);
		if (m_UIState.Page == PagePerf)
		{
			boolean bCanAutoOpen = (m_UIState.Modal == ModalNone
					     || m_nAutoModalUs > 0
					     || m_UIState.Modal == ModalPatchPicker);
			if (bCanAutoOpen)
			{
				unsigned p = m_UIState.nActivePart & 3u;
				m_UIState.nPickPart = p;
				m_UIState.nPickBank = m_UIState.nBank % 26u;
				m_UIState.nPickIdx  = (unsigned) next;
				m_UIState.nPickTop  = ((unsigned) next / 16u) * 16u;
				if (m_UIState.Modal == ModalPatchPicker)
				{
					// Already open: keep manual (0) if opened via touch, else refresh configured timer
					if (m_nAutoModalUs > 0) m_nAutoModalUs = m_nModalTimeoutDs * 100000u;
				}
				else
				{
					m_UIState.Modal = ModalPatchPicker;
					m_nAutoModalUs = m_nModalTimeoutDs * 100000u;
				}
				m_bUIChanged = TRUE;
			}
		}
	}
	else if (m_UIState.Page == PageLive)
	{
		HandleEncoderDelta (4, nDelta); // Big central jog wheel sweeps DJ FLT!
	}
	else if (m_UIState.Page == PageSeq || m_UIState.Page == PageGlo)
	{
		int bpm = (int) ActiveSeq ().GetBPM () + nDelta;
		if (bpm < 40) bpm = 40;
		if (bpm > 240) bpm = 240;
		for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM ((unsigned) bpm);
		m_UIState.nBPM = (unsigned) bpm;
		m_bUIChanged = TRUE;
	}
	else
	{
		int b = 0, v = 0;
		if (m_UI.NudgeSelectedKnob (m_UIState, nDelta * 2, b, v))
		{
			BroadcastParam (b, v);
			m_bUIChanged = TRUE;
		}
	}
}

void CKernel::PollI2CEncoders (void)
{
	if (!m_bI2COK) return;

	s8 Buf[7];
	int nRet = m_I2C.Read (0x08, Buf, 7);
	m_UIState.nI2CLastRet = nRet;
	if (nRet != 7)
	{
		return;
	}

	boolean bAny = FALSE;
	for (int i = 0; i < 7; i++)
	{
		if (Buf[i] != 0)
		{
			m_UIState.I2CLastBuf[i] = Buf[i];
			int cur = (int) m_UIState.I2CMaxBuf[i];
			int val = (int) Buf[i];
			if ((val < 0 ? -val : val) > (cur < 0 ? -cur : cur))
			{
				m_UIState.I2CMaxBuf[i] = Buf[i];
			}
			HandleEncoderDelta (i, val);
			bAny = TRUE;
		}
	}
	if (bAny)
	{
		m_UIState.nI2CEvents++;
		if (m_UIState.Page == PageGlo) m_bUIChanged = TRUE;
	}
}

void CKernel::ScanPanelMatrix (void)
{
	// Turn off left mode LEDs while scanning buttons (prevents ghosting & half-lit glow)
	m_Pin22.Write (HIGH);
	for (unsigned r = 0; r < 4; r++)
	{
		m_RowPins[r].SetMode (GPIOModeInputPullUp, TRUE);
	}
	m_Timer.usDelay (10);

	for (unsigned c = 0; c < 4; c++)
	{
		m_ColPins[c].SetMode (GPIOModeOutput, TRUE);
		m_ColPins[c].Write (LOW);
		m_Timer.usDelay (50);

		for (unsigned r = 0; r < 4; r++)
		{
			boolean bPressed = (m_RowPins[r].Read () == LOW);
			if (bPressed != m_bMatrixState[c][r])
			{
				m_bMatrixState[c][r] = bPressed;
				m_bUIChanged = TRUE;

				if (bPressed)
				{
					WakeScreen ();
					m_UIState.nLastKeyCol = (int) c;
					m_UIState.nLastKeyRow = (int) r;
					if (c == 0 && m_UIState.Modal == ModalMidiLearn)
						m_UIState.Modal = ModalNone;
					if (c == 0 && r == 0) // PERF <-> MULTI
					{
						if (m_UIState.Page == PagePerfMgr)
							m_UIState.Page = PagePerf;
						else
							m_UIState.Page = PagePerfMgr;
						m_UIState.nSelectedKnob = 0;
						m_UIState.nSubCol = 0;
					}
					else if (c == 0 && r == 1) // PATCH <-> BROWSER
					{
						if (m_UIState.Page == PageHome)
							m_UIState.Page = PagePatch;
						else
							m_UIState.Page = PageHome;
						m_UIState.nSelectedKnob = 0;
						m_UIState.nSubCol = 0;
					}
					else if (c == 0 && r == 2) // VOICE: OSC -> FILT -> ENV -> LFO -> MOD -> FX -> OSC
					{
						switch (m_UIState.Page)
						{
						case PageOsc:  m_UIState.Page = PageFilt; break;
						case PageFilt: m_UIState.Page = PageEnv;  break;
						case PageEnv:  m_UIState.Page = PageLfo;  break;
						case PageLfo:  m_UIState.Page = PageMod;  break;
						case PageMod:  m_UIState.Page = PageFx;   break;
						case PageFx:   m_UIState.Page = PageOsc;  break;
						default:       m_UIState.Page = PageOsc;  break;
						}
						m_UIState.nSelectedKnob = 0;
						m_UIState.nSubCol = 0;
					}
					else if (c == 0 && r == 3) // GLOBAL: cycle 5 sub-tabs left-to-right (GLOBAL -> MICRO -> VEL -> MIDI -> LEARN)
					{
						if (m_UIState.Page == PageGlo)
						{
							switch (m_UIState.nGloSub)
							{
							case 0:  m_UIState.nGloSub = 1; break;
							case 1:  m_UIState.nGloSub = 3; break;
							case 3:  m_UIState.nGloSub = 2; break;
							case 2:  m_UIState.nGloSub = 4; break;
							default: m_UIState.nGloSub = 0; break;
							}
						}
						else
						{
							m_UIState.Page = PageGlo;
						}
						m_UIState.nSelectedKnob = 0;
						m_UIState.nSubCol = 0;
					}
					else if (c == 1 && r == 0) // UNDO
					{
						const TEditHistoryEntry *pE = m_History.Undo ();
						if (pE)
						{
							ApplyPatchSnapshot (pE->nPart, pE->Before);
							CString msg;
							msg.Format ("UNDO: %s", pE->Label);
							ShowToast ((const char *) msg, FALSE);
						}
						else ShowToast ("NOTHING TO UNDO", TRUE);
					}
					else if (c == 1 && r == 1) // REDO
					{
						const TEditHistoryEntry *pE = m_History.Redo ();
						if (pE)
						{
							ApplyPatchSnapshot (pE->nPart, pE->After);
							CString msg;
							msg.Format ("REDO: %s", pE->Label);
							ShowToast ((const char *) msg, FALSE);
						}
						else ShowToast ("NOTHING TO REDO", TRUE);
					}
					else if (c == 1 && r == 2) // COPY: modal Single vs All on multi-element pages, instant on MULTI/ARP
					{
						if (m_UIState.Modal == ModalCopyScope)
						{
							m_UIState.Modal = ModalNone;
							ExecuteCopyScope (CS_ELEMENT);
						}
						else
						{
							EEditElemType eType = EE_NONE;
							int nIdx = 0;
							GetEditContext (eType, nIdx);
							if (eType == EE_NONE)
							{
								ShowToast ("NOTHING TO COPY ON THIS PAGE", TRUE);
							}
							else if (eType == EE_SEQ)
							{
								ShowToast ("SEQ COPY NOT SUPPORTED", TRUE);
							}
							else if (eType == EE_PART || eType == EE_ARP)
							{
								ExecuteCopyScope (CS_PAGE);
							}
							else
							{
								EditElemLabel (eType, nIdx, CS_ELEMENT, m_UIState.ModalBtn1, sizeof (m_UIState.ModalBtn1));
								EditElemLabel (eType, nIdx, CS_PAGE, m_UIState.ModalBtn2, sizeof (m_UIState.ModalBtn2));
								CString body;
								body.Format ("COPY %s OR %s? (PART %u)",
									     m_UIState.ModalBtn1,
									     m_UIState.ModalBtn2,
									     (m_UIState.nActivePart & 3u) + 1);
								OpenModal (ModalCopyScope, "COPY SCOPE", (const char *) body);
							}
						}
					}
					else if (c == 1 && r == 3) // PASTE
					{
						if (m_Clipboard.eScope == CS_EMPTY)
						{
							ShowToast ("CLIPBOARD EMPTY", TRUE);
						}
						else
						{
							EEditElemType eType = EE_NONE;
							int nIdx = 0;
							GetEditContext (eType, nIdx);
							if (!EditClipboardCompatible (m_Clipboard, eType, nIdx, m_Clipboard.eScope))
							{
								ShowToast ("INCOMPATIBLE COPY TYPE", TRUE);
							}
							else
							{
								m_PendingPasteType = eType;
								m_PendingPasteIdx = nIdx;
								char prompt[64];
								EditFormatPastePrompt (m_Clipboard, eType, nIdx, m_UIState.nActivePart, prompt, sizeof (prompt));
								OpenModal (ModalPasteConfirm, "CONFIRM PASTE", prompt);
							}
						}
					}
					else if (c == 2 && r == 0) // NOTE: C major audition on active Part (C4, E4, G4) + full DIN MIDI OUT
					{
						if (!m_bNoteAuditionActive)
						{
							unsigned ap = m_UIState.nActivePart & 3;
							u8 ch = (m_UIState.Parts[ap].ucMIDICh > 0) ? (u8) ((m_UIState.Parts[ap].ucMIDICh - 1) & 0x0F) : 0;
							m_NoteAuditionPart = (u8) ap;
							m_bNoteAuditionActive = TRUE;
							m_Workers.PushEvent (ap, PartEvtMIDI, 0x90, 60, 96);
							m_Workers.PushEvent (ap, PartEvtMIDI, 0x90, 64, 96);
							m_Workers.PushEvent (ap, PartEvtMIDI, 0x90, 67, 96);
							SendDINMIDIMsg ((u8) (0x90 | ch), 60, 96);
							SendDINMIDIMsg ((u8) (0x90 | ch), 64, 96);
							SendDINMIDIMsg ((u8) (0x90 | ch), 67, 96);
							m_nMIDILedTicks = 8;
							CString msg;
							if (!m_Workers.m_bPartEnabled[ap])
							{
								msg.Format ("NOTE: PART %u IS MUTED!", ap + 1);
								ShowToast ((const char *) msg, TRUE);
							}
							else
							{
								msg.Format ("NOTE: C MAJ -> PART %u", ap + 1);
								ShowToast ((const char *) msg, FALSE);
							}
						}
					}
					else if (c == 2 && r == 1) // PANIC: stop song, all sequencers, drums, preview & voices
					{
						m_nRollFingerID = -1;
						m_nFillFingerID = -1;
						m_nNudgeFingerID = -1;
						m_UIState.nLiveNudgeDir = 0;
						if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, TRUE);
						FlushPendingDrumNoteOffs ();
						if (m_bMidiClkOutRunning)
						{
							m_bMidiClkOutRunning = FALSE;
							m_nMidiClkOutAccUs = 0u;
							SendSeqExtMIDI (0xFCu, 0, 0, TRUE);
						}
						m_Song.Stop (m_Seq, m_Drums);
						m_Drums.SetPlaying (FALSE);
						m_UIState.bSeqLibPreview = FALSE;
						m_UIState.nSeqLibPreviewIdx = -1;
						for (unsigned p = 0; p < PERF_PARTS; p++)
						{
							m_Seq[p].SetPlaying (FALSE, m_Workers.GetSynth (p));
							m_Seq[p].AllNotesOff (m_Workers.GetSynth (p));
						}
						BroadcastAllNotesOff ();
						m_bNoteAuditionActive = FALSE;
						ShowToast ("ALL NOTES OFF", FALSE);
					}
					else if (c == 2 && r == 2) // RECALL
					{
						CString prompt;
						prompt.Format ("RECALL %c%03u TO PART %u?",
							       (char) ('A' + (m_UIState.nBank % 26)),
							       (m_UIState.nPatchIdx & 127) + 1,
							       (m_UIState.nActivePart & 3) + 1);
						OpenModal (ModalRecallConfirm, "RECALL PATCH", (const char *) prompt);
					}
					else if (c == 2 && r == 3) // SAVE
					{
						unsigned db = m_UIState.nBank % 26;
						unsigned ds = m_UIState.nPatchIdx & 127;
						if (m_BankUsed[db][ds])
						{
							m_nPendingDstBank = db;
							m_nPendingDstSlot = ds;
							CString body;
							body.Format ("Overwrite %c%03u?", (char) ('A' + db), ds + 1);
							OpenModal (ModalOverwritePatch, I18nT (m_Lang, K_MODAL_OVERWR_T), (const char *) body);
						}
						else
						{
							ExecuteSavePatch (db, ds);
						}
					}
					else if (c == 3 && (r == 0 || r == 1)) // INC (r==0) / DEC (r==1): cycle panels/sub-tabs, else Parts 1..4
					{
						const int nDir = (r == 0) ? 1 : -1;
						switch (m_UIState.Page)
						{
						case PageLive:
						case PagePerf:
						case PagePerfMgr:
						case PageHome:
						case PagePatch:
							SelectActivePart ((unsigned) ((int) m_UIState.nActivePart + nDir + 4) & 3u);
							break;
						case PageOsc:
							if (m_UIState.nOscSub == 0)
								m_UIState.nSelOsc = (m_UIState.nSelOsc + nDir + 3) % 3;
							else if (m_UIState.nOscSub == 1)
								m_UIState.nSubCol ^= 1u;
							else
								SelectActivePart ((unsigned) ((int) m_UIState.nActivePart + nDir + 4) & 3u);
							break;
						case PageFilt:
							if (m_UIState.nFiltSub == 0)
								m_UIState.nSelFilt = (m_UIState.nSelFilt + nDir + 2) % 2;
							else
								SelectActivePart ((unsigned) ((int) m_UIState.nActivePart + nDir + 4) & 3u);
							break;
						case PageEnv:
							m_UIState.nSelEnv = (m_UIState.nSelEnv + nDir + 2) % 2;
							break;
						case PageLfo:
							if (m_UIState.nLfoSub == 0)
								m_UIState.nSelLfo = (m_UIState.nSelLfo + nDir + 3) % 3;
							else
								m_UIState.nSubCol ^= 1u;
							break;
						case PageMod:
							m_UIState.nModSlot = (m_UIState.nModSlot + nDir + 9) % 9;
							break;
						case PageFx:
							{
								// Visual left-to-right order: DRV(3), CHO(1), D/R/S(0), PHS(2)
								static const int s_FxOrder[4] = { 3, 1, 0, 2 };
								int pos = 0;
								for (int i = 0; i < 4; i++)
								{
									if (s_FxOrder[i] == m_UIState.nSelFx) { pos = i; break; }
								}
								m_UIState.nSelFx = s_FxOrder[(pos + nDir + 4) & 3];
							}
							break;
						case PageArp:
							if (m_UIState.nArpSub == 1 || m_UIState.nArpSub == 2)
								m_UIState.nSubCol ^= 1u;
							else
								SelectActivePart ((unsigned) ((int) m_UIState.nActivePart + nDir + 4) & 3u);
							break;
						case PageSeq:
							{
								// Cycle all 7 views: SONG(0) <-> SEQ(1) <-> DRUM(2) <-> KIT(3) <-> LIB MEL(4/0) <-> LIB DRM(4/1) <-> LIB SONG(4/2)
								int pos = (m_UIState.nSeqSub < 4u) ? (int) m_UIState.nSeqSub : (4 + (int) (m_UIState.nSeqLibMode % 3u));
								pos = (pos + nDir + 7) % 7;
								if (pos < 4)
								{
									m_UIState.nSeqSub = (unsigned) pos;
									m_UIState.nSeqLibMode = 0u;
									if (pos == 0 && m_Song.IsPlaying ())
									{
										unsigned cr = m_Song.GetCurrentRow ();
										if (cr < m_UIState.nSongTopRow) m_UIState.nSongTopRow = cr;
										else if (cr >= m_UIState.nSongTopRow + 5u) m_UIState.nSongTopRow = cr - 4u;
									}
								}
								else
								{
									m_UIState.nSeqSub = 4u;
									m_UIState.nSeqLibMode = (unsigned) (pos - 4);
									m_UIState.nSeqLibPage = 0u;
									m_UIState.nSeqLibSel = 0u;
								}
							}
							break;
						case PageGlo:
							{
								// Visual left-to-right order: GLOBAL(0) <-> MICRO(1) <-> VEL(3) <-> MIDI(2) <-> LEARN(4)
								static const unsigned s_GloOrder[5] = { 0, 1, 3, 2, 4 };
								int pos = 0;
								for (int i = 0; i < 5; i++)
								{
									if (s_GloOrder[i] == m_UIState.nGloSub) { pos = i; break; }
								}
								m_UIState.nGloSub = s_GloOrder[(pos + nDir + 5) % 5];
							}
							break;
						case PageCredits:
						default:
							break;
						}
						m_UIState.nSelectedKnob = 0;
					}
				}
				else if (c == 2 && r == 0) // NOTE released: clean Note Off on exact auditioned Part + DIN MIDI OUT
				{
					if (m_bNoteAuditionActive)
					{
						unsigned ap = m_NoteAuditionPart & 3;
						u8 ch = (m_UIState.Parts[ap].ucMIDICh > 0) ? (u8) ((m_UIState.Parts[ap].ucMIDICh - 1) & 0x0F) : 0;
						m_bNoteAuditionActive = FALSE;
						m_Workers.PushEvent (ap, PartEvtMIDI, 0x80, 60, 0);
						m_Workers.PushEvent (ap, PartEvtMIDI, 0x80, 64, 0);
						m_Workers.PushEvent (ap, PartEvtMIDI, 0x80, 67, 0);
						SendDINMIDIMsg ((u8) (0x80 | ch), 60, 0);
						SendDINMIDIMsg ((u8) (0x80 | ch), 64, 0);
						SendDINMIDIMsg ((u8) (0x80 | ch), 67, 0);
					}
				}
			}
		}

		m_ColPins[c].SetMode (GPIOModeInput, TRUE);
		m_Timer.usDelay (10);
	}

	// Drive front-panel mode LEDs: Beat Chaser on PageLive, active mode LED everywhere else
	if (m_UIState.Page == PageLive)
	{
		if (m_UIState.bLiveTransportPlaying)
		{
			unsigned beatLed = m_UIState.nLiveBeat & 3u;
			for (unsigned r = 0; r < 4; r++)
			{
				m_RowPins[r].SetMode (GPIOModeOutput, TRUE);
				m_RowPins[r].Write (r == beatLed ? HIGH : LOW);
			}
			m_Pin22.Write (LOW);
		}
		else
		{
			for (unsigned r = 0; r < 4; r++)
			{
				m_RowPins[r].SetMode (GPIOModeOutput, TRUE);
				m_RowPins[r].Write (LOW);
			}
			m_Pin22.Write (HIGH);
		}
	}
	else
	{
		unsigned nModeLed = 0;
		switch (m_UIState.Page)
		{
		case PagePerf:
		case PagePerfMgr: nModeLed = 0; break; // PERF / MULTI
		case PageHome:
		case PagePatch:   nModeLed = 1; break; // PATCH / BRWS
		case PageGlo:
		case PageCredits: nModeLed = 3; break; // GLOBAL
		default:          nModeLed = 2; break; // VOICE (OSC/FILT/ENV/LFO/MOD/FX/ARP/SEQ)
		}
		for (unsigned r = 0; r < 4; r++)
		{
			m_RowPins[r].SetMode (GPIOModeOutput, TRUE);
			m_RowPins[r].Write (r == nModeLed ? HIGH : LOW);
		}
		m_Pin22.Write (LOW);
	}
}

void CKernel::SendDINMIDIMsg (u8 ucStatus, u8 ucD1, u8 ucD2)
{
	if (ucStatus >= 0xF8)
	{
		if (ucStatus == 0xFE) return; // skip Active Sensing spam
		m_Serial.Write (&ucStatus, 1);
		return;
	}
	u8 type = ucStatus & 0xF0;
	if (type == 0xC0 || type == 0xD0)
	{
		u8 Msg[2] = { ucStatus, (u8) (ucD1 & 0x7F) };
		m_Serial.Write (Msg, 2);
		return;
	}
	u8 Msg[3] = { ucStatus, (u8) (ucD1 & 0x7F), (u8) (ucD2 & 0x7F) };
	m_Serial.Write (Msg, 3);
}

void CKernel::SendDINMIDINote (boolean bOn, u8 ucNote, u8 ucVelocity)
{
	SendDINMIDIMsg (bOn ? 0x90 : 0x80, ucNote, ucVelocity);
}

void CKernel::SendUSBMIDIMsg (u8 ucStatus, u8 ucD1, u8 ucD2)
{
	if (!m_pUSBMIDI || !m_bUSBMIDIOutOK) return;
	if (ucStatus == 0xFEu) return;

	u8 b0 = 0, b1 = ucStatus, b2 = 0, b3 = 0;
	if (ucStatus >= 0xF8u)
	{
		b0 = 0x0Fu;	// Single Byte (Real-Time)
	}
	else if ((ucStatus & 0xF0u) == 0xC0u || (ucStatus & 0xF0u) == 0xD0u)
	{
		b0 = (u8) (ucStatus >> 4);
		b2 = ucD1 & 0x7Fu;
	}
	else if (ucStatus >= 0x80u && ucStatus < 0xF0u)
	{
		b0 = (u8) (ucStatus >> 4);
		b2 = ucD1 & 0x7Fu;
		b3 = ucD2 & 0x7Fu;
	}
	else
	{
		return;
	}

	if (!IsReleaseCriticalMIDI (ucStatus, ucD1, ucD2) && m_nUSBMIDITxLen >= (sizeof (m_USBMIDITxBuf) - 64u))
	{
		return; // reserve last 64 bytes (16 packets) strictly for NoteOff / Sustain-up / Panic
	}
	if (m_nUSBMIDITxLen + 4u > sizeof (m_USBMIDITxBuf))
	{
		return;
	}
	m_USBMIDITxBuf[m_nUSBMIDITxLen++] = b0;
	m_USBMIDITxBuf[m_nUSBMIDITxLen++] = b1;
	m_USBMIDITxBuf[m_nUSBMIDITxLen++] = b2;
	m_USBMIDITxBuf[m_nUSBMIDITxLen++] = b3;
}

void CKernel::FlushUSBMIDIOut (void)
{
	if (m_nUSBMIDITxLen == 0u) return;
	unsigned nLen = m_nUSBMIDITxLen;
	m_nUSBMIDITxLen = 0u;
	if (!m_pUSBMIDI || !m_bUSBMIDIOutOK) return;

	for (unsigned offset = 0u; offset < nLen; )
	{
		unsigned chunk = nLen - offset;
		if (chunk > 64u) chunk = 64u;
		unsigned nT0 = m_Timer.GetClockTicks ();
		boolean bOK = m_pUSBMIDI->SendEventPackets (m_USBMIDITxBuf + offset, chunk);
		unsigned nElapsedUs = m_Timer.GetClockTicks () - nT0;
		if (!bOK || nElapsedUs > 5000u)
		{
			m_bUSBMIDIOutOK = FALSE;
			break;
		}
		offset += chunk;
	}
}

void CKernel::SendSeqExtMIDI (u8 ucStatus, u8 ucD1, u8 ucD2, boolean bLogMon)
{
	if (bLogMon)
	{
		u8 ucLen = (ucStatus >= 0xF8u) ? 1u : (((ucStatus & 0xF0u) == 0xC0u || (ucStatus & 0xF0u) == 0xD0u) ? 2u : 3u);
		RecordMidiMonEvent (ucStatus, ucD1, ucD2, ucLen, 2u);
	}
	if (m_bSeqMidiOut)
	{
		SendDINMIDIMsg (ucStatus, ucD1, ucD2);
		SendUSBMIDIMsg (ucStatus, ucD1, ucD2);
	}
}

static TMidiMonEntry s_MidiMonBuf[MIDI_MON_CAP];
static char s_MidiLogBuf[MIDI_MON_LOG_MAX];

static const char *const s_MMNoteNames[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

static void MidiNoteToStr (u8 n, char *out)
{
	int oct = (int) (n / 12u) - 1;
	const char *nm = s_MMNoteNames[n % 12u];
	unsigned i = 0;
	while (nm[i]) { out[i] = nm[i]; i++; }
	if (oct < 0) { out[i++] = '-'; out[i++] = (char) ('0' + (-oct)); }
	else         { out[i++] = (char) ('0' + oct); }
	out[i] = '\0';
}

static boolean MidiMonPassesFilter (const TUIState &st, const TMidiMonEntry &e)
{
	if (!(st.nMidiMonFilterMask & e.ucFilter)) return FALSE;
	if (st.nMidiMonSrcFilter == 0u && e.ucSource == 2u) return FALSE; // ALL hides SEQ by default
	if (st.nMidiMonSrcFilter == 1u && e.ucSource != 0u) return FALSE; // DIN only
	if (st.nMidiMonSrcFilter == 2u && e.ucSource != 1u) return FALSE; // USB only
	if (st.nMidiMonSrcFilter == 3u && e.ucSource != 2u) return FALSE; // SEQ only
	// 4u = ALL+SEQ passes DIN (0), USB (1), and SEQ (2)
	if (st.nMidiMonChFilter > 0u && e.ucStatus < 0xF0u)
	{
		unsigned ch = (unsigned) (e.ucStatus & 0x0Fu) + 1u;
		if (ch != st.nMidiMonChFilter) return FALSE;
	}
	return TRUE;
}

void CKernel::ClearMidiMonitor (void)
{
	m_UIState.nMidiMonCount = 0;
	m_UIState.nMidiMonHead = 0;
	m_UIState.nMidiMonTotalRx = 0;
	m_UIState.nMidiMonClockBPM = 0;
	m_nMidiClkLastUs = 0;
	m_nMidiClkAvgUs = 0;
	m_nMidiClkCount = 0;
	m_nMidiMonLastUs = CTimer::GetClockTicks ();
	m_nMidiMonNowMs = 0;
}

void CKernel::UpdateMidiMonStuck (void)
{
	unsigned nowUs = CTimer::GetClockTicks ();
	unsigned dtUs = nowUs - m_nMidiMonLastUs;
	if (dtUs >= 1000u)
	{
		unsigned dMs = dtUs / 1000u;
		m_nMidiMonNowMs += dMs;
		m_nMidiMonLastUs += dMs * 1000u;
	}

	unsigned active = 0;
	unsigned stuck = 0;
	for (unsigned ch = 0; ch < 16; ch++)
	{
		for (unsigned n = 0; n < 128; n++)
		{
			unsigned tOn = s_NoteOnMs[ch][n];
			if (tOn == 0) continue;
			active++;
			unsigned ageMs = m_nMidiMonNowMs - tOn;
			if (ageMs >= 5000u)
			{
				if (stuck < 4u)
				{
					m_UIState.MidiMonStuck[stuck].ucCh = (u8) (ch + 1u);
					m_UIState.MidiMonStuck[stuck].ucNote = (u8) n;
					m_UIState.MidiMonStuck[stuck].nAgeSec = ageMs / 1000u;
				}
				stuck++;
			}
		}
	}
	m_UIState.nMidiMonActiveNotes = active;
	m_UIState.nMidiMonStuckCount = stuck;
}

static void SnapshotActiveNotes (char *pOut, size_t nCap, unsigned nowMs)
{
	if (nCap == 0) return;
	pOut[0] = '\0';
	size_t pos = 0;
	unsigned count = 0;
	for (unsigned ch = 0; ch < 16; ch++)
	{
		for (unsigned n = 0; n < 128; n++)
		{
			unsigned tOn = s_NoteOnMs[ch][n];
			if (tOn == 0) continue;
			unsigned ageMs = nowMs - tOn;
			char nStr[8];
			MidiNoteToStr ((u8) n, nStr);
			CString item;
			item.Format ("%sCh%u:%s(%u,%ums)", count ? " " : "", ch + 1u, nStr, n, ageMs);
			unsigned ln = (unsigned) item.GetLength ();
			if (pos + ln < nCap - 1u)
			{
				memcpy (pOut + pos, (const char *) item, ln);
				pos += ln;
				pOut[pos] = '\0';
			}
			count++;
		}
	}
	if (count == 0 && nCap >= 5)
	{
		strcpy (pOut, "none");
	}
}

CDevice *CKernel::AcquireUSBDrive (void)
{
	CDevice *pUSB = m_DeviceNameService.GetDevice ("umsd1-1", TRUE);
	if (pUSB == 0) pUSB = m_DeviceNameService.GetDevice ("umsd1", TRUE);
	if (pUSB == 0)
	{
		m_UI.DrawSavingBanner ("Unplug & replug USB stick (15s)...", m_Lang);
		s_bAllowUSBMassStorage = TRUE;
		for (unsigned t = 0; t < 150; t++)
		{
			m_USBHCI.UpdatePlugAndPlay ();
			pUSB = m_DeviceNameService.GetDevice ("umsd1-1", TRUE);
			if (pUSB == 0) pUSB = m_DeviceNameService.GetDevice ("umsd1", TRUE);
			if (pUSB != 0) break;
			m_Timer.MsDelay (100);
		}
		s_bAllowUSBMassStorage = FALSE;
	}
	return pUSB;
}

boolean CKernel::SaveMidiLogToUSB (void)
{
	CDevice *pDev = AcquireUSBDrive ();
	if (pDev == 0)
	{
		ShowToast (I18nT (m_Lang, K_TOAST_NO_USB), TRUE);
		return FALSE;
	}
	m_UI.DrawSavingBanner ("Saving USB:/MIDILOG.TXT...", m_Lang);
	CFATFileSystem FS;
	if (!FS.Mount (pDev))
	{
		ShowToast (I18nT (m_Lang, K_TOAST_USB_MOUNT), TRUE);
		return FALSE;
	}
	unsigned h = FS.FileCreate ("MIDILOG.TXT");
	if (h == 0)
	{
		FS.UnMount ();
		ShowToast ("Cannot create MIDILOG.TXT", TRUE);
		return FALSE;
	}
	const char *pHdr = "EssenceX MIDI Monitor Log (ms | src | ch | message | hex)\r\n";
	FS.FileWrite (h, pHdr, strlen (pHdr));

	char snapBuf[256];
	if (s_LastStuckSnap[0] != '\0')
	{
		strncpy (snapBuf, s_LastStuckSnap, sizeof (snapBuf) - 1);
		snapBuf[sizeof (snapBuf) - 1] = '\0';
	}
	else
	{
		SnapshotActiveNotes (snapBuf, sizeof (snapBuf), m_nMidiMonNowMs);
	}

	CString diag;
	diag.Format ("USB: spd=%u split=%u hub=%u epType=%u maxPkt=%u intv=%u urbOK=%u urbEmpty=%u urbErr=%u lastErr=%u pktTot=%u pktRej=%u lastRej=%02X %02X %02X %02X\r\n"
		     "QUEUES: usbRxMax=%u usbRxDrop=%u usbSysDrop=%u evtQMax=%u evtQDrop=%u syEvqPause=%u maxChunkUs=%u\r\n"
		     "STUCK_SNAP: %s\r\n---\r\n",
		     g_USBMIDIDiag.nSpeed, g_USBMIDIDiag.nIsSplit, g_USBMIDIDiag.nHubAddr,
		     g_USBMIDIDiag.nEpType, g_USBMIDIDiag.nMaxPkt, g_USBMIDIDiag.nInterval,
		     g_USBMIDIDiag.nUrbOK, g_USBMIDIDiag.nUrbEmpty, g_USBMIDIDiag.nUrbErr, g_USBMIDIDiag.nLastErr,
		     g_USBMIDIDiag.nPktTotal, g_USBMIDIDiag.nPktRejected,
		     g_USBMIDIDiag.ucLastRej[0], g_USBMIDIDiag.ucLastRej[1],
		     g_USBMIDIDiag.ucLastRej[2], g_USBMIDIDiag.ucLastRej[3],
		     s_nUSBMIDIRxMax, s_nUSBMIDIRxDrop, s_nUSBMIDISysDrop,
		     s_nEvtQMax, s_nEvtQDrop, s_nSyEvqPause, s_nMaxChunkUs,
		     snapBuf);
	FS.FileWrite (h, (const char *) diag, (unsigned) diag.GetLength ());

	if (m_UIState.nMidiMonLogBytes > 0)
	{
		FS.FileWrite (h, s_MidiLogBuf, m_UIState.nMidiMonLogBytes);
	}
	FS.FileClose (h);
	FS.UnMount ();

	s_LastStuckSnap[0] = '\0';
	CString msg;
	msg.Format ("Saved USB:/MIDILOG.TXT (%u evt)", m_UIState.nMidiMonLogEvents);
	ShowToast ((const char *) msg, FALSE);
	return TRUE;
}

void CKernel::RecordMidiMonEvent (u8 ucStatus, u8 ucData1, u8 ucData2, u8 ucLen, u8 ucSource)
{
	// Skip internal SEQ events entirely unless user explicitly selects SEQ (3) or ALL+SEQ (4)
	if (ucSource == 2u && m_UIState.nMidiMonSrcFilter != 3u && m_UIState.nMidiMonSrcFilter != 4u)
		return;

	if (m_UIState.pMidiMonBuf == 0) m_UIState.pMidiMonBuf = s_MidiMonBuf;

	unsigned nowUs = CTimer::GetClockTicks ();
	unsigned dtUs = nowUs - m_nMidiMonLastUs;
	if (dtUs >= 1000u)
	{
		unsigned dMs = dtUs / 1000u;
		m_nMidiMonNowMs += dMs;
		m_nMidiMonLastUs += dMs * 1000u;
	}

	u8 ucType = (ucStatus < 0xF0u) ? (u8) (ucStatus & 0xF0u) : ucStatus;
	u8 ucFilter = MMF_SYS;
	if (ucType == 0x90u || ucType == 0x80u)      ucFilter = MMF_NOTE;
	else if (ucType == 0xB0u)                    ucFilter = MMF_CC;
	else if (ucType == 0xC0u)                    ucFilter = MMF_PC;
	else if (ucType == 0xE0u)                    ucFilter = MMF_PB;
	else if (ucType == 0xD0u || ucType == 0xA0u) ucFilter = MMF_AT;
	else if (ucStatus >= 0xF8u && ucStatus <= 0xFCu) ucFilter = MMF_CLK;

	// Clock BPM estimator (24 PPQN)
	if (ucStatus == 0xF8u)
	{
		if (m_nMidiClkLastUs != 0)
		{
			unsigned tickUs = nowUs - m_nMidiClkLastUs;
			if (tickUs > 5000u && tickUs < 150000u)
			{
				m_nMidiClkAvgUs = (m_nMidiClkAvgUs == 0) ? tickUs : ((m_nMidiClkAvgUs * 7u + tickUs) >> 3u);
				m_nMidiClkCount++;
				if (m_nMidiClkCount >= 6u)
				{
					m_nMidiClkCount = 0;
					unsigned bpm = 60000000u / (m_nMidiClkAvgUs * 24u);
					if (bpm >= 20u && bpm <= 300u) m_UIState.nMidiMonClockBPM = bpm;
				}
			}
		}
		m_nMidiClkLastUs = nowUs;
	}

	// Track active / stuck notes across all 16 MIDI channels (exclude internal SEQ)
	if (ucSource != 2u && ucStatus < 0xF0u)
	{
		unsigned ch = ucStatus & 0x0Fu;
		if (ucType == 0x90u && ucData2 > 0u)
		{
			s_NoteOnMs[ch][ucData1 & 127u] = m_nMidiMonNowMs | 1u;
		}
		else if (ucType == 0x80u || (ucType == 0x90u && ucData2 == 0u))
		{
			s_NoteOnMs[ch][ucData1 & 127u] = 0u;
		}
		else if (ucType == 0xB0u && (ucData1 == 120u || ucData1 == 123u))
		{
			memset (s_NoteOnMs[ch], 0, sizeof (s_NoteOnMs[ch]));
		}
	}

	m_UIState.nMidiMonTotalRx++;

	TMidiMonEntry e;
	e.nTimeMs  = m_nMidiMonNowMs;
	e.ucSource = ucSource;
	e.ucStatus = ucStatus;
	e.ucData1  = ucData1;
	e.ucData2  = ucData2;
	e.ucLen    = ucLen;
	e.ucFilter = ucFilter;

	// Avoid flooding the 128-slot ring buffer with hidden 0xF8 clock pulses
	if (!m_UIState.bMidiMonPaused && (ucStatus != 0xF8u || (m_UIState.nMidiMonFilterMask & MMF_CLK)))
	{
		s_MidiMonBuf[m_UIState.nMidiMonHead] = e;
		m_UIState.nMidiMonHead = (m_UIState.nMidiMonHead + 1u) % MIDI_MON_CAP;
		if (m_UIState.nMidiMonCount < MIDI_MON_CAP) m_UIState.nMidiMonCount++;
		if (m_UIState.Page == PageGlo && m_UIState.nGloSub == 2)
			m_bMidiMonDirty = TRUE;
	}

	// Append filtered event to USB RAM log buffer
	if (m_UIState.bMidiMonLogging && MidiMonPassesFilter (m_UIState, e))
	{
		char nStr[8];
		CString line;
		const char *src = (ucSource == 2u) ? "SEQ" : (ucSource == 1u ? "USB" : "DIN");
		unsigned ch = (ucStatus < 0xF0u) ? ((unsigned) (ucStatus & 0x0Fu) + 1u) : 0u;
		if (ucType == 0x90u && ucData2 > 0u)
		{
			MidiNoteToStr (ucData1 & 127u, nStr);
			line.Format ("%05u.%03u %s Ch%02u NoteOn  %-3s (%u) V%u [%02X %02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, nStr, ucData1, ucData2, ucStatus, ucData1, ucData2);
		}
		else if (ucType == 0x80u || (ucType == 0x90u && ucData2 == 0u))
		{
			MidiNoteToStr (ucData1 & 127u, nStr);
			line.Format ("%05u.%03u %s Ch%02u NoteOff %-3s (%u) [%02X %02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, nStr, ucData1, ucStatus, ucData1, ucData2);
		}
		else if (ucType == 0xB0u)
		{
			line.Format ("%05u.%03u %s Ch%02u CC #%03u=%u [%02X %02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, ucData1, ucData2, ucStatus, ucData1, ucData2);
		}
		else if (ucType == 0xC0u)
		{
			line.Format ("%05u.%03u %s Ch%02u PC %03u [%02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, ucData1, ucStatus, ucData1);
		}
		else if (ucType == 0xE0u)
		{
			int pb = ((int) ucData1 | ((int) ucData2 << 7)) - 8192;
			line.Format ("%05u.%03u %s Ch%02u PB %s%d [%02X %02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, pb > 0 ? "+" : "", pb, ucStatus, ucData1, ucData2);
		}
		else if (ucType == 0xD0u)
		{
			line.Format ("%05u.%03u %s Ch%02u ChanAT %u [%02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, ucData1, ucStatus, ucData1);
		}
		else if (ucType == 0xA0u)
		{
			MidiNoteToStr (ucData1 & 127u, nStr);
			line.Format ("%05u.%03u %s Ch%02u PolyAT %-3s (%u)=%u [%02X %02X %02X]\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ch, nStr, ucData1, ucData2, ucStatus, ucData1, ucData2);
		}
		else
		{
			line.Format ("%05u.%03u %s -- %02X %02X %02X\r\n",
				     e.nTimeMs / 1000u, e.nTimeMs % 1000u, src, ucStatus, ucData1, ucData2);
		}
		unsigned ln = (unsigned) line.GetLength ();
		if (m_UIState.nMidiMonLogBytes + ln < MIDI_MON_LOG_MAX - 16u)
		{
			memcpy (s_MidiLogBuf + m_UIState.nMidiMonLogBytes, (const char *) line, ln);
			m_UIState.nMidiMonLogBytes += ln;
			m_UIState.nMidiMonLogEvents++;
		}
	}
}

void CKernel::HandleMIDIMessage (u8 ucStatus, u8 ucData1, u8 ucData2, const char *pSource)
{
	u8 ucSrc = (pSource && pSource[0] == 'U') ? 1u : 0u;
	u8 ucMsgLen = ((ucStatus & 0xF0u) == 0xC0u || (ucStatus & 0xF0u) == 0xD0u) ? 2u : 3u;
	RecordMidiMonEvent (ucStatus, ucData1, ucData2, ucMsgLen, ucSrc);
	if (m_bMidiPreventSaver)
	{
		WakeScreen ();
	}
	if (m_bSoftThru)
	{
		SendDINMIDIMsg (ucStatus, ucData1, ucData2);
		// Only forward DIN IN -> USB OUT (never USB IN -> USB OUT to avoid loopback)
		if (m_bSeqMidiOut && ucSrc == 0u)
			SendUSBMIDIMsg (ucStatus, ucData1, ucData2);
	}
	if ((ucStatus & 0xF0) == 0xC0)
	{
		u8 ucCh = (ucStatus & 0x0F) + 1;
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			if (!m_Workers.m_bPartEnabled[p]) continue;
			u8 pCh = m_Workers.m_ucPartMIDICh[p];
			if (pCh == 0 || pCh == ucCh)
			{
				LoadPartPatch (p, m_UIState.Parts[p].nBank, ucData1 & 127);
			}
		}
		m_UIState.nMIDICount++;
		m_nMIDILedTicks = 6;
		return;
	}
	if ((ucStatus & 0xF0u) == 0xB0u && (ucData1 & 0x7Fu) < 120u)
	{
		u8 ucCh  = (u8) ((ucStatus & 0x0Fu) + 1u);
		u8 ucCC  = ucData1 & 0x7Fu;
		u8 ucVal = ucData2 & 0x7Fu;
		if (m_UIState.Modal == ModalMidiLearn)
		{
			boolean bAccept = FALSE;
			if (m_UIState.bLearnArmed)
			{
				if (m_UIState.LearnEdit.ucMidiCh != 0 && m_UIState.LearnEdit.ucMidiCh != ucCh)
					m_UIState.LearnEdit.ucMidiCh = ucCh;
				m_UIState.LearnEdit.ucCC = ucCC;
				bAccept = TRUE;
			}
			else if (ucCC == m_UIState.LearnEdit.ucCC &&
				 (m_UIState.LearnEdit.ucMidiCh == 0 || m_UIState.LearnEdit.ucMidiCh == ucCh))
			{
				bAccept = TRUE;
			}
			if (bAccept)
			{
				int nMapped = MidiLearnMapCC (m_UIState.LearnEdit, ucVal);
				m_UIState.nLearnLiveCCVal = (int) ucVal;
				m_UIState.nLearnLiveMapped = nMapped;
				if (!m_UIState.LearnEdit.ucDisabled)
					ApplyMidiLearnTarget (m_UIState.LearnEdit, nMapped);
				m_bLearnUIDirty = TRUE;
			}
			m_UIState.nMIDICount++;
			m_nMIDILedTicks = 6;
			return;
		}
		else if (ApplyMidiLearnCC (ucCh, ucCC, ucVal))
		{
			m_UIState.nMIDICount++;
			m_nMIDILedTicks = 6;
			return;
		}
	}
	CArpSequencer &seq = ActiveSeq ();
	if (seq.IsPlaying () || seq.IsRecording ())
	{
		seq.HandleNote (m_Workers.GetSynth (m_UIState.nActivePart & 3u), ucStatus, ucData1, ucData2);
		u8 ucType0 = ucStatus & 0xF0u;
		if (ucType0 == 0x80u || (ucType0 == 0x90u && ucData2 == 0u))
		{
			u8 rawNote = ucData1 & 0x7Fu;
			u8 plain = ucData1 & 0x80u;
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				u8 held = m_NoteHeld[p][rawNote];
				if (held != 0xFFu)
				{
					m_NoteHeld[p][rawNote] = 0xFFu;
					m_Workers.PushEvent (p, PartEvtMIDI, (u8) (0x80u | (ucStatus & 0x0Fu)), (u8) (held | plain), 0);
				}
			}
		}
	}
	else
	{
		BroadcastMIDI (ucStatus, ucData1, ucData2);
	}
	m_UIState.nMIDICount++;
	m_nMIDILedTicks = 6;

	u8 ucType = ucStatus & 0xF0;
	u8 ucCh = (ucStatus & 0x0F) + 1;
	CString s;
	if (ucType == 0x90 && ucData2 > 0)
	{
		s.Format ("%s: NoteOn Ch%u N%u V%u", pSource, ucCh, ucData1, ucData2);
	}
	else if (ucType == 0x80 || (ucType == 0x90 && ucData2 == 0))
	{
		s.Format ("%s: NoteOff Ch%u N%u", pSource, ucCh, ucData1);
	}
	else if (ucType == 0xB0)
	{
		s.Format ("%s: CC Ch%u #%u=%u", pSource, ucCh, ucData1, ucData2);
	}
	else
	{
		s.Format ("%s: 0x%02X %u %u", pSource, ucStatus, ucData1, ucData2);
	}
	strncpy (m_UIState.LastMIDI, (const char *) s, sizeof (m_UIState.LastMIDI) - 1);
	m_UIState.LastMIDI[sizeof (m_UIState.LastMIDI) - 1] = '\0';
}

void CKernel::HandleMIDIByte (u8 ucByte)
{
	if (ucByte >= 0xF8)
	{
		if (ucByte == 0xFEu) return; // skip Active Sensing spam
		RecordMidiMonEvent (ucByte, 0, 0, 1u, 0u);
		BroadcastClock (ucByte);
		return;
	}
	// System Common / SysEx (0xF0..0xF7) cancels running status (MIDI 1.0 spec)
	if (ucByte >= 0xF0)
	{
		RecordMidiMonEvent (ucByte, 0, 0, 1u, 0u);
		m_ucRunningStatus = 0;
		m_nMIDIBufIdx = 0;
		return;
	}
	if (ucByte & 0x80)
	{
		m_ucRunningStatus = ucByte;
		m_nMIDIBufIdx = 0;
		return;
	}
	if (m_ucRunningStatus == 0)
	{
		return;
	}
	u8 ucType = m_ucRunningStatus & 0xF0;
	unsigned nNeed = (ucType == 0xC0 || ucType == 0xD0) ? 1 : 2;
	m_ucMIDIBuf[m_nMIDIBufIdx++] = ucByte;
	if (m_nMIDIBufIdx >= nNeed)
	{
		u8 d2 = (nNeed == 2) ? m_ucMIDIBuf[1] : 0;
		HandleMIDIMessage (m_ucRunningStatus, m_ucMIDIBuf[0], d2, "DIN");
		m_nMIDIBufIdx = 0;
	}
}

void CKernel::PollDINMIDI (void)
{
	u8 Buf[128];
	for (;;)
	{
		int nRead = m_Serial.Read (Buf, sizeof (Buf));
		if (nRead == 0)
		{
			break;
		}
		if (nRead < 0)
		{
			// Serial overrun / framing error: reset partial parser and keep draining
			m_nMIDIBufIdx = 0;
			continue;
		}
		for (int i = 0; i < nRead; i++)
		{
			HandleMIDIByte (Buf[i]);
		}
	}
}

void CKernel::USBMIDIPacketStub (unsigned nCable, u8 *pPacket, unsigned nLength)
{
	(void) nCable;
	if (s_pThis == 0 || pPacket == 0 || nLength == 0 || pPacket[0] == 0xFEu)
	{
		return;
	}
	u8 b0 = pPacket[0];
	u8 b1 = (nLength >= 2) ? pPacket[1] : 0u;
	u8 b2 = (nLength >= 3) ? pPacket[2] : 0u;

	unsigned h = __atomic_load_n (&s_pThis->m_nUSBMIDIHead, __ATOMIC_RELAXED);
	unsigned t = __atomic_load_n (&s_pThis->m_nUSBMIDITail, __ATOMIC_ACQUIRE);
	unsigned next = (h + 1u) & (USB_MIDI_RXQ_SIZE - 1u);
	if (next == t)
	{
		s_nUSBMIDIRxDrop++;
		return; // ring full
	}
	unsigned used = (h - t) & (USB_MIDI_RXQ_SIZE - 1u);
	if (used > s_nUSBMIDIRxMax) s_nUSBMIDIRxMax = used;
	if (!IsReleaseCriticalMIDI (b0, b1, b2) && used >= (USB_MIDI_RXQ_SIZE - 64u))
	{
		s_nUSBMIDIRxDrop++;
		return; // reserve last 64 slots strictly for NoteOff / Sustain-up / Panic
	}

	s_pThis->m_USBMIDIRxQ[h].ucLen = (u8) nLength;
	s_pThis->m_USBMIDIRxQ[h].ucB0  = b0;
	s_pThis->m_USBMIDIRxQ[h].ucB1  = b1;
	s_pThis->m_USBMIDIRxQ[h].ucB2  = b2;
	__atomic_store_n (&s_pThis->m_nUSBMIDIHead, next, __ATOMIC_RELEASE);
}

void CKernel::DrainUSBMIDI (void)
{
	unsigned t = __atomic_load_n (&m_nUSBMIDITail, __ATOMIC_RELAXED);
	unsigned h = __atomic_load_n (&m_nUSBMIDIHead, __ATOMIC_ACQUIRE);
	while (t != h)
	{
		TUSBMIDIPkt pkt = m_USBMIDIRxQ[t];
		t = (t + 1u) & (USB_MIDI_RXQ_SIZE - 1u);
		__atomic_store_n (&m_nUSBMIDITail, t, __ATOMIC_RELEASE);

		u8 b0 = pkt.ucB0;
		if (b0 >= 0xF8u)
		{
			if (b0 != 0xFEu)
			{
				RecordMidiMonEvent (b0, 0, 0, 1u, 1u);
				BroadcastClock (b0);
			}
		}
		else if (b0 >= 0xF0u)
		{
			RecordMidiMonEvent (b0, pkt.ucB1, pkt.ucB2, pkt.ucLen, 1u);
		}
		else if (b0 >= 0x80u && pkt.ucLen >= 2u)
		{
			HandleMIDIMessage (b0, pkt.ucB1, pkt.ucB2, "USB");
		}
		else
		{
			s_nUSBMIDISysDrop++;
		}
	}
}

void CKernel::PollUSBMIDI (void)
{
	m_USBHCI.UpdatePlugAndPlay ();
	CUSBMIDIDevice *pDev = (CUSBMIDIDevice *) m_DeviceNameService.GetDevice ("umidi1", FALSE);
	if (pDev == 0 && m_pUSBMIDI != 0)
	{
		if (s_LastStuckSnap[0] == '\0')
		{
			SnapshotActiveNotes (s_LastStuckSnap, sizeof (s_LastStuckSnap), m_nMidiMonNowMs);
		}
		m_pUSBMIDI = 0;
		m_bUSBMIDIOutOK = FALSE;
		m_nUSBMIDITxLen = 0u;
		m_UIState.bUSBMIDIOK = FALSE;
		for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].AllNotesOff (m_Workers.GetSynth (p));
		BroadcastAllNotesOff ();
		m_bUIChanged = TRUE;
	}
	else if (pDev != 0 && pDev != m_pUSBMIDI)
	{
		m_pUSBMIDI = pDev;
		m_bUSBMIDIOutOK = TRUE;
		m_pUSBMIDI->SetAllSoundOffOnUSBError (FALSE);	// transient USB errors must never cut sounding notes
		m_pUSBMIDI->RegisterPacketHandler (USBMIDIPacketStub);
		m_UIState.bUSBMIDIOK = TRUE;
		m_bUIChanged = TRUE;
	}
	if (m_pMouseDevice == 0)
	{
		m_pMouseDevice = (CMouseDevice *) m_DeviceNameService.GetDevice ("mouse1", FALSE);
		if (m_pMouseDevice != 0)
		{
			m_pMouseDevice->Setup (m_Screen.GetFrameBuffer (), FALSE);
			m_pMouseDevice->SetCursor (400, 240);
			m_pMouseDevice->RegisterEventHandler (MouseEventStub);
			m_UIState.bMouseActive = TRUE;
			m_UIState.nMouseX = 400;
			m_UIState.nMouseY = 240;
			m_bUIChanged = TRUE;
		}
	}
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	if (bOK) bOK = m_Screen.Initialize ();
	if (bOK) bOK = m_Graphics.Initialize ();
	if (bOK) bOK = m_Logger.Initialize (&m_Screen);
	if (bOK) bOK = m_Interrupt.Initialize ();
	if (bOK) bOK = m_Timer.Initialize ();
	if (bOK)
	{
		PeripheralEntry ();
		write32 (ARM_PCM_CS_A, 0);
		PeripheralExit ();
		StopPCMClockGraceful ();
		CGPIOPin BclkPin (18, GPIOModeOutput); BclkPin.Write (LOW);
		CGPIOPin FsPin   (19, GPIOModeOutput); FsPin.Write (LOW);
		CGPIOPin DoutPin (21, GPIOModeOutput); DoutPin.Write (LOW);
	}

	if (bOK)
	{
		if (m_Serial.Initialize (31250))
		{
			m_Serial.SetOptions (0);
		}
	}

	if (bOK)
	{
		if (m_TouchScreen.Initialize ())
		{
			m_pTouchDevice = (CTouchScreenDevice *) m_DeviceNameService.GetDevice ("touch1", FALSE);
			if (m_pTouchDevice != 0)
			{
				m_pTouchDevice->Setup (m_Screen.GetFrameBuffer ());
				m_pTouchDevice->RegisterEventHandler (TouchEventStub);
				m_bTouchAvailable = TRUE;
			}
		}
	}

	if (bOK)
	{
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			m_Workers.m_pSynth[p] = new sy_synth;
			if (m_Workers.m_pSynth[p] == 0)
			{
				bOK = FALSE;
				break;
			}
		}
	}

	if (bOK)
	{
		// Allocate 26 RAM banks (A..Z x 128 x 256 = 832 KB)
		m_pBanks = new u8[26u * 128u * 256u];
		bOK = (m_pBanks != 0);
		if (bOK)
		{
			s_pAllBanks = m_pBanks;
			s_pBankUsed = m_BankUsed;
			for (unsigned b = 0; b < 26; b++)
			{
				for (unsigned i = 0; i < 128; i++)
				{
					u8 *pDst = m_pBanks + ((b * 128u + i) * 256u);
					if (b == 0)
					{
						memcpy (pDst, s_BankA[i], 256);
						m_BankUsed[b][i] = 1;
					}
					else if (b == 1)
					{
						memcpy (pDst, s_BankB[i], 256);
						m_BankUsed[b][i] = 1;
					}
					else
					{
						memcpy (pDst, INIT_PATCH, 256);
						m_BankUsed[b][i] = 0;
					}
				}
			}

			// Initialize internal microSD and auto-load saved banks & preferences if present
			m_bSDReady = m_EMMC.Initialize ();
			if (m_bSDReady)
			{
				LoadPrefsFromSD ();
				// Always start with DAC 2 as default preset (DAC 2 / DAC 6 toggle stays available in GLO)
				m_nTDMShift = 2u;
				m_UIState.nTDMShift = 2u;
				if (LoadBanksFromSD ())
				{
					SetStatusToast (I18nT (m_Lang, K_TOAST_SD_LOADED));
				}
				LoadPerfsFromSD ();
				LoadSeqLibFromSD ();
				LoadDrumLibFromSD ();
				LoadSongFromSD ();
			}
		}
	}

	if (bOK)
	{
		// Init Part 0 FIRST on Core 0 so the 5 init-once LUTs in synth.c are ready
		m_Workers.InitPart (0);
		// Capture Core 0's FPCR (rounding + FTZ) to mirror identically onto Cores 1..3
		u64 fpcr = 0;
		asm volatile ("mrs %0, fpcr" : "=r" (fpcr));
		__atomic_store_n (&m_Workers.m_nMasterFPCR, fpcr, __ATOMIC_RELEASE);
		ApplyPatchDefaults ();
		ApplyMicroTuning ();

		// Start Cores 1, 2, 3 (each initializes its own per-core TLS synth!)
		bOK = m_Workers.Initialize ();
	}

	if (bOK)
	{
		m_UIState.nTDMShift = m_nTDMShift;
		m_UIState.nOutGainPct = m_nOutGainPct;
		m_UIState.nBacklightPct = m_nBacklightPct;
		m_UIState.nAngleComp = m_nAngleComp;
		m_UIState.nKeyLedLevel = m_nKeyLedLevel;
		// Boot sync modal hidden for now (kept in code in case needed later)
		// m_UIState.Modal = ModalBootSync;
		ApplyBacklight (m_nBacklightPct);

		InitPanelGPIO ();
		m_bI2COK = m_I2C.Initialize ();
		m_UIState.bI2COK = m_bI2COK;
		m_UI.Draw (m_UIState);

		// Full electrical USB host power-cycle BEFORE initializing DWC2!
		// Fixes the stuck boot USB stick left dirty by the bootloader chain-boot.
		CBcmPropertyTags Tags;
		TPropertyTagPowerState PS;
		PS.nDeviceId = DEVICE_ID_USB_HCD;
		PS.nState = POWER_STATE_OFF | POWER_STATE_WAIT;
		Tags.GetTag (PROPTAG_SET_POWER_STATE, &PS, sizeof PS);
		m_Timer.MsDelay (300);
		PS.nDeviceId = DEVICE_ID_USB_HCD;
		PS.nState = POWER_STATE_ON | POWER_STATE_WAIT;
		Tags.GetTag (PROPTAG_SET_POWER_STATE, &PS, sizeof PS);
		m_Timer.MsDelay (50);

		m_USBHCI.Initialize (FALSE);

		// Construct & Start I2S 192 kHz TDM with Clock-Last Hardware-Armed startup
		m_pSound = new CInfeKtI2S (&m_Interrupt, &m_Workers, I2S_RATE, CHUNK_SIZE);
		bOK = (m_pSound != 0);
		if (bOK)
		{
			m_pSound->SetTDMShift (m_nTDMShift);
			m_pSound->SetOutGainPct (m_nOutGainPct);
			m_pSound->SetDrums (&m_Drums);
			m_pSound->ResetBlockPos ();
			bOK = m_pSound->Start ();
		}
	}

	return bOK;
}

void CKernel::TouchEventStub (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY)
{
	if (s_pThis != 0)
	{
		s_pThis->OnTouchEvent (Event, nID, nPosX, nPosY);
	}
}

void CKernel::OnTouchEvent (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY)
{
	if (Event == TouchScreenEventFingerUp)
	{
		if (m_nRollFingerID >= 0 && (int) nID == m_nRollFingerID)
		{
			m_nRollFingerID = -1;
			m_Song.SetRoll (FALSE);
			m_bUIChanged = TRUE;
		}
		if (m_nFillFingerID >= 0 && (int) nID == m_nFillFingerID)
		{
			m_nFillFingerID = -1;
			m_Song.SetFill (FALSE);
			m_bUIChanged = TRUE;
		}
		if (m_nNudgeFingerID >= 0 && (int) nID == m_nNudgeFingerID)
		{
			m_nNudgeFingerID = -1;
			m_UIState.nLiveNudgeDir = 0;
			m_bUIChanged = TRUE;
		}
	}

	if (m_bScreenBlanked)
	{
		// First touch wakes the screen without triggering underlying buttons!
		if (Event == TouchScreenEventFingerDown || Event == TouchScreenEventFingerMove)
		{
			WakeScreen ();
		}
		return;
	}
	WakeScreen ();

	int outByte = 0, outVal = 0;
	int nRes = 0;

	if (Event == TouchScreenEventFingerDown)
	{
		// Any touch switches an open modal to manual mode (stays open until closed explicitly)
		m_nAutoModalUs = 0;
		// Track long-press on SEQ step grid (short tap toggles on FingerUp, 450 ms opens ModalSeqStep)
		if (m_UIState.Page == PageSeq && m_UIState.nSeqSub == 1 && m_UIState.Modal == ModalNone && !m_UIState.bMidiLearnMode && !m_UIState.bHelpMode)
		{
			m_nSeqHoldStep = -1;
			for (unsigned i = 0; i < 16; i++)
			{
				unsigned x = 10 + (i % 8) * 98;
				unsigned y = 158 + (i / 8) * 102;
				if (nPosX >= x && nPosX <= x + 92 && nPosY >= y && nPosY <= y + 94)
				{
					m_nSeqHoldStep = (int) (m_UIState.nSeqBlock * 16u + i);
					m_nSeqHoldUs = 0;
					m_bSeqHoldOpened = FALSE;
					return;
				}
			}
		}
		// Track long-press on DRUM SEQ step grid (short tap toggles on FingerUp, 450 ms opens ModalDrumStep)
		if (m_UIState.Page == PageSeq && m_UIState.nSeqSub == 2 && m_UIState.Modal == ModalNone && !m_UIState.bMidiLearnMode && !m_UIState.bHelpMode)
		{
			if (nPosY >= 116 && nPosY < 116 + DR_NI * 22 && nPosX >= 64)
			{
				unsigned ins = (nPosY - 116u) / 22u;
				if (ins < DR_NI)
				{
					for (unsigned c = 0; c < 16; c++)
					{
						unsigned cx = 64 + c * 45 + (c / 4) * 3;
						if (nPosX >= cx && nPosX <= cx + 42)
						{
							unsigned gs = (m_UIState.nDrumBlock & 3u) * 16u + c;
							if (gs < m_Drums.GetLength ())
							{
								m_nDrumHoldIns = (int) ins;
								m_nDrumHoldStep = (int) gs;
								m_nDrumHoldUs = 0;
								m_bDrumHoldOpened = FALSE;
								m_UIState.nDrumSelIns = ins;
								m_UIState.nDrumSelStep = gs;
								return;
							}
						}
					}
				}
			}
		}
		nRes = m_UI.HandleTouchDown (m_UIState, nPosX, nPosY, outByte, outVal);
		if (m_UIState.Modal == ModalSeqTiming)
		{
			unsigned b = m_UIState.nBPM;
			if (b >= 40 && b <= 240)
			{
				for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (b);
				m_Drums.SetBPM (b);
			}
		}
	}
	else if (Event == TouchScreenEventFingerMove)
	{
		nRes = m_UI.HandleTouchMove (m_UIState, nPosX, nPosY, outByte, outVal);
		if (m_UIState.Modal == ModalSeqTiming)
		{
			unsigned b = m_UIState.nBPM;
			if (b >= 40 && b <= 240)
			{
				for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (b);
				m_Drums.SetBPM (b);
			}
		}
	}
	else if (Event == TouchScreenEventFingerUp)
	{
		if (m_nSeqHoldStep >= 0)
		{
			if (!m_bSeqHoldOpened)
			{
				unsigned target = (unsigned) m_nSeqHoldStep;
				if (m_UIState.nSeqSelStep != target)
				{
					m_UIState.nSeqSelStep = target;
				}
				else
				{
					TSQStep &st = ActiveSeq ().GetStep (target);
					st.ucActive = !st.ucActive;
				}
				m_bUIChanged = TRUE;
			}
			m_nSeqHoldStep = -1;
			m_nSeqHoldUs = 0;
			m_bSeqHoldOpened = FALSE;
			return;
		}
		if (m_nDrumHoldStep >= 0 && m_nDrumHoldIns >= 0)
		{
			if (!m_bDrumHoldOpened)
			{
				m_Drums.ToggleStep ((unsigned) m_nDrumHoldIns, (unsigned) m_nDrumHoldStep);
				m_bUIChanged = TRUE;
			}
			m_nDrumHoldIns = -1;
			m_nDrumHoldStep = -1;
			m_nDrumHoldUs = 0;
			m_bDrumHoldOpened = FALSE;
			return;
		}
		boolean bSavePrefs = (m_UIState.bDragOutGain || m_UIState.bDragBacklight);
		if (m_nRollFingerID >= 0 && (int) nID == m_nRollFingerID)
		{
			m_nRollFingerID = -1;
			m_Song.SetRoll (FALSE);
			m_bUIChanged = TRUE;
		}
		if (m_nFillFingerID >= 0 && (int) nID == m_nFillFingerID)
		{
			m_nFillFingerID = -1;
			m_Song.SetFill (FALSE);
			m_bUIChanged = TRUE;
		}
		if (m_nNudgeFingerID >= 0 && (int) nID == m_nNudgeFingerID)
		{
			m_nNudgeFingerID = -1;
			m_UIState.nLiveNudgeDir = 0;
			m_bUIChanged = TRUE;
		}
		m_UI.HandleTouchUp (m_UIState);
		if (bSavePrefs) SavePrefsToSD ();
	}

	if (nRes == UIActRedraw)
	{
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActParam)
	{
		BroadcastParam (outByte, outVal);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActReboot)
	{
		m_bRequestReboot = TRUE;
	}
	else if (nRes == UIActUnison)
	{
		m_UIState.nUnisonMode = (m_UIState.nUnisonMode + 1) % 3;
		m_UIState.Patch[97] = (u8) m_UIState.nUnisonMode;
		BroadcastParam (97, (int) m_UIState.nUnisonMode);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqPlay)
	{
		CArpSequencer &Seq = ActiveSeq ();
		Seq.SetPlaying (!Seq.IsPlaying (), m_Workers.GetSynth (m_UIState.nActivePart & 3u));
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqRec)
	{
		CArpSequencer &Seq = ActiveSeq ();
		Seq.SetRecording (!Seq.IsRecording ());
		if (Seq.IsRecording () && !Seq.IsPlaying ())
		{
			Seq.SetPlaying (TRUE, m_Workers.GetSynth (m_UIState.nActivePart & 3u));
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqClear)
	{
		ActiveSeq ().ClearPattern ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPatchPrev)
	{
		LoadBankPatch (m_UIState.nBank, (m_UIState.nPatchIdx + 127) & 127);
	}
	else if (nRes == UIActPatchNext)
	{
		LoadBankPatch (m_UIState.nBank, (m_UIState.nPatchIdx + 1) & 127);
	}
	else if (nRes == UIActBankToggle)
	{
		LoadBankPatch ((m_UIState.nBank + 1) % 26, m_UIState.nPatchIdx);
	}
	else if (nRes == UIActPatchSelect)
	{
		LoadBankPatch ((unsigned) outByte, (unsigned) outVal);
	}
	else if (nRes == UIActPatchInit)
	{
		unsigned p = m_UIState.nActivePart & 3;
		memcpy (m_UIState.Patch, INIT_PATCH, 256);
		m_UIState.nUnisonMode = 0;
		m_Workers.PushPatch (p, INIT_PATCH);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfPickOpen)
	{
		SelectActivePart ((unsigned) outByte & 3u);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfPickPatchApply)
	{
		unsigned p = (unsigned) outByte & 3u;
		unsigned bk = (unsigned) ((outVal >> 8) & 0xFFu) % 26u;
		unsigned idx = (unsigned) (outVal & 0x7Fu);
		// Keep ModalPatchPicker open so user can audition patches on single tap!
		SelectActivePart (p);
		LoadPartPatch (p, bk, idx);
		if (m_UIState.Page == PagePerfMgr && m_pPerfs != 0)
		{
			unsigned slot = m_UIState.nPerfSlot;
			if (slot < PERF_BANK_COUNT && m_pPerfs[slot].ucUsed)
			{
				m_pPerfs[slot].Parts[p].nBank = bk;
				m_pPerfs[slot].Parts[p].nPatchIdx = idx;
				memcpy (m_pPerfs[slot].Patch[p], GetBankPtr (bk, idx), 256);
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfToggle)
	{
		unsigned p = (unsigned) outByte & 3;
		SelectActivePart (p);
		boolean bNew = !m_Workers.m_bPartEnabled[p];
		m_Workers.m_bPartEnabled[p] = bNew;
		m_UIState.Parts[p].bEnabled = bNew;
		if (!bNew) m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfSelect)
	{
		SelectActivePart ((unsigned) outByte);
	}
	else if (nRes == UIActPerfPatchPrev)
	{
		unsigned p = (unsigned) outByte & 3;
		LoadPartPatch (p, m_UIState.Parts[p].nBank, (m_UIState.Parts[p].nPatchIdx + 127) & 127);
	}
	else if (nRes == UIActPerfPatchNext)
	{
		unsigned p = (unsigned) outByte & 3;
		LoadPartPatch (p, m_UIState.Parts[p].nBank, (m_UIState.Parts[p].nPatchIdx + 1) & 127);
	}
	else if (nRes == UIActPerfBankToggle)
	{
		unsigned p = (unsigned) outByte & 3;
		LoadPartPatch (p, (m_UIState.Parts[p].nBank + 1) % 26, m_UIState.Parts[p].nPatchIdx);
	}
	else if (nRes == UIActPerfVolDec)
	{
		unsigned p = (unsigned) outByte & 3;
		int v = (int) m_UIState.Parts[p].ucVol - 8;
		if (v < 0) v = 0;
		m_UIState.Parts[p].ucVol = (u8) v;
		m_Workers.m_ucPartVol[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfVolInc)
	{
		unsigned p = (unsigned) outByte & 3;
		int v = (int) m_UIState.Parts[p].ucVol + 8;
		if (v > 127) v = 127;
		m_UIState.Parts[p].ucVol = (u8) v;
		m_Workers.m_ucPartVol[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfVolSet)
	{
		unsigned p = (unsigned) outByte & 3;
		if (m_UIState.nActivePart != p) SelectActivePart (p);
		int v = outVal;
		if (v < 0) v = 0;
		if (v > 127) v = 127;
		m_UIState.Parts[p].ucVol = (u8) v;
		m_Workers.m_ucPartVol[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfStateNext)
	{
		unsigned p = (unsigned) outByte & 3;
		int st = m_UIState.Parts[p].bSolo ? 2 : (m_UIState.Parts[p].bEnabled ? 1 : 0);
		st = (st + 1) % 3;
		m_UIState.Parts[p].bEnabled = (st != 0);
		m_UIState.Parts[p].bSolo    = (st == 2);
		m_Workers.m_bPartEnabled[p] = (st != 0);
		m_Workers.m_bPartSolo[p]    = (st == 2);
		if (st == 0) m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfPanSet)
	{
		unsigned p = (unsigned) outByte & 3;
		int v = outVal;
		if (v < 0) v = 0;
		if (v > 127) v = 127;
		m_UIState.Parts[p].ucPan = (u8) v;
		m_Workers.m_ucPartPan[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfTrSet)
	{
		unsigned p = (unsigned) outByte & 3;
		int t = outVal;
		if (t < -24) t = -24;
		if (t > 24) t = 24;
		m_UIState.Parts[p].cTranspose = (s8) t;
		m_Workers.m_cPartTranspose[p] = (s8) t;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfOutNext)
	{
		unsigned p = (unsigned) outByte & 3;
		u8 o = (u8) ((m_UIState.Parts[p].ucOutput + 1) & 3);
		m_UIState.Parts[p].ucOutput = o;
		m_Workers.m_ucPartOut[p] = o;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfOutSet)
	{
		unsigned p = (unsigned) outByte & 3;
		u8 o = (u8) (outVal & 3);
		m_UIState.Parts[p].ucOutput = o;
		m_Workers.m_ucPartOut[p] = o;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfSolo)
	{
		unsigned p = (unsigned) outByte & 3;
		boolean bS = !m_Workers.m_bPartSolo[p];
		m_Workers.m_bPartSolo[p] = bS;
		m_UIState.Parts[p].bSolo = bS;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfChNext)
	{
		unsigned p = (unsigned) outByte & 3;
		u8 ch = (u8) ((m_UIState.Parts[p].ucMIDICh + 1) % 17); // 0=OMNI, 1..16
		m_UIState.Parts[p].ucMIDICh = ch;
		m_Workers.m_ucPartMIDICh[p] = ch;
		m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfChSet)
	{
		unsigned p = (unsigned) outByte & 3;
		u8 ch = (u8) (outVal % 17); // 0=OMNI, 1..16
		m_UIState.Parts[p].ucMIDICh = ch;
		m_Workers.m_ucPartMIDICh[p] = ch;
		m_Workers.PushEvent (p, PartEvtAllNotesOff, 0, 0, 0);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfLoDec)
	{
		unsigned p = (unsigned) outByte & 3;
		int n = (int) m_UIState.Parts[p].ucKeyLo - 1;
		if (n < 0) n = 0;
		m_UIState.Parts[p].ucKeyLo = (u8) n;
		m_Workers.m_ucPartKeyLo[p] = (u8) n;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfLoInc)
	{
		unsigned p = (unsigned) outByte & 3;
		int n = (int) m_UIState.Parts[p].ucKeyLo + 1;
		if (n > (int) m_UIState.Parts[p].ucKeyHi) n = (int) m_UIState.Parts[p].ucKeyHi;
		m_UIState.Parts[p].ucKeyLo = (u8) n;
		m_Workers.m_ucPartKeyLo[p] = (u8) n;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfHiDec)
	{
		unsigned p = (unsigned) outByte & 3;
		int n = (int) m_UIState.Parts[p].ucKeyHi - 1;
		if (n < (int) m_UIState.Parts[p].ucKeyLo) n = (int) m_UIState.Parts[p].ucKeyLo;
		m_UIState.Parts[p].ucKeyHi = (u8) n;
		m_Workers.m_ucPartKeyHi[p] = (u8) n;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfHiInc)
	{
		unsigned p = (unsigned) outByte & 3;
		int n = (int) m_UIState.Parts[p].ucKeyHi + 1;
		if (n > 127) n = 127;
		m_UIState.Parts[p].ucKeyHi = (u8) n;
		m_Workers.m_ucPartKeyHi[p] = (u8) n;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfTrDec)
	{
		unsigned p = (unsigned) outByte & 3;
		int t = (int) m_UIState.Parts[p].cTranspose - 1;
		if (t < -24) t = -24;
		m_UIState.Parts[p].cTranspose = (s8) t;
		m_Workers.m_cPartTranspose[p] = (s8) t;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfTrInc)
	{
		unsigned p = (unsigned) outByte & 3;
		int t = (int) m_UIState.Parts[p].cTranspose + 1;
		if (t > 24) t = 24;
		m_UIState.Parts[p].cTranspose = (s8) t;
		m_Workers.m_cPartTranspose[p] = (s8) t;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfPanDec)
	{
		unsigned p = (unsigned) outByte & 3;
		int v = (int) m_UIState.Parts[p].ucPan - 8;
		if (v < 0) v = 0;
		m_UIState.Parts[p].ucPan = (u8) v;
		m_Workers.m_ucPartPan[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfPanInc)
	{
		unsigned p = (unsigned) outByte & 3;
		SelectActivePart (p);
		int v = (int) m_UIState.Parts[p].ucPan + 8;
		if (v > 127) v = 127;
		m_UIState.Parts[p].ucPan = (u8) v;
		m_Workers.m_ucPartPan[p] = (u8) v;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLangNext)
	{
		m_Lang = (TUILang) (((unsigned) m_Lang + 1u) % (unsigned) LangCount);
		m_UIState.Lang = m_Lang;
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActTDMShiftNext)
	{
		m_nTDMShift = (m_nTDMShift == 2u) ? 6u : 2u;
		m_UIState.nTDMShift = m_nTDMShift;
		if (m_pSound)
		{
			BroadcastAllNotesOff ();
			m_pSound->SetTDMShift (m_nTDMShift);
			m_pSound->HardwareResync ();
		}
		SavePrefsToSD ();
		CString msg; msg.Format ("DAC SYNC: %u", m_nTDMShift);
		ShowToast ((const char *) msg, FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActOutCopy4xToggle)
	{
		m_bOutCopy4x = !m_bOutCopy4x;
		m_UIState.bOutCopy4x = m_bOutCopy4x;
		if (m_pSound) m_pSound->SetOutCopy4x (m_bOutCopy4x);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActOutGainSet)
	{
		unsigned pct = (unsigned) outVal;
		if (pct > 100u) pct = 100u;
		m_nOutGainPct = pct;
		m_UIState.nOutGainPct = pct;
		if (m_pSound) m_pSound->SetOutGainPct (pct);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActBacklightSet)
	{
		unsigned pct = (unsigned) outVal;
		if (pct < 10u) pct = 10u;
		if (pct > 100u) pct = 100u;
		m_nBacklightPct = pct;
		m_UIState.nBacklightPct = pct;
		ApplyBacklight (pct);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActAngleCompNext)
	{
		m_nAngleComp = (m_nAngleComp + 1u) % 7u;
		m_UIState.nAngleComp = m_nAngleComp;
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDACSync)
	{
		ResyncDAC ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActModalTimeoutNext)
	{
		static const unsigned s_MtOpts[5] = { 10u, 15u, 20u, 25u, 30u };
		unsigned cur = 2;
		for (unsigned i = 0; i < 5; i++) if (s_MtOpts[i] == m_nModalTimeoutDs) { cur = i; break; }
		m_nModalTimeoutDs = s_MtOpts[(cur + 1u) % 5u];
		m_UIState.nModalTimeoutDs = m_nModalTimeoutDs;
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMasterTuneNext)
	{
		m_nMasterTuneIdx = (m_nMasterTuneIdx + 1u) % 5u;
		m_UIState.nMasterTuneIdx = m_nMasterTuneIdx;
		ApplyMicroTuning ();
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMicroScaleSet)
	{
		unsigned sc = (unsigned) outVal;
		if (sc == 12u && !m_bHasCustomSCL)
		{
			LoadSCLFromUSB ();
		}
		else if (sc <= 12u)
		{
			m_nMicroScale = sc;
			m_UIState.nMicroScale = sc;
			ApplyMicroTuning ();
			if (sc < 12u) SavePrefsToSD ();
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMicroRootNext)
	{
		m_nMicroRoot = (m_nMicroRoot + 1u) % 12u;
		m_UIState.nMicroRoot = m_nMicroRoot;
		ApplyMicroTuning ();
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMicroLoadSCL)
	{
		LoadSCLFromUSB ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonFilterToggle)
	{
		if (outVal >= 0 && outVal < 7)
			m_UIState.nMidiMonFilterMask ^= (1u << (unsigned) outVal);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonChNext)
	{
		m_UIState.nMidiMonChFilter = (m_UIState.nMidiMonChFilter + 1u) % 17u; // 0=ALL, 1..16
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonSrcNext)
	{
		m_UIState.nMidiMonSrcFilter = (m_UIState.nMidiMonSrcFilter + 1u) % 5u; // ALL/DIN/USB/SEQ/ALL+SEQ
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonPauseToggle)
	{
		m_UIState.bMidiMonPaused = !m_UIState.bMidiMonPaused;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonClear)
	{
		ClearMidiMonitor ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonLogToggle)
	{
		if (!m_UIState.bMidiMonLogging)
		{
			m_UIState.nMidiMonLogBytes = 0;
			m_UIState.nMidiMonLogEvents = 0;
			s_nUSBMIDIRxMax = 0;
			s_nUSBMIDIRxDrop = 0;
			s_nUSBMIDISysDrop = 0;
			s_nEvtQMax = 0;
			s_nEvtQDrop = 0;
			s_nSyEvqPause = 0;
			s_nMaxChunkUs = 0;
			g_USBMIDIDiag.nUrbOK = 0;
			g_USBMIDIDiag.nUrbEmpty = 0;
			g_USBMIDIDiag.nUrbErr = 0;
			g_USBMIDIDiag.nPktTotal = 0;
			g_USBMIDIDiag.nPktRejected = 0;
			s_LastStuckSnap[0] = '\0';
			m_UIState.bMidiMonLogging = TRUE;
			ShowToast ("MIDI LOG: REC -> USB", FALSE);
		}
		else
		{
			if (s_LastStuckSnap[0] == '\0')
			{
				SnapshotActiveNotes (s_LastStuckSnap, sizeof (s_LastStuckSnap), m_nMidiMonNowMs);
			}
			if (SaveMidiLogToUSB ())
			{
				m_UIState.bMidiMonLogging = FALSE;
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonHexToggle)
	{
		m_UIState.bMidiMonShowHex = !m_UIState.bMidiMonShowHex;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiMonPanic)
	{
		m_nRollFingerID = -1;
		m_nFillFingerID = -1;
		m_Song.Stop (m_Seq, m_Drums);
		m_Drums.SetPlaying (FALSE);
		m_UIState.bSeqLibPreview = FALSE;
		m_UIState.nSeqLibPreviewIdx = -1;
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			m_Seq[p].SetPlaying (FALSE, m_Workers.GetSynth (p));
			m_Seq[p].AllNotesOff (m_Workers.GetSynth (p));
		}
		BroadcastAllNotesOff ();
		memset (s_NoteOnMs, 0, sizeof (s_NoteOnMs));
		UpdateMidiMonStuck ();
		ShowToast ("PANIC: ALL NOTES OFF", FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActVelCurveSet)
	{
		if (outVal >= 0 && outVal < 10)
		{
			ApplyVelCurve ((unsigned) outVal);
			SavePrefsToSD ();
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActVelCustomSave)
	{
		unsigned slot = m_UIState.nVelCustomSel & 3u;
		memcpy (m_UIState.VelCustomLUT[slot], m_UIState.VelActiveLUT, 128);
		m_UIState.nVelCurveIdx = 6u + slot;
		boolean ok = SaveVelCurvesToSD ();
		SavePrefsToSD ();
		ShowToast (ok ? "VEL CURVE SAVED (SD)" : "SD SAVE ERROR", !ok);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActVelCustomReset)
	{
		for (unsigned v = 0; v < 128; v++) m_UIState.VelActiveLUT[v] = (u8) v;
		m_UIState.nVelCurveIdx = 6u + (m_UIState.nVelCustomSel & 3u);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActVelCustomSmooth)
	{
		// Two-pass 5-tap moving average smoothing on drawn velocity LUT
		u8 tmp[128];
		for (int pass = 0; pass < 2; pass++)
		{
			tmp[0] = 0;
			tmp[127] = m_UIState.VelActiveLUT[127];
			for (int i = 1; i < 127; i++)
			{
				int a = (i >= 2) ? m_UIState.VelActiveLUT[i - 2] : m_UIState.VelActiveLUT[1];
				int b = m_UIState.VelActiveLUT[i - 1];
				int c = m_UIState.VelActiveLUT[i];
				int d = m_UIState.VelActiveLUT[i + 1];
				int e = (i <= 125) ? m_UIState.VelActiveLUT[i + 2] : m_UIState.VelActiveLUT[126];
				int avg = (a + b * 2 + c * 3 + d * 2 + e + 4) / 9;
				if (avg < 1) avg = 1;
				if (avg > 127) avg = 127;
				tmp[i] = (u8) avg;
			}
			memcpy (m_UIState.VelActiveLUT, tmp, 128);
		}
		m_UIState.nVelCurveIdx = 6u + (m_UIState.nVelCustomSel & 3u);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibPreview)
	{
		unsigned sel = (unsigned) outByte;
		if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
		{
			if (sel < SONG_LIB_COUNT && m_pSongLib[sel].ucUsed)
			{
				if (m_UIState.bSeqLibPreview && m_UIState.nSeqLibPreviewMode == 2 &&
				    m_UIState.nSeqLibPreviewIdx == (int) sel)
				{
					m_Song.Stop (m_Seq, m_Drums);
					m_Song.GetSong () = m_SongPreviewBackup;
					m_UIState.bSeqLibPreview = FALSE;
					m_UIState.nSeqLibPreviewIdx = -1;
				}
				else
				{
					StopSeqLibPreview (TRUE);
					m_SongPreviewBackup = m_Song.GetSong ();
					m_Song.GetSong () = m_pSongLib[sel];
					m_Song.Start (m_Seq, m_Drums, m_pSeqLib, m_pDrumLib, 0);
					m_UIState.bSeqLibPreview = TRUE;
					m_UIState.nSeqLibPreviewMode = 2;
					m_UIState.nSeqLibPreviewIdx = (int) sel;
				}
			}
			m_bUIChanged = TRUE;
		}
		else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
		{
			if (sel < DR_LIB_TOTAL_COUNT && m_pDrumLib[sel].ucUsed)
			{
				if (m_UIState.bSeqLibPreview && m_UIState.nSeqLibPreviewMode == 1 &&
				    m_UIState.nSeqLibPreviewIdx == (int) sel)
				{
					StopSeqLibPreview (TRUE);
				}
				else
				{
					StopSeqLibPreview (TRUE);
					m_Drums.ExportPattern (m_DrumPreviewBackup);
					m_Drums.SetPlaying (FALSE);
					m_Drums.ImportPattern (m_pDrumLib[sel]);
					m_UIState.bSeqLibPreview = TRUE;
					m_UIState.nSeqLibPreviewMode = 1;
					m_UIState.nSeqLibPreviewIdx = (int) sel;
					m_Drums.SetPlaying (TRUE);
				}
			}
		}
		else if (m_pSeqLib)
		{
			if (sel < SEQ_LIB_TOTAL_COUNT && m_pSeqLib[sel].ucUsed)
			{
				if (m_UIState.bSeqLibPreview && m_UIState.nSeqLibPreviewMode == 0 &&
				    m_UIState.nSeqLibPreviewIdx == (int) sel)
				{
					StopSeqLibPreview (TRUE);
				}
				else
				{
					StopSeqLibPreview (TRUE);
					ActiveSeq ().ExportPattern (m_SeqPreviewBackup);
					ActiveSeq ().SetPlaying (FALSE, 0);
					ActiveSeq ().ImportPattern (m_pSeqLib[sel]);
					m_UIState.bSeqLibPreview = TRUE;
					m_UIState.nSeqLibPreviewMode = 0;
					m_UIState.nSeqLibPreviewIdx = (int) sel;
					ActiveSeq ().SetPlaying (TRUE, 0);
				}
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibLoad)
	{
		unsigned sel = (unsigned) outByte;
		if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
		{
			if (sel < SONG_LIB_COUNT && m_pSongLib[sel].ucUsed)
			{
				m_Song.Stop (m_Seq, m_Drums);
				m_Song.GetSong () = m_pSongLib[sel];
				m_UIState.bSeqLibPreview = FALSE;
				m_UIState.nSeqLibPreviewIdx = -1;
				m_UIState.nSongSelRow = 0;
				m_UIState.nSongTopRow = 0;
				TSong &sg = m_Song.GetSong ();
				sg.ucRollSpeed &= 7u;
				ApplySongPatches (sg);
				if (sg.ucRowCount > 0 && sg.Rows[0].ucBPM >= 40 && sg.Rows[0].ucBPM <= 240)
				{
					m_UIState.nBPM = sg.Rows[0].ucBPM;
					for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (sg.Rows[0].ucBPM);
					m_Drums.SetBPM (sg.Rows[0].ucBPM);
				}
				ShowToast (I18nT (m_Lang, K_SONG_LOADED), FALSE);
			}
			m_bUIChanged = TRUE;
		}
		else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
		{
			if (sel < DR_LIB_TOTAL_COUNT && m_pDrumLib[sel].ucUsed)
			{
				StopSeqLibPreview (FALSE);
				m_Drums.ImportPattern (m_pDrumLib[sel]);
				strncpy (m_UIState.DrumCurName, m_pDrumLib[sel].Name, 19);
				m_UIState.DrumCurName[19] = '\0';
				unsigned bpm = m_Drums.GetBPM ();
				if (bpm >= 40 && bpm <= 240)
				{
					m_UIState.nBPM = bpm;
					for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (bpm);
				}
				ShowToast (I18nT (m_Lang, K_DR_LIB_LOADED), FALSE);
			}
		}
		else if (m_pSeqLib)
		{
			if (sel < SEQ_LIB_TOTAL_COUNT && m_pSeqLib[sel].ucUsed)
			{
				StopSeqLibPreview (FALSE);
				ActiveSeq ().ImportPattern (m_pSeqLib[sel]);
				strncpy (m_UIState.SeqCurName[m_UIState.nActivePart & 3u], m_pSeqLib[sel].Name, 19);
				m_UIState.SeqCurName[m_UIState.nActivePart & 3u][19] = '\0';
				unsigned bpm = ActiveSeq ().GetBPM ();
				if (bpm >= 40 && bpm <= 240)
				{
					m_UIState.nBPM = bpm;
					for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (bpm);
					m_Drums.SetBPM (bpm);
				}
				ShowToast (I18nT (m_Lang, K_SEQ_LIB_LOADED), FALSE);
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibSave)
	{
		unsigned dst = (unsigned) outByte;
		if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
		{
			if (dst < SONG_LIB_PRESET_COUNT || dst >= SONG_LIB_TOTAL_COUNT)
			{
				dst = SONG_LIB_TOTAL_COUNT;
				for (unsigned i = SONG_LIB_PRESET_COUNT; i < SONG_LIB_TOTAL_COUNT; i++)
				{
					if (!m_pSongLib[i].ucUsed) { dst = i; break; }
				}
				if (dst >= SONG_LIB_TOTAL_COUNT)
				{
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
					m_bUIChanged = TRUE;
					return;
				}
			}
			TSong &sg = m_Song.GetSong ();
			sg.ucUsed = 1;
			sg.ucHasPatches = 1;
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				sg.ucPartEnabled[p] = m_UIState.Parts[p].bEnabled ? 1 : 0;
				sg.ucPartBank[p]    = (u8) (m_UIState.Parts[p].nBank % 26u);
				sg.ucPartSlot[p]    = (u8) (m_UIState.Parts[p].nPatchIdx & 127u);
				sg.ucPartVol[p]     = m_UIState.Parts[p].ucVol;
			}
			m_pSongLib[dst] = sg;
			m_UIState.nSeqLibSel = dst;
			m_UIState.nSeqLibPage = dst / 8u;
			SaveSongToSD ();
			ShowToast (I18nT (m_Lang, K_SONG_SAVED), FALSE);
			m_bUIChanged = TRUE;
		}
		else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
		{
			if (dst < DR_LIB_PRESET_COUNT || dst >= DR_LIB_TOTAL_COUNT)
			{
				dst = DR_LIB_TOTAL_COUNT;
				for (unsigned i = DR_LIB_PRESET_COUNT; i < DR_LIB_TOTAL_COUNT; i++)
				{
					if (!m_pDrumLib[i].ucUsed) { dst = i; break; }
				}
				if (dst >= DR_LIB_TOTAL_COUNT)
				{
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
					m_bUIChanged = TRUE;
					return;
				}
			}
			TDrumPattern &e = m_pDrumLib[dst];
			char oldName[20];
			strncpy (oldName, e.ucUsed ? e.Name : m_UIState.DrumCurName, 19);
			oldName[19] = '\0';
			if (oldName[0] == '\0') strcpy (oldName, "USER DRUM");
			m_Drums.ExportPattern (e);
			strncpy (e.Name, oldName, 19);
			e.Name[19] = '\0';
			m_UIState.nSeqLibSel = dst;
			m_UIState.nSeqLibPage = dst / 8u;
			SaveDrumLibToSD ();
			ShowToast (I18nT (m_Lang, K_DR_LIB_SAVED), FALSE);
		}
		else if (m_pSeqLib)
		{
			if (dst < SEQ_LIB_PRESET_COUNT || dst >= SEQ_LIB_TOTAL_COUNT)
			{
				dst = SEQ_LIB_TOTAL_COUNT;
				for (unsigned i = SEQ_LIB_PRESET_COUNT; i < SEQ_LIB_TOTAL_COUNT; i++)
				{
					if (!m_pSeqLib[i].ucUsed) { dst = i; break; }
				}
				if (dst >= SEQ_LIB_TOTAL_COUNT)
				{
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
					m_bUIChanged = TRUE;
					return;
				}
			}
			TSeqLibEntry &e = m_pSeqLib[dst];
			char oldName[20];
			strncpy (oldName, e.ucUsed ? e.Name : m_UIState.SeqCurName[m_UIState.nActivePart & 3u], 19);
			oldName[19] = '\0';
			if (oldName[0] == '\0') strcpy (oldName, "USER SEQ");
			ActiveSeq ().ExportPattern (e);
			strncpy (e.Name, oldName, 19);
			e.Name[19] = '\0';
			m_UIState.nSeqLibSel = dst;
			m_UIState.nSeqLibPage = dst / 8u;
			SaveSeqLibToSD ();
			ShowToast (I18nT (m_Lang, K_SEQ_LIB_SAVED), FALSE);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibDupl)
	{
		unsigned src = (unsigned) outByte;
		if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
		{
			if (src < SONG_LIB_TOTAL_COUNT && m_pSongLib[src].ucUsed)
			{
				unsigned dst = SONG_LIB_TOTAL_COUNT;
				for (unsigned i = SONG_LIB_PRESET_COUNT; i < SONG_LIB_TOTAL_COUNT; i++) { if (!m_pSongLib[i].ucUsed) { dst = i; break; } }
				if (dst < SONG_LIB_TOTAL_COUNT)
				{
					m_pSongLib[dst] = m_pSongLib[src];
					m_pSongLib[dst].ucUsed = 1;
					m_UIState.nSeqLibSel = dst;
					m_UIState.nSeqLibPage = dst / 8u;
					SaveSongToSD ();
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_DUPED), FALSE);
				}
				else ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
			}
			m_bUIChanged = TRUE;
		}
		else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
		{
			if (src < DR_LIB_TOTAL_COUNT && m_pDrumLib[src].ucUsed)
			{
				unsigned dst = DR_LIB_TOTAL_COUNT;
				for (unsigned i = DR_LIB_PRESET_COUNT; i < DR_LIB_TOTAL_COUNT; i++)
				{
					if (!m_pDrumLib[i].ucUsed) { dst = i; break; }
				}
				if (dst >= DR_LIB_TOTAL_COUNT)
				{
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
				}
				else
				{
					m_pDrumLib[dst] = m_pDrumLib[src];
					m_pDrumLib[dst].ucUsed = 1;
					m_UIState.nSeqLibSel = dst;
					m_UIState.nSeqLibPage = dst / 8u;
					SaveDrumLibToSD ();
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_DUPED), FALSE);
				}
			}
		}
		else if (m_pSeqLib)
		{
			if (src < SEQ_LIB_TOTAL_COUNT && m_pSeqLib[src].ucUsed)
			{
				unsigned dst = SEQ_LIB_TOTAL_COUNT;
				for (unsigned i = SEQ_LIB_PRESET_COUNT; i < SEQ_LIB_TOTAL_COUNT; i++)
				{
					if (!m_pSeqLib[i].ucUsed) { dst = i; break; }
				}
				if (dst >= SEQ_LIB_TOTAL_COUNT)
				{
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_FULL), TRUE);
				}
				else
				{
					m_pSeqLib[dst] = m_pSeqLib[src];
					m_pSeqLib[dst].ucUsed = 1;
					m_UIState.nSeqLibSel = dst;
					m_UIState.nSeqLibPage = dst / 8u;
					SaveSeqLibToSD ();
					ShowToast (I18nT (m_Lang, K_SEQ_LIB_DUPED), FALSE);
				}
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibRename)
	{
		unsigned sel = (unsigned) outByte;
		unsigned presetCnt = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_PRESET_COUNT
				   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_PRESET_COUNT : SEQ_LIB_PRESET_COUNT;
		unsigned totalCnt  = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_TOTAL_COUNT
				   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_TOTAL_COUNT : SEQ_LIB_TOTAL_COUNT;
		if (sel < presetCnt)
		{
			ShowToast (I18nT (m_Lang, K_SEQ_LIB_RO), TRUE);
		}
		else if (sel < totalCnt)
		{
			m_UIState.nSeqLibSel = sel;
			m_UIState.RenameTarget = RenameSeqLib;
			const char *pDef = (m_UIState.nSeqLibMode == 2 && m_pSongLib)
				? (m_pSongLib[sel].ucUsed ? m_pSongLib[sel].Name : "USER SONG")
				: ((m_UIState.nSeqLibMode == 1 && m_pDrumLib)
					? (m_pDrumLib[sel].ucUsed ? m_pDrumLib[sel].Name : "USER DRUM")
					: ((m_pSeqLib && m_pSeqLib[sel].ucUsed) ? m_pSeqLib[sel].Name : "USER SEQ"));
			strncpy (m_UIState.RenameBuf, pDef, 19);
			m_UIState.RenameBuf[19] = '\0';
			m_UIState.nRenameMaxLen = 18;
			m_UIState.bRenameShift = TRUE;
			m_UIState.Modal = ModalRename;
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqLibDelete)
	{
		unsigned sel = (unsigned) outByte;
		unsigned presetCnt = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_PRESET_COUNT
				   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_PRESET_COUNT : SEQ_LIB_PRESET_COUNT;
		unsigned totalCnt  = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_TOTAL_COUNT
				   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_TOTAL_COUNT : SEQ_LIB_TOTAL_COUNT;
		if (sel < presetCnt)
		{
			ShowToast (I18nT (m_Lang, K_SEQ_LIB_RO), TRUE);
		}
		else if (sel < totalCnt)
		{
			if (m_UIState.bSeqLibPreview && m_UIState.nSeqLibPreviewMode == m_UIState.nSeqLibMode &&
			    m_UIState.nSeqLibPreviewIdx == (int) sel)
			{
				StopSeqLibPreview (TRUE);
			}
			if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
			{
				memset (&m_pSongLib[sel], 0, sizeof (TSong));
				SaveSongToSD ();
			}
			else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
			{
				memset (&m_pDrumLib[sel], 0, sizeof (TDrumPattern));
				SaveDrumLibToSD ();
			}
			else if (m_pSeqLib)
			{
				memset (&m_pSeqLib[sel], 0, sizeof (TSeqLibEntry));
				SaveSeqLibToSD ();
			}
			ShowToast (I18nT (m_Lang, K_SEQ_LIB_DELETED), FALSE);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDrumPlay)
	{
		m_Drums.SetPlaying (!m_Drums.IsPlaying ());
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDrumClear)
	{
		m_Drums.ClearPattern ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDrumHit)
	{
		m_Drums.Trigger ((unsigned) outByte, 2);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDrumKitReset)
	{
		m_Drums.ResetKit ();
		SaveDrumLibToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActDrumKitSave)
	{
		SaveDrumLibToSD ();
		ShowToast (I18nT (m_Lang, K_DR_LIB_SAVED), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongPlay)
	{
		if (m_Song.IsPlaying ())
		{
			m_Song.Stop (m_Seq, m_Drums);
		}
		else
		{
			m_Song.Start (m_Seq, m_Drums, m_pSeqLib, m_pDrumLib, m_UIState.nSongSelRow);
			unsigned curSR = m_Song.GetCurrentRow ();
			if (curSR < m_UIState.nSongTopRow)
				m_UIState.nSongTopRow = curSR;
			else if (curSR >= m_UIState.nSongTopRow + 5u)
				m_UIState.nSongTopRow = curSR - 4u;
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongSave)
	{
		SaveSongToSD ();
		ShowToast (I18nT (m_Lang, K_SONG_SAVED), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongLoad)
	{
		if (LoadSongFromSD ()) ShowToast (I18nT (m_Lang, K_SONG_LOADED), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongClear)
	{
		m_Song.Stop (m_Seq, m_Drums);
		m_Song.Clear ();
		m_UIState.nSongSelRow = 0;
		m_UIState.nSongTopRow = 0;
		m_UIState.nLiveTopRow = 0;
		ShowToast (I18nT (m_Lang, K_SONG_CLEARED), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongCopy)
	{
		TSong &sg = m_Song.GetSong ();
		sg.ucHasPatches = 1;
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			sg.ucPartEnabled[p] = m_UIState.Parts[p].bEnabled ? 1 : 0;
			sg.ucPartBank[p]    = (u8) (m_UIState.Parts[p].nBank % 26u);
			sg.ucPartSlot[p]    = (u8) (m_UIState.Parts[p].nPatchIdx & 127u);
			sg.ucPartVol[p]     = m_UIState.Parts[p].ucVol;
		}
		m_SongClipboard = sg;
		m_bHasSongClip = TRUE;
		ShowToast (I18nT (m_Lang, K_SONG_COPIED), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongPaste)
	{
		if (m_bHasSongClip)
		{
			m_Song.Stop (m_Seq, m_Drums);
			m_Song.GetSong () = m_SongClipboard;
			ApplySongPatches (m_Song.GetSong ());
			m_UIState.nSongSelRow = 0;
			m_UIState.nSongTopRow = 0;
			m_UIState.nLiveTopRow = 0;
			unsigned b = m_Song.GetSong ().Rows[0].ucBPM;
			if (b >= 40 && b <= 240)
			{
				m_UIState.nBPM = b;
				for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (b);
				m_Drums.SetBPM (b);
			}
			ShowToast (I18nT (m_Lang, K_SONG_PASTED), FALSE);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongDefault)
	{
		InitDefaultUserSeqs ();
		CDrumEngine::InitDefaultUserPresets (m_pDrumLib);
		if (m_pSongLib)
		{
			CSongEngine::InitGenreSongs (m_pSongLib);
			m_Song.GetSong () = m_pSongLib[0];
		}
		else
		{
			m_Song.InitDemoSong ();
		}
		ApplySongPatches (m_Song.GetSong ());
		m_UIState.nSongSelRow = 0;
		m_UIState.nSongTopRow = 0;
		m_UIState.nLiveTopRow = 0;
		unsigned b = m_Song.GetSong ().Rows[0].ucBPM;
		if (b >= 40 && b <= 240)
		{
			m_UIState.nBPM = b;
			for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (b);
			m_Drums.SetBPM (b);
		}
		ShowToast (I18nT (m_Lang, K_SONG_DEFAULT), FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSongRename)
	{
		m_UIState.RenameTarget = RenameSong;
		strncpy (m_UIState.RenameBuf, m_Song.GetSong ().Name, 19);
		m_UIState.RenameBuf[19] = '\0';
		m_UIState.nRenameMaxLen = 18;
		m_UIState.bRenameShift = TRUE;
		m_UIState.Modal = ModalRename;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveJump)
	{
		unsigned target = (unsigned) outByte;
		if (m_Song.IsPlaying ())
		{
			m_Song.QueueJump (target);
		}
		else
		{
			m_UIState.nSongSelRow = target;
			m_Song.QueueJump (target);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveMute)
	{
		boolean bAnyPlay = m_Song.IsPlaying () || m_Drums.IsPlaying ();
		for (unsigned p = 0; p < PERF_PARTS; p++) if (m_Seq[p].IsPlaying ()) bAnyPlay = TRUE;
		m_Song.TriggerLiveMutePad ((unsigned) outByte, bAnyPlay);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveCutChanged)
	{
		ApplyLivePartOffsets ((unsigned) outByte & 3u);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveDJFilterChanged)
	{
		if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveSpaceChanged)
	{
		if (m_pSound) m_pSound->SetLiveFX (m_UIState.cLiveDJFilter, m_UIState.ucLiveSpace, FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveDecayChanged)
	{
		m_Drums.SetLiveDecay ((int) m_UIState.cLiveDecay);
		for (unsigned p = 0; p < PERF_PARTS; p++) ApplyLivePartOffsets (p);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveResetFX)
	{
		if (m_Song.IsRollQuantized () && m_Song.IsPlaying ())
		{
			m_Song.ArmResetFX (!m_Song.IsResetFXWaiting ());
		}
		else
		{
			ExecuteLiveResetFX ();
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveTapTempo)
	{
		u32 nowUs = m_Timer.GetClockTicks ();
		if (m_nTapCount > 0 && (nowUs - m_TapHistoryUs[m_nTapCount - 1]) > 2000000u)
			m_nTapCount = 0;
		if (m_nTapCount < 4) m_TapHistoryUs[m_nTapCount++] = nowUs;
		else
		{
			for (unsigned k = 0; k < 3; k++) m_TapHistoryUs[k] = m_TapHistoryUs[k + 1];
			m_TapHistoryUs[3] = nowUs;
		}
		if (m_nTapCount >= 2)
		{
			u32 span = m_TapHistoryUs[m_nTapCount - 1] - m_TapHistoryUs[0];
			u32 avg = span / (m_nTapCount - 1);
			if (avg >= 250000u && avg <= 1500000u)
			{
				unsigned bpm = (60000000u + avg / 2u) / avg;
				if (bpm < 40u) bpm = 40u;
				if (bpm > 240u) bpm = 240u;
				m_UIState.nBPM = bpm;
				for (unsigned p = 0; p < PERF_PARTS; p++) m_Seq[p].SetBPM (bpm);
				m_Drums.SetBPM (bpm);
				if (m_pSound) m_pSound->SetLiveBPM (bpm);
			}
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveNudgeStart)
	{
		m_nNudgeFingerID = (int) nID;
		m_UIState.nLiveNudgeDir = (s8) (outVal < 0 ? -1 : 1);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveTranspose)
	{
		int tgt = (outVal == 999) ? 0 : (m_Song.GetTargetLiveTranspose () + outVal);
		m_Song.SetLiveTransposeTarget (tgt, m_Seq, m_pSeqLib);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActLiveRollDown) { m_nRollFingerID = (int) nID; m_Song.SetRoll (TRUE); m_bUIChanged = TRUE; }
	else if (nRes == UIActLiveRollUp)   { m_nRollFingerID = -1; m_Song.SetRoll (FALSE); m_bUIChanged = TRUE; }
	else if (nRes == UIActLiveFillDown) { m_nFillFingerID = (int) nID; m_Song.SetFill (TRUE); m_bUIChanged = TRUE; }
	else if (nRes == UIActLiveFillUp)   { m_nFillFingerID = -1; m_Song.SetFill (FALSE); m_bUIChanged = TRUE; }
	else if (nRes == UIActSeqAllPlay)
	{
		boolean bAnyRun = m_Drums.IsPlaying ();
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			if (m_Seq[p].IsPlaying ()) bAnyRun = TRUE;
		}
		if (bAnyRun)
		{
			for (unsigned p = 0; p < PERF_PARTS; p++)
				m_Seq[p].SetPlaying (FALSE, m_Workers.GetSynth (p));
			m_Drums.SetPlaying (FALSE);
		}
		else
		{
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				if (m_UIState.Parts[p].bEnabled)
					m_Seq[p].SetPlaying (TRUE, m_Workers.GetSynth (p));
			}
			m_Drums.SetPlaying (TRUE);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActVelCustomDraw)
	{
		m_UIState.nVelCurveIdx = 6u + (m_UIState.nVelCustomSel & 3u);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiSaverToggle)
	{
		m_bMidiPreventSaver = !m_bMidiPreventSaver;
		m_UIState.bMidiPreventSaver = m_bMidiPreventSaver;
		SavePrefsToSD ();
		ShowToast (m_bMidiPreventSaver ? "MIDI NO-SAVER: ON" : "MIDI NO-SAVER: OFF", FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSoftThruToggle)
	{
		m_bSoftThru = !m_bSoftThru;
		m_UIState.bSoftThru = m_bSoftThru;
		SavePrefsToSD ();
		ShowToast (m_bSoftThru ? "SOFT THRU: ON" : "SOFT THRU: OFF", FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqMidiOutToggle)
	{
		m_bSeqMidiOut = !m_bSeqMidiOut;
		m_UIState.bSeqMidiOut = m_bSeqMidiOut;
		if (!m_bSeqMidiOut)
		{
			FlushPendingDrumNoteOffs ();
			if (m_bMidiClkOutRunning)
			{
				m_bMidiClkOutRunning = FALSE;
				m_nMidiClkOutAccUs = 0u;
				SendDINMIDIMsg (0xFCu, 0, 0);
				SendUSBMIDIMsg (0xFCu, 0, 0);
			}
		}
		SavePrefsToSD ();
		ShowToast (m_bSeqMidiOut ? "SEQ MIDI OUT: ON" : "SEQ MIDI OUT: OFF", FALSE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActKeyBacklightToggle)
	{
		m_nKeyLedLevel = m_nKeyLedLevel ? 0u : 1u;
		m_UIState.nKeyLedLevel = m_nKeyLedLevel;
		m_Pin24.Write (m_nKeyLedLevel ? LOW : HIGH);
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActScreenSaver)
	{
		// Cycle OFF -> 1 -> 3 -> 5 -> 10 -> OFF
		static const unsigned s_Opts[5] = { 0, 1, 3, 5, 10 };
		unsigned next = 0;
		for (unsigned i = 0; i < 5; i++)
		{
			if (s_Opts[i] == m_nScreenSaverMin)
			{
				next = s_Opts[(i + 1) % 5];
				break;
			}
		}
		m_nScreenSaverMin = next;
		m_UIState.nScreenSaverMin = next;
		m_nIdleMs = 0;
		SavePrefsToSD ();
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActBankPrev)
	{
		LoadBankPatch ((m_UIState.nBank + 25) % 26, m_UIState.nPatchIdx);
	}
	else if (nRes == UIActBankNext)
	{
		LoadBankPatch ((m_UIState.nBank + 1) % 26, m_UIState.nPatchIdx);
	}
	else if (nRes == UIActInstallSD)
	{
		OpenModal (ModalInstallSD, "INSTALL TO SD", "Copy USB:/ESSENCE.IMG to SD:/ESSENCE.IMG?");
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActKeyRangeApply)
	{
		unsigned p = (unsigned) outByte & 3u;
		u8 lo = (u8) ((outVal >> 8) & 0x7Fu);
		u8 hi = (u8) (outVal & 0x7Fu);
		if (lo > hi) { u8 tmp = lo; lo = hi; hi = tmp; }
		m_UIState.Parts[p].ucKeyLo = lo;
		m_UIState.Parts[p].ucKeyHi = hi;
		m_Workers.m_ucPartKeyLo[p] = lo;
		m_Workers.m_ucPartKeyHi[p] = hi;
		m_UIState.Modal = ModalNone;
		CString msg; msg.Format ("PART %u KEY %u..%u", p + 1, (unsigned) lo, (unsigned) hi);
		ShowToast ((const char *) msg);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActRenameApply)
	{
		if (m_UIState.RenameTarget == RenamePatch)
		{
			char padded[10];
			size_t len = strlen (m_UIState.RenameBuf);
			for (int i = 0; i < 10; i++)
			{
				padded[i] = (i < (int) len) ? m_UIState.RenameBuf[i] : ' ';
				m_UIState.Patch[240 + i] = (u8) padded[i];
				m_ShadowPatch[240 + i] = (u8) padded[i];
				m_PartPatch[m_UIState.nActivePart & 3u][240 + i] = (u8) padded[i];
			}
			unsigned bk = m_UIState.nBank % 26;
			unsigned sl = m_UIState.nPatchIdx & 127;
			if (m_pBanks)
			{
				memcpy (m_pBanks + ((bk * 128u + sl) * 256u) + 240, padded, 10);
			}
			ShowToast ("PATCH RENAMED (SAVE TO KEEP)");
		}
		else if (m_UIState.RenameTarget == RenameVelCurve)
		{
			unsigned slot = m_UIState.nVelCustomSel & 3u;
			strncpy (m_UIState.VelCustomNames[slot], m_UIState.RenameBuf, 15);
			m_UIState.VelCustomNames[slot][15] = '\0';
			SaveVelCurvesToSD ();
			ShowToast ("VEL CURVE RENAMED", FALSE);
		}
		else if (m_UIState.RenameTarget == RenameSong)
		{
			strncpy (m_Song.GetSong ().Name, m_UIState.RenameBuf, 19);
			m_Song.GetSong ().Name[19] = '\0';
			SaveSongToSD ();
			ShowToast (I18nT (m_Lang, K_SONG_SAVED), FALSE);
		}
		else if (m_UIState.RenameTarget == RenameSeqLib)
		{
			unsigned sel = m_UIState.nSeqLibSel;
			unsigned presetCnt = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_PRESET_COUNT
					   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_PRESET_COUNT : SEQ_LIB_PRESET_COUNT;
			unsigned totalCnt  = (m_UIState.nSeqLibMode == 2) ? SONG_LIB_TOTAL_COUNT
					   : (m_UIState.nSeqLibMode == 1) ? DR_LIB_TOTAL_COUNT : SEQ_LIB_TOTAL_COUNT;
			if (sel >= presetCnt && sel < totalCnt)
			{
				if (m_UIState.nSeqLibMode == 2 && m_pSongLib)
				{
					if (!m_pSongLib[sel].ucUsed) m_pSongLib[sel] = m_Song.GetSong ();
					m_pSongLib[sel].ucUsed = 1;
					strncpy (m_pSongLib[sel].Name, m_UIState.RenameBuf, 19);
					m_pSongLib[sel].Name[19] = '\0';
					SaveSongToSD ();
				}
				else if (m_UIState.nSeqLibMode == 1 && m_pDrumLib)
				{
					if (!m_pDrumLib[sel].ucUsed) m_Drums.ExportPattern (m_pDrumLib[sel]);
					strncpy (m_pDrumLib[sel].Name, m_UIState.RenameBuf, 19);
					m_pDrumLib[sel].Name[19] = '\0';
					SaveDrumLibToSD ();
				}
				else if (m_pSeqLib)
				{
					if (!m_pSeqLib[sel].ucUsed) ActiveSeq ().ExportPattern (m_pSeqLib[sel]);
					strncpy (m_pSeqLib[sel].Name, m_UIState.RenameBuf, 19);
					m_pSeqLib[sel].Name[19] = '\0';
					SaveSeqLibToSD ();
				}
				ShowToast (I18nT (m_Lang, K_SEQ_LIB_RENAMED), FALSE);
			}
		}
		else if (m_UIState.RenameTarget == RenameLearnSet && m_pLearnLib)
		{
			unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
			if (!m_pLearnLib[slot].ucUsed)
			{
				m_pLearnLib[slot] = m_LearnActive;
				m_pLearnLib[slot].ucUsed = 1;
				m_nLearnActiveSlot = slot;
				m_UIState.nLearnActiveSlot = slot;
			}
			strncpy (m_pLearnLib[slot].szName, m_UIState.RenameBuf, 16);
			m_pLearnLib[slot].szName[16] = '\0';
			if (slot == m_nLearnActiveSlot)
			{
				strncpy (m_LearnActive.szName, m_UIState.RenameBuf, 16);
				m_LearnActive.szName[16] = '\0';
			}
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_SET_SAVED));
		}
		else if (m_UIState.RenameTarget == RenamePerf && m_pPerfs)
		{
			unsigned slot = m_UIState.nPerfSlot % PERF_BANK_COUNT;
			strncpy (m_pPerfs[slot].szName, m_UIState.RenameBuf, 16);
			m_pPerfs[slot].szName[16] = 0;
			if (!m_pPerfs[slot].ucUsed)
			{
				ExecuteSavePerf (slot);
			}
			else
			{
				SavePerfsToSD ("Saving performance name...");
				ShowToast ("PERFORMANCE RENAMED");
			}
		}
		m_UIState.Modal = ModalNone;
		m_UIState.RenameTarget = RenameNone;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfLoad)
	{
		ExecuteLoadPerf ((unsigned) outByte % PERF_BANK_COUNT);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfSave)
	{
		ExecuteSavePerf ((unsigned) outByte % PERF_BANK_COUNT);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfClear)
	{
		ExecuteClearPerf ((unsigned) outByte % PERF_BANK_COUNT);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActPerfCopy)
	{
		ExecuteCopyPerf ((unsigned) outByte % PERF_BANK_COUNT,
				 (unsigned) outVal % PERF_BANK_COUNT,
				 m_UIState.nPerfCopyMask);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActAskReboot)
	{
		OpenModal (ModalReboot, I18nT (m_Lang, K_MODAL_REBOOT_T), I18nT (m_Lang, K_MODAL_REBOOT_B));
	}
	else if (nRes == UIActSavePatch)
	{
		unsigned db = m_UIState.nDstBank % 26;
		unsigned ds = m_UIState.nDstSlot & 127;
		if (m_BankUsed[db][ds])
		{
			m_nPendingDstBank = db;
			m_nPendingDstSlot = ds;
			char nbuf[24];
			GetBankPatchName (db, ds, nbuf);
			CString body;
			body.Format ("Overwrite %c%03u (%s)?", (char) ('A' + db), ds + 1, nbuf);
			OpenModal (ModalOverwritePatch, I18nT (m_Lang, K_MODAL_OVERWR_T), (const char *) body);
		}
		else
		{
			ExecuteSavePatch (db, ds);
		}
	}
	else if (nRes == UIActCopyBank)
	{
		m_nPendingDstBank = m_UIState.nDstBank % 26;
		CString body;
		body.Format ("Copy ALL 128 patches: Bank %c -> Bank %c?",
			     (char) ('A' + (m_UIState.nSrcBank % 26)),
			     (char) ('A' + m_nPendingDstBank));
		OpenModal (ModalCopyBank, I18nT (m_Lang, K_MODAL_COPYBNK_T), (const char *) body);
	}
	else if (nRes == UIActCopyRange)
	{
		m_nPendingDstBank = m_UIState.nDstBank % 26;
		m_nPendingRangeFrom = m_UIState.nRangeStart & 127;
		m_nPendingRangeTo = m_UIState.nRangeEnd & 127;
		CString body;
		body.Format ("Copy %c[%03u..%03u] -> Bank %c?",
			     (char) ('A' + (m_UIState.nSrcBank % 26)),
			     m_nPendingRangeFrom + 1, m_nPendingRangeTo + 1,
			     (char) ('A' + m_nPendingDstBank));
		OpenModal (ModalCopyRange, I18nT (m_Lang, K_MODAL_COPYRNG_T), (const char *) body);
	}
	else if (nRes == UIActRestoreFactory)
	{
		if (m_UIState.nBank < 2)
		{
			CString body;
			body.Format ("Restore %c%03u to factory preset?",
				     (char) ('A' + m_UIState.nBank), m_UIState.nPatchIdx + 1);
			OpenModal (ModalRestoreFactory, I18nT (m_Lang, K_MODAL_RESTR_T), (const char *) body);
		}
	}
	else if (nRes == UIActClearPatch)
	{
		CString body;
		body.Format ("Clear patch %c%03u to Empty?",
			     (char) ('A' + (m_UIState.nBank % 26)), m_UIState.nPatchIdx + 1);
		OpenModal (ModalClearPatch, I18nT (m_Lang, K_MODAL_CLRPTCH_T), (const char *) body);
	}
	else if (nRes == UIActClearBank)
	{
		CString body;
		body.Format ("Clear ALL 128 patches in Bank %c?",
			     (char) ('A' + (m_UIState.nBank % 26)));
		OpenModal (ModalClearBank, I18nT (m_Lang, K_MODAL_CLRBNK_T), (const char *) body);
	}
	else if (nRes == UIActLoadUSBSyx)
	{
		m_nPendingDstBank = m_UIState.nDstBank % 26;
		CString body;
		body.Format ("Import USB:/ *.SYX into Bank %c?", (char) ('A' + m_nPendingDstBank));
		OpenModal (ModalImportUSBSyx, I18nT (m_Lang, K_MODAL_SYX_T), (const char *) body);
	}
	else if (nRes == UIActCopySingle)
	{
		m_UIState.Modal = ModalNone;
		ExecuteCopyScope (CS_ELEMENT);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActCopyAll)
	{
		m_UIState.Modal = ModalNone;
		ExecuteCopyScope (CS_PAGE);
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActModalCancel)
	{
		if (m_UIState.Modal == ModalPasteConfirm)
		{
			ShowToast ("PASTE CANCELLED", FALSE);
		}
		m_UIState.Modal = ModalNone;
		m_UIState.bLearnArmed = FALSE;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnSave)
	{
		int idx = MidiLearnUpsert (m_LearnActive, m_UIState.LearnEdit, m_UIState.nLearnEditIdx);
		if (idx >= 0)
		{
			m_UIState.nLearnSel = (unsigned) idx;
			m_UIState.nLearnTop = ((unsigned) idx / 7u) * 7u;
			SaveMidiLearnToSD ();
			m_UIState.Modal = ModalNone;
			m_UIState.bMidiLearnMode = FALSE;
			m_UIState.bLearnFlashActive = FALSE;
			m_UIState.bLearnFlashOn = FALSE;
			m_UIState.bLearnArmed = FALSE;
			m_nLearnFlashRemUs = 0u;
			m_bPrevLearnMode = FALSE;
			ShowToast (I18nT (m_Lang, K_ML_SAVED));
		}
		else
		{
			ShowToast ("MIDI LEARN FULL (32/32)", TRUE);
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnUnmap)
	{
		if (m_UIState.nLearnEditIdx >= 0)
		{
			MidiLearnDelete (m_LearnActive, m_UIState.nLearnEditIdx);
			if (m_UIState.nLearnSel >= m_LearnActive.ucCount && m_LearnActive.ucCount > 0)
				m_UIState.nLearnSel = m_LearnActive.ucCount - 1u;
			else if (m_LearnActive.ucCount == 0)
				m_UIState.nLearnSel = 0u;
			m_UIState.nLearnTop = (m_UIState.nLearnSel / 7u) * 7u;
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_DELETED));
		}
		m_UIState.Modal = ModalNone;
		m_UIState.bLearnArmed = FALSE;
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnDeleteRow)
	{
		MidiLearnDelete (m_LearnActive, outByte);
		if (m_UIState.nLearnSel >= m_LearnActive.ucCount && m_LearnActive.ucCount > 0)
			m_UIState.nLearnSel = m_LearnActive.ucCount - 1u;
		else if (m_LearnActive.ucCount == 0)
			m_UIState.nLearnSel = 0u;
		m_UIState.nLearnTop = (m_UIState.nLearnSel / 7u) * 7u;
		SaveMidiLearnToSD ();
		ShowToast (I18nT (m_Lang, K_ML_DELETED));
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnToggleRow)
	{
		if (outByte >= 0 && outByte < MIDI_LEARN_MAX_ENTRIES && m_LearnActive.Entries[outByte].ucUsed)
		{
			m_LearnActive.Entries[outByte].ucDisabled ^= 1u;
			SaveMidiLearnToSD ();
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnClearAllAsk)
	{
		OpenModal (ModalClearLearnAll, I18nT (m_Lang, K_ML_CLEAR_ALL), "Clear all learned MIDI mappings?");
	}
	else if (nRes == UIActMidiLearnSetLoad && m_pLearnLib)
	{
		unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
		if (m_pLearnLib[slot].ucUsed)
		{
			m_LearnActive = m_pLearnLib[slot];
			m_nLearnActiveSlot = slot;
			m_UIState.nLearnActiveSlot = slot;
			m_UIState.nLearnSel = 0;
			m_UIState.nLearnTop = 0;
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_SET_LOADED));
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnSetSave && m_pLearnLib)
	{
		unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
		char prevName[17];
		strncpy (prevName, m_pLearnLib[slot].szName, 16);
		prevName[16] = '\0';
		m_pLearnLib[slot] = m_LearnActive;
		m_pLearnLib[slot].ucUsed = 1;
		if (prevName[0] != '\0')
		{
			strncpy (m_pLearnLib[slot].szName, prevName, 16);
			m_pLearnLib[slot].szName[16] = '\0';
		}
		else
		{
			CString nm; nm.Format ("SET %02u", slot + 1u);
			strncpy (m_pLearnLib[slot].szName, (const char *) nm, 16);
			m_pLearnLib[slot].szName[16] = '\0';
		}
		strncpy (m_LearnActive.szName, m_pLearnLib[slot].szName, 16);
		m_LearnActive.szName[16] = '\0';
		m_nLearnActiveSlot = slot;
		m_UIState.nLearnActiveSlot = slot;
		SaveMidiLearnToSD ();
		ShowToast (I18nT (m_Lang, K_ML_SET_SAVED));
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnSetCopy && m_pLearnLib)
	{
		unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
		if (m_pLearnLib[slot].ucUsed)
		{
			m_LearnClipboard = m_pLearnLib[slot];
			m_bLearnHasClip = TRUE;
			m_UIState.bLearnHasClip = TRUE;
			ShowToast (I18nT (m_Lang, K_ML_SET_COPIED));
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnSetPaste && m_pLearnLib)
	{
		unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
		if (m_bLearnHasClip)
		{
			m_pLearnLib[slot] = m_LearnClipboard;
			m_pLearnLib[slot].ucUsed = 1;
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_SET_PASTED));
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActMidiLearnSetDeleteAsk)
	{
		OpenModal (ModalDeleteLearnSet, "DELETE LEARN SET", "Delete selected MIDI Learn set?");
	}
	else if (nRes == UIActMidiLearnHint)
	{
		ShowToast ("TAP A KNOB, SLIDER OR STRIP", TRUE);
	}
	else if (nRes == UIActModalConfirm)
	{
		TModalType m = m_UIState.Modal;
		m_UIState.Modal = ModalNone;
		if (m == ModalReboot)              m_bRequestReboot = TRUE;
		else if (m == ModalBootSync)       SavePrefsToSD ();
		else if (m == ModalOverwritePatch) ExecuteSavePatch (m_nPendingDstBank, m_nPendingDstSlot);
		else if (m == ModalCopyBank)       ExecuteCopyBank (m_UIState.nSrcBank, m_nPendingDstBank);
		else if (m == ModalCopyRange)      ExecuteCopyRange (m_UIState.nSrcBank, m_nPendingDstBank, m_nPendingRangeFrom, m_nPendingRangeTo);
		else if (m == ModalRestoreFactory) ExecuteRestoreFactory (m_UIState.nBank, m_UIState.nPatchIdx);
		else if (m == ModalClearPatch)     ExecuteClearPatch (m_UIState.nBank, m_UIState.nPatchIdx);
		else if (m == ModalClearBank)      ExecuteClearBank (m_UIState.nBank);
		else if (m == ModalImportUSBSyx)   LoadSyxBankFromUSB (m_nPendingDstBank);
		else if (m == ModalPasteConfirm)   ExecutePaste ();
		else if (m == ModalRecallConfirm)  ExecuteRecallPatch ();
		else if (m == ModalInstallSD)      InstallEssenceImageToSD ();
		else if (m == ModalClearLearnAll)
		{
			MidiLearnSetClear (m_LearnActive);
			m_UIState.nLearnSel = 0;
			m_UIState.nLearnTop = 0;
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_CLEARED));
		}
		else if (m == ModalDeleteLearnSet && m_pLearnLib)
		{
			unsigned slot = m_UIState.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
			MidiLearnSetClear (m_pLearnLib[slot]);
			if (slot == 0)
			{
				m_pLearnLib[0].ucUsed = 1;
				strncpy (m_pLearnLib[0].szName, "DEFAULT", 16);
				m_pLearnLib[0].szName[16] = '\0';
			}
			else
			{
				m_pLearnLib[slot].ucUsed = 0;
				m_pLearnLib[slot].szName[0] = '\0';
				if (slot == m_nLearnActiveSlot)
				{
					m_nLearnActiveSlot = 0;
					m_UIState.nLearnActiveSlot = 0;
				}
			}
			SaveMidiLearnToSD ();
			ShowToast (I18nT (m_Lang, K_ML_SET_DELETED));
		}
		m_bUIChanged = TRUE;
	}
}

void CKernel::UITickStub (void *pArg)
{
	if (pArg == 0) return;
	CKernel *pK = (CKernel *) pArg;
	if (pK->m_bInUITick) return;
	pK->m_bInUITick = TRUE;
	pK->PollDINMIDI ();
	pK->DrainUSBMIDI ();
	pK->PumpTransportClock ();
	pK->m_bInUITick = FALSE;
}

void CKernel::PumpTransportClock (void)
{
	if (m_bInTransportPump) return;
	m_bInTransportPump = TRUE;

	unsigned nNowUs = m_Timer.GetClockTicks ();
	unsigned nDeltaUs = nNowUs - m_nLastTransportUs;
	m_nLastTransportUs = nNowUs;
	if (nDeltaUs > 100000u) nDeltaUs = 100000u;

	if (nDeltaUs > 0u)
	{
		// Momentary CDJ-style phase nudge (-5% / +5% while held)
		unsigned nEffUs = nDeltaUs;
		if (m_UIState.nLiveNudgeDir < 0)      nEffUs = (nDeltaUs * 95u) / 100u;
		else if (m_UIState.nLiveNudgeDir > 0) nEffUs = (nDeltaUs * 105u) / 100u;

		sy_synth *pSynths[4];
		for (unsigned p = 0; p < PERF_PARTS; p++) pSynths[p] = m_Workers.GetSynth (p);

		unsigned nPrevSongRow = m_Song.GetCurrentRow ();
		boolean bPrevRollApp = m_Song.IsRollApplied ();
		boolean bPrevRollRel = m_Song.IsRollReleasing ();
		unsigned nPrevRollSt = m_Song.GetRollStage ();
		m_Song.Update (nEffUs, m_Seq, m_Drums, m_pSeqLib, m_pDrumLib, m_UIState.nBPM, pSynths);
		if (m_pSound) m_pSound->SetLiveBPM (m_UIState.nBPM);
		if (m_Song.ConsumeResetFXFired ())
		{
			ExecuteLiveResetFX ();
			m_bUIChanged = TRUE;
		}
		boolean bAnyPlay = m_Song.IsPlaying () || m_Drums.IsPlaying ();
		for (unsigned p = 0; p < PERF_PARTS; p++) if (m_Seq[p].IsPlaying ()) bAnyPlay = TRUE;

		// Tick pending GM Ch 10 drum NoteOffs (35 ms gate)
		for (unsigned i = 0; i < DR_NI; i++)
		{
			if (m_nDrumNoteOffUs[i] > 0u)
			{
				if (nDeltaUs >= m_nDrumNoteOffUs[i])
				{
					m_nDrumNoteOffUs[i] = 0u;
					SendSeqExtMIDI (0x89u, s_GMDrumNotes[i], 0u, TRUE);
				}
				else
				{
					m_nDrumNoteOffUs[i] -= nDeltaUs;
				}
			}
		}

		// External 24 PPQN MIDI Clock OUT (0xFA / 0xF8 / 0xFC) when SEQ MIDI OUT is ON
		if (m_bSeqMidiOut && bAnyPlay)
		{
			unsigned clkBPM = m_UIState.nBPM ? m_UIState.nBPM : 120u;
			unsigned nClkUs = 2500000u / clkBPM;
			if (!m_bMidiClkOutRunning)
			{
				m_bMidiClkOutRunning = TRUE;
				m_nMidiClkOutAccUs = 0u;
				SendSeqExtMIDI (0xFAu, 0, 0, TRUE);
				SendSeqExtMIDI (0xF8u, 0, 0, TRUE);
			}
			else
			{
				m_nMidiClkOutAccUs += nEffUs;
				while (m_nMidiClkOutAccUs >= nClkUs)
				{
					m_nMidiClkOutAccUs -= nClkUs;
					SendSeqExtMIDI (0xF8u, 0, 0, TRUE);
				}
			}
		}
		else if (m_bMidiClkOutRunning)
		{
			m_bMidiClkOutRunning = FALSE;
			m_nMidiClkOutAccUs = 0u;
			SendSeqExtMIDI (0xFCu, 0, 0, TRUE);
		}

		unsigned curBeat = m_Song.GetCurrentBeat (m_UIState.nBPM, m_Seq, m_Drums);
		if (bAnyPlay != m_UIState.bLiveTransportPlaying || curBeat != m_UIState.nLiveBeat)
		{
			m_UIState.bLiveTransportPlaying = bAnyPlay;
			m_UIState.nLiveBeat = (u8) curBeat;
			if (m_UIState.Page == PageLive) m_bUIChanged = TRUE;
		}
		if (m_Song.IsRollApplied () != bPrevRollApp || m_Song.IsRollReleasing () != bPrevRollRel || m_Song.GetRollStage () != nPrevRollSt)
		{
			if (m_UIState.Page == PageLive) m_bUIChanged = TRUE;
		}
		if (m_Song.IsPlaying ())
		{
			unsigned curSR = m_Song.GetCurrentRow ();
			unsigned cntSR = m_Song.GetSong ().ucRowCount;
			if (curSR != nPrevSongRow)
			{
				// Auto-scroll SONG editor 5-row window to follow the playing row
				if (curSR < m_UIState.nSongTopRow)
					m_UIState.nSongTopRow = curSR;
				else if (curSR >= m_UIState.nSongTopRow + 5u)
					m_UIState.nSongTopRow = curSR - 4u;
				if (cntSR > 0 && m_UIState.nSongTopRow >= cntSR)
					m_UIState.nSongTopRow = 0u;
				// Auto-page LIVE 8-pad section bank to follow the playing row
				if (curSR < m_UIState.nLiveTopRow || curSR >= m_UIState.nLiveTopRow + 8u)
					m_UIState.nLiveTopRow = (curSR / 8u) * 8u;
				if (m_UIState.Page == PageSeq || m_UIState.Page == PageLive)
					m_bUIChanged = TRUE;
			}
		}
	}

	m_bInTransportPump = FALSE;
}

TShutdownMode CKernel::Run (void)
{
	m_UI.Draw (m_UIState);

	unsigned nTicks = 0;
	unsigned nPrevStep = ActiveSeq ().GetCurrentStep ();
	unsigned nLastClockUs = m_Timer.GetClockTicks ();
	m_nLastTransportUs = nLastClockUs;

	while (!m_bRequestReboot)
	{
		unsigned nNowUs = m_Timer.GetClockTicks ();
		unsigned nDeltaUs = nNowUs - nLastClockUs;
		nLastClockUs = nNowUs;
		m_nEditClockMs += (nDeltaUs / 1000u);

		if (m_nToastTicks > 0)
		{
			m_nToastTicks--;
			if (m_nToastTicks == 0)
			{
				m_UIState.ToastMsg[0] = '\0';
				m_bUIChanged = TRUE;
			}
		}
		if (m_nAutoModalUs > 0)
		{
			if (nDeltaUs >= m_nAutoModalUs)
			{
				m_nAutoModalUs = 0;
				m_UIState.Modal = ModalNone;
				m_bUIChanged = TRUE;
			}
			else
			{
				m_nAutoModalUs -= nDeltaUs;
			}
		}
		if (m_nDrumHoldStep >= 0 && m_nDrumHoldIns >= 0 && !m_bDrumHoldOpened)
		{
			m_nDrumHoldUs += nDeltaUs;
			if (m_nDrumHoldUs >= 450000u)
			{
				m_bDrumHoldOpened = TRUE;
				m_UIState.nDrumSelIns = (unsigned) m_nDrumHoldIns;
				m_UIState.nDrumSelStep = (unsigned) m_nDrumHoldStep;
				m_UIState.Modal = ModalDrumStep;
				m_bUIChanged = TRUE;
			}
		}
		if (m_nSeqHoldStep >= 0 && !m_bSeqHoldOpened)
		{
			m_nSeqHoldUs += nDeltaUs;
			if (m_nSeqHoldUs >= 450000u)
			{
				m_bSeqHoldOpened = TRUE;
				m_UIState.nSeqSelStep = (unsigned) m_nSeqHoldStep;
				m_UIState.nSeqEditStep = (unsigned) m_nSeqHoldStep;
				m_UIState.nSeqDragSlider = -1;
				m_UIState.Modal = ModalSeqStep;
				m_bUIChanged = TRUE;
			}
		}

		PumpTransportClock ();

		if (m_bTouchAvailable && m_pTouchDevice != 0)
		{
			m_pTouchDevice->Update ();
		}

		PollI2CEncoders ();
		PollDINMIDI ();
		DrainUSBMIDI ();
		if ((nTicks % 30) == 0)
		{
			PollUSBMIDI ();
		}
		ScanPanelMatrix ();

		if ((m_UIState.Page != PageLive || m_UIState.Modal != ModalNone) &&
		    (m_nRollFingerID >= 0 || m_nFillFingerID >= 0 || m_nNudgeFingerID >= 0 ||
		     m_Song.IsRollActive () || m_Song.IsFillActive () || m_UIState.nLiveNudgeDir != 0))
		{
			m_nRollFingerID = -1;
			m_nFillFingerID = -1;
			m_nNudgeFingerID = -1;
			m_UIState.nLiveNudgeDir = 0;
			m_Song.SetRoll (FALSE);
			m_Song.SetFill (FALSE);
		}

		PumpTransportClock ();
		FlushUSBMIDIOut ();

		boolean bAnySeqPlaying = m_Song.IsPlaying () || m_Drums.IsPlaying ();
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			if (m_Seq[p].IsPlaying ()) bAnySeqPlaying = TRUE;
		}
		if (bAnySeqPlaying && ActiveSeq ().GetCurrentStep () != nPrevStep)
		{
			nPrevStep = ActiveSeq ().GetCurrentStep ();
			if (m_UIState.Page == PageSeq)
			{
				m_bUIChanged = TRUE;
			}
		}

		if (m_nMIDILedTicks > 0)
		{
			m_Pin27.Write (HIGH);
			m_UIState.bMIDIActivity = TRUE;
			m_nMIDILedTicks--;
		}
		else
		{
			m_Pin27.Write (LOW);
			m_UIState.bMIDIActivity = FALSE;
		}

		if (m_UIState.Page == PageGlo && m_UIState.nGloSub == 2u && (nTicks % 15) == 0)
		{
			unsigned prevStuck = m_UIState.nMidiMonStuckCount;
			unsigned prevAct = m_UIState.nMidiMonActiveNotes;
			UpdateMidiMonStuck ();
			if (m_UIState.nMidiMonStuckCount != prevStuck || m_UIState.nMidiMonActiveNotes != prevAct || m_UIState.nMidiMonStuckCount > 0)
			{
				m_bUIChanged = TRUE;
			}
		}

		if (!m_bScreenBlanked && m_nScreenSaverMin > 0)
		{
			m_nIdleMs += (nDeltaUs / 1000u);
			if (m_nIdleMs >= m_nScreenSaverMin * 60000u)
			{
				m_bScreenBlanked = TRUE;
				m_Graphics.ClearScreen (COLOR2D (0, 0, 0));
				m_Graphics.UpdateDisplay ();
				ApplyBacklight (0u);
			}
		}

		if (m_bMidiMonDirty && !m_bUIChanged && (nNowUs - m_nLastMidiMonDrawUs) >= 80000u)
		{
			m_bUIChanged = TRUE;
		}
		if (m_bLearnUIDirty && !m_bUIChanged && (nNowUs - m_nLastLearnDrawUs) >= 45000u)
		{
			m_bUIChanged = TRUE;
		}

		if (m_UIState.bMidiLearnMode && !m_bPrevLearnMode)
		{
			m_nLearnFlashRemUs = 880000u;
			m_UIState.bLearnFlashActive = TRUE;
			m_UIState.bLearnFlashOn = TRUE;
			m_bUIChanged = TRUE;
		}
		else if (!m_UIState.bMidiLearnMode)
		{
			if (m_nLearnFlashRemUs > 0u || m_UIState.bLearnFlashActive || m_UIState.bLearnFlashOn)
				m_bUIChanged = TRUE;
			m_nLearnFlashRemUs = 0u;
			m_UIState.bLearnFlashActive = FALSE;
			m_UIState.bLearnFlashOn = FALSE;
		}
		m_bPrevLearnMode = m_UIState.bMidiLearnMode;
		if (m_nLearnFlashRemUs > 0u)
		{
			if (nDeltaUs >= m_nLearnFlashRemUs) m_nLearnFlashRemUs = 0u;
			else m_nLearnFlashRemUs -= nDeltaUs;
			boolean bFlashActive = (m_nLearnFlashRemUs > 0u);
			boolean bFlashOn = bFlashActive ? (((m_nLearnFlashRemUs / 110000u) & 1u) != 0u) : FALSE;
			if (bFlashActive != m_UIState.bLearnFlashActive || bFlashOn != m_UIState.bLearnFlashOn)
			{
				m_UIState.bLearnFlashActive = bFlashActive;
				m_UIState.bLearnFlashOn = bFlashOn;
				m_bUIChanged = TRUE;
			}
		}

		boolean bAnyPolyLim = FALSE;
		boolean bPolyChanged = FALSE;
		for (unsigned p = 0; p < PERF_PARTS; p++)
		{
			boolean bLim = (m_Workers.m_bPartEnabled[p] && m_Workers.m_nCorePolyLimitHold[p] > 0u);
			if (bLim != m_UIState.bPartPolyLimit[p])
			{
				m_UIState.bPartPolyLimit[p] = bLim;
				bPolyChanged = TRUE;
			}
			if (bLim) bAnyPolyLim = TRUE;
		}
		boolean bBlink = bAnyPolyLim ? (((nNowUs / 65000u) & 1u) != 0u) : FALSE;
		if (m_UIState.Page == PagePerf && (bPolyChanged || (bAnyPolyLim && bBlink != m_UIState.bPolyBlinkOn)))
		{
			m_UIState.bPolyBlinkOn = bBlink;
			m_bUIChanged = TRUE;
		}
		else
		{
			m_UIState.bPolyBlinkOn = bBlink;
		}

		if (!m_bScreenBlanked && (m_bUIChanged || (nTicks % 12 == 0)))
		{
			if ((nTicks % 30) == 0 || m_UIState.Page == PageGlo || m_UIState.Page == PagePatch)
			{
				m_UIState.bUSBDriveOK = (m_DeviceNameService.GetDevice ("umsd1-1", TRUE) != 0 ||
							 m_DeviceNameService.GetDevice ("umsd1", TRUE) != 0);
				m_UIState.DeviceList[0] = '\0';
				m_DeviceNameService.EnumerateDevices (EnumDevCallback, m_UIState.DeviceList);
			}

			int totalV = 0;
			unsigned maxCPU = 0;
			for (unsigned p = 0; p < PERF_PARTS; p++)
			{
				m_UIState.Parts[p].nCPU = m_Workers.m_nCoreCPU[p];
				m_UIState.Parts[p].nVoices = m_Workers.m_nCoreVoices[p];
				m_UIState.Parts[p].nPeakL = m_Workers.m_nCorePeakL[p];
				m_UIState.Parts[p].nPeakR = m_Workers.m_nCorePeakR[p];
				if (m_UIState.Parts[p].bEnabled)
				{
					totalV += m_UIState.Parts[p].nVoices;
					if (m_UIState.Parts[p].nCPU > maxCPU) maxCPU = m_UIState.Parts[p].nCPU;
				}
			}
			m_UIState.nVoicesActive = totalV;
			m_UIState.nCPUPercent = maxCPU;
			m_UIState.nPeakL = m_pSound->GetAndResetPeakL ();
			m_UIState.nPeakR = m_pSound->GetAndResetPeakR ();
			m_bUIChanged = FALSE;
			m_bMidiMonDirty = FALSE;
			m_nLastMidiMonDrawUs = nNowUs;
			if (m_bLearnUIDirty)
			{
				m_bLearnUIDirty = FALSE;
				m_nLastLearnDrawUs = nNowUs;
			}
			if (m_UIState.Page == PageGlo && m_UIState.nGloSub == 4u && m_UIState.nLearnSub == 0u)
			{
				for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
				{
					if (m_LearnActive.Entries[i].ucUsed)
						m_UIState.nLearnRowVal[i] = (s16) GetMidiLearnCurrentValue (m_LearnActive.Entries[i]);
					else
						m_UIState.nLearnRowVal[i] = 0;
				}
			}
			m_UI.Draw (m_UIState);
			PollDINMIDI ();
			DrainUSBMIDI ();
		}

		nTicks++;
		m_Timer.MsDelay (bAnySeqPlaying ? 1 : 5);
	}

	// Do NOT call m_pSound->Cancel() here (floating BCLK/LRCLK/DOUT causes 0.1s white noise!)
	SilenceDACForReboot ();
	m_Workers.StopWorkers ();
	return ShutdownReboot;
}

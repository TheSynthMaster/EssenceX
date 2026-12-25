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

extern "C" {
#include "init_patch.h"
}
#include "banks_data.h"

#define ENGINE_RATE	48000
#define I2S_RATE	192000
#define CHUNK_SIZE	2048	// 5.33 ms DMA headroom (2 x SY_BLOCK) prevents UI redraw underruns/DAC desync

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
	m_nJobSeq (0),
	m_bStop (FALSE),
	m_nMasterFPCR (0)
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
		m_nDoneSeq[p] = 0;
		m_bWorkerReady[p] = FALSE;
		m_nQHead[p] = 0;
		m_nQTail[p] = 0;
		for (unsigned i = 0; i < SY_BLOCK; i++)
		{
			m_PartL[p][i] = 0.0f;
			m_PartR[p][i] = 0.0f;
		}
	}
}

boolean CPerfWorkers::InitPart (unsigned nPart)
{
	if (nPart >= PERF_PARTS || m_pSynth[nPart] == 0) return FALSE;
	sy_init (m_pSynth[nPart], (float) ENGINE_RATE);
	m_pSynth[nPart]->channel = -1; // OMNI inside InfeKt; EssenceX performs per-part MIDI channel filtering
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
	m_nCoreVoices[nPart] = sy_voices_active (m_pSynth[nPart]);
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
	m_nBlockPos (SY_BLOCK),
	m_nSeq (0),
	m_nTDMShift (2),
	m_fOutGain (0.60f),
	m_bOutCopy4x (FALSE),
	m_fPrevL (0.0f),
	m_fPrevR (0.0f),
	m_nPeakL (0),
	m_nPeakR (0),
	m_nCPUPercent (0)
{
	for (unsigned o = 0; o < 4; o++)
	{
		for (unsigned i = 0; i < SY_BLOCK; i++)
		{
			m_OutL[o][i] = 0.0f;
			m_OutR[o][i] = 0.0f;
		}
	}

	// Keep PCM clock at 0 Hz while configuring GPIO mux and BCM2837 PCM registers
	StopPCMClockGraceful ();

	m_PCMCLKPin.AssignPin (18);
	m_PCMCLKPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMFSPin.AssignPin (19);
	m_PCMFSPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMDOUTPin.AssignPin (21);
	m_PCMDOUTPin.SetMode (GPIOModeAlternateFunction0);

	PeripheralEntry ();
	write32 (ARM_PCM_CS_A, 0);
	CTimer::Get ()->usDelay (10);
	write32 (ARM_PCM_CS_A, PCM_CS_A_TXCLR | PCM_CS_A_RXCLR);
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
	return m_Clock.Start (nDivI, nDivF, nMASH);
}

void CInfeKtI2S::StopCleanAligned (void)
{
	if (m_TXBuffers.IsActive ())
	{
		m_TXBuffers.Cancel ();
		unsigned t0 = CTimer::GetClockTicks ();
		while (m_TXBuffers.IsActive () && (CTimer::GetClockTicks () - t0) < 30000u)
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

			if (fL >  1.0f) fL =  1.0f;
			if (fL < -1.0f) fL = -1.0f;
			if (fR >  1.0f) fR =  1.0f;
			if (fR < -1.0f) fR = -1.0f;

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

static void SeqMIDIOutStub (void *pArg, u8 ucStatus, u8 ucD1, u8 ucD2, boolean bAllOff)
{
	CKernel *pK = (CKernel *) pArg;
	if (pK == 0) return;
	if (bAllOff)
	{
		pK->BroadcastAllNotesOff ();
		pK->SendDINMIDIMsg (0xB0, 0x7B, 0x00); // CC 123 All Notes Off on DIN MIDI OUT
	}
	else
	{
		pK->BroadcastMIDI (ucStatus, ucD1, ucD2);
		pK->SendDINMIDIMsg (ucStatus, ucD1, ucD2);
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
	m_bI2COK (FALSE),
	m_bUIChanged (TRUE),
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
	m_nEditClockMs (0),
	m_NoteAuditionPart (0),
	m_bNoteAuditionActive (FALSE),
	m_PendingPasteType (EE_NONE),
	m_PendingPasteIdx (0),
	m_bClipHasPartMeta (FALSE),
	m_I2C (1, TRUE, 0)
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
	m_UIState.pSeq = &m_Seq;
	m_Seq.SetMIDIOutput (SeqMIDIOutStub, this);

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
	s_pAllBanks = 0;
	s_pBankUsed = 0;
	for (unsigned p = 0; p < PERF_PARTS; p++)
	{
		delete m_Workers.m_pSynth[p];
		m_Workers.m_pSynth[p] = 0;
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

	u8 buf[23];
	unsigned nr = FS.FileRead (h, buf, sizeof (buf));
	FS.FileClose (h);
	FS.UnMount ();

	if (nr < 16 || memcmp (buf, "ESOSCFG1", 8) != 0) return FALSE;

	if (nr >= 17 && buf[8] >= 5)
	{
		m_bSoftThru = (buf[16] != 0) ? TRUE : FALSE;
		m_UIState.bSoftThru = m_bSoftThru;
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
	// Toggle cleanly between proven alignments (cold boot = 2, soft reboot = 6)
	m_nTDMShift = (m_nTDMShift == 2u) ? 6u : 2u;
	m_UIState.nTDMShift = m_nTDMShift;
	if (m_pSound != 0) m_pSound->SetTDMShift (m_nTDMShift);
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

	u8 buf[23];
	memset (buf, 0, sizeof (buf));
	memcpy (buf, "ESOSCFG1", 8);
	buf[8] = 9; // version 9 (adds VelCurveIdx)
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

	boolean bOK = (FS.FileWrite (h, buf, 23) == 23);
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
	hdr[8] = 1; // version 1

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
	hdr[8] = 1;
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
		m_Seq.SetBPM (pf.nBPM);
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
	pf.nBPM = (u16) m_Seq.GetBPM ();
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
		int nRes = m_UI.HandleStripEncoder (m_UIState, (unsigned) nIndex, nDelta, outByte, outVal);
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
	else if (m_UIState.Page == PageSeq || m_UIState.Page == PageGlo)
	{
		int bpm = (int) m_Seq.GetBPM () + nDelta;
		if (bpm < 40) bpm = 40;
		if (bpm > 240) bpm = 240;
		m_Seq.SetBPM ((unsigned) bpm);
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
					else if (c == 0 && r == 3) // GLOBAL: cycle 4 sub-tabs left-to-right (GLOBAL -> MICRO -> VEL -> MIDI)
					{
						if (m_UIState.Page == PageGlo)
						{
							switch (m_UIState.nGloSub)
							{
							case 0:  m_UIState.nGloSub = 1; break;
							case 1:  m_UIState.nGloSub = 3; break;
							case 3:  m_UIState.nGloSub = 2; break;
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
					else if (c == 2 && r == 1) // PANIC
					{
						BroadcastAllNotesOff ();
						m_Seq.AllNotesOff (m_Workers.GetSynth (0));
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
					else if (c == 3 && (r == 0 || r == 1)) // INC (r==0) / DEC (r==1): cycle visible panels
					{
						const int nDir = (r == 0) ? 1 : -1;
						switch (m_UIState.Page)
						{
						case PagePerf:
							SelectActivePart ((unsigned) ((int) m_UIState.nActivePart + nDir + 4) & 3u);
							break;
						case PageOsc:
							if (m_UIState.nOscSub == 0)
								m_UIState.nSelOsc = (m_UIState.nSelOsc + nDir + 3) % 3;
							else if (m_UIState.nOscSub == 1)
								m_UIState.nSubCol ^= 1u;
							break;
						case PageFilt:
							if (m_UIState.nFiltSub == 0)
								m_UIState.nSelFilt = (m_UIState.nSelFilt + nDir + 2) % 2;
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
							break;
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

	// Drive ONLY the active left-side mode LED (all Col pins are Hi-Z Input -> electrically safe!)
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
	if (st.nMidiMonSrcFilter == 1u && e.ucSource != 0u) return FALSE;
	if (st.nMidiMonSrcFilter == 2u && e.ucSource != 1u) return FALSE;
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

	// Track active / stuck notes across all 16 MIDI channels
	if (ucStatus < 0xF0u)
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
	}

	// Append filtered event to USB RAM log buffer
	if (m_UIState.bMidiMonLogging && MidiMonPassesFilter (m_UIState, e))
	{
		char nStr[8];
		CString line;
		const char *src = ucSource ? "USB" : "DIN";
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
	m_Seq.HandleNote (m_Workers.GetSynth (0), ucStatus, ucData1, ucData2);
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
		m_UIState.bUSBMIDIOK = FALSE;
		m_Seq.AllNotesOff (m_Workers.GetSynth (0));
		BroadcastAllNotesOff ();
		m_bUIChanged = TRUE;
	}
	else if (pDev != 0 && pDev != m_pUSBMIDI)
	{
		m_pUSBMIDI = pDev;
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
				// Detect warm software reboot vs cold power-on via SD:/ESSOSRBT.FLG
				boolean bWarmReboot = FALSE;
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
								unsigned h = FS.FileOpen ("ESSOSRBT.FLG");
								if (h != 0)
								{
									bWarmReboot = TRUE;
									FS.FileClose (h);
									FS.FileDelete ("ESSOSRBT.FLG");
								}
								FS.UnMount ();
							}
						}
					}
				}
				m_nTDMShift = bWarmReboot ? 6u : 2u;
				m_UIState.nTDMShift = m_nTDMShift;
				if (LoadBanksFromSD ())
				{
					SetStatusToast (I18nT (m_Lang, K_TOAST_SD_LOADED));
				}
				LoadPerfsFromSD ();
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
		if (m_UIState.Page == PageSeq && m_UIState.Modal == ModalNone)
		{
			m_nSeqHoldStep = -1;
			for (unsigned i = 0; i < 16; i++)
			{
				unsigned x = 10 + (i % 8) * 98;
				unsigned y = 148 + (i / 8) * 108;
				if (nPosX >= x && nPosX <= x + 92 && nPosY >= y && nPosY <= y + 96)
				{
					m_nSeqHoldStep = (int) i;
					m_nSeqHoldUs = 0;
					m_bSeqHoldOpened = FALSE;
					return;
				}
			}
		}
		nRes = m_UI.HandleTouchDown (m_UIState, nPosX, nPosY, outByte, outVal);
	}
	else if (Event == TouchScreenEventFingerMove)
	{
		nRes = m_UI.HandleTouchMove (m_UIState, nPosX, nPosY, outByte, outVal);
	}
	else if (Event == TouchScreenEventFingerUp)
	{
		if (m_nSeqHoldStep >= 0)
		{
			if (!m_bSeqHoldOpened)
			{
				TSQStep &st = m_Seq.GetStep ((unsigned) m_nSeqHoldStep);
				st.ucActive = !st.ucActive;
				m_bUIChanged = TRUE;
			}
			m_nSeqHoldStep = -1;
			m_nSeqHoldUs = 0;
			m_bSeqHoldOpened = FALSE;
			return;
		}
		boolean bSavePrefs = (m_UIState.bDragOutGain || m_UIState.bDragBacklight);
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
		m_Seq.SetPlaying (!m_Seq.IsPlaying (), m_Workers.GetSynth (0));
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqRec)
	{
		m_Seq.SetRecording (!m_Seq.IsRecording ());
		if (m_Seq.IsRecording () && !m_Seq.IsPlaying ())
		{
			m_Seq.SetPlaying (TRUE, m_Workers.GetSynth (0));
		}
		m_bUIChanged = TRUE;
	}
	else if (nRes == UIActSeqClear)
	{
		m_Seq.ClearPattern ();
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
		if (m_pSound) m_pSound->SetTDMShift (m_nTDMShift);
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
		m_UIState.nMidiMonSrcFilter = (m_UIState.nMidiMonSrcFilter + 1u) % 3u; // ALL/DIN/USB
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
		BroadcastAllNotesOff ();
		m_Seq.AllNotesOff (m_Workers.GetSynth (0));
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
		m_bUIChanged = TRUE;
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
		m_bUIChanged = TRUE;
	}
}

TShutdownMode CKernel::Run (void)
{
	m_UI.Draw (m_UIState);

	unsigned nTicks = 0;
	unsigned nPrevStep = m_Seq.GetCurrentStep ();
	unsigned nLastClockUs = m_Timer.GetClockTicks ();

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
		if (m_nSeqHoldStep >= 0 && !m_bSeqHoldOpened)
		{
			m_nSeqHoldUs += nDeltaUs;
			if (m_nSeqHoldUs >= 450000u)
			{
				m_bSeqHoldOpened = TRUE;
				m_UIState.nSeqEditStep = (unsigned) m_nSeqHoldStep;
				m_UIState.nSeqDragSlider = -1;
				m_UIState.Modal = ModalSeqStep;
				m_bUIChanged = TRUE;
			}
		}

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

		m_Seq.Update (m_Workers.GetSynth (0), nDeltaUs);
		if (m_Seq.IsPlaying () && m_Seq.GetCurrentStep () != nPrevStep)
		{
			nPrevStep = m_Seq.GetCurrentStep ();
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

		if (!m_bScreenBlanked && (m_bUIChanged || (nTicks % 12 == 0)))
		{
			m_UIState.bUSBDriveOK = (m_DeviceNameService.GetDevice ("umsd1-1", TRUE) != 0 ||
						 m_DeviceNameService.GetDevice ("umsd1", TRUE) != 0);
			m_UIState.DeviceList[0] = '\0';
			m_DeviceNameService.EnumerateDevices (EnumDevCallback, m_UIState.DeviceList);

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
			m_UI.Draw (m_UIState);
			PollDINMIDI ();
			DrainUSBMIDI ();
		}

		nTicks++;
		m_Timer.MsDelay (5);
	}

	// Do NOT call m_pSound->Cancel() here (floating BCLK/LRCLK/DOUT causes 0.1s white noise!)
	SilenceDACForReboot ();
	m_Workers.StopWorkers ();
	return ShutdownReboot;
}

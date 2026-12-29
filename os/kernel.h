//
// kernel.h - EssenceX v0.6 (InfeKt-FM1 Engine + Virus-Style 800x480 Touch UI)
//
#ifndef _kernel_h
#define _kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/screen.h>
#include <circle/2dgraphics.h>
#include <circle/serial.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/gpiopin.h>
#include <circle/i2cmaster.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/input/mouse.h>
#include <circle/input/rpitouchscreen.h>
#include <circle/input/touchscreen.h>
#include <circle/sound/i2ssoundbasedevice.h>
#include <circle/multicore.h>
#include <SDCard/emmc.h>
#include <circle/fs/fat/fatfs.h>
#include <circle/types.h>
#include "ui.h"
#include "seq.h"
#include "drums.h"
#include "song.h"
#include "edit_ctx.h"

#define PERF_PARTS		4
#define EVT_QUEUE_SIZE		512
#define USB_MIDI_RXQ_SIZE	512

struct TUSBMIDIPkt
{
	u8	ucLen;
	u8	ucB0;
	u8	ucB1;
	u8	ucB2;
};

enum TPartEvtType
{
	PartEvtMIDI = 1,
	PartEvtParam = 2,
	PartEvtAllNotesOff = 3,
	PartEvtClock = 4
};

struct TPartEvt
{
	u8	ucType;
	u8	ucStatus;
	u8	ucData1;
	u8	ucData2;
};

extern "C" {
#include "synth.h"
}

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

class CPerfWorkers : public CMultiCoreSupport
{
public:
	CPerfWorkers (CMemorySystem *pMemorySystem);

	void Run (unsigned nCore) override;

	boolean InitPart (unsigned nPart);
	void RenderPart (unsigned nPart);
	void DrainEvents (unsigned nPart);

	void PushEvent (unsigned nPart, u8 ucType, u8 ucStatus, u8 ucData1, u8 ucData2);
	void PushPatch (unsigned nPart, const u8 *pPatch256);

	void RequestBlock (unsigned nSeq);
	void WaitWorkers (unsigned nSeq);
	void StopWorkers (void);

	sy_synth *GetSynth (unsigned nPart) { return m_pSynth[nPart & 3]; }

public:
	sy_synth		*m_pSynth[PERF_PARTS];
	volatile boolean	 m_bPartEnabled[PERF_PARTS];
	volatile boolean	 m_bPartSolo[PERF_PARTS];
	volatile u8		 m_ucPartVol[PERF_PARTS];
	volatile u8		 m_ucPartPan[PERF_PARTS];
	volatile u8		 m_ucPartOut[PERF_PARTS];	// 0=1-2, 1=3-4, 2=5-6, 3=7-8
	volatile u8		 m_ucPartMIDICh[PERF_PARTS];	// 0 = OMNI, 1..16
	volatile u8		 m_ucPartKeyLo[PERF_PARTS];	// 0..127
	volatile u8		 m_ucPartKeyHi[PERF_PARTS];	// 0..127
	volatile s8		 m_cPartTranspose[PERF_PARTS];	// -24..+24
	volatile boolean	 m_bPendingPatch[PERF_PARTS];
	u8			 m_PendingPatchData[PERF_PARTS][256];

	float			 m_PartL[PERF_PARTS][SY_BLOCK];
	float			 m_PartR[PERF_PARTS][SY_BLOCK];

	volatile unsigned	 m_nCoreCPU[PERF_PARTS];
	volatile int		 m_nCoreVoices[PERF_PARTS];
	volatile unsigned	 m_nCorePeakL[PERF_PARTS];
	volatile unsigned	 m_nCorePeakR[PERF_PARTS];
	volatile unsigned	 m_nCorePolyLimitHold[PERF_PARTS];
	volatile u64		 m_nMasterFPCR;

private:
	volatile unsigned	 m_nJobSeq;
	volatile unsigned	 m_nDoneSeq[PERF_PARTS];
	volatile boolean	 m_bStop;
	volatile boolean	 m_bWorkerReady[PERF_PARTS];

	TPartEvt		 m_EvtQ[PERF_PARTS][EVT_QUEUE_SIZE];
	volatile unsigned	 m_nQHead[PERF_PARTS];
	volatile unsigned	 m_nQTail[PERF_PARTS];
	unsigned		 m_nShedCooldown[PERF_PARTS];
	unsigned		 m_nCalmBlocks[PERF_PARTS];
};

class CInfeKtI2S
{
public:
	CInfeKtI2S (CInterruptSystem *pInterrupt, CPerfWorkers *pWorkers,
		    unsigned nOutSampleRate, unsigned nChunkSize);
	~CInfeKtI2S (void);

	boolean Start (void);
	void StopCleanAligned (void);
	boolean HardwareResync (void);
	unsigned GetAndResetPeakL (void);
	unsigned GetAndResetPeakR (void);
	void SetTDMShift (unsigned nShift) { m_nTDMShift = nShift & 7u; }
	unsigned GetTDMShift (void) const { return m_nTDMShift; }
	void SetOutGainPct (unsigned nPct) { m_fOutGain = (float) (nPct > 100u ? 100u : nPct) * 0.01f; }
	void SetOutCopy4x (boolean bCopy) { m_bOutCopy4x = bCopy; }
	void SetDrums (CDrumEngine *pDrums) { m_pDrums = pDrums; }
	void SetLiveFX (int nDJFilter, unsigned nSpacePct, boolean bClearTail = FALSE);
	void SetLiveBPM (unsigned nBPM) { if (nBPM >= 40u && nBPM <= 240u) m_nLiveBPM = nBPM; }
	void ResetBlockPos (void) { m_nBlockPos = SY_BLOCK; }
	unsigned GetCPUPercent (void) const { return m_nCPUPercent; }

private:
	void InitPCMHardware (void);
	unsigned GetChunk (u32 *pBuffer, unsigned nChunkSize);
	static unsigned TXCompletedHandler (boolean bStatus, u32 *pBuffer,
					    unsigned nChunkSize, void *pParam);

private:
	unsigned	  m_nSampleRate;
	unsigned	  m_nChunkSize;
	CGPIOPin	  m_PCMCLKPin;
	CGPIOPin	  m_PCMFSPin;
	CGPIOPin	  m_PCMDOUTPin;
	CGPIOClock	  m_Clock;
	CDMASoundBuffers  m_TXBuffers;
	CPerfWorkers	 *m_pWorkers;
	CDrumEngine	 *m_pDrums;
	float		  m_OutL[4][SY_BLOCK];
	float		  m_OutR[4][SY_BLOCK];
	unsigned	  m_nBlockPos;
	unsigned	  m_nSeq;
	unsigned	  m_nTDMShift;
	float		  m_fOutGain;
	boolean		  m_bOutCopy4x;
	float		  m_fPrevL;
	float		  m_fPrevR;
	volatile unsigned m_nPeakL;
	volatile unsigned m_nPeakR;
	volatile unsigned m_nCPUPercent;

	// Post-mix DJ Filter (ZDF SVF) & tempo-synced SPACE dub wash
	volatile int      m_nDJFilter;
	volatile unsigned m_nSpacePct;
	volatile unsigned m_nLiveBPM;
	volatile boolean  m_bSpaceClearReq;
	boolean		  m_bDJFltWasOn;
	float		  m_FltIc1L[4];
	float		  m_FltIc2L[4];
	float		  m_FltIc1R[4];
	float		  m_FltIc2R[4];
	float		  m_Flt2Ic1L[4];
	float		  m_Flt2Ic2L[4];
	float		  m_Flt2Ic1R[4];
	float		  m_Flt2Ic2R[4];
	float		  m_fSmoothedG;
	float		 *m_pSpaceBufL;
	float		 *m_pSpaceBufR;
	unsigned	  m_nSpacePos;
	float		  m_fSpaceHpL;
	float		  m_fSpaceHpR;
	float		  m_fSpaceLpL;
	float		  m_fSpaceLpR;
	float		  m_fSpaceTailGain;
};

struct TPerformance
{
	u8		ucUsed;
	char		szName[17];		// 16 chars + NUL
	u16		nBPM;
	TPerfPartUI	Parts[PERF_PARTS];
	u8		Patch[PERF_PARTS][256];
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);
	TShutdownMode Run (void);

public:
	struct TSeqOutCtx { CKernel *pKernel; unsigned nPart; };
	CArpSequencer		&ActiveSeq (void) { return m_Seq[m_UIState.nActivePart & 3u]; }

	void BroadcastMIDI (u8 ucStatus, u8 ucData1, u8 ucData2);
	void SendPartMIDI (unsigned nPart, u8 ucStatus, u8 ucData1, u8 ucData2);
	void BroadcastAllNotesOff (void);
	void SendDINMIDIMsg (u8 ucStatus, u8 ucD1, u8 ucD2);
	void SendUSBMIDIMsg (u8 ucStatus, u8 ucD1, u8 ucD2);
	void SendSeqExtMIDI (u8 ucStatus, u8 ucD1, u8 ucD2, boolean bLogMon = TRUE);
	boolean IsSeqMidiOut (void) const { return m_bSeqMidiOut; }
	u8 GetPartOutMIDICh (unsigned nPart) const;
	static void DrumMIDIOutStub (void *pArg, unsigned nIns, u8 ucAccent);
	void FlushPendingDrumNoteOffs (void);
	void WakeScreen (void);

private:
	void InitPanelGPIO (void);
	void PollI2CEncoders (void);
	void HandleEncoderDelta (int nIndex, int nDelta);
	void ScanPanelMatrix (void);
	void PollDINMIDI (void);
	void PollUSBMIDI (void);
	void DrainUSBMIDI (void);
	void FlushUSBMIDIOut (void);
	void HandleMIDIByte (u8 ucByte);
	void HandleMIDIMessage (u8 ucStatus, u8 ucData1, u8 ucData2, const char *pSource);
	void SendDINMIDINote (boolean bOn, u8 ucNote, u8 ucVelocity);
	void ApplyPatchDefaults (void);
	void LoadBankPatch (unsigned nBank, unsigned nIdx);
	void LoadPartPatch (unsigned nPart, unsigned nBank, unsigned nIdx);
	void SelectActivePart (unsigned nPart);
	void OpenModal (TModalType Type, const char *pTitle, const char *pBody);
	void ExecuteSavePatch (unsigned nDstBank, unsigned nDstSlot);
	void ExecuteCopyBank (unsigned nSrcBank, unsigned nDstBank);
	void ExecuteCopyRange (unsigned nSrcBank, unsigned nDstBank, unsigned nFrom, unsigned nTo);
	void ExecuteRestoreFactory (unsigned nBank, unsigned nIdx);
	void ExecuteClearPatch (unsigned nBank, unsigned nIdx);
	void ExecuteClearBank (unsigned nBank);
	void SetStatusToast (const char *pMsg);
	boolean LoadBanksFromSD (void);
	boolean SaveBanksToSD (const char *pSubMsg);
	boolean LoadPerfsFromSD (void);
	boolean SavePerfsToSD (const char *pSubMsg);
	void InitSeqLibrary (void);
	void InitDefaultUserSeqs (void);
	void ApplySongPatches (const TSong &sg);
	boolean LoadSeqLibFromSD (void);
	boolean SaveSeqLibToSD (void);
	boolean LoadDrumLibFromSD (void);
	boolean SaveDrumLibToSD (void);
	boolean LoadSongFromSD (void);
	boolean SaveSongToSD (void);
	void StopSeqLibPreview (boolean bRestore);
	void ExecuteLoadPerf (unsigned nSlot);
	void ExecuteSavePerf (unsigned nSlot);
	void ExecuteClearPerf (unsigned nSlot);
	void ExecuteCopyPerf (unsigned nSrcSlot, unsigned nDstSlot, unsigned nMask);
	void InitDefaultPerfs (void);
	static const char *GetPerfName (unsigned nIdx, char *pBuf);
	static boolean IsPerfUsed (unsigned nIdx);
	static const TPerfPartUI *GetPerfPart (unsigned nIdx, unsigned nPart);
	static const char *GetPerfPartPatchName (unsigned nIdx, unsigned nPart, char *pBuf);
	boolean LoadPrefsFromSD (void);
	void BuildVelCurveLUT (unsigned nIdx, u8 outLUT[128]);
	void ApplyVelCurve (unsigned nIdx);
	boolean LoadVelCurvesFromSD (void);
	boolean SaveVelCurvesToSD (void);
	boolean LoadMidiLearnFromSD (void);
	boolean SaveMidiLearnToSD (void);
	boolean ApplyMidiLearnCC (u8 ucCh, u8 ucCC, u8 ucVal);
	void ApplyMidiLearnTarget (const TMidiLearnEntry &e, int nMapped);
	int GetMidiLearnCurrentValue (const TMidiLearnEntry &e) const;
	void ApplyMicroTuning (void);
	boolean LoadSCLFromUSB (void);
	void RecordMidiMonEvent (u8 ucStatus, u8 ucData1, u8 ucData2, u8 ucLen, u8 ucSource);
	void UpdateMidiMonStuck (void);
	void ClearMidiMonitor (void);
	CDevice *AcquireUSBDrive (void);
	boolean SaveMidiLogToUSB (void);
	boolean SavePrefsToSD (void);
	void ResyncDAC (void);
	void ApplyBacklight (unsigned nPct);
	void SilenceDACForReboot (void);
	boolean LoadSyxBankFromUSB (unsigned nDstBank);
	boolean InstallEssenceImageToSD (void);
	void BroadcastParam (int nByte, int nVal);
	void BroadcastClock (u8 ucByte);
	void GetEditContext (EEditElemType &outType, int &outIdx) const;
	void ShowToast (const char *pMsg, boolean bWarn = FALSE);
	void ApplyPatchSnapshot (unsigned nPart, const u8 pPatch[256]);
	void ApplyLivePartOffsets (unsigned nPart);
	void ExecuteLiveResetFX (void);
	void ExecuteCopyScope (EClipScope eScope);
	void ExecutePaste (void);
	void ExecuteRecallPatch (void);
	void RecordParamHistory (int nByte, u8 ucOldVal, u8 ucNewVal);

	void OnTouchEvent (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY);
	static void TouchEventStub (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY);
	static void MouseEventStub (TMouseEvent Event, unsigned nButtons, unsigned nPosX, unsigned nPosY, int nWheelMove);
	static void USBMIDIPacketStub (unsigned nCable, u8 *pPacket, unsigned nLength);
	void PumpTransportClock (void);
	static void UITickStub (void *pArg);

private:
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CScreenDevice		m_Screen;
	C2DGraphics		m_Graphics;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CUSBHCIDevice		m_USBHCI;
	CEMMCDevice		m_EMMC;
	boolean			m_bSDReady;
	CRPiTouchScreen		m_TouchScreen;
	CTouchScreenDevice	*m_pTouchDevice;
	CMouseDevice		*m_pMouseDevice;
	CUSBMIDIDevice		*m_pUSBMIDI;

	CPerfWorkers		m_Workers;
	CInfeKtI2S		*m_pSound;
	CArpSequencer		m_Seq[PERF_PARTS];
	TSeqOutCtx		m_SeqOutCtx[PERF_PARTS];
	CDrumEngine		m_Drums;
	CSongEngine		m_Song;
	CEssenceUI		m_UI;
	TUIState		m_UIState;

	CGPIOPin		m_RowPins[4];	// 20, 16, 12, 25
	CGPIOPin		m_ColPins[4];	// 5, 6, 13, 26
	CGPIOPin		m_Pin22;	// Active-LOW left mode LEDs
	CGPIOPin		m_Pin24;	// Key backlight LEDs (GPIO 24)
	CGPIOPin		m_Pin27;	// Active-HIGH MIDI LED
	CI2CMaster		m_I2C;		// I2C1 (GPIO 2/3) encoder controller @ 0x08
	boolean			m_bI2COK;

	boolean			m_bMatrixState[4][4];
	boolean			m_bUIChanged;
	boolean			m_bMidiMonDirty;
	unsigned		m_nLastMidiMonDrawUs;
	boolean			m_bInUITick;

	u8			m_ucRunningStatus;
	u8			m_ucMIDIBuf[2];
	unsigned		m_nMIDIBufIdx;
	unsigned		m_nMIDILedTicks;
	TUSBMIDIPkt		m_USBMIDIRxQ[USB_MIDI_RXQ_SIZE];
	volatile unsigned	m_nUSBMIDIHead;
	volatile unsigned	m_nUSBMIDITail;

	boolean			m_bTouchAvailable;
	boolean			m_bScreenBlanked;
	unsigned		m_nIdleMs;
	unsigned		m_nScreenSaverMin;
	unsigned		m_nModalTimeoutDs;	// 10, 15, 20, 25, 30 deciseconds (1.0..3.0 s)
	unsigned		m_nMasterTuneIdx;	// 0=415, 1=432, 2=440, 3=442, 4=444 Hz
	unsigned		m_nMicroScale;		// 0..11 built-in, 12 = custom .SCL
	unsigned		m_nMicroRoot;		// 0..11 (C..B)
	boolean			m_bHasCustomSCL;
	float			m_CustomSCLCents[128];	// full 128-note offsets loaded from USB:/ .SCL
	char			m_CustomSCLName[24];
	unsigned		m_nTDMShift;
	unsigned		m_nOutGainPct;
	unsigned		m_nBacklightPct;
	unsigned		m_nAngleComp;
	unsigned		m_nKeyLedLevel;
	boolean			m_bOutCopy4x;
	boolean			m_bSoftThru;
	boolean			m_bSeqMidiOut;
	boolean			m_bUSBMIDIOutOK;
	u8			m_USBMIDITxBuf[256];
	unsigned		m_nUSBMIDITxLen;
	unsigned		m_nDrumNoteOffUs[DR_NI];
	boolean			m_bMidiClkOutRunning;
	unsigned		m_nMidiClkOutAccUs;
	boolean			m_bMidiPreventSaver;
	TUILang			m_Lang;
	volatile boolean	m_bRequestReboot;

	u8			*m_pBanks;		// 26 * 128 * 256 bytes (A..Z)
	u8			m_BankUsed[26][128];	// 1 = populated, 0 = empty
	TPerformance		*m_pPerfs;		// 32 Performances (SD:/ESSOSPRF.BIN)
	unsigned		m_nPendingDstBank;
	unsigned		m_nPendingDstSlot;
	unsigned		m_nPendingRangeFrom;
	unsigned		m_nPendingRangeTo;

	// Professional Editing Workflow (v7.5)
	CEditHistory		m_History;
	TEditClipboard		m_Clipboard;
	CCopyDoubleTap		m_CopyTap;
	unsigned		m_nToastTicks;
	unsigned		m_nAutoModalUs;		// >0: auto-close encoder-opened modal after N us
	int			m_nSeqHoldStep;		// -1 = none, 0..63 held step for long-press
	unsigned		m_nSeqHoldUs;
	boolean			m_bSeqHoldOpened;
	int			m_nDrumHoldIns;		// -1 = none, 0..10 held drum inst for long-press
	int			m_nDrumHoldStep;	// -1 = none, 0..63 held drum step for long-press
	unsigned		m_nDrumHoldUs;
	boolean			m_bDrumHoldOpened;
	unsigned		m_nEditClockMs;
	u8			m_NoteAuditionPart;
	boolean			m_bNoteAuditionActive;
	EEditElemType		m_PendingPasteType;
	int			m_PendingPasteIdx;
	u8			m_ShadowPatch[256];	// tracks pre-UI-mutation byte values for Undo history
	u8			m_PartPatch[PERF_PARTS][256];	// true live 256-byte patch per Part
	TPerfPartUI		m_ClipPartMeta;		// source Part metadata for full Part copy in MULTI
	boolean			m_bClipHasPartMeta;
	u8			m_NoteHeld[PERF_PARTS][128];	// exact transposed note sent on NoteOn (0xFF = not held)
	unsigned		m_nMidiMonLastUs;
	unsigned		m_nMidiMonNowMs;
	unsigned		m_nMidiClkLastUs;
	unsigned		m_nMidiClkAvgUs;
	unsigned		m_nMidiClkCount;
	TSeqLibEntry		*m_pSeqLib;
	TSeqLibEntry		m_SeqPreviewBackup;
	TDrumPattern		*m_pDrumLib;
	TDrumPattern		m_DrumPreviewBackup;
	TSong			*m_pSongLib;
	TSong			m_SongPreviewBackup;
	TSong			m_SongClipboard;
	boolean			m_bHasSongClip;
	int			m_nRollFingerID;
	int			m_nFillFingerID;
	int			m_nNudgeFingerID;
	u32			m_TapHistoryUs[4];
	unsigned		m_nTapCount;
	unsigned		m_nLastTransportUs;
	boolean			m_bInTransportPump;
	TMidiLearnSet		m_LearnActive;
	TMidiLearnSet		*m_pLearnLib;
	TMidiLearnSet		m_LearnClipboard;
	boolean			m_bLearnHasClip;
	unsigned		m_nLearnActiveSlot;
	boolean			m_bLearnUIDirty;
	unsigned		m_nLastLearnDrawUs;
	boolean			m_bLearnRstFxPrev;
	boolean			m_bPrevLearnMode;
	unsigned		m_nLearnFlashRemUs;

	static CKernel		*s_pThis;
};

#endif

//
// kernel.cpp - EssenceX Dual-Boot USB Loader v0.4
//
// Safe one-time SD install: you never need to remove the microSD card again!
//
// All filenames use strict 8.3 FAT format (required by Circle CFATFileSystem):
//   USB:/BOOT.IMG     -> updates SD:/kernel8.img (self-update bootloader from USB!)
//   USB:/ESSENCE.IMG  -> loads & chain-boots directly from USB into RAM
//   SD:/ESSENCE.IMG   -> default OS if present on SD
//   SD:/KODAMO.IMG    -> original Kodamo EssenceFM firmware (tap screen in 3s, or fallback)
//
#include "kernel.h"
#include <circle/chainboot.h>
#include <circle/fs/partitionmanager.h>
#include <circle/machineinfo.h>
#include <circle/string.h>
#include <circle/types.h>

#define MAX_KERNEL_SIZE		(16 * 1024 * 1024)	// 16 MB max image
#define MIN_BOOTLOADER_SIZE	(16 * 1024)		// sanity check for BOOT.IMG
#define MAX_BOOTLOADER_SIZE	(4 * 1024 * 1024)
#define READ_CHUNK_SIZE		(64 * 1024)

static const char FromBoot[] = "essboot";

CKernel *CKernel::s_pThis = 0;

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_pTouchDevice (0),
	m_bTouchAvailable (FALSE),
	m_bTouchPressed (FALSE),
	m_nTouchX (0),
	m_nTouchY (0)
{
	s_pThis = this;
	m_ActLED.Blink (3);
}

CKernel::~CKernel (void)
{
	s_pThis = 0;
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	if (bOK)
	{
		bOK = m_Screen.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Serial.Initialize (115200);
	}

	if (bOK)
	{
		CDevice *pTarget = m_DeviceNameService.GetDevice (m_Options.GetLogDevice (), FALSE);
		if (pTarget == 0)
		{
			pTarget = &m_Screen;
		}

		bOK = m_Logger.Initialize (pTarget);
	}

	if (bOK)
	{
		bOK = m_Interrupt.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Timer.Initialize ();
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
		if (!m_EMMC.Initialize ())
		{
			m_Logger.Write (FromBoot, LogWarning, "SD/EMMC init failed");
		}
	}

	if (bOK)
	{
		if (!m_USBHCI.Initialize ())
		{
			m_Logger.Write (FromBoot, LogWarning, "USB HCI init failed");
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
	if (Event == TouchScreenEventFingerDown)
	{
		m_nTouchX = nPosX;
		m_nTouchY = nPosY;
		m_bTouchPressed = TRUE;
	}
}

static boolean FileExistsOnFS (CFATFileSystem *pFS, const char *pFilename)
{
	unsigned h = pFS->FileOpen (pFilename);
	if (h == 0) return FALSE;
	pFS->FileClose (h);
	return TRUE;
}

static void DrawBootMenu (C2DGraphics &G, unsigned nSel, unsigned nSecLeft, unsigned nTotalSec)
{
	const T2DColor colBg     = COLOR2D (10, 14, 20);
	const T2DColor colCard   = COLOR2D (18, 25, 36);
	const T2DColor colBorder = COLOR2D (48, 66, 90);
	const T2DColor colCyan   = COLOR2D (0, 210, 255);
	const T2DColor colAmber  = COLOR2D (255, 180, 0);
	const T2DColor colGreen  = COLOR2D (60, 220, 130);
	const T2DColor colTxt    = COLOR2D (235, 240, 248);
	const T2DColor colDim    = COLOR2D (130, 150, 175);

	G.ClearScreen (colBg);

	// Header
	G.DrawRect (0, 0, 800, 62, COLOR2D (14, 20, 30));
	G.DrawLine (0, 62, 800, 62, colBorder);
	G.DrawText (400, 18, colCyan, "ESSENCEX DUAL-BOOT SELECTOR", C2DGraphics::AlignCenter);

	// Card 0: ESSENCEX (left)
	boolean bSel0 = (nSel == 0);
	G.DrawRect (52, 118, 330, 198, bSel0 ? COLOR2D (24, 34, 48) : colCard);
	G.DrawRectOutline (52, 118, 330, 198, bSel0 ? colAmber : colBorder);
	if (bSel0)
	{
		G.DrawRectOutline (53, 119, 328, 196, colAmber);
		G.DrawRect (52, 118, 330, 6, colAmber);
	}
	G.DrawText (217, 176, bSel0 ? colAmber : colTxt, "ESSENCEX", C2DGraphics::AlignCenter);
	G.DrawText (217, 212, colCyan, "SD:/ESSENCE.IMG", C2DGraphics::AlignCenter);
	G.DrawText (217, 260, bSel0 ? colGreen : colDim, "DEFAULT", C2DGraphics::AlignCenter);

	// Card 1: KODAMO ORIGINAL (right)
	boolean bSel1 = (nSel == 1);
	G.DrawRect (418, 118, 330, 198, bSel1 ? COLOR2D (24, 34, 48) : colCard);
	G.DrawRectOutline (418, 118, 330, 198, bSel1 ? colAmber : colBorder);
	if (bSel1)
	{
		G.DrawRectOutline (419, 119, 328, 196, colAmber);
		G.DrawRect (418, 118, 330, 6, colAmber);
	}
	G.DrawText (583, 176, bSel1 ? colAmber : colTxt, "KODAMO ORIGINAL", C2DGraphics::AlignCenter);
	G.DrawText (583, 212, colGreen, "SD:/KODAMO.IMG", C2DGraphics::AlignCenter);

	// Countdown label & progress bar
	CString msg;
	msg.Format ("Auto-booting %s in %u s...", nSel == 0 ? "ESSENCEX" : "KODAMO ORIGINAL", nSecLeft);
	G.DrawText (400, 356, colTxt, (const char *) msg, C2DGraphics::AlignCenter);

	G.DrawRect (100, 392, 600, 18, COLOR2D (20, 28, 40));
	G.DrawRectOutline (100, 392, 600, 18, colBorder);
	unsigned barW = (nTotalSec > 0) ? ((nSecLeft * 596u) / nTotalSec) : 0u;
	if (barW > 0) G.DrawRect (102, 394, barW, 14, colAmber);

	G.DrawText (400, 434, colDim, "Tap a card to boot immediately", C2DGraphics::AlignCenter);
	G.UpdateDisplay ();
}

static void ListRootFiles (CLogger *pLogger, CFATFileSystem *pFS, const char *pLabel)
{
	TDirentry Entry;
	TFindCurrentEntry Current;
	unsigned nCount = 0;

	pLogger->Write (FromBoot, LogNotice, "%s files:", pLabel);
	for (unsigned bFound = pFS->RootFindFirst (&Entry, &Current);
	     bFound != 0 && nCount < 16;
	     bFound = pFS->RootFindNext (&Entry, &Current))
	{
		pLogger->Write (FromBoot, LogNotice, "  - %s (%u B)", Entry.chTitle, Entry.nSize);
		nCount++;
	}
	if (nCount == 0)
	{
		pLogger->Write (FromBoot, LogNotice, "  (empty)");
	}
}

static boolean CopyFile (CLogger *pLogger,
			 CFATFileSystem *pSrcFS, const char *pSrcName,
			 CFATFileSystem *pDstFS, const char *pDstName,
			 unsigned nMinSize, unsigned nMaxSize)
{
	unsigned hSrc = pSrcFS->FileOpen (pSrcName);
	if (hSrc == 0)
	{
		return FALSE;
	}

	u8 *pBuf = new u8[nMaxSize];
	if (pBuf == 0)
	{
		pSrcFS->FileClose (hSrc);
		pLogger->Write (FromBoot, LogError, "Out of memory reading %s", pSrcName);
		return FALSE;
	}

	unsigned nTotal = 0;
	while (nTotal < nMaxSize)
	{
		unsigned nToRead = READ_CHUNK_SIZE;
		if (nTotal + nToRead > nMaxSize)
		{
			nToRead = nMaxSize - nTotal;
		}
		unsigned nRead = pSrcFS->FileRead (hSrc, pBuf + nTotal, nToRead);
		if (nRead == 0xFFFFFFFF)
		{
			delete[] pBuf;
			pSrcFS->FileClose (hSrc);
			pLogger->Write (FromBoot, LogError, "Read error on %s", pSrcName);
			return FALSE;
		}
		if (nRead == 0)
		{
			break;
		}
		nTotal += nRead;
	}
	pSrcFS->FileClose (hSrc);

	if (nTotal < nMinSize)
	{
		delete[] pBuf;
		pLogger->Write (FromBoot, LogError, "%s too small (%u B), ignoring", pSrcName, nTotal);
		return FALSE;
	}

	pLogger->Write (FromBoot, LogNotice, "Updating SD:/%s from USB:/%s (%u B)...",
			pDstName, pSrcName, nTotal);

	unsigned hDst = pDstFS->FileCreate (pDstName);
	if (hDst == 0)
	{
		delete[] pBuf;
		pLogger->Write (FromBoot, LogError, "Cannot create SD:/%s", pDstName);
		return FALSE;
	}

	unsigned nWrittenTotal = 0;
	while (nWrittenTotal < nTotal)
	{
		unsigned nToWrite = READ_CHUNK_SIZE;
		if (nWrittenTotal + nToWrite > nTotal)
		{
			nToWrite = nTotal - nWrittenTotal;
		}
		unsigned nWritten = pDstFS->FileWrite (hDst, pBuf + nWrittenTotal, nToWrite);
		if (nWritten == 0xFFFFFFFF || nWritten == 0)
		{
			pDstFS->FileClose (hDst);
			delete[] pBuf;
			pLogger->Write (FromBoot, LogError, "Write error on SD:/%s", pDstName);
			return FALSE;
		}
		nWrittenTotal += nWritten;
	}

	pDstFS->FileClose (hDst);
	pDstFS->Synchronize ();
	delete[] pBuf;

	pLogger->Write (FromBoot, LogNotice, "Update OK (%u B written to SD:/%s)!",
			nWrittenTotal, pDstName);
	return TRUE;
}

boolean CKernel::LoadAndChainBoot (CFATFileSystem *pFS, const char *pFilename, const char *pLabel)
{
	unsigned hFile = pFS->FileOpen (pFilename);
	if (hFile == 0)
	{
		return FALSE;
	}

	m_Logger.Write (FromBoot, LogNotice, "Loading %s (%s)...", pLabel, pFilename);

	u8 *pKernelBuffer = new u8[MAX_KERNEL_SIZE];
	if (pKernelBuffer == 0)
	{
		pFS->FileClose (hFile);
		m_Logger.Write (FromBoot, LogError, "Out of memory loading %s", pFilename);
		return FALSE;
	}

	size_t nTotal = 0;
	while (nTotal < MAX_KERNEL_SIZE)
	{
		unsigned nToRead = READ_CHUNK_SIZE;
		if (nTotal + nToRead > MAX_KERNEL_SIZE)
		{
			nToRead = (unsigned) (MAX_KERNEL_SIZE - nTotal);
		}

		unsigned nRead = pFS->FileRead (hFile, pKernelBuffer + nTotal, nToRead);
		if (nRead == 0xFFFFFFFF)
		{
			delete[] pKernelBuffer;
			pFS->FileClose (hFile);
			m_Logger.Write (FromBoot, LogError, "Read error on %s", pFilename);
			return FALSE;
		}
		if (nRead == 0)
		{
			break;
		}

		nTotal += nRead;
	}

	pFS->FileClose (hFile);

	if (nTotal == 0)
	{
		delete[] pKernelBuffer;
		m_Logger.Write (FromBoot, LogError, "%s is empty", pFilename);
		return FALSE;
	}

	m_Logger.Write (FromBoot, LogNotice, "Loaded %u bytes -> chain-booting %s",
			(unsigned) nTotal, pLabel);

	EnableChainBoot (pKernelBuffer, nTotal);
	return TRUE;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromBoot, LogNotice, "========================================");
	m_Logger.Write (FromBoot, LogNotice, "  EssenceX Dual-Boot USB Loader v0.5");
	m_Logger.Write (FromBoot, LogNotice, "  SoC: %s (AArch64)", CMachineInfo::Get ()->GetMachineName ());
	m_Logger.Write (FromBoot, LogNotice, "  Touch: %s", m_bTouchAvailable ? "FT5406 ready" : "not detected");
	m_Logger.Write (FromBoot, LogNotice, "========================================");

	// 1. Parse MBR partitions on SD card (emmc1 -> emmc1-1)
	CPartitionManager SDPartitions (&m_EMMC, "emmc1");
	if (!SDPartitions.Initialize ())
	{
		m_Logger.Write (FromBoot, LogWarning, "SD partition manager failed");
	}

	CDevice *pSD = m_DeviceNameService.GetDevice ("emmc1-1", TRUE);
	if (pSD == 0)
	{
		pSD = m_DeviceNameService.GetDevice ("emmc1", TRUE);
	}

	CFATFileSystem SDFS;
	boolean bSDMounted = FALSE;
	if (pSD != 0)
	{
		bSDMounted = SDFS.Mount (pSD) != 0;
		m_Logger.Write (FromBoot, LogNotice, "SD mount: %s", bSDMounted ? "OK" : "FAILED");
	}
	else
	{
		m_Logger.Write (FromBoot, LogWarning, "SD device not found");
	}

	// 2. Wait up to 1.5s for USB flash drive enumeration
	for (unsigned i = 0; i < 6; i++)
	{
		m_USBHCI.UpdatePlugAndPlay ();
		if (m_DeviceNameService.GetDevice ("umsd1-1", TRUE) != 0
		    || m_DeviceNameService.GetDevice ("umsd1", TRUE) != 0)
		{
			break;
		}
		m_Timer.MsDelay (250);
	}

	CDevice *pUSB = m_DeviceNameService.GetDevice ("umsd1-1", TRUE);
	if (pUSB == 0)
	{
		pUSB = m_DeviceNameService.GetDevice ("umsd1", TRUE);
	}

	if (pUSB != 0)
	{
		CFATFileSystem USBFS;
		if (USBFS.Mount (pUSB))
		{
			m_Logger.Write (FromBoot, LogNotice, "USB mount: OK");

			// 2a. Self-update bootloader: USB:/BOOT.IMG -> SD:/KERNEL8.IMG
			if (bSDMounted)
			{
				if (CopyFile (&m_Logger, &USBFS, "BOOT.IMG", &SDFS, "KERNEL8.IMG",
					      MIN_BOOTLOADER_SIZE, MAX_BOOTLOADER_SIZE))
				{
					m_Logger.Write (FromBoot, LogNotice,
							"Remove USB stick and power cycle to run new bootloader.");
					USBFS.UnMount ();
					SDFS.UnMount ();
					while (1)
					{
						m_Timer.MsDelay (500);
					}
				}
			}

			// 2b. Chain-boot USB:/ESSENCE.IMG directly into RAM
			if (LoadAndChainBoot (&USBFS, "ESSENCE.IMG", "USB:/ESSENCE.IMG"))
			{
				USBFS.UnMount ();
				if (bSDMounted)
				{
					SDFS.UnMount ();
				}
				return ShutdownReboot;
			}

			ListRootFiles (&m_Logger, &USBFS, "USB:/");
			USBFS.UnMount ();
		}
		else
		{
			m_Logger.Write (FromBoot, LogWarning, "USB FAT mount failed (use FAT32 MBR)");
		}
	}

	// 3. Boot from SD card (interactive 10s selector when both images exist, default: EssenceX)
	if (bSDMounted)
	{
		boolean bHasEssence = FileExistsOnFS (&SDFS, "ESSENCE.IMG");
		boolean bHasKodamo  = FileExistsOnFS (&SDFS, "KODAMO.IMG");

		if (bHasEssence && bHasKodamo)
		{
			const unsigned nTotalSec = 10;
			unsigned nSelected = 0; // 0 = EssenceX (default), 1 = Kodamo Original
			C2DGraphics G (m_Screen.GetWidth (), m_Screen.GetHeight (), FALSE);
			boolean bGFX = G.Initialize ();
			m_bTouchPressed = FALSE;

			for (unsigned s = nTotalSec; s > 0; s--)
			{
				if (bGFX) DrawBootMenu (G, nSelected, s, nTotalSec);
				else m_Logger.Write (FromBoot, LogNotice, "Booting %s in %u s (tap left=EssenceX, right=Kodamo)...",
						     nSelected == 0 ? "EssenceX" : "Kodamo", s);

				for (unsigned ms = 0; ms < 1000; ms += 50)
				{
					if (m_bTouchAvailable && m_pTouchDevice != 0)
					{
						m_pTouchDevice->Update ();
					}
					if (m_bTouchPressed)
					{
						m_bTouchPressed = FALSE;
						if (m_nTouchY >= 100 && m_nTouchY <= 336)
						{
							if (m_nTouchX < 400) nSelected = 0;
							else                 nSelected = 1;

							const char *pTarget = (nSelected == 0) ? "ESSENCE.IMG" : "KODAMO.IMG";
							const char *pLbl    = (nSelected == 0) ? "SD:/ESSENCE.IMG" : "SD:/KODAMO.IMG";
							if (LoadAndChainBoot (&SDFS, pTarget, pLbl))
							{
								SDFS.UnMount ();
								return ShutdownReboot;
							}
						}
					}
					m_Timer.MsDelay (50);
				}
			}

			// Timeout after 10s -> boot EssenceX by default
			if (LoadAndChainBoot (&SDFS, "ESSENCE.IMG", "SD:/ESSENCE.IMG"))
			{
				SDFS.UnMount ();
				return ShutdownReboot;
			}
		}

		// Fallback if only one image exists (or EssenceX failed)
		if (bHasEssence && LoadAndChainBoot (&SDFS, "ESSENCE.IMG", "SD:/ESSENCE.IMG"))
		{
			SDFS.UnMount ();
			return ShutdownReboot;
		}
		if (bHasKodamo && LoadAndChainBoot (&SDFS, "KODAMO.IMG", "SD:/KODAMO.IMG"))
		{
			SDFS.UnMount ();
			return ShutdownReboot;
		}

		ListRootFiles (&m_Logger, &SDFS, "SD:/");
		SDFS.UnMount ();
	}

	m_Logger.Write (FromBoot, LogNotice, "No boot image found. Waiting for USB (BOOT.IMG or ESSENCE.IMG)...");

	while (1)
	{
		m_USBHCI.UpdatePlugAndPlay ();
		CDevice *pHotUSB = m_DeviceNameService.GetDevice ("umsd1-1", TRUE);
		if (pHotUSB == 0)
		{
			pHotUSB = m_DeviceNameService.GetDevice ("umsd1", TRUE);
		}
		if (pHotUSB != 0)
		{
			CFATFileSystem USBFS;
			if (USBFS.Mount (pHotUSB))
			{
				if (LoadAndChainBoot (&USBFS, "ESSENCE.IMG", "USB:/ESSENCE.IMG"))
				{
					USBFS.UnMount ();
					return ShutdownReboot;
				}
				USBFS.UnMount ();
			}
		}

		if (m_bTouchAvailable && m_pTouchDevice != 0)
		{
			m_pTouchDevice->Update ();
		}
		m_Timer.MsDelay (250);
	}

	return ShutdownHalt;
}

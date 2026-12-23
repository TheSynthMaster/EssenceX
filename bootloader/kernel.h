//
// kernel.h - EssenceX Bootloader v0.1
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
#include <circle/usb/usbhcidevice.h>
#include <circle/input/rpitouchscreen.h>
#include <circle/input/touchscreen.h>
#include <circle/fs/fat/fatfs.h>
#include <circle/types.h>
#include <SDCard/emmc.h>

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);
	TShutdownMode Run (void);

private:
	boolean LoadAndChainBoot (CFATFileSystem *pFS, const char *pFilename, const char *pLabel);
	void OnTouchEvent (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY);
	static void TouchEventStub (TTouchScreenEvent Event, unsigned nID, unsigned nPosX, unsigned nPosY);

private:
	// Initialization order matters!
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CScreenDevice		m_Screen;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CUSBHCIDevice		m_USBHCI;
	CEMMCDevice		m_EMMC;
	CRPiTouchScreen		m_TouchScreen;
	CTouchScreenDevice	*m_pTouchDevice;

	boolean			m_bTouchAvailable;
	volatile boolean	m_bTouchPressed;
	volatile unsigned	m_nTouchX;
	volatile unsigned	m_nTouchY;
	static CKernel		*s_pThis;
};

#endif

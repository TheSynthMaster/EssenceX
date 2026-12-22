//
// chainboot_bl.cpp - Single-core chainboot override for EssenceX bootloader.
// Needed because libcircle.a is built with ARM_ALLOW_MULTI_CORE for EssenceX,
// while the bootloader itself never starts Cores 1..3.
//
#include <circle/chainboot.h>
#include <circle/synchronize.h>
#include <circle/sysconfig.h>
#include <circle/util.h>

typedef void TKernelStart (void);
typedef void TChainBootStub (const void *, size_t);

static const void *s_pKernelImage = 0;
static size_t s_nKernelSize = 0;

static void ChainBootStub (const void *pKernelImage, size_t nKernelSize) MAXOPT;

#define STUB_MAX_SIZE	0x400
static void ChainBootStub (const void *pKernelImage, size_t nKernelSize)
{
	const u32 *pSrc = (const u32 *) pKernelImage;
	u32 *pDest = (u32 *) MEM_KERNEL_START;

	nKernelSize += sizeof (u32)-1;
	nKernelSize /= sizeof (u32);

	while (nKernelSize--)
	{
		*pDest++ = *pSrc++;
	}

	InvalidateInstructionCache ();
#if AARCH == 32
	FlushBranchTargetCache ();
#endif
	DataSyncBarrier ();
	InstructionSyncBarrier ();

	TKernelStart *pKernelStart = (TKernelStart *) MEM_KERNEL_START;
	(*pKernelStart) ();
}

void EnableChainBoot (const void *pKernelImage, size_t nKernelSize)
{
	s_pKernelImage = pKernelImage;
	s_nKernelSize = nKernelSize;

	void *pStub = (void *) (MEM_KERNEL_START - STUB_MAX_SIZE);
	memcpy (pStub, (const void *) &ChainBootStub, STUB_MAX_SIZE);

	InvalidateInstructionCache ();
#if AARCH == 32
	FlushBranchTargetCache ();
#endif
	DataSyncBarrier ();
	InstructionSyncBarrier ();
}

boolean IsChainBootEnabled (void)
{
	return s_pKernelImage != 0 ? TRUE : FALSE;
}

void DoChainBoot (void)
{
#if AARCH == 64
	asm volatile ("hvc #0");		// return to EL2h mode
#endif

	TChainBootStub *pStub = (TChainBootStub *) (MEM_KERNEL_START - STUB_MAX_SIZE);
	(*pStub) (s_pKernelImage, s_nKernelSize);
}

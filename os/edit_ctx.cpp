//
// edit_ctx.cpp - EssenceX Global Editing Context, Clipboard & Undo/Redo History
//
#include "edit_ctx.h"

// Freestanding helpers (zero libc / Circle dependency)
static void ec_memcpy (void *pDst, const void *pSrc, unsigned n)
{
	ec_u8 *d = (ec_u8 *) pDst;
	const ec_u8 *s = (const ec_u8 *) pSrc;
	for (unsigned i = 0; i < n; i++) d[i] = s[i];
}

static void ec_memset (void *pDst, ec_u8 val, unsigned n)
{
	ec_u8 *d = (ec_u8 *) pDst;
	for (unsigned i = 0; i < n; i++) d[i] = val;
}

static int ec_memcmp (const void *pA, const void *pB, unsigned n)
{
	const ec_u8 *a = (const ec_u8 *) pA;
	const ec_u8 *b = (const ec_u8 *) pB;
	for (unsigned i = 0; i < n; i++)
	{
		if (a[i] != b[i]) return (int) a[i] - (int) b[i];
	}
	return 0;
}

static unsigned ec_append (char *pBuf, unsigned nPos, unsigned nMax, const char *pStr)
{
	if (!pBuf || !pStr || nMax == 0) return nPos;
	while (nPos + 1 < nMax && *pStr != '\0')
	{
		pBuf[nPos++] = *pStr++;
	}
	pBuf[nPos] = '\0';
	return nPos;
}

static unsigned ec_append_u (char *pBuf, unsigned nPos, unsigned nMax, unsigned v)
{
	char tmp[12];
	unsigned n = 0;
	if (v == 0) tmp[n++] = '0';
	else { while (v > 0 && n < 11) { tmp[n++] = (char) ('0' + (v % 10)); v /= 10; } }
	while (n > 0 && nPos + 1 < nMax) pBuf[nPos++] = tmp[--n];
	if (nPos < nMax) pBuf[nPos] = '\0';
	return nPos;
}

#define memcpy ec_memcpy
#define memset ec_memset
#define memcmp ec_memcmp

// ============================================================================
// Verified Virus/InfeKt Patch Byte Slices (matches synth.c & ui.cpp)
// ============================================================================
static const ec_u8 s_Osc1Bytes[]  = { 17, 18, 19, 20, 21 };
static const ec_u8 s_Osc2Bytes[]  = { 22, 23, 24, 25, 26, 27, 28, 29, 30 };
static const ec_u8 s_OscMixBytes[]= { 33, 34, 35, 36, 37, 38 };
static const ec_u8 s_Filt1Bytes[] = { 40, 42, 44, 46, 51 };
static const ec_u8 s_Filt2Bytes[] = { 41, 43, 45, 47, 48, 52, 53 };
static const ec_u8 s_AmpEnvBytes[]= { 59, 60, 61, 62, 63 };
static const ec_u8 s_FltEnvBytes[]= { 54, 55, 56, 57, 58 };
static const ec_u8 s_Lfo1Bytes[]  = { 67, 68, 69, 70, 71, 72, 73, 74, 207, 208 };
static const ec_u8 s_Lfo2Bytes[]  = { 79, 80, 81, 82, 83, 84, 85, 86, 209, 210 };
static const ec_u8 s_Lfo3Bytes[]  = { 135, 136, 137, 138, 139, 140 };
static const ec_u8 s_FxDrsBytes[] = { 112, 113, 114, 115, 116, 117, 118, 119 };
static const ec_u8 s_FxChoBytes[] = { 105, 106, 107, 108, 109, 110, 111 };
static const ec_u8 s_FxPhdBytes[] = { 212, 213, 214, 215, 216, 217, 36 };
static const ec_u8 s_ArpBytes[]   = { 129, 130, 131, 132, 133, 134, 144 };

// Mod Matrix (9 assignments sharing slot 2 & 3 source bytes)
struct TModSlice { ec_u8 src; ec_u8 dst; ec_u8 amt; };
static const TModSlice s_ModSlices[9] = {
	{ 192, 193, 194 }, { 195, 196, 197 }, { 195, 198, 199 },
	{ 200, 201, 202 }, { 200, 203, 204 }, { 200, 205, 206 },
	{ 231, 232, 233 }, { 234, 235, 236 }, { 237, 238, 239 }
};

static void SafeCopyStr (char *pDst, const char *pSrc, unsigned nMax)
{
	if (!pDst || nMax == 0) return;
	if (!pSrc) { pDst[0] = '\0'; return; }
	unsigned i = 0;
	while (i + 1 < nMax && pSrc[i] != '\0')
	{
		pDst[i] = pSrc[i];
		i++;
	}
	pDst[i] = '\0';
}

static unsigned CopyByteList (ec_u8 pDst[256], const ec_u8 pSrc[256],
			      const ec_u8 *pList, unsigned nCount)
{
	for (unsigned i = 0; i < nCount; i++)
	{
		pDst[pList[i]] = pSrc[pList[i]];
	}
	return nCount;
}

static unsigned CopyByteListMapped (ec_u8 pDst[256], const ec_u8 pSrc[256],
				    const ec_u8 *pSrcList, const ec_u8 *pDstList, unsigned nCount)
{
	for (unsigned i = 0; i < nCount; i++)
	{
		pDst[pDstList[i]] = pSrc[pSrcList[i]];
	}
	return nCount;
}

// ============================================================================
// Primary Parameter Registry (DECK & INC)
// ============================================================================
bool EditGetPrimaryParam (EEditElemType eType, int nInstance, TPrimaryParamDef &outDef)
{
	memset (&outDef, 0, sizeof (outDef));
	outDef.eType = eType;
	outDef.nInstance = nInstance;
	outDef.ucMin = 0;
	outDef.ucMax = 127;
	outDef.ucStep = 2;
	outDef.eKind = EP_CONTINUOUS;

	switch (eType)
	{
	case EE_OSC:
		if (nInstance == 0) { outDef.ucByte = 17; outDef.pElemName = "OSC 1";  outDef.pParamName = "SHAPE";   return true; }
		if (nInstance == 1) { outDef.ucByte = 22; outDef.pElemName = "OSC 2";  outDef.pParamName = "SHAPE";   return true; }
		outDef.nInstance = 2; outDef.ucByte = 33; outDef.pElemName = "MIX/FM"; outDef.pParamName = "OSC BAL"; return true;

	case EE_FILTER:
		if (nInstance == 0) { outDef.ucByte = 40; outDef.pElemName = "FILT 1"; outDef.pParamName = "CUTOFF";  return true; }
		outDef.nInstance = 1; outDef.ucByte = 41; outDef.pElemName = "FILT 2"; outDef.pParamName = "CUT OFS"; return true;

	case EE_ENV:
		if (nInstance == 0) { outDef.ucByte = 59; outDef.pElemName = "AMP ENV"; outDef.pParamName = "ATTACK"; return true; }
		outDef.nInstance = 1; outDef.ucByte = 54; outDef.pElemName = "FLT ENV"; outDef.pParamName = "ATTACK"; return true;

	case EE_LFO:
		if (nInstance == 0) { outDef.ucByte = 67;  outDef.pElemName = "LFO 1"; outDef.pParamName = "RATE"; return true; }
		if (nInstance == 1) { outDef.ucByte = 79;  outDef.pElemName = "LFO 2"; outDef.pParamName = "RATE"; return true; }
		outDef.nInstance = 2; outDef.ucByte = 135; outDef.pElemName = "LFO 3"; outDef.pParamName = "RATE"; return true;

	case EE_MOD_SLOT:
	{
		int s = nInstance;
		if (s < 0) s = 0;
		if (s > 8) s = 8;
		static const char *const s_SlotNames[9] = {
			"MOD 1","MOD 2A","MOD 2B","MOD 3A","MOD 3B","MOD 3C","MOD 4","MOD 5","MOD 6"
		};
		outDef.nInstance = s;
		outDef.ucByte = s_ModSlices[s].amt;
		outDef.pElemName = s_SlotNames[s];
		outDef.pParamName = "AMOUNT";
		return true;
	}

	case EE_FX:
		if (nInstance == 0) { outDef.ucByte = 113; outDef.pElemName = "D/R/S";  outDef.pParamName = "SEND";   return true; }
		if (nInstance == 1) { outDef.ucByte = 105; outDef.pElemName = "CHORUS"; outDef.pParamName = "MIX";    return true; }
		outDef.nInstance = 2; outDef.ucByte = 212; outDef.pElemName = "PHASER"; outDef.pParamName = "PH MIX"; return true;

	case EE_ARP:
		outDef.nInstance = 0;
		outDef.ucByte = 129;
		outDef.ucMin = 0;
		outDef.ucMax = 6;
		outDef.ucStep = 1;
		outDef.eKind = EP_DISCRETE;
		outDef.pElemName = "ARP";
		outDef.pParamName = "MODE";
		return true;

	default:
		return false;
	}
}

const char *EditElemLabel (EEditElemType eType, int nInstance, EClipScope eScope, char *pBuf, unsigned nMax)
{
	if (!pBuf || nMax == 0) return "";
	if (eScope == CS_PAGE)
	{
		switch (eType)
		{
		case EE_PART:     SafeCopyStr (pBuf, "PART", nMax);       return pBuf;
		case EE_OSC:      SafeCopyStr (pBuf, "ALL OSCs", nMax);   return pBuf;
		case EE_FILTER:   SafeCopyStr (pBuf, "FILTERS", nMax);    return pBuf;
		case EE_ENV:      SafeCopyStr (pBuf, "ALL ENVs", nMax);   return pBuf;
		case EE_LFO:      SafeCopyStr (pBuf, "ALL LFOs", nMax);   return pBuf;
		case EE_MOD_SLOT: SafeCopyStr (pBuf, "MOD MATRIX", nMax); return pBuf;
		case EE_FX:       SafeCopyStr (pBuf, "ALL FX", nMax);     return pBuf;
		case EE_ARP:      SafeCopyStr (pBuf, "ARP", nMax);        return pBuf;
		default:          SafeCopyStr (pBuf, "NONE", nMax);       return pBuf;
		}
	}
	switch (eType)
	{
	case EE_PART:
	{
		unsigned pos = ec_append (pBuf, 0, nMax, "PART ");
		ec_append_u (pBuf, pos, nMax, (unsigned) ((nInstance & 3) + 1));
		return pBuf;
	}
	case EE_OSC:
		if (nInstance == 0) SafeCopyStr (pBuf, "OSC 1", nMax);
		else if (nInstance == 1) SafeCopyStr (pBuf, "OSC 2", nMax);
		else SafeCopyStr (pBuf, "OSC MIX", nMax);
		return pBuf;
	case EE_FILTER:
	{
		unsigned pos = ec_append (pBuf, 0, nMax, "FILTER ");
		ec_append_u (pBuf, pos, nMax, (unsigned) ((nInstance & 1) + 1));
		return pBuf;
	}
	case EE_ENV:      SafeCopyStr (pBuf, (nInstance == 0) ? "AMP ENV" : "FILT ENV", nMax); return pBuf;
	case EE_LFO:
	{
		unsigned pos = ec_append (pBuf, 0, nMax, "LFO ");
		ec_append_u (pBuf, pos, nMax, (unsigned) ((nInstance % 3) + 1));
		return pBuf;
	}
	case EE_MOD_SLOT:
	{
		static const char *const s_SlotNames[9] = {
			"MOD SLOT 1","MOD SLOT 2A","MOD SLOT 2B","MOD SLOT 3A","MOD SLOT 3B","MOD SLOT 3C",
			"MOD SLOT 4","MOD SLOT 5","MOD SLOT 6"
		};
		SafeCopyStr (pBuf, s_SlotNames[(nInstance < 0 ? 0 : (nInstance > 8 ? 8 : nInstance))], nMax);
		return pBuf;
	}
	case EE_FX:
		if (nInstance == 0) SafeCopyStr (pBuf, "FX D/R/S", nMax);
		else if (nInstance == 1) SafeCopyStr (pBuf, "FX CHORUS", nMax);
		else SafeCopyStr (pBuf, "FX PHASER", nMax);
		return pBuf;
	case EE_ARP:      SafeCopyStr (pBuf, "ARP", nMax); return pBuf;
	default:          SafeCopyStr (pBuf, "NONE", nMax); return pBuf;
	}
}

// ============================================================================
// Typed Internal Clipboard
// ============================================================================
static unsigned SliceByteCount (EEditElemType eType, int nInstance, EClipScope eScope)
{
	if (eScope == CS_PAGE)
	{
		switch (eType)
		{
		case EE_PART:     return 256;
		case EE_OSC:      return sizeof (s_Osc1Bytes) + sizeof (s_Osc2Bytes) + sizeof (s_OscMixBytes);
		case EE_FILTER:   return sizeof (s_Filt1Bytes) + sizeof (s_Filt2Bytes);
		case EE_ENV:      return sizeof (s_AmpEnvBytes) + sizeof (s_FltEnvBytes);
		case EE_LFO:      return sizeof (s_Lfo1Bytes) + sizeof (s_Lfo2Bytes) + sizeof (s_Lfo3Bytes);
		case EE_MOD_SLOT: return 9 * 3;
		case EE_FX:       return sizeof (s_FxDrsBytes) + sizeof (s_FxChoBytes) + sizeof (s_FxPhdBytes);
		case EE_ARP:      return sizeof (s_ArpBytes);
		default:          return 0;
		}
	}
	switch (eType)
	{
	case EE_PART:     return 256;
	case EE_OSC:      return (nInstance == 0) ? sizeof (s_Osc1Bytes) : (nInstance == 1 ? sizeof (s_Osc2Bytes) : sizeof (s_OscMixBytes));
	case EE_FILTER:   return (nInstance == 0) ? sizeof (s_Filt1Bytes) : sizeof (s_Filt2Bytes);
	case EE_ENV:      return (nInstance == 0) ? sizeof (s_AmpEnvBytes) : sizeof (s_FltEnvBytes);
	case EE_LFO:      return (nInstance == 0) ? sizeof (s_Lfo1Bytes) : (nInstance == 1 ? sizeof (s_Lfo2Bytes) : sizeof (s_Lfo3Bytes));
	case EE_MOD_SLOT: return 3;
	case EE_FX:       return (nInstance == 0) ? sizeof (s_FxDrsBytes) : (nInstance == 1 ? sizeof (s_FxChoBytes) : sizeof (s_FxPhdBytes));
	case EE_ARP:      return sizeof (s_ArpBytes);
	default:          return 0;
	}
}

bool EditClipboardCopy (TEditClipboard &Clip, EEditElemType eType, int nInstance,
			EClipScope eScope, unsigned nPart, const ec_u8 pSrcPatch[256])
{
	if (!pSrcPatch || eType == EE_NONE || eType == EE_SEQ || eScope == CS_EMPTY)
		return false;

	unsigned cnt = SliceByteCount (eType, nInstance, eScope);
	if (cnt == 0) return false;

	Clip.eScope = (eType == EE_PART) ? CS_PAGE : eScope;
	Clip.eType = eType;
	Clip.nSrcPart = nPart & 3u;
	Clip.nSrcIdx = (unsigned) (nInstance < 0 ? 0 : nInstance);
	Clip.nByteCount = cnt;
	memcpy (Clip.Data, pSrcPatch, 256);

	char name[28];
	EditElemLabel (eType, nInstance, Clip.eScope, name, sizeof (name));
	if (eType == EE_PART)
	{
		unsigned pos = ec_append (Clip.Label, 0, sizeof (Clip.Label), "PART ");
		ec_append_u (Clip.Label, pos, sizeof (Clip.Label), (nPart & 3u) + 1);
	}
	else
	{
		unsigned pos = ec_append (Clip.Label, 0, sizeof (Clip.Label), name);
		pos = ec_append (Clip.Label, pos, sizeof (Clip.Label), " - PART ");
		ec_append_u (Clip.Label, pos, sizeof (Clip.Label), (nPart & 3u) + 1);
	}
	return true;
}

bool EditClipboardCompatible (const TEditClipboard &Clip, EEditElemType eDstType,
			      int nDstInstance, EClipScope eDstScope)
{
	(void) eDstScope;
	if (Clip.eScope == CS_EMPTY || Clip.eType == EE_NONE || eDstType == EE_NONE)
		return false;
	if (Clip.eType != eDstType)
		return false;

	// Cross-instance paste allowed only for matching-structure pairs
	if (Clip.eScope == CS_ELEMENT)
	{
		if (eDstType == EE_OSC)
		{
			// Allow OSC 1 <-> OSC 2, but not MIX <-> OSC1/2
			bool srcMix = (Clip.nSrcIdx == 2);
			bool dstMix = (nDstInstance == 2);
			return (srcMix == dstMix);
		}
		if (eDstType == EE_FX)
		{
			return ((int) Clip.nSrcIdx == nDstInstance);
		}
	}
	return true;
}

bool EditClipboardPaste (const TEditClipboard &Clip, EEditElemType eDstType,
			 int nDstInstance, ec_u8 pDstPatch[256], unsigned *pOutBytesCopied)
{
	if (!pDstPatch || !EditClipboardCompatible (Clip, eDstType, nDstInstance, Clip.eScope))
		return false;

	unsigned n = 0;

	if (Clip.eScope == CS_PAGE)
	{
		switch (eDstType)
		{
		case EE_PART:
			memcpy (pDstPatch, Clip.Data, 256);
			n = 256;
			break;
		case EE_OSC:
			n += CopyByteList (pDstPatch, Clip.Data, s_Osc1Bytes, sizeof (s_Osc1Bytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_Osc2Bytes, sizeof (s_Osc2Bytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_OscMixBytes, sizeof (s_OscMixBytes));
			break;
		case EE_FILTER:
			n += CopyByteList (pDstPatch, Clip.Data, s_Filt1Bytes, sizeof (s_Filt1Bytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_Filt2Bytes, sizeof (s_Filt2Bytes));
			break;
		case EE_ENV:
			n += CopyByteList (pDstPatch, Clip.Data, s_AmpEnvBytes, sizeof (s_AmpEnvBytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_FltEnvBytes, sizeof (s_FltEnvBytes));
			break;
		case EE_LFO:
			n += CopyByteList (pDstPatch, Clip.Data, s_Lfo1Bytes, sizeof (s_Lfo1Bytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_Lfo2Bytes, sizeof (s_Lfo2Bytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_Lfo3Bytes, sizeof (s_Lfo3Bytes));
			break;
		case EE_MOD_SLOT:
			for (unsigned s = 0; s < 9; s++)
			{
				pDstPatch[s_ModSlices[s].src] = Clip.Data[s_ModSlices[s].src];
				pDstPatch[s_ModSlices[s].dst] = Clip.Data[s_ModSlices[s].dst];
				pDstPatch[s_ModSlices[s].amt] = Clip.Data[s_ModSlices[s].amt];
				n += 3;
			}
			break;
		case EE_FX:
			n += CopyByteList (pDstPatch, Clip.Data, s_FxDrsBytes, sizeof (s_FxDrsBytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_FxChoBytes, sizeof (s_FxChoBytes));
			n += CopyByteList (pDstPatch, Clip.Data, s_FxPhdBytes, sizeof (s_FxPhdBytes));
			break;
		case EE_ARP:
			n += CopyByteList (pDstPatch, Clip.Data, s_ArpBytes, sizeof (s_ArpBytes));
			break;
		default:
			return false;
		}
	}
	else // CS_ELEMENT
	{
		switch (eDstType)
		{
		case EE_OSC:
			if (nDstInstance == 2)
			{
				n = CopyByteList (pDstPatch, Clip.Data, s_OscMixBytes, sizeof (s_OscMixBytes));
			}
			else
			{
				const ec_u8 *pS = (Clip.nSrcIdx == 0) ? s_Osc1Bytes : s_Osc2Bytes;
				const ec_u8 *pD = (nDstInstance == 0) ? s_Osc1Bytes : s_Osc2Bytes;
				n = CopyByteListMapped (pDstPatch, Clip.Data, pS, pD, 5); // shape, pw, wave, semi, keytrk
			}
			break;

		case EE_FILTER:
			if (Clip.nSrcIdx == 0 && nDstInstance == 0)
				n = CopyByteList (pDstPatch, Clip.Data, s_Filt1Bytes, sizeof (s_Filt1Bytes));
			else if (Clip.nSrcIdx == 1 && nDstInstance == 1)
				n = CopyByteList (pDstPatch, Clip.Data, s_Filt2Bytes, sizeof (s_Filt2Bytes));
			else
			{
				// Map common filter core params (cut, res, env, keytrk, mode)
				const ec_u8 *pS = (Clip.nSrcIdx == 0) ? s_Filt1Bytes : s_Filt2Bytes;
				const ec_u8 *pD = (nDstInstance == 0) ? s_Filt1Bytes : s_Filt2Bytes;
				n = CopyByteListMapped (pDstPatch, Clip.Data, pS, pD, 4);
				ec_u8 sMode = (Clip.nSrcIdx == 0) ? 51 : 52;
				ec_u8 dMode = (nDstInstance == 0) ? 51 : 52;
				pDstPatch[dMode] = Clip.Data[sMode];
				n++;
			}
			break;

		case EE_ENV:
		{
			const ec_u8 *pS = (Clip.nSrcIdx == 0) ? s_AmpEnvBytes : s_FltEnvBytes;
			const ec_u8 *pD = (nDstInstance == 0) ? s_AmpEnvBytes : s_FltEnvBytes;
			n = CopyByteListMapped (pDstPatch, Clip.Data, pS, pD, 5);
			break;
		}

		case EE_LFO:
		{
			const ec_u8 *pS = (Clip.nSrcIdx == 0) ? s_Lfo1Bytes : (Clip.nSrcIdx == 1 ? s_Lfo2Bytes : s_Lfo3Bytes);
			const ec_u8 *pD = (nDstInstance == 0) ? s_Lfo1Bytes : (nDstInstance == 1 ? s_Lfo2Bytes : s_Lfo3Bytes);
			unsigned cnt = (Clip.nSrcIdx == 2 || nDstInstance == 2) ? 6u : sizeof (s_Lfo1Bytes);
			n = CopyByteListMapped (pDstPatch, Clip.Data, pS, pD, cnt);
			break;
		}

		case EE_MOD_SLOT:
		{
			unsigned si = (Clip.nSrcIdx > 8) ? 8 : Clip.nSrcIdx;
			unsigned di = (nDstInstance < 0) ? 0 : (nDstInstance > 8 ? 8 : (unsigned) nDstInstance);
			ec_u8 srcVal = Clip.Data[s_ModSlices[si].src];
			ec_u8 dstVal = Clip.Data[s_ModSlices[si].dst];
			ec_u8 amtVal = Clip.Data[s_ModSlices[si].amt];
			// Validate modulation source/destination ranges before writing!
			if (srcVal > 22) srcVal = 0;
			if (dstVal > 119) dstVal = 0;
			if (amtVal > 127) amtVal = 64;
			pDstPatch[s_ModSlices[di].src] = srcVal;
			pDstPatch[s_ModSlices[di].dst] = dstVal;
			pDstPatch[s_ModSlices[di].amt] = amtVal;
			n = 3;
			break;
		}

		case EE_FX:
			if (nDstInstance == 0)      n = CopyByteList (pDstPatch, Clip.Data, s_FxDrsBytes, sizeof (s_FxDrsBytes));
			else if (nDstInstance == 1) n = CopyByteList (pDstPatch, Clip.Data, s_FxChoBytes, sizeof (s_FxChoBytes));
			else                        n = CopyByteList (pDstPatch, Clip.Data, s_FxPhdBytes, sizeof (s_FxPhdBytes));
			break;

		case EE_ARP:
			n = CopyByteList (pDstPatch, Clip.Data, s_ArpBytes, sizeof (s_ArpBytes));
			break;

		default:
			return false;
		}
	}

	if (pOutBytesCopied) *pOutBytesCopied = n;
	return (n > 0);
}

void EditFormatPastePrompt (const TEditClipboard &Clip, EEditElemType eDstType,
			    int nDstInstance, unsigned nDstPart, char *pOut, unsigned nMax)
{
	if (!pOut || nMax == 0) return;
	if (Clip.eType == EE_PART)
	{
		unsigned pos = ec_append (pOut, 0, nMax, "REPLACE PART ");
		pos = ec_append_u (pOut, pos, nMax, (nDstPart & 3u) + 1);
		pos = ec_append (pOut, pos, nMax, " WITH PART ");
		pos = ec_append_u (pOut, pos, nMax, (Clip.nSrcPart & 3u) + 1);
		ec_append (pOut, pos, nMax, "?");
		return;
	}
	char srcLbl[24], dstLbl[24];
	EditElemLabel (Clip.eType, (int) Clip.nSrcIdx, Clip.eScope, srcLbl, sizeof (srcLbl));
	EditElemLabel (eDstType, nDstInstance, Clip.eScope, dstLbl, sizeof (dstLbl));
	if (Clip.eScope == CS_PAGE)
	{
		unsigned pos = ec_append (pOut, 0, nMax, "PASTE ");
		pos = ec_append (pOut, pos, nMax, srcLbl);
		pos = ec_append (pOut, pos, nMax, " TO PART ");
		pos = ec_append_u (pOut, pos, nMax, (nDstPart & 3u) + 1);
		ec_append (pOut, pos, nMax, "?");
	}
	else
	{
		unsigned pos = ec_append (pOut, 0, nMax, "PASTE ");
		pos = ec_append (pOut, pos, nMax, srcLbl);
		pos = ec_append (pOut, pos, nMax, " TO ");
		pos = ec_append (pOut, pos, nMax, dstLbl);
		pos = ec_append (pOut, pos, nMax, " (P");
		pos = ec_append_u (pOut, pos, nMax, (nDstPart & 3u) + 1);
		ec_append (pOut, pos, nMax, ")?");
	}
}

// ============================================================================
// Global Multi-Level Undo / Redo History
// ============================================================================
CEditHistory::CEditHistory ()
:	m_nCount (0),
	m_nCursor (0)
{
}

void CEditHistory::Clear ()
{
	m_nCount = 0;
	m_nCursor = 0;
}

void CEditHistory::Push (unsigned nPart, const ec_u8 pBefore[256], const ec_u8 pAfter[256],
			 const char *pLabel, ec_u32 nNowMs, int nGroupKey)
{
	if (!pBefore || !pAfter) return;
	if (memcmp (pBefore, pAfter, 256) == 0) return; // no actual change

	// Group continuous encoder edits on the same part & parameter within 600 ms
	if (nGroupKey >= 0 && m_nCursor > 0)
	{
		TEditHistoryEntry &top = m_Entries[m_nCursor - 1];
		if (top.nPart == (nPart & 3u) &&
		    top.nGroupKey == nGroupKey &&
		    (nNowMs - top.nTimestampMs) <= 600u)
		{
			memcpy (top.After, pAfter, 256);
			top.nTimestampMs = nNowMs;
			return;
		}
	}

	// New edit after Undo invalidates the Redo branch
	m_nCount = m_nCursor;

	// If full, drop oldest entry
	if (m_nCursor >= EDIT_HISTORY_MAX)
	{
		for (unsigned i = 1; i < EDIT_HISTORY_MAX; i++)
		{
			m_Entries[i - 1] = m_Entries[i];
		}
		m_nCursor = EDIT_HISTORY_MAX - 1;
		m_nCount = EDIT_HISTORY_MAX - 1;
	}

	TEditHistoryEntry &e = m_Entries[m_nCursor];
	e.nPart = nPart & 3u;
	memcpy (e.Before, pBefore, 256);
	memcpy (e.After, pAfter, 256);
	SafeCopyStr (e.Label, pLabel ? pLabel : "EDIT", sizeof (e.Label));
	e.nTimestampMs = nNowMs;
	e.nGroupKey = nGroupKey;

	m_nCursor++;
	m_nCount = m_nCursor;
}

const TEditHistoryEntry *CEditHistory::Undo ()
{
	if (!CanUndo ()) return 0;
	m_nCursor--;
	return &m_Entries[m_nCursor];
}

const TEditHistoryEntry *CEditHistory::Redo ()
{
	if (!CanRedo ()) return 0;
	const TEditHistoryEntry *p = &m_Entries[m_nCursor];
	m_nCursor++;
	return p;
}

// ============================================================================
// COPY Short / Double-Press Detector (300 ms window)
// ============================================================================
CCopyDoubleTap::CCopyDoubleTap ()
:	m_bPending (false),
	m_nFirstPressMs (0)
{
}

void CCopyDoubleTap::Reset ()
{
	m_bPending = false;
	m_nFirstPressMs = 0;
}

int CCopyDoubleTap::OnPress (ec_u32 nNowMs)
{
	if (m_bPending && (nNowMs - m_nFirstPressMs) <= 300u)
	{
		m_bPending = false;
		return 2; // Double tap!
	}
	m_bPending = true;
	m_nFirstPressMs = nNowMs;
	return 0; // Wait to see if a second press arrives within 300 ms
}

int CCopyDoubleTap::Poll (ec_u32 nNowMs)
{
	if (m_bPending && (nNowMs - m_nFirstPressMs) > 300u)
	{
		m_bPending = false;
		return 1; // Single tap confirmed!
	}
	return 0;
}

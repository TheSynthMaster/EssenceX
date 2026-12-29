//
// ui.cpp - EssenceX v3.0 (Virus TI-inspired UI, 800x480 native)
//          Persistent PART 1..4 selector + Contextual 6-Encoder Strip [1]..[6]
//
#include "ui.h"
#include "help.h"
#include <circle/string.h>
#include <circle/util.h>

// ============================================================================
// Virus TI / Virus C Color Palette (Matte Graphite + Electric Cyan)
// ============================================================================
// Dynamic angle-compensated surface palette (0..6, mirrors Kodamo viewing angle comp)
static T2DColor s_ColBG       = COLOR2D ( 11,  14,  18);
static T2DColor s_ColHdrBG    = COLOR2D ( 16,  21,  28);
static T2DColor s_ColCardBG   = COLOR2D ( 20,  25,  32);
static T2DColor s_ColCardSel  = COLOR2D ( 24,  34,  48);
static T2DColor s_ColStripBG  = COLOR2D ( 13,  18,  25);
static T2DColor s_ColBorder   = COLOR2D ( 38,  48,  61);
static T2DColor s_ColTxtDim   = COLOR2D (128, 146, 168);
static T2DColor s_ColTabBG    = COLOR2D (  9,  12,  16);

static void UpdateAnglePalette (unsigned nLevel)
{
	if (nLevel > 6u) nLevel = 6u;
	// Progressive lift of dark surfaces, borders, and dim text for steep viewing angles
	int b = (int) nLevel * 10;	// 0..60 luminance boost on dark surfaces
	int d = (int) nLevel * 12;	// 0..72 boost on borders & secondary text
	auto clamp = [] (int v) -> unsigned { return (unsigned) (v < 0 ? 0 : (v > 255 ? 255 : v)); };
	s_ColBG      = COLOR2D (clamp ( 11 + b),     clamp ( 14 + b),     clamp ( 18 + b));
	s_ColHdrBG   = COLOR2D (clamp ( 16 + b),     clamp ( 21 + b),     clamp ( 28 + b));
	s_ColCardBG  = COLOR2D (clamp ( 20 + b),     clamp ( 25 + b),     clamp ( 32 + b));
	s_ColCardSel = COLOR2D (clamp ( 24 + b),     clamp ( 34 + b),     clamp ( 48 + b));
	s_ColStripBG = COLOR2D (clamp ( 13 + b),     clamp ( 18 + b),     clamp ( 25 + b));
	s_ColBorder  = COLOR2D (clamp ( 38 + d),     clamp ( 48 + d),     clamp ( 61 + d));
	s_ColTxtDim  = COLOR2D (clamp (128 + d),     clamp (146 + d),     clamp (168 + d));
	s_ColTabBG   = COLOR2D (clamp (  9 + b),     clamp ( 12 + b),     clamp ( 16 + b));
}

#define COL_BG		s_ColBG		// Deep matte black-graphite (angle-compensated)
#define COL_HDR_BG	s_ColHdrBG	// Metallic header bar
#define COL_CARD_BG	s_ColCardBG	// Panel card fill
#define COL_CARD_SEL	s_ColCardSel	// Selected card tint
#define COL_STRIP_BG	s_ColStripBG	// 6-encoder strip background
#define COL_BORDER	s_ColBorder	// Crisp 1px panel border
#define COL_BORDER_SEL	COLOR2D (  0, 212, 255)	// Electric cyan active border
#define COL_CYAN	COLOR2D (  0, 212, 255)	// Primary accent
#define COL_CYAN_DIM	COLOR2D (  0,  96, 128)	// Secondary cyan fill
#define COL_BLUE_DARK	COLOR2D ( 10,  46,  66)	// Highlighted button dark fill
#define COL_GREEN	COLOR2D ( 34, 229, 122)	// Active part / signal OK
#define COL_RED		COLOR2D (255,  59,  78)	// REC / warning / negative
#define COL_AMBER	COLOR2D (255, 176,  32)	// SOLO / highlight
#define COL_TXT		COLOR2D (238, 244, 250)	// Crisp primary white
#define COL_TXT_DIM	s_ColTxtDim	// Secondary muted silver
#define COL_TAB_BG	s_ColTabBG	// Bottom nav rail
#define COL_BLACK	COLOR2D (  0,   0,   0)	// Pure black for high-contrast text on Amber
#define COL_PART_BG	COLOR2D ( 17,  21,  27)	// Unselected MULTI strip
#define COL_PART_SEL_BG	COLOR2D ( 38,  48,  64)	// Selected MULTI strip (distinctly lighter!)

#define T(k) I18nT (State.Lang, (k))

static const char *const s_FltModes[4]  = { "LP", "HP", "BP", "BS" };
static const char *const s_Flt1Modes[8] = { "LP", "HP", "BP", "BS", "ATT", "AN2", "BYP", "AN4" };
static const char *const s_FltRout[4]   = { "SER4", "SER6", "PAR4", "SPLT" };
static const char *const s_O3Modes[8]   = { "OFF", "SIN", "SAW", "PLS", "TRI", "SQR", "NOIS", "SUB" };
static const char *const s_SatNames[15] = { "OFF", "LIGHT", "SOFT", "MID", "WARM", "HARD", "FOLD", "RECT", "DIGI", "SHP9", "SH10", "SH11", "SH12", "SH13", "SH14" };
static const char *const s_KeyModes[4]  = { "POLY", "MONO1", "MONO2", "LEGAT" };
static const char *const s_ClkDivs[17]  = { "FREE", "4/1", "2/1", "1/1", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64", "2/1D", "1/4D" };
static const char *const s_LfoShp[6]   = { "SIN", "TRI", "SAW", "SQR", "S&H", "S&G" };
static const char *const s_ArpMode[7]  = { "OFF", "UP", "DN", "U/D", "DNU", "RND", "CHD" };
static const char *const s_DrMode[5]   = { "OFF", "REV", "DLY", "D+R", "SHM" };
static const char *const s_DivNames[5] = { "1/4", "1/2", "1x", "2x", "4x" };

// Badge colors for physical encoders [1]..[6] (Orange, White, Green, Gray, Light Blue, Black)
static const T2DColor s_BadgeCols[6] = {
	COLOR2D (255, 140,   0),	// [1] Orange  (Arancione)
	COLOR2D (245, 245, 245),	// [2] White   (Bianco)
	COLOR2D ( 34, 229, 122),	// [3] Green   (Verde)
	COLOR2D (148, 156, 168),	// [4] Gray    (Grigio)
	COLOR2D (  0, 196, 255),	// [5] Sky     (Azzurro)
	COLOR2D ( 18,  20,  24)		// [6] Black   (Nero)
};

// Verified Virus/InfeKt Mod Matrix slots (synth.c:2798-2799)
struct TModSlotDef
{
	const char *pName;
	u8 ucSrc;
	u8 ucDst;
	u8 ucAmt;
};

static const TModSlotDef s_ModSlots[9] = {
	{ "SLOT 1",  192, 193, 194 },
	{ "SLOT 2A", 195, 196, 197 },
	{ "SLOT 2B", 195, 198, 199 },
	{ "SLOT 3A", 200, 201, 202 },
	{ "SLOT 3B", 200, 203, 204 },
	{ "SLOT 3C", 200, 205, 206 },
	{ "SLOT 4",  231, 232, 233 },
	{ "SLOT 5",  234, 235, 236 },
	{ "SLOT 6",  237, 238, 239 }
};

// ============================================================================
// Contextual 6-Encoder Strip Assignments per Page (verified byte offsets!)
// ============================================================================
static const TKnobDef s_HomeEnc[6] = {
	{ "CUTOFF",   40, 0, 127, FALSE },
	{ "RESO",     42, 0, 127, FALSE },
	{ "OSC BAL",  33, 0, 127, TRUE  },
	{ "FM AMT",   27, 0, 127, FALSE },
	{ "F.ENV",    44, 0, 127, FALSE },
	{ "REV/DLY", 113, 0, 127, FALSE }
};

static const TKnobDef s_Osc1Enc[6] = {
	{ "O1 SHP",   17, 0, 127, FALSE },
	{ "O1 PW",    18, 0, 127, FALSE },
	{ "O1 WAV",   19, 0, 127, FALSE },
	{ "O1 SEM",   20, 0, 127, TRUE  },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_Osc2Enc[6] = {
	{ "O2 SHP",   22, 0, 127, FALSE },
	{ "O2 PW",    23, 0, 127, FALSE },
	{ "O2 DET",   26, 0, 127, FALSE },
	{ "FM AMT",   27, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const char *const s_FmModes[4] = { "POS-TRI", "TRI", "WAVE", "NOISE" };

static const TKnobDef s_OscMixEnc[6] = {
	{ "BAL",      33, 0, 127, TRUE  },
	{ "SUB LVL",  34, 0, 127, FALSE },
	{ "NOISE",    37, 0, 127, FALSE },
	{ "DRIVE",    36, 0, 127, FALSE },
	{ "FM AMT",   27, 0, 127, FALSE },
	{ "FM MODE", 162, 0,   3, FALSE }
};

static const TKnobDef *GetOscKnobs (int nSelOsc)
{
	if (nSelOsc == 1) return s_Osc2Enc;
	if (nSelOsc == 2) return s_OscMixEnc;
	return s_Osc1Enc;
}

static const TKnobDef s_Filt1Enc[6] = {
	{ "F1 CUT",   40, 0, 127, FALSE },
	{ "F1 RES",   42, 0, 127, FALSE },
	{ "F1 ENV",   44, 0, 127, FALSE },
	{ "KEY TRK",  46, 0, 127, TRUE  },
	{ "F1 MODE",  51, 0,   7, FALSE },
	{ "ROUTING",  53, 0,   3, FALSE }
};

static const TKnobDef s_Filt2Enc[6] = {
	{ "F2 CUT",   41, 0, 127, TRUE  },
	{ "F2 RES",   43, 0, 127, FALSE },
	{ "F BAL",    48, 0, 127, TRUE  },
	{ "DRIVE",    36, 0, 127, FALSE },
	{ "F2 MODE",  52, 0,   3, FALSE },
	{ "ROUTING",  53, 0,   3, FALSE }
};

static const TKnobDef s_EnvAmpEnc[6] = {
	{ "A ATK",    59, 0, 127, FALSE },
	{ "A DEC",    60, 0, 127, FALSE },
	{ "A SUS",    61, 0, 127, FALSE },
	{ "A ST",     62, 0, 127, TRUE  },
	{ "A REL",    63, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_EnvFltEnc[6] = {
	{ "F ATK",    54, 0, 127, FALSE },
	{ "F DEC",    55, 0, 127, FALSE },
	{ "F SUS",    56, 0, 127, FALSE },
	{ "F ST",     57, 0, 127, TRUE  },
	{ "F REL",    58, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_Lfo1Enc[6] = {
	{ "L1 RATE",  67, 0, 127, FALSE },
	{ "L1 SHP",   68, 0,   5, FALSE },
	{ "L1 SYM",   71, 0, 127, FALSE },
	{ "L1 AMT",   74, 0, 127, TRUE  },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_Lfo2Enc[6] = {
	{ "L2 RATE",  79, 0, 127, FALSE },
	{ "L2 SHP",   80, 0,   5, FALSE },
	{ "L2 SYM",   83, 0, 127, FALSE },
	{ "L2 AMT",   86, 0, 127, TRUE  },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_Lfo3Enc[6] = {
	{ "L3 RATE", 135, 0, 127, FALSE },
	{ "L3 SHP",  136, 0,   5, FALSE },
	{ "L3 DST",  139, 0, 127, FALSE },
	{ "L3 AMT",  140, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_FxDrsEnc[6] = {
	{ "D/R MOD", 112, 0,   4, FALSE },
	{ "D/R SND", 113, 0, 127, FALSE },
	{ "D/R TIM", 114, 0, 127, FALSE },
	{ "D/R FDB", 115, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_FxChoEnc[6] = {
	{ "CH MIX",  105, 0, 127, FALSE },
	{ "CH RATE", 106, 0, 127, FALSE },
	{ "CH DEP",  107, 0, 127, FALSE },
	{ "CH FDBK", 109, 0, 127, TRUE  },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_FxPhsEnc[6] = {
	{ "PH MIX",  212, 0, 127, FALSE },
	{ "PH RATE", 214, 0, 127, FALSE },
	{ "PH DEP",  215, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef s_FxDrvEnc[6] = {
	{ "DRIVE",    36, 0, 127, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE },
	{ "",          0, 0,   0, FALSE }
};

static const TKnobDef *GetFxKnobs (int nSelFx)
{
	if (nSelFx == 1) return s_FxChoEnc;
	if (nSelFx == 2) return s_FxPhsEnc;
	if (nSelFx == 3) return s_FxDrvEnc;
	return s_FxDrsEnc;
}

static const TKnobDef s_OscExtraL[6] = {
	{ "O1 KF",   21, 0, 127, TRUE  },
	{ "O2 WAVE", 24, 0, 127, FALSE },
	{ "O2 SEMI", 25, 0, 127, TRUE  },
	{ "O2 KF",   31, 0, 127, TRUE  },
	{ "O2 SYNC", 28, 0,   1, FALSE },
	{ "",         0, 0,   0, FALSE }
};
static const TKnobDef s_OscExtraR[6] = {
	{ "FE>PCH",  29, 0, 127, TRUE  },
	{ "FE>FM",   30, 0, 127, TRUE  },
	{ "SUB SHP", 35, 0, 127, FALSE },
	{ "RING",    38, 0, 127, FALSE },
	{ "NZ COL",  39, 0, 127, TRUE  },
	{ "",         0, 0,   0, FALSE }
};
static const TKnobDef s_Osc3Enc[6] = {
	{ "O3 MODE",169, 0,   7, FALSE },
	{ "O3 VOL", 170, 0, 127, FALSE },
	{ "O3 SEMI",171, 0, 127, TRUE  },
	{ "O3 DET", 172, 0, 127, TRUE  },
	{ "",         0, 0,   0, FALSE },
	{ "",         0, 0,   0, FALSE }
};
static const TKnobDef s_FiltAdvEnc[6] = {
	{ "SAT TYP", 49, 0,  14, FALSE },
	{ "F2 ENV",  45, 0, 127, FALSE },
	{ "F2 KF",   47, 0, 127, TRUE  },
	{ "F1 POL", 158, 0,   1, FALSE },
	{ "F2 POL", 159, 0,   1, FALSE },
	{ "BASE",   161, 0, 127, FALSE }
};
static const TKnobDef s_LfoModL[6] = {
	{ "L1 ENV",  69, 0,   1, FALSE },
	{ "L1 MODE", 70, 0,   1, FALSE },
	{ "L1 KF",   72, 0, 127, FALSE },
	{ "L1 TRIG", 73, 0, 127, FALSE },
	{ "L1>O2",   75, 0, 127, TRUE  },
	{ "L1>PW",   76, 0, 127, TRUE  }
};
static const TKnobDef s_LfoModR[6] = {
	{ "L2 ENV",  81, 0,   1, FALSE },
	{ "L2 MODE", 82, 0,   1, FALSE },
	{ "L2 KF",   84, 0, 127, FALSE },
	{ "L2 TRIG", 85, 0, 127, FALSE },
	{ "L2>FM",   87, 0, 127, TRUE  },
	{ "L2>C1",   88, 0, 127, TRUE  }
};
static const TKnobDef s_LfoClkL[6] = {
	{ "L1 DEST",207, 0, 119, FALSE },
	{ "L1 AMT", 208, 0, 127, TRUE  },
	{ "L2 DEST",209, 0, 119, FALSE },
	{ "L2 AMT", 210, 0, 127, TRUE  },
	{ "L3 MODE",137, 0,   1, FALSE },
	{ "L3 KF",  138, 0, 127, FALSE }
};
static const TKnobDef s_LfoClkR[6] = {
	{ "TEMPO",  144, 0, 127, FALSE },
	{ "CK ARP", 145, 0,  16, FALSE },
	{ "CK LFO1",146, 0,  16, FALSE },
	{ "CK LFO2",147, 0,  16, FALSE },
	{ "CK DLY", 148, 0,  16, FALSE },
	{ "CK LFO3",149, 0,  16, FALSE }
};
static const TKnobDef s_VoiceL[6] = {
	{ "PORTA",    5, 0, 127, FALSE },
	{ "PAN",     10, 0, 127, TRUE  },
	{ "VOL",     91, 0, 127, FALSE },
	{ "TRANSP",  93, 0, 127, TRUE  },
	{ "KEYMOD",  94, 0,   3, FALSE },
	{ "UNISON",  97, 0,  16, FALSE }
};
static const TKnobDef s_VoiceR[6] = {
	{ "U.DET",   98, 0, 127, FALSE },
	{ "U.SPRD",  99, 0, 127, FALSE },
	{ "U.PHS",  100, 0, 127, FALSE },
	{ "SMOOTH", 153, 0, 127, FALSE },
	{ "BND UP", 154, 0,  48, FALSE },
	{ "BND DN", 155, 0,  48, FALSE }
};
static const TKnobDef s_VelL[6] = {
	{ "V:O1",   175, 0, 127, TRUE  },
	{ "V:O2",   176, 0, 127, TRUE  },
	{ "V:PW",   177, 0, 127, TRUE  },
	{ "V:FM",   178, 0, 127, TRUE  },
	{ "V:FE1",  182, 0, 127, TRUE  },
	{ "",         0, 0,   0, FALSE }
};
static const TKnobDef s_VelR[6] = {
	{ "V:FE2",  183, 0, 127, TRUE  },
	{ "V:RS1",  184, 0, 127, TRUE  },
	{ "V:RS2",  185, 0, 127, TRUE  },
	{ "V:AMP",  188, 0, 127, TRUE  },
	{ "V:PAN",  189, 0, 127, TRUE  },
	{ "",         0, 0,   0, FALSE }
};

static const TKnobDef *GetCtxKnobs (const TUIState &State)
{
	if (State.Page == PageOsc)
	{
		if (State.nOscSub == 1) return State.nSubCol ? s_OscExtraR : s_OscExtraL;
		if (State.nOscSub == 2) return s_Osc3Enc;
		return GetOscKnobs (State.nSelOsc);
	}
	if (State.Page == PageFilt)
	{
		if (State.nFiltSub == 1) return s_FiltAdvEnc;
		return (State.nSelFilt == 1) ? s_Filt2Enc : s_Filt1Enc;
	}
	if (State.Page == PageEnv)  return (State.nSelEnv  == 1) ? s_EnvFltEnc : s_EnvAmpEnc;
	if (State.Page == PageLfo)
	{
		if (State.nLfoSub == 1) return State.nSubCol ? s_LfoModR : s_LfoModL;
		if (State.nLfoSub == 2) return State.nSubCol ? s_LfoClkR : s_LfoClkL;
		return (State.nSelLfo == 1) ? s_Lfo2Enc : (State.nSelLfo == 2 ? s_Lfo3Enc : s_Lfo1Enc);
	}
	if (State.Page == PageFx)   return GetFxKnobs (State.nSelFx);
	if (State.Page == PageArp)
	{
		if (State.nArpSub == 1) return State.nSubCol ? s_VoiceR : s_VoiceL;
		if (State.nArpSub == 2) return State.nSubCol ? s_VelR   : s_VelL;
	}
	return 0;
}

static const TKnobDef *const s_FxEnc = s_FxDrsEnc;

static const TKnobDef s_ArpEnc[6] = {
	{ "MODE",    129, 0,   6, FALSE },
	{ "PTRN",    130, 0,  63, FALSE },
	{ "OCT",     131, 0,   3, FALSE },
	{ "HOLD",    132, 0,   1, FALSE },
	{ "SWING",   133, 0, 127, TRUE  },
	{ "LENGTH",  134, 0, 127, FALSE }
};

// ============================================================================
// Helpers
// ============================================================================
static void CopyStr (char *pDst, const char *pSrc, unsigned nMax)
{
	unsigned i = 0;
	while (i + 1 < nMax && pSrc[i] != '\0')
	{
		pDst[i] = pSrc[i];
		i++;
	}
	pDst[i] = '\0';
}

static void FormatNoteName (u8 ucNote, char *pBuf)
{
	static const char *const s_Names[12] = {
		"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"
	};
	int n = (int) (ucNote & 0x7F);
	int oct = (n / 12) - 1;
	CString s;
	s.Format ("%s%d", s_Names[n % 12], oct);
	CopyStr (pBuf, (const char *) s, 8);
}

static void FormatSigned (int v, char *pBuf, unsigned nMax)
{
	CString s;
	if (v > 0) s.Format ("+%d", v);
	else s.Format ("%d", v);
	CopyStr (pBuf, (const char *) s, nMax);
}

static void FormatPan (u8 ucPan, char *pBuf, unsigned nMax)
{
	int off = (int) ucPan - 64;
	CString s;
	if (off == 0) s = "C";
	else if (off < 0) s.Format ("L%d", -off);
	else s.Format ("R%d", off);
	CopyStr (pBuf, (const char *) s, nMax);
}

static const char *GetModSrcName (u8 s)
{
	static const char *const tbl[23] = {
		"OFF","PWH","MWH","BRH","CTL3","PDL","DATA","VOL","BAL","PAN",
		"EXPR","PRTA","ATOU","KYFL","VELO","LFO1","LFO2","FENV","AENV","C12",
		"C13","L1*","L2*"
	};
	if (s < 23) return tbl[s];
	return "SRC";
}

CEssenceUI::CEssenceUI (C2DGraphics *pGraphics)
:	m_pG (pGraphics),
	m_pTickFn (0),
	m_pTickArg (0)
{
}

unsigned CEssenceUI::GetPageKnobCount (TUIPage Page)
{
	if (Page == PageHome || Page == PageOsc || Page == PageFilt ||
	    Page == PageEnv  || Page == PageLfo || Page == PageFx || Page == PageArp)
		return 6;
	return 0;
}

const TKnobDef *CEssenceUI::GetPageKnobs (TUIPage Page)
{
	switch (Page)
	{
	case PageHome: return s_HomeEnc;
	case PageOsc:  return s_Osc1Enc;
	case PageFilt: return s_Filt1Enc;
	case PageEnv:  return s_EnvAmpEnc;
	case PageLfo:  return s_Lfo1Enc;
	case PageFx:   return s_FxEnc;
	case PageArp:  return s_ArpEnc;
	default:       return 0;
	}
}

void CEssenceUI::GetStripItem (const TUIState &State, unsigned idx,
			       const char *&pLabel, char *pValBuf,
			       int &val, int &minV, int &maxV, boolean &bBipolar) const
{
	pLabel = "---";
	pValBuf[0] = '\0';
	val = 0; minV = 0; maxV = 127; bBipolar = FALSE;

	if (State.Modal == ModalMidiLearn)
	{
		const TMidiLearnEntry &e = State.LearnEdit;
		boolean bHasPart = (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
				    e.ucTarget == MLT_PART_PAN    || e.ucTarget == MLT_PART_MUTE ||
				    e.ucTarget == MLT_PART_SOLO   || e.ucTarget == MLT_LIVE_CUT);
		if (idx == 0)
		{
			pLabel = "MIN";
			val = (int) e.sUserMin;
			minV = (int) e.sSysMin;
			maxV = (int) e.sSysMax;
			bBipolar = (e.sSysMin < 0);
			if (bBipolar) FormatSigned (val, pValBuf, 16);
			else { CString s; s.Format ("%d", val); CopyStr (pValBuf, (const char *) s, 16); }
		}
		else if (idx == 1)
		{
			pLabel = "MAX";
			val = (int) e.sUserMax;
			minV = (int) e.sSysMin;
			maxV = (int) e.sSysMax;
			bBipolar = (e.sSysMin < 0);
			if (bBipolar) FormatSigned (val, pValBuf, 16);
			else { CString s; s.Format ("%d", val); CopyStr (pValBuf, (const char *) s, 16); }
		}
		else if (idx == 2 && bHasPart)
		{
			pLabel = "PART";
			val = (int) e.ucPart;
			minV = 0; maxV = 4;
			if (e.ucPart == 0) CopyStr (pValBuf, T (K_ML_ACTIVE_PART), 16);
			else { CString s; s.Format ("P%u", (unsigned) e.ucPart); CopyStr (pValBuf, (const char *) s, 16); }
		}
		else if (idx == 3)
		{
			pLabel = "MIDI CH";
			val = (int) e.ucMidiCh;
			minV = 0; maxV = 16;
			if (e.ucMidiCh == 0) CopyStr (pValBuf, T (K_ML_CH_ANY), 16);
			else { CString s; s.Format ("CH %u", (unsigned) e.ucMidiCh); CopyStr (pValBuf, (const char *) s, 16); }
		}
		else
		{
			pLabel = "";
		}
		return;
	}

	const TKnobDef *pCtx = GetCtxKnobs (State);
	const TKnobDef *pK = pCtx ? pCtx : GetPageKnobs (State.Page);
	if (pK != 0 && idx < 6)
	{
		const TKnobDef &d = pK[idx];
		if (d.pLabel[0] == '\0')
		{
			pLabel = ""; pValBuf[0] = '\0'; val = 0; minV = 0; maxV = 127; bBipolar = FALSE;
			return;
		}
		pLabel = d.pLabel;
		val = (int) State.Patch[d.ucByte];
		minV = (int) d.ucMin;
		maxV = (int) d.ucMax;
		bBipolar = d.bBipolar;

		if (State.Page == PageOsc && State.nSelOsc == 2 && idx == 5)
			CopyStr (pValBuf, s_FmModes[(val > 3) ? 0 : val], 16);
		else if (State.Page == PageFilt && idx == 4)
			CopyStr (pValBuf, (State.nSelFilt == 1) ? s_FltModes[val & 3] : s_Flt1Modes[val & 7], 16);
		else if (State.Page == PageFilt && idx == 5)
			CopyStr (pValBuf, s_FltRout[val & 3], 16);
		else if (State.Page == PageLfo && idx == 1)
			CopyStr (pValBuf, s_LfoShp[val % 6], 16);
		else if (State.Page == PageFx && State.nSelFx == 0 && idx == 0)
			CopyStr (pValBuf, s_DrMode[val % 5], 16);
		else if (State.Page == PageArp && State.nArpSub == 0 && idx == 0)
			CopyStr (pValBuf, s_ArpMode[val % 7], 16);
		else if (State.Page == PageArp && State.nArpSub == 0 && idx == 2)
		{
			CString s; s.Format ("%d", val + 1);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else if (State.Page == PageArp && State.nArpSub == 0 && idx == 3)
			CopyStr (pValBuf, val ? "ON" : "OFF", 16);
		else if (d.ucByte == 169u) CopyStr (pValBuf, s_O3Modes[val & 7], 16);
		else if (d.ucByte == 49u)  CopyStr (pValBuf, s_SatNames[(val >= 0 && val <= 14) ? val : 0], 16);
		else if (d.ucByte == 94u)  CopyStr (pValBuf, s_KeyModes[val & 3], 16);
		else if (d.ucByte == 161u) FormatNoteName ((u8) val, pValBuf);
		else if (d.ucByte >= 145u && d.ucByte <= 149u) CopyStr (pValBuf, s_ClkDivs[(val >= 0 && val <= 16) ? val : 0], 16);
		else if (d.ucByte == 207u || d.ucByte == 209u) { if (val == 0) CopyStr (pValBuf, "OFF", 16); else { CString s; s.Format ("D%03d", val); CopyStr (pValBuf, (const char *) s, 16); } }
		else if (d.ucByte == 10u || d.ucByte == 90u || d.ucByte == 189u) FormatPan ((u8) val, pValBuf, 16);
		else if (d.ucByte == 154u || d.ucByte == 155u) { CString s; s.Format ("%s%dst", d.ucByte == 154u ? "+" : "-", val); CopyStr (pValBuf, (const char *) s, 16); }
		else if (d.ucByte == 163u) CopyStr (pValBuf, val ? "SYNC" : "FREE", 16);
		else if (d.ucByte == 158u || d.ucByte == 159u) CopyStr (pValBuf, val ? "+POS" : "-INV", 16);
		else if (d.ucByte == 70u || d.ucByte == 82u || d.ucByte == 137u) CopyStr (pValBuf, val ? "POLY" : "MONO", 16);
		else if (d.ucMax == 1u) CopyStr (pValBuf, val ? "ON" : "OFF", 16);
		else if (bBipolar)
			FormatSigned (val - 64, pValBuf, 16);
		else
		{
			CString s; s.Format ("%d", val);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		return;
	}

	if (State.Page == PagePerf)
	{
		unsigned ap = State.nActivePart & 3;
		const TPerfPartUI &Pt = State.Parts[ap];
		if (idx == 0)
		{
			// [1] ON / MUTE / SOLO
			pLabel = T (K_STRIP_STATE);
			minV = 0; maxV = 2;
			if (Pt.bSolo)          { val = 2; CopyStr (pValBuf, "SOLO", 16); }
			else if (Pt.bEnabled)  { val = 1; CopyStr (pValBuf, "ON", 16); }
			else                   { val = 0; CopyStr (pValBuf, "MUTE", 16); }
		}
		else if (idx == 1)
		{
			// [2] ACT VOL
			pLabel = T (K_STRIP_ACT_VOL);
			val = (int) Pt.ucVol;
			CString s; s.Format ("%d", val);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else if (idx == 2)
		{
			// [3] ACT PAN
			pLabel = T (K_STRIP_ACT_PAN);
			val = (int) Pt.ucPan;
			bBipolar = TRUE;
			FormatPan ((u8) val, pValBuf, 16);
		}
		else if (idx == 3)
		{
			// [4] ACT TR
			pLabel = T (K_STRIP_ACT_TR);
			val = (int) Pt.cTranspose + 24;
			minV = 0; maxV = 48;
			bBipolar = TRUE;
			FormatSigned ((int) Pt.cTranspose, pValBuf, 16);
		}
		else if (idx == 4)
		{
			// [5] ACT OUT
			static const char *const s_OutLbl[4] = { "1-2", "3-4", "5-6", "7-8" };
			pLabel = T (K_STRIP_ACT_OUT);
			val = (int) (Pt.ucOutput & 3);
			minV = 0; maxV = 3;
			CopyStr (pValBuf, s_OutLbl[val], 16);
		}
		else
		{
			// [6] ACT CH
			pLabel = T (K_STRIP_ACT_CH);
			val = (int) Pt.ucMIDICh;
			maxV = 16;
			if (val == 0) CopyStr (pValBuf, "OMNI", 16);
			else { CString s; s.Format ("CH %d", val); CopyStr (pValBuf, (const char *) s, 16); }
		}
		return;
	}

	if (State.Page == PagePerfMgr)
	{
		if (idx == 0)
		{
			pLabel = "SLOT";
			val = (int) (State.nPerfSlot % PERF_BANK_COUNT);
			maxV = PERF_BANK_COUNT - 1;
			CString s; s.Format ("P%02d", val + 1);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else if (idx == 1)
		{
			pLabel = "DST";
			val = (int) (State.nPerfDstSlot % PERF_BANK_COUNT);
			maxV = PERF_BANK_COUNT - 1;
			CString s; s.Format ("P%02d", val + 1);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else if (idx == 2)
		{
			pLabel = T (K_PART);
			val = (int) (State.nActivePart & 3);
			maxV = 3;
			CString s; s.Format ("P%d", val + 1);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else
		{
			pLabel = ""; pValBuf[0] = '\0'; val = 0; maxV = 127;
		}
		return;
	}

	if (State.Page == PagePatch)
	{
		if (idx == 0) { pLabel = T (K_BRWS_BNK);    val = (int) State.nBank;       maxV = 25;  CString s; s.Format ("%c", 'A' + (val % 26)); CopyStr (pValBuf, (const char *) s, 16); }
		else if (idx == 1) { pLabel = "PATCH";   val = (int) State.nPatchIdx;   maxV = 127; CString s; s.Format ("%03d", val + 1); CopyStr (pValBuf, (const char *) s, 16); }
		else if (idx == 2) { pLabel = T (K_BRWS_SRC); val = (int) State.nSrcBank;    maxV = 25;  CString s; s.Format ("%c", 'A' + (val % 26)); CopyStr (pValBuf, (const char *) s, 16); }
		else if (idx == 3) { pLabel = T (K_BRWS_DST); val = (int) State.nDstBank;    maxV = 25;  CString s; s.Format ("%c", 'A' + (val % 26)); CopyStr (pValBuf, (const char *) s, 16); }
		else if (idx == 4) { pLabel = T (K_BRWS_START);   val = (int) State.nRangeStart; maxV = 127; CString s; s.Format ("%03d", val + 1); CopyStr (pValBuf, (const char *) s, 16); }
		else               { pLabel = T (K_BRWS_END);     val = (int) State.nRangeEnd;   maxV = 127; CString s; s.Format ("%03d", val + 1); CopyStr (pValBuf, (const char *) s, 16); }
		return;
	}

	if (State.Page == PageMod)
	{
		const TModSlotDef &ms = s_ModSlots[State.nModSlot % 9];
		if (idx == 0)      { pLabel = "SLOT"; val = State.nModSlot; maxV = 8; CopyStr (pValBuf, ms.pName, 16); }
		else if (idx == 1) { pLabel = "SRC";  val = (int) State.Patch[ms.ucSrc]; maxV = 22; CopyStr (pValBuf, GetModSrcName ((u8) val), 16); }
		else if (idx == 2) { pLabel = "DST";  val = (int) State.Patch[ms.ucDst]; maxV = 119; CString s; s.Format ("D%03d", val); CopyStr (pValBuf, (const char *) s, 16); }
		else if (idx == 3) { pLabel = "AMT";  val = (int) State.Patch[ms.ucAmt]; bBipolar = TRUE; FormatSigned (val - 64, pValBuf, 16); }
		else               { pLabel = ""; }
		return;
	}

	if (State.Page == PageLive && State.pSong)
	{
		if (idx < 4)
		{
			static const char *const s_CutLbl[4] = { "P1 CUT", "P2 CUT", "P3 CUT", "P4 CUT" };
			pLabel = s_CutLbl[idx];
			val = (int) State.cLiveCut[idx];
			minV = -64; maxV = 63; bBipolar = TRUE;
			FormatSigned (val, pValBuf, 16);
		}
		else if (idx == 4)
		{
			pLabel = "DJ FLT";
			val = (int) State.cLiveDJFilter;
			minV = -64; maxV = 63; bBipolar = TRUE;
			CString s;
			if (val == 0)     s = "OFF";
			else if (val < 0) s.Format ("LP %d", -val);
			else              s.Format ("HP %d", val);
			CopyStr (pValBuf, (const char *) s, 16);
		}
		else
		{
			unsigned m = State.ucLiveEnc6Mode % 3u;
			if (m == 0)
			{
				pLabel = "SPACE";
				val = (int) State.ucLiveSpace;
				minV = 0; maxV = 100; bBipolar = FALSE;
				CString s; s.Format ("%u%%", (unsigned) State.ucLiveSpace);
				CopyStr (pValBuf, (const char *) s, 16);
			}
			else if (m == 1)
			{
				pLabel = "DECAY";
				val = (int) State.cLiveDecay;
				minV = -64; maxV = 63; bBipolar = TRUE;
				FormatSigned (val, pValBuf, 16);
			}
			else
			{
				pLabel = "BPM";
				val = (int) State.nBPM;
				minV = 40; maxV = 240; bBipolar = FALSE;
				CString s; s.Format ("%u", State.nBPM);
				CopyStr (pValBuf, (const char *) s, 16);
			}
		}
		return;
	}

	if (State.Page == PageSeq && State.pSeq)
	{
		if (State.nSeqSub == 0 && State.pSong)
		{
			// SONG arranger: [1] ROW, [2] REPS, [3] BLK, [4] TR, [5] BPM, [6] DRUM
			const TSong &sg = State.pSong->GetSong ();
			unsigned ri = (State.nSongSelRow < sg.ucRowCount) ? State.nSongSelRow : 0u;
			const TSongRow &rw = sg.Rows[ri];
			static const char *const s_Blk[5] = { "ALL", "1-16", "17-32", "33-48", "49-64" };
			if (idx == 0)      { pLabel = T (K_SONG_ROW);  val = (int) ri + 1; minV = 1; maxV = (int) sg.ucRowCount; CString s; s.Format ("%02u", ri + 1u); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 1) { pLabel = T (K_SONG_REPS); val = (int) rw.ucReps; maxV = 32; CString s; if (rw.ucReps == 0) s = "INF"; else s.Format ("x%u", (unsigned) rw.ucReps); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 2) { pLabel = T (K_SONG_BLK);  val = (int) (rw.ucBlock % 5u); maxV = 4; CopyStr (pValBuf, s_Blk[rw.ucBlock % 5u], 16); }
			else if (idx == 3) { pLabel = T (K_SONG_TR);   val = (int) rw.cTranspose + 24; maxV = 48; bBipolar = TRUE; FormatSigned ((int) rw.cTranspose, pValBuf, 16); }
			else if (idx == 4) { pLabel = "BPM"; val = (int) rw.ucBPM; maxV = 240; CString s; if (rw.ucBPM == 0) s = "KEEP"; else s.Format ("%u", (unsigned) rw.ucBPM); CopyStr (pValBuf, (const char *) s, 16); }
			else               { pLabel = "DRM"; val = (int) rw.cDrumPat + 1; maxV = (int) DR_LIB_TOTAL_COUNT; CString s; if (rw.cDrumPat < 0) s = "---"; else if (rw.cDrumPat < (int) DR_LIB_PRESET_COUNT) s.Format ("P%02d", rw.cDrumPat + 1); else s.Format ("U%02d", rw.cDrumPat - (int) DR_LIB_PRESET_COUNT + 1); CopyStr (pValBuf, (const char *) s, 16); }
			return;
		}
		if (State.nSeqSub == 1)
		{
			// SEQ melodic: [1] STEP, [2] NOTE, [3] VOL, [4] PROB, [5] ACC, [6] SLIDE
			unsigned len = State.pSeq->GetLength ();
			unsigned si = (State.nSeqSelStep < len) ? State.nSeqSelStep : 0u;
			const TSQStep &st = State.pSeq->GetStep (si);
			unsigned prob = st.ucProb ? (unsigned) st.ucProb : 100u;
			if (idx == 0)      { pLabel = "STEP";  val = (int) si + 1; minV = 1; maxV = (int) len; CString s; s.Format ("%02u", si + 1u); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 1) { pLabel = "NOTE";  val = (int) st.cOffset + 24; maxV = 48; bBipolar = TRUE; FormatSigned ((int) st.cOffset, pValBuf, 16); }
			else if (idx == 2) { pLabel = "VOL";   val = (int) st.ucVelocity; minV = 1; maxV = 127; CString s; s.Format ("%u", (unsigned) st.ucVelocity); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 3) { pLabel = "PROB";  val = (int) prob; minV = 10; maxV = 100; CString s; s.Format ("%u%%", prob); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 4) { pLabel = "ACC";   val = (st.ucFlags & SQ_STEP_ACCENT) ? 1 : 0; maxV = 1; CopyStr (pValBuf, val ? "ON" : "OFF", 16); }
			else               { pLabel = "SLIDE"; val = (st.ucFlags & SQ_STEP_SLIDE) ? 1 : 0; maxV = 1; CopyStr (pValBuf, val ? "ON" : "OFF", 16); }
			return;
		}
		if (State.nSeqSub == 2 && State.pDrums)
		{
			// DRUM SEQ: [1] KIT, [2] STEP, [3] ON/OFF, [4] ACC, [5] PROB, [6] RATCH
			CDrumEngine &Dr = *State.pDrums;
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			unsigned len = Dr.GetLength ();
			unsigned si  = (State.nDrumSelStep < len) ? State.nDrumSelStep : 0u;
			boolean bOn  = Dr.GetStep (ins, si);
			unsigned acc = Dr.GetStepAccent (ins, si);
			unsigned prb = Dr.GetStepProb (ins, si);
			unsigned rch = Dr.GetStepRatchet (ins, si);
			if (idx == 0)      { pLabel = "KIT";   val = (int) ins; maxV = (int) DR_NI - 1; CopyStr (pValBuf, CDrumEngine::GetInstName (ins), 16); }
			else if (idx == 1) { pLabel = "STEP";  val = (int) si + 1; minV = 1; maxV = (int) len; CString s; s.Format ("%02u", si + 1u); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 2) { pLabel = "ON";    val = bOn ? 1 : 0; maxV = 1; CopyStr (pValBuf, bOn ? "ON" : "OFF", 16); }
			else if (idx == 3) { pLabel = "ACC";   val = (int) acc; maxV = 2; CopyStr (pValBuf, acc == 2 ? "HI" : (acc == 1 ? "MID" : "LO"), 16); }
			else if (idx == 4) { pLabel = "PROB";  val = (int) prb; minV = 10; maxV = 100; CString s; s.Format ("%u%%", prb); CopyStr (pValBuf, (const char *) s, 16); }
			else               { pLabel = "RATCH"; val = (int) rch; minV = 1; maxV = 4; CString s; s.Format ("x%u", rch); CopyStr (pValBuf, (const char *) s, 16); }
			return;
		}
		if (State.nSeqSub == 3 && State.pDrums)
		{
			// DRUM KIT: [1] LEV, [2] TUNE, [3] DECAY, [4] CLICK, [5] TONE, [6] PAN
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			const TDrumKitParam &kp = State.pDrums->GetKit ().Ins[ins];
			if (idx == 0)      { pLabel = T (K_DR_LEV);   val = (int) kp.ucLev; maxV = 127; CString s; s.Format ("%u", (unsigned) kp.ucLev); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 1) { pLabel = T (K_DR_TUNE);  val = (int) kp.ucTune; maxV = 24; bBipolar = TRUE; FormatSigned ((int) kp.ucTune - 12, pValBuf, 16); }
			else if (idx == 2) { pLabel = T (K_DR_DECAY); val = (int) kp.ucDecay; maxV = 24; bBipolar = TRUE; FormatSigned ((int) kp.ucDecay - 12, pValBuf, 16); }
			else if (idx == 3) { pLabel = T (K_DR_CLICK); val = (int) kp.ucAtt; maxV = 25; CString s; s.Format ("%u", (unsigned) kp.ucAtt); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 4) { pLabel = T (K_DR_TONE);  val = (int) kp.ucTone; maxV = 24; bBipolar = TRUE; FormatSigned ((int) kp.ucTone - 12, pValBuf, 16); }
			else               { pLabel = T (K_DR_PAN);   val = (int) kp.cPan + 50; maxV = 100; bBipolar = TRUE; FormatSigned ((int) kp.cPan, pValBuf, 16); }
			return;
		}
		if (State.nSeqSub == 4)
		{
			// LIBRARIAN: [1] BPM, [2] DIV, [3] PRESET, [4] PAGE (3 pages for SONG, 6 pages for MELODIC/DRUM)
			boolean bSong = (State.nSeqLibMode == 2);
			unsigned maxPg = bSong ? 3u : 6u;
			unsigned pg = State.nSeqLibPage % maxPg;
			unsigned row = State.nSeqLibSel % 8u;
			unsigned presetPg = bSong ? 1u : 2u;
			boolean bDrum = (State.nSeqLibMode == 1 && State.pDrums != 0);
			unsigned curBPM = bDrum ? State.pDrums->GetBPM () : State.pSeq->GetBPM ();
			unsigned curDiv = bDrum ? State.pDrums->GetDivision () : State.pSeq->GetDivision ();
			if (idx == 0)      { pLabel = "BPM";    val = (int) curBPM; minV = 40; maxV = 240; CString s; s.Format ("%u", curBPM); CopyStr (pValBuf, (const char *) s, 16); }
			else if (idx == 1) { pLabel = "DIV";    val = (int) curDiv; maxV = 4; CopyStr (pValBuf, s_DivNames[curDiv % 5], 16); }
			else if (idx == 2)
			{
				pLabel = "PRESET"; val = (int) row + 1; minV = 1; maxV = 8;
				CString s;
				if (pg < presetPg) s.Format ("P%02u", pg * 8u + row + 1u);
				else               s.Format ("U%02u", (pg - presetPg) * 8u + row + 1u);
				CopyStr (pValBuf, (const char *) s, 16);
			}
			else if (idx == 3)
			{
				pLabel = T (K_STRIP_PAGE); val = (int) pg; maxV = (int) (maxPg - 1u);
				CString s;
				if (bSong)
				{
					if (pg == 0u)      s.Format ("%s 1-8", T (K_SEQ_LIB_PRESET));
					else if (pg == 1u) s = T (K_SEQ_LIB_USER1);
					else               s = T (K_SEQ_LIB_USER2);
				}
				else
				{
					if (pg == 0u)      s.Format ("%s 1-8",  T (K_SEQ_LIB_PRESET));
					else if (pg == 1u) s.Format ("%s 9-16", T (K_SEQ_LIB_PRESET));
					else if (pg == 2u) s = T (K_SEQ_LIB_USER1);
					else if (pg == 3u) s = T (K_SEQ_LIB_USER2);
					else if (pg == 4u) s = T (K_SEQ_LIB_USER3);
					else               s = T (K_SEQ_LIB_USER4);
				}
				CopyStr (pValBuf, (const char *) s, 16);
			}
			else               { pLabel = ""; }
			return;
		}
		pLabel = "";
		return;
	}

	if (State.Page == PageCredits)
	{
		pLabel = "";
		return;
	}

	// PageGlo: 6 genuine global parameters!
	if (idx == 0)      { pLabel = "BPM";     val = (int) (State.pSeq ? State.pSeq->GetBPM () : State.nBPM); minV = 40; maxV = 240; CString s; s.Format ("%d", val); CopyStr (pValBuf, (const char *) s, 16); }
	else if (idx == 1) { pLabel = T (K_STRIP_UNISON);  val = (int) State.nUnisonMode; maxV = 2; CopyStr (pValBuf, val == 0 ? "OFF" : (val == 1 ? "2x" : "4x"), 16); }
	else if (idx == 2) { pLabel = T (K_STRIP_DIG_LVL); val = (int) State.nOutGainPct; maxV = 100; CString s; s.Format ("%d%%", val); CopyStr (pValBuf, (const char *) s, 16); }
	else if (idx == 3) { pLabel = T (K_STRIP_BACKLT);  val = (int) State.nBacklightPct; minV = 10; maxV = 100; CString s; s.Format ("%d%%", val); CopyStr (pValBuf, (const char *) s, 16); }
	else if (idx == 4) { pLabel = T (K_STRIP_ANGLE);   val = (int) (State.nAngleComp <= 6u ? State.nAngleComp : 0u); maxV = 6; CString s; s.Format ("%d/6", val); CopyStr (pValBuf, (const char *) s, 16); }
	else               { pLabel = T (K_STRIP_SAVER);   val = (int) State.nScreenSaverMin; maxV = 10; if (val == 0) CopyStr (pValBuf, "OFF", 16); else { CString s; s.Format ("%dM", val); CopyStr (pValBuf, (const char *) s, 16); } }
}

// ============================================================================
// Reusable Hardware Synth Drawing Components
// ============================================================================
void CEssenceUI::DrawBadge (int x, int y, unsigned nNum, boolean bActive)
{
	unsigned idx = nNum % 6;
	boolean bBlack = (idx == 5);
	T2DColor c = s_BadgeCols[idx];
	T2DColor ol = bBlack ? COL_TXT : c;
	m_pG->DrawRect (x, y, 18, 16, bActive ? c : COL_BLUE_DARK);
	if (!bActive || bBlack) m_pG->DrawRectOutline (x, y, 18, 16, ol);
	CString s;
	s.Format ("%u", idx + 1);
	T2DColor tc = bActive ? (bBlack ? COL_TXT : COL_BLACK) : ol;
	m_pG->DrawText (x + 9, y + 1, tc, (const char *) s, C2DGraphics::AlignCenter);
}

void CEssenceUI::DrawBarGauge (int x, int y, int w, int h, int val, int minV, int maxV,
			       boolean bBipolar, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, COL_BG);
	if (maxV <= minV) maxV = minV + 1;
	if (bBipolar)
	{
		int mid = x + w / 2;
		int norm = ((val - minV) * w) / (maxV - minV);
		int px = x + norm;
		if (px > mid) m_pG->DrawRect (mid, y + 1, px - mid, h - 2, Col);
		else if (px < mid) m_pG->DrawRect (px, y + 1, mid - px, h - 2, COL_RED);
		m_pG->DrawLine (mid, y, mid, y + h - 1, COL_TXT_DIM);
	}
	else
	{
		int fw = ((val - minV) * (w - 2)) / (maxV - minV);
		if (fw < 0) fw = 0;
		if (fw > w - 2) fw = w - 2;
		if (fw > 0) m_pG->DrawRect (x + 1, y + 1, fw, h - 2, Col);
	}
	m_pG->DrawRectOutline (x, y, w, h, COL_BORDER);
}

void CEssenceUI::DrawPillButton (int x, int y, int w, int h, const char *pLabel, boolean bActive, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, bActive ? Col : COL_CARD_BG);
	m_pG->DrawRectOutline (x, y, w, h, bActive ? COL_BORDER_SEL : COL_BORDER);
	m_pG->DrawText (x + w / 2, y + (h - 14) / 2, bActive ? COL_BG : COL_TXT_DIM,
			pLabel, C2DGraphics::AlignCenter);
}

void CEssenceUI::DrawOscWave (int x, int y, int w, int h, u8 ucShape, u8 ucPW, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, COL_BG);
	m_pG->DrawRectOutline (x, y, w, h, COL_BORDER);
	int mid = y + h / 2;
	m_pG->DrawLine (x + 2, mid, x + w - 2, mid, COLOR2D (26, 36, 48));

	int amp = (h / 2) - 6;
	int pw = 10 + ((int) ucPW * (w - 20)) / 127;
	int morph = (int) ucShape; // 0..63 saw->tri/wav, 64..127 -> pulse

	int prevY = mid;
	for (int i = 0; i < w - 4; i++)
	{
		int px = (i * 2) % (w - 4); // 2 cycles
		int saw = amp - (px * 2 * amp) / (w - 4);
		int sqr = (px < pw) ? amp : -amp;
		int sample = (saw * (127 - morph) + sqr * morph) / 127;
		int py = mid - sample;
		if (i > 0) m_pG->DrawLine (x + 1 + i, prevY, x + 2 + i, py, Col);
		prevY = py;
	}
}

void CEssenceUI::DrawFilterCurve (int x, int y, int w, int h, u8 ucCut, u8 ucRes, u8 ucMode, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, COL_BG);
	m_pG->DrawRectOutline (x, y, w, h, COL_BORDER);
	int baseY = y + h - 8;
	int topY = y + 14;
	int span = baseY - topY;
	int cutX = x + 10 + ((int) ucCut * (w - 20)) / 127;
	int resH = ((int) ucRes * (span / 2)) / 127;

	int prevY = topY;
	for (int i = 0; i < w - 4; i++)
	{
		int px = x + 2 + i;
		int d = px - cutX;
		int py = baseY;
		if ((ucMode & 3) == 0) // LP
		{
			if (d < -8) py = topY + 6;
			else if (d <= 8) py = topY + 6 - (resH * (8 - (d < 0 ? -d : d))) / 8;
			else { int drop = (d - 8) * 2; py = topY + 6 + drop; if (py > baseY) py = baseY; }
		}
		else if ((ucMode & 3) == 1) // HP
		{
			if (d > 8) py = topY + 6;
			else if (d >= -8) py = topY + 6 - (resH * (8 - (d < 0 ? -d : d))) / 8;
			else { int drop = (-8 - d) * 2; py = topY + 6 + drop; if (py > baseY) py = baseY; }
		}
		else // BP / BS
		{
			int ad = d < 0 ? -d : d;
			py = topY + 6 + ad * 2;
			if (py > baseY) py = baseY;
		}
		if (py < y + 3) py = y + 3;
		if (i > 0) m_pG->DrawLine (px - 1, prevY, px, py, Col);
		prevY = py;
	}
}

void CEssenceUI::DrawADSRCurve (int x, int y, int w, int h, u8 a, u8 d, u8 s, u8 r, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, COL_BG);
	m_pG->DrawRectOutline (x, y, w, h, COL_BORDER);
	int x0 = x + 6;
	int y0 = y + h - 6;
	int hh = h - 14;
	int aw = ((int) a * (w - 20)) / 500 + 8;
	int dw = ((int) d * (w - 20)) / 500 + 10;
	int rw = ((int) r * (w - 20)) / 500 + 10;
	int sy = y0 - ((int) s * hh) / 127;
	int x1 = x0 + aw;
	int x2 = x1 + dw;
	int x3 = x + w - 8 - rw;
	if (x3 < x2 + 6) x3 = x2 + 6;
	m_pG->DrawLine (x0, y0, x1, y + 7, Col);
	m_pG->DrawLine (x1, y + 7, x2, sy, Col);
	m_pG->DrawLine (x2, sy, x3, sy, Col);
	m_pG->DrawLine (x3, sy, x + w - 6, y0, Col);
}

void CEssenceUI::DrawLFOWave (int x, int y, int w, int h, u8 ucShape, T2DColor Col)
{
	m_pG->DrawRect (x, y, w, h, COL_BG);
	m_pG->DrawRectOutline (x, y, w, h, COL_BORDER);
	int mid = y + h / 2;
	int amp = (h / 2) - 6;
	m_pG->DrawLine (x + 2, mid, x + w - 2, mid, COLOR2D (26, 36, 48));
	unsigned shp = ucShape % 6;
	int x0 = x + 4;
	int iw = w - 8;
	if (shp == 1) // TRI
	{
		m_pG->DrawLine (x0, mid, x0 + iw / 4, mid - amp, Col);
		m_pG->DrawLine (x0 + iw / 4, mid - amp, x0 + (iw * 3) / 4, mid + amp, Col);
		m_pG->DrawLine (x0 + (iw * 3) / 4, mid + amp, x0 + iw, mid, Col);
	}
	else if (shp == 2) // SAW
	{
		m_pG->DrawLine (x0, mid + amp, x0 + iw / 2, mid - amp, Col);
		m_pG->DrawLine (x0 + iw / 2, mid - amp, x0 + iw / 2, mid + amp, Col);
		m_pG->DrawLine (x0 + iw / 2, mid + amp, x0 + iw, mid - amp, Col);
	}
	else if (shp == 3) // SQR
	{
		m_pG->DrawLine (x0, mid - amp, x0 + iw / 2, mid - amp, Col);
		m_pG->DrawLine (x0 + iw / 2, mid - amp, x0 + iw / 2, mid + amp, Col);
		m_pG->DrawLine (x0 + iw / 2, mid + amp, x0 + iw, mid + amp, Col);
	}
	else // SIN / S&H / S&G
	{
		int prevY = mid;
		for (int i = 0; i <= iw; i++)
		{
			int ph = (i * 8) / iw;
			int sy = mid;
			if (shp >= 4) sy = mid + (((ph * 37) % 7) - 3) * (amp / 3);
			else
			{
				int p = i % (iw / 2);
				int q = iw / 4;
				sy = (p < q) ? (mid - amp + (amp * (p - q / 2) * (p - q / 2)) / (q * q / 4 + 1))
					     : (mid + amp - (amp * (p - q - q / 2) * (p - q - q / 2)) / (q * q / 4 + 1));
			}
			if (i > 0) m_pG->DrawLine (x0 + i - 1, prevY, x0 + i, sy, Col);
			prevY = sy;
		}
	}
}

// ============================================================================
// Persistent Header (y=0..42), 6-Encoder Strip (y=374..431), Nav Bar (y=434..479)
// ============================================================================
static void DrawProHelpIcon (C2DGraphics *pG, int cx, int cy, boolean bActive)
{
	// Outer recessed hardware bezel & subtle glow halo when active
	pG->DrawCircle (cx, cy, 15, bActive ? COLOR2D (96, 62, 10) : COLOR2D (10, 14, 20));
	// Inner disc fill
	T2DColor fill = bActive ? COL_AMBER : COLOR2D (26, 40, 60);
	T2DColor rim  = bActive ? COLOR2D (255, 224, 130) : COL_CYAN;
	T2DColor ink  = bActive ? COL_BLACK : COLOR2D (235, 248, 255);
	pG->DrawCircle (cx, cy, 13, fill);
	pG->DrawCircleOutline (cx, cy, 13, rim);
	pG->DrawCircleOutline (cx, cy, 12, bActive ? COL_AMBER : COLOR2D (20, 110, 150));

	// Subtle top specular highlight
	pG->DrawLine (cx - 5, cy - 10, cx + 4, cy - 10, bActive ? COLOR2D (255, 240, 185) : COLOR2D (80, 185, 220));

	// Crisp centered geometric '?' (2px thick, balanced optically inside r=13)
	pG->DrawRect (cx - 3, cy - 7, 6, 2, ink);
	pG->DrawRect (cx - 5, cy - 5, 2, 2, ink);
	pG->DrawRect (cx + 3, cy - 5, 2, 3, ink);
	pG->DrawRect (cx + 1, cy - 2, 2, 2, ink);
	pG->DrawRect (cx - 1, cy,     2, 3, ink);
	pG->DrawRect (cx - 1, cy + 5, 2, 2, ink);
}

static void DrawProLearnIcon (C2DGraphics *pG, int cx, int cy, boolean bActive)
{
	// Outer recessed hardware bezel & vivid magenta halo when active
	pG->DrawCircle (cx, cy, 15, bActive ? COLOR2D (110, 18, 56) : COLOR2D (10, 14, 20));
	T2DColor fill = bActive ? COLOR2D (240, 48, 120) : COLOR2D (26, 40, 60);
	T2DColor rim  = bActive ? COLOR2D (255, 196, 224) : COLOR2D (220, 88, 160);
	T2DColor ink  = bActive ? COL_BLACK : COLOR2D (245, 232, 240);
	pG->DrawCircle (cx, cy, 13, fill);
	pG->DrawCircleOutline (cx, cy, 13, rim);
	pG->DrawCircleOutline (cx, cy, 12, bActive ? COLOR2D (240, 48, 120) : COLOR2D (120, 40, 84));
	pG->DrawLine (cx - 5, cy - 10, cx + 4, cy - 10, bActive ? COLOR2D (255, 210, 230) : COLOR2D (175, 95, 140));
	// Crisp centered geometric 'L' (2px thick)
	pG->DrawRect (cx - 4, cy - 7, 3, 14, ink);
	pG->DrawRect (cx - 4, cy + 4, 9, 3,  ink);
}

void CEssenceUI::DrawHeader (const TUIState &State)
{
	m_pG->DrawRect (0, 0, 800, 42, COL_HDR_BG);
	m_pG->DrawLine (0, 42, 800, 42, COL_BORDER);

	// Logo badge
	m_pG->DrawRect (6, 7, 76, 28, COL_BLUE_DARK);
	m_pG->DrawRectOutline (6, 7, 76, 28, COL_CYAN);
	m_pG->DrawText (44, 14, COL_CYAN, "EssenceX", C2DGraphics::AlignCenter);

	// Active patch name (hidden on GLO and CRED system pages)
	if (State.Page != PageGlo && State.Page != PageCredits)
	{
		char nameBuf[24];
		const char *pName = State.pGetPatchName
			? State.pGetPatchName (State.nBank, State.nPatchIdx, nameBuf)
			: "Init";
		CString ps;
		ps.Format ("%c%03u %s", (char) ('A' + (State.nBank % 26)), State.nPatchIdx + 1, pName);
		m_pG->DrawText (90, 14, COL_TXT, (const char *) ps);
	}

	// Persistent PART 1..4 selector (replaced by GLOBAL / MICRO on GLO; hidden on CRED, DRUM SEQ & DRUM KIT)
	boolean bHideParts = (State.Page == PageGlo || State.Page == PageCredits ||
			      (State.Page == PageSeq && (State.nSeqSub == 2 || State.nSeqSub == 3)));
	if (!bHideParts)
	{
		for (unsigned p = 0; p < 4; p++)
		{
			unsigned px = 318 + p * 76;
			boolean bAct = (State.nActivePart == p);
			boolean bEn  = State.Parts[p].bEnabled;
			m_pG->DrawRect (px, 7, 72, 28, bAct ? COL_AMBER : COL_CARD_BG);
			m_pG->DrawRectOutline (px, 7, 72, 28, bAct ? COL_AMBER : (bEn ? COL_GREEN : COL_BORDER));
			m_pG->DrawRect (px + 5, 17, 6, 8, bEn ? (bAct ? COL_BLACK : COL_GREEN) : COL_BORDER);
			CString pl;
			pl.Format ("%s %u", T (K_PART), p + 1);
			m_pG->DrawText (px + 42, 14, bAct ? COL_BLACK : (bEn ? COL_TXT : COL_TXT_DIM),
					(const char *) pl, C2DGraphics::AlignCenter);
		}
	}
	else if (State.Page == PageGlo)
	{
		DrawPillButton (242, 7, 72, 28, T (K_GLO_SUB_GLOBAL), State.nGloSub == 0, COL_CYAN);
		DrawPillButton (318, 7, 72, 28, T (K_GLO_SUB_MICRO),  State.nGloSub == 1, COL_AMBER);
		DrawPillButton (394, 7, 72, 28, T (K_GLO_SUB_VEL),    State.nGloSub == 3, COL_CYAN);
		DrawPillButton (470, 7, 72, 28, T (K_GLO_SUB_MIDI),   State.nGloSub == 2, COL_GREEN);
		DrawPillButton (546, 7, 72, 28, T (K_GLO_SUB_LEARN),  State.nGloSub == 4, COLOR2D (240, 80, 160));
	}

	// BPM + compact L/R meters + persistent circular (L) Learn & (?) Help buttons (top-right on EVERY page)
	CString bpm;
	bpm.Format ("%u BPM", State.pSeq ? State.pSeq->GetBPM () : State.nBPM);
	m_pG->DrawText (621, 14, COL_TXT_DIM, (const char *) bpm);

	unsigned mL = (State.nPeakL * 40u) / 100u;
	unsigned mR = (State.nPeakR * 40u) / 100u;
	m_pG->DrawRect (684, 12, 40, 7, COL_BG);
	m_pG->DrawRect (684, 23, 40, 7, COL_BG);
	if (mL > 0) m_pG->DrawRect (684, 12, mL, 7, mL > 33 ? COL_RED : COL_GREEN);
	if (mR > 0) m_pG->DrawRect (684, 23, mR, 7, mR > 33 ? COL_RED : COL_GREEN);

	// Circular (L) MIDI Learn icon at (744, 21) and (?) Help icon at (778, 21)
	DrawProLearnIcon (m_pG, 744, 21, State.bMidiLearnMode);
	DrawProHelpIcon  (m_pG, 778, 21, State.bHelpMode);
}

void CEssenceUI::DrawEncoderStrip (const TUIState &State)
{
	m_pG->DrawRect (0, 373, 800, 59, COL_STRIP_BG);
	m_pG->DrawLine (0, 373, 800, 373, COL_BORDER);

	for (unsigned i = 0; i < 6; i++)
	{
		unsigned x = 4 + i * 132;
		const char *pLbl = "";
		char vBuf[16];
		int val = 0, minV = 0, maxV = 127;
		boolean bBip = FALSE;
		GetStripItem (State, i, pLbl, vBuf, val, minV, maxV, bBip);

		if (pLbl[0] == '\0')
		{
			m_pG->DrawRect (x, 377, 128, 51, COL_STRIP_BG);
			m_pG->DrawRectOutline (x, 377, 128, 51, COL_BORDER);
			continue;
		}

		boolean bSel = (State.nSelectedKnob == (int) i);
		m_pG->DrawRect (x, 377, 128, 51, bSel ? COL_CARD_SEL : COL_CARD_BG);
		m_pG->DrawRectOutline (x, 377, 128, 51, bSel ? COL_BORDER_SEL : COL_BORDER);

		DrawBadge (x + 5, 383, i, TRUE);
		m_pG->DrawText (x + 28, 384, bSel ? COL_TXT : COL_TXT_DIM, pLbl);
		m_pG->DrawText (x + 123, 399, COL_CYAN, vBuf, C2DGraphics::AlignRight);
		DrawBarGauge (x + 5, 416, 118, 7, val, minV, maxV, bBip, s_BadgeCols[i]);
	}
}

void CEssenceUI::DrawTabBar (const TUIState &State)
{
	m_pG->DrawRect (0, 434, 800, 46, COL_TAB_BG);
	m_pG->DrawLine (0, 434, 800, 434, COL_BORDER);

	// 15 tabs across 800 px -> 50 px wide, 52 px pitch (PageLive first!)
	for (unsigned i = 0; i < PageCount; i++)
	{
		unsigned x = 10 + i * 52;
		boolean bAct = (State.Page == (TUIPage) i);
		T2DColor actCol = (i == 0) ? COL_AMBER : COL_CYAN;
		m_pG->DrawRect (x, 439, 50, 36, bAct ? actCol : COL_CARD_BG);
		m_pG->DrawRectOutline (x, 439, 50, 36, bAct ? actCol : COL_BORDER);
		m_pG->DrawText (x + 25, 450, bAct ? COL_BG : COL_TXT_DIM,
				T ((TI18nKey) (K_TAB_LIVE + i)), C2DGraphics::AlignCenter);
	}
}

// ============================================================================
// Pages (Workspace: y = 44..371)
// ============================================================================
void CEssenceUI::DrawLivePage (const TUIState &State)
{
	if (!State.pSong) return;
	const CSongEngine &Sg = *State.pSong;
	const TSong &song = Sg.GetSong ();
	boolean bPlay = Sg.IsPlaying ();
	unsigned curR = Sg.GetCurrentRow ();
	unsigned cntR = song.ucRowCount ? song.ucRowCount : 1u;
	unsigned curRep = Sg.GetCurrentRep () + 1u;
	unsigned maxRep = (curR < cntR) ? song.Rows[curR].ucReps : 1u;

	// Band 1: Stage Status Banner + 4 Beat LEDs + Nudge/Tap + Transport (y = 46..90)
	m_pG->DrawRect (10, 46, 780, 44, bPlay ? COLOR2D (14, 34, 24) : COL_CARD_BG);
	m_pG->DrawRectOutline (10, 46, 780, 44, bPlay ? COL_GREEN : COL_AMBER);
	m_pG->DrawText (18, 51, COL_AMBER, song.Name);

	// 4 on-screen Beat LEDs (mirroring front-panel PERF/PATCH/VOICE/GLOBAL LED chaser)
	for (unsigned b = 0; b < 4; b++)
	{
		int lx = 186 + (int) b * 28;
		boolean bOn = (State.bLiveTransportPlaying && State.nLiveBeat == b);
		T2DColor lc = (b == 0) ? COL_AMBER : COL_GREEN;
		m_pG->DrawRect (lx, 52, 24, 11, bOn ? lc : COL_BG);
		m_pG->DrawRectOutline (lx, 52, 24, 11, bOn ? lc : COL_BORDER);
	}

	CString stat;
	if (maxRep == 0)
		stat.Format ("R%02u/%02u  %s INF  %u BPM", curR + 1u, cntR, T (K_SONG_LOOP), State.nBPM);
	else
		stat.Format ("R%02u/%02u  %s %u/%u  %u BPM", curR + 1u, cntR, T (K_SONG_REPS), curRep, maxRep, State.nBPM);
	m_pG->DrawText (18, 69, bPlay ? COL_GREEN : COL_TXT_DIM, (const char *) stat);

	// Nudge - / TAP / Nudge +
	DrawPillButton (310, 51, 38, 34, "-",   State.nLiveNudgeDir < 0, COL_AMBER);
	DrawPillButton (352, 51, 58, 34, "TAP", FALSE, COL_CYAN);
	DrawPillButton (414, 51, 38, 34, "+",   State.nLiveNudgeDir > 0, COL_AMBER);

	// Transport
	DrawPillButton (460, 51, 74, 34, T (K_SONG_PREV), FALSE, COL_CYAN);
	DrawPillButton (538, 51, 78, 34, T (K_SONG_LOOP), Sg.IsRowLoop (), COL_AMBER);
	DrawPillButton (620, 51, 74, 34, T (K_SONG_NEXT), FALSE, COL_CYAN);
	DrawPillButton (698, 51, 86, 34, bPlay ? "STOP" : "PLAY", bPlay, COL_GREEN);

	// Band 2: Section label + Live Transpose + Encoder [6] Macro switch + Bank < / > (y = 96..122)
	m_pG->DrawText (14, 102, COL_TXT_DIM, T (K_LIVE_SECTIONS));

	int curTr = Sg.GetLiveTranspose ();
	int tgtTr = Sg.GetTargetLiveTranspose ();
	boolean bTrPend = Sg.HasPendingLiveTranspose ();
	char tb1[12], tb2[12];
	FormatSigned (curTr, tb1, sizeof (tb1));
	FormatSigned (tgtTr, tb2, sizeof (tb2));
	CString trTxt;
	if (bTrPend) trTxt.Format ("TR %s>%s", tb1, tb2);
	else         trTxt.Format ("TR %s", tb1);
	DrawPillButton (146, 96, 56,  26, "-12", FALSE, COL_CYAN);
	DrawPillButton (206, 96, 48,  26, "-1",  FALSE, COL_CYAN);
	DrawPillButton (258, 96, 132, 26, (const char *) trTxt, (curTr != 0 || bTrPend), bTrPend ? COL_AMBER : COL_CYAN);
	DrawPillButton (394, 96, 48,  26, "+1",  FALSE, COL_CYAN);
	DrawPillButton (446, 96, 56,  26, "+12", FALSE, COL_CYAN);

	static const char *const s_E6Lbl[3] = { "[6] SPACE", "[6] DECAY", "[6] BPM" };
	boolean bE6Active = (State.ucLiveSpace > 0 || State.cLiveDecay != 0);
	DrawPillButton (512, 96, 140, 26, s_E6Lbl[State.ucLiveEnc6Mode % 3u], bE6Active, (State.ucLiveEnc6Mode == 2) ? COL_AMBER : COL_CYAN);

	unsigned top = (State.nLiveTopRow < cntR) ? State.nLiveTopRow : 0u;
	if (cntR > 8u)
	{
		DrawPillButton (660, 96, 60, 26, "<", top > 0, COL_CYAN);
		DrawPillButton (728, 96, 62, 26, ">", top + 8u < cntR, COL_CYAN);
	}

	// Band 3: 8 Quantized Section Jump Pads (2x4, y = 126..224, full 189x46 size)
	for (unsigned i = 0; i < 8; i++)
	{
		unsigned rIdx = top + i;
		unsigned col = i % 4;
		unsigned row = i / 4;
		int px = 10 + (int) col * 197;
		int py = 126 + (int) row * 52;
		if (rIdx >= cntR)
		{
			m_pG->DrawRect (px, py, 189, 46, COLOR2D (16, 18, 22));
			m_pG->DrawRectOutline (px, py, 189, 46, COL_BORDER);
			continue;
		}
		boolean bNow = (bPlay && rIdx == curR);
		boolean bQ   = (Sg.HasPendingJump () && Sg.GetPendingJump () == rIdx);
		const TSongRow &rw = song.Rows[rIdx];
		m_pG->DrawRect (px, py, 189, 46, bNow ? COL_GREEN : (bQ ? COL_AMBER : COL_CARD_BG));
		m_pG->DrawRectOutline (px, py, 189, 46, bNow ? COL_GREEN : (bQ ? COL_AMBER : COL_CYAN));
		CString l1;
		if (rw.ucReps == 0) l1.Format ("%02u  INF", rIdx + 1u);
		else                l1.Format ("%02u  x%u", rIdx + 1u, (unsigned) rw.ucReps);
		m_pG->DrawText (px + 12, py + 8, (bNow || bQ) ? COL_BG : COL_TXT, (const char *) l1);
		CString l2;
		char tb[12];
		FormatSigned ((int) rw.cTranspose + curTr, tb, sizeof (tb));
		static const char *const s_Blk[5] = { "ALL", "1-16", "17-32", "33-48", "49-64" };
		l2.Format ("%s  TR%s", s_Blk[rw.ucBlock % 5u], tb);
		m_pG->DrawText (px + 12, py + 26, (bNow || bQ) ? COL_BG : COL_TXT_DIM, (const char *) l2);
	}

	// Band 4: 6 Live Mute Pads (P1 | P2 | P3 | P4 | BD | DRUM) + M.QNT (y = 234..288)
	unsigned mm = Sg.GetLiveMuteMask ();
	unsigned pm = Sg.GetPendingMuteToggle ();
	static const unsigned s_PadBit[6] = { 0, 1, 2, 3, 5, 4 };
	static const char *const s_PadLbl[6] = { "P1", "P2", "P3", "P4", "BD", "DRUM" };
	for (unsigned i = 0; i < 6; i++)
	{
		unsigned bit = s_PadBit[i];
		boolean bMuted = (mm & (1u << bit)) != 0;
		boolean bArmed = (pm & (1u << bit)) != 0;
		int mx = 10 + (int) i * 114;
		T2DColor baseCol = (i == 4) ? COL_RED : ((i == 5) ? COL_AMBER : COL_GREEN);
		T2DColor bgCol   = bMuted ? COL_CARD_BG : baseCol;
		T2DColor outCol  = bArmed ? COL_AMBER : (bMuted ? COL_RED : baseCol);
		m_pG->DrawRect (mx, 234, 108, 54, bgCol);
		m_pG->DrawRectOutline (mx, 234, 108, 54, outCol);
		if (bArmed) m_pG->DrawRectOutline (mx + 1, 235, 106, 52, COL_AMBER);
		m_pG->DrawText (mx + 54, 244, bMuted ? (bArmed ? COL_AMBER : COL_RED) : COL_BG, s_PadLbl[i], C2DGraphics::AlignCenter);

		CString sub;
		if (bArmed)
		{
			sub = bMuted ? "->ON" : "->MUTE";
		}
		else if (i < 4 && State.cLiveCut[i] != 0)
		{
			char cb[12];
			FormatSigned ((int) State.cLiveCut[i], cb, sizeof (cb));
			sub.Format ("CUT %s", cb);
		}
		else
		{
			sub = bMuted ? "MUTE" : "ON";
		}
		m_pG->DrawText (mx + 54, 264, bArmed ? COL_AMBER : (bMuted ? COL_RED : COL_BG), (const char *) sub, C2DGraphics::AlignCenter);
	}

	boolean bMQ = Sg.IsMuteQuantized ();
	m_pG->DrawRect (696, 234, 94, 54, bMQ ? COL_AMBER : COL_CARD_BG);
	m_pG->DrawRectOutline (696, 234, 94, 54, bMQ ? COL_AMBER : COL_BORDER);
	m_pG->DrawText (743, 244, bMQ ? COL_BG : COL_TXT, "M.QNT", C2DGraphics::AlignCenter);
	m_pG->DrawText (743, 264, bMQ ? COL_BG : COL_TXT_DIM, bMQ ? "BAR" : "NOW", C2DGraphics::AlignCenter);

	// Band 5: Momentary Performance FX Row: ROLL | QNT | FILL | RST FX (y = 298..358)
	boolean bRoll     = Sg.IsRollActive ();
	boolean bRollWait = Sg.IsRollWaiting ();
	boolean bRollRel  = Sg.IsRollReleasing ();
	boolean bQnt      = Sg.IsRollQuantized ();
	boolean bFill     = Sg.IsFillActive ();
	boolean bFillWait = Sg.IsFillWaiting ();
	boolean bRstWait  = Sg.IsResetFXWaiting ();
	boolean bAnyLiveFX = (State.cLiveCut[0] != 0 || State.cLiveCut[1] != 0 || State.cLiveCut[2] != 0 ||
			      State.cLiveCut[3] != 0 || State.cLiveDJFilter != 0 || State.ucLiveSpace > 0 ||
			      State.cLiveDecay != 0 || curTr != 0 || bTrPend || (mm & SONG_MUTE_BD) != 0 || pm != 0);

	static const char *const s_RollLbl[4] = { "1/4", "1/8", "1/16", "1/32" };
	CString rollTxt;
	if (bRollWait)     rollTxt.Format ("%s  QNT...", T (K_LIVE_ROLL));
	else if (bRollRel) rollTxt.Format ("%s  %s...", T (K_LIVE_ROLL), s_RollLbl[Sg.GetRollStage () & 3u]);
	else if (bRoll)    rollTxt.Format ("%s  %s", T (K_LIVE_ROLL), s_RollLbl[Sg.GetRollStage () & 3u]);
	else               rollTxt.Format ("%s  (HOLD)", T (K_LIVE_ROLL));
	DrawPillButton (10,  298, 256, 60, (const char *) rollTxt, bRoll, (bRollWait || bRollRel) ? COL_AMBER : COL_RED);
	DrawPillButton (274, 298, 86,  60, bQnt ? "QNT" : "FREE", bQnt, COL_AMBER);
	CString fillTxt;
	if (bFillWait) fillTxt.Format ("%s  QNT...", T (K_LIVE_FILL));
	else           fillTxt = T (K_LIVE_FILL);
	DrawPillButton (368, 298, 266, 60, (const char *) fillTxt, bFill, bFillWait ? COL_AMBER : COL_CYAN);
	DrawPillButton (642, 298, 148, 60, bRstWait ? "RST QNT..." : "RST FX", (bRstWait || bAnyLiveFX), bRstWait ? COL_AMBER : COL_GREEN);
}

void CEssenceUI::DrawHomePage (const TUIState &State)
{
	// 2x2 overview grid (Virus TI live dashboard!)
	// Top-Left: OSCILLATORS
	m_pG->DrawRect (10, 50, 385, 152, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 50, 385, 152, COL_BORDER);
	m_pG->DrawText (22, 58, COL_CYAN, T (K_HOME_OSC));
	DrawOscWave (22, 78, 170, 72, State.Patch[17], State.Patch[18], COL_CYAN);
	DrawOscWave (204, 78, 178, 72, State.Patch[22], State.Patch[23], COL_GREEN);
	CString s;
	s.Format ("O1 SHP %u  PW %u  WAV %u", State.Patch[17], State.Patch[18], State.Patch[19]);
	m_pG->DrawText (22, 160, COL_TXT, (const char *) s);
	s.Format ("O2 SHP %u  FM %u  SUB %u", State.Patch[22], State.Patch[27], State.Patch[34]);
	m_pG->DrawText (22, 179, COL_TXT_DIM, (const char *) s);

	// Top-Right: FILTER
	m_pG->DrawRect (405, 50, 385, 152, COL_CARD_BG);
	m_pG->DrawRectOutline (405, 50, 385, 152, COL_BORDER);
	m_pG->DrawText (417, 58, COL_CYAN, T (K_HOME_FILTER));
	DrawFilterCurve (417, 78, 360, 72, State.Patch[40], State.Patch[42], State.Patch[51], COL_CYAN);
	s.Format ("%s / %s  CUT %u  RES %u",
		  s_Flt1Modes[State.Patch[51] & 7], s_FltRout[State.Patch[53] & 3],
		  State.Patch[40], State.Patch[42]);
	m_pG->DrawText (417, 160, COL_TXT, (const char *) s);
	s.Format ("ENV %u  F2 %u  DRV %u", State.Patch[44], State.Patch[41], State.Patch[36]);
	m_pG->DrawText (417, 179, COL_TXT_DIM, (const char *) s);

	// Bottom-Left: ENVELOPES
	m_pG->DrawRect (10, 212, 385, 152, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 212, 385, 152, COL_BORDER);
	m_pG->DrawText (22, 220, COL_CYAN, T (K_HOME_ENV));
	DrawADSRCurve (22, 240, 175, 72, State.Patch[59], State.Patch[60], State.Patch[61], State.Patch[63], COL_GREEN);
	DrawADSRCurve (206, 240, 176, 72, State.Patch[54], State.Patch[55], State.Patch[56], State.Patch[58], COL_CYAN);
	s.Format ("AMP  A%u D%u S%u R%u", State.Patch[59], State.Patch[60], State.Patch[61], State.Patch[63]);
	m_pG->DrawText (22, 322, COL_GREEN, (const char *) s);
	s.Format ("FLT  A%u D%u S%u R%u", State.Patch[54], State.Patch[55], State.Patch[56], State.Patch[58]);
	m_pG->DrawText (22, 341, COL_CYAN, (const char *) s);

	// Bottom-Right: LFO, FX & TELEMETRY
	m_pG->DrawRect (405, 212, 385, 152, COL_CARD_BG);
	m_pG->DrawRectOutline (405, 212, 385, 152, COL_BORDER);
	m_pG->DrawText (417, 220, COL_CYAN, T (K_HOME_LFO_FX_ENG));
	DrawLFOWave (417, 240, 150, 58, State.Patch[68], COL_AMBER);
	s.Format ("LFO1 %s R%u", s_LfoShp[State.Patch[68] % 6], State.Patch[67]);
	m_pG->DrawText (580, 248, COL_TXT, (const char *) s);
	s.Format ("LFO2 %s R%u", s_LfoShp[State.Patch[80] % 6], State.Patch[79]);
	m_pG->DrawText (580, 270, COL_TXT_DIM, (const char *) s);
	s.Format ("FX: %s SND %u  CH %u  PH %u",
		  s_DrMode[State.Patch[112] % 5], State.Patch[113], State.Patch[105], State.Patch[212]);
	m_pG->DrawText (417, 312, COL_TXT, (const char *) s);
	s.Format ("%s: %2d   CPU: %2u%%   USB: %s",
		  T (K_HOME_VOICES), State.nVoicesActive, State.nCPUPercent,
		  State.bUSBMIDIOK ? T (K_HOME_MIDI_OK) : T (K_HOME_WAIT));
	m_pG->DrawText (417, 338, State.nCPUPercent > 85 ? COL_RED : COL_GREEN, (const char *) s);
}

void CEssenceUI::DrawPerfPage (const TUIState &State)
{
	// Exact 4 side-by-side vertical console channel strips (matches Virus TI mockup!)
	for (unsigned p = 0; p < 4; p++)
	{
		const TPerfPartUI &Pt = State.Parts[p];
		unsigned x = 10 + p * 197;
		unsigned y = 48;
		unsigned w = 188;
		unsigned h = 318;
		boolean bSel = (State.nActivePart == p);

		boolean bPolyAlert = (Pt.bEnabled && State.bPartPolyLimit[p] && State.bPolyBlinkOn);
		m_pG->DrawRect (x, y, w, h, bSel ? COL_PART_SEL_BG : COL_PART_BG);
		if (bPolyAlert)
		{
			m_pG->DrawRectOutline (x, y, w, h, COL_RED);
			m_pG->DrawRectOutline (x + 1, y + 1, w - 2, h - 2, COL_RED);
			m_pG->DrawRectOutline (x + 2, y + 2, w - 4, h - 4, COL_RED);
		}
		else
		{
			m_pG->DrawRectOutline (x, y, w, h, bSel ? COL_AMBER : COL_BORDER);
			if (bSel)
			{
				m_pG->DrawRectOutline (x + 1, y + 1, w - 2, h - 2, COL_AMBER);
				m_pG->DrawRectOutline (x + 2, y + 2, w - 4, h - 4, COL_AMBER);
			}
		}

		// Strip header band: solid AMBER with pure black text when selected!
		m_pG->DrawRect (x + 1, y + 1, w - 2, 26, bSel ? COL_AMBER : COLOR2D (16, 21, 28));
		if (!bSel)
		{
			m_pG->DrawLine (x + 1, y + 27, x + w - 2, y + 27, COL_BORDER);
		}
		CString ps;
		ps.Format ("%s %u", T (K_PART), p + 1);
		m_pG->DrawText (x + 10, y + 7, bSel ? COL_BLACK : COL_TXT, (const char *) ps);

		// Patch box with crisp active border
		m_pG->DrawRect (x + 8, y + 32, w - 16, 28, COL_BG);
		m_pG->DrawRectOutline (x + 8, y + 32, w - 16, 28, bSel ? COL_AMBER : COL_BORDER);
		char nameBuf[24];
		const char *pName = State.pGetPatchName
			? State.pGetPatchName (Pt.nBank, Pt.nPatchIdx, nameBuf) : "Init";
		// Keep short name crisp inside box
		char shortName[12];
		CopyStr (shortName, pName, 12);
		CString pn;
		pn.Format ("%c%03u %s", (char) ('A' + (Pt.nBank % 26)), Pt.nPatchIdx + 1, shortName);
		m_pG->DrawText (x + 14, y + 40, Pt.bEnabled ? COL_TXT : COL_TXT_DIM, (const char *) pn);

		// Compact routing & split grid (tappable!)
		char kLo[8], kHi[8], trBuf[10], panBuf[10];
		FormatNoteName (Pt.ucKeyLo, kLo);
		FormatNoteName (Pt.ucKeyHi, kHi);
		FormatSigned ((int) Pt.cTranspose, trBuf, 10);
		FormatPan (Pt.ucPan, panBuf, 10);

		CString chS;
		if (Pt.ucMIDICh == 0) chS = "OMNI"; else chS.Format ("%02u", (unsigned) Pt.ucMIDICh);
		m_pG->DrawText (x + 10, y + 69, COL_TXT_DIM, T (K_MULTI_CH));
		m_pG->DrawText (x + 34, y + 69, Pt.ucMIDICh == 0 ? COL_TXT : COL_CYAN, (const char *) chS);

		static const char *const s_OutLbl[4] = { "1-2", "3-4", "5-6", "7-8" };
		m_pG->DrawText (x + 78, y + 69, COL_TXT_DIM, T (K_MULTI_OUT));
		m_pG->DrawText (x + 110, y + 69, Pt.ucOutput == 0 ? COL_GREEN : COL_AMBER, s_OutLbl[Pt.ucOutput & 3]);

		boolean bTrAct = (bSel && State.bPerfEnc6IsTR);
		m_pG->DrawText (x + 10, y + 89, bTrAct ? COL_AMBER : COL_TXT_DIM, T (K_MULTI_TR));
		m_pG->DrawText (x + 34, y + 89, bTrAct ? COL_AMBER : (Pt.cTranspose != 0 ? COL_CYAN : COL_TXT), trBuf);

		m_pG->DrawText (x + 78, y + 89, COL_TXT_DIM, T (K_MULTI_PAN));
		m_pG->DrawText (x + 110, y + 89, Pt.ucPan != 64 ? COL_GREEN : COL_TXT, panBuf);

		// Compact KEY range pill button (opens full-width 88-key swipe keyboard!)
		boolean bRestricted = (Pt.ucKeyLo > 0 || Pt.ucKeyHi < 127);
		CString kr; kr.Format ("KEY %s..%s", kLo, kHi);
		m_pG->DrawRect (x + 8, y + 109, w - 16, 18, bRestricted ? COLOR2D (46, 36, 12) : COL_BG);
		m_pG->DrawRectOutline (x + 8, y + 109, w - 16, 18, bRestricted ? COL_AMBER : COL_BORDER);
		m_pG->DrawText (x + w / 2, y + 110, bRestricted ? COL_AMBER : COL_CYAN, (const char *) kr, C2DGraphics::AlignCenter);

		// === Dual Vertical Segmented LED Meters ===
		unsigned mBaseY = y + 228;
		unsigned nSegs = 12;
		unsigned litL = Pt.bEnabled ? ((Pt.nPeakL * nSegs + 50) / 100) : 0;
		unsigned litR = Pt.bEnabled ? ((Pt.nPeakR * nSegs + 50) / 100) : 0;
		if (litL > nSegs) litL = nSegs;
		if (litR > nSegs) litR = nSegs;
		for (unsigned s = 0; s < nSegs; s++)
		{
			unsigned sy = mBaseY - s * 7;
			T2DColor onCol = (s >= 10) ? COL_RED : (s >= 7 ? COL_GREEN : COL_CYAN);
			T2DColor offCol = Pt.bEnabled ? COLOR2D (26, 34, 44) : COLOR2D (42, 16, 20);
			m_pG->DrawRect (x + 18, sy, 14, 5, (s < litL) ? onCol : offCol);
			m_pG->DrawRect (x + 36, sy, 14, 5, (s < litR) ? onCol : offCol);
		}

		// === Vertical Volume Fader ===
		int fx = (int) x + 84;
		int fTop = (int) y + 142;
		int fH = 88;
		m_pG->DrawRect (fx - 2, fTop, 4, fH, Pt.bEnabled ? COLOR2D (24, 32, 42) : COLOR2D (48, 16, 20));
		m_pG->DrawLine (fx - 10, fTop + fH / 2, fx - 5, fTop + fH / 2, COL_BORDER);
		m_pG->DrawLine (fx + 5,  fTop + fH / 2, fx + 10, fTop + fH / 2, COL_BORDER);
		int knobY = fTop + fH - ((int) Pt.ucVol * fH) / 127;
		m_pG->DrawRect (fx - 15, knobY - 9, 30, 18, bSel ? (Pt.bEnabled ? COL_AMBER : COL_RED) : COLOR2D (42, 52, 66));
		m_pG->DrawRectOutline (fx - 15, knobY - 9, 30, 18, Pt.bEnabled ? (bSel ? COL_AMBER : COL_TXT_DIM) : COL_RED);
		m_pG->DrawLine (fx - 8, knobY, fx + 8, knobY, bSel ? COL_BLACK : COL_TXT);

		// === Right VOL readout + uniform dot-grid level scale (red when muted) ===
		m_pG->DrawText (x + 124, y + 139, Pt.bEnabled ? COL_TXT_DIM : COL_RED, T (K_MULTI_VOL));
		CString vs;
		vs.Format ("%u", (unsigned) Pt.ucVol);
		m_pG->DrawText (x + 124, y + 157, Pt.bEnabled ? COL_TXT : COL_RED, (const char *) vs);
		unsigned vBars = ((unsigned) Pt.ucVol * 8u) / 127u;
		for (unsigned b = 0; b < 8; b++)
		{
			unsigned by = y + 226 - b * 6;
			T2DColor dc = Pt.bEnabled
				? ((b < vBars) ? COL_CYAN_DIM : COLOR2D (24, 30, 38))
				: COLOR2D (64, 18, 22);
			m_pG->DrawRect (x + 124, by, 44, 4, dc);
		}

		// === ON / M  and  S (SOLO) buttons ===
		DrawPillButton (x + 12, y + 244, 78, 32,
				Pt.bEnabled ? T (K_ON) : T (K_MULTI_MUTE), TRUE,
				Pt.bEnabled ? COL_GREEN : COL_RED);
		DrawPillButton (x + 98, y + 244, 78, 32,
				"S", Pt.bSolo, COL_AMBER);

		m_pG->DrawLine (x + 8, y + 286, x + w - 8, y + 286, COL_BORDER);

		// === Bottom CPU % & Voices telemetry ===
		CString cpuS;
		cpuS.Format ("CPU %2u%%", Pt.nCPU);
		m_pG->DrawText (x + 12, y + 295, Pt.nCPU > 85 ? COL_RED : COL_TXT, (const char *) cpuS);
		CString voxS;
		voxS.Format ("V:%2d", Pt.nVoices);
		m_pG->DrawText (x + w - 12, y + 295, COL_TXT_DIM, (const char *) voxS, C2DGraphics::AlignRight);
	}
}

void CEssenceUI::DrawPatchPage (const TUIState &State)
{
	char bChar = (char) ('A' + (State.nBank % 26));
	// Left column: 26-Bank selector (< BANK A..Z >) + 8-row list
	DrawPillButton (10, 50, 44, 34, "<", FALSE, COL_CYAN);
	CString bkLbl;
	bkLbl.Format ("%s %c%s", T (K_BRWS_BANK), bChar, State.nBank < 2 ? " *" : "");
	DrawPillButton (58, 50, 158, 34, (const char *) bkLbl, TRUE, COL_CYAN);
	DrawPillButton (220, 50, 44, 34, ">", FALSE, COL_CYAN);

	for (unsigned i = 0; i < 8; i++)
	{
		unsigned idx = (State.nBrowserTop + i) & 127;
		unsigned y = 92 + i * 30;
		boolean bSel = (idx == State.nPatchIdx);
		boolean bUsed = State.pIsSlotUsed ? State.pIsSlotUsed (State.nBank, idx) : TRUE;
		char nbuf[24];
		const char *pName = State.pGetPatchName ? State.pGetPatchName (State.nBank, idx, nbuf) : "Init";
		CString line;
		if (bUsed) line.Format ("%c%03u  %s", bChar, idx + 1, pName);
		else       line.Format ("%c%03u  --- %s ---", bChar, idx + 1, T (K_EMPTY));
		m_pG->DrawRect (10, y, 254, 27, bSel ? COL_CYAN : COL_CARD_BG);
		m_pG->DrawRectOutline (10, y, 254, 27, bSel ? COL_CYAN : COL_BORDER);
		m_pG->DrawText (18, y + 6, bSel ? COL_BG : (bUsed ? COL_TXT : COL_TXT_DIM), (const char *) line);
	}

	DrawPillButton (10, 336, 124, 30, T (K_BRWS_PG_UP), FALSE, COL_CYAN);
	DrawPillButton (140, 336, 124, 30, T (K_BRWS_PG_DN), FALSE, COL_CYAN);

	// Right panel: [VIEW] / [MANAGE]
	boolean bManage = (State.nBrwsMode != 0);
	DrawPillButton (276, 50, 252, 30, T (K_BRWS_PREVIEW), !bManage, COL_CYAN);
	DrawPillButton (534, 50, 256, 30, T (K_BRWS_MANAGE), bManage, COL_AMBER);

	m_pG->DrawRect (276, 86, 514, 280, COL_CARD_BG);
	m_pG->DrawRectOutline (276, 86, 514, 280, bManage ? COL_AMBER : COL_CYAN_DIM);

	if (!bManage)
	{
		char nbuf[24];
		const char *pName = State.pGetPatchName ? State.pGetPatchName (State.nBank, State.nPatchIdx, nbuf) : "Init";
		boolean bUsed = State.pIsSlotUsed ? State.pIsSlotUsed (State.nBank, State.nPatchIdx) : TRUE;
		CString code;
		code.Format ("%c%03u  %s  (%s %u)%s%s%s", bChar, State.nPatchIdx + 1,
			     bUsed ? pName : T (K_EMPTY), T (K_PART), State.nActivePart + 1,
			     State.nBank < 2 ? " [" : "",
			     State.nBank < 2 ? T (K_FACT) : "",
			     State.nBank < 2 ? "]" : "");
		m_pG->DrawText (296, 100, COL_CYAN, (const char *) code);
		DrawPillButton (676, 94, 94, 26, T (K_RENAME), FALSE, COL_AMBER);

		DrawOscWave (296, 126, 228, 84, State.Patch[17], State.Patch[18], COL_CYAN);
		DrawFilterCurve (540, 126, 230, 84, State.Patch[40], State.Patch[42], State.Patch[51], COL_GREEN);
		DrawADSRCurve (296, 220, 474, 68, State.Patch[59], State.Patch[60], State.Patch[61], State.Patch[63], COL_AMBER);

		DrawPillButton (296, 306, 90, 42, T (K_BRWS_PREV), FALSE, COL_CYAN);
		DrawPillButton (394, 306, 90, 42, T (K_BRWS_NEXT), FALSE, COL_CYAN);
		DrawPillButton (492, 306, 86, 42, T (K_INIT), FALSE, COL_RED);
		DrawPillButton (586, 306, 90, 42, T (K_BRWS_SAVE), TRUE, COL_GREEN);
		DrawPillButton (684, 306, 88, 42, T (K_BRWS_RESTR), State.nBank < 2, COL_AMBER);
	}
	else
	{
		// Row 1: Save current patch to ANY Bank A..Z / Slot 1..128
		char dstChar = (char) ('A' + (State.nDstBank % 26));
		m_pG->DrawText (294, 102, COL_GREEN, T (K_BRWS_SAVE_TO));
		DrawPillButton (294, 124, 34, 34, "<", FALSE, COL_CYAN);
		CString db; db.Format ("%s %c", T (K_BRWS_BNK), dstChar);
		m_pG->DrawText (376, 134, COL_CYAN, (const char *) db, C2DGraphics::AlignCenter);
		DrawPillButton (424, 124, 34, 34, ">", FALSE, COL_CYAN);

		DrawPillButton (470, 124, 34, 34, "-", FALSE, COL_CYAN);
		CString ds; ds.Format ("%03u", State.nDstSlot + 1);
		m_pG->DrawText (538, 134, COL_TXT, (const char *) ds, C2DGraphics::AlignCenter);
		DrawPillButton (572, 124, 34, 34, "+", FALSE, COL_CYAN);
		DrawPillButton (620, 124, 154, 34, T (K_BRWS_SAVE_PATCH), TRUE, COL_GREEN);

		// Row 2: Copy Entire Bank SRC -> DST
		char srcChar = (char) ('A' + (State.nSrcBank % 26));
		m_pG->DrawLine (292, 172, 774, 172, COL_BORDER);
		CString cb; cb.Format ("%s:  %s %c  -->  %s %c  (128)", T (K_BRWS_COPY_BANK), T (K_BRWS_SRC), srcChar, T (K_BRWS_DST), dstChar);
		m_pG->DrawText (294, 182, COL_CYAN, (const char *) cb);
		DrawPillButton (294, 204, 152, 34, T (K_BRWS_COPY_BANK), TRUE, COL_CYAN);
		DrawPillButton (454, 204, 102, 34, T (K_BRWS_CLR_PTCH), TRUE, COL_RED);
		DrawPillButton (564, 204, 100, 34, T (K_BRWS_CLR_BANK), TRUE, COL_RED);
		DrawPillButton (672, 204, 102, 34, T (K_BRWS_RESTR_AB), State.nBank < 2, COL_AMBER);

		// Row 3: Copy Patch Range START..END of SRC -> DST
		m_pG->DrawLine (292, 250, 774, 250, COL_BORDER);
		CString cr; cr.Format ("%s:  %c[%03u..%03u]  -->  %c",
				       T (K_BRWS_COPY_RANGE),
				       srcChar, State.nRangeStart + 1, State.nRangeEnd + 1, dstChar);
		m_pG->DrawText (294, 260, COL_AMBER, (const char *) cr);
		DrawPillButton (294, 282, 34, 34, "-", FALSE, COL_AMBER);
		CString rs; rs.Format ("%s:%03u", T (K_BRWS_START), State.nRangeStart + 1);
		m_pG->DrawText (366, 292, COL_TXT, (const char *) rs, C2DGraphics::AlignCenter);
		DrawPillButton (404, 282, 34, 34, "+", FALSE, COL_AMBER);

		DrawPillButton (450, 282, 34, 34, "-", FALSE, COL_AMBER);
		CString re; re.Format ("%s:%03u", T (K_BRWS_END), State.nRangeEnd + 1);
		m_pG->DrawText (522, 292, COL_TXT, (const char *) re, C2DGraphics::AlignCenter);
		DrawPillButton (560, 282, 34, 34, "+", FALSE, COL_AMBER);

		DrawPillButton (608, 282, 166, 34, T (K_BRWS_COPY_RANGE), TRUE, COL_AMBER);

		// Toast status message + RENAME + USB .SYX bank importer
		DrawPillButton (294, 326, 96, 30, T (K_RENAME), FALSE, COL_AMBER);
		if (State.StatusMsg[0])
		{
			m_pG->DrawText (398, 334, COL_GREEN, State.StatusMsg);
		}
		if (State.bUSBDriveOK)
		{
			DrawPillButton (574, 326, 200, 30, T (K_BRWS_LOAD_SYX), TRUE, COL_CYAN);
		}
		else
		{
			m_pG->DrawRect (574, 326, 200, 30, COL_BG);
			m_pG->DrawRectOutline (574, 326, 200, 30, COL_BORDER);
			m_pG->DrawText (674, 334, COL_TXT_DIM, T (K_BRWS_NO_USB), C2DGraphics::AlignCenter);
		}
	}
}

void CEssenceUI::DrawSelCard (int x, int y, int w, int h, boolean bSel, T2DColor Accent)
{
	m_pG->DrawRect (x, y, w, h, bSel ? COL_CARD_SEL : COL_CARD_BG);
	m_pG->DrawRectOutline (x, y, w, h, bSel ? COL_AMBER : COL_BORDER);
	if (bSel)
	{
		m_pG->DrawRectOutline (x + 1, y + 1, w - 2, h - 2, COL_AMBER);
		m_pG->DrawRect (x, y, w, 3, COL_AMBER);
	}
	else
	{
		m_pG->DrawRect (x, y, w, 3, Accent);
	}
}

void CEssenceUI::DrawToast (const TUIState &State)
{
	if (!State.ToastMsg[0] || State.Modal != ModalNone) return;
	T2DColor ac = State.bToastWarn ? COL_AMBER : COL_GREEN;
	m_pG->DrawRect (200, 44, 400, 24, COLOR2D (14, 18, 26));
	m_pG->DrawRectOutline (200, 44, 400, 24, ac);
	m_pG->DrawText (400, 49, ac, State.ToastMsg, C2DGraphics::AlignCenter);
}

void CEssenceUI::DrawMouseCursor (const TUIState &State)
{
	if (!State.bMouseActive) return;
	int x = State.nMouseX;
	int y = State.nMouseY;
	if (x < 0) x = 0;
	if (x > 798) x = 798;
	if (y < 0) y = 0;
	if (y > 478) y = 478;
	// Crisp 12px arrow cursor (dark outline + white core + cyan tip)
	for (int dy = 0; dy < 14; dy++)
	{
		int w = (dy < 10) ? (dy + 1) : (14 - dy);
		if (w < 1) w = 1;
		m_pG->DrawLine (x, y + dy, x + w, y + dy, COL_BG);
		if (dy > 0 && dy < 12 && w > 2)
		{
			m_pG->DrawLine (x + 1, y + dy, x + w - 1, y + dy, COL_TXT);
		}
	}
	m_pG->DrawPixel (x, y, COL_CYAN);
	m_pG->DrawPixel (x + 1, y + 1, COL_CYAN);
}

struct TSubParam
{
	const char *pLbl;
	u8 ucByte;
	u8 ucMax;     // 1 = toggle pill, >1 = draggable slider (0..ucMax)
	boolean bBip; // display val - 64
	u8 ucCol;     // 0=CYAN, 1=GREEN, 2=AMBER, 3=RED
};

static const TSubParam s_OscExtraParams[10] = {
	{ "O1 KEYTRK",   21, 127, TRUE,  0 },
	{ "O2 WAVE",     24, 127, FALSE, 1 },
	{ "O2 SEMI",     25, 127, TRUE,  1 },
	{ "O2 KEYTRK",   31, 127, TRUE,  1 },
	{ "O2 SYNC",     28,   1, FALSE, 2 },
	{ "O2 FE->PCH",  29, 127, TRUE,  2 },
	{ "O2 FE->FM",   30, 127, TRUE,  2 },
	{ "SUB SHAPE",   35, 127, FALSE, 0 },
	{ "RING MOD",    38, 127, FALSE, 3 },
	{ "NOISE COL",   39, 127, TRUE,  1 }
};

static const TSubParam s_Osc3Params[4] = {
	{ "O3 MODE",    169,   7, FALSE, 2 },
	{ "O3 VOL",     170, 127, FALSE, 0 },
	{ "O3 SEMI",    171, 127, TRUE,  1 },
	{ "O3 DETUNE",  172, 127, TRUE,  1 }
};

static const TSubParam s_FiltAdvParams[6] = {
	{ "SAT TYPE",    49,  14, FALSE, 3 },
	{ "F2 ENV AMT",  45, 127, FALSE, 1 },
	{ "F2 KEYTRK",   47, 127, TRUE,  1 },
	{ "F1 ENV POL", 158,   1, FALSE, 0 },
	{ "F2 ENV POL", 159,   1, FALSE, 1 },
	{ "FILT BASE",  161, 127, FALSE, 2 }
};

static const TSubParam s_LfoModParams[16] = {
	// Left column box: LFO 1 (all 8)
	{ "L1 ENV",      69,   1, FALSE, 0 },
	{ "L1 MODE",     70,   1, FALSE, 0 },
	{ "L1 KEYTRK",   72, 127, FALSE, 0 },
	{ "L1 TRIG",     73, 127, FALSE, 0 },
	{ "L1->OSC2",    75, 127, TRUE,  0 },
	{ "L1->PW",      76, 127, TRUE,  0 },
	{ "L1->RESO",    77, 127, TRUE,  0 },
	{ "L1->FGAIN",   78, 127, TRUE,  0 },
	// Right column box: LFO 2 (all 8)
	{ "L2 ENV",      81,   1, FALSE, 1 },
	{ "L2 MODE",     82,   1, FALSE, 1 },
	{ "L2 KEYTRK",   84, 127, FALSE, 1 },
	{ "L2 TRIG",     85, 127, FALSE, 1 },
	{ "L2->FM",      87, 127, TRUE,  1 },
	{ "L2->CUT1",    88, 127, TRUE,  1 },
	{ "L2->CUT2",    89, 127, TRUE,  1 },
	{ "L2->PAN",     90, 127, TRUE,  1 }
};

static const TSubParam s_LfoClkParams[13] = {
	{ "L1 DEST",    207, 119, FALSE, 0 },
	{ "L1 AMT",     208, 127, TRUE,  0 },
	{ "L2 DEST",    209, 119, FALSE, 1 },
	{ "L2 AMT",     210, 127, TRUE,  1 },
	{ "L3 MODE",    137,   1, FALSE, 2 },
	{ "L3 KEYTRK",  138, 127, FALSE, 2 },
	{ "L3 FADE",    141, 127, FALSE, 2 },
	{ "TEMPO",      144, 127, FALSE, 3 },
	{ "CLK ARP",    145,  16, FALSE, 0 },
	{ "CLK LFO1",   146,  16, FALSE, 0 },
	{ "CLK LFO2",   147,  16, FALSE, 1 },
	{ "CLK DELAY",  148,  16, FALSE, 2 },
	{ "CLK LFO3",   149,  16, FALSE, 2 }
};

static const TSubParam s_VoiceParams[14] = {
	{ "PORTAMENTO",   5, 127, FALSE, 0 },
	{ "PATCH PAN",   10, 127, TRUE,  0 },
	{ "PATCH VOL",   91, 127, FALSE, 1 },
	{ "TRANSPOSE",   93, 127, TRUE,  2 },
	{ "KEY MODE",    94,   3, FALSE, 2 },
	{ "UNISON",      97,  16, FALSE, 2 },
	{ "UNI DETUNE",  98, 127, FALSE, 2 },
	{ "UNI SPREAD",  99, 127, FALSE, 2 },
	{ "UNI PHASE",  100, 127, FALSE, 2 },
	{ "SMOOTH",     153, 127, FALSE, 1 },
	{ "BEND UP",    154,  48, FALSE, 0 },
	{ "BEND DN",    155,  48, FALSE, 0 },
	{ "INIT PHASE", 163,   1, FALSE, 3 },
	{ "PUNCH",      164, 127, FALSE, 3 }
};

static const TSubParam s_VelParams[10] = {
	{ "V:O1 SHAPE", 175, 127, TRUE,  0 },
	{ "V:O2 SHAPE", 176, 127, TRUE,  1 },
	{ "V:PW",       177, 127, TRUE,  0 },
	{ "V:FM",       178, 127, TRUE,  2 },
	{ "V:FENV 1",   182, 127, TRUE,  0 },
	{ "V:FENV 2",   183, 127, TRUE,  1 },
	{ "V:RESO 1",   184, 127, TRUE,  0 },
	{ "V:RESO 2",   185, 127, TRUE,  1 },
	{ "V:AMP",      188, 127, TRUE,  1 },
	{ "V:PAN",      189, 127, TRUE,  2 }
};

static T2DColor SubCol (u8 c)
{
	if (c == 1) return COL_GREEN;
	if (c == 2) return COL_AMBER;
	if (c == 3) return COL_RED;
	return COL_CYAN;
}

static void FormatSubVal (const TSubParam &p, u8 raw, char *out, unsigned nMax)
{
	CString s;
	if (p.ucByte == 169u)      s = s_O3Modes[raw & 7u];
	else if (p.ucByte == 49u)  s = s_SatNames[(raw <= 14u) ? raw : 0u];
	else if (p.ucByte == 94u)  s = s_KeyModes[raw & 3u];
	else if (p.ucByte == 161u) { char nb[8]; FormatNoteName (raw, nb); s.Format ("%s (%u)", nb, (unsigned) raw); }
	else if (p.ucByte >= 145u && p.ucByte <= 149u) s = s_ClkDivs[(raw <= 16u) ? raw : 0u];
	else if (p.ucByte == 207u || p.ucByte == 209u) { if (raw == 0) s = "OFF"; else s.Format ("D%03u", (unsigned) raw); }
	else if (p.ucByte == 10u || p.ucByte == 90u || p.ucByte == 189u) FormatPan (raw, out, nMax), s = out;
	else if (p.ucByte == 154u || p.ucByte == 155u) s.Format ("%s%u st", p.ucByte == 154u ? "+" : "-", (unsigned) raw);
	else if (p.ucByte == 163u) s = raw ? "SYNC" : "FREE";
	else if (p.ucByte == 158u || p.ucByte == 159u) s = raw ? "+ POS" : "- INV";
	else if (p.ucByte == 70u || p.ucByte == 82u || p.ucByte == 137u) s = raw ? "POLY" : "MONO";
	else if (p.ucMax == 1u)    s = raw ? "ON" : "OFF";
	else if (p.bBip)           s.Format ("%d", (int) raw - 64);
	else                       s.Format ("%u", (unsigned) raw);
	CopyStr (out, (const char *) s, nMax);
}

static void DrawSubParamGrid (C2DGraphics *pG, const TUIState &State, const TSubParam *pItems, unsigned nCount,
			      void (*pDrawBar)(int,int,int,int,int,int,int,boolean,T2DColor))
{
	boolean bTwoCols = (nCount > 6u);
	unsigned rows = (nCount + 1u) >> 1u;
	unsigned rowH = (rows > 7u) ? 35u : ((rows > 5u) ? 40u : 48u);
	unsigned y0 = 84;

	// Draw selectable column wrapper boxes when split across 2 columns (>6 params)
	if (bTwoCols)
	{
		int boxH = (int) (rows * rowH) + 6;
		pG->DrawRectOutline (10, (int) y0 - 4, 388, boxH, State.nSubCol == 0 ? COL_AMBER : COL_BORDER);
		pG->DrawRectOutline (402, (int) y0 - 4, 388, boxH, State.nSubCol == 1 ? COL_AMBER : COL_BORDER);
	}

	const TKnobDef *pActiveKnobs = GetCtxKnobs (State);
	unsigned nLeft = (nCount + 1u) >> 1u;
	for (unsigned i = 0; i < nCount; i++)
	{
		unsigned col = (i < nLeft) ? 0u : 1u;
		unsigned row = (i < nLeft) ? i : (i - nLeft);
		int x = (col == 0) ? 14 : 406;
		int y = (int) (y0 + row * rowH);
		const TSubParam &p = pItems[i];
		T2DColor colRGB = SubCol (p.ucCol);
		u8 raw = State.Patch[p.ucByte];
		u8 val = ((unsigned) raw > (unsigned) p.ucMax) ? p.ucMax : raw;

		// Check if mapped to one of the active physical encoders [1..6]
		int encNum = -1;
		if (pActiveKnobs)
		{
			for (int k = 0; k < 6; k++)
				if (pActiveKnobs[k].pLabel[0] != '\0' && pActiveKnobs[k].ucByte == p.ucByte)
					{ encNum = k; break; }
		}

		pG->DrawRect (x, y, 380, (int) rowH - 5, encNum >= 0 ? COLOR2D (26, 32, 42) : COL_CARD_BG);
		pG->DrawRectOutline (x, y, 380, (int) rowH - 5, encNum >= 0 ? COL_BORDER_SEL : COL_BORDER);

		// Encoder badge [1..6] when active (exact hardware colors incl. white outline on black [6])
		int tx = x + 10;
		if (encNum >= 0)
		{
			boolean bBlk = (encNum == 5);
			pG->DrawRect (x + 5, y + ((int) rowH - 22) / 2, 16, 16, s_BadgeCols[encNum]);
			if (bBlk) pG->DrawRectOutline (x + 5, y + ((int) rowH - 22) / 2, 16, 16, COL_TXT);
			char nb[2] = { (char) ('1' + encNum), '\0' };
			pG->DrawText (x + 13, y + ((int) rowH - 20) / 2, bBlk ? COL_TXT : COL_BLACK, nb, C2DGraphics::AlignCenter);
			tx = x + 26;
		}
		pG->DrawText (tx, y + ((int) rowH - 18) / 2, COL_TXT, p.pLbl);

		char vBuf[20];
		FormatSubVal (p, raw, vBuf, sizeof (vBuf));

		if (p.ucMax == 1u)
		{
			boolean bOn = (raw != 0);
			pG->DrawRect (x + 280, y + 5, 88, (int) rowH - 15, bOn ? colRGB : COL_BG);
			pG->DrawRectOutline (x + 280, y + 5, 88, (int) rowH - 15, bOn ? colRGB : COL_BORDER);
			pG->DrawText (x + 324, y + ((int) rowH - 18) / 2, bOn ? COL_BLACK : COL_TXT_DIM,
				      vBuf, C2DGraphics::AlignCenter);
		}
		else if (p.ucByte == 39u) // NOISE COL: spectrum tilt gradient bar (dark warm -> white -> bright cyan)
		{
			int bx = x + 134, bw = 176, by = y + ((int) rowH - 16) / 2;
			for (int s = 0; s < 16; s++)
			{
				int r = 220 - s * 10;
				int g = 90 + s * 10;
				int b = 60 + s * 12;
				pG->DrawRect (bx + s * 11, by + 1, 11, 8, COLOR2D (r, g, b));
			}
			pG->DrawRectOutline (bx, by, bw, 10, COL_BORDER);
			int mx = bx + ((int) val * (bw - 4)) / 127;
			pG->DrawRect (mx, by - 2, 4, 14, COL_TXT);
			pG->DrawText (x + 370, y + ((int) rowH - 18) / 2, colRGB, vBuf, C2DGraphics::AlignRight);
		}
		else if (p.ucByte == 35u) // SUB SHAPE: mini waveform icon + bar
		{
			int bx = x + 134, bw = 132, by = y + ((int) rowH - 16) / 2;
			pDrawBar (bx, by, bw, 10, (int) val, 0, (int) p.ucMax, FALSE, colRGB);
			int wx = x + 276, wy = y + ((int) rowH - 18) / 2;
			pG->DrawRect (wx, wy, 36, 14, COL_BG);
			pG->DrawRectOutline (wx, wy, 36, 14, COL_BORDER);
			if (val < 42)
			{
				pG->DrawLine (wx + 2, wy + 11, wx + 2, wy + 3, colRGB);
				pG->DrawLine (wx + 2, wy + 3, wx + 18, wy + 3, colRGB);
				pG->DrawLine (wx + 18, wy + 3, wx + 18, wy + 11, colRGB);
				pG->DrawLine (wx + 18, wy + 11, wx + 34, wy + 11, colRGB);
			}
			else if (val < 86)
			{
				pG->DrawLine (wx + 2, wy + 11, wx + 10, wy + 3, colRGB);
				pG->DrawLine (wx + 10, wy + 3, wx + 26, wy + 11, colRGB);
				pG->DrawLine (wx + 26, wy + 11, wx + 34, wy + 3, colRGB);
			}
			else
			{
				pG->DrawLine (wx + 2, wy + 7, wx + 10, wy + 2, colRGB);
				pG->DrawLine (wx + 10, wy + 2, wx + 26, wy + 12, colRGB);
				pG->DrawLine (wx + 26, wy + 12, wx + 34, wy + 7, colRGB);
			}
			pG->DrawText (x + 370, y + ((int) rowH - 18) / 2, colRGB, vBuf, C2DGraphics::AlignRight);
		}
		else if (p.ucByte == 49u) // SAT TYPE: mini waveshaper transfer curve + label
		{
			int bx = x + 134, bw = 132, by = y + ((int) rowH - 16) / 2;
			pDrawBar (bx, by, bw, 10, (int) val, 0, (int) p.ucMax, FALSE, colRGB);
			int cx = x + 276, cy = y + ((int) rowH - 18) / 2;
			pG->DrawRect (cx, cy, 36, 14, COL_BG);
			pG->DrawRectOutline (cx, cy, 36, 14, COL_BORDER);
			if (val == 0)      pG->DrawLine (cx + 2, cy + 12, cx + 34, cy + 2, COL_TXT_DIM);
			else if (val == 5) { pG->DrawLine (cx + 2, cy + 11, cx + 12, cy + 11, colRGB); pG->DrawLine (cx + 12, cy + 11, cx + 24, cy + 3, colRGB); pG->DrawLine (cx + 24, cy + 3, cx + 34, cy + 3, colRGB); }
			else               { pG->DrawLine (cx + 2, cy + 11, cx + 10, cy + 4, colRGB); pG->DrawLine (cx + 10, cy + 4, cx + 26, cy + 10, colRGB); pG->DrawLine (cx + 26, cy + 10, cx + 34, cy + 3, colRGB); }
			pG->DrawText (x + 370, y + ((int) rowH - 18) / 2, colRGB, vBuf, C2DGraphics::AlignRight);
		}
		else
		{
			pG->DrawText (x + 370, y + ((int) rowH - 18) / 2, colRGB, vBuf, C2DGraphics::AlignRight);
			pDrawBar (x + 134, y + ((int) rowH - 16) / 2, 176, 10, (int) val, 0, (int) p.ucMax, p.bBip, colRGB);
		}
	}
}

static int HitSubParamGrid (TUIState &State, const TSubParam *pItems, unsigned nCount,
			    unsigned nX, unsigned nY, int &outByte, int &outVal)
{
	boolean bTwoCols = (nCount > 6u);
	unsigned rows = (nCount + 1u) >> 1u;
	unsigned rowH = (rows > 7u) ? 35u : ((rows > 5u) ? 40u : 48u);
	unsigned y0 = 84;

	// First-tap-selects rule on 2-column sub-tabs: tapping inactive column ONLY selects it & switches encoders!
	if (bTwoCols && (int) nY >= (int) y0 - 4 && (int) nY <= (int) (y0 + rows * rowH) + 2)
	{
		unsigned tapCol = (nX >= 402) ? 1u : 0u;
		if (tapCol != State.nSubCol)
		{
			State.nSubCol = tapCol;
			return UIActRedraw;
		}
	}

	unsigned nLeft = (nCount + 1u) >> 1u;
	for (unsigned i = 0; i < nCount; i++)
	{
		unsigned col = (i < nLeft) ? 0u : 1u;
		unsigned row = (i < nLeft) ? i : (i - nLeft);
		int x = (col == 0) ? 14 : 406;
		int y = (int) (y0 + row * rowH);
		if ((int) nX >= x && (int) nX <= x + 380 && (int) nY >= y && (int) nY <= y + (int) rowH - 5)
		{
			const TSubParam &p = pItems[i];
			if (p.ucMax == 1u)
			{
				State.Patch[p.ucByte] = State.Patch[p.ucByte] ? 0 : 1;
				outByte = p.ucByte; outVal = State.Patch[p.ucByte];
				return UIActParam;
			}
			int bx = x + 134, bw = (p.ucByte == 35u || p.ucByte == 49u) ? 132 : 176;
			int nv = (((int) nX - bx) * (int) p.ucMax) / bw;
			if (nv < 0) nv = 0;
			if (nv > (int) p.ucMax) nv = (int) p.ucMax;
			State.nDragBarByte = (int) p.ucByte;
			State.nDragBarX = bx;
			State.nDragBarW = bw;
			State.nDragBarMin = 0;
			State.nDragBarMax = (int) p.ucMax;
			State.Patch[p.ucByte] = (u8) nv;
			outByte = p.ucByte; outVal = nv;
			return UIActParam;
		}
	}
	return UIActNone;
}

static C2DGraphics *s_pSubG = 0;
static void SubDrawBarStub (int x, int y, int w, int h, int val, int minV, int maxV, boolean bBip, T2DColor col)
{
	if (!s_pSubG) return;
	s_pSubG->DrawRect (x, y, w, h, COL_BG);
	s_pSubG->DrawRectOutline (x, y, w, h, COL_BORDER);
	int range = maxV - minV;
	if (range <= 0) return;
	int clamped = val;
	if (clamped < minV) clamped = minV;
	if (clamped > maxV) clamped = maxV;
	if (bBip)
	{
		int mid = x + w / 2;
		int px = x + ((clamped - minV) * w) / range;
		if (px >= mid) s_pSubG->DrawRect (mid, y + 1, px - mid, h - 2, col);
		else           s_pSubG->DrawRect (px, y + 1, mid - px, h - 2, col);
	}
	else
	{
		int fw = ((clamped - minV) * (w - 2)) / range;
		if (fw > 0) s_pSubG->DrawRect (x + 1, y + 1, fw, h - 2, col);
	}
}

void CEssenceUI::DrawOscPage (const TUIState &State)
{
	s_pSubG = m_pG;
	if (State.nOscSub > 0)
	{
		DrawPillButton (10,  50, 96, 26, T (K_SUB_MAIN),  FALSE, COL_CYAN);
		DrawPillButton (112, 50, 96, 26, T (K_SUB_EXTRA), State.nOscSub == 1, COL_AMBER);
		DrawPillButton (214, 50, 96, 26, "OSC 3",         State.nOscSub == 2, COL_GREEN);
		if (State.nOscSub == 1)
			DrawSubParamGrid (m_pG, State, s_OscExtraParams, 10, SubDrawBarStub);
		else
			DrawSubParamGrid (m_pG, State, s_Osc3Params, 4, SubDrawBarStub);
		return;
	}
	CString s;
	// OSC 1 (selectable — ALL 4 parameters touch-draggable + dynamic encoders [1..4]!)
	DrawSelCard (10, 50, 252, 314, State.nSelOsc == 0, COL_CYAN);
	m_pG->DrawText (22, 60, State.nSelOsc == 0 ? COL_AMBER : COL_CYAN, "OSC 1");
	DrawPillButton (86,  54, 54, 22, T (K_SUB_MAIN),  TRUE,  COL_CYAN);
	DrawPillButton (143, 54, 56, 22, T (K_SUB_EXTRA), FALSE, COL_AMBER);
	DrawPillButton (202, 54, 52, 22, "O3",            FALSE, COL_GREEN);
	DrawOscWave (22, 82, 228, 76, State.Patch[17], State.Patch[18], COL_CYAN);

	s.Format ("%s: %u", T (K_OSC_SHAPE), State.Patch[17]); m_pG->DrawText (State.nSelOsc == 0 ? 44 : 22, 168, COL_TXT, (const char *) s);
	if (State.nSelOsc == 0) DrawBadge (22, 167, 0, TRUE);
	DrawBarGauge (22, 186, 228, 10, (int) State.Patch[17], 0, 127, FALSE, COL_CYAN);

	s.Format ("%s: %u", T (K_OSC_PW), State.Patch[18]); m_pG->DrawText (State.nSelOsc == 0 ? 44 : 22, 206, COL_TXT, (const char *) s);
	if (State.nSelOsc == 0) DrawBadge (22, 205, 1, TRUE);
	DrawBarGauge (22, 224, 228, 10, (int) State.Patch[18], 0, 127, FALSE, COL_CYAN);

	s.Format ("%s: %u", T (K_OSC_WAVE), State.Patch[19]); m_pG->DrawText (State.nSelOsc == 0 ? 44 : 22, 244, COL_TXT, (const char *) s);
	if (State.nSelOsc == 0) DrawBadge (22, 243, 2, TRUE);
	DrawBarGauge (22, 262, 228, 10, (int) State.Patch[19], 0, 127, FALSE, COL_GREEN);

	char tb[12]; FormatSigned ((int) State.Patch[20] - 64, tb, 12);
	s.Format ("%s: %s", T (K_OSC_SEMI), tb); m_pG->DrawText (State.nSelOsc == 0 ? 44 : 22, 282, COL_TXT, (const char *) s);
	if (State.nSelOsc == 0) DrawBadge (22, 281, 3, TRUE);
	DrawBarGauge (22, 300, 228, 10, (int) State.Patch[20], 0, 127, TRUE, COL_AMBER);
	if (State.nSelOsc == 0) m_pG->DrawText (22, 328, COL_AMBER, "[1]SHP [2]PW [3]WAV [4]SEM");

	// OSC 2 (selectable — ALL 4 parameters touch-draggable + dynamic encoders [1..4]!)
	DrawSelCard (274, 50, 252, 314, State.nSelOsc == 1, COL_GREEN);
	m_pG->DrawText (286, 60, State.nSelOsc == 1 ? COL_AMBER : COL_GREEN, "OSC 2");
	DrawOscWave (286, 82, 228, 76, State.Patch[22], State.Patch[23], COL_GREEN);

	s.Format ("%s: %u", T (K_OSC_SHAPE), State.Patch[22]); m_pG->DrawText (State.nSelOsc == 1 ? 308 : 286, 168, COL_TXT, (const char *) s);
	if (State.nSelOsc == 1) DrawBadge (286, 167, 0, TRUE);
	DrawBarGauge (286, 186, 228, 10, (int) State.Patch[22], 0, 127, FALSE, COL_GREEN);

	s.Format ("%s: %u", T (K_OSC_PW), State.Patch[23]); m_pG->DrawText (State.nSelOsc == 1 ? 308 : 286, 206, COL_TXT, (const char *) s);
	if (State.nSelOsc == 1) DrawBadge (286, 205, 1, TRUE);
	DrawBarGauge (286, 224, 228, 10, (int) State.Patch[23], 0, 127, FALSE, COL_GREEN);

	s.Format ("%s: %u", T (K_OSC_DETUNE), State.Patch[26]); m_pG->DrawText (State.nSelOsc == 1 ? 308 : 286, 244, COL_TXT, (const char *) s);
	if (State.nSelOsc == 1) DrawBadge (286, 243, 2, TRUE);
	DrawBarGauge (286, 262, 228, 10, (int) State.Patch[26], 0, 127, FALSE, COL_CYAN);

	s.Format ("%s: %u", T (K_OSC_FM_AMT), State.Patch[27]); m_pG->DrawText ((State.nSelOsc == 1 || State.nSelOsc == 2) ? 308 : 286, 282, COL_CYAN, (const char *) s);
	if (State.nSelOsc == 1) DrawBadge (286, 281, 3, TRUE);
	else if (State.nSelOsc == 2) DrawBadge (286, 281, 4, TRUE);
	DrawBarGauge (286, 300, 228, 10, (int) State.Patch[27], 0, 127, FALSE, COL_AMBER);
	if (State.nSelOsc == 1) m_pG->DrawText (286, 328, COL_AMBER, "[1]SHP [2]PW [3]DET [4]FM");

	// MIX / SUB / NOISE / DRIVE (selectable — ALL 4 parameters touch-draggable + dynamic encoders [1..6]!)
	DrawSelCard (538, 50, 252, 314, State.nSelOsc == 2, COL_CYAN_DIM);
	m_pG->DrawText (550, 60, COL_AMBER, T (K_OSC_MIX_SUB_FM));
	u8 fmMode = (State.Patch[162] > 3) ? 0 : State.Patch[162];
	u8 fmAmt  = State.Patch[27];
	boolean bFmOn = (fmAmt > 0);
	m_pG->DrawRect (550, 88, 228, 44, bFmOn ? COLOR2D (38, 30, 12) : COL_BG);
	m_pG->DrawRectOutline (550, 88, 228, 44, bFmOn ? COL_AMBER : COL_BORDER);
	if (State.nSelOsc == 2) DrawBadge (554, 92, 5, TRUE);
	m_pG->DrawText (664, 94, bFmOn ? COL_AMBER : COL_TXT_DIM,
			fmMode == 3 ? "NOISE -> FM -> OSC2" : "OSC1 -> FM -> OSC2",
			C2DGraphics::AlignCenter);
	CString fmInfo; fmInfo.Format ("%s  (FM %u)", s_FmModes[fmMode], (unsigned) fmAmt);
	m_pG->DrawText (664, 113, bFmOn ? COL_CYAN : COL_TXT_DIM,
			(const char *) fmInfo, C2DGraphics::AlignCenter);

	char bb[12]; FormatSigned ((int) State.Patch[33] - 64, bb, 12);
	s.Format ("%s: %s", T (K_OSC_BAL), bb); m_pG->DrawText (State.nSelOsc == 2 ? 572 : 550, 168, COL_TXT, (const char *) s);
	if (State.nSelOsc == 2) DrawBadge (550, 167, 0, TRUE);
	DrawBarGauge (550, 186, 228, 10, (int) State.Patch[33], 0, 127, TRUE, COL_CYAN);

	s.Format ("%s: %u", T (K_OSC_SUB_LVL), State.Patch[34]); m_pG->DrawText (State.nSelOsc == 2 ? 572 : 550, 206, COL_TXT, (const char *) s);
	if (State.nSelOsc == 2) DrawBadge (550, 205, 1, TRUE);
	DrawBarGauge (550, 224, 228, 10, (int) State.Patch[34], 0, 127, FALSE, COL_AMBER);

	s.Format ("%s: %u", T (K_OSC_NOISE), State.Patch[37]); m_pG->DrawText (State.nSelOsc == 2 ? 572 : 550, 244, COL_TXT, (const char *) s);
	if (State.nSelOsc == 2) DrawBadge (550, 243, 2, TRUE);
	DrawBarGauge (550, 262, 228, 10, (int) State.Patch[37], 0, 127, FALSE, COL_GREEN);

	s.Format ("%s: %u", T (K_OSC_DRIVE), State.Patch[36]); m_pG->DrawText (State.nSelOsc == 2 ? 572 : 550, 282, COL_RED, (const char *) s);
	if (State.nSelOsc == 2) DrawBadge (550, 281, 3, TRUE);
	DrawBarGauge (550, 300, 228, 10, (int) State.Patch[36], 0, 127, FALSE, COL_RED);
	if (State.nSelOsc == 2) m_pG->DrawText (550, 328, COL_AMBER, "[1]BAL [2]SUB [3]NOIS [4]DRV");
}

void CEssenceUI::DrawFiltPage (const TUIState &State)
{
	s_pSubG = m_pG;
	if (State.nFiltSub == 1)
	{
		DrawPillButton (10,  50, 96, 26, T (K_SUB_MAIN), FALSE, COL_CYAN);
		DrawPillButton (112, 50, 96, 26, T (K_SUB_ADV),  TRUE,  COL_AMBER);
		DrawSubParamGrid (m_pG, State, s_FiltAdvParams, 6, SubDrawBarStub);
		return;
	}
	CString s;
	m_pG->DrawRect (10, 50, 780, 178, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 50, 780, 178, COL_BORDER);
	m_pG->DrawText (24, 60, COL_CYAN, T (K_FILT_DUAL_HDR));
	DrawPillButton (154, 54, 56, 24, T (K_SUB_MAIN), TRUE,  COL_CYAN);
	DrawPillButton (214, 54, 56, 24, T (K_SUB_ADV),  FALSE, COL_AMBER);

	// Tappable Link, Mode & Routing Pills (LINK, F1 MODE, F2 MODE, ROUTING)
	boolean bLink = (State.Patch[160] != 0);
	DrawPillButton (278, 54, 94, 24, bLink ? "LINK: ON" : "LINK: OFF", bLink, COL_AMBER);
	CString m1; m1.Format ("F1: %s", s_Flt1Modes[State.Patch[51] & 7]);
	DrawPillButton (380, 54, 110, 24, (const char *) m1, State.Patch[51] != 6, State.Patch[51] == 5 || State.Patch[51] == 7 ? COL_AMBER : COL_CYAN);
	if (State.nSelFilt == 0) DrawBadge (383, 58, 4, TRUE);
	CString m2; m2.Format ("F2: %s", s_FltModes[State.Patch[52] & 3]);
	DrawPillButton (500, 54, 110, 24, (const char *) m2, TRUE, COL_GREEN);
	if (State.nSelFilt == 1) DrawBadge (503, 58, 4, TRUE);
	CString rt; rt.Format ("%s: %s", T (K_FILT_ROUTING), s_FltRout[State.Patch[53] & 3]);
	DrawPillButton (620, 54, 154, 24, (const char *) rt, TRUE, COL_AMBER);
	DrawBadge (623, 58, 5, TRUE);

	DrawFilterCurve (24, 84, 366, 130, State.Patch[40], State.Patch[42], State.Patch[51] & 7, COL_CYAN);
	if (State.nSelFilt == 0) m_pG->DrawRectOutline (23, 83, 368, 132, COL_AMBER);
	int f2CurveCut = bLink ? ((int) State.Patch[40] + (int) State.Patch[41] - 64) : (int) State.Patch[41];
	if (f2CurveCut < 0) f2CurveCut = 0;
	if (f2CurveCut > 127) f2CurveCut = 127;
	DrawFilterCurve (408, 84, 366, 130, (u8) f2CurveCut, State.Patch[43], State.Patch[52] & 3, COL_GREEN);
	if (State.nSelFilt == 1) m_pG->DrawRectOutline (407, 83, 368, 132, COL_AMBER);

	// FILTER 1 (selectable — ALL 4 parameters touch-draggable!)
	DrawSelCard (10, 238, 384, 126, State.nSelFilt == 0, COL_CYAN);
	m_pG->DrawText (24, 246, State.nSelFilt == 0 ? COL_AMBER : COL_CYAN, T (K_FILT_1));
	s.Format ("%s: %u", T (K_FILT_CUTOFF), State.Patch[40]); m_pG->DrawText (State.nSelFilt == 0 ? 46 : 24, 268, COL_TXT, (const char *) s);
	if (State.nSelFilt == 0) DrawBadge (24, 267, 0, TRUE);
	DrawBarGauge (24, 286, 170, 10, (int) State.Patch[40], 0, 127, FALSE, COL_CYAN);
	s.Format ("%s: %u", T (K_FILT_RESO), State.Patch[42]); m_pG->DrawText (State.nSelFilt == 0 ? 230 : 208, 268, COL_TXT, (const char *) s);
	if (State.nSelFilt == 0) DrawBadge (208, 267, 1, TRUE);
	DrawBarGauge (208, 286, 170, 10, (int) State.Patch[42], 0, 127, FALSE, COL_CYAN);
	s.Format ("%s: %u", T (K_FILT_ENV_AMT), State.Patch[44]); m_pG->DrawText (State.nSelFilt == 0 ? 46 : 24, 308, COL_TXT, (const char *) s);
	if (State.nSelFilt == 0) DrawBadge (24, 307, 2, TRUE);
	DrawBarGauge (24, 326, 170, 10, (int) State.Patch[44], 0, 127, FALSE, COL_AMBER);
	s.Format ("%s: %d", T (K_FILT_KEY_TRK), (int) State.Patch[46] - 64); m_pG->DrawText (State.nSelFilt == 0 ? 230 : 208, 308, COL_TXT, (const char *) s);
	if (State.nSelFilt == 0) DrawBadge (208, 307, 3, TRUE);
	DrawBarGauge (208, 326, 170, 10, (int) State.Patch[46], 0, 127, TRUE, COL_GREEN);

	// FILTER 2 / SAT (selectable — ALL 4 parameters touch-draggable!)
	DrawSelCard (406, 238, 384, 126, State.nSelFilt == 1, COL_GREEN);
	m_pG->DrawText (420, 246, State.nSelFilt == 1 ? COL_AMBER : COL_GREEN, T (K_FILT_2_SAT));
	if (bLink)
		s.Format ("%s: %d", T (K_FILT_CUT_OFS), (int) State.Patch[41] - 64);
	else
		s.Format ("%s: %u", T (K_FILT_CUTOFF), State.Patch[41]);
	m_pG->DrawText (State.nSelFilt == 1 ? 442 : 420, 268, COL_TXT, (const char *) s);
	if (State.nSelFilt == 1) DrawBadge (420, 267, 0, TRUE);
	DrawBarGauge (420, 286, 170, 10, (int) State.Patch[41], 0, 127, bLink, COL_GREEN);
	s.Format ("%s: %u", T (K_FILT_RESO), State.Patch[43]); m_pG->DrawText (State.nSelFilt == 1 ? 626 : 604, 268, COL_TXT, (const char *) s);
	if (State.nSelFilt == 1) DrawBadge (604, 267, 1, TRUE);
	DrawBarGauge (604, 286, 170, 10, (int) State.Patch[43], 0, 127, FALSE, COL_GREEN);
	s.Format ("%s: %d", T (K_FILT_BAL), (int) State.Patch[48] - 64); m_pG->DrawText (State.nSelFilt == 1 ? 442 : 420, 308, COL_TXT, (const char *) s);
	if (State.nSelFilt == 1) DrawBadge (420, 307, 2, TRUE);
	DrawBarGauge (420, 326, 170, 10, (int) State.Patch[48], 0, 127, TRUE, COL_CYAN);
	s.Format ("%s: %u", T (K_FILT_DRIVE_SAT), State.Patch[36]); m_pG->DrawText (State.nSelFilt == 1 ? 626 : 604, 308, COL_RED, (const char *) s);
	if (State.nSelFilt == 1) DrawBadge (604, 307, 3, TRUE);
	DrawBarGauge (604, 326, 170, 10, (int) State.Patch[36], 0, 127, FALSE, COL_RED);
}

void CEssenceUI::DrawEnvPage (const TUIState &State)
{
	CString s;
	// AMP ENV (selectable — ALL 5 ADSST/R sliders touch-draggable!)
	DrawSelCard (10, 50, 780, 152, State.nSelEnv == 0, COL_GREEN);
	m_pG->DrawText (24, 60, State.nSelEnv == 0 ? COL_AMBER : COL_GREEN, T (K_ENV_AMP_TITLE));
	DrawADSRCurve (24, 82, 430, 108, State.Patch[59], State.Patch[60], State.Patch[61], State.Patch[63], COL_GREEN);
	const u8 aBytes[5] = { 59, 60, 61, 62, 63 };
	const char *const aLbl[5] = { "ATK", "DEC", "SUS", "ST", "REL" };
	for (unsigned k = 0; k < 5; k++)
	{
		int ry = 72 + (int) k * 24;
		if (State.nSelEnv == 0) DrawBadge (458, ry + 2, k, TRUE);
		if (k == 3) s.Format ("%s %d", aLbl[k], (int) State.Patch[aBytes[k]] - 64);
		else        s.Format ("%s %u", aLbl[k], State.Patch[aBytes[k]]);
		m_pG->DrawText (State.nSelEnv == 0 ? 482 : 472, ry + 2, COL_TXT, (const char *) s);
		DrawBarGauge (566, ry + 4, 204, 11, (int) State.Patch[aBytes[k]], 0, 127, k == 3, COL_GREEN);
	}

	// FILT ENV (selectable — ALL 5 ADSST/R sliders touch-draggable!)
	DrawSelCard (10, 212, 780, 152, State.nSelEnv == 1, COL_CYAN);
	m_pG->DrawText (24, 222, State.nSelEnv == 1 ? COL_AMBER : COL_CYAN, T (K_ENV_FLT_TITLE));
	DrawADSRCurve (24, 244, 430, 108, State.Patch[54], State.Patch[55], State.Patch[56], State.Patch[58], COL_CYAN);
	const u8 fBytes[5] = { 54, 55, 56, 57, 58 };
	for (unsigned k = 0; k < 5; k++)
	{
		int ry = 234 + (int) k * 24;
		if (State.nSelEnv == 1) DrawBadge (458, ry + 2, k, TRUE);
		if (k == 3) s.Format ("%s %d", aLbl[k], (int) State.Patch[fBytes[k]] - 64);
		else        s.Format ("%s %u", aLbl[k], State.Patch[fBytes[k]]);
		m_pG->DrawText (State.nSelEnv == 1 ? 482 : 472, ry + 2, COL_TXT, (const char *) s);
		DrawBarGauge (566, ry + 4, 204, 11, (int) State.Patch[fBytes[k]], 0, 127, k == 3, COL_CYAN);
	}
}

void CEssenceUI::DrawLfoPage (const TUIState &State)
{
	s_pSubG = m_pG;
	if (State.nLfoSub > 0)
	{
		DrawPillButton (10,  50, 96, 26, T (K_SUB_MAIN), FALSE, COL_CYAN);
		DrawPillButton (112, 50, 96, 26, T (K_SUB_MOD),  State.nLfoSub == 1, COL_AMBER);
		DrawPillButton (214, 50, 96, 26, T (K_SUB_CLK),  State.nLfoSub == 2, COL_GREEN);
		if (State.nLfoSub == 1)
			DrawSubParamGrid (m_pG, State, s_LfoModParams, 16, SubDrawBarStub);
		else
			DrawSubParamGrid (m_pG, State, s_LfoClkParams, 13, SubDrawBarStub);
		return;
	}
	const unsigned lfoBytes[3][4] = {
		{  67,  68,  71,  74 },
		{  79,  80,  83,  86 },
		{ 135, 136, 139, 140 }
	};
	const T2DColor lfoCols[3] = { COL_CYAN, COL_GREEN, COL_AMBER };
	const char *const lfoNames[3] = { "LFO 1", "LFO 2", "LFO 3" };

	for (unsigned i = 0; i < 3; i++)
	{
		unsigned x = 10 + i * 264;
		boolean bSel = (State.nSelLfo == (int) i);
		DrawSelCard ((int) x, 50, 252, 314, bSel, lfoCols[i]);
		m_pG->DrawText (x + 14, 62, bSel ? COL_AMBER : lfoCols[i], lfoNames[i]);
		if (i == 0)
		{
			DrawPillButton (86,  54, 54, 22, T (K_SUB_MAIN), TRUE,  COL_CYAN);
			DrawPillButton (143, 54, 54, 22, T (K_SUB_MOD),  FALSE, COL_AMBER);
			DrawPillButton (200, 54, 54, 22, T (K_SUB_CLK),  FALSE, COL_GREEN);
		}
		DrawLFOWave (x + 14, 82, 224, 74, State.Patch[lfoBytes[i][1]], lfoCols[i]);
		CString s;

		s.Format ("%s: %u", T (K_LFO_RATE), State.Patch[lfoBytes[i][0]]);
		if (bSel) DrawBadge (x + 14, 167, 0, TRUE);
		m_pG->DrawText (bSel ? x + 36 : x + 14, 168, COL_TXT, (const char *) s);
		DrawBarGauge (x + 14, 186, 224, 10, (int) State.Patch[lfoBytes[i][0]], 0, 127, FALSE, lfoCols[i]);

		s.Format ("%s: %s", T (K_LFO_SHAPE), s_LfoShp[State.Patch[lfoBytes[i][1]] % 6]);
		if (bSel) DrawBadge (x + 14, 205, 1, TRUE);
		m_pG->DrawText (bSel ? x + 36 : x + 14, 206, COL_TXT, (const char *) s);
		DrawBarGauge (x + 14, 224, 224, 10, (int) State.Patch[lfoBytes[i][1]] % 6, 0, 5, FALSE, lfoCols[i]);

		s.Format ("%s: %u", i == 2 ? T (K_LFO_DEST) : T (K_LFO_SYM), State.Patch[lfoBytes[i][2]]);
		if (bSel) DrawBadge (x + 14, 243, 2, TRUE);
		m_pG->DrawText (bSel ? x + 36 : x + 14, 244, COL_TXT, (const char *) s);
		DrawBarGauge (x + 14, 262, 224, 10, (int) State.Patch[lfoBytes[i][2]], 0, 127, FALSE, lfoCols[i]);

		char ab[12];
		if (i == 2) { s.Format ("%s: %u", T (K_LFO_AMT), State.Patch[lfoBytes[i][3]]); }
		else { FormatSigned ((int) State.Patch[lfoBytes[i][3]] - 64, ab, 12); s.Format ("%s: %s", T (K_LFO_AMT), ab); }
		if (bSel) DrawBadge (x + 14, 281, 3, TRUE);
		m_pG->DrawText (bSel ? x + 36 : x + 14, 282, lfoCols[i], (const char *) s);
		DrawBarGauge (x + 14, 300, 224, 10, (int) State.Patch[lfoBytes[i][3]], 0, 127, i < 2, lfoCols[i]);
	}
}

void CEssenceUI::DrawModPage (const TUIState &State)
{
	m_pG->DrawRect (10, 48, 780, 24, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 48, 780, 24, COL_BORDER);
	CString hdr; hdr.Format ("%s  |  %s: %s", T (K_MOD_HDR), T (K_MOD_SEL), s_ModSlots[State.nModSlot % 9].pName);
	m_pG->DrawText (22, 53, COL_CYAN, (const char *) hdr);

	for (unsigned i = 0; i < 9; i++)
	{
		unsigned y = 76 + i * 32;
		const TModSlotDef &ms = s_ModSlots[i];
		u8 src = State.Patch[ms.ucSrc];
		u8 dst = State.Patch[ms.ucDst];
		int amt = (int) State.Patch[ms.ucAmt] - 64;
		boolean bAct = (src != 0 && dst != 0 && amt != 0);
		boolean bSel = (State.nModSlot == (int) i);

		m_pG->DrawRect (10, y, 780, 29, bSel ? COL_CARD_SEL : COL_CARD_BG);
		m_pG->DrawRectOutline (10, y, 780, 29, bSel ? COL_CYAN : COL_BORDER);

		// Activity LED
		m_pG->DrawRect (18, y + 10, 9, 9, bAct ? COL_GREEN : COL_BORDER);
		m_pG->DrawText (36, y + 7, bSel ? COL_CYAN : COL_TXT, ms.pName);

		if (bSel) DrawBadge (98, y + 6, 0, TRUE);
		CString ss; ss.Format ("%s: %s", T (K_MOD_SRC), GetModSrcName (src));
		m_pG->DrawText (120, y + 7, src ? COL_TXT : COL_TXT_DIM, (const char *) ss);

		if (bSel) DrawBadge (228, y + 6, 1, TRUE);
		CString ds; ds.Format ("%s: D%03u", T (K_MOD_DST), (unsigned) dst);
		m_pG->DrawText (250, y + 7, dst ? COL_CYAN : COL_TXT_DIM, (const char *) ds);

		if (bSel) DrawBadge (358, y + 6, 2, TRUE);
		DrawBarGauge (380, y + 8, 280, 13, (int) State.Patch[ms.ucAmt], 0, 127, TRUE, COL_CYAN);

		char ab[12]; FormatSigned (amt, ab, 12);
		m_pG->DrawText (690, y + 7, amt > 0 ? COL_CYAN : (amt < 0 ? COL_RED : COL_TXT_DIM), ab);
		m_pG->DrawText (750, y + 7, bAct ? COL_GREEN : COL_TXT_DIM, bAct ? T (K_ON) : T (K_OFF));
	}
}

void CEssenceUI::DrawFxPage (const TUIState &State)
{
	u8 drMode = State.Patch[112] % 5;
	u8 drSend = State.Patch[113];
	u8 drTime = State.Patch[114];
	u8 drFdbk = State.Patch[115];
	u8 chMix  = State.Patch[105];
	u8 chRate = State.Patch[106];
	u8 chDep  = State.Patch[107];
	u8 chFdbk = State.Patch[109];
	u8 phMix  = State.Patch[212];
	u8 phRate = State.Patch[214];
	u8 phDep  = State.Patch[215];
	u8 drive  = State.Patch[36];

	// =========================================================================
	// Top Signal-Chain Strip (matches REAL InfeKt-FM1 DSP order in sy_fx.c!)
	//   DRIVE -> CHORUS -> DLY/REV -> PHASER -> OUT
	// =========================================================================
	m_pG->DrawRect (10, 48, 780, 28, COL_HDR_BG);
	m_pG->DrawRectOutline (10, 48, 780, 28, COL_BORDER);
	struct { const char *pName; boolean bOn; T2DColor Col; } stages[5] = {
		{ "DRIVE",  drive > 0,  COL_RED   },
		{ "CHORUS", chMix > 0,  COL_GREEN },
		{ s_DrMode[drMode], drMode != 0 && drSend > 0, COL_CYAN },
		{ "PHASER", phMix > 0,  COL_AMBER },
		{ "OUT",    TRUE,       COL_TXT   }
	};
	for (unsigned i = 0; i < 5; i++)
	{
		int bx = 24 + (int) i * 154;
		m_pG->DrawRect (bx, 53, 118, 18, stages[i].bOn ? COLOR2D (18, 28, 38) : COL_BG);
		m_pG->DrawRectOutline (bx, 53, 118, 18, stages[i].bOn ? stages[i].Col : COL_BORDER);
		m_pG->DrawRect (bx + 6, 58, 7, 8, stages[i].bOn ? stages[i].Col : COL_BORDER);
		m_pG->DrawText (bx + 64, 55, stages[i].bOn ? stages[i].Col : COL_TXT_DIM,
				stages[i].pName, C2DGraphics::AlignCenter);
		if (i < 4)
		{
			m_pG->DrawText (bx + 136, 55, COL_TXT_DIM, "->", C2DGraphics::AlignCenter);
		}
	}

	CString s;

	// =========================================================================
	// Column 1 (x=10, w=134): DRIVE (Stage 1)
	// =========================================================================
	const boolean bSelDrv = (State.nSelFx == 3);
	DrawSelCard (10, 82, 134, 282, bSelDrv, COL_RED);
	m_pG->DrawText (20, 92, COL_RED, T (K_FX_DRIVE));

	int sx0 = 20, sy0 = 114, sw = 114, sh = 148;
	m_pG->DrawRect (sx0, sy0, sw, sh, COL_BG);
	m_pG->DrawRectOutline (sx0, sy0, sw, sh, COL_BORDER);
	m_pG->DrawLine (sx0 + 2, sy0 + sh / 2, sx0 + sw - 2, sy0 + sh / 2, COLOR2D (26, 36, 48));
	m_pG->DrawLine (sx0 + sw / 2, sy0 + 2, sx0 + sw / 2, sy0 + sh - 2, COLOR2D (26, 36, 48));
	float k = 1.0f + ((float) drive / 127.0f) * 6.0f;
	int prevDY = sy0 + sh / 2;
	for (int x = 0; x < sw - 4; x += 3)
	{
		float in = ((float) x / (float) (sw - 4)) * 2.0f - 1.0f;
		float v = in * k;
		float out = v / (1.0f + (v < 0.0f ? -v : v));
		int yy = sy0 + sh / 2 - (int) (out * (float) (sh / 2 - 8));
		if (x > 0) m_pG->DrawLine (sx0 + x - 3, prevDY, sx0 + x, yy, drive > 20 ? COL_RED : COL_AMBER);
		prevDY = yy;
	}

	if (bSelDrv) DrawBadge (20, 292, 0, TRUE);
	s.Format ("%s: %u", T (K_FX_DRIVE), (unsigned) drive);
	m_pG->DrawText (bSelDrv ? 44 : 20, 294, COL_RED, (const char *) s);
	DrawBarGauge (20, 318, 114, 14, (int) drive, 0, 127, FALSE, COL_RED);

	// =========================================================================
	// Column 2 (x=152, w=206): CHORUS (Stage 2)
	// =========================================================================
	const boolean bSelCho = (State.nSelFx == 1);
	DrawSelCard (152, 82, 206, 282, bSelCho, COL_GREEN);
	m_pG->DrawText (162, 92, COL_GREEN, T (K_FX_CHORUS));

	int cx = 162, cy = 114, cw = 186, ch = 92;
	m_pG->DrawRect (cx, cy, cw, ch, COL_BG);
	m_pG->DrawRectOutline (cx, cy, cw, ch, COL_BORDER);
	m_pG->DrawLine (cx + 2, cy + ch / 2, cx + cw - 2, cy + ch / 2, COLOR2D (26, 36, 48));
	int cycles = 1 + ((int) chRate * 4) / 127;
	int ampC = 6 + ((int) chDep * (ch / 2 - 10)) / 127;
	int prevLY = cy + ch / 2, prevRY = cy + ch / 2;
	for (int px = 0; px < cw - 4; px += 4)
	{
		int phL = ((px * cycles * 4) / (cw - 4)) & 3;
		int phR = (phL + 2) & 3;
		int frac = ((px * cycles * 4 * 16) / (cw - 4)) & 15;
		int wL = (phL == 0) ? frac : (phL == 1 ? 16 - frac : (phL == 2 ? -frac : frac - 16));
		int wR = (phR == 0) ? frac : (phR == 1 ? 16 - frac : (phR == 2 ? -frac : frac - 16));
		int yL = cy + ch / 2 - (wL * ampC) / 16;
		int yR = cy + ch / 2 - (wR * ampC) / 16;
		if (px > 0)
		{
			m_pG->DrawLine (cx + px - 2, prevLY, cx + px + 2, yL, COL_GREEN);
			m_pG->DrawLine (cx + px - 2, prevRY, cx + px + 2, yR, COL_CYAN_DIM);
		}
		prevLY = yL;
		prevRY = yR;
	}

	if (bSelCho) DrawBadge (162, 216, 0, TRUE);
	s.Format ("%s: %u", T (K_FX_MIX), (unsigned) chMix);
	m_pG->DrawText (bSelCho ? 186 : 162, 217, bSelCho ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (162, 236, 186, 11, (int) chMix, 0, 127, FALSE, COL_GREEN);

	if (bSelCho) DrawBadge (162, 255, 1, TRUE);
	s.Format ("%s: %u", T (K_FX_RATE), (unsigned) chRate);
	m_pG->DrawText (bSelCho ? 186 : 162, 258, bSelCho ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (162, 274, 186, 9, (int) chRate, 0, 127, FALSE, COL_CYAN);

	if (bSelCho) DrawBadge (162, 290, 2, TRUE);
	s.Format ("%s: %u", T (K_FX_DEPTH), (unsigned) chDep);
	m_pG->DrawText (bSelCho ? 186 : 162, 291, bSelCho ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (162, 310, 186, 11, (int) chDep, 0, 127, FALSE, COL_GREEN);

	if (bSelCho) DrawBadge (162, 327, 3, TRUE);
	s.Format ("%s: %d", T (K_FX_FDBK), (int) chFdbk - 64);
	m_pG->DrawText (bSelCho ? 186 : 162, 330, bSelCho ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (162, 346, 186, 9, (int) chFdbk, 0, 127, TRUE, COL_AMBER);

	// =========================================================================
	// Column 3 (x=366, w=220): DELAY / REVERB / SHIMMER (Stage 3)
	// =========================================================================
	const boolean bSelDrs = (State.nSelFx == 0);
	DrawSelCard (366, 82, 220, 282, bSelDrs, COL_CYAN);
	if (bSelDrs) DrawBadge (376, 90, 0, TRUE);
	m_pG->DrawText (bSelDrs ? 400 : 376, 92, COL_CYAN, T (K_FX_DRS_TITLE));

	for (unsigned m = 0; m < 5; m++)
	{
		DrawPillButton (374 + m * 41, 112, 38, 24, s_DrMode[m], drMode == m, m == 0 ? COL_RED : COL_CYAN);
	}

	int dx = 376, dy = 144, dw = 200, dh = 62;
	m_pG->DrawRect (dx, dy, dw, dh, COL_BG);
	m_pG->DrawRectOutline (dx, dy, dw, dh, COL_BORDER);
	if (drMode == 0)
	{
		m_pG->DrawLine (dx + 10, dy + dh / 2, dx + dw - 10, dy + dh / 2, COL_BORDER);
		m_pG->DrawText (dx + dw / 2, dy + dh / 2 - 7, COL_TXT_DIM, T (K_FX_BYPASS), C2DGraphics::AlignCenter);
	}
	else if (drMode == 2 || drMode == 3)
	{
		int gap = 14 + ((int) drTime * 26) / 127;
		float decay = 0.25f + ((float) drFdbk / 127.0f) * 0.65f;
		float amp = 1.0f;
		for (int x = dx + 10; x < dx + dw - 8; x += gap)
		{
			int bh = (int) (amp * (float) (dh - 14));
			if (bh < 3) bh = 3;
			m_pG->DrawRect (x, dy + dh - 6 - bh, 7, bh, (x == dx + 10) ? COL_AMBER : COL_CYAN);
			if (drMode == 3 && bh > 8)
			{
				m_pG->DrawRect (x + 9, dy + dh - 6 - bh / 2, 4, bh / 2, COL_CYAN_DIM);
			}
			amp *= decay;
		}
	}
	else
	{
		int tailW = 36 + ((int) drFdbk * (dw - 50)) / 127;
		for (int px = 0; px < tailW; px += 4)
		{
			float env = (1.0f - (float) px / (float) tailW);
			env = env * env;
			int bh = 3 + (int) (env * (float) (dh - 14) * (0.35f + 0.65f * ((float) drSend / 127.0f)));
			T2DColor tc = (drMode == 4 && ((px & 8) != 0)) ? COLOR2D (180, 120, 255) : COL_CYAN;
			m_pG->DrawRect (dx + 8 + px, dy + dh - 6 - bh, 3, bh, tc);
		}
	}

	if (bSelDrs) DrawBadge (376, 216, 1, TRUE);
	s.Format ("%s: %u", T (K_FX_SEND), (unsigned) drSend);
	m_pG->DrawText (bSelDrs ? 400 : 376, 217, bSelDrs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (376, 236, 200, 11, (int) drSend, 0, 127, FALSE, COL_CYAN);

	if (bSelDrs) DrawBadge (376, 258, 2, TRUE);
	s.Format ("%s: %u", T (K_FX_TIME), (unsigned) drTime);
	m_pG->DrawText (bSelDrs ? 400 : 376, 259, bSelDrs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (376, 278, 200, 11, (int) drTime, 0, 127, FALSE, COL_CYAN);

	if (bSelDrs) DrawBadge (376, 300, 3, TRUE);
	s.Format ("%s: %u", T (K_FX_FDBK), (unsigned) drFdbk);
	m_pG->DrawText (bSelDrs ? 400 : 376, 301, bSelDrs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (376, 320, 200, 11, (int) drFdbk, 0, 127, FALSE, COL_GREEN);

	// =========================================================================
	// Column 4 (x=594, w=196): PHASER (Stage 4)
	// =========================================================================
	const boolean bSelPhs = (State.nSelFx == 2);
	DrawSelCard (594, 82, 196, 282, bSelPhs, COL_AMBER);
	m_pG->DrawText (604, 92, COL_AMBER, "PHASER");

	int px0 = 604, py0 = 114, pw = 176, ph = 92;
	m_pG->DrawRect (px0, py0, pw, ph, COL_BG);
	m_pG->DrawRectOutline (px0, py0, pw, ph, COL_BORDER);
	int shift = ((int) phRate * 28) / 127;
	int notchD = 12 + ((int) phDep * (ph - 24)) / 127;
	for (int x = 0; x < pw - 2; x += 2)
	{
		int m = (x + shift) % 52;
		int dist = (m > 26) ? (52 - m) : m;
		int dip = (dist < 10) ? ((10 - dist) * notchD) / 10 : 0;
		int yy = py0 + 14 + dip;
		m_pG->DrawLine (px0 + 1 + x, py0 + 14, px0 + 1 + x, yy, COL_AMBER);
	}

	if (bSelPhs) DrawBadge (604, 216, 0, TRUE);
	s.Format ("PH %s: %u", T (K_FX_MIX), (unsigned) phMix);
	m_pG->DrawText (bSelPhs ? 628 : 604, 217, bSelPhs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (604, 236, 176, 11, (int) phMix, 0, 127, FALSE, COL_AMBER);

	if (bSelPhs) DrawBadge (604, 256, 1, TRUE);
	s.Format ("PH %s: %u", T (K_FX_RATE), (unsigned) phRate);
	m_pG->DrawText (bSelPhs ? 628 : 604, 258, bSelPhs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (604, 278, 176, 11, (int) phRate, 0, 127, FALSE, COL_AMBER);

	if (bSelPhs) DrawBadge (604, 298, 2, TRUE);
	s.Format ("PH %s: %u", T (K_FX_DEPTH), (unsigned) phDep);
	m_pG->DrawText (bSelPhs ? 628 : 604, 300, bSelPhs ? COL_TXT : COL_TXT_DIM, (const char *) s);
	DrawBarGauge (604, 320, 176, 11, (int) phDep, 0, 127, FALSE, COL_AMBER);
}

void CEssenceUI::DrawArpPage (const TUIState &State)
{
	s_pSubG = m_pG;
	if (State.nArpSub > 0)
	{
		DrawPillButton (10,  50, 96, 26, "ARP",           FALSE, COL_CYAN);
		DrawPillButton (112, 50, 96, 26, T (K_SUB_VOICE), State.nArpSub == 1, COL_AMBER);
		DrawPillButton (214, 50, 96, 26, T (K_SUB_VEL),   State.nArpSub == 2, COL_GREEN);
		if (State.nArpSub == 1)
			DrawSubParamGrid (m_pG, State, s_VoiceParams, 14, SubDrawBarStub);
		else
			DrawSubParamGrid (m_pG, State, s_VelParams, 10, SubDrawBarStub);
		return;
	}
	u8 mode = State.Patch[129] % 7;
	u8 ptrn = State.Patch[130] & 63;
	u8 oct  = (State.Patch[131] % 4) + 1;
	boolean bHold = (State.Patch[132] != 0);
	int swing = (int) State.Patch[133] - 64;
	u8 gate = State.Patch[134];
	u8 tempo = State.Patch[144];

	// =========================================================================
	// Top-Left Hero Card: Live Arpeggio Pattern Visualizer + 7 Mode Pills
	// =========================================================================
	m_pG->DrawRect (10, 50, 474, 198, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 50, 474, 198, COL_BORDER);
	m_pG->DrawRect (10, 50, 474, 3, COL_CYAN);
	DrawPillButton (24,  55, 54, 22, "ARP",           TRUE,  COL_CYAN);
	DrawPillButton (82,  55, 68, 22, T (K_SUB_VOICE), FALSE, COL_AMBER);
	DrawPillButton (154, 55, 54, 22, T (K_SUB_VEL),   FALSE, COL_GREEN);

	CString badge;
	badge.Format ("%s  OCT %u  P%02u", s_ArpMode[mode], (unsigned) oct, (unsigned) ptrn);
	m_pG->DrawText (470, 60, mode == 0 ? COL_TXT_DIM : COL_GREEN, (const char *) badge, C2DGraphics::AlignRight);

	// Graph canvas
	int gx = 24, gy = 84, gw = 446, gh = 114;
	m_pG->DrawRect (gx, gy, gw, gh, COL_BG);
	m_pG->DrawRectOutline (gx, gy, gw, gh, COL_BORDER);

	// Horizontal pitch lanes (one per octave band + subtle subdivs)
	for (unsigned l = 1; l < 4; l++)
	{
		int ly = gy + ((int) l * gh) / 4;
		m_pG->DrawLine (gx + 1, ly, gx + gw - 2, ly, COLOR2D (26, 36, 48));
	}
	// Vertical 8-step grid
	unsigned nSteps = 8;
	int stepW = (gw - 24) / (int) nSteps;
	for (unsigned st = 0; st < nSteps; st++)
	{
		int sx = gx + 12 + (int) st * stepW;
		m_pG->DrawLine (sx, gy + 2, sx, gy + gh - 3, COLOR2D (24, 32, 44));
	}

	if (mode == 0)
	{
		m_pG->DrawLine (gx + 16, gy + gh / 2, gx + gw - 16, gy + gh / 2, COL_BORDER);
		m_pG->DrawText (gx + gw / 2, gy + gh / 2 - 7, COL_TXT_DIM, T (K_ARP_OFF_LBL), C2DGraphics::AlignCenter);
	}
	else
	{
		// Compute normalized pitch heights (0..11) for 8 steps
		int maxP = (int) oct * 3;
		if (maxP < 3) maxP = 3;
		int prevX = -1, prevY = -1;
		int gatePx = 8 + ((int) gate * (stepW - 14)) / 127;
		if (gatePx > stepW - 4) gatePx = stepW - 4;
		int swingPx = (swing * (stepW / 4)) / 64;

		for (unsigned st = 0; st < nSteps; st++)
		{
			int sx = gx + 12 + (int) st * stepW + ((st & 1) ? swingPx : 0);
			if (sx < gx + 4) sx = gx + 4;
			if (sx + gatePx > gx + gw - 4) sx = gx + gw - 4 - gatePx;

			int pVal = 0;
			if (mode == 1)      pVal = (int) st % (maxP + 1);			// UP
			else if (mode == 2) pVal = maxP - ((int) st % (maxP + 1));		// DN
			else if (mode == 3) { int c = (int) st % 6; pVal = (c <= 3 ? c : 6 - c) * maxP / 3; } // U/D
			else if (mode == 4) { int c = (int) st % 6; pVal = (c <= 3 ? 3 - c : c - 3) * maxP / 3; } // DNU
			else if (mode == 5) { unsigned h = (st * 13u + (unsigned) ptrn * 7u + 3u) % 11u; pVal = ((int) h * maxP) / 10; } // RND
			else                pVal = maxP / 2;					// CHD

			if (mode == 6) // CHD: vertical chord stack
			{
				for (unsigned cn = 0; cn < 4; cn++)
				{
					int cy = gy + gh - 16 - (int) cn * 24;
					m_pG->DrawRect (sx, cy - 5, gatePx, 10, (st & 1) ? COL_CYAN : COL_GREEN);
				}
			}
			else
			{
				int ny = gy + gh - 14 - (pVal * (gh - 28)) / maxP;
				if (prevX >= 0)
				{
					m_pG->DrawLine (prevX, prevY, sx, ny, COL_CYAN_DIM);
				}
				T2DColor barCol = (st == 0) ? COL_AMBER : ((st & 1) ? COL_CYAN : COL_GREEN);
				m_pG->DrawRect (sx, ny - 5, gatePx, 10, barCol);
				m_pG->DrawRectOutline (sx, ny - 5, gatePx, 10, COL_BG);
				prevX = sx + gatePx;
				prevY = ny;
			}
		}
	}

	// 7 Interactive Mode Pills
	for (unsigned m = 0; m < 7; m++)
	{
		unsigned px = 24 + m * 64;
		DrawPillButton (px, 208, 60, 30, s_ArpMode[m], mode == m, m == 0 ? COL_RED : COL_CYAN);
	}

	// =========================================================================
	// Top-Right Card: HOLD, UNISON & OCTAVE interactive blocks
	// =========================================================================
	m_pG->DrawRect (494, 50, 296, 198, COL_CARD_BG);
	m_pG->DrawRectOutline (494, 50, 296, 198, COL_BORDER);
	m_pG->DrawRect (494, 50, 296, 3, COL_AMBER);

	// HOLD toggle [4]
	DrawBadge (508, 64, 3, bHold);
	m_pG->DrawText (532, 65, COL_TXT_DIM, T (K_ARP_HOLD));
	DrawPillButton (508, 86, 268, 32, bHold ? T (K_ON) : T (K_OFF), bHold, COL_GREEN);

	// OCTAVE 1..4 selector [3]
	DrawBadge (508, 128, 2, TRUE);
	m_pG->DrawText (532, 129, COL_TXT_DIM, T (K_ARP_OCTAVE));
	for (unsigned o = 0; o < 4; o++)
	{
		CString ol; ol.Format ("%u", o + 1);
		DrawPillButton (508 + o * 68, 150, 62, 28, (const char *) ol, oct == (o + 1), COL_CYAN);
	}

	// UNISON selector (OFF / 2x / 4x)
	m_pG->DrawText (508, 188, COL_TXT_DIM, T (K_ARP_UNISON));
	static const char *const s_UniLbl[3] = { "OFF", "2x", "4x" };
	for (unsigned u = 0; u < 3; u++)
	{
		DrawPillButton (508 + u * 91, 208, 85, 30, s_UniLbl[u], State.nUnisonMode == u, COL_AMBER);
	}

	// =========================================================================
	// Bottom Row: 4 Graphical Parameter Tiles
	// =========================================================================
	CString s;

	// Tile 1: PATTERN [2]
	m_pG->DrawRect (10, 258, 186, 106, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 258, 186, 106, COL_BORDER);
	DrawBadge (22, 268, 1, TRUE);
	m_pG->DrawText (46, 269, COL_TXT_DIM, T (K_ARP_PTRN));
	s.Format ("P%02u / 63", (unsigned) ptrn);
	m_pG->DrawText (103, 298, COL_CYAN, (const char *) s, C2DGraphics::AlignCenter);
	DrawBarGauge (22, 330, 162, 16, (int) ptrn, 0, 63, FALSE, COL_CYAN);

	// Tile 2: SWING [5]
	m_pG->DrawRect (208, 258, 186, 106, COL_CARD_BG);
	m_pG->DrawRectOutline (208, 258, 186, 106, COL_BORDER);
	DrawBadge (220, 268, 4, TRUE);
	m_pG->DrawText (244, 269, COL_TXT_DIM, T (K_ARP_SWING));
	char sb[12]; FormatSigned (swing, sb, 12);
	m_pG->DrawText (301, 298, swing != 0 ? COL_AMBER : COL_TXT, sb, C2DGraphics::AlignCenter);
	DrawBarGauge (220, 330, 162, 16, (int) State.Patch[133], 0, 127, TRUE, COL_AMBER);

	// Tile 3: GATE LENGTH [6]
	m_pG->DrawRect (406, 258, 186, 106, COL_CARD_BG);
	m_pG->DrawRectOutline (406, 258, 186, 106, COL_BORDER);
	DrawBadge (418, 268, 5, TRUE);
	m_pG->DrawText (442, 269, COL_TXT_DIM, T (K_ARP_LENGTH));
	s.Format ("%u%%", ((unsigned) gate * 100u) / 127u);
	m_pG->DrawText (499, 296, COL_GREEN, (const char *) s, C2DGraphics::AlignCenter);
	// Visual gate pulse waveform
	int pulseW = 14 + ((int) gate * 124) / 127;
	m_pG->DrawRect (418, 326, 162, 24, COL_BG);
	m_pG->DrawRectOutline (418, 326, 162, 24, COL_BORDER);
	m_pG->DrawLine (422, 344, 422, 332, COL_GREEN);
	m_pG->DrawLine (422, 332, 422 + pulseW, 332, COL_GREEN);
	m_pG->DrawLine (422 + pulseW, 332, 422 + pulseW, 344, COL_GREEN);
	m_pG->DrawLine (422 + pulseW, 344, 574, 344, COL_GREEN);

	// Tile 4: TEMPO
	m_pG->DrawRect (604, 258, 186, 106, COL_CARD_BG);
	m_pG->DrawRectOutline (604, 258, 186, 106, COL_BORDER);
	m_pG->DrawText (616, 269, COL_TXT_DIM, T (K_ARP_TEMPO));
	unsigned bpmShow = State.pSeq ? State.pSeq->GetBPM () : State.nBPM;
	s.Format ("%u BPM", bpmShow);
	m_pG->DrawText (697, 298, COL_GREEN, (const char *) s, C2DGraphics::AlignCenter);
	DrawBarGauge (616, 330, 162, 16, (int) tempo, 0, 127, FALSE, COL_GREEN);
}

void CEssenceUI::DrawSeqPage (const TUIState &State)
{
	if (!State.pSeq) return;
	CArpSequencer &Seq = *State.pSeq;

	// 5 Sub-tabs: SONG | SEQ | DRUM SEQ | DRUM KIT | LIBRARIAN
	DrawPillButton (10,  48, 78,  28, T (K_SEQ_SUB_SONG), State.nSeqSub == 0, COL_AMBER);
	DrawPillButton (92,  48, 76,  28, T (K_SEQ_SUB_SEQ),  State.nSeqSub == 1, COL_CYAN);
	DrawPillButton (172, 48, 108, 28, T (K_SEQ_SUB_DRUM), State.nSeqSub == 2, COL_AMBER);
	DrawPillButton (284, 48, 108, 28, T (K_SEQ_SUB_KIT),  State.nSeqSub == 3, COL_RED);
	DrawPillButton (396, 48, 114, 28, T (K_SEQ_SUB_LIB),  State.nSeqSub == 4, COL_GREEN);

	if (State.nSeqSub == 0 && State.pSong)
	{
		// SONG EDITOR (Arranger table + 4 Patch Picker buttons + tap row -> ModalSongRow)
		CSongEngine &Sg = *State.pSong;
		const TSong &song = Sg.GetSong ();
		boolean bPlay = Sg.IsPlaying ();
		unsigned curR = Sg.GetCurrentRow ();
		unsigned selR = (State.nSongSelRow < song.ucRowCount) ? State.nSongSelRow : 0u;
		unsigned top  = (State.nSongTopRow < song.ucRowCount) ? State.nSongTopRow : 0u;

		m_pG->DrawText (518, 55, COL_AMBER, song.Name);
		static const char *const s_RollSpdLbl[4] = { "R:2BAR", "R:1BAR", "R:1/2B", "R:1BT" };
		DrawPillButton (624, 48, 84, 28, s_RollSpdLbl[song.ucRollSpeed & 3u], TRUE, COL_RED);
		DrawPillButton (714, 48, 76, 28, bPlay ? "STOP" : "PLAY", bPlay, COL_GREEN);

		// 4 Explicit Part Patch buttons (tap opens ModalPatchPicker!)
		for (unsigned p = 0; p < 4; p++)
		{
			char nb[20];
			const char *pNm = State.pGetPatchName
				? State.pGetPatchName (State.Parts[p].nBank, State.Parts[p].nPatchIdx, nb)
				: "Init";
			CString pl;
			pl.Format ("P%u:%c%03u %.8s", p + 1u, (char) ('A' + (State.Parts[p].nBank % 26u)),
				   State.Parts[p].nPatchIdx + 1u, pNm);
			DrawPillButton (10 + (int) p * 197, 81, 189, 26, (const char *) pl,
					State.Parts[p].bEnabled, State.Parts[p].bEnabled ? COL_CYAN : COL_BORDER);
		}

		// Column header bar
		m_pG->DrawRect (10, 111, 780, 22, COLOR2D (24, 30, 42));
		m_pG->DrawText (20,  114, COL_TXT_DIM, "#");
		m_pG->DrawText (66,  114, COL_CYAN,    "P1");
		m_pG->DrawText (136, 114, COL_CYAN,    "P2");
		m_pG->DrawText (206, 114, COL_CYAN,    "P3");
		m_pG->DrawText (276, 114, COL_CYAN,    "P4");
		m_pG->DrawText (346, 114, COL_AMBER,   "DRM");
		m_pG->DrawText (426, 114, COL_TXT_DIM, T (K_SONG_BLK));
		m_pG->DrawText (504, 114, COL_GREEN,   T (K_SONG_REPS));
		m_pG->DrawText (574, 114, COL_TXT_DIM, T (K_SONG_TR));
		m_pG->DrawText (640, 114, COL_TXT_DIM, "BPM");
		m_pG->DrawText (712, 114, COL_RED,     T (K_LIVE_MUTE));

		static const char *const s_Blk[5] = { "ALL", "1-16", "17-32", "33-48", "49-64" };
		auto FmtPat = [](s8 p, char *out)
		{
			if (p < 0) { out[0] = '-'; out[1] = '-'; out[2] = '-'; out[3] = '\0'; }
			else if (p < 16) { CString s; s.Format ("P%02d", (int) p + 1); CopyStr (out, (const char *) s, 6); }
			else { CString s; s.Format ("U%02d", (int) p - 15); CopyStr (out, (const char *) s, 6); }
		};

		for (unsigned row = 0; row < 5; row++)
		{
			unsigned ri = top + row;
			int ry = 138 + (int) row * 36;
			if (ri >= song.ucRowCount)
			{
				m_pG->DrawRect (10, ry, 780, 32, COLOR2D (14, 16, 20));
				m_pG->DrawRectOutline (10, ry, 780, 32, COL_BORDER);
				continue;
			}
			const TSongRow &rw = song.Rows[ri];
			boolean bSel = (ri == selR);
			boolean bNow = (bPlay && ri == curR);
			m_pG->DrawRect (10, ry, 780, 32, bNow ? COLOR2D (18, 48, 28) : (bSel ? COL_CARD_SEL : COL_CARD_BG));
			m_pG->DrawRectOutline (10, ry, 780, 32, bNow ? COL_GREEN : (bSel ? COL_AMBER : COL_BORDER));

			CString num; num.Format ("%02u", ri + 1u);
			m_pG->DrawText (18, ry + 8, bNow ? COL_GREEN : (bSel ? COL_AMBER : COL_TXT_DIM), (const char *) num);

			char pb[8];
			for (unsigned p = 0; p < 4; p++)
			{
				FmtPat (rw.cMelPat[p], pb);
				boolean bM = (rw.ucMuteMask & (1u << p)) != 0;
				m_pG->DrawText (66 + (int) p * 70, ry + 8, bM ? COL_RED : (rw.cMelPat[p] >= 0 ? COL_CYAN : COL_TXT_DIM), pb);
			}
			FmtPat (rw.cDrumPat, pb);
			m_pG->DrawText (346, ry + 8, (rw.ucMuteMask & SONG_MUTE_DRUM) ? COL_RED : (rw.cDrumPat >= 0 ? COL_AMBER : COL_TXT_DIM), pb);
			m_pG->DrawText (420, ry + 8, COL_TXT, s_Blk[rw.ucBlock % 5u]);

			CString rs;
			if (rw.ucReps == 0) rs = "INF"; else rs.Format ("x%u", (unsigned) rw.ucReps);
			m_pG->DrawText (504, ry + 8, COL_GREEN, (const char *) rs);

			FormatSigned ((int) rw.cTranspose, pb, sizeof (pb));
			m_pG->DrawText (574, ry + 8, rw.cTranspose != 0 ? COL_AMBER : COL_TXT_DIM, pb);

			CString bs;
			if (rw.ucBPM == 0) bs = "KEEP"; else bs.Format ("%u", (unsigned) rw.ucBPM);
			m_pG->DrawText (638, ry + 8, rw.ucBPM ? COL_CYAN : COL_TXT_DIM, (const char *) bs);

			CString ms; ms.Format ("%c%c%c%c%c",
				(rw.ucMuteMask & 1) ? '-' : '1',
				(rw.ucMuteMask & 2) ? '-' : '2',
				(rw.ucMuteMask & 4) ? '-' : '3',
				(rw.ucMuteMask & 8) ? '-' : '4',
				(rw.ucMuteMask & 16) ? '-' : 'D');
			m_pG->DrawText (712, ry + 8, rw.ucMuteMask ? COL_RED : COL_GREEN, (const char *) ms);
		}

		// Bottom row editor actions (11 touch buttons: ADD | DUPL | DEL | UP | DN | CLR | COPY | PASTE | REN | LOAD | SAVE)
		DrawPillButton (10,  326, 64, 34, T (K_SONG_ADD), FALSE, COL_GREEN);
		DrawPillButton (78,  326, 64, 34, T (K_SEQ_LIB_DUPL), FALSE, COL_AMBER);
		DrawPillButton (146, 326, 64, 34, T (K_SEQ_LIB_DEL), FALSE, COL_RED);
		DrawPillButton (214, 326, 46, 34, T (K_SONG_UP), FALSE, COL_CYAN);
		DrawPillButton (264, 326, 46, 34, T (K_SONG_DN), FALSE, COL_CYAN);
		DrawPillButton (316, 326, 66, 34, T (K_SONG_CLR), FALSE, COL_RED);
		DrawPillButton (386, 326, 70, 34, T (K_SONG_COPY), FALSE, COL_CYAN);
		DrawPillButton (460, 326, 72, 34, T (K_SONG_PASTE), FALSE, COL_AMBER);
		DrawPillButton (538, 326, 78, 34, T (K_RENAME), FALSE, COL_AMBER);
		DrawPillButton (620, 326, 82, 34, T (K_LOAD), FALSE, COL_CYAN);
		DrawPillButton (706, 326, 84, 34, T (K_SEQ_LIB_SAVE), FALSE, COL_GREEN);
		return;
	}

	if (State.nSeqSub == 1)
	{
		const char *pCurName = State.SeqCurName[State.nActivePart & 3u];
		if (pCurName[0])
			m_pG->DrawText (526, 55, COL_AMBER, pCurName);
		boolean bAnyRun = Seq.IsPlaying () || (State.pDrums && State.pDrums->IsPlaying ());
		DrawPillButton (734, 48, 56, 28, T (K_ALL), bAnyRun, COL_GREEN);

		boolean bPlay = Seq.IsPlaying ();
		boolean bRec  = Seq.IsRecording ();

		DrawPillButton (10,  82, 86, 32, bPlay ? T (K_SEQ_STOP) : T (K_SEQ_PLAY), bPlay, COL_GREEN);
		DrawPillButton (102, 82, 76, 32, bRec ? T (K_SEQ_REC_ON) : T (K_SEQ_REC), bRec, COL_RED);
		DrawPillButton (184, 82, 66, 32, T (K_SEQ_CLR), FALSE, COL_RED);
		DrawPillButton (258, 82, 34, 32, "-", FALSE, COL_CYAN);
		CString bs; bs.Format ("%u BPM", Seq.GetBPM ());
		m_pG->DrawText (334, 91, COL_CYAN, (const char *) bs, C2DGraphics::AlignCenter);
		DrawPillButton (376, 82, 34, 32, "+", FALSE, COL_CYAN);
		DrawPillButton (418, 82, 34, 32, "-", FALSE, COL_AMBER);
		CString ls; ls.Format ("%s %u", T (K_SEQ_LEN), Seq.GetLength ());
		m_pG->DrawText (494, 91, COL_AMBER, (const char *) ls, C2DGraphics::AlignCenter);
		DrawPillButton (536, 82, 34, 32, "+", FALSE, COL_AMBER);
		CString ds; ds.Format ("%s %s", T (K_SEQ_DIV), s_DivNames[Seq.GetDivision () % 5]);
		DrawPillButton (580, 82, 210, 32, (const char *) ds, FALSE, COL_CYAN);

		// Flag row + block selector (1-16 | 17-32 | 33-48 | 49-64)
		DrawPillButton (10,  120, 122, 28, T (K_SEQ_PLAY_OVER), Seq.GetFlag (SQ_FLAG_PLAY_OVER), COL_CYAN);
		DrawPillButton (138, 120, 122, 28, T (K_SEQ_KEY_LATCH), Seq.GetFlag (SQ_FLAG_KEY_LATCH), COL_GREEN);
		DrawPillButton (266, 120, 122, 28, T (K_SEQ_REC_QUANT), Seq.GetFlag (SQ_FLAG_REC_QUANT), COL_AMBER);
		DrawPillButton (394, 120, 114, 28, T (K_SEQ_PATCH_ARP), Seq.GetFlag (SQ_FLAG_PATCH_ARP), COL_CYAN);

		static const char *const s_BlkLbl[4] = { "1-16", "17-32", "33-48", "49-64" };
		unsigned blk = State.nSeqBlock & 3u;
		for (unsigned b = 0; b < 4; b++)
		{
			boolean bInLen = (b * 16u < Seq.GetLength ());
			DrawPillButton (518 + (int) b * 68, 120, 64, 28, s_BlkLbl[b], blk == b, bInLen ? COL_AMBER : COL_BORDER);
		}

		// 16-step grid for active block
		unsigned cur = Seq.GetCurrentStep ();
		unsigned seqLen = Seq.GetLength ();
		for (unsigned i = 0; i < 16; i++)
		{
			unsigned gIdx = blk * 16u + i;
			unsigned col = i % 8;
			unsigned row = i / 8;
			unsigned x = 10 + col * 98;
			unsigned y = 158 + row * 102;
			boolean bActiveRange = (gIdx < seqLen);
			TSQStep st = Seq.GetStep (gIdx);
			boolean bNow = (bPlay && (gIdx == cur));

			boolean bSel = (gIdx == State.nSeqSelStep);
			T2DColor bg = !bActiveRange ? COLOR2D (18, 20, 24)
				    : (st.ucActive ? (bNow ? COL_GREEN : COL_BLUE_DARK) : (bNow ? COL_CARD_SEL : COL_CARD_BG));
			T2DColor ol = !bActiveRange ? COL_BORDER
				    : (bNow ? COL_GREEN : (bSel ? COL_AMBER : (st.ucActive ? COL_CYAN : COL_BORDER)));
			m_pG->DrawRect (x, y, 92, 94, bg);
			m_pG->DrawRectOutline (x, y, 92, 94, ol);
			if (bSel && !bNow) m_pG->DrawRectOutline (x + 1, y + 1, 90, 92, COL_AMBER);

			CString lbl; lbl.Format ("%02u", gIdx + 1u);
			m_pG->DrawText (x + 8, y + 8, st.ucActive && bNow ? COL_BG : (bSel ? COL_AMBER : COL_TXT_DIM), (const char *) lbl);
			// Mini expression badges
			if (st.ucActive)
			{
				int bx = (int) x + 42;
				if (st.ucFlags & SQ_STEP_ACCENT) { m_pG->DrawText (bx, y + 8, bNow ? COL_BG : COL_RED, "A"); bx += 11; }
				if (st.ucFlags & SQ_STEP_TIE)    { m_pG->DrawText (bx, y + 8, bNow ? COL_BG : COL_CYAN, "T"); bx += 11; }
				if (st.ucFlags & SQ_STEP_SLIDE)  { m_pG->DrawText (bx, y + 8, bNow ? COL_BG : COL_AMBER, "S"); bx += 11; }
				if (st.ucRatchet >= 2u && st.ucRatchet <= 4u)
				{
					CString rc; rc.Format ("x%u", (unsigned) st.ucRatchet);
					m_pG->DrawText (bx, y + 8, bNow ? COL_BG : COL_AMBER, (const char *) rc);
				}
			}
			char ob[12]; FormatSigned ((int) st.cOffset, ob, 12);
			m_pG->DrawText (x + 46, y + 36, !bActiveRange ? COL_BORDER : (st.ucActive ? (bNow ? COL_BG : COL_CYAN) : COL_TXT_DIM),
					st.ucActive ? ob : "---", C2DGraphics::AlignCenter);
			unsigned prb = st.ucProb ? (unsigned) st.ucProb : 100u;
			CString v; v.Format ("V%u", (unsigned) st.ucVelocity);
			m_pG->DrawText (x + 8, y + 68, st.ucActive && bNow ? COL_BG : COL_TXT_DIM, (const char *) v);
			CString pv; pv.Format ("%u%%", prb);
			m_pG->DrawText (x + 84, y + 68, st.ucActive && bNow ? COL_BG : (prb < 100 ? COL_AMBER : COL_TXT_DIM),
					(const char *) pv, C2DGraphics::AlignRight);
		}
		return;
	}

	if (State.nSeqSub == 2 && State.pDrums)
	{
		// DRUM SEQ (11 instruments x 16 visible steps, 1..64 length)
		CDrumEngine &Dr = *State.pDrums;
		boolean bPlay = Dr.IsPlaying ();
		unsigned cur = Dr.GetCurrentStep ();
		unsigned len = Dr.GetLength ();
		unsigned blk = State.nDrumBlock & 3u;

		if (State.DrumCurName[0])
			m_pG->DrawText (526, 55, COL_AMBER, State.DrumCurName);
		DrawPillButton (672, 48, 56, 28, "STEP", FALSE, COL_CYAN);
		DrawPillButton (734, 48, 56, 28, T (K_ALL), bPlay || Seq.IsPlaying (), COL_GREEN);

		// Transport row (y=80..110)
		DrawPillButton (10,  80, 92, 30, bPlay ? T (K_SEQ_STOP) : T (K_SEQ_PLAY), bPlay, COL_GREEN);
		DrawPillButton (108, 80, 64, 30, T (K_SEQ_CLR), FALSE, COL_RED);
		DrawPillButton (178, 80, 32, 30, "-", FALSE, COL_CYAN);
		CString bs; bs.Format ("%u BPM", Dr.GetBPM ());
		m_pG->DrawText (248, 88, COL_CYAN, (const char *) bs, C2DGraphics::AlignCenter);
		DrawPillButton (286, 80, 32, 30, "+", FALSE, COL_CYAN);
		DrawPillButton (324, 80, 32, 30, "-", FALSE, COL_AMBER);
		CString ls; ls.Format ("%s %u", T (K_SEQ_LEN), len);
		m_pG->DrawText (396, 88, COL_AMBER, (const char *) ls, C2DGraphics::AlignCenter);
		DrawPillButton (436, 80, 32, 30, "+", FALSE, COL_AMBER);
		CString ds; ds.Format ("%s", s_DivNames[Dr.GetDivision () % 5]);
		DrawPillButton (474, 80, 56, 30, (const char *) ds, FALSE, COL_CYAN);

		static const char *const s_BlkLbl[4] = { "1-16", "17-32", "33-48", "49-64" };
		for (unsigned b = 0; b < 4; b++)
		{
			boolean bInLen = (b * 16u < len);
			DrawPillButton (536 + (int) b * 64, 80, 60, 30, s_BlkLbl[b], blk == b, bInLen ? COL_AMBER : COL_BORDER);
		}

		// 11 tracks x 16 steps grid (y=116..358 -> 22px per row)
		for (unsigned ins = 0; ins < DR_NI; ins++)
		{
			int ry = 116 + (int) ins * 22;
			boolean bSel = (State.nDrumSelIns == ins);
			m_pG->DrawRect (10, ry, 50, 20, bSel ? COL_AMBER : COL_CARD_BG);
			m_pG->DrawRectOutline (10, ry, 50, 20, bSel ? COL_AMBER : COL_BORDER);
			m_pG->DrawText (35, ry + 4, bSel ? COL_BLACK : COL_TXT, CDrumEngine::GetInstName (ins), C2DGraphics::AlignCenter);

			for (unsigned c = 0; c < 16; c++)
			{
				unsigned gs = blk * 16u + c;
				int cx = 64 + (int) c * 45 + (int) (c / 4) * 3;
				boolean bIn = (gs < len);
				boolean bOn = bIn && Dr.GetStep (ins, gs);
				boolean bNow = (bPlay && gs == cur);
				boolean bCellSel = (ins == State.nDrumSelIns && gs == State.nDrumSelStep);
				u8 acc = Dr.GetStepAccent (ins, gs);

				T2DColor fill = !bIn ? COLOR2D (14, 16, 20)
					      : (bOn ? (bNow ? COL_GREEN : (acc == 2 ? COL_RED : (acc == 1 ? COL_AMBER : COL_CYAN)))
						     : (bNow ? COL_CARD_SEL : ((c & 4) ? COLOR2D (26, 30, 38) : COL_CARD_BG)));
				m_pG->DrawRect (cx, ry, 42, 20, fill);
				if (bNow) m_pG->DrawRectOutline (cx, ry, 42, 20, COL_GREEN);
				else if (bCellSel) m_pG->DrawRectOutline (cx, ry, 42, 20, COL_TXT);
			}
		}
		return;
	}

	if (State.nSeqSub == 3 && State.pDrums)
	{
		// DRUM KIT editor
		CDrumEngine &Dr = *State.pDrums;
		TDrumKit &kit = Dr.GetKit ();
		unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
		TDrumKitParam &kp = kit.Ins[ins];

		// 11 instrument selector pills (y=82..112)
		for (unsigned i = 0; i < DR_NI; i++)
		{
			int bx = 10 + (int) i * 71;
			DrawPillButton (bx, 82, 67, 30, CDrumEngine::GetInstName (i), i == ins, i < 5 ? COL_AMBER : COL_CYAN);
		}

		// Left card: Selected Instrument Parameters
		m_pG->DrawRect (10, 120, 480, 242, COL_CARD_BG);
		m_pG->DrawRectOutline (10, 120, 480, 242, COL_AMBER);
		CString hdr; hdr.Format ("%s  %s", CDrumEngine::GetInstName (ins), (ins < 5 && kp.ucModel) ? "(TR-909)" : "(TR-808)");
		m_pG->DrawText (24, 130, COL_AMBER, (const char *) hdr);
		DrawPillButton (374, 126, 106, 28, T (K_DR_HIT), FALSE, COL_GREEN);

		auto DrawRow = [&](unsigned encIdx, int ry, const char *pLbl, const char *pVal, int val, int minV, int maxV, boolean bBip, T2DColor col)
		{
			DrawBadge (18, ry + 4, encIdx, TRUE);
			m_pG->DrawText (42, ry + 6, COL_TXT, pLbl);
			DrawPillButton (114, ry, 32, 24, "-", FALSE, col);
			DrawBarGauge (152, ry + 4, 210, 16, val, minV, maxV, bBip, col);
			DrawPillButton (368, ry, 32, 24, "+", FALSE, col);
			m_pG->DrawText (408, ry + 6, col, pVal);
		};

		char vb[16];
		CString cs;
		cs.Format ("%u", (unsigned) kp.ucLev);
		DrawRow (0, 164, T (K_DR_LEV), (const char *) cs, (int) kp.ucLev, 0, 127, FALSE, COL_GREEN);

		FormatSigned ((int) kp.ucTune - 12, vb, sizeof (vb));
		DrawRow (1, 196, T (K_DR_TUNE), vb, (int) kp.ucTune, 0, 24, TRUE, COL_CYAN);

		FormatSigned ((int) kp.ucDecay - 12, vb, sizeof (vb));
		DrawRow (2, 228, T (K_DR_DECAY), vb, (int) kp.ucDecay, 0, 24, TRUE, COL_AMBER);

		cs.Format ("%u", (unsigned) kp.ucAtt);
		DrawRow (3, 260, T (K_DR_CLICK), (const char *) cs, (int) kp.ucAtt, 0, 25, FALSE, COL_RED);

		FormatSigned ((int) kp.ucTone - 12, vb, sizeof (vb));
		DrawRow (4, 292, T (K_DR_TONE), vb, (int) kp.ucTone, 0, 24, TRUE, COL_CYAN);

		FormatSigned ((int) kp.cPan, vb, sizeof (vb));
		DrawRow (5, 324, T (K_DR_PAN), vb, (int) kp.cPan + 50, 0, 100, TRUE, COL_GREEN);

		// Right card: MODEL + MASTER BUS
		m_pG->DrawRect (502, 120, 288, 242, COL_CARD_BG);
		m_pG->DrawRectOutline (502, 120, 288, 242, COL_CYAN);
		m_pG->DrawText (516, 130, COL_CYAN, T (K_DR_MASTER_BUS));

		if (ins < 5)
		{
			CString mdl; mdl.Format ("%s: %s", T (K_DR_MODEL), kp.ucModel ? "909" : "808");
			DrawPillButton (516, 160, 260, 30, (const char *) mdl, kp.ucModel != 0, COL_AMBER);
		}
		else
		{
			DrawPillButton (516, 160, 260, 30, T (K_DR_METAL_NOISE), FALSE, COL_BORDER);
		}

		// Bus level
		CString bl; bl.Format ("%s %u", T (K_DR_BUS_LVL), (unsigned) kit.ucBusLevel);
		m_pG->DrawText (516, 200, COL_GREEN, (const char *) bl);
		DrawPillButton (516, 220, 44, 26, "-", FALSE, COL_GREEN);
		DrawBarGauge (566, 225, 160, 16, (int) kit.ucBusLevel, 0, 127, FALSE, COL_GREEN);
		DrawPillButton (732, 220, 44, 26, "+", FALSE, COL_GREEN);

		// Bus drive
		CString bd; bd.Format ("%s %u%%", T (K_DR_BUS_DRV), (unsigned) kit.ucBusDrive);
		m_pG->DrawText (516, 252, COL_RED, (const char *) bd);
		DrawPillButton (516, 272, 44, 26, "-", FALSE, COL_RED);
		DrawBarGauge (566, 277, 160, 16, (int) kit.ucBusDrive, 0, 100, FALSE, COL_RED);
		DrawPillButton (732, 272, 44, 26, "+", FALSE, COL_RED);

		// Bus Comp & Output
		static const char *const s_CompLbl[4] = { "OFF", "L", "M", "H" };
		static const char *const s_OutLbl[4]  = { "1-2", "3-4", "5-6", "7-8" };
		CString cm; cm.Format ("%s: %s", T (K_DR_BUS_COMP), s_CompLbl[kit.ucBusComp & 3u]);
		DrawPillButton (516, 304, 126, 24, (const char *) cm, kit.ucBusComp > 0, COL_CYAN);
		CString om; om.Format ("%s: %s", T (K_DR_BUS_OUT), s_OutLbl[kit.ucBusOut & 3u]);
		DrawPillButton (650, 304, 126, 24, (const char *) om, FALSE, COL_AMBER);

		// Reset & Save
		DrawPillButton (516, 333, 126, 24, T (K_DR_RESET), FALSE, COL_RED);
		DrawPillButton (650, 333, 126, 24, T (K_SEQ_LIB_SAVE), FALSE, COL_GREEN);
		return;
	}

	// Sub-tab 4: SHARED LIBRARIAN (MELODIC | DRUM | SONG)
	const boolean bDrum = (State.nSeqLibMode == 1);
	const boolean bSong = (State.nSeqLibMode == 2);
	DrawPillButton (516, 48, 94, 28, T (K_LIB_FILTER_ARP),  State.nSeqLibMode == 0, COL_CYAN);
	DrawPillButton (614, 48, 82, 28, T (K_LIB_FILTER_DRUM), State.nSeqLibMode == 1, COL_AMBER);
	DrawPillButton (700, 48, 90, 28, T (K_SEQ_SUB_SONG),    State.nSeqLibMode == 2, COL_GREEN);

	const unsigned presetCnt = bSong ? SONG_LIB_PRESET_COUNT : (bDrum ? DR_LIB_PRESET_COUNT : SEQ_LIB_PRESET_COUNT);
	const unsigned totalCnt  = bSong ? SONG_LIB_TOTAL_COUNT  : (bDrum ? DR_LIB_TOTAL_COUNT  : SEQ_LIB_TOTAL_COUNT);
	const unsigned maxPages  = totalCnt / 8u; // 3 for SONG (24), 6 for MELODIC/DRUM (48)
	const unsigned pg        = State.nSeqLibPage % maxPages;
	const unsigned base      = pg * 8u;
	const unsigned sel       = (State.nSeqLibSel < totalCnt) ? State.nSeqLibSel : 0u;
	const unsigned curStep   = bDrum && State.pDrums ? State.pDrums->GetCurrentStep () : Seq.GetCurrentStep ();

	const int listH    = bSong ? 242 : 212;
	const int rowPitch = bSong ? 30  : 26;
	const int rowH     = bSong ? 28  : 24;
	const int textYOff = bSong ? 7   : 5;

	m_pG->DrawRect (10, 82, 466, listH, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 82, 466, listH, COL_BORDER);
	for (unsigned row = 0; row < 8; row++)
	{
		unsigned idx = base + row;
		int ry = 84 + (int) row * rowPitch;
		boolean bSel = (idx == sel);
		boolean bPreset = (idx < presetCnt);
		boolean bUsed = bSong ? (State.pSongLib && State.pSongLib[idx].ucUsed)
			      : (bDrum ? (State.pDrumLib && State.pDrumLib[idx].ucUsed)
				       : (State.pSeqLib && State.pSeqLib[idx].ucUsed));
		boolean bPrev = (State.bSeqLibPreview && State.nSeqLibPreviewMode == State.nSeqLibMode &&
				 State.nSeqLibPreviewIdx == (int) idx);

		if (bSel) m_pG->DrawRect (12, ry, 462, rowH, COL_CARD_SEL);
		else if (bPrev) m_pG->DrawRect (12, ry, 462, rowH, COL_BLUE_DARK);
		if (bSel) m_pG->DrawRectOutline (12, ry, 462, rowH, bPreset ? COL_AMBER : (bSong ? COL_GREEN : COL_CYAN));

		CString tag;
		if (bPreset) tag.Format ("P%02u", idx + 1u);
		else         tag.Format ("U%02u", (idx - presetCnt) + 1u);
		m_pG->DrawText (20, ry + textYOff, bPreset ? COL_AMBER : (bSong ? COL_GREEN : COL_CYAN), (const char *) tag);

		const char *pName = bUsed ? (bSong ? State.pSongLib[idx].Name : (bDrum ? State.pDrumLib[idx].Name : State.pSeqLib[idx].Name)) : T (K_SEQ_LIB_EMPTY);
		m_pG->DrawText (68, ry + textYOff, bUsed ? COL_TXT : COL_TXT_DIM, pName);

		if (bUsed)
		{
			CString meta;
			if (bSong)
			{
				meta.Format ("%u %s", (unsigned) State.pSongLib[idx].ucRowCount, T (K_SONG_ROW));
			}
			else
			{
				unsigned bpmV = bDrum ? (unsigned) State.pDrumLib[idx].ucBPM : (unsigned) State.pSeqLib[idx].ucBPM;
				unsigned lenV = bDrum ? (unsigned) State.pDrumLib[idx].ucLength : (unsigned) State.pSeqLib[idx].ucLength;
				meta.Format ("%u BPM / %u", bpmV, lenV ? lenV : 16u);
			}
			m_pG->DrawText (442, ry + textYOff, bPrev ? COL_GREEN : COL_TXT_DIM, (const char *) meta, C2DGraphics::AlignRight);
		}
		if (bPrev) m_pG->DrawText (464, ry + textYOff, COL_GREEN, ">", C2DGraphics::AlignRight);
	}

	// Fixed page buttons (labels never change when switching pages)
	if (bSong)
	{
		for (unsigned p = 0; p < 3u; p++)
		{
			CString lbl;
			if (p == 0u)      lbl.Format ("%s 1-8", T (K_SEQ_LIB_PRESET));
			else if (p == 1u) lbl = T (K_SEQ_LIB_USER1);
			else              lbl = T (K_SEQ_LIB_USER2);
			DrawPillButton (10 + (int) p * 158, 330, 150, 32, (const char *) lbl, pg == p, p == 0u ? COL_AMBER : COL_GREEN);
		}
	}
	else
	{
		for (unsigned p = 0; p < 6u; p++)
		{
			CString lbl;
			if (p == 0u)      lbl.Format ("%s 1-8",  T (K_SEQ_LIB_PRESET));
			else if (p == 1u) lbl.Format ("%s 9-16", T (K_SEQ_LIB_PRESET));
			else if (p == 2u) lbl = T (K_SEQ_LIB_USER1);
			else if (p == 3u) lbl = T (K_SEQ_LIB_USER2);
			else if (p == 4u) lbl = T (K_SEQ_LIB_USER3);
			else              lbl = T (K_SEQ_LIB_USER4);
			unsigned r = p / 3u;
			unsigned c = p % 3u;
			DrawPillButton (10 + (int) c * 158, 300 + (int) r * 34, 150, 30, (const char *) lbl, pg == p, p < 2u ? COL_AMBER : COL_CYAN);
		}
	}

	// Right detail & action card
	m_pG->DrawRect (488, 82, 302, 280, COL_CARD_BG);
	m_pG->DrawRectOutline (488, 82, 302, 280, sel < presetCnt ? COL_AMBER : (bSong ? COL_GREEN : COL_CYAN));

	boolean bPreset = (sel < presetCnt);
	boolean bUsed = bSong ? (State.pSongLib && State.pSongLib[sel].ucUsed)
		      : (bDrum ? (State.pDrumLib && State.pDrumLib[sel].ucUsed)
			       : (State.pSeqLib && State.pSeqLib[sel].ucUsed));
	boolean bPrevThis = (State.bSeqLibPreview && State.nSeqLibPreviewMode == State.nSeqLibMode &&
			     State.nSeqLibPreviewIdx == (int) sel);

	const char *pSelName = bUsed ? (bSong ? State.pSongLib[sel].Name : (bDrum ? State.pDrumLib[sel].Name : State.pSeqLib[sel].Name)) : T (K_SEQ_LIB_EMPTY);
	CString hdr;
	if (bPreset) hdr.Format ("P%02u  %s", sel + 1u, pSelName);
	else         hdr.Format ("U%02u  %s", (sel - presetCnt) + 1u, pSelName);
	m_pG->DrawText (502, 94, bPreset ? COL_AMBER : (bSong ? COL_GREEN : COL_CYAN), (const char *) hdr);

	if (bUsed && bSong)
	{
		CString meta;
		meta.Format ("%u %s  |  PATCH %s",
			     (unsigned) State.pSongLib[sel].ucRowCount,
			     T (K_SONG_ROW),
			     State.pSongLib[sel].ucHasPatches ? "ON" : "---");
		m_pG->DrawText (502, 114, COL_TXT_DIM, (const char *) meta);
	}
	else if (bUsed)
	{
		unsigned bpmV = bDrum ? (unsigned) State.pDrumLib[sel].ucBPM : (unsigned) State.pSeqLib[sel].ucBPM;
		unsigned divV = bDrum ? (unsigned) State.pDrumLib[sel].ucDivision : (unsigned) State.pSeqLib[sel].ucDivision;
		unsigned lenV = bDrum ? (unsigned) State.pDrumLib[sel].ucLength : (unsigned) State.pSeqLib[sel].ucLength;
		CString meta;
		meta.Format ("%u BPM  |  %s %s  |  %s %u", bpmV, T (K_SEQ_DIV), s_DivNames[divV % 5], T (K_SEQ_LEN), lenV ? lenV : 16u);
		m_pG->DrawText (502, 114, COL_TXT_DIM, (const char *) meta);
	}

	// Mini preview graph (melodic bars, 11x16 drum matrix, or song row summary)
	m_pG->DrawRect (500, 136, 278, 70, COL_BG);
	m_pG->DrawRectOutline (500, 136, 278, 70, COL_BORDER);
	if (bUsed)
	{
		if (bSong)
		{
			const TSong &sg = State.pSongLib[sel];
			unsigned show = sg.ucRowCount > 4u ? 4u : sg.ucRowCount;
			for (unsigned r = 0; r < show; r++)
			{
				char tb[12];
				FormatSigned ((int) sg.Rows[r].cTranspose, tb, sizeof (tb));
				CString line;
				line.Format ("R%02u  x%u  TR%s  %c%c%c%c%c",
					     r + 1u,
					     (unsigned) sg.Rows[r].ucReps,
					     tb,
					     (sg.Rows[r].ucMuteMask & 1) ? '-' : '1',
					     (sg.Rows[r].ucMuteMask & 2) ? '-' : '2',
					     (sg.Rows[r].ucMuteMask & 4) ? '-' : '3',
					     (sg.Rows[r].ucMuteMask & 8) ? '-' : '4',
					     (sg.Rows[r].ucMuteMask & 16) ? '-' : 'D');
				m_pG->DrawText (508, 140 + (int) r * 16, COL_GREEN, (const char *) line);
			}
		}
		else if (bDrum)
		{
			const TDrumPattern &dp = State.pDrumLib[sel];
			for (unsigned ins = 0; ins < DR_NI; ins++)
			{
				for (unsigned i = 0; i < 16; i++)
				{
					int px = 506 + (int) i * 17;
					int py = 140 + (int) ins * 6;
					if ((dp.OnMask[ins] >> i) & 1ull)
					{
						boolean bNow = (bPrevThis && (i == (curStep & 15u)));
						m_pG->DrawRect (px, py, 13, 4, bNow ? COL_GREEN : (bPreset ? COL_AMBER : COL_CYAN));
					}
				}
			}
		}
		else
		{
			const TSeqLibEntry &se = State.pSeqLib[sel];
			for (unsigned i = 0; i < 16; i++)
			{
				const TSQStep &st = se.Steps[i];
				int bx = 506 + (int) i * 17;
				if (st.ucActive)
				{
					int norm = (int) st.cOffset + 12;
					if (norm < 2) norm = 2;
					if (norm > 36) norm = 36;
					int bh = (norm * 54) / 36;
					if (bh < 6) bh = 6;
					boolean bNow = (bPrevThis && (i == (curStep & 15u)));
					m_pG->DrawRect (bx, 200 - bh, 12, bh, bNow ? COL_GREEN : (bPreset ? COL_AMBER : COL_CYAN));
				}
				else m_pG->DrawRect (bx, 198, 12, 2, COL_BORDER);
			}
		}
	}

	DrawPillButton (500, 214, 278, 38, bPrevThis ? T (K_SEQ_LIB_STOP_PREV) : T (K_SEQ_LIB_PREVIEW), bPrevThis, COL_GREEN);
	DrawPillButton (500, 260, 134, 34, T (K_SEQ_LIB_LOAD), FALSE, COL_CYAN);
	DrawPillButton (644, 260, 134, 34, T (K_SEQ_LIB_SAVE), FALSE, COL_GREEN);
	DrawPillButton (500, 302, 88,  34, T (K_SEQ_LIB_DUPL), FALSE, COL_AMBER);
	DrawPillButton (596, 302, 88,  34, T (K_SEQ_LIB_RENAME), FALSE, bPreset ? COL_BORDER : COL_CYAN);
	DrawPillButton (692, 302, 86,  34, T (K_SEQ_LIB_DEL), FALSE, bPreset ? COL_BORDER : COL_RED);
}

static const char *const s_MicroScaleNames[12] = {
	"12-TET", "JUST (PTOLEMY)", "PYTHAGOREAN", "MEANTONE 1/4",
	"WERCKMEISTER", "KIRNBERGER", "VALLOTTI", "YOUNG",
	"MAQAM RAST", "MAQAM BAYATI", "PELOG GAMELAN", "PARTCH 12"
};

static const unsigned s_MasterTuneHz[5] = { 415, 432, 440, 442, 444 };

static const char *const s_MMNotesUI[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
static const T2DColor COL_MM_CLK = COLOR2D (180, 120, 255);

static void FormatMMNote (u8 n, char *out)
{
	int oct = (int) (n / 12u) - 1;
	const char *nm = s_MMNotesUI[n % 12u];
	unsigned i = 0;
	while (nm[i]) { out[i] = nm[i]; i++; }
	if (oct < 0) { out[i++] = '-'; out[i++] = (char) ('0' + (-oct)); }
	else         { out[i++] = (char) ('0' + oct); }
	out[i] = '\0';
}

static boolean MMUIPasses (const TUIState &st, const TMidiMonEntry &e)
{
	if (!(st.nMidiMonFilterMask & e.ucFilter)) return FALSE;
	if (st.nMidiMonSrcFilter == 0u && e.ucSource == 2u) return FALSE; // ALL hides SEQ by default
	if (st.nMidiMonSrcFilter == 1u && e.ucSource != 0u) return FALSE; // DIN only
	if (st.nMidiMonSrcFilter == 2u && e.ucSource != 1u) return FALSE; // USB only
	if (st.nMidiMonSrcFilter == 3u && e.ucSource != 2u) return FALSE; // SEQ only
	// 4u = ALL+SEQ passes DIN (0), USB (1), and SEQ (2)
	if (st.nMidiMonChFilter > 0u && e.ucStatus < 0xF0u)
	{
		if (((unsigned) (e.ucStatus & 0x0Fu) + 1u) != st.nMidiMonChFilter) return FALSE;
	}
	return TRUE;
}

static const char *const s_VelPresetNames[6] = { "LINEAR", "SOFT", "HARD", "LOG", "EXP", "FIXED" };

static void VelDrawPoint (TUIState &State, int mx, int my)
{
	// Graph box: x=24..360 (w=336), y=78..322 (h=244)
	int vx = ((mx - 24) * 127) / 336;
	int vy = 127 - (((my - 78) * 127) / 244);
	if (vx < 1) vx = 1;
	if (vx > 127) vx = 127;
	if (vy < 1) vy = 1;
	if (vy > 127) vy = 127;
	if (State.nVelLastX >= 1 && State.nVelLastX != vx)
	{
		int x0 = State.nVelLastX;
		int y0 = (int) State.VelActiveLUT[x0];
		int step = (vx > x0) ? 1 : -1;
		int span = (vx > x0) ? (vx - x0) : (x0 - vx);
		for (int x = x0; x != vx; x += step)
		{
			int d = (x > x0) ? (x - x0) : (x0 - x);
			int iy = y0 + ((vy - y0) * d) / span;
			if (iy < 1) iy = 1;
			if (iy > 127) iy = 127;
			State.VelActiveLUT[x] = (u8) iy;
		}
	}
	State.VelActiveLUT[vx] = (u8) vy;
	State.VelActiveLUT[0] = 0;
	State.nVelLastX = vx;
}

void CEssenceUI::DrawGloLearnPage (const TUIState &State)
{
	const T2DColor colMag = COLOR2D (240, 80, 160);
	const TMidiLearnSet *pAct = State.pLearnActive;
	const TMidiLearnSet *pLib = State.pLearnLib;
	unsigned actCnt = pAct ? (unsigned) pAct->ucCount : 0u;
	const char *actName = (pAct && pAct->szName[0]) ? pAct->szName : "DEFAULT";

	// Toolbar (y = 48..76)
	DrawPillButton (10,  48, 126, 28, T (K_ML_MAPPINGS), State.nLearnSub == 0, COL_CYAN);
	DrawPillButton (144, 48, 130, 28, T (K_ML_SETS),     State.nLearnSub == 1, COL_AMBER);
	m_pG->DrawRect (286, 48, 348, 28, COL_CARD_BG);
	m_pG->DrawRectOutline (286, 48, 348, 28, COL_BORDER);
	boolean bDirty = FALSE;
	if (pAct && pLib && State.nLearnActiveSlot < MIDI_LEARN_LIB_SLOTS && pLib[State.nLearnActiveSlot].ucUsed)
		bDirty = (memcmp (pAct, &pLib[State.nLearnActiveSlot], sizeof (TMidiLearnSet)) != 0);
	else if (pAct && pAct->ucCount > 0)
		bDirty = TRUE;
	CString setLbl;
	setLbl.Format ("SET: %s%s (%u/%u)", actName, bDirty ? "*" : "", actCnt, (unsigned) MIDI_LEARN_MAX_ENTRIES);
	m_pG->DrawText (460, 55, COL_TXT, (const char *) setLbl, C2DGraphics::AlignCenter);
	CString lrnLbl; lrnLbl.Format ("LEARN: %s", State.bMidiLearnMode ? T (K_ON) : T (K_OFF));
	DrawPillButton (644, 48, 146, 28, (const char *) lrnLbl, State.bMidiLearnMode, colMag);

	if (State.nLearnSub == 0)
	{
		// MAPPINGS summary table (7 visible rows)
		m_pG->DrawRect (10, 82, 780, 230, COL_CARD_BG);
		m_pG->DrawRectOutline (10, 82, 780, 230, COL_BORDER);
		m_pG->DrawText (20,  87, COL_TXT_DIM, "#");
		m_pG->DrawText (48,  87, COL_TXT_DIM, "CH / CC");
		m_pG->DrawText (144, 87, COL_TXT_DIM, "CONTROL");
		m_pG->DrawText (306, 87, COL_TXT_DIM, "PART");
		m_pG->DrawText (368, 87, COL_TXT_DIM, "VALUE");
		m_pG->DrawText (584, 87, COL_TXT_DIM, "RANGE");
		m_pG->DrawText (720, 87, COL_TXT_DIM, "STATE");
		m_pG->DrawLine (10, 105, 790, 105, COL_BORDER);

		unsigned top = State.nLearnTop;
		if (top >= MIDI_LEARN_MAX_ENTRIES) top = 0;
		for (unsigned r = 0; r < 7; r++)
		{
			unsigned idx = top + r;
			int ry = 108 + (int) r * 29;
			if (idx >= MIDI_LEARN_MAX_ENTRIES) break;
			boolean bSel = (State.nLearnSel == idx);
			if (pAct && pAct->Entries[idx].ucUsed)
			{
				const TMidiLearnEntry &e = pAct->Entries[idx];
				boolean bOff = (e.ucDisabled != 0);
				m_pG->DrawRect (14, ry, 772, 26, bSel ? COLOR2D (18, 44, 62) : COL_BG);
				m_pG->DrawRectOutline (14, ry, 772, 26, bSel ? COL_CYAN : COL_BORDER);
				CString numS; numS.Format ("%02u", idx + 1u);
				m_pG->DrawText (20, ry + 6, bSel ? COL_CYAN : COL_TXT_DIM, (const char *) numS);
				CString ccS;
				if (e.ucMidiCh == 0) ccS.Format ("ANY CC%03u", (unsigned) e.ucCC);
				else                 ccS.Format ("C%02u CC%03u", (unsigned) e.ucMidiCh, (unsigned) e.ucCC);
				m_pG->DrawText (48, ry + 6, bOff ? COL_TXT_DIM : COL_GREEN, (const char *) ccS);
				char shortCtl[20];
				CopyStr (shortCtl, e.szName, sizeof (shortCtl));
				m_pG->DrawText (144, ry + 6, bOff ? COL_TXT_DIM : COL_TXT, shortCtl);
				CString pS;
				if (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
				    e.ucTarget == MLT_PART_PAN || e.ucTarget == MLT_PART_MUTE ||
				    e.ucTarget == MLT_PART_SOLO || e.ucTarget == MLT_LIVE_CUT)
				{
					if (e.ucPart == 0) pS = "ACT";
					else               pS.Format ("P%u", (unsigned) e.ucPart);
				}
				else
				{
					pS = "--";
				}
				m_pG->DrawText (306, ry + 6, bOff ? COL_TXT_DIM : (e.ucPart == 0 ? COL_AMBER : COL_CYAN), (const char *) pS);

				// Live parameter value mini-slider + numeric readout
				int bx = 368, by = ry + 7, bw = 154, bh = 12;
				m_pG->DrawRect (bx, by, bw, bh, COL_BG);
				m_pG->DrawRectOutline (bx, by, bw, bh, COL_BORDER);
				int sysSpan = (int) e.sSysMax - (int) e.sSysMin;
				if (sysSpan <= 0) sysSpan = 1;
				int ux0 = bx + 1 + (((int) e.sUserMin - (int) e.sSysMin) * (bw - 2)) / sysSpan;
				int ux1 = bx + 1 + (((int) e.sUserMax - (int) e.sSysMin) * (bw - 2)) / sysSpan;
				if (ux0 < bx + 1) ux0 = bx + 1;
				if (ux1 > bx + bw - 1) ux1 = bx + bw - 1;
				if (ux1 > ux0)
					m_pG->DrawRect (ux0, by + 1, ux1 - ux0, bh - 2, bOff ? COLOR2D (28, 32, 38) : COLOR2D (16, 48, 66));

				int curVal = (int) State.nLearnRowVal[idx];
				if (curVal < (int) e.sSysMin) curVal = (int) e.sSysMin;
				if (curVal > (int) e.sSysMax) curVal = (int) e.sSysMax;
				int px = bx + 1 + ((curVal - (int) e.sSysMin) * (bw - 2)) / sysSpan;
				if (px < bx + 1) px = bx + 1;
				if (px > bx + bw - 2) px = bx + bw - 2;
				T2DColor fCol = bOff ? COL_TXT_DIM : COL_GREEN;
				if ((int) e.sSysMin < 0 && (int) e.sSysMax > 0)
				{
					int zx = bx + 1 + ((0 - (int) e.sSysMin) * (bw - 2)) / sysSpan;
					if (zx < bx + 1) zx = bx + 1;
					if (zx > bx + bw - 2) zx = bx + bw - 2;
					if (px >= zx) m_pG->DrawRect (zx, by + 2, px - zx + 1, bh - 4, fCol);
					else          m_pG->DrawRect (px, by + 2, zx - px + 1, bh - 4, fCol);
					m_pG->DrawLine (zx, by + 1, zx, by + bh - 2, COL_TXT_DIM);
				}
				else if (px > bx + 1)
				{
					m_pG->DrawRect (bx + 1, by + 2, px - (bx + 1), bh - 4, fCol);
				}
				int mx = (px >= bx + bw - 2) ? (bx + bw - 3) : px;
				m_pG->DrawRect (mx, by + 1, 2, bh - 2, bOff ? COL_TXT_DIM : COL_TXT);

				CString vS; vS.Format ("%d", curVal);
				m_pG->DrawText (568, ry + 6, bOff ? COL_TXT_DIM : COL_GREEN, (const char *) vS, C2DGraphics::AlignRight);

				CString rS; rS.Format ("%d..%d", (int) e.sUserMin, (int) e.sUserMax);
				m_pG->DrawText (584, ry + 6, bOff ? COL_TXT_DIM : COL_CYAN, (const char *) rS);
				DrawPillButton (720, ry + 2, 60, 22, bOff ? T (K_OFF) : T (K_ON), !bOff, bOff ? COL_RED : COL_GREEN);
			}
			else if (r == 0 && actCnt == 0)
			{
				m_pG->DrawText (400, ry + 68, COL_TXT_DIM, T (K_ML_TOUCH_HINT), C2DGraphics::AlignCenter);
			}
		}

		// Bottom action bar (y = 320..358)
		boolean bHasSel = (pAct && State.nLearnSel < MIDI_LEARN_MAX_ENTRIES && pAct->Entries[State.nLearnSel].ucUsed);
		boolean bSelOff = bHasSel && (pAct->Entries[State.nLearnSel].ucDisabled != 0);
		DrawPillButton (10,  320,  44, 38, "<", FALSE, COL_CYAN);
		DrawPillButton (60,  320,  44, 38, ">", FALSE, COL_CYAN);
		DrawPillButton (110, 320,  82, 38, bHasSel ? (bSelOff ? T (K_ON) : T (K_OFF)) : "ON/OFF", bHasSel && !bSelOff, bSelOff ? COL_GREEN : COL_RED);
		DrawPillButton (198, 320,  78, 38, "EDIT", bHasSel, COL_CYAN);
		DrawPillButton (282, 320, 114, 38, T (K_ML_RELEARN), bHasSel, COL_AMBER);
		DrawPillButton (402, 320,  74, 38, "DEL",  bHasSel, COL_RED);
		DrawPillButton (482, 320, 134, 38, T (K_ML_CLEAR_ALL), actCnt > 0, COL_RED);
		DrawPillButton (622, 320, 168, 38, T (K_ML_SETS), FALSE, COL_AMBER);
		return;
	}

	// Sub-view 1: SETS (16-slot Librarian)
	m_pG->DrawRect (10, 82, 462, 276, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 82, 462, 276, COL_BORDER);
	DrawPillButton (18,  88, 218, 26, "SLOTS 1-8",  State.nLearnLibPage == 0, COL_CYAN);
	DrawPillButton (244, 88, 218, 26, "SLOTS 9-16", State.nLearnLibPage == 1, COL_CYAN);

	unsigned base = (State.nLearnLibPage & 1u) * 8u;
	for (unsigned r = 0; r < 8; r++)
	{
		unsigned slot = base + r;
		int ry = 122 + (int) r * 28;
		boolean bSel = (State.nLearnLibSlot == slot);
		boolean bUsed = (pLib && pLib[slot].ucUsed);
		boolean bAct = bUsed && (State.nLearnActiveSlot == slot);
		m_pG->DrawRect (18, ry, 446, 25, bSel ? COLOR2D (46, 36, 12) : COL_BG);
		m_pG->DrawRectOutline (18, ry, 446, 25, bSel ? COL_AMBER : (bAct ? COL_GREEN : COL_BORDER));
		CString sl;
		if (bUsed) sl.Format ("%02u  %-16s", slot + 1u, pLib[slot].szName);
		else       sl.Format ("%02u  --- empty ---", slot + 1u);
		m_pG->DrawText (28, ry + 5, bAct ? COL_GREEN : (bUsed ? COL_TXT : COL_TXT_DIM), (const char *) sl);
		if (bUsed)
		{
			CString cntS; cntS.Format ("(%u)", (unsigned) pLib[slot].ucCount);
			m_pG->DrawText (456, ry + 5, COL_CYAN, (const char *) cntS, C2DGraphics::AlignRight);
		}
	}

	// Right panel: selected slot preview + 2x3 action buttons
	unsigned sel = State.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
	m_pG->DrawRect (482, 82, 308, 276, COL_CARD_BG);
	m_pG->DrawRectOutline (482, 82, 308, 276, COL_BORDER);
	CString sh;
	if (pLib && pLib[sel].ucUsed) sh.Format ("#%02u  %s (%u)", sel + 1u, pLib[sel].szName, (unsigned) pLib[sel].ucCount);
	else                          sh.Format ("#%02u  (empty)", sel + 1u);
	m_pG->DrawText (496, 92, COL_AMBER, (const char *) sh);
	m_pG->DrawLine (492, 114, 780, 114, COL_BORDER);

	if (pLib && pLib[sel].ucUsed && pLib[sel].ucCount > 0)
	{
		unsigned shown = 0;
		for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES && shown < 5; i++)
		{
			if (!pLib[sel].Entries[i].ucUsed) continue;
			const TMidiLearnEntry &e = pLib[sel].Entries[i];
			CString pl; pl.Format ("CC%03u  %s", (unsigned) e.ucCC, e.szName);
			m_pG->DrawText (496, 122 + (int) shown * 20, COL_TXT_DIM, (const char *) pl);
			shown++;
		}
	}
	else
	{
		m_pG->DrawText (636, 160, COL_TXT_DIM, "---", C2DGraphics::AlignCenter);
	}

	DrawPillButton (494, 240, 90, 44, T (K_LOAD),   pLib && pLib[sel].ucUsed, COL_GREEN);
	DrawPillButton (591, 240, 90, 44, T (K_BRWS_SAVE), TRUE, COL_CYAN);
	DrawPillButton (688, 240, 90, 44, T (K_RENAME), TRUE, COL_AMBER);
	DrawPillButton (494, 296, 90, 44, T (K_COPY),   pLib && pLib[sel].ucUsed, COL_CYAN);
	DrawPillButton (591, 296, 90, 44, T (K_SONG_PASTE), State.bLearnHasClip, COL_AMBER);
	DrawPillButton (688, 296, 90, 44, "DELETE",     pLib && pLib[sel].ucUsed, COL_RED);
}

void CEssenceUI::DrawGloPage (const TUIState &State)
{
	if (State.nGloSub == 4)
	{
		DrawGloLearnPage (State);
		return;
	}
	if (State.nGloSub == 3)
	{
		boolean bCustom = (State.nVelCurveIdx >= 6u);
		static const TI18nKey s_VelPKeys[6] = { K_VEL_P_LIN, K_VEL_P_SOFT, K_VEL_P_HARD, K_VEL_P_LOG, K_VEL_P_EXP, K_VEL_P_FIX };
		// Left card: Interactive X-Y Velocity Curve Graph
		m_pG->DrawRect (10, 50, 362, 314, COL_CARD_BG);
		m_pG->DrawRectOutline (10, 50, 362, 314, bCustom ? COL_AMBER : COL_CYAN);
		CString hdr;
		if (State.nVelCurveIdx < 6u) hdr.Format ("%s: %s", T (K_GLO_SUB_VEL), T (s_VelPKeys[State.nVelCurveIdx]));
		else                         hdr.Format ("%s: %s", T (K_GLO_SUB_VEL), State.VelCustomNames[State.nVelCurveIdx - 6u]);
		m_pG->DrawText (24, 57, bCustom ? COL_AMBER : COL_CYAN, (const char *) hdr);

		int gx = 24, gy = 78, gw = 336, gh = 244;
		m_pG->DrawRect (gx, gy, gw, gh, COL_BG);
		m_pG->DrawRectOutline (gx, gy, gw, gh, COL_BORDER);
		for (int g = 1; g < 4; g++)
		{
			m_pG->DrawLine (gx + (gw * g) / 4, gy, gx + (gw * g) / 4, gy + gh, COLOR2D (26, 34, 46));
			m_pG->DrawLine (gx, gy + (gh * g) / 4, gx + gw, gy + (gh * g) / 4, COLOR2D (26, 34, 46));
		}
		// Linear reference diagonal
		m_pG->DrawLine (gx, gy + gh - 1, gx + gw - 1, gy, COLOR2D (56, 66, 80));

		// Plotted velocity curve (thick 2px line)
		T2DColor cCol = bCustom ? COL_AMBER : COL_CYAN;
		int px0 = gx, py0 = gy + gh - 1 - ((int) State.VelActiveLUT[0] * (gh - 2)) / 127;
		for (int i = 1; i < 128; i++)
		{
			int px = gx + (i * (gw - 2)) / 127;
			int py = gy + gh - 1 - ((int) State.VelActiveLUT[i] * (gh - 2)) / 127;
			m_pG->DrawLine (px0, py0, px, py, cCol);
			if (py0 > gy) m_pG->DrawLine (px0, py0 - 1, px, (py > gy) ? py - 1 : py, cCol);
			px0 = px; py0 = py;
		}
		// Live playing velocity dot
		if (State.nLastVelIn > 0)
		{
			int dx = gx + ((int) State.nLastVelIn * (gw - 2)) / 127;
			int dy = gy + gh - 1 - ((int) State.nLastVelOut * (gh - 2)) / 127;
			m_pG->DrawCircle (dx, dy, 5, COL_GREEN);
			m_pG->DrawCircleOutline (dx, dy, 6, COL_TXT);
		}
		m_pG->DrawText (24, 334, COL_TXT_DIM, T (K_VEL_HINT));
		CString io; io.Format ("%u -> %u", (unsigned) State.nLastVelIn, (unsigned) State.nLastVelOut);
		m_pG->DrawText (360, 334, COL_GREEN, (const char *) io, C2DGraphics::AlignRight);

		// Right card: 6 Built-in presets + 4 Custom named slots + Save/Rename/Reset
		m_pG->DrawRect (384, 50, 406, 314, COL_CARD_BG);
		m_pG->DrawRectOutline (384, 50, 406, 314, COL_BORDER);
		for (unsigned i = 0; i < 6; i++)
		{
			int bx = 398 + (int) (i % 3u) * 128;
			int by = 62  + (int) (i / 3u) * 44;
			DrawPillButton (bx, by, 120, 36, T (s_VelPKeys[i]), State.nVelCurveIdx == i, i == 0 ? COL_GREEN : COL_CYAN);
		}
		for (unsigned s = 0; s < 4; s++)
		{
			int sy = 160 + (int) s * 34;
			boolean bSel = (State.nVelCustomSel == s);
			boolean bAct = (State.nVelCurveIdx == 6u + s);
			m_pG->DrawRect (398, sy, 378, 29, bAct ? COLOR2D (48, 36, 12) : (bSel ? COL_CARD_SEL : COL_BG));
			m_pG->DrawRectOutline (398, sy, 378, 29, bAct ? COL_AMBER : (bSel ? COL_CYAN : COL_BORDER));
			CString lbl; lbl.Format ("%u: %s", s + 1u, State.VelCustomNames[s]);
			m_pG->DrawText (412, sy + 7, bAct ? COL_AMBER : COL_TXT, (const char *) lbl);
			if (bAct) m_pG->DrawText (764, sy + 7, COL_GREEN, T (K_ON), C2DGraphics::AlignRight);
		}
		DrawPillButton (398, 308, 90, 38, T (K_VEL_SAVE),   TRUE,  COL_GREEN);
		DrawPillButton (494, 308, 90, 38, T (K_RENAME),     TRUE,  COL_CYAN);
		DrawPillButton (590, 308, 90, 38, T (K_VEL_SMOOTH), TRUE,  COL_AMBER);
		DrawPillButton (686, 308, 90, 38, T (K_VEL_RESET),  FALSE, COL_RED);
		return;
	}
	if (State.nGloSub == 2)
	{
		// Row 1: Filter pills (NOTE, CC, PC, PB, AT, CLK, SYS | CH | SRC | HEX)
		static const TI18nKey s_FKeys[7] = { K_MM_NOTE, K_MM_CC, K_MM_PC, K_MM_PB, K_MM_AT, K_MM_CLK, K_MM_SYS };
		for (unsigned i = 0; i < 7; i++)
		{
			boolean bOn = (State.nMidiMonFilterMask & (1u << i)) != 0u;
			DrawPillButton (10 + (int) i * 62, 48, 58, 28, T (s_FKeys[i]), bOn, i == 5 ? COL_MM_CLK : COL_CYAN);
		}
		CString chStr;
		if (State.nMidiMonChFilter == 0) chStr.Format ("%s:%s", T (K_MM_CH), T (K_ALL));
		else                             chStr.Format ("%s:%u", T (K_MM_CH), State.nMidiMonChFilter);
		DrawPillButton (450, 48, 86, 28, (const char *) chStr, State.nMidiMonChFilter > 0, COL_AMBER);

		const char *srcTxt = (State.nMidiMonSrcFilter == 0) ? T (K_ALL) :
				     (State.nMidiMonSrcFilter == 1 ? "DIN" :
				     (State.nMidiMonSrcFilter == 2 ? "USB" :
				     (State.nMidiMonSrcFilter == 3 ? "SEQ" : "ALL+SEQ")));
		CString srcStr; srcStr.Format ("%s:%s", T (K_MM_SRC), srcTxt);
		DrawPillButton (542, 48, 102, 28, (const char *) srcStr, State.nMidiMonSrcFilter > 0,
				State.nMidiMonSrcFilter >= 3u ? COL_CYAN : COL_AMBER);

		DrawPillButton (650, 48, 64, 28, T (K_MM_HEX), State.bMidiMonShowHex, COL_GREEN);

		CString rxStr; rxStr.Format ("RX:%u", State.nMidiMonTotalRx % 100000u);
		m_pG->DrawText (720, 56, COL_TXT_DIM, (const char *) rxStr);

		// Row 2: Controls (PAUSE/LIVE, CLEAR, LOG USB, PANIC) + status readout
		DrawPillButton (10,  82, 92,  30, State.bMidiMonPaused ? T (K_MM_RESUME) : T (K_MM_PAUSE),
				State.bMidiMonPaused, State.bMidiMonPaused ? COL_AMBER : COL_CYAN);
		DrawPillButton (108, 82, 92,  30, T (K_MM_CLEAR), FALSE, COL_CYAN);
		DrawPillButton (206, 82, 148, 30, State.bMidiMonLogging ? T (K_MM_LOG_STOP) : T (K_MM_LOG_START),
				State.bMidiMonLogging, State.bMidiMonLogging ? COL_RED : COL_GREEN);
		DrawPillButton (360, 82, 96,  30, T (K_MM_PANIC), FALSE, COL_RED);

		m_pG->DrawRect (464, 82, 326, 30, COL_CARD_BG);
		m_pG->DrawRectOutline (464, 82, 326, 30, State.bMidiMonLogging ? COL_RED : COL_BORDER);
		CString stat;
		if (State.bMidiMonLogging)
		{
			stat.Format ("REC %u evt (%u.%u KB)  |  CLK:%u BPM",
				     State.nMidiMonLogEvents, State.nMidiMonLogBytes / 1024u,
				     ((State.nMidiMonLogBytes % 1024u) * 10u) / 1024u, State.nMidiMonClockBPM);
			m_pG->DrawText (474, 90, COL_RED, (const char *) stat);
		}
		else
		{
			stat.Format ("CLK:%u BPM  |  USB: %s",
				     State.nMidiMonClockBPM, State.bUSBDriveOK ? T (K_OK) : T (K_NO));
			m_pG->DrawText (474, 90, State.bUSBDriveOK ? COL_GREEN : COL_TXT_DIM, (const char *) stat);
		}

		// Scrolling event log window (10 visible rows, newest at bottom)
		m_pG->DrawRect (10, 118, 780, 212, COL_BG);
		m_pG->DrawRectOutline (10, 118, 780, 212, State.bMidiMonPaused ? COL_AMBER : COL_BORDER);

		const unsigned kMaxRows = 10;
		TMidiMonEntry visible[kMaxRows];
		unsigned nVis = 0;
		if (State.pMidiMonBuf != 0 && State.nMidiMonCount > 0)
		{
			for (unsigned back = 0; back < State.nMidiMonCount && nVis < kMaxRows; back++)
			{
				unsigned idx = (State.nMidiMonHead + MIDI_MON_CAP - 1u - back) % MIDI_MON_CAP;
				const TMidiMonEntry &e = State.pMidiMonBuf[idx];
				if (MMUIPasses (State, e))
				{
					visible[nVis++] = e;
				}
			}
		}

		if (nVis == 0)
		{
			m_pG->DrawText (400, 216, COL_TXT_DIM, T (K_MM_NO_EVENTS), C2DGraphics::AlignCenter);
		}
		else
		{
			for (unsigned r = 0; r < nVis; r++)
			{
				// Draw oldest at top, newest at bottom
				const TMidiMonEntry &e = visible[nVis - 1u - r];
				unsigned ry = 124 + r * 20;
				if (r & 1u) m_pG->DrawRect (12, ry - 2, 776, 19, COLOR2D (18, 22, 30));

				CString tStr;
				tStr.Format ("%03u.%03u", (e.nTimeMs / 1000u) % 1000u, e.nTimeMs % 1000u);
				m_pG->DrawText (18, ry, COL_TXT_DIM, (const char *) tStr);
				m_pG->DrawText (96, ry, e.ucSource == 2u ? COL_AMBER : (e.ucSource == 1u ? COL_GREEN : COL_CYAN),
						e.ucSource == 2u ? "SEQ" : (e.ucSource == 1u ? "USB" : "DIN"));

				if (e.ucStatus < 0xF0u)
				{
					CString cStr; cStr.Format ("Ch%02u", (unsigned) (e.ucStatus & 0x0Fu) + 1u);
					m_pG->DrawText (140, ry, COL_TXT, (const char *) cStr);
				}
				else
				{
					m_pG->DrawText (140, ry, COL_TXT_DIM, "--");
				}

				u8 tp = (e.ucStatus < 0xF0u) ? (u8) (e.ucStatus & 0xF0u) : e.ucStatus;
				T2DColor evCol = COL_TXT;
				CString ev;
				char nStr[8];
				if (tp == 0x90u && e.ucData2 > 0u)
				{
					FormatMMNote (e.ucData1 & 127u, nStr);
					ev.Format ("NoteOn  %-3s (%3u) V%u", nStr, e.ucData1, e.ucData2);
					evCol = COL_GREEN;
				}
				else if (tp == 0x80u || (tp == 0x90u && e.ucData2 == 0u))
				{
					FormatMMNote (e.ucData1 & 127u, nStr);
					ev.Format ("NoteOff %-3s (%3u)", nStr, e.ucData1);
					evCol = COL_TXT_DIM;
				}
				else if (tp == 0xB0u)
				{
					ev.Format ("CC #%3u = %3u", e.ucData1, e.ucData2);
					evCol = COL_AMBER;
				}
				else if (tp == 0xC0u)
				{
					ev.Format ("PC %03u", e.ucData1);
					evCol = COL_CYAN;
				}
				else if (tp == 0xE0u)
				{
					int pb = ((int) e.ucData1 | ((int) e.ucData2 << 7)) - 8192;
					ev.Format ("PB %s%d", pb > 0 ? "+" : "", pb);
					evCol = COL_CYAN;
				}
				else if (tp == 0xD0u)
				{
					ev.Format ("AT %u", e.ucData1);
					evCol = COL_CYAN;
				}
				else if (tp == 0xA0u)
				{
					FormatMMNote (e.ucData1 & 127u, nStr);
					ev.Format ("PolyAT %-3s = %u", nStr, e.ucData2);
					evCol = COL_CYAN;
				}
				else if (e.ucStatus == 0xF8u) { ev = "Clock";    evCol = COL_MM_CLK; }
				else if (e.ucStatus == 0xFAu) { ev = "Start";    evCol = COL_MM_CLK; }
				else if (e.ucStatus == 0xFBu) { ev = "Continue"; evCol = COL_MM_CLK; }
				else if (e.ucStatus == 0xFCu) { ev = "Stop";     evCol = COL_MM_CLK; }
				else if (e.ucStatus == 0xF0u) { ev = "SysEx Start"; evCol = COL_RED; }
				else if (e.ucStatus == 0xF7u) { ev = "SysEx End";   evCol = COL_RED; }
				else { ev.Format ("Sys 0x%02X", e.ucStatus); evCol = COL_RED; }
				m_pG->DrawText (196, ry, evCol, (const char *) ev);

				if (State.bMidiMonShowHex)
				{
					CString hx;
					if (e.ucLen == 1u)      hx.Format ("%02X", e.ucStatus);
					else if (e.ucLen == 2u) hx.Format ("%02X %02X", e.ucStatus, e.ucData1);
					else                    hx.Format ("%02X %02X %02X", e.ucStatus, e.ucData1, e.ucData2);
					m_pG->DrawText (660, ry, COL_TXT_DIM, (const char *) hx);
				}
			}
		}

		// Bottom Stuck Notes Diagnostic Strip (tap = PANIC)
		boolean bStuck = (State.nMidiMonStuckCount > 0u);
		m_pG->DrawRect (10, 336, 780, 30, bStuck ? COLOR2D (56, 16, 16) : COL_CARD_BG);
		m_pG->DrawRectOutline (10, 336, 780, 30, bStuck ? COL_RED : COL_BORDER);
		if (bStuck)
		{
			CString sStr;
			sStr.Format ("%s: %u  |  ", T (K_MM_STUCK), State.nMidiMonStuckCount);
			unsigned show = (State.nMidiMonStuckCount < 4u) ? State.nMidiMonStuckCount : 4u;
			for (unsigned i = 0; i < show; i++)
			{
				char ns[8];
				FormatMMNote (State.MidiMonStuck[i].ucNote, ns);
				CString item;
				item.Format ("Ch%u %s (%us)  ", State.MidiMonStuck[i].ucCh, ns, State.MidiMonStuck[i].nAgeSec);
				sStr += item;
			}
			m_pG->DrawText (22, 344, COL_RED, (const char *) sStr);
		}
		else
		{
			CString okStr;
			okStr.Format ("%s: %u   |   %s", T (K_MM_ACTIVE), State.nMidiMonActiveNotes, T (K_MM_NO_STUCK));
			m_pG->DrawText (22, 344, State.nMidiMonActiveNotes > 0 ? COL_GREEN : COL_TXT_DIM, (const char *) okStr);
		}
		return;
	}
	if (State.nGloSub == 1)
	{
		static const char *const s_Roots[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
		unsigned cur = State.nMicroScale;
		if (cur > 12u) cur = 0u;
		unsigned root = State.nMicroRoot % 12u;

		// Top control bar: Scale title | ROOT selector | LOAD .SCL (USB)
		m_pG->DrawRect (10, 50, 780, 40, COL_CARD_BG);
		m_pG->DrawRectOutline (10, 50, 780, 40, COL_AMBER);
		CString hdr;
		hdr.Format ("%s: %s", T (K_MICRO_SCALE_HDR),
			    cur < 12u ? s_MicroScaleNames[cur] : (State.MicroCustomName[0] ? State.MicroCustomName : T (K_MICRO_CUSTOM)));
		m_pG->DrawText (22, 62, COL_AMBER, (const char *) hdr);

		CString rLbl; rLbl.Format ("%s: %s", T (K_MICRO_ROOT), s_Roots[root]);
		DrawPillButton (450, 55, 130, 30, (const char *) rLbl, TRUE, COL_CYAN);
		DrawPillButton (588, 55, 192, 30, T (K_MICRO_LOAD_SCL), TRUE, COL_GREEN);

		// 3x4 grid of 12 built-in microtonal scales
		for (unsigned i = 0; i < 12; i++)
		{
			unsigned col = i & 3u;
			unsigned row = i >> 2u;
			int bx = 10 + (int) col * 197;
			int by = 100 + (int) row * 48;
			DrawPillButton (bx, by, 189, 40, s_MicroScaleNames[i], cur == i, i == 0 ? COL_GREEN : COL_CYAN);
		}

		// Row 4: CUSTOM .SCL slot button
		CString cLbl;
		if (State.MicroCustomName[0])
			cLbl.Format ("%s: %s", T (K_MICRO_CUSTOM), State.MicroCustomName);
		else
			cLbl.Format ("%s  (USB:/ .SCL)", T (K_MICRO_CUSTOM));
		DrawPillButton (10, 248, 780, 38, (const char *) cLbl, cur == 12u, COL_AMBER);

		// Bottom strip: 12-note cent deviation readout (C..B)
		m_pG->DrawRect (10, 296, 780, 68, COL_CARD_BG);
		m_pG->DrawRectOutline (10, 296, 780, 68, COL_BORDER);
		for (unsigned n = 0; n < 12; n++)
		{
			int nx = 14 + (int) n * 64;
			int cents = (int) (State.MicroCents12[n] + (State.MicroCents12[n] >= 0.0f ? 0.5f : -0.5f));
			boolean bIsRoot = (n == root);
			m_pG->DrawRect (nx, 302, 60, 56, bIsRoot ? COLOR2D (38, 30, 12) : COL_BG);
			m_pG->DrawRectOutline (nx, 302, 60, 56, bIsRoot ? COL_AMBER : COL_BORDER);
			m_pG->DrawText (nx + 30, 309, bIsRoot ? COL_AMBER : COL_TXT, s_Roots[n], C2DGraphics::AlignCenter);
			CString cb;
			if (cents > 0) cb.Format ("+%d", cents);
			else           cb.Format ("%d", cents);
			m_pG->DrawText (nx + 30, 333, cents == 0 ? COL_TXT_DIM : (cents > 0 ? COL_CYAN : COL_GREEN),
					(const char *) cb, C2DGraphics::AlignCenter);
		}
		return;
	}

	struct { const char *pK; CString V; } rows[3];
	rows[0].pK = T (K_GLO_AUDIO);    rows[0].V = "48 kHz -> 192 kHz I2S Master (4x) | 4-Core";
	rows[1].pK = T (K_GLO_MIDI_IN);  rows[1].V = State.LastMIDI[0] ? State.LastMIDI : T (K_GLO_WAITING);
	rows[2].pK = T (K_GLO_USB_MIDI); rows[2].V = State.bUSBMIDIOK ? T (K_GLO_CONNECTED) : T (K_GLO_NOT_ATTACHED);

	for (unsigned i = 0; i < 3; i++)
	{
		unsigned y = 50 + i * 42;
		m_pG->DrawRect (10, y, 780, 36, COL_CARD_BG);
		m_pG->DrawRectOutline (10, y, 780, 36, COL_BORDER);
		m_pG->DrawText (24, y + 11, COL_TXT_DIM, rows[i].pK);
		m_pG->DrawText (180, y + 11, i == 2 && State.bUSBMIDIOK ? COL_GREEN : COL_TXT, (const char *) rows[i].V);
	}
	// Right side of Row 0 (AUDIO): Master Tune A4 (415 / 432 / 440 / 442 / 444 Hz)
	unsigned tIdx = (State.nMasterTuneIdx < 5u) ? State.nMasterTuneIdx : 2u;
	CString mtStr; mtStr.Format ("A4: %u Hz", s_MasterTuneHz[tIdx]);
	DrawPillButton (568, 54, 212, 28, (const char *) mtStr, tIdx != 2u, COL_AMBER);
	// Right side of Row 1 (MIDI IN): Prevent screensaver on incoming DIN/USB MIDI
	DrawPillButton (568, 96, 212, 28,
			State.bMidiPreventSaver ? T (K_GLO_MIDI_NOSAVER_ON) : T (K_GLO_MIDI_NOSAVER_OFF),
			State.bMidiPreventSaver, State.bMidiPreventSaver ? COL_GREEN : COL_CYAN);
	// Right side of Row 2 (USB MIDI): SEQ MIDI OUT & SOFT THRU toggle pills
	CString seqOutLbl; seqOutLbl.Format ("%s: %s", T (K_GLO_SEQ_OUT), State.bSeqMidiOut ? T (K_ON) : T (K_OFF));
	DrawPillButton (348, 138, 212, 28, (const char *) seqOutLbl,
			State.bSeqMidiOut, State.bSeqMidiOut ? COL_AMBER : COL_CYAN);
	CString stLbl; stLbl.Format ("%s: %s", T (K_GLO_SOFT_THRU), State.bSoftThru ? T (K_ON) : T (K_OFF));
	DrawPillButton (568, 138, 212, 28, (const char *) stLbl,
			State.bSoftThru, State.bSoftThru ? COL_GREEN : COL_CYAN);

	// Row 3: Digital Output Level / Reduction slider (0..100%)
	unsigned gy = 176;
	m_pG->DrawRect (10, gy, 780, 36, COL_CARD_BG);
	m_pG->DrawRectOutline (10, gy, 780, 36, State.bDragOutGain ? COL_AMBER : COL_BORDER);
	m_pG->DrawText (24, gy + 11, COL_TXT_DIM, T (K_GLO_DIG_OUT_LVL));
	int sx = 180, sw = 510;
	unsigned pct = (State.nOutGainPct > 100u) ? 100u : State.nOutGainPct;
	DrawBarGauge (sx, gy + 11, sw, 14, (int) pct, 0, 100, FALSE, COL_AMBER);
	int kx = sx + ((int) pct * sw) / 100;
	m_pG->DrawRect (kx - 7, gy + 6, 14, 24, State.bDragOutGain ? COL_AMBER : COL_CYAN);
	m_pG->DrawRectOutline (kx - 7, gy + 6, 14, 24, COL_BG);
	CString gs; gs.Format ("%u%%", pct);
	m_pG->DrawText (774, gy + 11, COL_AMBER, (const char *) gs, C2DGraphics::AlignRight);

	// Row 4: Screen Backlight slider (10..100%, PROPTAG_SET_BACKLIGHT)
	unsigned by = 218;
	m_pG->DrawRect (10, by, 780, 36, COL_CARD_BG);
	m_pG->DrawRectOutline (10, by, 780, 36, State.bDragBacklight ? COL_CYAN : COL_BORDER);
	m_pG->DrawText (24, by + 11, COL_TXT_DIM, T (K_GLO_BACKLIGHT));
	unsigned bp = (State.nBacklightPct < 10u) ? 10u : ((State.nBacklightPct > 100u) ? 100u : State.nBacklightPct);
	DrawBarGauge (sx, by + 11, sw, 14, (int) bp, 10, 100, FALSE, COL_CYAN);
	int bkx = sx + (((int) bp - 10) * sw) / 90;
	m_pG->DrawRect (bkx - 7, by + 6, 14, 24, State.bDragBacklight ? COL_AMBER : COL_CYAN);
	m_pG->DrawRectOutline (bkx - 7, by + 6, 14, 24, COL_BG);
	CString bs; bs.Format ("%u%%", bp);
	m_pG->DrawText (774, by + 11, COL_CYAN, (const char *) bs, C2DGraphics::AlignRight);

	// Row 5: Viewing Angle Comp (0..6) | KEY LED | MODAL TIMEOUT (1..3s) | DAC SYNC [0..7]
	unsigned ay = 260;
	CString angLbl; angLbl.Format ("%s: %u / 6", T (K_GLO_ANGLE_COMP), State.nAngleComp <= 6u ? State.nAngleComp : 0u);
	DrawPillButton (10, ay, 204, 38, (const char *) angLbl, State.nAngleComp != 0, COL_CYAN);
	CString klLbl; klLbl.Format ("%s: %s", T (K_GLO_KEY_LED), State.nKeyLedLevel ? T (K_ON) : T (K_OFF));
	DrawPillButton (222, ay, 164, 38, (const char *) klLbl,
			State.nKeyLedLevel != 0, COL_AMBER);
	unsigned mtDs = State.nModalTimeoutDs;
	if (mtDs < 10u || mtDs > 30u) mtDs = 20u;
	CString mtLbl; mtLbl.Format ("%s: %u.%us", T (K_GLO_MODAL_TIME), mtDs / 10u, mtDs % 10u);
	DrawPillButton (394, ay, 206, 38, (const char *) mtLbl, TRUE, COL_CYAN);
	CString syncLbl; syncLbl.Format ("%s [%u]", T (K_GLO_DAC_SYNC), State.nTDMShift & 7u);
	DrawPillButton (608, ay, 182, 38, (const char *) syncLbl, State.nTDMShift != 5, COL_GREEN);

	// Row 6: SYSTEM | OS->SD | LANG | SAVER | REBOOT
	unsigned y4 = 310;
	m_pG->DrawRect (10, y4, 236, 52, COL_CARD_BG);
	m_pG->DrawRectOutline (10, y4, 236, 52, COL_BORDER);
	m_pG->DrawText (20, y4 + 18, COL_TXT_DIM, T (K_GLO_SYSTEM));
	m_pG->DrawText (96, y4 + 18, COL_TXT, "EssenceX v12.0");

	DrawPillButton (254, y4, 122, 52, T (K_GLO_OS_TO_SD), TRUE, COL_GREEN);

	CString langLbl;
	langLbl.Format ("%s: %s", T (K_GLO_LANG), I18nLangCode (State.Lang));
	DrawPillButton (384, y4, 114, 52, (const char *) langLbl, TRUE, COL_AMBER);

	CString ssLbl;
	if (State.nScreenSaverMin == 0) ssLbl.Format ("%s: %s", T (K_GLO_SAVER), T (K_OFF));
	else ssLbl.Format ("%s: %uM", T (K_GLO_SAVER), State.nScreenSaverMin);
	DrawPillButton (506, y4, 148, 52, (const char *) ssLbl, State.nScreenSaverMin != 0, COL_CYAN);

	DrawPillButton (662, y4, 128, 52, T (K_GLO_REBOOT), TRUE, COL_RED);
}

void CEssenceUI::DrawCreditsPage (const TUIState &State)
{
	// Top Hero Card
	m_pG->DrawRect (10, 50, 780, 62, COL_CARD_SEL);
	m_pG->DrawRectOutline (10, 50, 780, 62, COL_CYAN);
	m_pG->DrawRect (10, 50, 780, 3, COL_CYAN);
	m_pG->DrawText (400, 62, COL_CYAN, T (K_CRED_TITLE), C2DGraphics::AlignCenter);
	m_pG->DrawText (400, 86, COL_TXT_DIM, T (K_CRED_SUB), C2DGraphics::AlignCenter);

	// Left Card: Lead Developer
	m_pG->DrawRect (10, 120, 385, 112, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 120, 385, 112, COL_BORDER);
	m_pG->DrawRect (10, 120, 385, 3, COL_AMBER);
	m_pG->DrawText (24, 130, COL_AMBER, T (K_CRED_LEAD));
	m_pG->DrawText (24, 154, COL_TXT, "Fabio Montarsolo");
	m_pG->DrawText (24, 174, COL_CYAN, "aka PandaR1 / TheSynthMaster");
	m_pG->DrawText (24, 196, COL_TXT_DIM, T (K_CRED_LEAD_D1));
	m_pG->DrawText (24, 212, COL_TXT_DIM, T (K_CRED_LEAD_D2));

	// Right Card: Sound Engine
	m_pG->DrawRect (405, 120, 385, 112, COL_CARD_BG);
	m_pG->DrawRectOutline (405, 120, 385, 112, COL_BORDER);
	m_pG->DrawRect (405, 120, 385, 3, COL_GREEN);
	m_pG->DrawText (419, 130, COL_GREEN, T (K_CRED_ENGINE));
	m_pG->DrawText (419, 154, COL_TXT, "J0KERPACK");
	m_pG->DrawText (419, 174, COL_CYAN, T (K_CRED_ENG_D1));
	m_pG->DrawText (419, 196, COL_TXT_DIM, T (K_CRED_ENG_D2));
	m_pG->DrawText (419, 212, COL_TXT_DIM, "github.com/j0kerpack/InfeKt-FM1");

	// Bottom Card: Sound Designers Special Thanks
	m_pG->DrawRect (10, 240, 780, 124, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 240, 780, 124, COL_BORDER);
	m_pG->DrawRect (10, 240, 780, 3, COL_CYAN);
	m_pG->DrawText (24, 250, COL_AMBER, T (K_CRED_THANKS));
	m_pG->DrawText (24, 272, COL_TXT, T (K_CRED_THX_L1));
	m_pG->DrawText (24, 288, COL_TXT, T (K_CRED_THX_L2));

	m_pG->DrawText (24, 310, COL_CYAN, "* Manuel Schleis (Vengeance Sound)");
	m_pG->DrawText (308, 310, COL_TXT_DIM, T (K_CRED_SD1_DESC));
	m_pG->DrawText (24, 328, COL_CYAN, "* Alan Marcero");
	m_pG->DrawText (146, 328, COL_TXT_DIM, T (K_CRED_SD2_DESC));
	m_pG->DrawText (24, 346, COL_CYAN, "* Sete");
	m_pG->DrawText (82, 346, COL_TXT_DIM, T (K_CRED_SD3_DESC));
}

void CEssenceUI::DrawModal (const TUIState &State)
{
	if (State.Modal == ModalNone) return;

	if (State.Modal == ModalKeyRange)
	{
		DrawKeyRangeModal (State);
		return;
	}

	if (State.Modal == ModalRename)
	{
		DrawRenameModal (State);
		return;
	}

	if (State.Modal == ModalPatchPicker)
	{
		DrawPatchPickerModal (State);
		return;
	}

	// Quick-Select Full-Screen Modals (MULTI CH/OUT/TR & MOD SRC/DST/AMT)
	if (State.Modal == ModalPickCh)
	{
		unsigned p = State.nActivePart & 3u;
		u8 cur = State.Parts[p].ucMIDICh;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("%s %u  -  %s", T (K_PART), p + 1, T (K_PICK_MIDI_CH));
		m_pG->DrawText (400, 46, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		DrawPillButton (48, 86, 704, 46, "OMNI", cur == 0, COL_AMBER);
		for (unsigned i = 0; i < 16; i++)
		{
			unsigned col = i & 3u;
			unsigned row = i >> 2u;
			int bx = 48 + (int) col * 180;
			int by = 148 + (int) row * 56;
			CString lbl; lbl.Format ("CH %u", i + 1);
			DrawPillButton (bx, by, 164, 44, (const char *) lbl, cur == (u8) (i + 1), COL_CYAN);
		}
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), FALSE, COL_RED);
		return;
	}

	if (State.Modal == ModalPickOut)
	{
		static const char *const s_OutLbl[4] = { "OUT 1-2", "OUT 3-4", "OUT 5-6", "OUT 7-8" };
		unsigned p = State.nActivePart & 3u;
		u8 cur = State.Parts[p].ucOutput & 3u;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_AMBER);
		m_pG->DrawRect (20, 26, 760, 4, COL_AMBER);
		CString hdr; hdr.Format ("%s %u  -  %s", T (K_PART), p + 1, T (K_PICK_AUDIO_OUT));
		m_pG->DrawText (400, 56, COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);

		for (unsigned i = 0; i < 4; i++)
		{
			int bx = 48 + (int) i * 180;
			DrawPillButton (bx, 160, 164, 110, s_OutLbl[i], cur == (u8) i, i == 0 ? COL_GREEN : COL_AMBER);
		}
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), FALSE, COL_RED);
		return;
	}

	if (State.Modal == ModalPickTr)
	{
		unsigned p = State.nActivePart & 3u;
		int tr = (int) State.Parts[p].cTranspose;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("%s %u  -  %s", T (K_PART), p + 1, T (K_PICK_TRANSPOSE));
		m_pG->DrawText (400, 48, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		char vb[16]; FormatSigned (tr, vb, sizeof (vb));
		CString big; big.Format ("%s st", vb);
		m_pG->DrawText (400, 108, tr == 0 ? COL_TXT : COL_AMBER, (const char *) big, C2DGraphics::AlignCenter);

		// Quick octave buttons: -24, -12, 0, +12, +24
		static const int s_Oct[5] = { -24, -12, 0, 12, 24 };
		static const char *const s_OctLbl[5] = { "-24", "-12", "0", "+12", "+24" };
		for (unsigned i = 0; i < 5; i++)
		{
			DrawPillButton (60 + (int) i * 140, 166, 120, 48, s_OctLbl[i], tr == s_Oct[i], COL_AMBER);
		}
		// Full-width draggable bar (-24..+24)
		DrawBarGauge (60, 250, 680, 28, tr + 24, 0, 48, TRUE, COL_CYAN);
		// Fine -1 / +1 buttons
		DrawPillButton (60,  302, 200, 50, "-1", FALSE, COL_CYAN);
		DrawPillButton (540, 302, 200, 50, "+1", FALSE, COL_CYAN);
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), TRUE, COL_GREEN);
		return;
	}

	if (State.Modal == ModalPickPan)
	{
		unsigned p = State.nActivePart & 3u;
		int pan = (int) State.Parts[p].ucPan;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_GREEN);
		m_pG->DrawRect (20, 26, 760, 4, COL_GREEN);
		CString hdr; hdr.Format ("%s %u  -  %s", T (K_PART), p + 1, T (K_PICK_PAN));
		m_pG->DrawText (400, 48, COL_GREEN, (const char *) hdr, C2DGraphics::AlignCenter);

		char vb[16]; FormatPan ((u8) pan, vb, sizeof (vb));
		m_pG->DrawText (400, 108, pan == 64 ? COL_TXT : COL_GREEN, vb, C2DGraphics::AlignCenter);

		static const int s_Pans[5] = { 0, 32, 64, 96, 127 };
		static const char *const s_PanLbl[5] = { "L64", "L32", "C", "R32", "R63" };
		for (unsigned i = 0; i < 5; i++)
		{
			DrawPillButton (60 + (int) i * 140, 166, 120, 48, s_PanLbl[i], pan == s_Pans[i], COL_AMBER);
		}
		DrawBarGauge (60, 250, 680, 28, pan, 0, 127, TRUE, COL_GREEN);
		DrawPillButton (60,  302, 200, 50, "-1", FALSE, COL_GREEN);
		DrawPillButton (540, 302, 200, 50, "+1", FALSE, COL_GREEN);
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), TRUE, COL_GREEN);
		return;
	}

	if (State.Modal == ModalPickModSrc)
	{
		unsigned slot = State.nQuickModSlot % 9u;
		const TModSlotDef &ms = s_ModSlots[slot];
		u8 cur = State.Patch[ms.ucSrc];
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_AMBER);
		m_pG->DrawRect (20, 26, 760, 4, COL_AMBER);
		CString hdr; hdr.Format ("%s  -  %s", ms.pName, T (K_PICK_MOD_SRC));
		m_pG->DrawText (400, 44, COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);

		for (unsigned i = 0; i < 23; i++)
		{
			unsigned col = i & 3u;
			unsigned row = i >> 2u;
			int bx = 48 + (int) col * 180;
			int by = 80 + (int) row * 48;
			DrawPillButton (bx, by, 164, 38, GetModSrcName ((u8) i), cur == (u8) i, i == 0 ? COL_RED : COL_AMBER);
		}
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), FALSE, COL_RED);
		return;
	}

	if (State.Modal == ModalPickModDst)
	{
		unsigned slot = State.nQuickModSlot % 9u;
		const TModSlotDef &ms = s_ModSlots[slot];
		u8 cur = State.Patch[ms.ucDst];
		unsigned top = (State.nModDstTop / 24u) * 24u;
		if (top > 96u) top = 96u;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("%s  -  %s (D%03u-D%03u)", ms.pName, T (K_PICK_MOD_DST), top, (top + 23u > 119u ? 119u : top + 23u));
		m_pG->DrawText (400, 44, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		for (unsigned i = 0; i < 24; i++)
		{
			unsigned d = top + i;
			if (d > 119u) break;
			unsigned col = i & 3u;
			unsigned row = i >> 2u;
			int bx = 48 + (int) col * 180;
			int by = 80 + (int) row * 48;
			CString lbl; lbl.Format (d == 0 ? "OFF (D000)" : "D%03u", d);
			DrawPillButton (bx, by, 164, 38, (const char *) lbl, cur == (u8) d, d == 0 ? COL_RED : COL_CYAN);
		}
		DrawPillButton (48,  384, 140, 46, T (K_PG_UP_SHORT), FALSE, COL_CYAN);
		DrawPillButton (200, 384, 140, 46, T (K_PG_DN_SHORT), FALSE, COL_CYAN);
		DrawPillButton (352, 384, 140, 46, "OFF", cur == 0, COL_RED);
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), FALSE, COL_RED);
		return;
	}

	if (State.Modal == ModalSeqStep && State.pSeq)
	{
		unsigned idx = State.nSeqEditStep & 63u;
		TSQStep st = State.pSeq->GetStep (idx);
		unsigned gate = st.ucLength ? (unsigned) st.ucLength : 4u;
		unsigned prob = st.ucProb ? (unsigned) st.ucProb : 100u;
		unsigned ratch = (st.ucRatchet >= 1u && st.ucRatchet <= 4u) ? (unsigned) st.ucRatchet : 1u;

		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("STEP %02u  -  %s", idx + 1, T (K_SEQ_STEP_EDIT));
		m_pG->DrawText (400, 42, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		// Volume (Velocity) slider: 1..127
		CString vl; vl.Format ("%s: %u", T (K_MULTI_VOL), (unsigned) st.ucVelocity);
		m_pG->DrawText (60, 74, COL_GREEN, (const char *) vl);
		DrawBarGauge (60, 96, 680, 26, (int) st.ucVelocity, 1, 127, FALSE, COL_GREEN);
		DrawPillButton (60,  128, 110, 32, "-1", FALSE, COL_GREEN);
		DrawPillButton (630, 128, 110, 32, "+1", FALSE, COL_GREEN);

		// Note (Offset) slider: -24..+24 semitones relative to C4 (MIDI 60)
		int off = (int) st.cOffset;
		if (off < -24) off = -24;
		if (off > 24) off = 24;
		char nb[12], sb[12];
		FormatNoteName ((u8) (60 + off), nb);
		FormatSigned (off, sb, sizeof (sb));
		CString nl; nl.Format ("%s: %s st (%s)", T (K_SEQ_NOTE), sb, nb);
		m_pG->DrawText (60, 174, COL_CYAN, (const char *) nl);
		DrawBarGauge (60, 196, 680, 26, off + 24, 0, 48, TRUE, COL_CYAN);
		DrawPillButton (60,  228, 110, 32, "-1", FALSE, COL_CYAN);
		DrawPillButton (345, 228, 110, 32, "0 (C4)", off == 0, COL_AMBER);
		DrawPillButton (630, 228, 110, 32, "+1", FALSE, COL_CYAN);

		// Expression flags row: ACCENT | TIE (Legato) | SLIDE (Glissando)
		DrawPillButton (60,  276, 212, 36, T (K_SEQ_ACCENT), (st.ucFlags & SQ_STEP_ACCENT) != 0, COL_RED);
		DrawPillButton (294, 276, 212, 36, T (K_SEQ_TIE),    (st.ucFlags & SQ_STEP_TIE) != 0,    COL_CYAN);
		DrawPillButton (528, 276, 212, 36, T (K_SEQ_SLIDE),  (st.ucFlags & SQ_STEP_SLIDE) != 0,  COL_AMBER);

		// Expression numeric row: GATE | PROB | RATCHET | R-VEL | R-SPR
		const char *pRVelLbl[3] = { T (K_RVEL_FLAT), T (K_RVEL_DN), T (K_RVEL_UP) };
		const char *pRSprLbl[3] = { T (K_RSPR_EVEN), T (K_RSPR_ACC), T (K_RSPR_DEC) };
		CString gt; gt.Format ("%s %u", T (K_SEQ_GATE), gate);
		DrawPillButton (60,  324, 128, 36, (const char *) gt, gate > 8, COL_GREEN);
		CString pr; pr.Format ("%s %u%%", T (K_SEQ_PROB), prob);
		DrawPillButton (196, 324, 132, 36, (const char *) pr, prob < 100, COL_CYAN);
		CString rc; rc.Format ("%s x%u", T (K_SEQ_RATCH), ratch);
		DrawPillButton (336, 324, 132, 36, (const char *) rc, ratch > 1, COL_AMBER);
		CString rv; rv.Format ("R-V %s", pRVelLbl[st.ucRatchVel % 3u]);
		DrawPillButton (476, 324, 128, 36, (const char *) rv, st.ucRatchVel > 0, COL_RED);
		CString rs; rs.Format ("R-S %s", pRSprLbl[st.ucRatchSpread % 3u]);
		DrawPillButton (612, 324, 128, 36, (const char *) rs, st.ucRatchSpread > 0, COL_CYAN);

		// Bottom buttons: ON/OFF toggle + CLOSE
		DrawPillButton (48,  384, 180, 46, st.ucActive ? T (K_ON) : T (K_OFF), st.ucActive != 0, COL_GREEN);
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), TRUE, COL_AMBER);
		return;
	}

	if (State.Modal == ModalDrumStep && State.pDrums)
	{
		CDrumEngine &Dr = *State.pDrums;
		unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
		unsigned si  = (State.nDrumSelStep < Dr.GetLength ()) ? State.nDrumSelStep : 0u;
		boolean bOn  = Dr.GetStep (ins, si);
		unsigned acc = Dr.GetStepAccent (ins, si);
		unsigned prb = Dr.GetStepProb (ins, si);
		unsigned rch = Dr.GetStepRatchet (ins, si);
		unsigned rv  = Dr.GetStepRatchVel (ins, si);
		unsigned rs  = Dr.GetStepRatchSpread (ins, si);

		const char *pRVelLbl[3] = { T (K_RVEL_FLAT), T (K_RVEL_DN), T (K_RVEL_UP) };
		const char *pRSprLbl[3] = { T (K_RSPR_EVEN), T (K_RSPR_ACC), T (K_RSPR_DEC) };

		m_pG->DrawRect (40, 56, 720, 368, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (40, 56, 720, 368, COL_AMBER);
		m_pG->DrawRect (40, 56, 720, 4, COL_AMBER);
		CString hdr; hdr.Format ("%s  STEP %02u  -  %s", CDrumEngine::GetInstName (ins), si + 1u, T (K_SEQ_STEP_EDIT));
		m_pG->DrawText (400, 76, COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);

		// Row 1: ON/OFF | ACCENT | PROB
		DrawPillButton (76,  132, 200, 54, bOn ? T (K_ON) : T (K_OFF), bOn, COL_GREEN);
		CString ac; ac.Format ("%s: %s", T (K_SEQ_ACCENT), acc == 2 ? "HI" : (acc == 1 ? "MID" : "LO"));
		DrawPillButton (300, 132, 200, 54, (const char *) ac, acc == 2, COL_RED);
		CString pr; pr.Format ("%s: %u%%", T (K_SEQ_PROB), prb);
		DrawPillButton (524, 132, 200, 54, (const char *) pr, prb < 100, COL_CYAN);

		// Row 2: RATCH | R-V | R-S
		CString rc; rc.Format ("%s x%u", T (K_SEQ_RATCH), rch);
		DrawPillButton (76,  218, 200, 54, (const char *) rc, rch > 1, COL_AMBER);
		CString rvs; rvs.Format ("R-V %s", pRVelLbl[rv % 3u]);
		DrawPillButton (300, 218, 200, 54, (const char *) rvs, rv > 0, COL_RED);
		CString rss; rss.Format ("R-S %s", pRSprLbl[rs % 3u]);
		DrawPillButton (524, 218, 200, 54, (const char *) rss, rs > 0, COL_CYAN);

		// Bottom row: HIT preview + CLOSE
		DrawPillButton (76,  330, 180, 48, T (K_DR_HIT), FALSE, COL_GREEN);
		DrawPillButton (544, 330, 180, 48, T (K_CLOSE), TRUE, COL_AMBER);
		return;
	}

	if (State.Modal == ModalSongRow && State.pSong)
	{
		const TSong &sg = State.pSong->GetSong ();
		unsigned ri = (State.nSongSelRow < sg.ucRowCount) ? State.nSongSelRow : 0u;
		const TSongRow &rw = sg.Rows[ri];

		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_AMBER);
		m_pG->DrawRect (20, 26, 760, 4, COL_AMBER);
		CString hdr; hdr.Format ("%s %02u  -  %s%s", T (K_SONG_ROW), ri + 1u, State.bSongModalFill ? "FILL  -  " : "", sg.Name);
		m_pG->DrawText (400, 40, State.bSongModalFill ? COL_RED : COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);

		// 4 Melodic Pattern rows + 1 Drum Pattern row (first tap selects, second cycles within active bank)
		unsigned selP = State.nSongModalPart % 5u;
		unsigned mBank = State.nSongModalBank % 3u;
		boolean bFM = State.bSongModalFill;
		for (unsigned p = 0; p < 5; p++)
		{
			boolean bD = (p == 4);
			boolean bSelP = (p == selP);
			s8 pat = bFM ? (bD ? rw.cFillDrum : rw.cFillMel[p]) : (bD ? rw.cDrumPat : rw.cMelPat[p]);
			boolean bM = (rw.ucMuteMask & (1u << p)) != 0;
			int ry = 74 + (int) p * 44;

			if (bSelP) m_pG->DrawRectOutline (40, ry - 3, 700, 40, COL_AMBER);
			CString tag; tag.Format (bD ? "DRM" : "P%u", p + 1u);
			m_pG->DrawText (48, ry + 10, bSelP ? COL_AMBER : (bD ? COL_AMBER : COL_CYAN), (const char *) tag);

			CString patTxt;
			if (pat < 0)
			{
				patTxt = bFM ? "AUTO FILL" : "--- (OFF)";
			}
			else
			{
				const char *pNm = bD
					? ((State.pDrumLib && (unsigned) pat < DR_LIB_TOTAL_COUNT && State.pDrumLib[pat].ucUsed) ? State.pDrumLib[pat].Name : T (K_SEQ_LIB_EMPTY))
					: ((State.pSeqLib && (unsigned) pat < SEQ_LIB_TOTAL_COUNT && State.pSeqLib[pat].ucUsed) ? State.pSeqLib[pat].Name : T (K_SEQ_LIB_EMPTY));
				patTxt.Format ("%s%02d  %s", pat < 16 ? "P" : "U", pat < 16 ? (pat + 1) : (pat - 15), pNm);
			}
			DrawPillButton (108, ry, 42, 34, "-", FALSE, bD ? COL_AMBER : COL_CYAN);
			DrawPillButton (158, ry, 360, 34, (const char *) patTxt, bSelP || pat >= 0, bSelP ? COL_AMBER : (bD ? COL_AMBER : COL_CYAN));
			DrawPillButton (526, ry, 42, 34, "+", FALSE, bD ? COL_AMBER : COL_CYAN);
			if (!bFM) DrawPillButton (582, ry, 148, 34, bM ? "MUTE" : "ON", !bM, bM ? COL_RED : COL_GREEN);
		}

		// Bottom row parameters: BLK | REPS | TR | BPM
		static const char *const s_Blk[5] = { "ALL", "1-16", "17-32", "33-48", "49-64" };
		CString bl; bl.Format ("%s: %s", T (K_SONG_BLK), s_Blk[rw.ucBlock % 5u]);
		DrawPillButton (48,  308, 162, 42, (const char *) bl, rw.ucBlock > 0, COL_CYAN);

		CString rp; if (rw.ucReps == 0) rp.Format ("%s: INF", T (K_SONG_REPS)); else rp.Format ("%s: x%u", T (K_SONG_REPS), (unsigned) rw.ucReps);
		DrawPillButton (220, 308, 162, 42, (const char *) rp, rw.ucReps == 0, COL_GREEN);

		char tb[12]; FormatSigned ((int) rw.cTranspose, tb, sizeof (tb));
		CString tr; tr.Format ("%s: %s", T (K_SONG_TR), tb);
		DrawPillButton (392, 308, 162, 42, (const char *) tr, rw.cTranspose != 0, COL_AMBER);

		CString bm; if (rw.ucBPM == 0) bm = "BPM: KEEP"; else bm.Format ("BPM: %u", (unsigned) rw.ucBPM);
		DrawPillButton (564, 308, 166, 42, (const char *) bm, rw.ucBPM > 0, COL_CYAN);

		// Quick bank jump buttons: PRESET | U1 | U2 + Close
		DrawPillButton (48,  384, 120, 46, T (K_SEQ_LIB_PRESET), mBank == 0, COL_AMBER);
		DrawPillButton (176, 384, 120, 46, T (K_STRIP_USR1),     mBank == 1, COL_CYAN);
		DrawPillButton (304, 384, 120, 46, T (K_STRIP_USR2),     mBank == 2, COL_CYAN);
		DrawPillButton (434, 384, 108, 46, T (K_LIVE_FILL), bFM, COL_RED);
		DrawPillButton (550, 384, 180, 46, T (K_CLOSE), TRUE, COL_AMBER);
		return;
	}

	if (State.Modal == ModalSongPatPicker && State.pSong)
	{
		const TSong &sg = State.pSong->GetSong ();
		unsigned ri = (State.nSongSelRow < sg.ucRowCount) ? State.nSongSelRow : 0u;
		const TSongRow &rw = sg.Rows[ri];
		unsigned selP = State.nSongModalPart % 5u;
		boolean bD = (selP == 4);
		s8 curPat = State.bSongModalFill ? (bD ? rw.cFillDrum : rw.cFillMel[selP]) : (bD ? rw.cDrumPat : rw.cMelPat[selP]);
		unsigned mBank = State.nSongModalBank % 3u;
		int base = (int) mBank * 16;
		T2DColor accent = bD ? COL_AMBER : COL_CYAN;

		m_pG->DrawRect (30, 26, 740, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (30, 26, 740, 424, accent);
		m_pG->DrawRect (30, 26, 740, 4, accent);

		CString hdr;
		if (bD) hdr.Format ("%s %02u  -  DRM  (DRUM%s)", T (K_SONG_ROW), ri + 1u, State.bSongModalFill ? " FILL" : "");
		else    hdr.Format ("%s %02u  -  P%u  (MELODIC%s)", T (K_SONG_ROW), ri + 1u, selP + 1u, State.bSongModalFill ? " FILL" : "");
		m_pG->DrawText (400, 40, accent, (const char *) hdr, C2DGraphics::AlignCenter);

		// Bank selector pills + OFF button
		DrawPillButton (48,  72, 150, 36, T (K_SEQ_LIB_PRESET), mBank == 0, COL_AMBER);
		DrawPillButton (208, 72, 150, 36, T (K_STRIP_USR1),     mBank == 1, COL_CYAN);
		DrawPillButton (368, 72, 150, 36, T (K_STRIP_USR2),     mBank == 2, COL_CYAN);
		DrawPillButton (550, 72, 202, 36, State.bSongModalFill ? "AUTO FILL" : "--- (OFF)", curPat < 0, COL_RED);

		// 2x8 list of all 16 pattern slots in active bank (PRESET P01-P16 / U1 U01-U16 / U2 U17-U32)
		for (int i = 0; i < 16; i++)
		{
			int idx = base + i;
			int col = i / 8;
			int row = i % 8;
			int bx = (col == 0) ? 48 : 408;
			int by = 118 + row * 32;
			boolean bCur = (curPat == idx);
			const char *pNm = bD
				? ((State.pDrumLib && (unsigned) idx < DR_LIB_TOTAL_COUNT && State.pDrumLib[idx].ucUsed) ? State.pDrumLib[idx].Name : T (K_SEQ_LIB_EMPTY))
				: ((State.pSeqLib && (unsigned) idx < SEQ_LIB_TOTAL_COUNT && State.pSeqLib[idx].ucUsed) ? State.pSeqLib[idx].Name : T (K_SEQ_LIB_EMPTY));
			CString lbl;
			lbl.Format ("%s%02d  %s", idx < 16 ? "P" : "U", idx < 16 ? (idx + 1) : (idx - 15), pNm);
			DrawPillButton (bx, by, 344, 28, (const char *) lbl, bCur, bCur ? COL_AMBER : accent);
		}

		// Close (back to ModalSongRow)
		DrawPillButton (550, 384, 202, 46, T (K_CLOSE), TRUE, COL_AMBER);
		return;
	}

	if (State.Modal == ModalSeqTiming && State.pSeq)
	{
		boolean bDrum = (State.nSeqTimingTarget == 1 && State.pDrums != 0);
		unsigned curBPM = bDrum ? State.pDrums->GetBPM () : State.pSeq->GetBPM ();
		unsigned curDiv = bDrum ? State.pDrums->GetDivision () : State.pSeq->GetDivision ();
		unsigned curLen = bDrum ? State.pDrums->GetLength () : State.pSeq->GetLength ();

		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("%s  -  BPM / %s / %s",
					 bDrum ? "DRUM SEQ" : "SEQ",
					 T (K_SEQ_DIV),
					 T (K_SEQ_LEN));
		m_pG->DrawText (400, 42, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		// BPM slider: 40..240
		CString bs; bs.Format ("BPM: %u", curBPM);
		m_pG->DrawText (60, 74, COL_GREEN, (const char *) bs);
		DrawBarGauge (60, 98, 680, 28, (int) curBPM, 40, 240, FALSE, COL_GREEN);
		DrawPillButton (60,  134, 72, 32, "-5", FALSE, COL_GREEN);
		DrawPillButton (140, 134, 72, 32, "-1", FALSE, COL_GREEN);
		static const unsigned s_BpmPre[5] = { 90, 118, 126, 138, 165 };
		for (unsigned i = 0; i < 5; i++)
		{
			CString pv; pv.Format ("%u", s_BpmPre[i]);
			DrawPillButton (224 + (int) i * 70, 134, 62, 32, (const char *) pv, curBPM == s_BpmPre[i], COL_AMBER);
		}
		DrawPillButton (588, 134, 72, 32, "+1", FALSE, COL_GREEN);
		DrawPillButton (668, 134, 72, 32, "+5", FALSE, COL_GREEN);

		// DIV quick buttons (0.25x, 0.5x, 1x, 2x, 4x)
		m_pG->DrawText (60, 182, COL_CYAN, T (K_SEQ_DIV));
		for (unsigned d = 0; d < 5; d++)
		{
			DrawPillButton (60 + (int) d * 138, 204, 128, 40, s_DivNames[d], (curDiv % 5u) == d, COL_CYAN);
		}

		// LENGTH quick buttons (4, 8, 12, 16, 24, 32, 48, 64) + fine -1/+1
		CString ls; ls.Format ("%s: %u", T (K_SEQ_LEN), curLen);
		m_pG->DrawText (60, 260, COL_AMBER, (const char *) ls);
		static const unsigned s_LenPre[8] = { 4, 8, 12, 16, 24, 32, 48, 64 };
		for (unsigned i = 0; i < 8; i++)
		{
			CString lv; lv.Format ("%u", s_LenPre[i]);
			DrawPillButton (60 + (int) i * 86, 282, 78, 38, (const char *) lv, curLen == s_LenPre[i], COL_AMBER);
		}
		DrawPillButton (60,  330, 120, 34, "-1", FALSE, COL_AMBER);
		DrawPillButton (190, 330, 120, 34, "+1", FALSE, COL_AMBER);

		// Close button
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), TRUE, COL_AMBER);
		return;
	}

	if (State.Modal == ModalPickModAmt)
	{
		unsigned slot = State.nQuickModSlot % 9u;
		const TModSlotDef &ms = s_ModSlots[slot];
		int raw = (int) State.Patch[ms.ucAmt];
		int sVal = raw - 64;
		m_pG->DrawRect (20, 26, 760, 424, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (20, 26, 760, 424, COL_CYAN);
		m_pG->DrawRect (20, 26, 760, 4, COL_CYAN);
		CString hdr; hdr.Format ("%s  -  %s", ms.pName, T (K_PICK_MOD_AMT));
		m_pG->DrawText (400, 48, COL_CYAN, (const char *) hdr, C2DGraphics::AlignCenter);

		char vb[16]; FormatSigned (sVal, vb, sizeof (vb));
		m_pG->DrawText (400, 108, sVal > 0 ? COL_CYAN : (sVal < 0 ? COL_RED : COL_TXT), vb, C2DGraphics::AlignCenter);

		static const int s_Amts[5] = { 0, 32, 64, 96, 127 };
		static const char *const s_AmtLbl[5] = { "-64", "-32", "0", "+32", "+63" };
		for (unsigned i = 0; i < 5; i++)
		{
			DrawPillButton (60 + (int) i * 140, 166, 120, 48, s_AmtLbl[i], raw == s_Amts[i], COL_AMBER);
		}
		DrawBarGauge (60, 250, 680, 28, raw, 0, 127, TRUE, COL_CYAN);
		DrawPillButton (60,  302, 200, 50, "-1", FALSE, COL_CYAN);
		DrawPillButton (540, 302, 200, 50, "+1", FALSE, COL_CYAN);
		DrawPillButton (572, 384, 180, 46, T (K_CLOSE), TRUE, COL_GREEN);
		return;
	}

	if (State.Modal == ModalBootSync)
	{
		m_pG->DrawRect (100, 118, 600, 212, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (100, 118, 600, 212, COL_AMBER);
		m_pG->DrawRect (100, 118, 600, 4, COL_AMBER);

		CString hdr;
		hdr.Format ("%s   (SHIFT: %u / 7)", T (K_SYNC_MODAL_TITLE), State.nTDMShift & 7u);
		m_pG->DrawText (400, 146, COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);
		m_pG->DrawText (400, 184, COL_TXT, T (K_SYNC_MODAL_L1), C2DGraphics::AlignCenter);
		m_pG->DrawText (400, 206, COL_TXT_DIM, T (K_SYNC_MODAL_L2), C2DGraphics::AlignCenter);

		DrawPillButton (128, 244, 340, 56, T (K_SYNC_MODAL_BTN), TRUE, COL_CYAN);
		DrawPillButton (488, 244, 184, 56, T (K_OK), TRUE, COL_GREEN);
		return;
	}

	if (State.Modal == ModalMidiLearn)
	{
		DrawMidiLearnModal (State);
		return;
	}

	if (State.Modal == ModalCopyScope)
	{
		m_pG->DrawRect (130, 124, 540, 192, COLOR2D (14, 18, 24));
		m_pG->DrawRectOutline (130, 124, 540, 192, COL_CYAN);
		m_pG->DrawRect (130, 124, 540, 4, COL_CYAN);

		m_pG->DrawText (400, 152, COL_CYAN, State.ModalTitle, C2DGraphics::AlignCenter);
		m_pG->DrawText (400, 192, COL_TXT, State.ModalBody, C2DGraphics::AlignCenter);

		DrawPillButton (152, 242, 176, 48, State.ModalBtn1[0] ? State.ModalBtn1 : T (K_SCOPE_SINGLE), TRUE, COL_CYAN);
		DrawPillButton (340, 242, 176, 48, State.ModalBtn2[0] ? State.ModalBtn2 : T (K_ALL), TRUE, COL_AMBER);
		DrawPillButton (528, 242, 120, 48, T (K_MODAL_CANCEL), FALSE, COL_RED);
		return;
	}

	T2DColor accent = (State.Modal == ModalReboot || State.Modal == ModalOverwritePatch ||
			   State.Modal == ModalClearLearnAll || State.Modal == ModalDeleteLearnSet)
		? COL_RED : COL_AMBER;

	// Outer modal box
	m_pG->DrawRect (170, 128, 460, 184, COLOR2D (14, 18, 24));
	m_pG->DrawRectOutline (170, 128, 460, 184, accent);
	m_pG->DrawRect (170, 128, 460, 4, accent);

	m_pG->DrawText (400, 154, accent, State.ModalTitle, C2DGraphics::AlignCenter);
	m_pG->DrawText (400, 194, COL_TXT, State.ModalBody, C2DGraphics::AlignCenter);

	DrawPillButton (198, 246, 186, 46, T (K_MODAL_CANCEL), FALSE, COL_CYAN);
	DrawPillButton (416, 246, 186, 46,
			State.Modal == ModalReboot ? T (K_GLO_REBOOT) : T (K_MODAL_CONFIRM),
			TRUE, accent);
}

// ============================================================================
// 88-Key Piano Keyboard Helpers (MIDI 21 = A0 .. MIDI 108 = C8, 52 white keys)
// ============================================================================
static boolean IsBlackMIDIKey (unsigned nNote)
{
	unsigned pc = nNote % 12u;
	return (pc == 1u || pc == 3u || pc == 6u || pc == 8u || pc == 10u);
}

// Map screen X/Y inside the 88-key piano keyboard (x=10..790, y=156..300) to MIDI 21..108
static u8 PianoHitTest (unsigned nX, unsigned nY)
{
	const int x0 = 10, y0 = 156, ww = 15, bh = 88, bw = 10;
	if ((int) nX < x0) return 21;
	if ((int) nX >= x0 + 52 * ww) return 108;

	// Check black keys first if inside upper region
	if ((int) nY < y0 + bh)
	{
		int wx = x0;
		for (unsigned n = 21; n <= 108; n++)
		{
			if (IsBlackMIDIKey (n))
			{
				int bx = wx - bw / 2;
				if ((int) nX >= bx && (int) nX < bx + bw) return (u8) n;
			}
			else
			{
				wx += ww;
			}
		}
	}

	// Otherwise white key
	int wIdx = ((int) nX - x0) / ww;
	if (wIdx < 0) wIdx = 0;
	if (wIdx > 51) wIdx = 51;
	int count = 0;
	for (unsigned n = 21; n <= 108; n++)
	{
		if (!IsBlackMIDIKey (n))
		{
			if (count == wIdx) return (u8) n;
			count++;
		}
	}
	return 60;
}

void CEssenceUI::DrawKeyRangeModal (const TUIState &State)
{
	// Full-width dark backdrop panel
	m_pG->DrawRect (0, 64, 800, 326, COLOR2D (10, 14, 20));
	m_pG->DrawRectOutline (0, 64, 800, 326, COL_AMBER);
	m_pG->DrawRect (0, 64, 800, 4, COL_AMBER);

	char loBuf[8], hiBuf[8];
	FormatNoteName (State.ucKeyRangeLo, loBuf);
	FormatNoteName (State.ucKeyRangeHi, hiBuf);
	CString hdr;
	hdr.Format ("%s %u KEY  |  %s  |  %s  -->  %s  (%u..%u)",
		    T (K_PART), State.nKeyRangePart + 1, T (K_KEY_SWIPE_HDR),
		    loBuf, hiBuf, (unsigned) State.ucKeyRangeLo, (unsigned) State.ucKeyRangeHi);
	m_pG->DrawText (400, 86, COL_AMBER, (const char *) hdr, C2DGraphics::AlignCenter);

	// Small octave markers above the keyboard
	const int x0 = 10, y0 = 156, ww = 15, wh = 144, bh = 88, bw = 10;
	int wx = x0;
	for (unsigned n = 21; n <= 108; n++)
	{
		if (!IsBlackMIDIKey (n))
		{
			if (n % 12u == 0u) // C notes
			{
				CString cl; cl.Format ("C%d", (int) (n / 12) - 1);
				m_pG->DrawText (wx + 7, y0 - 20, COL_TXT_DIM, (const char *) cl, C2DGraphics::AlignCenter);
			}
			wx += ww;
		}
	}

	// Pass 1: 52 white keys
	wx = x0;
	for (unsigned n = 21; n <= 108; n++)
	{
		if (!IsBlackMIDIKey (n))
		{
			boolean bIn = (n >= State.ucKeyRangeLo && n <= State.ucKeyRangeHi);
			boolean bEdge = (n == State.ucKeyRangeLo || n == State.ucKeyRangeHi);
			T2DColor fill = bEdge ? COL_AMBER : (bIn ? COLOR2D (0, 190, 232) : COLOR2D (215, 222, 232));
			m_pG->DrawRect (wx, y0, ww - 1, wh, fill);
			m_pG->DrawRectOutline (wx, y0, ww, wh, COLOR2D (30, 38, 48));
			wx += ww;
		}
	}

	// Pass 2: 36 black keys
	wx = x0;
	for (unsigned n = 21; n <= 108; n++)
	{
		if (IsBlackMIDIKey (n))
		{
			boolean bIn = (n >= State.ucKeyRangeLo && n <= State.ucKeyRangeHi);
			boolean bEdge = (n == State.ucKeyRangeLo || n == State.ucKeyRangeHi);
			T2DColor fill = bEdge ? COL_AMBER : (bIn ? COLOR2D (0, 118, 152) : COLOR2D (18, 22, 28));
			int bx = wx - bw / 2;
			m_pG->DrawRect (bx, y0, bw, bh, fill);
			m_pG->DrawRectOutline (bx, y0, bw, bh, COLOR2D (8, 10, 14));
		}
		else
		{
			wx += ww;
		}
	}

	// Bottom quick-preset & confirmation buttons
	DrawPillButton (16,  322, 118, 44, T (K_KEY_FULL88), FALSE, COL_CYAN);
	DrawPillButton (144, 322, 118, 44, T (K_KEY_LOW_HALF), FALSE, COL_CYAN);
	DrawPillButton (272, 322, 118, 44, T (K_KEY_UP_HALF), FALSE, COL_CYAN);
	DrawPillButton (526, 322, 124, 44, T (K_MODAL_CANCEL), FALSE, COL_RED);
	DrawPillButton (660, 322, 124, 44, T (K_APPLY), TRUE, COL_GREEN);
}

// ============================================================================
// Virtual QWERTY Touch Keyboard Modal (for Patch & Performance renaming)
// ============================================================================
static unsigned StrLenU (const char *s)
{
	unsigned n = 0;
	if (!s) return 0;
	while (s[n]) n++;
	return n;
}

static const char *const s_KbdRow0 = "1234567890";
static const char *const s_KbdRow1 = "QWERTYUIOP";
static const char *const s_KbdRow2 = "ASDFGHJKL-";
static const char *const s_KbdRow3 = "ZXCVBNM_.+";

void CEssenceUI::DrawMidiLearnModal (const TUIState &State)
{
	const T2DColor colMag = COLOR2D (240, 80, 160);
	const TMidiLearnEntry &e = State.LearnEdit;
	boolean bLearned = (e.ucCC <= 127u);

	m_pG->DrawRect (64, 46, 672, 318, COLOR2D (12, 16, 22));
	m_pG->DrawRectOutline (64, 46, 672, 318, colMag);
	m_pG->DrawRect (64, 46, 672, 4, colMag);

	CString title;
	title.Format ("MIDI LEARN: %s", e.szName);
	m_pG->DrawText (400, 62, colMag, (const char *) title, C2DGraphics::AlignCenter);

	// Row 1: Learned CC status | RE-LEARN | CH | PART | FULL
	m_pG->DrawRect (86, 94, 196, 34, bLearned ? COLOR2D (16, 44, 28) : COLOR2D (48, 34, 12));
	m_pG->DrawRectOutline (86, 94, 196, 34, bLearned ? COL_GREEN : COL_AMBER);
	CString srcS;
	if (bLearned)
	{
		if (e.ucMidiCh == 0) srcS.Format ("CC #%u (%s)", (unsigned) e.ucCC, T (K_ML_CH_ANY));
		else                 srcS.Format ("CC #%u (CH %u)", (unsigned) e.ucCC, (unsigned) e.ucMidiCh);
	}
	else
	{
		srcS = T (K_ML_WAITING);
	}
	m_pG->DrawText (184, 103, bLearned ? COL_GREEN : COL_AMBER, (const char *) srcS, C2DGraphics::AlignCenter);

	DrawPillButton (288, 94, 104, 34, T (K_ML_RELEARN), State.bLearnArmed, State.bLearnArmed ? COL_AMBER : COL_CYAN);

	CString chS;
	if (e.ucMidiCh == 0) chS.Format ("CH: %s", T (K_ML_CH_ANY));
	else                 chS.Format ("CH: %u", (unsigned) e.ucMidiCh);
	DrawPillButton (398, 94, 106, 34, (const char *) chS, e.ucMidiCh > 0, COL_CYAN);

	boolean bHasPart = (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
			    e.ucTarget == MLT_PART_PAN || e.ucTarget == MLT_PART_MUTE ||
			    e.ucTarget == MLT_PART_SOLO || e.ucTarget == MLT_LIVE_CUT);
	CString ptS;
	if (!bHasPart)          ptS = "PART: ---";
	else if (e.ucPart == 0) ptS.Format ("PART: %s", T (K_ML_ACTIVE_PART));
	else                    ptS.Format ("PART: P%u", (unsigned) e.ucPart);
	DrawPillButton (510, 94, 122, 34, (const char *) ptS, bHasPart, COL_AMBER);

	DrawPillButton (638, 94, 76, 34, T (K_ML_FULL), FALSE, COL_CYAN);

	// Row 2: Live incoming CC slider + valid range highlight
	int liveMapped = (State.nLearnLiveCCVal >= 0) ? MidiLearnMapCC (e, (u8) State.nLearnLiveCCVal) : State.nLearnLiveMapped;
	CString liveS;
	if (State.nLearnLiveCCVal >= 0)
		liveS.Format ("CC IN: %d  ->  OUT: %d", State.nLearnLiveCCVal, liveMapped);
	else
		liveS = "CC IN: ---";
	m_pG->DrawText (86, 144, State.nLearnLiveCCVal >= 0 ? COL_GREEN : COL_TXT_DIM, (const char *) liveS);
	CString sysS;
	sysS.Format ("%s: [%d .. %d]", T (K_ML_SYS_RANGE), (int) e.sSysMin, (int) e.sSysMax);
	m_pG->DrawText (714, 144, COL_TXT_DIM, (const char *) sysS, C2DGraphics::AlignRight);

	int bx = 86, by = 168, bw = 628, bh = 28;
	m_pG->DrawRect (bx, by, bw, bh, COL_BG);
	m_pG->DrawRectOutline (bx, by, bw, bh, COL_BORDER);
	int sysSpan = (int) e.sSysMax - (int) e.sSysMin;
	if (sysSpan <= 0) sysSpan = 1;
	int ux0 = bx + (((int) e.sUserMin - (int) e.sSysMin) * bw) / sysSpan;
	int ux1 = bx + (((int) e.sUserMax - (int) e.sSysMin) * bw) / sysSpan;
	if (ux1 < ux0 + 2) ux1 = ux0 + 2;
	m_pG->DrawRect (ux0, by + 2, ux1 - ux0, bh - 4, COLOR2D (14, 58, 82));
	m_pG->DrawRectOutline (ux0, by + 1, ux1 - ux0, bh - 2, COL_CYAN);
	if (State.nLearnLiveCCVal >= 0)
	{
		int mx = bx + ((liveMapped - (int) e.sSysMin) * bw) / sysSpan;
		if (mx < bx + 2) mx = bx + 2;
		if (mx > bx + bw - 6) mx = bx + bw - 6;
		m_pG->DrawRect (ux0 + 1, by + 5, (mx > ux0 + 1 ? mx - ux0 : 2), bh - 10, COL_GREEN);
		m_pG->DrawRect (mx - 2, by, 5, bh, COL_TXT);
	}

	// Row 3: MIN & MAX draggable range sliders
	m_pG->DrawText (86, 222, COL_CYAN, "MIN");
	DrawPillButton (146, 214, 38, 32, "-", FALSE, COL_CYAN);
	DrawBarGauge (192, 218, 404, 24, (int) e.sUserMin, (int) e.sSysMin, (int) e.sSysMax, FALSE, COL_CYAN);
	DrawPillButton (604, 214, 38, 32, "+", FALSE, COL_CYAN);
	CString minS; minS.Format ("%d", (int) e.sUserMin);
	m_pG->DrawText (714, 222, COL_CYAN, (const char *) minS, C2DGraphics::AlignRight);

	m_pG->DrawText (86, 264, COL_AMBER, "MAX");
	DrawPillButton (146, 256, 38, 32, "-", FALSE, COL_AMBER);
	DrawBarGauge (192, 260, 404, 24, (int) e.sUserMax, (int) e.sSysMin, (int) e.sSysMax, FALSE, COL_AMBER);
	DrawPillButton (604, 256, 38, 32, "+", FALSE, COL_AMBER);
	CString maxS; maxS.Format ("%d", (int) e.sUserMax);
	m_pG->DrawText (714, 264, COL_AMBER, (const char *) maxS, C2DGraphics::AlignRight);

	// Row 4: CANCEL | ON/OFF | UNMAP | SAVE
	boolean bModOff = (e.ucDisabled != 0);
	DrawPillButton (86,  308, 140, 40, T (K_MODAL_CANCEL), FALSE, COL_CYAN);
	DrawPillButton (238, 308, 140, 40, bModOff ? T (K_OFF) : T (K_ON), !bModOff, bModOff ? COL_RED : COL_GREEN);
	DrawPillButton (390, 308, 140, 40, T (K_ML_UNMAP), State.nLearnEditIdx >= 0, COL_RED);
	DrawPillButton (542, 308, 172, 40, T (K_BRWS_SAVE), bLearned, COL_GREEN);
}

static int IsLearnTargetMapped (const TUIState &State, u8 ucTarget, u8 ucParam, u8 ucPart)
{
	if (!State.pLearnActive || State.pLearnActive->ucCount == 0) return 0;
	int idx = MidiLearnFindTarget (*State.pLearnActive, ucTarget, ucParam, ucPart);
	if (idx < 0)
	{
		boolean bPartScoped = (ucTarget == MLT_SYNTH_PARAM || ucTarget == MLT_PART_VOL ||
				       ucTarget == MLT_PART_PAN    || ucTarget == MLT_PART_MUTE ||
				       ucTarget == MLT_PART_SOLO   || ucTarget == MLT_LIVE_CUT);
		if (bPartScoped)
		{
			u8 activePt = (u8) ((State.nActivePart & 3u) + 1u);
			if (ucPart == 0u)
				idx = MidiLearnFindTarget (*State.pLearnActive, ucTarget, ucParam, activePt);
			else if (ucPart == activePt)
				idx = MidiLearnFindTarget (*State.pLearnActive, ucTarget, ucParam, 0u);
		}
	}
	if (idx < 0) return 0;
	return State.pLearnActive->Entries[idx].ucDisabled ? 2 : 1;
}

static void DrawLearnMappedRect (C2DGraphics *pG, int x, int y, int w, int h, const TUIState &State, int nMapState)
{
	if (!pG || nMapState == 0 || w < 4 || h < 4) return;
	const T2DColor colLearn = (nMapState == 1) ? COLOR2D (240, 48, 120)  : COLOR2D (120, 40, 84);
	const T2DColor colFlash = (nMapState == 1) ? COLOR2D (255, 196, 224) : COLOR2D (175, 95, 140);
	if (State.bLearnFlashActive)
	{
		if (State.bLearnFlashOn)
		{
			pG->DrawRectOutline (x, y, w, h, colFlash);
			pG->DrawRectOutline (x + 1, y + 1, w - 2, h - 2, colFlash);
			if (w >= 8 && h >= 8)
				pG->DrawRectOutline (x + 2, y + 2, w - 4, h - 4, colFlash);
		}
		return;
	}
	pG->DrawRectOutline (x, y, w, h, colLearn);
	pG->DrawRectOutline (x + 1, y + 1, w - 2, h - 2, colLearn);
}

static void DrawSubParamLearnOverlay (C2DGraphics *pG, const TUIState &State,
				      const TSubParam *pItems, unsigned nCount)
{
	unsigned rows = (nCount + 1u) >> 1u;
	unsigned rowH = (rows > 7u) ? 35u : ((rows > 5u) ? 40u : 48u);
	unsigned y0 = 84;
	unsigned nLeft = (nCount + 1u) >> 1u;
	for (unsigned i = 0; i < nCount; i++)
	{
		unsigned col = (i < nLeft) ? 0u : 1u;
		unsigned row = (i < nLeft) ? i : (i - nLeft);
		int x = (col == 0) ? 14 : 406;
		int y = (int) (y0 + row * rowH);
		int ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, pItems[i].ucByte, 0u);
		if (ms) DrawLearnMappedRect (pG, x, y, 380, (int) rowH - 5, State, ms);
	}
}

void CEssenceUI::DrawLearnMappedOverlay (const TUIState &State)
{
	if (!State.bMidiLearnMode || State.Modal != ModalNone ||
	    !State.pLearnActive || State.pLearnActive->ucCount == 0)
		return;

	// 1) Encoder Strip [1]..[6] (y = 377, h = 51)
	for (unsigned i = 0; i < 6; i++)
	{
		int ex = 4 + (int) i * 132;
		int ms = 0;
		if (State.Page == PageLive && State.pSong)
		{
			if (i < 4)      ms = IsLearnTargetMapped (State, MLT_LIVE_CUT, 0u, (u8) (i + 1u));
			else if (i == 4) ms = IsLearnTargetMapped (State, MLT_LIVE_DJFLT, 0u, 0u);
			else
			{
				unsigned m = State.ucLiveEnc6Mode % 3u;
				if (m == 0)      ms = IsLearnTargetMapped (State, MLT_LIVE_SPACE, 0u, 0u);
				else if (m == 1) ms = IsLearnTargetMapped (State, MLT_LIVE_DECAY, 0u, 0u);
				else             ms = IsLearnTargetMapped (State, MLT_LIVE_BPM,   0u, 0u);
			}
		}
		else if (State.Page == PagePerf)
		{
			if (i == 0)      ms = IsLearnTargetMapped (State, MLT_PART_MUTE, 0u, 0u);
			else if (i == 1) ms = IsLearnTargetMapped (State, MLT_PART_VOL,  0u, 0u);
			else if (i == 2) ms = IsLearnTargetMapped (State, MLT_PART_PAN,  0u, 0u);
		}
		else if (State.Page == PageMod && i >= 1 && i <= 3)
		{
			const TModSlotDef &md = s_ModSlots[State.nModSlot % 9];
			u8 byte = (i == 1) ? md.ucSrc : (i == 2 ? md.ucDst : md.ucAmt);
			ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, byte, 0u);
		}
		else if (State.Page == PageGlo)
		{
			if (i == 0)      ms = IsLearnTargetMapped (State, MLT_LIVE_BPM,    0u, 0u);
			else if (i == 1) ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, 97u, 0u);
			else if (i == 2) ms = IsLearnTargetMapped (State, MLT_OUT_GAIN,    0u, 0u);
		}
		else
		{
			const TKnobDef *pCtx = GetCtxKnobs (State);
			const TKnobDef *pK = pCtx ? pCtx : GetPageKnobs (State.Page);
			if (pK != 0 && pK[i].pLabel[0] != '\0')
				ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, pK[i].ucByte, 0u);
		}
		if (ms) DrawLearnMappedRect (m_pG, ex, 377, 128, 51, State, ms);
	}

	// 2) Active page learnable controls
	if (State.Page == PagePerf)
	{
		for (unsigned p = 0; p < 4; p++)
		{
			int x = 10 + (int) p * 197, y = 48;
			u8 pt = (u8) (p + 1u);
			int mVol  = IsLearnTargetMapped (State, MLT_PART_VOL,  0u, pt);
			int mPan  = IsLearnTargetMapped (State, MLT_PART_PAN,  0u, pt);
			int mMute = IsLearnTargetMapped (State, MLT_PART_MUTE, 0u, pt);
			int mSolo = IsLearnTargetMapped (State, MLT_PART_SOLO, 0u, pt);
			if (mVol)  DrawLearnMappedRect (m_pG, x + 56, y + 136, 120, 102, State, mVol);
			if (mPan)  DrawLearnMappedRect (m_pG, x + 76, y + 86,  104,  23, State, mPan);
			if (mMute) DrawLearnMappedRect (m_pG, x + 12, y + 244,  78,  32, State, mMute);
			if (mSolo) DrawLearnMappedRect (m_pG, x + 98, y + 244,  78,  32, State, mSolo);
		}
	}
	else if (State.Page == PageLive)
	{
		static const u8 s_Bit[6] = { 0, 1, 2, 3, 5, 4 };
		for (unsigned i = 0; i < 6; i++)
		{
			int ms = IsLearnTargetMapped (State, MLT_LIVE_MUTE, s_Bit[i], 0u);
			if (ms) DrawLearnMappedRect (m_pG, 10 + (int) i * 114, 234, 108, 54, State, ms);
		}
		int mRoll = IsLearnTargetMapped (State, MLT_LIVE_ROLL,   0u, 0u);
		int mFill = IsLearnTargetMapped (State, MLT_LIVE_FILL,   0u, 0u);
		int mRst  = IsLearnTargetMapped (State, MLT_LIVE_RST_FX, 0u, 0u);
		if (mRoll) DrawLearnMappedRect (m_pG, 10,  298, 256, 60, State, mRoll);
		if (mFill) DrawLearnMappedRect (m_pG, 368, 298, 266, 60, State, mFill);
		if (mRst)  DrawLearnMappedRect (m_pG, 642, 298, 148, 60, State, mRst);
	}
	else if (State.Page == PageOsc)
	{
		if (State.nOscSub == 1)      DrawSubParamLearnOverlay (m_pG, State, s_OscExtraParams, 10);
		else if (State.nOscSub == 2) DrawSubParamLearnOverlay (m_pG, State, s_Osc3Params, 4);
		else
		{
			static const u8 s_O1[4] = { 17, 18, 19, 20 };
			static const u8 s_O2[4] = { 22, 23, 26, 27 };
			static const u8 s_Mx[4] = { 33, 34, 37, 36 };
			for (unsigned k = 0; k < 4; k++)
			{
				int y = 166 + (int) k * 38;
				int m1 = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, s_O1[k], 0u);
				int m2 = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, s_O2[k], 0u);
				int m3 = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, s_Mx[k], 0u);
				if (m1) DrawLearnMappedRect (m_pG, 20,  y, 232, 34, State, m1);
				if (m2) DrawLearnMappedRect (m_pG, 284, y, 232, 34, State, m2);
				if (m3) DrawLearnMappedRect (m_pG, 548, y, 232, 34, State, m3);
			}
			int mFm = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, 162u, 0u);
			if (mFm) DrawLearnMappedRect (m_pG, 550, 88, 228, 44, State, mFm);
		}
	}
	else if (State.Page == PageFilt)
	{
		if (State.nFiltSub == 1) DrawSubParamLearnOverlay (m_pG, State, s_FiltAdvParams, 6);
		else
		{
			int mLnk = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, 160u, 0u);
			int mF1  = IsLearnTargetMapped (State, MLT_SYNTH_PARAM,  51u, 0u);
			int mF2  = IsLearnTargetMapped (State, MLT_SYNTH_PARAM,  52u, 0u);
			int mRt  = IsLearnTargetMapped (State, MLT_SYNTH_PARAM,  53u, 0u);
			if (mLnk) DrawLearnMappedRect (m_pG, 278, 54,  94, 24, State, mLnk);
			if (mF1)  DrawLearnMappedRect (m_pG, 380, 54, 110, 24, State, mF1);
			if (mF2)  DrawLearnMappedRect (m_pG, 500, 54, 110, 24, State, mF2);
			if (mRt)  DrawLearnMappedRect (m_pG, 620, 54, 154, 24, State, mRt);
			struct { u8 b; int x, y; } fBars[8] = {
				{ 40,  22, 265 }, { 42, 206, 265 }, { 44,  22, 305 }, { 46, 206, 305 },
				{ 41, 418, 265 }, { 43, 602, 265 }, { 48, 418, 305 }, { 36, 602, 305 }
			};
			for (unsigned i = 0; i < 8; i++)
			{
				int ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, fBars[i].b, 0u);
				if (ms) DrawLearnMappedRect (m_pG, fBars[i].x, fBars[i].y, 174, 34, State, ms);
			}
		}
	}
	else if (State.Page == PageEnv)
	{
		for (unsigned k = 0; k < 5; k++)
		{
			int mA = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, (u8) (59u + k), 0u);
			int mF = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, (u8) (54u + k), 0u);
			if (mA) DrawLearnMappedRect (m_pG, 456,  70 + (int) k * 24, 320, 22, State, mA);
			if (mF) DrawLearnMappedRect (m_pG, 456, 232 + (int) k * 24, 320, 22, State, mF);
		}
	}
	else if (State.Page == PageLfo)
	{
		if (State.nLfoSub == 1)      DrawSubParamLearnOverlay (m_pG, State, s_LfoModParams, 16);
		else if (State.nLfoSub == 2) DrawSubParamLearnOverlay (m_pG, State, s_LfoClkParams, 13);
		else
		{
			static const u8 lfoB[3][4] = {
				{  67,  68,  71,  74 },
				{  79,  80,  83,  86 },
				{ 135, 136, 139, 140 }
			};
			for (unsigned i = 0; i < 3; i++)
			{
				int x = 22 + (int) i * 264;
				for (unsigned k = 0; k < 4; k++)
				{
					int ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, lfoB[i][k], 0u);
					if (ms) DrawLearnMappedRect (m_pG, x, 166 + (int) k * 38, 228, 34, State, ms);
				}
			}
		}
	}
	else if (State.Page == PageMod)
	{
		for (unsigned i = 0; i < 9; i++)
		{
			int y = 76 + (int) i * 32;
			const TModSlotDef &md = s_ModSlots[i];
			int mS = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, md.ucSrc, 0u);
			int mD = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, md.ucDst, 0u);
			int mA = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, md.ucAmt, 0u);
			if (mS) DrawLearnMappedRect (m_pG,  96, y + 2, 128, 25, State, mS);
			if (mD) DrawLearnMappedRect (m_pG, 226, y + 2, 128, 25, State, mD);
			if (mA) DrawLearnMappedRect (m_pG, 356, y + 2, 390, 25, State, mA);
		}
	}
	else if (State.Page == PageFx)
	{
		struct { u8 b; int x, y, w, h; } fxRects[12] = {
			{  36,  18, 290, 118, 46 },
			{ 105, 160, 214, 190, 34 },
			{ 106, 160, 253, 190, 32 },
			{ 107, 160, 288, 190, 34 },
			{ 109, 160, 325, 190, 32 },
			{ 112, 374, 112, 202, 24 },
			{ 113, 374, 214, 204, 35 },
			{ 114, 374, 256, 204, 35 },
			{ 115, 374, 298, 204, 35 },
			{ 212, 602, 214, 180, 35 },
			{ 214, 602, 254, 180, 37 },
			{ 215, 602, 296, 180, 37 }
		};
		for (unsigned i = 0; i < 12; i++)
		{
			int ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, fxRects[i].b, 0u);
			if (ms) DrawLearnMappedRect (m_pG, fxRects[i].x, fxRects[i].y, fxRects[i].w, fxRects[i].h, State, ms);
		}
	}
	else if (State.Page == PageArp)
	{
		if (State.nArpSub == 1)      DrawSubParamLearnOverlay (m_pG, State, s_VoiceParams, 14);
		else if (State.nArpSub == 2) DrawSubParamLearnOverlay (m_pG, State, s_VelParams, 10);
		else
		{
			struct { u8 b; int x, y, w, h; } arpRects[8] = {
				{ 129,  24, 208, 444,  30 },
				{ 132, 508,  86, 268,  32 },
				{ 131, 508, 150, 266,  28 },
				{  97, 508, 208, 267,  30 },
				{ 130,  10, 258, 186, 106 },
				{ 133, 208, 258, 186, 106 },
				{ 134, 406, 258, 186, 106 },
				{ 144, 604, 258, 186, 106 }
			};
			for (unsigned i = 0; i < 8; i++)
			{
				int ms = IsLearnTargetMapped (State, MLT_SYNTH_PARAM, arpRects[i].b, 0u);
				if (ms) DrawLearnMappedRect (m_pG, arpRects[i].x, arpRects[i].y, arpRects[i].w, arpRects[i].h, State, ms);
			}
		}
	}
	else if (State.Page == PageGlo && State.nGloSub == 0)
	{
		int ms = IsLearnTargetMapped (State, MLT_OUT_GAIN, 0u, 0u);
		if (ms) DrawLearnMappedRect (m_pG, 174, 179, 522, 30, State, ms);
	}
}

boolean CEssenceUI::ResolveLearnTouch (TUIState &State, unsigned nX, unsigned nY, TMidiLearnEntry &outEntry)
{
	memset (&outEntry, 0, sizeof (outEntry));
	outEntry.ucUsed = 1;
	outEntry.ucCC = 0xFF;
	outEntry.ucMidiCh = 0;
	outEntry.ucPart = 0;

	// 1) Encoder Strip [1]..[6] (y = 374..432)
	if (nY >= 374 && nY <= 432)
	{
		unsigned idx = 0;
		boolean found = FALSE;
		for (unsigned i = 0; i < 6; i++)
		{
			unsigned ex = 4 + i * 132;
			if (nX >= ex && nX <= ex + 128) { idx = i; found = TRUE; break; }
		}
		if (!found) return FALSE;
		if (State.Page == PageLive && State.pSong)
		{
			if (idx < 4)
			{
				outEntry.ucTarget = MLT_LIVE_CUT; outEntry.ucPart = (u8) (idx + 1u);
				outEntry.sSysMin = -64; outEntry.sSysMax = 63;
				CopyStr (outEntry.szName, "LIVE CUTOFF", sizeof (outEntry.szName));
			}
			else if (idx == 4)
			{
				outEntry.ucTarget = MLT_LIVE_DJFLT;
				outEntry.sSysMin = -64; outEntry.sSysMax = 63;
				CopyStr (outEntry.szName, "DJ FILTER", sizeof (outEntry.szName));
			}
			else
			{
				unsigned m = State.ucLiveEnc6Mode % 3u;
				if (m == 0) { outEntry.ucTarget = MLT_LIVE_SPACE; outEntry.sSysMin = 0; outEntry.sSysMax = 100; CopyStr (outEntry.szName, "LIVE SPACE", sizeof (outEntry.szName)); }
				else if (m == 1) { outEntry.ucTarget = MLT_LIVE_DECAY; outEntry.sSysMin = -64; outEntry.sSysMax = 63; CopyStr (outEntry.szName, "LIVE DECAY", sizeof (outEntry.szName)); }
				else { outEntry.ucTarget = MLT_LIVE_BPM; outEntry.sSysMin = 40; outEntry.sSysMax = 240; CopyStr (outEntry.szName, "LIVE BPM", sizeof (outEntry.szName)); }
			}
			outEntry.sUserMin = outEntry.sSysMin; outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		if (State.Page == PagePerf)
		{
			outEntry.ucPart = 0;
			if (idx == 0) { outEntry.ucTarget = MLT_PART_MUTE; outEntry.sSysMin = 0; outEntry.sSysMax = 1; CopyStr (outEntry.szName, "PART MUTE", sizeof (outEntry.szName)); }
			else if (idx == 1) { outEntry.ucTarget = MLT_PART_VOL; outEntry.sSysMin = 0; outEntry.sSysMax = 127; CopyStr (outEntry.szName, "PART VOL", sizeof (outEntry.szName)); }
			else if (idx == 2) { outEntry.ucTarget = MLT_PART_PAN; outEntry.sSysMin = 0; outEntry.sSysMax = 127; CopyStr (outEntry.szName, "PART PAN", sizeof (outEntry.szName)); }
			else return FALSE;
			outEntry.sUserMin = outEntry.sSysMin; outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		if (State.Page == PageMod && idx >= 1 && idx <= 3)
		{
			const TModSlotDef &ms = s_ModSlots[State.nModSlot % 9];
			u8 byte = (idx == 1) ? ms.ucSrc : (idx == 2 ? ms.ucDst : ms.ucAmt);
			outEntry.ucTarget = MLT_SYNTH_PARAM;
			outEntry.ucParam  = byte;
			outEntry.ucPart   = 0;
			MidiLearnParamInfo (byte, outEntry.szName, sizeof (outEntry.szName), outEntry.sSysMin, outEntry.sSysMax);
			outEntry.sUserMin = outEntry.sSysMin;
			outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		if (State.Page == PageGlo)
		{
			if (idx == 0)
			{
				outEntry.ucTarget = MLT_LIVE_BPM; outEntry.sSysMin = 40; outEntry.sSysMax = 240;
				outEntry.sUserMin = 40; outEntry.sUserMax = 240;
				CopyStr (outEntry.szName, "LIVE BPM", sizeof (outEntry.szName));
				return TRUE;
			}
			if (idx == 1)
			{
				outEntry.ucTarget = MLT_SYNTH_PARAM;
				outEntry.ucParam  = 97;
				outEntry.ucPart   = 0;
				MidiLearnParamInfo (97, outEntry.szName, sizeof (outEntry.szName), outEntry.sSysMin, outEntry.sSysMax);
				outEntry.sUserMin = outEntry.sSysMin;
				outEntry.sUserMax = outEntry.sSysMax;
				return TRUE;
			}
			if (idx == 2)
			{
				outEntry.ucTarget = MLT_OUT_GAIN; outEntry.sSysMin = 0; outEntry.sSysMax = 100;
				outEntry.sUserMin = 0; outEntry.sUserMax = 100;
				CopyStr (outEntry.szName, "OUT GAIN", sizeof (outEntry.szName));
				return TRUE;
			}
			return FALSE;
		}
		const TKnobDef *pCtx = GetCtxKnobs (State);
		const TKnobDef *pK = pCtx ? pCtx : GetPageKnobs (State.Page);
		if (pK != 0 && pK[idx].pLabel[0] != '\0')
		{
			outEntry.ucTarget = MLT_SYNTH_PARAM;
			outEntry.ucParam  = pK[idx].ucByte;
			outEntry.ucPart   = 0;
			MidiLearnParamInfo (pK[idx].ucByte, outEntry.szName, sizeof (outEntry.szName), outEntry.sSysMin, outEntry.sSysMax);
			outEntry.sUserMin = outEntry.sSysMin;
			outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		return FALSE;
	}

	// 2) MULTI (PagePerf) controls
	if (State.Page == PagePerf)
	{
		for (unsigned p = 0; p < 4; p++)
		{
			unsigned x = 10 + p * 197, y = 48;
			if (nX >= x && nX <= x + 188 && nY >= y && nY <= y + 318)
			{
				u8 pt = (u8) (p + 1u);
				if (nY >= y + 136 && nY <= y + 238 && nX >= x + 52 && nX <= x + 172)
				{
					outEntry.ucTarget = MLT_PART_VOL; outEntry.ucPart = pt; outEntry.sSysMin = 0; outEntry.sSysMax = 127;
					CopyStr (outEntry.szName, "PART VOL", sizeof (outEntry.szName));
				}
				else if (nY > y + 86 && nY <= y + 109 && nX >= x + 76)
				{
					outEntry.ucTarget = MLT_PART_PAN; outEntry.ucPart = pt; outEntry.sSysMin = 0; outEntry.sSysMax = 127;
					CopyStr (outEntry.szName, "PART PAN", sizeof (outEntry.szName));
				}
				else if (nY >= y + 242 && nY <= y + 278 && nX >= x + 12 && nX <= x + 90)
				{
					outEntry.ucTarget = MLT_PART_MUTE; outEntry.ucPart = pt; outEntry.sSysMin = 0; outEntry.sSysMax = 1;
					CopyStr (outEntry.szName, "PART MUTE", sizeof (outEntry.szName));
				}
				else if (nY >= y + 242 && nY <= y + 278 && nX >= x + 98 && nX <= x + 176)
				{
					outEntry.ucTarget = MLT_PART_SOLO; outEntry.ucPart = pt; outEntry.sSysMin = 0; outEntry.sSysMax = 1;
					CopyStr (outEntry.szName, "PART SOLO", sizeof (outEntry.szName));
				}
				else return FALSE;
				outEntry.sUserMin = outEntry.sSysMin; outEntry.sUserMax = outEntry.sSysMax;
				return TRUE;
			}
		}
		return FALSE;
	}

	// 3) LIVE controls
	if (State.Page == PageLive)
	{
		if (nY >= 234 && nY <= 292)
		{
			static const u8 s_Bit[6] = { 0, 1, 2, 3, 5, 4 };
			static const char *const s_ML[6] = { "LIVE MUTE P1", "LIVE MUTE P2", "LIVE MUTE P3", "LIVE MUTE P4", "LIVE MUTE BD", "LIVE MUTE DRUM" };
			for (unsigned i = 0; i < 6; i++)
			{
				unsigned mx = 10 + i * 114;
				if (nX >= mx && nX <= mx + 108)
				{
					outEntry.ucTarget = MLT_LIVE_MUTE; outEntry.ucParam = s_Bit[i];
					outEntry.sSysMin = 0; outEntry.sSysMax = 1; outEntry.sUserMin = 0; outEntry.sUserMax = 1;
					CopyStr (outEntry.szName, s_ML[i], sizeof (outEntry.szName));
					return TRUE;
				}
			}
		}
		if (nY >= 298 && nY <= 358)
		{
			if (nX >= 10 && nX <= 266)  { outEntry.ucTarget = MLT_LIVE_ROLL;   outEntry.sSysMin = 0; outEntry.sSysMax = 1; CopyStr (outEntry.szName, "LIVE ROLL",   sizeof (outEntry.szName)); }
			else if (nX >= 368 && nX <= 634) { outEntry.ucTarget = MLT_LIVE_FILL;   outEntry.sSysMin = 0; outEntry.sSysMax = 1; CopyStr (outEntry.szName, "LIVE FILL",   sizeof (outEntry.szName)); }
			else if (nX >= 642 && nX <= 790) { outEntry.ucTarget = MLT_LIVE_RST_FX; outEntry.sSysMin = 0; outEntry.sSysMax = 1; CopyStr (outEntry.szName, "LIVE RST FX", sizeof (outEntry.szName)); }
			else return FALSE;
			outEntry.sUserMin = outEntry.sSysMin; outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		return FALSE;
	}

	// 4) GLO digital output gain slider
	if (State.Page == PageGlo && State.nGloSub == 0 && nY >= 174 && nY <= 214 && nX >= 170 && nX <= 705)
	{
		outEntry.ucTarget = MLT_OUT_GAIN; outEntry.sSysMin = 0; outEntry.sSysMax = 100;
		outEntry.sUserMin = 0; outEntry.sUserMax = 100;
		CopyStr (outEntry.szName, "OUT GAIN", sizeof (outEntry.szName));
		return TRUE;
	}

	// 5) Probe synth pages non-destructively (HOME, OSC, FILT, ENV, LFO, MOD, FX, ARP)
	if (State.Page == PageHome || State.Page == PageOsc || State.Page == PageFilt ||
	    State.Page == PageEnv || State.Page == PageLfo || State.Page == PageMod ||
	    State.Page == PageFx || State.Page == PageArp)
	{
		TUIState probe = State;
		probe.bMidiLearnMode = FALSE;
		probe.bHelpMode = FALSE;
		int pByte = -1, pVal = 0;
		int res = HandleTouchDown (probe, nX, nY, pByte, pVal);
		if (res == UIActRedraw && probe.Modal == ModalNone)
		{
			// 2nd probe handles unselected card/row (OSC, FILT, ENV, LFO, FX, MOD) in one tap!
			res = HandleTouchDown (probe, nX, nY, pByte, pVal);
		}
		if (probe.Modal == ModalPickModSrc || probe.Modal == ModalPickModDst || probe.Modal == ModalPickModAmt)
		{
			const TModSlotDef &ms = s_ModSlots[probe.nQuickModSlot % 9u];
			pByte = (probe.Modal == ModalPickModSrc) ? (int) ms.ucSrc
			      : (probe.Modal == ModalPickModDst) ? (int) ms.ucDst
			      : (int) ms.ucAmt;
			res = UIActParam;
		}
		if (res == UIActParam && pByte >= 0 && pByte <= 255)
		{
			outEntry.ucTarget = MLT_SYNTH_PARAM;
			outEntry.ucParam  = (u8) pByte;
			outEntry.ucPart   = 0;
			MidiLearnParamInfo ((u8) pByte, outEntry.szName, sizeof (outEntry.szName), outEntry.sSysMin, outEntry.sSysMax);
			outEntry.sUserMin = outEntry.sSysMin;
			outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
		if (res == UIActUnison)
		{
			outEntry.ucTarget = MLT_SYNTH_PARAM;
			outEntry.ucParam  = 97;
			outEntry.ucPart   = 0;
			MidiLearnParamInfo (97, outEntry.szName, sizeof (outEntry.szName), outEntry.sSysMin, outEntry.sSysMax);
			outEntry.sUserMin = outEntry.sSysMin;
			outEntry.sUserMax = outEntry.sSysMax;
			return TRUE;
		}
	}
	return FALSE;
}

void CEssenceUI::DrawRenameModal (const TUIState &State)
{
	m_pG->DrawRect (28, 48, 744, 376, COLOR2D (12, 16, 22));
	m_pG->DrawRectOutline (28, 48, 744, 376, COL_AMBER);
	m_pG->DrawRect (28, 48, 744, 4, COL_AMBER);

	const char *pTitle = (State.RenameTarget == RenamePerf)
		? T (K_KBD_RENAME_PERF)
		: (State.RenameTarget == RenameVelCurve)
		  ? T (K_KBD_RENAME_VEL)
		  : (State.RenameTarget == RenameLearnSet)
		    ? "RENAME MIDI LEARN SET"
		    : (State.RenameTarget == RenameSeqLib || State.RenameTarget == RenameSong)
		      ? T (K_KBD_RENAME_SEQ)
		      : T (K_KBD_RENAME_PATCH);
	m_pG->DrawText (400, 62, COL_AMBER, pTitle, C2DGraphics::AlignCenter);

	// Input text box
	m_pG->DrawRect (60, 88, 680, 44, COL_BG);
	m_pG->DrawRectOutline (60, 88, 680, 44, COL_CYAN);
	CString disp;
	disp.Format ("%s_", State.RenameBuf);
	m_pG->DrawText (78, 102, COL_TXT, (const char *) disp);
	CString lenS;
	lenS.Format ("%u/%u", (unsigned) StrLenU (State.RenameBuf), State.nRenameMaxLen);
	m_pG->DrawText (724, 102, COL_TXT_DIM, (const char *) lenS, C2DGraphics::AlignRight);

	const char *const rows[4] = { s_KbdRow0, s_KbdRow1, s_KbdRow2, s_KbdRow3 };
	const int kw = 64, kh = 44, kg = 4;
	const int rx0 = 60;
	for (int r = 0; r < 4; r++)
	{
		int ry = 148 + r * (kh + kg);
		for (int c = 0; c < 10; c++)
		{
			char ch = rows[r][c];
			if (!State.bRenameShift && ch >= 'A' && ch <= 'Z') ch = (char) (ch + 32);
			char lbl[2] = { ch, 0 };
			int kx = rx0 + c * (kw + kg);
			m_pG->DrawRect (kx, ry, kw, kh, COL_CARD_BG);
			m_pG->DrawRectOutline (kx, ry, kw, kh, COL_BORDER);
			m_pG->DrawText (kx + kw / 2, ry + 14, COL_TXT, lbl, C2DGraphics::AlignCenter);
		}
	}

	// Bottom action row
	int by = 148 + 4 * (kh + kg) + 6;
	DrawPillButton (60,  by, 96,  44, State.bRenameShift ? "CAPS" : "shift", State.bRenameShift, COL_CYAN);
	DrawPillButton (164, by, 184, 44, T (K_KBD_SPACE), FALSE, COL_CYAN);
	DrawPillButton (356, by, 92,  44, T (K_KBD_BACK), FALSE, COL_AMBER);
	DrawPillButton (456, by, 80,  44, T (K_KBD_CLR), FALSE, COL_RED);
	DrawPillButton (544, by, 94,  44, T (K_MODAL_CANCEL), FALSE, COL_RED);
	DrawPillButton (646, by, 94,  44, "OK", TRUE, COL_GREEN);
}

// ============================================================================
// PERF Page — Performance Bank Manager (32 slots, SD:/ESSOSPRF.BIN)
// ============================================================================
void CEssenceUI::DrawPerfMgrPage (const TUIState &State)
{
	// Left column: scrollable list of 32 Performances
	m_pG->DrawRect (10, 50, 268, 316, COL_CARD_BG);
	m_pG->DrawRectOutline (10, 50, 268, 316, COL_BORDER);
	m_pG->DrawText (20, 58, COL_AMBER, T (K_PERF_BANK_HDR));

	unsigned top = State.nPerfTop;
	if (top > PERF_BANK_COUNT - 8) top = PERF_BANK_COUNT - 8;
	for (unsigned i = 0; i < 8; i++)
	{
		unsigned idx = top + i;
		unsigned y = 84 + i * 31;
		boolean bSel = (idx == State.nPerfSlot);
		boolean bUsed = State.pIsPerfUsed ? State.pIsPerfUsed (idx) : FALSE;
		char nb[24];
		const char *pName = State.pGetPerfName ? State.pGetPerfName (idx, nb) : "---";

		m_pG->DrawRect (16, y, 256, 28, bSel ? COL_AMBER : COL_BG);
		m_pG->DrawRectOutline (16, y, 256, 28, bSel ? COL_AMBER : (bUsed ? COL_CYAN_DIM : COL_BORDER));
		CString line;
		line.Format ("P%02u %s", idx + 1, pName);
		m_pG->DrawText (24, y + 6, bSel ? COL_BLACK : (bUsed ? COL_TXT : COL_TXT_DIM), (const char *) line);
	}
	DrawPillButton (16,  334, 124, 26, "< PG UP", FALSE, COL_CYAN);
	DrawPillButton (148, 334, 124, 26, "PG DN >", FALSE, COL_CYAN);

	// Right panel: Selected Performance detail + Actions + Selective Part Copy
	m_pG->DrawRect (288, 50, 502, 316, COL_CARD_BG);
	m_pG->DrawRectOutline (288, 50, 502, 316, COL_BORDER);

	char curName[24];
	const char *pCur = State.pGetPerfName ? State.pGetPerfName (State.nPerfSlot, curName) : "---";
	CString hdr;
	hdr.Format ("P%02u  %s", State.nPerfSlot + 1, pCur);
	m_pG->DrawText (302, 58, COL_AMBER, (const char *) hdr);

	// 4-part summary rows
	static const char *const s_OutLbl[4] = { "1-2", "3-4", "5-6", "7-8" };
	for (unsigned p = 0; p < 4; p++)
	{
		unsigned ry = 84 + p * 27;
		boolean bAct = (p == (State.nActivePart & 3u));
		const TPerfPartUI *pPt = State.pGetPerfPart ? State.pGetPerfPart (State.nPerfSlot, p) : 0;
		char pnb[24];
		const char *pPatch = State.pGetPerfPartPatchName ? State.pGetPerfPartPatchName (State.nPerfSlot, p, pnb) : "---";
		m_pG->DrawRect (300, ry, 478, 24, bAct ? COL_PART_SEL_BG : COL_BG);
		m_pG->DrawRectOutline (300, ry, 478, 24, bAct ? COL_AMBER : COL_BORDER);
		if (pPt)
		{
			char kLo[8], kHi[8];
			FormatNoteName (pPt->ucKeyLo, kLo);
			FormatNoteName (pPt->ucKeyHi, kHi);
			CString row;
			row.Format ("P%u  %-10s  CH%02u  %s  %s..%s  V%03u  %s",
				    p + 1, pPatch, (unsigned) pPt->ucMIDICh,
				    s_OutLbl[pPt->ucOutput & 3], kLo, kHi,
				    (unsigned) pPt->ucVol, pPt->bEnabled ? "ON" : "M");
			m_pG->DrawText (308, ry + 4, bAct ? COL_AMBER : (pPt->bEnabled ? COL_TXT : COL_TXT_DIM), (const char *) row);
		}
		else
		{
			CString row; row.Format ("P%u  %s", p + 1, T (K_PERF_EMPTY_SLOT));
			m_pG->DrawText (308, ry + 4, bAct ? COL_AMBER : COL_TXT_DIM, (const char *) row);
		}
	}

	// Primary action buttons
	DrawPillButton (300, 200, 112, 38, T (K_LOAD),      TRUE,  COL_CYAN);
	DrawPillButton (422, 200, 112, 38, T (K_BRWS_SAVE), TRUE,  COL_GREEN);
	DrawPillButton (544, 200, 112, 38, T (K_RENAME),    FALSE, COL_AMBER);
	DrawPillButton (666, 200, 112, 38, T (K_CLEAR),     FALSE, COL_RED);

	// Selective Copy section
	m_pG->DrawLine (300, 250, 778, 250, COL_BORDER);
	CString cpHdr;
	cpHdr.Format ("%s  P%02u  -->  %s P%02u",
		      T (K_PERF_COPY_HDR), State.nPerfSlot + 1, T (K_BRWS_DST), State.nPerfDstSlot + 1);
	m_pG->DrawText (300, 259, COL_CYAN, (const char *) cpHdr);

	// DST selector
	DrawPillButton (300, 282, 38, 34, "<", FALSE, COL_CYAN);
	CString ds; ds.Format ("P%02u", State.nPerfDstSlot + 1);
	m_pG->DrawText (368, 291, COL_TXT, (const char *) ds, C2DGraphics::AlignCenter);
	DrawPillButton (398, 282, 38, 34, ">", FALSE, COL_CYAN);

	// Part checkboxes [P1] [P2] [P3] [P4] [ALL]
	for (unsigned p = 0; p < 4; p++)
	{
		boolean bOn = (State.nPerfCopyMask & (1u << p)) != 0;
		char lbl[4] = { 'P', (char) ('1' + p), 0, 0 };
		DrawPillButton (446 + p * 48, 282, 44, 34, lbl, bOn, COL_AMBER);
	}
	boolean bAll = ((State.nPerfCopyMask & 0x0Fu) == 0x0Fu);
	DrawPillButton (638, 282, 52, 34, T (K_ALL), bAll, COL_CYAN);
	DrawPillButton (696, 282, 82, 34, T (K_COPY), TRUE, COL_GREEN);

	m_pG->DrawText (300, 332, COL_TXT_DIM, T (K_PERF_SD_HINT));
}

// ============================================================================
// MULTI Patch Picker Modal (26 banks A..Z, 16 patches per page in 2x8 grid)
// ============================================================================
void CEssenceUI::DrawPatchPickerModal (const TUIState &State)
{
	m_pG->DrawRect (28, 38, 744, 404, COLOR2D (12, 16, 22));
	m_pG->DrawRectOutline (28, 38, 744, 404, COL_AMBER);
	m_pG->DrawRect (28, 38, 744, 4, COL_AMBER);

	CString title;
	title.Format ("%s %u  -  %s", T (K_PART), (State.nPickPart & 3u) + 1, T (K_PICK_TITLE));
	m_pG->DrawText (44, 54, COL_AMBER, (const char *) title);

	// Bank selector (< BANK A..Z >) & page buttons (< PG / PG >)
	unsigned bk = State.nPickBank % 26u;
	DrawPillButton (268, 48, 40, 32, "<", FALSE, COL_CYAN);
	CString bl; bl.Format ("%s %c", T (K_BRWS_BNK), (char) ('A' + bk));
	m_pG->DrawRect (314, 48, 92, 32, COL_BG);
	m_pG->DrawRectOutline (314, 48, 92, 32, COL_CYAN);
	m_pG->DrawText (360, 56, COL_CYAN, (const char *) bl, C2DGraphics::AlignCenter);
	DrawPillButton (412, 48, 40, 32, ">", FALSE, COL_CYAN);

	unsigned pageNum = (State.nPickTop / 16u) + 1u;
	DrawPillButton (480, 48, 86, 32, T (K_PG_UP_SHORT), FALSE, COL_CYAN);
	CString pg; pg.Format ("P%u/8", pageNum);
	m_pG->DrawText (610, 56, COL_TXT_DIM, (const char *) pg, C2DGraphics::AlignCenter);
	DrawPillButton (654, 48, 98, 32, T (K_PG_DN_SHORT), FALSE, COL_CYAN);

	// 2x8 patch grid (16 patches visible at once)
	unsigned top = State.nPickTop & 112u; // multiple of 16, 0..112
	for (unsigned i = 0; i < 16; i++)
	{
		unsigned idx = top + i;
		unsigned col = i / 8u;
		unsigned row = i % 8u;
		unsigned px = 46 + col * 360;
		unsigned py = 96 + row * 34;
		boolean bSel = (idx == State.nPickIdx);
		boolean bUsed = State.pIsSlotUsed ? State.pIsSlotUsed (bk, idx) : FALSE;
		char nbuf[24];
		const char *pName = State.pGetPatchName ? State.pGetPatchName (bk, idx, nbuf) : "---";

		m_pG->DrawRect (px, py, 348, 30, bSel ? COL_AMBER : COL_BG);
		m_pG->DrawRectOutline (px, py, 348, 30, bSel ? COL_AMBER : (bUsed ? COL_CYAN_DIM : COL_BORDER));
		CString line;
		line.Format ("%c%03u  %s", (char) ('A' + bk), idx + 1, pName);
		m_pG->DrawText (px + 12, py + 7, bSel ? COL_BLACK : (bUsed ? COL_TXT : COL_TXT_DIM), (const char *) line);
	}

	// Bottom confirmation row
	DrawPillButton (46,  380, 180, 44, T (K_MODAL_CANCEL), FALSE, COL_RED);
	DrawPillButton (554, 380, 200, 44, T (K_CLOSE), TRUE, COL_GREEN);
}

void CEssenceUI::DrawSavingBanner (const char *pSub, TUILang Lang)
{
	m_pG->DrawRect (140, 150, 520, 160, COLOR2D (18, 12, 14));
	m_pG->DrawRectOutline (140, 150, 520, 160, COL_RED);
	m_pG->DrawRect (140, 150, 520, 6, COL_RED);
	m_pG->DrawRect (140, 304, 520, 6, COL_RED);

	m_pG->DrawText (400, 192, COL_RED, I18nT (Lang, K_SAVE_TITLE), C2DGraphics::AlignCenter);
	m_pG->DrawText (400, 238, COL_TXT, pSub ? pSub : I18nT (Lang, K_SAVE_SUB_DEF), C2DGraphics::AlignCenter);
	m_pG->DrawText (400, 270, COL_AMBER, I18nT (Lang, K_SAVE_WAIT), C2DGraphics::AlignCenter);
	m_pG->UpdateDisplay ();
}

// ============================================================================
// Main Render
// ============================================================================
void CEssenceUI::Draw (const TUIState &State)
{
	UpdateAnglePalette (State.nAngleComp);
	m_pG->ClearScreen (COL_BG);
	DrawHeader (State);
	if (m_pTickFn) m_pTickFn (m_pTickArg);

	switch (State.Page)
	{
	case PageLive:    DrawLivePage    (State); break;
	case PageHome:    DrawHomePage    (State); break;
	case PagePerf:    DrawPerfPage    (State); break;
	case PagePerfMgr: DrawPerfMgrPage (State); break;
	case PagePatch:   DrawPatchPage   (State); break;
	case PageOsc:   DrawOscPage   (State); break;
	case PageFilt:  DrawFiltPage  (State); break;
	case PageEnv:   DrawEnvPage   (State); break;
	case PageLfo:   DrawLfoPage   (State); break;
	case PageMod:   DrawModPage   (State); break;
	case PageFx:    DrawFxPage    (State); break;
	case PageArp:   DrawArpPage   (State); break;
	case PageSeq:   DrawSeqPage   (State); break;
	case PageGlo:     DrawGloPage     (State); break;
	case PageCredits: DrawCreditsPage (State); break;
	default: break;
	}
	if (m_pTickFn) m_pTickFn (m_pTickArg);

	DrawEncoderStrip (State);
	DrawLearnMappedOverlay (State);
	if (m_pTickFn) m_pTickFn (m_pTickArg);
	DrawTabBar (State);
	DrawToast (State);
	DrawModal (State);

	// Learn / Help Mode visual perimeter frame
	if (State.bMidiLearnMode && State.Modal == ModalNone)
	{
		m_pG->DrawRectOutline (0, 0, 800, 480, COLOR2D (240, 48, 120));
		m_pG->DrawRectOutline (1, 1, 798, 478, COLOR2D (240, 48, 120));
	}
	else if (State.bHelpMode)
	{
		m_pG->DrawRectOutline (0, 0, 800, 480, COL_AMBER);
		m_pG->DrawRectOutline (1, 1, 798, 478, COL_AMBER);
	}
	if (State.bHelpOpen)
	{
		m_pG->DrawRect (70, 96, 660, 250, COLOR2D (12, 18, 28));
		m_pG->DrawRectOutline (70, 96, 660, 250, COL_AMBER);
		m_pG->DrawRect (70, 96, 660, 38, COLOR2D (28, 38, 56));
		DrawProHelpIcon (m_pG, 96, 115, TRUE);
		m_pG->DrawText (118, 108, COL_AMBER, State.HelpTitle);

		// Simple word-wrap into ~64 chars/line inside body card
		const char *p = State.HelpBody;
		int ly = 156;
		while (*p && ly < 280)
		{
			char line[72];
			unsigned n = 0;
			unsigned lastSpace = 0;
			while (p[n] && n < 66)
			{
				if (p[n] == ' ') lastSpace = n;
				line[n] = p[n];
				n++;
			}
			if (p[n] != '\0' && lastSpace > 16)
			{
				n = lastSpace;
			}
			line[n] = '\0';
			m_pG->DrawText (94, ly, COL_TXT, line);
			ly += 22;
			p += n;
			while (*p == ' ') p++;
		}
		DrawPillButton (330, 294, 140, 36, T (K_CLOSE), TRUE, COL_AMBER);
	}

	DrawMouseCursor (State);
	m_pG->UpdateDisplay ();
	if (m_pTickFn) m_pTickFn (m_pTickArg);
}

// ============================================================================
// Touch & Physical 6-Encoder Input Handling
// ============================================================================
int CEssenceUI::HandleStripEncoder (TUIState &State, unsigned nEncIdx, int nDelta, int &outByte, int &outVal)
{
	if (nEncIdx >= 6 || nDelta == 0) return UIActNone;
	State.nSelectedKnob = (int) nEncIdx;

	if (State.Modal == ModalMidiLearn)
	{
		TMidiLearnEntry &e = State.LearnEdit;
		boolean bHasPart = (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
				    e.ucTarget == MLT_PART_PAN    || e.ucTarget == MLT_PART_MUTE ||
				    e.ucTarget == MLT_PART_SOLO   || e.ucTarget == MLT_LIVE_CUT);
		if (nEncIdx == 0)
		{
			int nv = (int) e.sUserMin + nDelta;
			if (nv < (int) e.sSysMin) nv = (int) e.sSysMin;
			if (nv > (int) e.sUserMax) nv = (int) e.sUserMax;
			e.sUserMin = (s16) nv;
			return UIActRedraw;
		}
		if (nEncIdx == 1)
		{
			int nv = (int) e.sUserMax + nDelta;
			if (nv < (int) e.sUserMin) nv = (int) e.sUserMin;
			if (nv > (int) e.sSysMax) nv = (int) e.sSysMax;
			e.sUserMax = (s16) nv;
			return UIActRedraw;
		}
		if (nEncIdx == 2)
		{
			if (!bHasPart) { e.ucPart = 0u; return UIActNone; }
			int np = ((int) e.ucPart + (nDelta > 0 ? 1 : 4)) % 5;
			e.ucPart = (u8) np;
			return UIActRedraw;
		}
		if (nEncIdx == 3)
		{
			int nc = ((int) e.ucMidiCh + (nDelta > 0 ? 1 : 16)) % 17;
			e.ucMidiCh = (u8) nc;
			return UIActRedraw;
		}
		return UIActNone;
	}

	const TKnobDef *pCtx = GetCtxKnobs (State);
	const TKnobDef *pK = pCtx ? pCtx : GetPageKnobs (State.Page);
	if (pK != 0)
	{
		const TKnobDef &d = pK[nEncIdx];
		if (d.pLabel[0] == '\0') return UIActNone;
		int step = (d.ucMax - d.ucMin <= 15) ? (nDelta > 0 ? 1 : -1) : (nDelta * 2);
		int nv = (int) State.Patch[d.ucByte] + step;
		if (nv < (int) d.ucMin) nv = (int) d.ucMin;
		if (nv > (int) d.ucMax) nv = (int) d.ucMax;
		State.Patch[d.ucByte] = (u8) nv;
		outByte = (int) d.ucByte;
		outVal = nv;
		return UIActParam;
	}

	if (State.Page == PageMod)
	{
		if (nEncIdx >= 4) return UIActNone; // [5..6] intentionally empty
		const TModSlotDef &ms = s_ModSlots[State.nModSlot % 9];
		if (nEncIdx == 0)
		{
			int s = State.nModSlot + (nDelta > 0 ? 1 : -1);
			if (s < 0) s = 8;
			if (s > 8) s = 0;
			State.nModSlot = s;
			return UIActRedraw;
		}
		u8 byte = (nEncIdx == 1) ? ms.ucSrc : (nEncIdx == 2 ? ms.ucDst : ms.ucAmt);
		int maxV = (nEncIdx == 1) ? 22 : (nEncIdx == 2 ? 119 : 127);
		int step = (nEncIdx == 3) ? (nDelta * 2) : (nDelta > 0 ? 1 : -1);
		int nv = (int) State.Patch[byte] + step;
		if (nv < 0) nv = 0;
		if (nv > maxV) nv = maxV;
		State.Patch[byte] = (u8) nv;
		outByte = (int) byte;
		outVal = nv;
		return UIActParam;
	}

	if (State.Page == PagePerf)
	{
		outByte = (int) (State.nActivePart & 3);
		if (nEncIdx == 0) return UIActPerfStateNext;
		if (nEncIdx == 1) return (nDelta > 0) ? UIActPerfVolInc : UIActPerfVolDec;
		if (nEncIdx == 2) return (nDelta > 0) ? UIActPerfPanInc : UIActPerfPanDec;
		if (nEncIdx == 3) return (nDelta > 0) ? UIActPerfTrInc : UIActPerfTrDec;
		if (nEncIdx == 4) return UIActPerfOutNext;
		return UIActPerfChNext;
	}

	if (State.Page == PagePerfMgr)
	{
		if (nEncIdx == 0)
		{
			int nv = (int) State.nPerfSlot + (nDelta > 0 ? 1 : -1);
			if (nv < 0) nv = 0;
			if (nv >= PERF_BANK_COUNT) nv = PERF_BANK_COUNT - 1;
			State.nPerfSlot = (unsigned) nv;
			if (State.nPerfSlot < State.nPerfTop) State.nPerfTop = State.nPerfSlot;
			if (State.nPerfSlot >= State.nPerfTop + 8) State.nPerfTop = State.nPerfSlot - 7;
			return UIActRedraw;
		}
		if (nEncIdx == 1)
		{
			int nv = (int) State.nPerfDstSlot + (nDelta > 0 ? 1 : -1);
			if (nv < 0) nv = 0;
			if (nv >= PERF_BANK_COUNT) nv = PERF_BANK_COUNT - 1;
			State.nPerfDstSlot = (unsigned) nv;
			return UIActRedraw;
		}
		if (nEncIdx == 2)
		{
			int np = ((int) (State.nActivePart & 3u) + (nDelta > 0 ? 1 : 3)) & 3;
			outByte = np;
			return UIActPerfSelect;
		}
		return UIActNone;
	}

	if (State.Page == PagePatch)
	{
		if (nEncIdx == 0) return (nDelta > 0) ? UIActBankNext : UIActBankPrev;
		if (nEncIdx == 1) return (nDelta > 0) ? UIActPatchNext : UIActPatchPrev;
		if (nEncIdx == 2)
		{
			State.nSrcBank = (unsigned) (((int) State.nSrcBank + (nDelta > 0 ? 1 : 25)) % 26);
			return UIActRedraw;
		}
		if (nEncIdx == 3)
		{
			State.nDstBank = (unsigned) (((int) State.nDstBank + (nDelta > 0 ? 1 : 25)) % 26);
			return UIActRedraw;
		}
		if (nEncIdx == 4)
		{
			int nv = (int) State.nRangeStart + (nDelta > 0 ? 1 : -1);
			if (nv < 0) nv = 0;
			if (nv > (int) State.nRangeEnd) nv = (int) State.nRangeEnd;
			State.nRangeStart = (unsigned) nv;
			return UIActRedraw;
		}
		if (nEncIdx == 5)
		{
			int nv = (int) State.nRangeEnd + (nDelta > 0 ? 1 : -1);
			if (nv < (int) State.nRangeStart) nv = (int) State.nRangeStart;
			if (nv > 127) nv = 127;
			State.nRangeEnd = (unsigned) nv;
			return UIActRedraw;
		}
		return UIActNone;
	}

	if (State.Page == PageLive && State.pSong)
	{
		if (nEncIdx < 4)
		{
			int v = (int) State.cLiveCut[nEncIdx] + nDelta * 2;
			if (v < -64) v = -64;
			if (v >  63) v =  63;
			State.cLiveCut[nEncIdx] = (s8) v;
			outByte = nEncIdx;
			outVal  = v;
			return UIActLiveCutChanged;
		}
		if (nEncIdx == 4)
		{
			int v = (int) State.cLiveDJFilter + nDelta * 2;
			if (v < -64) v = -64;
			if (v >  63) v =  63;
			State.cLiveDJFilter = (s8) v;
			outVal = v;
			return UIActLiveDJFilterChanged;
		}
		if (nEncIdx == 5)
		{
			unsigned m = State.ucLiveEnc6Mode % 3u;
			if (m == 0)
			{
				int v = (int) State.ucLiveSpace + nDelta * 3;
				if (v < 0) v = 0;
				if (v > 100) v = 100;
				State.ucLiveSpace = (u8) v;
				outVal = v;
				return UIActLiveSpaceChanged;
			}
			if (m == 1)
			{
				int v = (int) State.cLiveDecay + nDelta * 2;
				if (v < -64) v = -64;
				if (v >  63) v =  63;
				State.cLiveDecay = (s8) v;
				outVal = v;
				return UIActLiveDecayChanged;
			}
			if (State.pSeq)
			{
				int bpm = (int) State.nBPM + nDelta;
				if (bpm < 40) bpm = 40;
				if (bpm > 240) bpm = 240;
				State.nBPM = (unsigned) bpm;
				State.pSeq->SetBPM ((unsigned) bpm);
				if (State.pDrums) State.pDrums->SetBPM ((unsigned) bpm);
				return UIActRedraw;
			}
		}
		return UIActNone;
	}

	if (State.Page == PageSeq && State.pSeq)
	{
		if (State.nSeqSub == 0 && State.pSong)
		{
			TSong &sg = State.pSong->GetSong ();
			unsigned cnt = sg.ucRowCount ? sg.ucRowCount : 1u;
			if (nEncIdx == 0)
			{
				int nr = (int) State.nSongSelRow + (nDelta > 0 ? 1 : -1);
				if (nr < 0) nr = (int) cnt - 1;
				if (nr >= (int) cnt) nr = 0;
				State.nSongSelRow = (unsigned) nr;
				if (State.nSongSelRow < State.nSongTopRow) State.nSongTopRow = State.nSongSelRow;
				if (State.nSongSelRow >= State.nSongTopRow + 5u) State.nSongTopRow = State.nSongSelRow - 4u;
				return UIActRedraw;
			}
			unsigned ri = (State.nSongSelRow < cnt) ? State.nSongSelRow : 0u;
			TSongRow &rw = sg.Rows[ri];
			if (nEncIdx == 1) { int v = (int) rw.ucReps + (nDelta > 0 ? 1 : -1); rw.ucReps = (u8) (v < 0 ? 0 : (v > 32 ? 32 : v)); return UIActRedraw; }
			if (nEncIdx == 2) { rw.ucBlock = (u8) (((int) rw.ucBlock + (nDelta > 0 ? 1 : -1) + 5) % 5); return UIActRedraw; }
			if (nEncIdx == 3) { int v = (int) rw.cTranspose + (nDelta > 0 ? 1 : -1); rw.cTranspose = (s8) (v < -24 ? -24 : (v > 24 ? 24 : v)); return UIActRedraw; }
			if (nEncIdx == 4)
			{
				int v = (rw.ucBPM == 0) ? (nDelta > 0 ? 40 : 0) : ((int) rw.ucBPM + nDelta * 2);
				if (v < 40) v = 0;
				if (v > 240) v = 240;
				rw.ucBPM = (u8) v;
				return UIActRedraw;
			}
			if (nEncIdx == 5) { int maxD = (int) DR_LIB_TOTAL_COUNT - 1; int v = (int) rw.cDrumPat + (nDelta > 0 ? 1 : -1); rw.cDrumPat = (s8) (v < -1 ? -1 : (v > maxD ? maxD : v)); return UIActRedraw; }
			return UIActNone;
		}
		if (State.nSeqSub == 1)
		{
			unsigned len = State.pSeq->GetLength ();
			if (nEncIdx == 0)
			{
				int ns = (int) State.nSeqSelStep + (nDelta > 0 ? 1 : -1);
				if (ns < 0) ns = (int) len - 1;
				if (ns >= (int) len) ns = 0;
				State.nSeqSelStep = (unsigned) ns;
				State.nSeqBlock = State.nSeqSelStep / 16u;
				return UIActRedraw;
			}
			unsigned si = (State.nSeqSelStep < len) ? State.nSeqSelStep : 0u;
			TSQStep &st = State.pSeq->GetStep (si);
			if (nEncIdx == 1)
			{
				int nv = (int) st.cOffset + (nDelta > 0 ? 1 : -1);
				if (nv < -24) nv = -24;
				if (nv > 24) nv = 24;
				st.cOffset = (s8) nv;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nEncIdx == 2)
			{
				int nv = (int) st.ucVelocity + nDelta * 2;
				if (nv < 1) nv = 1;
				if (nv > 127) nv = 127;
				st.ucVelocity = (u8) nv;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nEncIdx == 3)
			{
				int pr = st.ucProb ? (int) st.ucProb : 100;
				pr += (nDelta > 0 ? 10 : -10);
				if (pr < 10) pr = 10;
				if (pr > 100) pr = 100;
				st.ucProb = (u8) pr;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nEncIdx == 4)
			{
				if (nDelta > 0) st.ucFlags |= SQ_STEP_ACCENT;
				else            st.ucFlags &= (u8) ~SQ_STEP_ACCENT;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nEncIdx == 5)
			{
				if (nDelta > 0) st.ucFlags |= SQ_STEP_SLIDE;
				else            st.ucFlags &= (u8) ~SQ_STEP_SLIDE;
				st.ucActive = 1;
				return UIActRedraw;
			}
			return UIActNone;
		}
		if (State.nSeqSub == 2 && State.pDrums)
		{
			CDrumEngine &Dr = *State.pDrums;
			unsigned len = Dr.GetLength ();
			if (nEncIdx == 0)
			{
				int ni = (int) State.nDrumSelIns + (nDelta > 0 ? 1 : -1);
				if (ni < 0) ni = (int) DR_NI - 1;
				if (ni >= (int) DR_NI) ni = 0;
				State.nDrumSelIns = (unsigned) ni;
				outByte = (int) State.nDrumSelIns;
				return UIActDrumHit;
			}
			if (nEncIdx == 1)
			{
				int ns = (int) State.nDrumSelStep + (nDelta > 0 ? 1 : -1);
				if (ns < 0) ns = (int) len - 1;
				if (ns >= (int) len) ns = 0;
				State.nDrumSelStep = (unsigned) ns;
				State.nDrumBlock = State.nDrumSelStep / 16u;
				return UIActRedraw;
			}
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			unsigned si  = (State.nDrumSelStep < len) ? State.nDrumSelStep : 0u;
			if (nEncIdx == 2)
			{
				boolean bWant = (nDelta > 0);
				if (Dr.GetStep (ins, si) != bWant) Dr.ToggleStep (ins, si);
				return UIActRedraw;
			}
			if (nEncIdx == 3)
			{
				int a = (int) Dr.GetStepAccent (ins, si) + (nDelta > 0 ? 1 : -1);
				if (a < 0) a = 0;
				if (a > 2) a = 2;
				Dr.SetStepAccent (ins, si, (u8) a);
				return UIActRedraw;
			}
			if (nEncIdx == 4)
			{
				int p = (int) Dr.GetStepProb (ins, si) + (nDelta > 0 ? 10 : -10);
				Dr.SetStepProb (ins, si, (u8) (p < 10 ? 10 : (p > 100 ? 100 : p)));
				return UIActRedraw;
			}
			if (nEncIdx == 5)
			{
				int r = (int) Dr.GetStepRatchet (ins, si) + (nDelta > 0 ? 1 : -1);
				Dr.SetStepRatchet (ins, si, (u8) (r < 1 ? 1 : (r > 4 ? 4 : r)));
				return UIActRedraw;
			}
			return UIActNone;
		}
		if (State.nSeqSub == 3 && State.pDrums)
		{
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			TDrumKitParam &kp = State.pDrums->GetKit ().Ins[ins];
			if (nEncIdx == 0) { int v = (int) kp.ucLev + nDelta * 2;   kp.ucLev   = (u8) (v < 0 ? 0 : (v > 127 ? 127 : v)); return UIActRedraw; }
			if (nEncIdx == 1) { int v = (int) kp.ucTune + (nDelta > 0 ? 1 : -1); kp.ucTune  = (u8) (v < 0 ? 0 : (v > 24 ? 24 : v)); return UIActRedraw; }
			if (nEncIdx == 2) { int v = (int) kp.ucDecay + (nDelta > 0 ? 1 : -1); kp.ucDecay = (u8) (v < 0 ? 0 : (v > 24 ? 24 : v)); return UIActRedraw; }
			if (nEncIdx == 3) { int v = (int) kp.ucAtt + (nDelta > 0 ? 1 : -1); kp.ucAtt   = (u8) (v < 0 ? 0 : (v > 25 ? 25 : v)); return UIActRedraw; }
			if (nEncIdx == 4) { int v = (int) kp.ucTone + (nDelta > 0 ? 1 : -1); kp.ucTone  = (u8) (v < 0 ? 0 : (v > 24 ? 24 : v)); return UIActRedraw; }
			if (nEncIdx == 5) { int v = (int) kp.cPan + nDelta * 2;    kp.cPan    = (s8) (v < -50 ? -50 : (v > 50 ? 50 : v)); return UIActRedraw; }
			return UIActNone;
		}
		if (State.nSeqSub == 4)
		{
			boolean bDrum = (State.nSeqLibMode == 1 && State.pDrums != 0);
			if (nEncIdx == 0)
			{
				if (bDrum) State.pDrums->SetBPM ((unsigned) ((int) State.pDrums->GetBPM () + nDelta));
				else       State.pSeq->SetBPM ((unsigned) ((int) State.pSeq->GetBPM () + nDelta));
				return UIActRedraw;
			}
			if (nEncIdx == 1)
			{
				if (bDrum) State.pDrums->SetDivision (State.pDrums->GetDivision () + (nDelta > 0 ? 1 : 4));
				else       State.pSeq->SetDivision (State.pSeq->GetDivision () + (nDelta > 0 ? 1 : 4));
				return UIActRedraw;
			}
			if (nEncIdx == 2)
			{
				unsigned maxPg = (State.nSeqLibMode == 2) ? 3u : 6u;
				int row = (int) (State.nSeqLibSel % 8u) + (nDelta > 0 ? 1 : -1);
				if (row < 0) row = 7;
				if (row > 7) row = 0;
				State.nSeqLibSel = (State.nSeqLibPage % maxPg) * 8u + (unsigned) row;
				return UIActRedraw;
			}
			if (nEncIdx == 3)
			{
				int maxPg = (State.nSeqLibMode == 2) ? 3 : 6;
				int pg = ((int) (State.nSeqLibPage % (unsigned) maxPg) + (nDelta > 0 ? 1 : -1) + maxPg) % maxPg;
				unsigned row = State.nSeqLibSel % 8u;
				State.nSeqLibPage = (unsigned) pg;
				State.nSeqLibSel = State.nSeqLibPage * 8u + row;
				return UIActRedraw;
			}
			return UIActNone;
		}
		return UIActNone;
	}

	if (State.Page == PageCredits) return UIActNone;

	// PageGlo: [1] BPM, [2] UNISON, [3] DIG LVL, [4] BACKLT, [5] ANGLE, [6] SAVER
	if (nEncIdx == 0 && State.pSeq) { State.pSeq->SetBPM ((unsigned) ((int) State.pSeq->GetBPM () + nDelta)); return UIActRedraw; }
	if (nEncIdx == 1) return UIActUnison;
	if (nEncIdx == 2)
	{
		int nv = (int) State.nOutGainPct + nDelta * 2;
		if (nv < 0) nv = 0;
		if (nv > 100) nv = 100;
		outVal = nv;
		return UIActOutGainSet;
	}
	if (nEncIdx == 3)
	{
		int nv = (int) State.nBacklightPct + nDelta * 2;
		if (nv < 10) nv = 10;
		if (nv > 100) nv = 100;
		outVal = nv;
		return UIActBacklightSet;
	}
	if (nEncIdx == 4) return UIActAngleCompNext;
	return UIActScreenSaver;
}

boolean CEssenceUI::NudgeSelectedKnob (TUIState &State, int nDelta, int &outByte, int &outVal)
{
	int res = HandleStripEncoder (State, (unsigned) (State.nSelectedKnob % 6), nDelta, outByte, outVal);
	return (res == UIActParam);
}

int CEssenceUI::HandleTouchDown (TUIState &State, unsigned nX, unsigned nY, int &outByte, int &outVal)
{
	// Contextual Help popup closes on any tap
	if (State.bHelpOpen)
	{
		State.bHelpOpen = FALSE;
		return UIActRedraw;
	}
	// Persistent top-right circular (?) Help button (x=760..799, y=0..43)
	if (nY < 44 && nX >= 760)
	{
		State.bHelpMode = !State.bHelpMode;
		State.bHelpOpen = FALSE;
		if (State.bHelpMode) State.bMidiLearnMode = FALSE;
		return UIActRedraw;
	}
	// Persistent top-right circular (L) MIDI Learn button (x=726..759, y=0..43)
	if (nY < 44 && nX >= 726)
	{
		State.bMidiLearnMode = !State.bMidiLearnMode;
		State.bHelpMode = FALSE;
		State.bHelpOpen = FALSE;
		if (!State.bMidiLearnMode && State.Modal == ModalMidiLearn) State.Modal = ModalNone;
		return UIActRedraw;
	}
	// Help Mode intercepts EVERY tap on any screen/tab/sub-tab/element
	if (State.bHelpMode)
	{
		HelpResolve (State, nX, nY, State.HelpTitle, sizeof (State.HelpTitle),
			     State.HelpBody, sizeof (State.HelpBody));
		State.bHelpOpen = TRUE;
		return UIActRedraw;
	}

	// Modal confirmation intercepts ALL touches!
	if (State.Modal != ModalNone)
	{
		if (State.Modal == ModalMidiLearn)
		{
			TMidiLearnEntry &e = State.LearnEdit;
			if (nY >= 94 && nY <= 128)
			{
				if (nX >= 288 && nX <= 392)
				{
					State.bLearnArmed = TRUE;
					e.ucCC = 0xFFu;
					State.nLearnLiveCCVal = -1;
					return UIActRedraw;
				}
				if (nX >= 398 && nX <= 504) { e.ucMidiCh = (u8) ((e.ucMidiCh + 1u) % 17u); return UIActRedraw; }
				if (nX >= 510 && nX <= 632)
				{
					boolean bHasPart = (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
							    e.ucTarget == MLT_PART_PAN || e.ucTarget == MLT_PART_MUTE ||
							    e.ucTarget == MLT_PART_SOLO || e.ucTarget == MLT_LIVE_CUT);
					if (bHasPart) { e.ucPart = (u8) ((e.ucPart + 1u) % 5u); return UIActRedraw; }
				}
				if (nX >= 638 && nX <= 714) { e.sUserMin = e.sSysMin; e.sUserMax = e.sSysMax; return UIActRedraw; }
			}
			// MIN row (y = 214..246)
			if (nY >= 214 && nY <= 246)
			{
				if (nX >= 146 && nX <= 184) { if (e.sUserMin > e.sSysMin) e.sUserMin--; return UIActRedraw; }
				if (nX >= 604 && nX <= 642) { if (e.sUserMin < e.sUserMax) e.sUserMin++; return UIActRedraw; }
				if (nX >= 192 && nX <= 596)
				{
					State.nLearnDragSlider = 0;
					int span = (int) e.sSysMax - (int) e.sSysMin;
					int nv = (int) e.sSysMin + (((int) nX - 192) * span) / 404;
					if (nv < (int) e.sSysMin) nv = (int) e.sSysMin;
					if (nv > (int) e.sUserMax) nv = (int) e.sUserMax;
					e.sUserMin = (s16) nv;
					return UIActRedraw;
				}
			}
			// MAX row (y = 256..288)
			if (nY >= 256 && nY <= 288)
			{
				if (nX >= 146 && nX <= 184) { if (e.sUserMax > e.sUserMin) e.sUserMax--; return UIActRedraw; }
				if (nX >= 604 && nX <= 642) { if (e.sUserMax < e.sSysMax) e.sUserMax++; return UIActRedraw; }
				if (nX >= 192 && nX <= 596)
				{
					State.nLearnDragSlider = 1;
					int span = (int) e.sSysMax - (int) e.sSysMin;
					int nv = (int) e.sSysMin + (((int) nX - 192) * span) / 404;
					if (nv < (int) e.sUserMin) nv = (int) e.sUserMin;
					if (nv > (int) e.sSysMax) nv = (int) e.sSysMax;
					e.sUserMax = (s16) nv;
					return UIActRedraw;
				}
			}
			// Footer: CANCEL | ON/OFF | UNMAP | SAVE
			if (nY >= 308 && nY <= 348)
			{
				if (nX >= 86 && nX <= 226)  return UIActModalCancel;
				if (nX >= 238 && nX <= 378) { e.ucDisabled ^= 1u; return UIActRedraw; }
				if (nX >= 390 && nX <= 530 && State.nLearnEditIdx >= 0) return UIActMidiLearnUnmap;
				if (nX >= 542 && nX <= 714 && e.ucCC <= 127u) return UIActMidiLearnSave;
			}
			return UIActNone;
		}
			if (State.Modal == ModalKeyRange)
		{
			// Swipe area across 88-key piano keyboard (x=10..790, y=156..300)
			if (nY >= 146 && nY <= 306 && nX >= 6 && nX <= 794)
			{
				u8 note = PianoHitTest (nX, nY);
				State.ucKeyDragAnchor = note;
				State.ucKeyRangeLo = note;
				State.ucKeyRangeHi = note;
				State.bKeyDragging = TRUE;
				return UIActRedraw;
			}
			// Bottom buttons
			if (nY >= 322 && nY <= 366)
			{
				if (nX >= 16 && nX <= 134)  { State.ucKeyRangeLo = 21; State.ucKeyRangeHi = 108; return UIActRedraw; }
				if (nX >= 144 && nX <= 262) { State.ucKeyRangeLo = 21; State.ucKeyRangeHi = 59;  return UIActRedraw; }
				if (nX >= 272 && nX <= 390) { State.ucKeyRangeLo = 60; State.ucKeyRangeHi = 108; return UIActRedraw; }
				if (nX >= 526 && nX <= 650) { State.bKeyDragging = FALSE; return UIActModalCancel; }
				if (nX >= 660 && nX <= 784)
				{
					State.bKeyDragging = FALSE;
					outByte = (int) (State.nKeyRangePart & 3);
					outVal = ((int) State.ucKeyRangeLo << 8) | (int) State.ucKeyRangeHi;
					return UIActKeyRangeApply;
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalRename)
		{
			const char *const rows[4] = { s_KbdRow0, s_KbdRow1, s_KbdRow2, s_KbdRow3 };
			const int kw = 64, kh = 44, kg = 4, rx0 = 60;
			for (int r = 0; r < 4; r++)
			{
				int ry = 148 + r * (kh + kg);
				if ((int) nY >= ry && (int) nY < ry + kh)
				{
					for (int c = 0; c < 10; c++)
					{
						int kx = rx0 + c * (kw + kg);
						if ((int) nX >= kx && (int) nX < kx + kw)
						{
							size_t len = StrLenU (State.RenameBuf);
							if (len < State.nRenameMaxLen && len + 1 < sizeof (State.RenameBuf))
							{
								char ch = rows[r][c];
								if (!State.bRenameShift && ch >= 'A' && ch <= 'Z') ch = (char) (ch + 32);
								State.RenameBuf[len] = ch;
								State.RenameBuf[len + 1] = 0;
							}
							return UIActRedraw;
						}
					}
				}
			}
			int by = 148 + 4 * (kh + kg) + 6;
			if ((int) nY >= by && (int) nY <= by + 44)
			{
				if (nX >= 60 && nX <= 156)  { State.bRenameShift = !State.bRenameShift; return UIActRedraw; }
				if (nX >= 164 && nX <= 348)
				{
					size_t len = StrLenU (State.RenameBuf);
					if (len < State.nRenameMaxLen && len + 1 < sizeof (State.RenameBuf))
					{
						State.RenameBuf[len] = ' ';
						State.RenameBuf[len + 1] = 0;
					}
					return UIActRedraw;
				}
				if (nX >= 356 && nX <= 448)
				{
					size_t len = StrLenU (State.RenameBuf);
					if (len > 0) State.RenameBuf[len - 1] = 0;
					return UIActRedraw;
				}
				if (nX >= 456 && nX <= 536) { State.RenameBuf[0] = 0; return UIActRedraw; }
				if (nX >= 544 && nX <= 638) return UIActModalCancel;
				if (nX >= 646 && nX <= 740) return UIActRenameApply;
			}
			return UIActNone;
		}
		if (State.Modal == ModalPatchPicker)
		{
			// Bank selector & pagination
			if (nY >= 48 && nY <= 80)
			{
				if (nX >= 268 && nX <= 308) { State.nPickBank = (State.nPickBank + 25u) % 26u; return UIActRedraw; }
				if (nX >= 412 && nX <= 452) { State.nPickBank = (State.nPickBank + 1u) % 26u;  return UIActRedraw; }
				if (nX >= 480 && nX <= 566)
				{
					State.nPickTop = (State.nPickTop >= 16u) ? (State.nPickTop - 16u) : 0u;
					return UIActRedraw;
				}
				if (nX >= 654 && nX <= 752)
				{
					State.nPickTop = (State.nPickTop + 16u <= 112u) ? (State.nPickTop + 16u) : 112u;
					return UIActRedraw;
				}
			}
			// 2x8 patch grid
			unsigned top = State.nPickTop & 112u;
			for (unsigned i = 0; i < 16; i++)
			{
				unsigned col = i / 8u;
				unsigned row = i % 8u;
				unsigned px = 46 + col * 360;
				unsigned py = 96 + row * 34;
				if (nX >= px && nX <= px + 348 && nY >= py && nY <= py + 30)
				{
					State.nPickIdx = top + i;
					outByte = (int) (State.nPickPart & 3u);
					outVal = ((int) (State.nPickBank % 26u) << 8) | (int) (State.nPickIdx & 127u);
					return UIActPerfPickPatchApply;
				}
			}
			// Bottom buttons: CANCEL or CLOSE (keep modal's currently loaded patch)
			if (nY >= 380 && nY <= 424)
			{
				if (nX >= 46 && nX <= 226) return UIActModalCancel;
				if (nX >= 554 && nX <= 754) return UIActModalCancel;
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickCh)
		{
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			if (nY >= 86 && nY <= 132 && nX >= 48 && nX <= 752)
			{
				outByte = (int) (State.nActivePart & 3u);
				outVal = 0;
				State.Modal = ModalNone;
				return UIActPerfChSet;
			}
			for (unsigned i = 0; i < 16; i++)
			{
				unsigned bx = 48 + (i & 3u) * 180;
				unsigned by = 148 + (i >> 2u) * 56;
				if (nX >= bx && nX <= bx + 164 && nY >= by && nY <= by + 44)
				{
					outByte = (int) (State.nActivePart & 3u);
					outVal = (int) (i + 1);
					State.Modal = ModalNone;
					return UIActPerfChSet;
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickOut)
		{
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			if (nY >= 160 && nY <= 270)
			{
				for (unsigned i = 0; i < 4; i++)
				{
					unsigned bx = 48 + i * 180;
					if (nX >= bx && nX <= bx + 164)
					{
						outByte = (int) (State.nActivePart & 3u);
						outVal = (int) i;
						State.Modal = ModalNone;
						return UIActPerfOutSet;
					}
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickTr)
		{
			unsigned p = State.nActivePart & 3u;
			int tr = (int) State.Parts[p].cTranspose;
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			static const int s_Oct[5] = { -24, -12, 0, 12, 24 };
			if (nY >= 166 && nY <= 214)
			{
				for (unsigned i = 0; i < 5; i++)
				{
					unsigned bx = 60 + i * 140;
					if (nX >= bx && nX <= bx + 120)
					{
						outByte = (int) p; outVal = s_Oct[i];
						return UIActPerfTrSet;
					}
				}
			}
			if (nY >= 238 && nY <= 290 && nX >= 56 && nX <= 744)
			{
				int nv = -24 + (((int) nX - 60) * 48) / 680;
				if (nv < -24) nv = -24;
				if (nv > 24) nv = 24;
				outByte = (int) p; outVal = nv;
				return UIActPerfTrSet;
			}
			if (nY >= 302 && nY <= 352)
			{
				if (nX >= 60 && nX <= 260)  { outByte = (int) p; outVal = (tr > -24 ? tr - 1 : -24); return UIActPerfTrSet; }
				if (nX >= 540 && nX <= 740) { outByte = (int) p; outVal = (tr < 24  ? tr + 1 : 24);  return UIActPerfTrSet; }
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickPan)
		{
			unsigned p = State.nActivePart & 3u;
			int pan = (int) State.Parts[p].ucPan;
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			static const int s_Pans[5] = { 0, 32, 64, 96, 127 };
			if (nY >= 166 && nY <= 214)
			{
				for (unsigned i = 0; i < 5; i++)
				{
					unsigned bx = 60 + i * 140;
					if (nX >= bx && nX <= bx + 120)
					{
						outByte = (int) p; outVal = s_Pans[i];
						return UIActPerfPanSet;
					}
				}
			}
			if (nY >= 238 && nY <= 290 && nX >= 56 && nX <= 744)
			{
				int nv = (((int) nX - 60) * 127) / 680;
				if (nv < 0) nv = 0;
				if (nv > 127) nv = 127;
				outByte = (int) p; outVal = nv;
				return UIActPerfPanSet;
			}
			if (nY >= 302 && nY <= 352)
			{
				if (nX >= 60 && nX <= 260)  { outByte = (int) p; outVal = (pan > 0 ? pan - 1 : 0);     return UIActPerfPanSet; }
				if (nX >= 540 && nX <= 740) { outByte = (int) p; outVal = (pan < 127 ? pan + 1 : 127); return UIActPerfPanSet; }
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickModSrc)
		{
			unsigned slot = State.nQuickModSlot % 9u;
			u8 byte = s_ModSlots[slot].ucSrc;
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			for (unsigned i = 0; i < 23; i++)
			{
				unsigned bx = 48 + (i & 3u) * 180;
				unsigned by = 80 + (i >> 2u) * 48;
				if (nX >= bx && nX <= bx + 164 && nY >= by && nY <= by + 38)
				{
					State.Patch[byte] = (u8) i;
					outByte = (int) byte; outVal = (int) i;
					State.Modal = ModalNone;
					return UIActParam;
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalPickModDst)
		{
			unsigned slot = State.nQuickModSlot % 9u;
			u8 byte = s_ModSlots[slot].ucDst;
			unsigned top = (State.nModDstTop / 24u) * 24u;
			if (top > 96u) top = 96u;
			if (nY >= 384 && nY <= 430)
			{
				if (nX >= 48 && nX <= 188)  { State.nModDstTop = (top >= 24u) ? top - 24u : 0u; return UIActRedraw; }
				if (nX >= 200 && nX <= 340) { State.nModDstTop = (top + 24u <= 96u) ? top + 24u : 96u; return UIActRedraw; }
				if (nX >= 352 && nX <= 492) { State.Patch[byte] = 0; outByte = (int) byte; outVal = 0; State.Modal = ModalNone; return UIActParam; }
				if (nX >= 572 && nX <= 752) return UIActModalCancel;
			}
			for (unsigned i = 0; i < 24; i++)
			{
				unsigned d = top + i;
				if (d > 119u) break;
				unsigned bx = 48 + (i & 3u) * 180;
				unsigned by = 80 + (i >> 2u) * 48;
				if (nX >= bx && nX <= bx + 164 && nY >= by && nY <= by + 38)
				{
					State.Patch[byte] = (u8) d;
					outByte = (int) byte; outVal = (int) d;
					State.Modal = ModalNone;
					return UIActParam;
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalSeqStep && State.pSeq)
		{
			unsigned idx = State.nSeqEditStep & 63u;
			TSQStep &st = State.pSeq->GetStep (idx);
			if (nY >= 384 && nY <= 430)
			{
				if (nX >= 48 && nX <= 228)   { st.ucActive = !st.ucActive; return UIActRedraw; }
				if (nX >= 572 && nX <= 752)  return UIActModalCancel;
			}
			// Volume slider drag
			if (nY >= 90 && nY <= 126 && nX >= 56 && nX <= 744)
			{
				State.nSeqDragSlider = 0;
				int nv = 1 + (((int) nX - 60) * 126) / 680;
				if (nv < 1) nv = 1;
				if (nv > 127) nv = 127;
				st.ucVelocity = (u8) nv;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nY >= 128 && nY <= 160)
			{
				if (nX >= 60 && nX <= 170)  { int nv = (int) st.ucVelocity - 1; if (nv < 1) nv = 1; st.ucVelocity = (u8) nv; st.ucActive = 1; return UIActRedraw; }
				if (nX >= 630 && nX <= 740) { int nv = (int) st.ucVelocity + 1; if (nv > 127) nv = 127; st.ucVelocity = (u8) nv; st.ucActive = 1; return UIActRedraw; }
			}
			// Note offset slider drag (-24..+24)
			if (nY >= 190 && nY <= 226 && nX >= 56 && nX <= 744)
			{
				State.nSeqDragSlider = 1;
				int nv = -24 + (((int) nX - 60) * 48) / 680;
				if (nv < -24) nv = -24;
				if (nv > 24) nv = 24;
				st.cOffset = (s8) nv;
				st.ucActive = 1;
				return UIActRedraw;
			}
			if (nY >= 228 && nY <= 260)
			{
				if (nX >= 60 && nX <= 170)  { int nv = (int) st.cOffset - 1; if (nv < -24) nv = -24; st.cOffset = (s8) nv; st.ucActive = 1; return UIActRedraw; }
				if (nX >= 345 && nX <= 455) { st.cOffset = 0; st.ucActive = 1; return UIActRedraw; }
				if (nX >= 630 && nX <= 740) { int nv = (int) st.cOffset + 1; if (nv > 24) nv = 24; st.cOffset = (s8) nv; st.ucActive = 1; return UIActRedraw; }
			}
			// Expression flags row
			if (nY >= 276 && nY <= 312)
			{
				if (nX >= 60 && nX <= 272)  { st.ucFlags ^= SQ_STEP_ACCENT; st.ucActive = 1; return UIActRedraw; }
				if (nX >= 294 && nX <= 506) { st.ucFlags ^= SQ_STEP_TIE; st.ucActive = 1; return UIActRedraw; }
				if (nX >= 528 && nX <= 740) { st.ucFlags ^= SQ_STEP_SLIDE; st.ucActive = 1; return UIActRedraw; }
			}
			// Expression numeric row (cycle tap)
			if (nY >= 324 && nY <= 360)
			{
				if (nX >= 60 && nX <= 188)
				{
					unsigned g = st.ucLength ? (unsigned) st.ucLength : 4u;
					static const u8 s_Gates[6] = { 2, 4, 6, 8, 12, 16 };
					unsigned nxt = s_Gates[0];
					for (unsigned k = 0; k < 6; k++) { if (s_Gates[k] > g) { nxt = s_Gates[k]; break; } }
					st.ucLength = (u8) nxt;
					st.ucActive = 1;
					return UIActRedraw;
				}
				if (nX >= 196 && nX <= 328)
				{
					unsigned p = st.ucProb ? (unsigned) st.ucProb : 100u;
					p = (p <= 25) ? 100u : (p - 25u);
					st.ucProb = (u8) p;
					st.ucActive = 1;
					return UIActRedraw;
				}
				if (nX >= 336 && nX <= 468)
				{
					unsigned r = (st.ucRatchet >= 1u && st.ucRatchet <= 4u) ? (unsigned) st.ucRatchet : 1u;
					st.ucRatchet = (u8) ((r % 4u) + 1u);
					st.ucActive = 1;
					return UIActRedraw;
				}
				if (nX >= 476 && nX <= 604)
				{
					st.ucRatchVel = (u8) ((st.ucRatchVel + 1u) % 3u);
					st.ucActive = 1;
					return UIActRedraw;
				}
				if (nX >= 612 && nX <= 740)
				{
					st.ucRatchSpread = (u8) ((st.ucRatchSpread + 1u) % 3u);
					st.ucActive = 1;
					return UIActRedraw;
				}
			}
			return UIActNone;
		}
		if (State.Modal == ModalDrumStep && State.pDrums)
		{
			CDrumEngine &Dr = *State.pDrums;
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			unsigned si  = (State.nDrumSelStep < Dr.GetLength ()) ? State.nDrumSelStep : 0u;
			if (nY >= 132 && nY <= 186)
			{
				if (nX >= 76 && nX <= 276)  { Dr.ToggleStep (ins, si); return UIActRedraw; }
				if (nX >= 300 && nX <= 500) { Dr.SetStepAccent (ins, si, (u8) ((Dr.GetStepAccent (ins, si) + 1u) % 3u)); return UIActRedraw; }
				if (nX >= 524 && nX <= 724)
				{
					unsigned p = Dr.GetStepProb (ins, si);
					p = (p <= 20) ? 100u : (p - 20u);
					Dr.SetStepProb (ins, si, (u8) p);
					return UIActRedraw;
				}
			}
			if (nY >= 218 && nY <= 272)
			{
				if (nX >= 76 && nX <= 276)  { Dr.SetStepRatchet (ins, si, (u8) ((Dr.GetStepRatchet (ins, si) % 4u) + 1u)); return UIActRedraw; }
				if (nX >= 300 && nX <= 500) { Dr.SetStepRatchVel (ins, si, (u8) ((Dr.GetStepRatchVel (ins, si) + 1u) % 3u)); return UIActRedraw; }
				if (nX >= 524 && nX <= 724) { Dr.SetStepRatchSpread (ins, si, (u8) ((Dr.GetStepRatchSpread (ins, si) + 1u) % 3u)); return UIActRedraw; }
			}
			if (nY >= 330 && nY <= 378)
			{
				if (nX >= 76 && nX <= 256)  { outByte = (int) ins; return UIActDrumHit; }
				if (nX >= 544 && nX <= 724) return UIActModalCancel;
			}
			return UIActNone;
		}
		if (State.Modal == ModalSongRow && State.pSong)
		{
			TSong &sg = State.pSong->GetSong ();
			unsigned ri = (State.nSongSelRow < sg.ucRowCount) ? State.nSongSelRow : 0u;
			TSongRow &rw = sg.Rows[ri];

			// 5 pattern rows (P1..P4, DRM): first tap selects part, second cycles within active bank (P/U1/U2)
			auto StepBank = [&](s8 &pat, int dir)
			{
				int base = (int) (State.nSongModalBank % 3u) * 16;
				if (pat < base || pat >= base + 16)
				{
					pat = (s8) (dir > 0 ? base : base + 15);
					return;
				}
				int np = (int) pat + dir;
				if (np < base) pat = -1;
				else if (np >= base + 16) pat = -1;
				else pat = (s8) np;
			};
			for (unsigned p = 0; p < 5; p++)
			{
				int ry = 74 + (int) p * 44;
				if ((int) nY >= ry && (int) nY <= ry + 34)
				{
					s8 &pat = State.bSongModalFill ? ((p == 4) ? rw.cFillDrum : rw.cFillMel[p]) : ((p == 4) ? rw.cDrumPat : rw.cMelPat[p]);
					if (nX >= 108 && nX <= 150) { State.nSongModalPart = p; StepBank (pat, -1); return UIActRedraw; }
					if (nX >= 526 && nX <= 568) { State.nSongModalPart = p; StepBank (pat, 1); return UIActRedraw; }
					if (nX >= 158 && nX <= 518)
					{
						if (State.nSongModalPart != p)
						{
							State.nSongModalPart = p;
						}
						else
						{
							if (pat >= 0 && pat < 48) State.nSongModalBank = (unsigned) pat / 16u;
							State.Modal = ModalSongPatPicker;
						}
						return UIActRedraw;
					}
					if (!State.bSongModalFill && nX >= 582 && nX <= 730) { State.nSongModalPart = p; rw.ucMuteMask ^= (u8) (1u << p); return UIActRedraw; }
				}
			}
			// Bottom row params
			if (nY >= 308 && nY <= 350)
			{
				if (nX >= 48 && nX <= 210)  { rw.ucBlock = (u8) ((rw.ucBlock + 1u) % 5u); return UIActRedraw; }
				if (nX >= 220 && nX <= 382) { rw.ucReps = (u8) ((rw.ucReps + 1u) % 17u); return UIActRedraw; }
				if (nX >= 392 && nX <= 554) { int t = (int) rw.cTranspose + 1; rw.cTranspose = (s8) (t > 12 ? -12 : t); return UIActRedraw; }
				if (nX >= 564 && nX <= 730) { rw.ucBPM = (rw.ucBPM == 0) ? 120 : ((rw.ucBPM >= 165) ? 0 : (u8) (rw.ucBPM + 10)); return UIActRedraw; }
			}
			// Quick bank jump buttons: PRESET | U1 | U2 + Close
			if (nY >= 384 && nY <= 430)
			{
				if (nX >= 48 && nX <= 168)  { State.nSongModalBank = 0; return UIActRedraw; }
				if (nX >= 176 && nX <= 296) { State.nSongModalBank = 1; return UIActRedraw; }
				if (nX >= 304 && nX <= 424) { State.nSongModalBank = 2; return UIActRedraw; }
				if (nX >= 434 && nX <= 542) { State.bSongModalFill = !State.bSongModalFill; return UIActRedraw; }
				if (nX >= 550 && nX <= 730) return UIActModalCancel;
			}
			return UIActNone;
		}
		if (State.Modal == ModalSongPatPicker && State.pSong)
		{
			TSong &sg = State.pSong->GetSong ();
			unsigned ri = (State.nSongSelRow < sg.ucRowCount) ? State.nSongSelRow : 0u;
			TSongRow &rw = sg.Rows[ri];
			unsigned selP = State.nSongModalPart % 5u;
			s8 &pat = State.bSongModalFill ? ((selP == 4) ? rw.cFillDrum : rw.cFillMel[selP]) : ((selP == 4) ? rw.cDrumPat : rw.cMelPat[selP]);
			int base = (int) (State.nSongModalBank % 3u) * 16;

			// Bank selector pills + OFF
			if (nY >= 72 && nY <= 108)
			{
				if (nX >= 48  && nX <= 198) { State.nSongModalBank = 0; return UIActRedraw; }
				if (nX >= 208 && nX <= 358) { State.nSongModalBank = 1; return UIActRedraw; }
				if (nX >= 368 && nX <= 518) { State.nSongModalBank = 2; return UIActRedraw; }
				if (nX >= 550 && nX <= 752) { pat = -1; State.Modal = ModalSongRow; return UIActRedraw; }
			}
			// 2x8 list of all 16 pattern slots in active bank
			for (int i = 0; i < 16; i++)
			{
				int col = i / 8;
				int row = i % 8;
				int bx = (col == 0) ? 48 : 408;
				int by = 118 + row * 32;
				if ((int) nX >= bx && (int) nX <= bx + 344 && (int) nY >= by && (int) nY <= by + 28)
				{
					pat = (s8) (base + i);
					State.Modal = ModalSongRow;
					return UIActRedraw;
				}
			}
			// Close -> back to ModalSongRow
			if (nY >= 384 && nY <= 430 && nX >= 550 && nX <= 752)
			{
				State.Modal = ModalSongRow;
				return UIActRedraw;
			}
			return UIActNone;
		}
		if (State.Modal == ModalSeqTiming && State.pSeq)
		{
			boolean bDrum = (State.nSeqTimingTarget == 1 && State.pDrums != 0);
			auto SetBothBPM = [&](int bpm)
			{
				if (bpm < 40) bpm = 40;
				if (bpm > 240) bpm = 240;
				State.pSeq->SetBPM ((unsigned) bpm);
				if (State.pDrums) State.pDrums->SetBPM ((unsigned) bpm);
				State.nBPM = (unsigned) bpm;
			};
			// BPM slider drag (40..240)
			if (nY >= 92 && nY <= 130 && nX >= 56 && nX <= 744)
			{
				State.bSeqTimingDragBPM = TRUE;
				int bpm = 40 + (((int) nX - 60) * 200) / 680;
				SetBothBPM (bpm);
				return UIActRedraw;
			}
			// BPM buttons & presets
			if (nY >= 134 && nY <= 166)
			{
				int cur = (int) (bDrum ? State.pDrums->GetBPM () : State.pSeq->GetBPM ());
				if (nX >= 60 && nX <= 132)  { SetBothBPM (cur - 5); return UIActRedraw; }
				if (nX >= 140 && nX <= 212) { SetBothBPM (cur - 1); return UIActRedraw; }
				if (nX >= 588 && nX <= 660) { SetBothBPM (cur + 1); return UIActRedraw; }
				if (nX >= 668 && nX <= 740) { SetBothBPM (cur + 5); return UIActRedraw; }
				static const unsigned s_BpmPre[5] = { 90, 118, 126, 138, 165 };
				for (unsigned i = 0; i < 5; i++)
				{
					unsigned bx = 224 + i * 70;
					if (nX >= bx && nX <= bx + 62) { SetBothBPM ((int) s_BpmPre[i]); return UIActRedraw; }
				}
			}
			// DIV quick buttons
			if (nY >= 204 && nY <= 244)
			{
				for (unsigned d = 0; d < 5; d++)
				{
					unsigned bx = 60 + d * 138;
					if (nX >= bx && nX <= bx + 128)
					{
						if (bDrum) State.pDrums->SetDivision (d);
						else       State.pSeq->SetDivision (d);
						return UIActRedraw;
					}
				}
			}
			// LENGTH quick buttons
			if (nY >= 282 && nY <= 320)
			{
				static const unsigned s_LenPre[8] = { 4, 8, 12, 16, 24, 32, 48, 64 };
				for (unsigned i = 0; i < 8; i++)
				{
					unsigned bx = 60 + i * 86;
					if (nX >= bx && nX <= bx + 78)
					{
						if (bDrum) State.pDrums->SetLength (s_LenPre[i]);
						else       State.pSeq->SetLength (s_LenPre[i]);
						return UIActRedraw;
					}
				}
			}
			if (nY >= 330 && nY <= 364)
			{
				int cur = (int) (bDrum ? State.pDrums->GetLength () : State.pSeq->GetLength ());
				if (nX >= 60 && nX <= 180)
				{
					if (bDrum) State.pDrums->SetLength ((unsigned) (cur > 1 ? cur - 1 : 1));
					else       State.pSeq->SetLength ((unsigned) (cur > 1 ? cur - 1 : 1));
					return UIActRedraw;
				}
				if (nX >= 190 && nX <= 310)
				{
					if (bDrum) State.pDrums->SetLength ((unsigned) (cur < 64 ? cur + 1 : 64));
					else       State.pSeq->SetLength ((unsigned) (cur < 64 ? cur + 1 : 64));
					return UIActRedraw;
				}
			}
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			return UIActNone;
		}
		if (State.Modal == ModalPickModAmt)
		{
			unsigned slot = State.nQuickModSlot % 9u;
			u8 byte = s_ModSlots[slot].ucAmt;
			int raw = (int) State.Patch[byte];
			if (nY >= 384 && nY <= 430 && nX >= 572 && nX <= 752) return UIActModalCancel;
			static const int s_Amts[5] = { 0, 32, 64, 96, 127 };
			if (nY >= 166 && nY <= 214)
			{
				for (unsigned i = 0; i < 5; i++)
				{
					unsigned bx = 60 + i * 140;
					if (nX >= bx && nX <= bx + 120)
					{
						State.Patch[byte] = (u8) s_Amts[i];
						outByte = (int) byte; outVal = s_Amts[i];
						return UIActParam;
					}
				}
			}
			if (nY >= 238 && nY <= 290 && nX >= 56 && nX <= 744)
			{
				State.nDragBarByte = (int) byte;
				State.nDragBarX = 60; State.nDragBarW = 680;
				State.nDragBarMin = 0; State.nDragBarMax = 127;
				int nv = (((int) nX - 60) * 127) / 680;
				if (nv < 0) nv = 0;
				if (nv > 127) nv = 127;
				State.Patch[byte] = (u8) nv;
				outByte = (int) byte; outVal = nv;
				return UIActParam;
			}
			if (nY >= 302 && nY <= 352)
			{
				if (nX >= 60 && nX <= 260)  { int nv = (raw > 0 ? raw - 1 : 0);     State.Patch[byte] = (u8) nv; outByte = (int) byte; outVal = nv; return UIActParam; }
				if (nX >= 540 && nX <= 740) { int nv = (raw < 127 ? raw + 1 : 127); State.Patch[byte] = (u8) nv; outByte = (int) byte; outVal = nv; return UIActParam; }
			}
			return UIActNone;
		}
		if (State.Modal == ModalBootSync)
		{
			if (nY >= 244 && nY <= 300)
			{
				if (nX >= 128 && nX <= 468) return UIActDACSync;
				if (nX >= 488 && nX <= 672) return UIActModalConfirm;
			}
			return UIActNone;
		}
		if (State.Modal == ModalCopyScope)
		{
			if (nY >= 242 && nY <= 290)
			{
				if (nX >= 152 && nX <= 328) return UIActCopySingle;
				if (nX >= 340 && nX <= 516) return UIActCopyAll;
				if (nX >= 528 && nX <= 648) return UIActModalCancel;
			}
			return UIActNone;
		}
		if (nY >= 246 && nY <= 292)
		{
			if (nX >= 198 && nX <= 384) return UIActModalCancel;
			if (nX >= 416 && nX <= 602) return UIActModalConfirm;
		}
		return UIActNone;
	}

	// Header: tap patch name -> open Bank + Patch Picker modal; PART 1..4 selector
	if (nY <= 42)
	{
		if (State.Page != PageGlo && State.Page != PageCredits && nX >= 86 && nX <= 314)
		{
			unsigned p = State.nActivePart & 3u;
			State.nPickPart = p;
			State.nPickBank = State.Parts[p].nBank % 26u;
			State.nPickIdx  = State.Parts[p].nPatchIdx & 127u;
			State.nPickTop  = (State.nPickIdx / 16u) * 16u;
			State.Modal = ModalPatchPicker;
			outByte = (int) p;
			return UIActPerfPickOpen;
		}
		boolean bHideParts = (State.Page == PageGlo || State.Page == PageCredits ||
				      (State.Page == PageSeq && (State.nSeqSub == 2 || State.nSeqSub == 3)));
		if (!bHideParts)
		{
			for (unsigned p = 0; p < 4; p++)
			{
				unsigned px = 318 + p * 76;
				if (nX >= px && nX <= px + 72)
				{
					outByte = (int) p;
					return UIActPerfSelect;
				}
			}
		}
		else if (State.Page == PageGlo)
		{
			if (nX >= 242 && nX <= 314) { State.nGloSub = 0; return UIActRedraw; }
			if (nX >= 318 && nX <= 390) { State.nGloSub = 1; return UIActRedraw; }
			if (nX >= 394 && nX <= 466) { State.nGloSub = 3; return UIActRedraw; }
			if (nX >= 470 && nX <= 542) { State.nGloSub = 2; return UIActRedraw; }
			if (nX >= 546 && nX <= 618) { State.nGloSub = 4; return UIActRedraw; }
		}
		return UIActNone;
	}

	// MIDI Learn Mode intercepts taps on learnable workspace/strip controls!
	// Header (nY < 44) and bottom nav bar (nY >= 434) remain free for navigation.
	if (State.bMidiLearnMode && nY >= 44 && nY < 434 && !(State.Page == PageGlo && State.nGloSub == 4 && nY < 374))
	{
		TMidiLearnEntry entry;
		if (ResolveLearnTouch (State, nX, nY, entry))
		{
			int existing = -1;
			if (State.pLearnActive)
			{
				existing = MidiLearnFindTarget (*State.pLearnActive, entry.ucTarget, entry.ucParam, entry.ucPart);
				if (existing < 0)
				{
					boolean bPartScoped = (entry.ucTarget == MLT_SYNTH_PARAM || entry.ucTarget == MLT_PART_VOL ||
							       entry.ucTarget == MLT_PART_PAN    || entry.ucTarget == MLT_PART_MUTE ||
							       entry.ucTarget == MLT_PART_SOLO   || entry.ucTarget == MLT_LIVE_CUT);
					if (bPartScoped)
					{
						u8 activePt = (u8) ((State.nActivePart & 3u) + 1u);
						if (entry.ucPart == 0u)
							existing = MidiLearnFindTarget (*State.pLearnActive, entry.ucTarget, entry.ucParam, activePt);
						else if (entry.ucPart == activePt)
							existing = MidiLearnFindTarget (*State.pLearnActive, entry.ucTarget, entry.ucParam, 0u);
					}
				}
			}
			if (existing >= 0)
			{
				State.LearnEdit = State.pLearnActive->Entries[existing];
				State.nLearnEditIdx = existing;
				State.bLearnArmed = FALSE;
			}
			else
			{
				State.LearnEdit = entry;
				State.nLearnEditIdx = -1;
				State.bLearnArmed = TRUE;
			}
			State.nLearnLiveCCVal = -1;
			State.nLearnLiveMapped = (int) State.LearnEdit.sUserMin;
			State.nLearnDragSlider = -1;
			State.Modal = ModalMidiLearn;
			return UIActRedraw;
		}
		// Let in-page sub-tab bars (y=44..82) navigate freely during Learn Mode
		boolean bSubBar = (nY <= 82 && (State.Page == PageOsc || State.Page == PageFilt ||
						State.Page == PageLfo || State.Page == PageArp ||
						State.Page == PageSeq || (State.Page == PageGlo && State.nGloSub == 4)));
		if (!bSubBar)
		{
			return UIActMidiLearnHint;
		}
	}

	// Bottom navigation bar (15 tabs; re-tapping active tab cycles its sub-tabs)
	if (nY >= 434)
	{
		for (unsigned i = 0; i < PageCount; i++)
		{
			unsigned tx = 10 + i * 52;
			if (nX >= tx && nX <= tx + 50)
			{
				TUIPage target = (TUIPage) i;
				if (State.Page == target)
				{
					switch (target)
					{
					case PageOsc:  State.nOscSub  = (State.nOscSub  + 1u) % 3u; break;
					case PageFilt: State.nFiltSub = (State.nFiltSub + 1u) % 2u; break;
					case PageLfo:  State.nLfoSub  = (State.nLfoSub  + 1u) % 3u; break;
					case PageArp:  State.nArpSub  = (State.nArpSub  + 1u) % 3u; break;
					case PageSeq:
						// Cycle: SONG(0) -> SEQ(1) -> DRUM(2) -> KIT(3) -> LIB MEL(4/0) -> LIB DRM(4/1) -> LIB SONG(4/2) -> SONG(0)
						if (State.nSeqSub < 4u)
						{
							State.nSeqSub++;
							if (State.nSeqSub == 4u) { State.nSeqLibMode = 0u; State.nSeqLibPage = 0u; State.nSeqLibSel = 0u; }
						}
						else
						{
							if (State.nSeqLibMode < 2u)
							{
								State.nSeqLibMode++;
								State.nSeqLibPage = 0u;
								State.nSeqLibSel = 0u;
							}
							else
							{
								State.nSeqSub = 0u;
								State.nSeqLibMode = 0u;
								if (State.pSong && State.pSong->IsPlaying ())
								{
									unsigned cr = State.pSong->GetCurrentRow ();
									if (cr < State.nSongTopRow) State.nSongTopRow = cr;
									else if (cr >= State.nSongTopRow + 5u) State.nSongTopRow = cr - 4u;
								}
							}
						}
						break;
					case PageGlo:
						// Follow visual order: GLOBAL(0) -> MICRO(1) -> VEL(3) -> MIDI(2) -> LEARN(4) -> GLOBAL(0)
						if (State.nGloSub == 0u)      State.nGloSub = 1u;
						else if (State.nGloSub == 1u) State.nGloSub = 3u;
						else if (State.nGloSub == 3u) State.nGloSub = 2u;
						else if (State.nGloSub == 2u) State.nGloSub = 4u;
						else                          State.nGloSub = 0u;
						break;
					default:
						break;
					}
				}
				else
				{
					State.Page = target;
				}
				State.nSelectedKnob = 0;
				State.nDragKnob = -1;
				State.bPerfEnc6IsTR = FALSE;
				return UIActRedraw;
			}
		}
		return UIActNone;
	}

	// Contextual 6-encoder strip [1]..[6] (touch-to-zero on LIVE; direct bar drag elsewhere!)
	if (nY >= 374 && nY <= 432)
	{
		for (unsigned i = 0; i < 6; i++)
		{
			unsigned ex = 4 + i * 132;
			if (nX >= ex && nX <= ex + 128)
			{
				State.nSelectedKnob = (int) i;
				if (State.Page == PageLive && State.pSong)
				{
					if (i < 4)
					{
						State.cLiveCut[i] = 0;
						outByte = (int) i;
						outVal  = 0;
						return UIActLiveCutChanged;
					}
					if (i == 4)
					{
						State.cLiveDJFilter = 0;
						outVal = 0;
						return UIActLiveDJFilterChanged;
					}
					unsigned m = State.ucLiveEnc6Mode % 3u;
					if (m == 0) { State.ucLiveSpace = 0; outVal = 0; return UIActLiveSpaceChanged; }
					if (m == 1) { State.cLiveDecay = 0;  outVal = 0; return UIActLiveDecayChanged; }
					return UIActRedraw;
				}
				const TKnobDef *pCtx = GetCtxKnobs (State);
				const TKnobDef *pK = pCtx ? pCtx : GetPageKnobs (State.Page);
				if (pK != 0)
				{
					const TKnobDef &d = pK[i];
					if (d.pLabel[0] == '\0') return UIActNone;
					int barX = (int) ex + 5;
					int barW = 118;
					State.nDragBarByte = (int) d.ucByte;
					State.nDragBarX = barX;
					State.nDragBarW = barW;
					State.nDragBarMin = (int) d.ucMin;
					State.nDragBarMax = (int) d.ucMax;
					int range = (int) d.ucMax - (int) d.ucMin;
					int nv = (int) d.ucMin + (((int) nX - barX) * range) / barW;
					if (nv < (int) d.ucMin) nv = (int) d.ucMin;
					if (nv > (int) d.ucMax) nv = (int) d.ucMax;
					State.Patch[d.ucByte] = (u8) nv;
					outByte = (int) d.ucByte;
					outVal = nv;
					return UIActParam;
				}
				int barX = (int) ex + 5;
				int barW = 118;
				boolean bRight = ((int) nX >= (int) ex + 64);

				// MULTI [1]..[6] direct touch!
				if (State.Page == PagePerf)
				{
					outByte = (int) (State.nActivePart & 3);
					if (i == 0) return UIActPerfStateNext;
					if (i == 1)
					{
						int v = (((int) nX - barX) * 127) / barW;
						if (v < 0) v = 0;
						if (v > 127) v = 127;
						outVal = v;
						return UIActPerfVolSet;
					}
					if (i == 2)
					{
						int v = (((int) nX - barX) * 127) / barW;
						if (v < 0) v = 0;
						if (v > 127) v = 127;
						outVal = v;
						return UIActPerfPanSet;
					}
					if (i == 3)
					{
						int t = -24 + (((int) nX - barX) * 48) / barW;
						if (t < -24) t = -24;
						if (t > 24) t = 24;
						outVal = t;
						return UIActPerfTrSet;
					}
					if (i == 4) return UIActPerfOutNext;
					return UIActPerfChNext;
				}

				// SEQ [1]..[2] direct touch ([3..6] intentionally empty!)
				if (State.Page == PageSeq && State.pSeq)
				{
					if (i == 0)
					{
						int bpm = 40 + (((int) nX - barX) * 200) / barW;
						if (bpm < 40) bpm = 40;
						if (bpm > 240) bpm = 240;
						State.pSeq->SetBPM ((unsigned) bpm);
						return UIActRedraw;
					}
					if (i == 1)
					{
						State.pSeq->SetDivision (State.pSeq->GetDivision () + (bRight ? 1 : 4));
						return UIActRedraw;
					}
					return UIActNone;
				}

				// GLO [1]..[6] direct touch!
				if (State.Page == PageGlo)
				{
					if (i == 0 && State.pSeq)
					{
						int bpm = 40 + (((int) nX - barX) * 200) / barW;
						if (bpm < 40) bpm = 40;
						if (bpm > 240) bpm = 240;
						State.pSeq->SetBPM ((unsigned) bpm);
						return UIActRedraw;
					}
					if (i == 1) return UIActUnison;
					if (i == 2)
					{
						int pct = (((int) nX - barX) * 100) / barW;
						if (pct < 0) pct = 0;
						if (pct > 100) pct = 100;
						outVal = pct;
						return UIActOutGainSet;
					}
					if (i == 3)
					{
						int pct = 10 + (((int) nX - barX) * 90) / barW;
						if (pct < 10) pct = 10;
						if (pct > 100) pct = 100;
						outVal = pct;
						return UIActBacklightSet;
					}
					if (i == 4) return UIActAngleCompNext;
					return UIActScreenSaver;
				}

				// MOD [1]..[4] direct touch ([5..6] intentionally empty!)
				if (State.Page == PageMod)
				{
					if (i >= 4) return UIActNone;
					const TModSlotDef &ms = s_ModSlots[State.nModSlot % 9];
					if (i == 0)
					{
						State.nModSlot = (State.nModSlot + (bRight ? 1 : 8)) % 9;
						return UIActRedraw;
					}
					u8 byte = (i == 1) ? ms.ucSrc : (i == 2 ? ms.ucDst : ms.ucAmt);
					int maxV = (i == 1) ? 22 : (i == 2 ? 119 : 127);
					State.nDragBarByte = (int) byte;
					State.nDragBarX = barX; State.nDragBarW = barW;
					State.nDragBarMin = 0; State.nDragBarMax = maxV;
					int nv = (((int) nX - barX) * maxV) / barW;
					if (nv < 0) nv = 0;
					if (nv > maxV) nv = maxV;
					State.Patch[byte] = (u8) nv;
					outByte = (int) byte; outVal = nv;
					return UIActParam;
				}

				if (State.Page == PageCredits) return UIActNone;

				// PERF [1] SLOT, [2] DST direct touch!
				if (State.Page == PagePerfMgr)
				{
					if (i == 0)
					{
						int nv = (int) State.nPerfSlot + (bRight ? 1 : -1);
						if (nv < 0) nv = 0;
						if (nv >= PERF_BANK_COUNT) nv = PERF_BANK_COUNT - 1;
						State.nPerfSlot = (unsigned) nv;
						if (State.nPerfSlot < State.nPerfTop) State.nPerfTop = State.nPerfSlot;
						if (State.nPerfSlot >= State.nPerfTop + 8) State.nPerfTop = State.nPerfSlot - 7;
						return UIActRedraw;
					}
					if (i == 1)
					{
						int nv = (int) State.nPerfDstSlot + (bRight ? 1 : -1);
						if (nv < 0) nv = 0;
						if (nv >= PERF_BANK_COUNT) nv = PERF_BANK_COUNT - 1;
						State.nPerfDstSlot = (unsigned) nv;
						return UIActRedraw;
					}
					if (i == 2)
					{
						outByte = ((int) (State.nActivePart & 3u) + (bRight ? 1 : 3)) & 3;
						return UIActPerfSelect;
					}
					return UIActNone;
				}

				// BRWS [1]..[6] direct touch!
				if (State.Page == PagePatch)
				{
					if (i == 0) return bRight ? UIActBankNext : UIActBankPrev;
					if (i == 1) return bRight ? UIActPatchNext : UIActPatchPrev;
					if (i == 2) { State.nSrcBank = (unsigned) (((int) State.nSrcBank + (bRight ? 1 : 25)) % 26); return UIActRedraw; }
					if (i == 3) { State.nDstBank = (unsigned) (((int) State.nDstBank + (bRight ? 1 : 25)) % 26); return UIActRedraw; }
					if (i == 4)
					{
						int nv = (int) State.nRangeStart + (bRight ? 1 : -1);
						if (nv < 0) nv = 0;
						if (nv > (int) State.nRangeEnd) nv = (int) State.nRangeEnd;
						State.nRangeStart = (unsigned) nv;
						return UIActRedraw;
					}
					if (i == 5)
					{
						int nv = (int) State.nRangeEnd + (bRight ? 1 : -1);
						if (nv < (int) State.nRangeStart) nv = (int) State.nRangeStart;
						if (nv > 127) nv = 127;
						State.nRangeEnd = (unsigned) nv;
						return UIActRedraw;
					}
				}
				return UIActRedraw;
			}
		}
		return UIActNone;
	}

	// Page-specific workspace hits
	if (State.Page == PagePerf)
	{
		for (unsigned p = 0; p < 4; p++)
		{
			unsigned x = 10 + p * 197;
			unsigned y = 48;
			unsigned w = 188;
			if (nX >= x && nX <= x + w && nY >= y && nY <= y + 318)
			{
				outByte = (int) p;
				// First tap anywhere on an inactive Part strip ONLY selects it!
				if (State.nActivePart != p)
				{
					State.nActivePart = p;
					State.bPerfEnc6IsTR = FALSE;
					return UIActPerfSelect;
				}
				// Patch box (Part is already active -> open Bank + Patch Picker modal)
				if (nY >= y + 30 && nY <= y + 62)
				{
					State.nPickPart = p;
					State.nPickBank = State.Parts[p].nBank % 26u;
					State.nPickIdx  = State.Parts[p].nPatchIdx & 127u;
					State.nPickTop  = (State.nPickIdx / 16u) * 16u;
					State.Modal = ModalPatchPicker;
					return UIActPerfPickOpen;
				}
				// CH / OUT / TR / PAN row (CH, OUT, TR open full-screen quick-select modals!)
				if (nY >= y + 64 && nY <= y + 86)
				{
					if (nX < x + 76)
					{
						State.bPerfEnc6IsTR = FALSE;
						State.Modal = ModalPickCh;
						return UIActRedraw;
					}
					State.Modal = ModalPickOut;
					return UIActRedraw;
				}
				if (nY > y + 86 && nY <= y + 109)
				{
					if (nX < x + 76)
					{
						State.Modal = ModalPickTr;
						return UIActRedraw;
					}
					State.Modal = ModalPickPan;
					return UIActRedraw;
				}
				// KEY range button (opens full-width 88-key swipe keyboard!)
				if (nY >= y + 107 && nY <= y + 129)
				{
					State.nKeyRangePart = p;
					u8 lo = State.Parts[p].ucKeyLo;
					u8 hi = State.Parts[p].ucKeyHi;
					if (lo < 21) lo = 21;
					if (hi > 108) hi = 108;
					if (lo > hi) { lo = 21; hi = 108; }
					State.ucKeyRangeLo = lo;
					State.ucKeyRangeHi = hi;
					State.bKeyDragging = FALSE;
					State.Modal = ModalKeyRange;
					return UIActRedraw;
				}
				// Vertical fader grab & continuous drag!
				if (nY >= y + 136 && nY <= y + 238 && nX >= x + 52 && nX <= x + 124)
				{
					State.nDragPart = (int) p;
					int rel = (int) (y + 230) - (int) nY;
					int v = (rel * 127) / 88;
					if (v < 0) v = 0;
					if (v > 127) v = 127;
					outVal = v;
					return UIActPerfVolSet;
				}
				// ON / M  and  S (SOLO) buttons
				if (nY >= y + 242 && nY <= y + 278)
				{
					if (nX >= x + 12 && nX <= x + 90)  return UIActPerfToggle;
					if (nX >= x + 98 && nX <= x + 176) return UIActPerfSolo;
				}
				return UIActPerfSelect;
			}
		}
		return UIActNone;
	}

	if (State.Page == PagePerfMgr)
	{
		// Left list: 8 visible slots
		for (unsigned i = 0; i < 8; i++)
		{
			unsigned ry = 84 + i * 31;
			if (nX >= 16 && nX <= 272 && nY >= ry && nY <= ry + 28)
			{
				unsigned top = State.nPerfTop;
				if (top > PERF_BANK_COUNT - 8) top = PERF_BANK_COUNT - 8;
				State.nPerfSlot = top + i;
				return UIActRedraw;
			}
		}
		if (nY >= 334 && nY <= 360)
		{
			if (nX >= 16 && nX <= 140)  { State.nPerfTop = (State.nPerfTop >= 8) ? State.nPerfTop - 8 : 0; return UIActRedraw; }
			if (nX >= 148 && nX <= 272) { State.nPerfTop = (State.nPerfTop + 8 <= PERF_BANK_COUNT - 8) ? State.nPerfTop + 8 : PERF_BANK_COUNT - 8; return UIActRedraw; }
		}
		// Right panel: 4 part rows — tap patch name to open Bank + Patch Picker modal
		for (unsigned p = 0; p < 4; p++)
		{
			unsigned ry = 84 + p * 27;
			if (nX >= 300 && nX <= 778 && nY >= ry && nY <= ry + 24)
			{
				const TPerfPartUI *pPt = State.pGetPerfPart ? State.pGetPerfPart (State.nPerfSlot, p) : 0;
				State.nPickPart = p;
				State.nPickBank = (pPt ? pPt->nBank : State.Parts[p].nBank) % 26u;
				State.nPickIdx  = (pPt ? pPt->nPatchIdx : State.Parts[p].nPatchIdx) & 127u;
				State.nPickTop  = (State.nPickIdx / 16u) * 16u;
				State.Modal = ModalPatchPicker;
				outByte = (int) p;
				return UIActPerfPickOpen;
			}
		}
		// Primary actions: LOAD / SAVE / RENAME / CLEAR
		if (nY >= 200 && nY <= 238)
		{
			outByte = (int) State.nPerfSlot;
			if (nX >= 300 && nX <= 412) return UIActPerfLoad;
			if (nX >= 422 && nX <= 534) return UIActPerfSave;
			if (nX >= 544 && nX <= 656)
			{
				State.RenameTarget = RenamePerf;
				State.nRenameMaxLen = 16;
				State.bRenameShift = TRUE;
				char nb[24];
				const char *pCur = State.pGetPerfName ? State.pGetPerfName (State.nPerfSlot, nb) : "Init Perf";
				CopyStr (State.RenameBuf, pCur, sizeof (State.RenameBuf));
				// trim trailing spaces
				int l = (int) StrLenU (State.RenameBuf);
				while (l > 0 && State.RenameBuf[l - 1] == ' ') State.RenameBuf[--l] = 0;
				State.Modal = ModalRename;
				return UIActRedraw;
			}
			if (nX >= 666 && nX <= 778) return UIActPerfClear;
		}
		// Selective copy controls
		if (nY >= 282 && nY <= 316)
		{
			if (nX >= 300 && nX <= 338) { State.nPerfDstSlot = (State.nPerfDstSlot + PERF_BANK_COUNT - 1) % PERF_BANK_COUNT; return UIActRedraw; }
			if (nX >= 398 && nX <= 436) { State.nPerfDstSlot = (State.nPerfDstSlot + 1) % PERF_BANK_COUNT; return UIActRedraw; }
			for (unsigned p = 0; p < 4; p++)
			{
				unsigned bx = 446 + p * 48;
				if (nX >= bx && nX <= bx + 44)
				{
					State.nPerfCopyMask ^= (1u << p);
					return UIActRedraw;
				}
			}
			if (nX >= 638 && nX <= 690)
			{
				State.nPerfCopyMask = ((State.nPerfCopyMask & 0x0Fu) == 0x0Fu) ? 0x0Fu : 0x0Fu;
				return UIActRedraw;
			}
			if (nX >= 696 && nX <= 778)
			{
				if ((State.nPerfCopyMask & 0x0Fu) == 0) State.nPerfCopyMask = 0x0Fu;
				outByte = (int) State.nPerfSlot;
				outVal = (int) State.nPerfDstSlot;
				return UIActPerfCopy;
			}
		}
		return UIActNone;
	}

	if (State.Page == PagePatch)
	{
		// Left 26-Bank selector (< BANK A..Z >)
		if (nY >= 50 && nY <= 84)
		{
			if (nX >= 10 && nX <= 54)   return UIActBankPrev;
			if (nX >= 220 && nX <= 264) return UIActBankNext;
			if (nX >= 58 && nX <= 216)  return UIActBankNext;
		}
		for (unsigned i = 0; i < 8; i++)
		{
			unsigned y = 92 + i * 30;
			if (nX >= 10 && nX <= 264 && nY >= y && nY <= y + 27)
			{
				outByte = (int) State.nBank;
				outVal = (int) ((State.nBrowserTop + i) & 127);
				return UIActPatchSelect;
			}
		}
		if (nY >= 336 && nY <= 366)
		{
			if (nX >= 10 && nX <= 134)  { State.nBrowserTop = (State.nBrowserTop >= 8) ? State.nBrowserTop - 8 : 0; return UIActRedraw; }
			if (nX >= 140 && nX <= 264) { State.nBrowserTop = (State.nBrowserTop + 8 <= 120) ? State.nBrowserTop + 8 : 120; return UIActRedraw; }
		}
		// Right [PREVIEW] / [SAVE / COPY / RESTORE] mode toggle
		if (nY >= 50 && nY <= 80)
		{
			if (nX >= 276 && nX <= 528) { State.nBrwsMode = 0; return UIActRedraw; }
			if (nX >= 534 && nX <= 790)
			{
				State.nBrwsMode = 1;
				State.nDstSlot = State.nPatchIdx;
				return UIActRedraw;
			}
		}
		if (State.nBrwsMode == 0)
		{
			// Tap patch name in Preview header -> open Bank + Patch Picker modal
			if (nY >= 90 && nY <= 122 && nX >= 286 && nX <= 668)
			{
				unsigned p = State.nActivePart & 3u;
				State.nPickPart = p;
				State.nPickBank = State.nBank % 26u;
				State.nPickIdx  = State.nPatchIdx & 127u;
				State.nPickTop  = (State.nPickIdx / 16u) * 16u;
				State.Modal = ModalPatchPicker;
				outByte = (int) p;
				return UIActPerfPickOpen;
			}
			// RENAME button in Preview header
			if (nY >= 94 && nY <= 120 && nX >= 676 && nX <= 770)
			{
				State.RenameTarget = RenamePatch;
				State.nRenameMaxLen = 10;
				State.bRenameShift = TRUE;
				char nb[24];
				const char *pCur = State.pGetPatchName ? State.pGetPatchName (State.nBank, State.nPatchIdx, nb) : "Init";
				CopyStr (State.RenameBuf, pCur, 11);
				int l = (int) StrLenU (State.RenameBuf);
				while (l > 0 && State.RenameBuf[l - 1] == ' ') State.RenameBuf[--l] = 0;
				State.Modal = ModalRename;
				return UIActRedraw;
			}
			if (nY >= 306 && nY <= 348)
			{
				if (nX >= 296 && nX <= 386) return UIActPatchPrev;
				if (nX >= 394 && nX <= 484) return UIActPatchNext;
				if (nX >= 492 && nX <= 578) return UIActPatchInit;
				if (nX >= 586 && nX <= 676)
				{
					State.nDstBank = State.nBank;
					State.nDstSlot = State.nPatchIdx;
					return UIActSavePatch;
				}
				if (nX >= 684 && nX <= 772 && State.nBank < 2) return UIActRestoreFactory;
			}
		}
		else
		{
			// Row 1: DST bank / slot / SAVE PATCH
			if (nY >= 124 && nY <= 158)
			{
				if (nX >= 294 && nX <= 328) { State.nDstBank = (State.nDstBank + 25) % 26; return UIActRedraw; }
				if (nX >= 424 && nX <= 458) { State.nDstBank = (State.nDstBank + 1) % 26; return UIActRedraw; }
				if (nX >= 470 && nX <= 504) { State.nDstSlot = (State.nDstSlot + 127) & 127; return UIActRedraw; }
				if (nX >= 572 && nX <= 606) { State.nDstSlot = (State.nDstSlot + 1) & 127; return UIActRedraw; }
				if (nX >= 620 && nX <= 774) return UIActSavePatch;
			}
			// Row 2: COPY BANK / CLR PATCH / CLR BANK / RESTORE A/B
			if (nY >= 204 && nY <= 238)
			{
				if (nX >= 294 && nX <= 446) return UIActCopyBank;
				if (nX >= 454 && nX <= 556) return UIActClearPatch;
				if (nX >= 564 && nX <= 664) return UIActClearBank;
				if (nX >= 672 && nX <= 774 && State.nBank < 2) return UIActRestoreFactory;
			}
			// Row 3: COPY RANGE N..M
			if (nY >= 282 && nY <= 316)
			{
				if (nX >= 294 && nX <= 328) { State.nRangeStart = (State.nRangeStart > 0) ? State.nRangeStart - 1 : 0; return UIActRedraw; }
				if (nX >= 404 && nX <= 438)
				{
					if (State.nRangeStart < State.nRangeEnd) State.nRangeStart++;
					return UIActRedraw;
				}
				if (nX >= 450 && nX <= 484)
				{
					if (State.nRangeEnd > State.nRangeStart) State.nRangeEnd--;
					return UIActRedraw;
				}
				if (nX >= 560 && nX <= 594) { if (State.nRangeEnd < 127) State.nRangeEnd++; return UIActRedraw; }
				if (nX >= 608 && nX <= 774) return UIActCopyRange;
			}
			// Row 4: RENAME + LOAD USB .SYX
			if (nY >= 324 && nY <= 358 && nX >= 294 && nX <= 390)
			{
				State.RenameTarget = RenamePatch;
				State.nRenameMaxLen = 10;
				State.bRenameShift = TRUE;
				char nb[24];
				const char *pCur = State.pGetPatchName ? State.pGetPatchName (State.nBank, State.nPatchIdx, nb) : "Init";
				CopyStr (State.RenameBuf, pCur, 11);
				int l = (int) StrLenU (State.RenameBuf);
				while (l > 0 && State.RenameBuf[l - 1] == ' ') State.RenameBuf[--l] = 0;
				State.Modal = ModalRename;
				return UIActRedraw;
			}
			if (State.bUSBDriveOK && nY >= 324 && nY <= 358 && nX >= 574 && nX <= 774)
			{
				return UIActLoadUSBSyx;
			}
		}
		return UIActNone;
	}

	if (State.Page == PageFx)
	{
		// Touch anywhere in an inactive FX card ONLY selects it; controls respond only when already active
		if (nY >= 82 && nY <= 364)
		{
			int newFx = State.nSelFx;
			if      (nX >= 10  && nX <= 144) newFx = 3; // DRIVE
			else if (nX >= 152 && nX <= 358) newFx = 1; // CHORUS
			else if (nX >= 366 && nX <= 586) newFx = 0; // D/R/S
			else if (nX >= 594 && nX <= 790) newFx = 2; // PHASER
			if (newFx != State.nSelFx) { State.nSelFx = newFx; return UIActRedraw; }
		}

		// Top Signal-Chain on/off toggles (DRIVE, CHORUS, D/R/S, PHASER)
		if (nY >= 46 && nY <= 78)
		{
			if (nX >= 20 && nX <= 146) // DRIVE (byte 36)
			{
				if (State.Patch[36] > 0) { State.FxSaved[0] = State.Patch[36]; State.Patch[36] = 0; }
				else State.Patch[36] = State.FxSaved[0] ? State.FxSaved[0] : 64;
				outByte = 36; outVal = (int) State.Patch[36];
				return UIActParam;
			}
			if (nX >= 174 && nX <= 300) // CHORUS (byte 105)
			{
				if (State.Patch[105] > 0) { State.FxSaved[2] = State.Patch[105]; State.Patch[105] = 0; }
				else State.Patch[105] = State.FxSaved[2] ? State.FxSaved[2] : 64;
				outByte = 105; outVal = (int) State.Patch[105];
				return UIActParam;
			}
			if (nX >= 328 && nX <= 454) // D/R/S mode (byte 112)
			{
				if ((State.Patch[112] % 5) != 0) { State.FxSaved[3] = State.Patch[112] % 5; State.Patch[112] = 0; }
				else State.Patch[112] = (State.FxSaved[3] && State.FxSaved[3] < 5) ? State.FxSaved[3] : 3;
				outByte = 112; outVal = (int) State.Patch[112];
				return UIActParam;
			}
			if (nX >= 482 && nX <= 608) // PHASER (byte 212)
			{
				if (State.Patch[212] > 0) { State.FxSaved[1] = State.Patch[212]; State.Patch[212] = 0; }
				else State.Patch[212] = State.FxSaved[1] ? State.FxSaved[1] : 64;
				outByte = 212; outVal = (int) State.Patch[212];
				return UIActParam;
			}
		}

		// 5 Delay/Reverb/Shimmer mode pills (OFF, REV, DLY, D+R, SHM)
		if (nY >= 110 && nY <= 138 && nX >= 372 && nX <= 582)
		{
			for (unsigned m = 0; m < 5; m++)
			{
				unsigned px = 374 + m * 41;
				if (nX >= px && nX <= px + 38)
				{
					State.Patch[112] = (u8) m;
					outByte = 112;
					outVal = (int) m;
					return UIActParam;
				}
			}
		}

		// Direct horizontal tap & drag on ALL FX bar gauges!
		int fByte = -1, fX = 0, fW = 186;
		if (nX >= 14 && nX <= 140)
		{
			fX = 20; fW = 114;
			if (nY >= 290 && nY <= 344) fByte = 36; // DRIVE
		}
		else if (nX >= 156 && nX <= 354)
		{
			fX = 162; fW = 186;
			if      (nY >= 214 && nY <= 252) fByte = 105; // CH MIX
			else if (nY >= 254 && nY <= 286) fByte = 106; // CH RATE
			else if (nY >= 287 && nY <= 324) fByte = 107; // CH DEPTH
			else if (nY >= 325 && nY <= 362) fByte = 109; // CH FDBK
		}
		else if (nX >= 370 && nX <= 582)
		{
			fX = 376; fW = 200;
			if      (nY >= 214 && nY <= 252) fByte = 113; // SEND
			else if (nY >= 254 && nY <= 294) fByte = 114; // TIME
			else if (nY >= 296 && nY <= 340) fByte = 115; // FDBK
		}
		else if (nX >= 598 && nX <= 786)
		{
			fX = 604; fW = 176;
			if      (nY >= 214 && nY <= 252) fByte = 212; // PH MIX
			else if (nY >= 254 && nY <= 294) fByte = 214; // PH RATE
			else if (nY >= 296 && nY <= 340) fByte = 215; // PH DEPTH
		}
		if (fByte >= 0)
		{
			State.nDragBarByte = fByte;
			State.nDragBarX = fX;
			State.nDragBarW = fW;
			State.nDragBarMin = 0;
			State.nDragBarMax = 127;
			int nv = (((int) nX - fX) * 127) / fW;
			if (nv < 0) nv = 0;
			if (nv > 127) nv = 127;
			State.Patch[fByte] = (u8) nv;
			outByte = fByte;
			outVal = nv;
			return UIActParam;
		}
		return UIActNone;
	}

	// OSC page: first tap on inactive card ONLY selects it; sliders respond only when active
	if (State.Page == PageOsc)
	{
		if (State.nOscSub > 0)
		{
			if (nY >= 50 && nY <= 76)
			{
				if (nX >= 10  && nX <= 106) { State.nOscSub = 0; return UIActRedraw; }
				if (nX >= 112 && nX <= 208) { State.nOscSub = 1; return UIActRedraw; }
				if (nX >= 214 && nX <= 310) { State.nOscSub = 2; return UIActRedraw; }
			}
			if (State.nOscSub == 1) return HitSubParamGrid (State, s_OscExtraParams, 10, nX, nY, outByte, outVal);
			return HitSubParamGrid (State, s_Osc3Params, 4, nX, nY, outByte, outVal);
		}
		if (nY >= 52 && nY <= 78)
		{
			if (nX >= 86  && nX <= 140) { State.nOscSub = 0; return UIActRedraw; }
			if (nX >= 143 && nX <= 199) { State.nOscSub = 1; return UIActRedraw; }
			if (nX >= 202 && nX <= 254) { State.nOscSub = 2; return UIActRedraw; }
		}
		if (nY >= 50 && nY <= 364)
		{
			int tapOsc = -1;
			if      (nX >= 10  && nX <= 262) tapOsc = 0;
			else if (nX >= 274 && nX <= 526) tapOsc = 1;
			else if (nX >= 538 && nX <= 790) tapOsc = 2;
			if (tapOsc >= 0 && tapOsc != State.nSelOsc)
			{
				State.nSelOsc = tapOsc;
				return UIActRedraw;
			}
		}
		int fByte = -1, fX = 0;
		if (nX >= 18 && nX <= 254)
		{
			fX = 22;
			if      (nY >= 166 && nY <= 202) fByte = 17; // O1 SHP
			else if (nY >= 203 && nY <= 240) fByte = 18; // O1 PW
			else if (nY >= 241 && nY <= 278) fByte = 19; // O1 WAVE
			else if (nY >= 279 && nY <= 318) fByte = 20; // O1 SEMI
		}
		else if (nX >= 282 && nX <= 518)
		{
			fX = 286;
			if      (nY >= 166 && nY <= 202) fByte = 22; // O2 SHP
			else if (nY >= 203 && nY <= 240) fByte = 23; // O2 PW
			else if (nY >= 241 && nY <= 278) fByte = 26; // O2 DETUNE
			else if (nY >= 279 && nY <= 318) fByte = 27; // FM AMT
		}
		else if (nX >= 546 && nX <= 782)
		{
			// Tap FM mode box (only when MIX card is already active) to cycle B_FM_MODE (byte 162)
			if (nY >= 86 && nY <= 134)
			{
				u8 cur = (State.Patch[162] > 3) ? 0 : State.Patch[162];
				u8 nxt = (u8) ((cur + 1) & 3);
				State.Patch[162] = nxt;
				outByte = 162; outVal = (int) nxt;
				return UIActParam;
			}
			fX = 550;
			if      (nY >= 166 && nY <= 202) fByte = 33; // OSC BAL
			else if (nY >= 203 && nY <= 240) fByte = 34; // SUB LVL
			else if (nY >= 241 && nY <= 278) fByte = 37; // NOISE
			else if (nY >= 279 && nY <= 318) fByte = 36; // DRIVE
		}
		if (fByte >= 0)
		{
			State.nDragBarByte = fByte; State.nDragBarX = fX; State.nDragBarW = 228;
			State.nDragBarMin = 0; State.nDragBarMax = 127;
			int nv = (((int) nX - fX) * 127) / 228;
			if (nv < 0) nv = 0;
			if (nv > 127) nv = 127;
			State.Patch[fByte] = (u8) nv; outByte = fByte; outVal = nv;
			return UIActParam;
		}
		return UIActRedraw;
	}

	// FILT page: click selects FILTER 1 / FILTER 2 + mode/routing pills + ALL 8 bar gauges touch-draggable!
	if (State.Page == PageFilt)
	{
		if (State.nFiltSub == 1)
		{
			if (nY >= 50 && nY <= 76)
			{
				if (nX >= 10  && nX <= 106) { State.nFiltSub = 0; return UIActRedraw; }
				if (nX >= 112 && nX <= 208) { State.nFiltSub = 1; return UIActRedraw; }
			}
			return HitSubParamGrid (State, s_FiltAdvParams, 6, nX, nY, outByte, outVal);
		}
		if (nY >= 52 && nY <= 80)
		{
			if (nX >= 154 && nX <= 210) { State.nFiltSub = 0; return UIActRedraw; }
			if (nX >= 214 && nX <= 270) { State.nFiltSub = 1; return UIActRedraw; }
			if (nX >= 278 && nX <= 372) { State.Patch[160] = State.Patch[160] ? 0 : 1; outByte = 160; outVal = State.Patch[160]; return UIActParam; }
			if (nX >= 380 && nX <= 490) { State.Patch[51] = (State.Patch[51] + 1) & 7; outByte = 51; outVal = State.Patch[51]; return UIActParam; }
			if (nX >= 500 && nX <= 610) { State.Patch[52] = (State.Patch[52] + 1) & 3; outByte = 52; outVal = State.Patch[52]; return UIActParam; }
			if (nX >= 620 && nX <= 774) { State.Patch[53] = (State.Patch[53] + 1) & 3; outByte = 53; outVal = State.Patch[53]; return UIActParam; }
		}
		// Tap on either filter curve selects that filter (without touching any parameter)
		if (nY >= 82 && nY <= 222)
		{
			if      (nX >= 14  && nX <= 394) { State.nSelFilt = 0; return UIActRedraw; }
			else if (nX >= 404 && nX <= 784) { State.nSelFilt = 1; return UIActRedraw; }
		}
		// Tap on an inactive filter card ONLY selects it; parameters respond only when already active
		if (nY >= 238 && nY <= 364)
		{
			int tapFilt = -1;
			if      (nX >= 10  && nX <= 394) tapFilt = 0;
			else if (nX >= 406 && nX <= 790) tapFilt = 1;
			if (tapFilt >= 0 && tapFilt != State.nSelFilt)
			{
				State.nSelFilt = tapFilt;
				return UIActRedraw;
			}
		}
		int fByte = -1, fX = 0;
		if (nY >= 266 && nY <= 302)
		{
			if      (nX >= 20  && nX <= 198) { fByte = 40; fX = 24;  } // F1 CUT
			else if (nX >= 204 && nX <= 382) { fByte = 42; fX = 208; } // F1 RES
			else if (nX >= 416 && nX <= 594) { fByte = 41; fX = 420; } // F2 CUT
			else if (nX >= 600 && nX <= 778) { fByte = 43; fX = 604; } // F2 RES
		}
		else if (nY >= 306 && nY <= 346)
		{
			if      (nX >= 20  && nX <= 198) { fByte = 44; fX = 24;  } // F1 ENV
			else if (nX >= 204 && nX <= 382) { fByte = 46; fX = 208; } // KEY TRK
			else if (nX >= 416 && nX <= 594) { fByte = 48; fX = 420; } // F BAL
			else if (nX >= 600 && nX <= 778) { fByte = 36; fX = 604; } // DRIVE/SAT
		}
		if (fByte >= 0)
		{
			State.nDragBarByte = fByte; State.nDragBarX = fX; State.nDragBarW = 170;
			State.nDragBarMin = 0; State.nDragBarMax = 127;
			int nv = (((int) nX - fX) * 127) / 170;
			if (nv < 0) nv = 0;
			if (nv > 127) nv = 127;
			State.Patch[fByte] = (u8) nv; outByte = fByte; outVal = nv;
			return UIActParam;
		}
		return UIActRedraw;
	}

	// ENV page: first tap on inactive card ONLY selects it; sliders respond only when active
	if (State.Page == PageEnv)
	{
		int tapEnv = -1;
		if      (nY >= 50  && nY <= 202) tapEnv = 0;
		else if (nY >= 212 && nY <= 364) tapEnv = 1;
		if (tapEnv >= 0 && tapEnv != State.nSelEnv)
		{
			State.nSelEnv = tapEnv;
			return UIActRedraw;
		}
		if (nX >= 560 && nX <= 776)
		{
			const u8 aBytes[5] = { 59, 60, 61, 62, 63 };
			const u8 fBytes[5] = { 54, 55, 56, 57, 58 };
			int fByte = -1;
			for (unsigned k = 0; k < 5; k++)
			{
				int ry = 72 + (int) k * 24;
				if ((int) nY >= ry && (int) nY <= ry + 23) fByte = aBytes[k];
				int fy = 234 + (int) k * 24;
				if ((int) nY >= fy && (int) nY <= fy + 23) fByte = fBytes[k];
			}
			if (fByte >= 0)
			{
				State.nDragBarByte = fByte; State.nDragBarX = 566; State.nDragBarW = 204;
				State.nDragBarMin = 0; State.nDragBarMax = 127;
				int nv = (((int) nX - 566) * 127) / 204;
				if (nv < 0) nv = 0;
				if (nv > 127) nv = 127;
				State.Patch[fByte] = (u8) nv; outByte = fByte; outVal = nv;
				return UIActParam;
			}
		}
		return UIActRedraw;
	}

	// LFO page: first tap on inactive card ONLY selects it; sliders respond only when active
	if (State.Page == PageLfo)
	{
		if (State.nLfoSub > 0)
		{
			if (nY >= 50 && nY <= 76)
			{
				if (nX >= 10  && nX <= 106) { State.nLfoSub = 0; return UIActRedraw; }
				if (nX >= 112 && nX <= 208) { State.nLfoSub = 1; return UIActRedraw; }
				if (nX >= 214 && nX <= 310) { State.nLfoSub = 2; return UIActRedraw; }
			}
			if (State.nLfoSub == 1) return HitSubParamGrid (State, s_LfoModParams, 16, nX, nY, outByte, outVal);
			return HitSubParamGrid (State, s_LfoClkParams, 13, nX, nY, outByte, outVal);
		}
		if (nY >= 52 && nY <= 78)
		{
			if (nX >= 86  && nX <= 140) { State.nLfoSub = 0; return UIActRedraw; }
			if (nX >= 143 && nX <= 197) { State.nLfoSub = 1; return UIActRedraw; }
			if (nX >= 200 && nX <= 254) { State.nLfoSub = 2; return UIActRedraw; }
		}
		if (nY >= 50 && nY <= 364)
		{
			int tapLfo = -1;
			if      (nX >= 10  && nX <= 262) tapLfo = 0;
			else if (nX >= 274 && nX <= 526) tapLfo = 1;
			else if (nX >= 538 && nX <= 790) tapLfo = 2;
			if (tapLfo >= 0 && tapLfo != State.nSelLfo)
			{
				State.nSelLfo = tapLfo;
				return UIActRedraw;
			}
		}
		static const u8 lfoB[3][4] = { {67,68,71,74}, {79,80,83,86}, {135,136,139,140} };
		for (unsigned i = 0; i < 3; i++)
		{
			int lx = 24 + (int) i * 264;
			if ((int) nX >= lx - 4 && (int) nX <= lx + 228)
			{
				int row = -1;
				if      (nY >= 166 && nY <= 202) row = 0;
				else if (nY >= 203 && nY <= 240) row = 1;
				else if (nY >= 241 && nY <= 278) row = 2;
				else if (nY >= 279 && nY <= 318) row = 3;
				if (row >= 0)
				{
					int fMax = (row == 1) ? 5 : 127;
					int fByte = (int) lfoB[i][row];
					State.nDragBarByte = fByte;
					State.nDragBarX = lx; State.nDragBarW = 224;
					State.nDragBarMin = 0; State.nDragBarMax = fMax;
					int nv = (((int) nX - lx) * fMax) / 224;
					if (nv < 0) nv = 0;
					if (nv > fMax) nv = fMax;
					State.Patch[fByte] = (u8) nv; outByte = fByte; outVal = nv;
					return UIActParam;
				}
			}
		}
		return UIActRedraw;
	}

	if (State.Page == PageArp)
	{
		if (State.nArpSub > 0)
		{
			if (nY >= 50 && nY <= 76)
			{
				if (nX >= 10  && nX <= 106) { State.nArpSub = 0; return UIActRedraw; }
				if (nX >= 112 && nX <= 208) { State.nArpSub = 1; return UIActRedraw; }
				if (nX >= 214 && nX <= 310) { State.nArpSub = 2; return UIActRedraw; }
			}
			if (State.nArpSub == 1) return HitSubParamGrid (State, s_VoiceParams, 14, nX, nY, outByte, outVal);
			return HitSubParamGrid (State, s_VelParams, 10, nX, nY, outByte, outVal);
		}
		if (nY >= 53 && nY <= 79)
		{
			if (nX >= 24  && nX <= 78)  { State.nArpSub = 0; return UIActRedraw; }
			if (nX >= 82  && nX <= 150) { State.nArpSub = 1; return UIActRedraw; }
			if (nX >= 154 && nX <= 208) { State.nArpSub = 2; return UIActRedraw; }
		}
		// 7 Mode pills (OFF, UP, DN, U/D, DNU, RND, CHD)
		if (nY >= 206 && nY <= 240)
		{
			for (unsigned m = 0; m < 7; m++)
			{
				unsigned px = 24 + m * 64;
				if (nX >= px && nX <= px + 60)
				{
					State.Patch[129] = (u8) m;
					outByte = 129;
					outVal = (int) m;
					return UIActParam;
				}
			}
			// UNISON pills (OFF / 2x / 4x)
			if (nX >= 508 && nX <= 776) return UIActUnison;
		}
		// HOLD toggle [4]
		if (nY >= 84 && nY <= 120 && nX >= 508 && nX <= 776)
		{
			u8 nh = State.Patch[132] ? 0 : 1;
			State.Patch[132] = nh;
			outByte = 132;
			outVal = (int) nh;
			return UIActParam;
		}
		// OCTAVE 1..4 [3]
		if (nY >= 148 && nY <= 180)
		{
			for (unsigned o = 0; o < 4; o++)
			{
				unsigned ox = 508 + o * 68;
				if (nX >= ox && nX <= ox + 62)
				{
					State.Patch[131] = (u8) o;
					outByte = 131;
					outVal = (int) o;
					return UIActParam;
				}
			}
		}
		// Bottom 4 graphical tiles: ALL touch-draggable (PTRN, SWING, LENGTH, TEMPO)!
		if (nY >= 316 && nY <= 358)
		{
			int fByte = -1, fX = 0, fMax = 127;
			if      (nX >= 18 && nX <= 188)  { fByte = 130; fX = 22;  fMax = 63;  } // PTRN
			else if (nX >= 216 && nX <= 386) { fByte = 133; fX = 220; fMax = 127; } // SWING
			else if (nX >= 414 && nX <= 584) { fByte = 134; fX = 418; fMax = 127; } // LENGTH
			else if (nX >= 612 && nX <= 782) { fByte = 144; fX = 616; fMax = 127; } // TEMPO
			if (fByte >= 0)
			{
				State.nDragBarByte = fByte; State.nDragBarX = fX; State.nDragBarW = 162;
				State.nDragBarMin = 0; State.nDragBarMax = fMax;
				int nv = (((int) nX - fX) * fMax) / 162;
				if (nv < 0) nv = 0;
				if (nv > fMax) nv = fMax;
				State.Patch[fByte] = (u8) nv; outByte = fByte; outVal = nv;
				return UIActParam;
			}
		}
		return UIActNone;
	}

	if (State.Page == PageMod)
	{
		for (unsigned i = 0; i < 9; i++)
		{
			unsigned y = 76 + i * 32;
			if (nY >= y && nY <= y + 29)
			{
				if (State.nModSlot != (int) i)
				{
					State.nModSlot = (int) i;
					return UIActRedraw;
				}
				// Already active slot: SRC / DST / numeric AMT open quick-select modals; AMT bar drags directly
				if (nX >= 112 && nX <= 246)
				{
					State.nQuickModSlot = i;
					State.Modal = ModalPickModSrc;
					return UIActRedraw;
				}
				if (nX >= 247 && nX <= 372)
				{
					State.nQuickModSlot = i;
					State.nModDstTop = ((unsigned) State.Patch[s_ModSlots[i].ucDst] / 24u) * 24u;
					if (State.nModDstTop > 96u) State.nModDstTop = 96u;
					State.Modal = ModalPickModDst;
					return UIActRedraw;
				}
				// Direct horizontal tap/drag on the active slot AMT bar!
				if (nX >= 376 && nX <= 664)
				{
					u8 byte = s_ModSlots[i].ucAmt;
					State.nDragBarByte = (int) byte;
					State.nDragBarX = 380; State.nDragBarW = 280;
					State.nDragBarMin = 0; State.nDragBarMax = 127;
					int nv = (((int) nX - 380) * 127) / 280;
					if (nv < 0) nv = 0;
					if (nv > 127) nv = 127;
					State.Patch[byte] = (u8) nv;
					outByte = (int) byte; outVal = nv;
					return UIActParam;
				}
				if (nX >= 668 && nX <= 742)
				{
					State.nQuickModSlot = i;
					State.Modal = ModalPickModAmt;
					return UIActRedraw;
				}
				return UIActRedraw;
			}
		}
		return UIActNone;
	}

	if (State.Page == PageLive && State.pSong)
	{
		CSongEngine &Sg = *State.pSong;
		unsigned cntR = Sg.GetSong ().ucRowCount ? Sg.GetSong ().ucRowCount : 1u;
		// Band 1: Nudge - / TAP / Nudge + / Transport
		if (nY >= 51 && nY <= 85)
		{
			if (nX >= 310 && nX <= 348) { outVal = -1; return UIActLiveNudgeStart; }
			if (nX >= 352 && nX <= 410) return UIActLiveTapTempo;
			if (nX >= 414 && nX <= 452) { outVal = 1;  return UIActLiveNudgeStart; }
			if (nX >= 460 && nX <= 534) { Sg.PrevRow (); return UIActRedraw; }
			if (nX >= 538 && nX <= 616) { Sg.ToggleRowLoop (); return UIActRedraw; }
			if (nX >= 620 && nX <= 694) { Sg.NextRow (); return UIActRedraw; }
			if (nX >= 698 && nX <= 784) return UIActSongPlay;
		}
		// Band 2: Live Transpose / [6] Macro switch / Section bank < >
		if (nY >= 96 && nY <= 122)
		{
			if (nX >= 146 && nX <= 202) { outVal = -12; return UIActLiveTranspose; }
			if (nX >= 206 && nX <= 254) { outVal = -1;  return UIActLiveTranspose; }
			if (nX >= 258 && nX <= 390) { outVal = 999; return UIActLiveTranspose; }
			if (nX >= 394 && nX <= 442) { outVal = 1;   return UIActLiveTranspose; }
			if (nX >= 446 && nX <= 502) { outVal = 12;  return UIActLiveTranspose; }
			if (nX >= 512 && nX <= 652) { State.ucLiveEnc6Mode = (u8) ((State.ucLiveEnc6Mode + 1u) % 3u); return UIActRedraw; }
			if (cntR > 8u)
			{
				if (nX >= 660 && nX <= 720 && State.nLiveTopRow > 0) { State.nLiveTopRow = (State.nLiveTopRow >= 8u) ? State.nLiveTopRow - 8u : 0u; return UIActRedraw; }
				if (nX >= 728 && nX <= 790 && State.nLiveTopRow + 8u < cntR) { State.nLiveTopRow += 8u; return UIActRedraw; }
			}
		}
		// Band 3: 8 Section pads (quantized jump)
		if (nY >= 126 && nY <= 224)
		{
			for (unsigned i = 0; i < 8; i++)
			{
				unsigned col = i % 4;
				unsigned row = i / 4;
				unsigned px = 10 + col * 197;
				unsigned py = 126 + row * 52;
				if (nX >= px && nX <= px + 189 && nY >= py && nY <= py + 46)
				{
					unsigned rIdx = State.nLiveTopRow + i;
					if (rIdx < cntR) { outByte = (int) rIdx; return UIActLiveJump; }
				}
			}
		}
		// Band 4: 6 Live Mute pads (P1..P4, BD, DRUM) + M.QNT
		if (nY >= 234 && nY <= 288)
		{
			static const int s_PadBit[6] = { 0, 1, 2, 3, 5, 4 };
			for (unsigned i = 0; i < 6; i++)
			{
				unsigned mx = 10 + i * 114;
				if (nX >= mx && nX <= mx + 108) { outByte = s_PadBit[i]; return UIActLiveMute; }
			}
			if (nX >= 696 && nX <= 790) { Sg.ToggleMuteQuant (); return UIActRedraw; }
		}
		// Band 5: Momentary ROLL | QNT/FREE | FILL | RST FX
		if (nY >= 298 && nY <= 358)
		{
			if (nX >= 10 && nX <= 266)  return UIActLiveRollDown;
			if (nX >= 274 && nX <= 360) { Sg.ToggleRollQuant (); return UIActRedraw; }
			if (nX >= 368 && nX <= 634) return UIActLiveFillDown;
			if (nX >= 642 && nX <= 790) return UIActLiveResetFX;
		}
		return UIActNone;
	}

	if (State.Page == PageSeq && State.pSeq)
	{
		// 5 Sub-tabs: SONG | SEQ | DRUM SEQ | DRUM KIT | LIBRARIAN
		if (nY >= 48 && nY <= 76)
		{
			if (nX >= 10 && nX <= 88)   { State.nSeqSub = 0; return UIActRedraw; }
			if (nX >= 92 && nX <= 168)  { State.nSeqSub = 1; return UIActRedraw; }
			if (nX >= 172 && nX <= 280) { State.nSeqSub = 2; return UIActRedraw; }
			if (nX >= 284 && nX <= 392) { State.nSeqSub = 3; return UIActRedraw; }
			if (nX >= 396 && nX <= 510) { State.nSeqSub = 4; return UIActRedraw; }
			if (State.nSeqSub == 0 && nX >= 624 && nX <= 708 && State.pSong)
			{
				State.pSong->CycleRollSpeed ();
				return UIActRedraw;
			}
			if (State.nSeqSub == 0 && nX >= 714 && nX <= 790) return UIActSongPlay;
			if (State.nSeqSub == 4)
			{
				if (nX >= 516 && nX <= 610) { State.nSeqLibMode = 0; return UIActRedraw; }
				if (nX >= 614 && nX <= 696) { State.nSeqLibMode = 1; return UIActRedraw; }
				if (nX >= 700 && nX <= 790) { State.nSeqLibMode = 2; State.nSeqLibPage = 0; State.nSeqLibSel = 0; return UIActRedraw; }
			}
			else if (State.nSeqSub == 1 && nX >= 734 && nX <= 790)
			{
				return UIActSeqAllPlay;
			}
			else if (State.nSeqSub == 2)
			{
				if (nX >= 672 && nX <= 728) { State.Modal = ModalDrumStep; return UIActRedraw; }
				if (nX >= 734 && nX <= 790) return UIActSeqAllPlay;
			}
		}

		if (State.nSeqSub == 0 && State.pSong)
		{
			CSongEngine &Sg = *State.pSong;
			TSong &song = Sg.GetSong ();
			unsigned top = (State.nSongTopRow < song.ucRowCount) ? State.nSongTopRow : 0u;
			// 4 Patch Picker buttons
			if (nY >= 81 && nY <= 107)
			{
				for (unsigned p = 0; p < 4; p++)
				{
					unsigned px = 10 + p * 197;
					if (nX >= px && nX <= px + 189)
					{
						State.nPickPart = p;
						State.nPickBank = State.Parts[p].nBank % 26u;
						State.nPickIdx  = State.Parts[p].nPatchIdx & 127u;
						State.nPickTop  = (State.nPickIdx / 16u) * 16u;
						State.Modal = ModalPatchPicker;
						return UIActRedraw;
					}
				}
			}
			// First tap selects row; tapping the already-selected row opens ModalSongRow!
			if (nY >= 138 && nY < 138 + 5 * 36)
			{
				unsigned row = (nY - 138u) / 36u;
				unsigned ri = top + row;
				if (ri < song.ucRowCount)
				{
					if (State.nSongSelRow != ri)
					{
						State.nSongSelRow = ri;
					}
					else
					{
						State.bSongModalFill = FALSE;
						State.Modal = ModalSongRow;
					}
					return UIActRedraw;
				}
			}
			// Bottom actions (always keep nSongTopRow scrolled to show nSongSelRow!)
			if (nY >= 326 && nY <= 360)
			{
				if (nX >= 10 && nX <= 74)    { State.nSongSelRow = Sg.AddRow (); }
				else if (nX >= 78 && nX <= 142)  { Sg.DuplicateRow (State.nSongSelRow); }
				else if (nX >= 146 && nX <= 210) { Sg.DeleteRow (State.nSongSelRow); if (State.nSongSelRow >= song.ucRowCount) State.nSongSelRow = song.ucRowCount - 1u; }
				else if (nX >= 214 && nX <= 260 && State.nSongSelRow > 0) { Sg.MoveRow (State.nSongSelRow, -1); State.nSongSelRow--; }
				else if (nX >= 264 && nX <= 310 && State.nSongSelRow + 1u < song.ucRowCount) { Sg.MoveRow (State.nSongSelRow, 1); State.nSongSelRow++; }
				else if (nX >= 316 && nX <= 382) return UIActSongClear;
				else if (nX >= 386 && nX <= 456) return UIActSongCopy;
				else if (nX >= 460 && nX <= 532) return UIActSongPaste;
				else if (nX >= 538 && nX <= 616) return UIActSongRename;
				else if (nX >= 620 && nX <= 702) return UIActSongLoad;
				else if (nX >= 706 && nX <= 790) return UIActSongSave;
				else return UIActNone;

				if (State.nSongSelRow < State.nSongTopRow) State.nSongTopRow = State.nSongSelRow;
				if (State.nSongSelRow >= State.nSongTopRow + 5u) State.nSongTopRow = State.nSongSelRow - 4u;
				if (State.nSongTopRow >= song.ucRowCount) State.nSongTopRow = 0u;
				return UIActRedraw;
			}
			return UIActNone;
		}

		if (State.nSeqSub == 2 && State.pDrums)
		{
			CDrumEngine &Dr = *State.pDrums;
			if (nY >= 80 && nY <= 110)
			{
				if (nX >= 10 && nX <= 102)  return UIActDrumPlay;
				if (nX >= 108 && nX <= 172) return UIActDrumClear;
				if (nX >= 178 && nX <= 210) { Dr.SetBPM (Dr.GetBPM () - 2); return UIActRedraw; }
				if (nX >= 211 && nX <= 285) { State.nSeqTimingTarget = 1; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
				if (nX >= 286 && nX <= 318) { Dr.SetBPM (Dr.GetBPM () + 2); return UIActRedraw; }
				if (nX >= 324 && nX <= 356) { Dr.SetLength (Dr.GetLength () - 1); return UIActRedraw; }
				if (nX >= 357 && nX <= 435) { State.nSeqTimingTarget = 1; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
				if (nX >= 436 && nX <= 468) { Dr.SetLength (Dr.GetLength () + 1); return UIActRedraw; }
				if (nX >= 474 && nX <= 530) { State.nSeqTimingTarget = 1; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
				for (unsigned b = 0; b < 4; b++)
				{
					unsigned bx = 536 + b * 64;
					if (nX >= bx && nX <= bx + 60) { State.nDrumBlock = b; return UIActRedraw; }
				}
			}
			// 11 tracks x 16 steps grid
			if (nY >= 116 && nY < 116 + (int) DR_NI * 22)
			{
				unsigned ins = (nY - 116u) / 22u;
				if (ins < DR_NI)
				{
					if (nX >= 10 && nX <= 60)
					{
						State.nDrumSelIns = ins;
						outByte = (int) ins;
						return UIActDrumHit;
					}
					for (unsigned c = 0; c < 16; c++)
					{
						unsigned cx = 64 + c * 45 + (c / 4) * 3;
						if (nX >= cx && nX <= cx + 42)
						{
							unsigned gs = (State.nDrumBlock & 3u) * 16u + c;
							if (gs < Dr.GetLength ())
							{
								Dr.ToggleStep (ins, gs);
								return UIActRedraw;
							}
						}
					}
				}
			}
			return UIActNone;
		}

		if (State.nSeqSub == 3 && State.pDrums)
		{
			CDrumEngine &Dr = *State.pDrums;
			TDrumKit &kit = Dr.GetKit ();
			unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
			TDrumKitParam &kp = kit.Ins[ins];

			if (nY >= 82 && nY <= 112)
			{
				for (unsigned i = 0; i < DR_NI; i++)
				{
					unsigned bx = 10 + i * 71;
					if (nX >= bx && nX <= bx + 67)
					{
						State.nDrumSelIns = i;
						outByte = (int) i;
						return UIActDrumHit;
					}
				}
			}
			if (nX >= 374 && nX <= 480 && nY >= 126 && nY <= 154)
			{
				outByte = (int) ins;
				return UIActDrumHit;
			}
			// Left voice parameter rows (-/+ buttons AND touch-draggable slider bars!)
			auto HitRow = [&](unsigned sIdx, int ry, int &val, int step, int minV, int maxV) -> boolean
			{
				if ((int) nY >= ry && (int) nY <= ry + 24)
				{
					if (nX >= 114 && nX <= 146) { val -= step; if (val < minV) val = minV; return TRUE; }
					if (nX >= 368 && nX <= 400) { val += step; if (val > maxV) val = maxV; return TRUE; }
					if (nX >= 150 && nX <= 364)
					{
						State.nDrumDragSlider = (int) sIdx;
						val = minV + (((int) nX - 152) * (maxV - minV)) / 210;
						if (val < minV) val = minV;
						if (val > maxV) val = maxV;
						return TRUE;
					}
				}
				return FALSE;
			};
			int v;
			v = (int) kp.ucLev;   if (HitRow (0, 164, v, 5, 0, 127))  { kp.ucLev = (u8) v; return UIActRedraw; }
			v = (int) kp.ucTune;  if (HitRow (1, 196, v, 1, 0, 24))   { kp.ucTune = (u8) v; return UIActRedraw; }
			v = (int) kp.ucDecay; if (HitRow (2, 228, v, 1, 0, 24))   { kp.ucDecay = (u8) v; return UIActRedraw; }
			v = (int) kp.ucAtt;   if (HitRow (3, 260, v, 1, 0, 25))   { kp.ucAtt = (u8) v; return UIActRedraw; }
			v = (int) kp.ucTone;  if (HitRow (4, 292, v, 1, 0, 24))   { kp.ucTone = (u8) v; return UIActRedraw; }
			v = (int) kp.cPan;    if (HitRow (5, 324, v, 5, -50, 50)) { kp.cPan = (s8) v; return UIActRedraw; }

			// Right master bus controls
			if (ins < 5 && nX >= 516 && nX <= 776 && nY >= 160 && nY <= 190)
			{
				kp.ucModel ^= 1u;
				outByte = (int) ins;
				return UIActDrumHit;
			}
			if (nY >= 220 && nY <= 246)
			{
				if (nX >= 516 && nX <= 560) { int x = (int) kit.ucBusLevel - 5; if (x < 0) x = 0; kit.ucBusLevel = (u8) x; return UIActRedraw; }
				if (nX >= 732 && nX <= 776) { int x = (int) kit.ucBusLevel + 5; if (x > 127) x = 127; kit.ucBusLevel = (u8) x; return UIActRedraw; }
				if (nX >= 564 && nX <= 728)
				{
					State.nDrumDragSlider = 6;
					int x = (((int) nX - 566) * 127) / 160;
					kit.ucBusLevel = (u8) (x < 0 ? 0 : (x > 127 ? 127 : x));
					return UIActRedraw;
				}
			}
			if (nY >= 272 && nY <= 298)
			{
				if (nX >= 516 && nX <= 560) { int x = (int) kit.ucBusDrive - 5; if (x < 0) x = 0; kit.ucBusDrive = (u8) x; return UIActRedraw; }
				if (nX >= 732 && nX <= 776) { int x = (int) kit.ucBusDrive + 5; if (x > 100) x = 100; kit.ucBusDrive = (u8) x; return UIActRedraw; }
				if (nX >= 564 && nX <= 728)
				{
					State.nDrumDragSlider = 7;
					int x = (((int) nX - 566) * 100) / 160;
					kit.ucBusDrive = (u8) (x < 0 ? 0 : (x > 100 ? 100 : x));
					return UIActRedraw;
				}
			}
			if (nY >= 304 && nY <= 328)
			{
				if (nX >= 516 && nX <= 642) { kit.ucBusComp = (u8) ((kit.ucBusComp + 1u) & 3u); return UIActRedraw; }
				if (nX >= 650 && nX <= 776) { kit.ucBusOut  = (u8) ((kit.ucBusOut + 1u) & 3u); return UIActRedraw; }
			}
			if (nY >= 333 && nY <= 357)
			{
				if (nX >= 516 && nX <= 642) return UIActDrumKitReset;
				if (nX >= 650 && nX <= 776) return UIActDrumKitSave;
			}
			return UIActNone;
		}

		if (State.nSeqSub == 4)
		{
			boolean bSong = (State.nSeqLibMode == 2);
			if (bSong)
			{
				if (nY >= 330 && nY <= 362)
				{
					unsigned col = 3u;
					if (nX >= 10 && nX <= 160)       col = 0u;
					else if (nX >= 168 && nX <= 318) col = 1u;
					else if (nX >= 326 && nX <= 476) col = 2u;
					if (col < 3u)
					{
						State.nSeqLibPage = col;
						State.nSeqLibSel  = col * 8u;
						return UIActRedraw;
					}
				}
				if (nX >= 12 && nX <= 474 && nY >= 84 && nY < 84 + 8 * 30)
				{
					unsigned row = (nY - 84u) / 30u;
					if (row < 8u)
					{
						State.nSeqLibSel = (State.nSeqLibPage % 3u) * 8u + row;
						return UIActRedraw;
					}
				}
			}
			else
			{
				int btnRow = -1;
				if (nY >= 300 && nY <= 330)      btnRow = 0;
				else if (nY >= 334 && nY <= 364) btnRow = 1;
				if (btnRow >= 0)
				{
					unsigned col = 3u;
					if (nX >= 10 && nX <= 160)       col = 0u;
					else if (nX >= 168 && nX <= 318) col = 1u;
					else if (nX >= 326 && nX <= 476) col = 2u;
					if (col < 3u)
					{
						unsigned newPg = (unsigned) btnRow * 3u + col;
						State.nSeqLibPage = newPg;
						State.nSeqLibSel  = newPg * 8u;
						return UIActRedraw;
					}
				}
				if (nX >= 12 && nX <= 474 && nY >= 84 && nY < 84 + 8 * 26)
				{
					unsigned row = (nY - 84u) / 26u;
					if (row < 8u)
					{
						State.nSeqLibSel = (State.nSeqLibPage % 6u) * 8u + row;
						return UIActRedraw;
					}
				}
			}
			if (nX >= 500 && nX <= 778 && nY >= 214 && nY <= 252)
			{
				outByte = (int) State.nSeqLibSel;
				return UIActSeqLibPreview;
			}
			if (nY >= 260 && nY <= 294)
			{
				outByte = (int) State.nSeqLibSel;
				if (nX >= 500 && nX <= 634) return UIActSeqLibLoad;
				if (nX >= 644 && nX <= 778) return UIActSeqLibSave;
			}
			if (nY >= 302 && nY <= 336)
			{
				outByte = (int) State.nSeqLibSel;
				if (nX >= 500 && nX <= 588) return UIActSeqLibDupl;
				if (nX >= 596 && nX <= 684) return UIActSeqLibRename;
				if (nX >= 692 && nX <= 778) return UIActSeqLibDelete;
			}
			return UIActNone;
		}

		// Sub-tab 0: SEQ (melodic)
		CArpSequencer &Seq = *State.pSeq;
		if (nY >= 82 && nY <= 114)
		{
			if (nX >= 10 && nX <= 96)   return UIActSeqPlay;
			if (nX >= 102 && nX <= 178) return UIActSeqRec;
			if (nX >= 184 && nX <= 250) return UIActSeqClear;
			if (nX >= 258 && nX <= 292) { Seq.SetBPM (Seq.GetBPM () - 2); return UIActRedraw; }
			if (nX >= 293 && nX <= 375) { State.nSeqTimingTarget = 0; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
			if (nX >= 376 && nX <= 410) { Seq.SetBPM (Seq.GetBPM () + 2); return UIActRedraw; }
			if (nX >= 418 && nX <= 452) { Seq.SetLength (Seq.GetLength () - 1); return UIActRedraw; }
			if (nX >= 453 && nX <= 535) { State.nSeqTimingTarget = 0; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
			if (nX >= 536 && nX <= 570) { Seq.SetLength (Seq.GetLength () + 1); return UIActRedraw; }
			if (nX >= 580 && nX <= 790) { State.nSeqTimingTarget = 0; State.bSeqTimingDragBPM = FALSE; State.Modal = ModalSeqTiming; return UIActRedraw; }
		}
		if (nY >= 120 && nY <= 148)
		{
			if (nX >= 10 && nX <= 132)  { Seq.SetFlag (SQ_FLAG_PLAY_OVER, !Seq.GetFlag (SQ_FLAG_PLAY_OVER)); return UIActRedraw; }
			if (nX >= 138 && nX <= 260) { Seq.SetFlag (SQ_FLAG_KEY_LATCH, !Seq.GetFlag (SQ_FLAG_KEY_LATCH)); return UIActRedraw; }
			if (nX >= 266 && nX <= 388) { Seq.SetFlag (SQ_FLAG_REC_QUANT, !Seq.GetFlag (SQ_FLAG_REC_QUANT)); return UIActRedraw; }
			if (nX >= 394 && nX <= 508) { Seq.SetFlag (SQ_FLAG_PATCH_ARP, !Seq.GetFlag (SQ_FLAG_PATCH_ARP)); return UIActRedraw; }
			for (unsigned b = 0; b < 4; b++)
			{
				unsigned bx = 518 + b * 68;
				if (nX >= bx && nX <= bx + 64) { State.nSeqBlock = b; return UIActRedraw; }
			}
		}
		return UIActNone;
	}

	if (State.Page == PageGlo)
	{
		if (State.nGloSub == 4)
		{
			// Toolbar (y = 48..76)
			if (nY >= 48 && nY <= 76)
			{
				if (nX >= 10 && nX <= 136)  { State.nLearnSub = 0; return UIActRedraw; }
				if (nX >= 144 && nX <= 274) { State.nLearnSub = 1; return UIActRedraw; }
				if (nX >= 644 && nX <= 790) { State.bMidiLearnMode = !State.bMidiLearnMode; return UIActRedraw; }
			}
			const TMidiLearnSet *pAct = State.pLearnActive;
			const TMidiLearnSet *pLib = State.pLearnLib;
			if (State.nLearnSub == 0)
			{
				// MAPPINGS table rows (7 visible)
				for (unsigned r = 0; r < 7; r++)
				{
					int ry = 108 + (int) r * 29;
					if (nX >= 14 && nX <= 786 && (int) nY >= ry && (int) nY <= ry + 26)
					{
						unsigned idx = State.nLearnTop + r;
						if (idx < MIDI_LEARN_MAX_ENTRIES && pAct && pAct->Entries[idx].ucUsed)
						{
							if (nX >= 716 && nX <= 784)
							{
								State.nLearnSel = idx;
								outByte = (int) idx;
								return UIActMidiLearnToggleRow;
							}
							if (State.nLearnSel == idx)
							{
								State.LearnEdit = pAct->Entries[idx];
								State.nLearnEditIdx = (int) idx;
								State.nLearnLiveCCVal = -1;
								State.nLearnLiveMapped = (int) State.LearnEdit.sUserMin;
								State.nLearnDragSlider = -1;
								State.bLearnArmed = FALSE;
								State.Modal = ModalMidiLearn;
							}
							else
							{
								State.nLearnSel = idx;
							}
							return UIActRedraw;
						}
					}
				}
				// Bottom actions (y = 320..358)
				if (nY >= 320 && nY <= 358)
				{
					boolean bHasSel = (pAct && State.nLearnSel < MIDI_LEARN_MAX_ENTRIES && pAct->Entries[State.nLearnSel].ucUsed);
					if (nX >= 10 && nX <= 54)    { State.nLearnTop = (State.nLearnTop >= 7u) ? State.nLearnTop - 7u : 0u; return UIActRedraw; }
					if (nX >= 60 && nX <= 104)   { if (State.nLearnTop + 7u < MIDI_LEARN_MAX_ENTRIES) State.nLearnTop += 7u; return UIActRedraw; }
					if (nX >= 110 && nX <= 192 && bHasSel)
					{
						outByte = (int) State.nLearnSel;
						return UIActMidiLearnToggleRow;
					}
					if (nX >= 198 && nX <= 276 && bHasSel)
					{
						State.LearnEdit = pAct->Entries[State.nLearnSel];
						State.nLearnEditIdx = (int) State.nLearnSel;
						State.nLearnLiveCCVal = -1;
						State.nLearnLiveMapped = (int) State.LearnEdit.sUserMin;
						State.nLearnDragSlider = -1;
						State.bLearnArmed = FALSE;
						State.Modal = ModalMidiLearn;
						return UIActRedraw;
					}
					if (nX >= 282 && nX <= 396 && bHasSel)
					{
						State.LearnEdit = pAct->Entries[State.nLearnSel];
						State.LearnEdit.ucCC = 0xFFu;
						State.nLearnEditIdx = (int) State.nLearnSel;
						State.nLearnLiveCCVal = -1;
						State.nLearnLiveMapped = (int) State.LearnEdit.sUserMin;
						State.nLearnDragSlider = -1;
						State.bLearnArmed = TRUE;
						State.Modal = ModalMidiLearn;
						return UIActRedraw;
					}
					if (nX >= 402 && nX <= 476 && bHasSel)
					{
						outByte = (int) State.nLearnSel;
						return UIActMidiLearnDeleteRow;
					}
					if (nX >= 482 && nX <= 616 && pAct && pAct->ucCount > 0) return UIActMidiLearnClearAllAsk;
					if (nX >= 622 && nX <= 790) { State.nLearnSub = 1; return UIActRedraw; }
				}
				return UIActNone;
			}
			// Sub-view 1: SETS (16-slot Librarian)
			if (nY >= 88 && nY <= 114)
			{
				if (nX >= 18 && nX <= 236)  { State.nLearnLibPage = 0; return UIActRedraw; }
				if (nX >= 244 && nX <= 462) { State.nLearnLibPage = 1; return UIActRedraw; }
			}
			unsigned base = (State.nLearnLibPage & 1u) * 8u;
			for (unsigned r = 0; r < 8; r++)
			{
				int ry = 122 + (int) r * 28;
				if (nX >= 18 && nX <= 464 && (int) nY >= ry && (int) nY <= ry + 25)
				{
					State.nLearnLibSlot = base + r;
					return UIActRedraw;
				}
			}
			unsigned sel = State.nLearnLibSlot % MIDI_LEARN_LIB_SLOTS;
			if (nY >= 240 && nY <= 284)
			{
				outByte = (int) sel;
				if (nX >= 494 && nX <= 584 && pLib && pLib[sel].ucUsed) return UIActMidiLearnSetLoad;
				if (nX >= 591 && nX <= 681) return UIActMidiLearnSetSave;
				if (nX >= 688 && nX <= 778)
				{
					State.RenameTarget = RenameLearnSet;
					State.nRenameMaxLen = 16;
					State.bRenameShift = TRUE;
					CopyStr (State.RenameBuf, (pLib && pLib[sel].ucUsed) ? pLib[sel].szName : "", sizeof (State.RenameBuf));
					State.Modal = ModalRename;
					return UIActRedraw;
				}
			}
			if (nY >= 296 && nY <= 340)
			{
				outByte = (int) sel;
				if (nX >= 494 && nX <= 584 && pLib && pLib[sel].ucUsed) return UIActMidiLearnSetCopy;
				if (nX >= 591 && nX <= 681 && State.bLearnHasClip) return UIActMidiLearnSetPaste;
				if (nX >= 688 && nX <= 778 && pLib && pLib[sel].ucUsed) return UIActMidiLearnSetDeleteAsk;
			}
			return UIActNone;
		}
		if (State.nGloSub == 3)
		{
			// Finger drawing inside velocity graph
			if (nX >= 24 && nX <= 360 && nY >= 78 && nY <= 322)
			{
				State.bVelDrawing = TRUE;
				State.nVelLastX = -1;
				VelDrawPoint (State, (int) nX, (int) nY);
				return UIActVelCustomDraw;
			}
			// 6 Built-in preset pills
			for (unsigned i = 0; i < 6; i++)
			{
				unsigned bx = 398 + (i % 3u) * 128;
				unsigned by = 62  + (i / 3u) * 44;
				if (nX >= bx && nX <= bx + 120 && nY >= by && nY <= by + 36)
				{
					outVal = (int) i;
					return UIActVelCurveSet;
				}
			}
			// 4 Custom named slots
			for (unsigned s = 0; s < 4; s++)
			{
				unsigned sy = 160 + s * 34;
				if (nX >= 398 && nX <= 776 && nY >= sy && nY <= sy + 29)
				{
					State.nVelCustomSel = s;
					outVal = (int) (6u + s);
					return UIActVelCurveSet;
				}
			}
			// SAVE / RENAME / SMOOTH / RESET
			if (nY >= 308 && nY <= 346)
			{
				if (nX >= 398 && nX <= 488) return UIActVelCustomSave;
				if (nX >= 494 && nX <= 584)
				{
					State.RenameTarget = RenameVelCurve;
					State.nRenameMaxLen = 15;
					State.bRenameShift = TRUE;
					CopyStr (State.RenameBuf, State.VelCustomNames[State.nVelCustomSel & 3u], sizeof (State.RenameBuf));
					State.Modal = ModalRename;
					return UIActRedraw;
				}
				if (nX >= 590 && nX <= 680) return UIActVelCustomSmooth;
				if (nX >= 686 && nX <= 776) return UIActVelCustomReset;
			}
			return UIActNone;
		}
		if (State.nGloSub == 2)
		{
			// Row 1: Filters
			if (nY >= 48 && nY <= 76)
			{
				for (unsigned i = 0; i < 7; i++)
				{
					unsigned bx = 10 + i * 62;
					if (nX >= bx && nX <= bx + 58)
					{
						outVal = (int) i;
						return UIActMidiMonFilterToggle;
					}
				}
				if (nX >= 450 && nX <= 536) return UIActMidiMonChNext;
				if (nX >= 542 && nX <= 644) return UIActMidiMonSrcNext;
				if (nX >= 650 && nX <= 714) return UIActMidiMonHexToggle;
			}
			// Row 2: Controls
			if (nY >= 82 && nY <= 112)
			{
				if (nX >= 10 && nX <= 102)  return UIActMidiMonPauseToggle;
				if (nX >= 108 && nX <= 200) return UIActMidiMonClear;
				if (nX >= 206 && nX <= 354) return UIActMidiMonLogToggle;
				if (nX >= 360 && nX <= 456) return UIActMidiMonPanic;
			}
			// Bottom stuck-note bar -> PANIC
			if (nY >= 336 && nY <= 366 && nX >= 10 && nX <= 790)
			{
				return UIActMidiMonPanic;
			}
			return UIActNone;
		}
		if (State.nGloSub == 1)
		{
			if (nY >= 55 && nY <= 85)
			{
				if (nX >= 450 && nX <= 580) return UIActMicroRootNext;
				if (nX >= 588 && nX <= 780) return UIActMicroLoadSCL;
			}
			for (unsigned i = 0; i < 12; i++)
			{
				unsigned bx = 10 + (i & 3u) * 197;
				unsigned by = 100 + (i >> 2u) * 48;
				if (nX >= bx && nX <= bx + 189 && nY >= by && nY <= by + 40)
				{
					outVal = (int) i;
					return UIActMicroScaleSet;
				}
			}
			if (nY >= 248 && nY <= 286 && nX >= 10 && nX <= 790)
			{
				outVal = 12;
				return UIActMicroScaleSet;
			}
			return UIActNone;
		}
		// Row 0 right: Master Tune A4 pill
		if (nY >= 54 && nY <= 82 && nX >= 568 && nX <= 780)
		{
			return UIActMasterTuneNext;
		}
		// Row 1 right: MIDI NO-SAVER toggle pill
		if (nY >= 96 && nY <= 124 && nX >= 568 && nX <= 780)
		{
			return UIActMidiSaverToggle;
		}
		// Row 2 right: SEQ MIDI OUT & SOFT THRU toggle pills
		if (nY >= 134 && nY <= 170)
		{
			if (nX >= 348 && nX <= 560) return UIActSeqMidiOutToggle;
			if (nX >= 564 && nX <= 784) return UIActSoftThruToggle;
		}
		// Row 3: Digital output level slider (0..100%)
		if (nY >= 174 && nY <= 214 && nX >= 170 && nX <= 705)
		{
			State.bDragOutGain = TRUE;
			int pct = (((int) nX - 180) * 100) / 510;
			if (pct < 0) pct = 0;
			if (pct > 100) pct = 100;
			outVal = pct;
			return UIActOutGainSet;
		}
		// Row 4: Screen backlight slider (10..100%)
		if (nY >= 216 && nY <= 256 && nX >= 170 && nX <= 705)
		{
			State.bDragBacklight = TRUE;
			int pct = 10 + (((int) nX - 180) * 90) / 510;
			if (pct < 10) pct = 10;
			if (pct > 100) pct = 100;
			outVal = pct;
			return UIActBacklightSet;
		}
		// Row 5: Viewing Angle Comp (0..6), KEY LED, MODAL TIMEOUT & DAC SYNC
		if (nY >= 260 && nY <= 298)
		{
			if (nX >= 10 && nX <= 214)  return UIActAngleCompNext;
			if (nX >= 222 && nX <= 386) return UIActKeyBacklightToggle;
			if (nX >= 394 && nX <= 600) return UIActModalTimeoutNext;
			if (nX >= 608 && nX <= 790) return UIActDACSync;
		}
		// Row 6: OS->SD | LANG | SAVER | REBOOT
		if (nY >= 310 && nY <= 362)
		{
			if (nX >= 254 && nX <= 376) return UIActInstallSD;
			if (nX >= 384 && nX <= 498) return UIActLangNext;
			if (nX >= 506 && nX <= 654) return UIActScreenSaver;
			if (nX >= 662 && nX <= 790) return UIActAskReboot;
		}
		return UIActNone;
	}

	return UIActNone;
}

int CEssenceUI::HandleTouchMove (TUIState &State, unsigned nX, unsigned nY, int &outByte, int &outVal)
{
	if (State.bVelDrawing && State.Page == PageGlo && State.nGloSub == 3)
	{
		int cx = (int) nX;
		int cy = (int) nY;
		if (cx < 24) cx = 24;
		if (cx > 360) cx = 360;
		if (cy < 78) cy = 78;
		if (cy > 322) cy = 322;
		VelDrawPoint (State, cx, cy);
		return UIActVelCustomDraw;
	}
	// Smooth continuous horizontal DIG OUT LVL slider drag on GLO!
	if (State.bDragOutGain && State.Page == PageGlo)
	{
		int pct = (((int) nX - 180) * 100) / 510;
		if (pct < 0) pct = 0;
		if (pct > 100) pct = 100;
		if ((unsigned) pct != State.nOutGainPct)
		{
			outVal = pct;
			return UIActOutGainSet;
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag inside ModalPickTr bar!
	if (State.Modal == ModalPickTr && nY >= 230 && nY <= 298 && nX >= 56 && nX <= 744)
	{
		unsigned p = State.nActivePart & 3u;
		int nv = -24 + (((int) nX - 60) * 48) / 680;
		if (nv < -24) nv = -24;
		if (nv > 24) nv = 24;
		if ((s8) nv != State.Parts[p].cTranspose)
		{
			outByte = (int) p;
			outVal = nv;
			return UIActPerfTrSet;
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag inside ModalSeqTiming BPM slider!
	if (State.Modal == ModalSeqTiming && State.pSeq && State.bSeqTimingDragBPM)
	{
		int bpm = 40 + (((int) nX - 60) * 200) / 680;
		if (bpm < 40) bpm = 40;
		if (bpm > 240) bpm = 240;
		State.pSeq->SetBPM ((unsigned) bpm);
		if (State.pDrums) State.pDrums->SetBPM ((unsigned) bpm);
		State.nBPM = (unsigned) bpm;
		return UIActRedraw;
	}
	// Smooth continuous horizontal drag inside ModalSeqStep sliders!
	if (State.Modal == ModalSeqStep && State.pSeq && State.nSeqDragSlider >= 0)
	{
		TSQStep &st = State.pSeq->GetStep (State.nSeqEditStep & 63u);
		if (State.nSeqDragSlider == 0)
		{
			int nv = 1 + (((int) nX - 60) * 126) / 680;
			if (nv < 1) nv = 1;
			if (nv > 127) nv = 127;
			if ((u8) nv != st.ucVelocity || !st.ucActive) { st.ucVelocity = (u8) nv; st.ucActive = 1; return UIActRedraw; }
		}
		else if (State.nSeqDragSlider == 1)
		{
			int nv = -24 + (((int) nX - 60) * 48) / 680;
			if (nv < -24) nv = -24;
			if (nv > 24) nv = 24;
			if ((s8) nv != st.cOffset || !st.ucActive) { st.cOffset = (s8) nv; st.ucActive = 1; return UIActRedraw; }
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag inside DRUM KIT sliders!
	if (State.Page == PageSeq && State.nSeqSub == 3 && State.pDrums && State.nDrumDragSlider >= 0)
	{
		TDrumKit &kit = State.pDrums->GetKit ();
		unsigned ins = (State.nDrumSelIns < DR_NI) ? State.nDrumSelIns : 0u;
		TDrumKitParam &kp = kit.Ins[ins];
		int d = State.nDrumDragSlider;
		if (d >= 0 && d <= 5)
		{
			int minV = (d == 5) ? -50 : 0;
			int maxV = (d == 0) ? 127 : ((d == 3) ? 25 : ((d == 5) ? 50 : 24));
			int nv = minV + (((int) nX - 152) * (maxV - minV)) / 210;
			if (nv < minV) nv = minV;
			if (nv > maxV) nv = maxV;
			if (d == 0) kp.ucLev = (u8) nv;
			else if (d == 1) kp.ucTune = (u8) nv;
			else if (d == 2) kp.ucDecay = (u8) nv;
			else if (d == 3) kp.ucAtt = (u8) nv;
			else if (d == 4) kp.ucTone = (u8) nv;
			else kp.cPan = (s8) nv;
			return UIActRedraw;
		}
		if (d == 6)
		{
			int nv = (((int) nX - 566) * 127) / 160;
			kit.ucBusLevel = (u8) (nv < 0 ? 0 : (nv > 127 ? 127 : nv));
			return UIActRedraw;
		}
		if (d == 7)
		{
			int nv = (((int) nX - 566) * 100) / 160;
			kit.ucBusDrive = (u8) (nv < 0 ? 0 : (nv > 100 ? 100 : nv));
			return UIActRedraw;
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag inside ModalMidiLearn MIN/MAX sliders!
	if (State.Modal == ModalMidiLearn && State.nLearnDragSlider >= 0)
	{
		TMidiLearnEntry &e = State.LearnEdit;
		int span = (int) e.sSysMax - (int) e.sSysMin;
		if (span <= 0) span = 1;
		int nv = (int) e.sSysMin + (((int) nX - 192) * span) / 404;
		if (State.nLearnDragSlider == 0)
		{
			if (nv < (int) e.sSysMin) nv = (int) e.sSysMin;
			if (nv > (int) e.sUserMax) nv = (int) e.sUserMax;
			if ((s16) nv != e.sUserMin) { e.sUserMin = (s16) nv; return UIActRedraw; }
		}
		else
		{
			if (nv < (int) e.sUserMin) nv = (int) e.sUserMin;
			if (nv > (int) e.sSysMax) nv = (int) e.sSysMax;
			if ((s16) nv != e.sUserMax) { e.sUserMax = (s16) nv; return UIActRedraw; }
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag inside ModalPickPan bar!
	if (State.Modal == ModalPickPan && nY >= 230 && nY <= 298 && nX >= 56 && nX <= 744)
	{
		unsigned p = State.nActivePart & 3u;
		int nv = (((int) nX - 60) * 127) / 680;
		if (nv < 0) nv = 0;
		if (nv > 127) nv = 127;
		if ((u8) nv != State.Parts[p].ucPan)
		{
			outByte = (int) p;
			outVal = nv;
			return UIActPerfPanSet;
		}
		return UIActNone;
	}
	// Smooth continuous horizontal drag for EVERY bar gauge & encoder strip [1]..[6]!
	if (State.nDragBarByte >= 0 && State.nDragBarW > 0)
	{
		int range = State.nDragBarMax - State.nDragBarMin;
		int nv = State.nDragBarMin + (((int) nX - State.nDragBarX) * range) / State.nDragBarW;
		if (nv < State.nDragBarMin) nv = State.nDragBarMin;
		if (nv > State.nDragBarMax) nv = State.nDragBarMax;
		if ((u8) nv != State.Patch[State.nDragBarByte])
		{
			State.Patch[State.nDragBarByte] = (u8) nv;
			outByte = State.nDragBarByte;
			outVal = nv;
			return UIActParam;
		}
		return UIActNone;
	}
	// Smooth continuous horizontal BACKLIGHT slider drag on GLO!
	if (State.bDragBacklight && State.Page == PageGlo)
	{
		int pct = 10 + (((int) nX - 180) * 90) / 510;
		if (pct < 10) pct = 10;
		if (pct > 100) pct = 100;
		if ((unsigned) pct != State.nBacklightPct)
		{
			outVal = pct;
			return UIActBacklightSet;
		}
		return UIActNone;
	}
	// Continuous swipe across 88-key piano keyboard!
	if (State.Modal == ModalKeyRange && State.bKeyDragging)
	{
		u8 note = PianoHitTest (nX, nY);
		u8 lo = (note < State.ucKeyDragAnchor) ? note : State.ucKeyDragAnchor;
		u8 hi = (note > State.ucKeyDragAnchor) ? note : State.ucKeyDragAnchor;
		if (lo != State.ucKeyRangeLo || hi != State.ucKeyRangeHi)
		{
			State.ucKeyRangeLo = lo;
			State.ucKeyRangeHi = hi;
			return UIActRedraw;
		}
		return UIActNone;
	}
	// Smooth continuous vertical fader drag on MULTI!
	if (State.nDragPart >= 0 && State.Page == PagePerf)
	{
		unsigned p = (unsigned) State.nDragPart & 3;
		int y = 48;
		int rel = (y + 230) - (int) nY;
		int v = (rel * 127) / 88;
		if (v < 0) v = 0;
		if (v > 127) v = 127;
		if ((u8) v != State.Parts[p].ucVol)
		{
			outByte = (int) p;
			outVal = v;
			return UIActPerfVolSet;
		}
		return UIActNone;
	}
	if (State.nDragKnob < 0) return UIActNone;
	const TKnobDef *pK = GetPageKnobs (State.Page);
	if (pK == 0) return UIActNone;
	const TKnobDef &d = pK[State.nDragKnob % 6];
	int dy = State.nDragStartY - (int) nY;
	int range = (int) d.ucMax - (int) d.ucMin;
	int nv = State.nDragStartVal + (dy * (range > 10 ? range : 20)) / 80;
	if (nv < (int) d.ucMin) nv = (int) d.ucMin;
	if (nv > (int) d.ucMax) nv = (int) d.ucMax;
	if ((u8) nv != State.Patch[d.ucByte])
	{
		State.Patch[d.ucByte] = (u8) nv;
		outByte = (int) d.ucByte;
		outVal = nv;
		return UIActParam;
	}
	return UIActNone;
}

void CEssenceUI::HandleTouchUp (TUIState &State)
{
	State.bVelDrawing = FALSE;
	State.nVelLastX = -1;
	State.nDragKnob = -1;
	State.nDragPart = -1;
	State.nDragBarByte = -1;
	State.bDragOutGain = FALSE;
	State.bDragBacklight = FALSE;
	State.bKeyDragging = FALSE;
	State.nSeqDragSlider = -1;
	State.nDrumDragSlider = -1;
	State.bSeqTimingDragBPM = FALSE;
	State.nLearnDragSlider = -1;
}

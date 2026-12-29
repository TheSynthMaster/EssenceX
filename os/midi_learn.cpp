//
// midi_learn.cpp - EssenceX MIDI Learn mapping engine & Librarian helpers
//
#include "midi_learn.h"

static void MLCopyStr (char *pDst, const char *pSrc, unsigned nCap)
{
	if (pDst == 0 || nCap == 0) return;
	if (pSrc == 0) { pDst[0] = '\0'; return; }
	unsigned i = 0;
	while (i + 1u < nCap && pSrc[i] != '\0')
	{
		pDst[i] = pSrc[i];
		i++;
	}
	pDst[i] = '\0';
}

static void MLZero (void *pDst, unsigned nBytes)
{
	u8 *p = (u8 *) pDst;
	for (unsigned i = 0; i < nBytes; i++) p[i] = 0;
}

void MidiLearnClampEntry (TMidiLearnEntry &e)
{
	if (e.sSysMax < e.sSysMin)
	{
		s16 tmp = e.sSysMin;
		e.sSysMin = e.sSysMax;
		e.sSysMax = tmp;
	}
	if (e.sUserMin < e.sSysMin) e.sUserMin = e.sSysMin;
	if (e.sUserMin > e.sSysMax) e.sUserMin = e.sSysMax;
	if (e.sUserMax < e.sSysMin) e.sUserMax = e.sSysMin;
	if (e.sUserMax > e.sSysMax) e.sUserMax = e.sSysMax;
	if (e.sUserMin > e.sUserMax) e.sUserMax = e.sUserMin;
	if (e.ucMidiCh > 16u) e.ucMidiCh = 0u;
	if (e.ucCC >= 120u && e.ucCC != 0xFFu) e.ucCC = 0xFFu;
	boolean bPartScoped = (e.ucTarget == MLT_SYNTH_PARAM || e.ucTarget == MLT_PART_VOL ||
			       e.ucTarget == MLT_PART_PAN    || e.ucTarget == MLT_PART_MUTE ||
			       e.ucTarget == MLT_PART_SOLO   || e.ucTarget == MLT_LIVE_CUT);
	if (!bPartScoped || e.ucPart > 4u) e.ucPart = 0u;
	e.ucDisabled = e.ucDisabled ? 1u : 0u;
	e.szName[sizeof (e.szName) - 1u] = '\0';
}

int MidiLearnMapCC (const TMidiLearnEntry &e, u8 ucCCVal)
{
	s16 uMin = e.sUserMin;
	s16 uMax = e.sUserMax;
	if (uMin < e.sSysMin) uMin = e.sSysMin;
	if (uMax > e.sSysMax) uMax = e.sSysMax;
	if (uMax < uMin) uMax = uMin;

	int v = (int) (ucCCVal & 0x7Fu);
	int span = (int) uMax - (int) uMin;
	int out = (int) uMin + ((v * span + 63) / 127);
	if (out < (int) e.sSysMin) out = (int) e.sSysMin;
	if (out > (int) e.sSysMax) out = (int) e.sSysMax;
	return out;
}

struct TMLParamDef
{
	u8          ucByte;
	s16         sMin;
	s16         sMax;
	const char *pName;
};

static const TMLParamDef s_MLParams[] = {
	// Common / Voice
	{   5, 0, 127, "PORTAMENTO"  },
	{   7, 0, 127, "PART VOL"    },
	{  10, 0, 127, "PART PAN"    },
	{  91, 0, 127, "PATCH VOL"   },
	{  93, 0, 127, "TRANSPOSE"   },
	{  94, 0,   3, "KEY MODE"    },
	{  97, 0,  15, "UNISON"      },
	{  98, 0, 127, "UNI DETUNE"  },
	{  99, 0, 127, "UNI SPREAD"  },
	{ 100, 0, 127, "UNI PHASE"   },

	// OSC 1 / OSC 2 / Mix
	{  17, 0, 127, "O1 SHAPE"    },
	{  18, 0, 127, "O1 PW"       },
	{  19, 0,  64, "O1 WAVE"     },
	{  20, 0, 127, "O1 SEMI"     },
	{  21, 0, 127, "O1 KEYTRK"   },
	{  22, 0, 127, "O2 SHAPE"    },
	{  23, 0, 127, "O2 PW"       },
	{  24, 0,  63, "O2 WAVE"     },
	{  25, 0, 127, "O2 SEMI"     },
	{  26, 0, 127, "O2 DETUNE"   },
	{  27, 0, 127, "O2 FM AMT"   },
	{  28, 0,   1, "O2 SYNC"     },
	{  29, 0, 127, "O2 FE PITCH" },
	{  30, 0, 127, "O2 FE FM"    },
	{  31, 0, 127, "O2 KEYTRK"   },
	{  33, 0, 127, "OSC BAL"     },
	{  34, 0, 127, "SUB VOL"     },
	{  35, 0,   1, "SUB SHAPE"   },
	{  36, 0, 127, "DRIVE"       },
	{  37, 0, 127, "NOISE VOL"   },
	{  38, 0, 127, "RING VOL"    },
	{  39, 0, 127, "NOISE COL"   },

	// Filters & Saturation
	{  40, 0, 127, "FILT 1 CUT"  },
	{  41, 0, 127, "FILT 2 CUT"  },
	{  42, 0, 127, "FILT 1 RES"  },
	{  43, 0, 127, "FILT 2 RES"  },
	{  44, 0, 127, "FILT 1 ENV"  },
	{  45, 0, 127, "FILT 2 ENV"  },
	{  46, 0, 127, "FILT 1 KTRK" },
	{  47, 0, 127, "FILT 2 KTRK" },
	{  48, 0, 127, "FILT BAL"    },
	{  49, 0,  14, "SAT TYPE"    },
	{  50, 0, 127, "SAT DRIVE"   },
	{  51, 0,   7, "FILT 1 MODE" },
	{  52, 0,   3, "FILT 2 MODE" },
	{  53, 0,   3, "FILT ROUTE"  },

	// Envelopes
	{  54, 0, 127, "FENV ATK"    },
	{  55, 0, 127, "FENV DEC"    },
	{  56, 0, 127, "FENV SUS"    },
	{  57, 0, 127, "FENV STIME"  },
	{  58, 0, 127, "FENV REL"    },
	{  59, 0, 127, "AENV ATK"    },
	{  60, 0, 127, "AENV DEC"    },
	{  61, 0, 127, "AENV SUS"    },
	{  62, 0, 127, "AENV STIME"  },
	{  63, 0, 127, "AENV REL"    },

	// LFO 1 & LFO 2
	{  67, 0, 127, "LFO1 RATE"   },
	{  68, 0,   5, "LFO1 SHAPE"  },
	{  69, 0,   1, "LFO1 ENV"    },
	{  70, 0,   1, "LFO1 MODE"   },
	{  71, 0, 127, "LFO1 SYM"    },
	{  72, 0, 127, "LFO1 KTRK"   },
	{  73, 0, 127, "LFO1 TRIG"   },
	{  74, 0, 127, "LFO1 OSC1"   },
	{  75, 0, 127, "LFO1 OSC2"   },
	{  76, 0, 127, "LFO1 PW"     },
	{  77, 0, 127, "LFO1 RESO"   },
	{  78, 0, 127, "LFO1 FGAIN"  },
	{  79, 0, 127, "LFO2 RATE"   },
	{  80, 0,   5, "LFO2 SHAPE"  },
	{  81, 0,   1, "LFO2 ENV"    },
	{  82, 0,   1, "LFO2 MODE"   },
	{  83, 0, 127, "LFO2 SYM"    },
	{  84, 0, 127, "LFO2 KTRK"   },
	{  85, 0, 127, "LFO2 TRIG"   },
	{  86, 0, 127, "LFO2 SHAPE"  },
	{  87, 0, 127, "LFO2 FM"     },
	{  88, 0, 127, "LFO2 CUT1"   },
	{  89, 0, 127, "LFO2 CUT2"   },
	{  90, 0, 127, "LFO2 PAN"    },

	// FX (Page A)
	{ 105, 0, 127, "CHOR MIX"    },
	{ 106, 0, 127, "CHOR RATE"   },
	{ 107, 0, 127, "CHOR DEPTH"  },
	{ 108, 0, 127, "CHOR DLY"    },
	{ 109, 0, 127, "CHOR FB"     },
	{ 110, 0,   5, "CHOR SHP"    },
	{ 112, 0,   4, "D/R MODE"    },
	{ 113, 0, 127, "D/R SEND"    },
	{ 114, 0, 127, "D/R TIME"    },
	{ 115, 0, 127, "D/R FB/DEC"  },
	{ 116, 0, 127, "D/R RATE"    },
	{ 117, 0, 127, "D/R DEPTH"   },
	{ 118, 0,   5, "D/R SHAPE"   },
	{ 119, 0, 127, "D/R COLOR"   },

	// Page B (offset +128)
	{ 129, 0,   6, "ARP MODE"    },
	{ 130, 0,  63, "ARP PAT"     },
	{ 131, 0,   3, "ARP OCT"     },
	{ 132, 0,   1, "ARP HOLD"    },
	{ 133, 0, 127, "ARP NOTE L"  },
	{ 134, 0, 127, "ARP SWING"   },
	{ 135, 0, 127, "LFO3 RATE"   },
	{ 136, 0,   5, "LFO3 SHAPE"  },
	{ 137, 0,   1, "LFO3 MODE"   },
	{ 138, 0, 127, "LFO3 KTRK"   },
	{ 139, 0,   6, "LFO3 DEST"   },
	{ 140, 0, 127, "LFO3 AMT"    },
	{ 141, 0, 127, "LFO3 FADE"   },
	{ 144, 0, 127, "TEMPO"       },
	{ 145, 0,  16, "ARP CLK"     },
	{ 146, 0,  16, "LFO1 CLK"    },
	{ 147, 0,  16, "LFO2 CLK"    },
	{ 148, 0,  16, "DLY CLK"     },
	{ 149, 0,  16, "LFO3 CLK"    },
	{ 153, 0,   1, "CTRL SMOOTH" },
	{ 154, 0,  48, "BEND UP"     },
	{ 155, 0,  48, "BEND DOWN"   },
	{ 158, 0,   1, "F1 POLARITY" },
	{ 159, 0,   1, "F2 POLARITY" },
	{ 160, 0,   1, "CUT LINK"    },
	{ 161, 0, 127, "FILT BASE"   },
	{ 162, 0,   3, "FM MODE"     },
	{ 163, 0, 127, "INIT PHASE"  },
	{ 164, 0, 127, "PUNCH"       },
	{ 169, 0,   7, "OSC3 MODE"   },
	{ 170, 0, 127, "OSC3 VOL"    },
	{ 171, 0, 127, "OSC3 SEMI"   },
	{ 172, 0, 127, "OSC3 DET"    },
	{ 175, 0, 127, "V:O1 SHAPE"  },
	{ 176, 0, 127, "V:O2 SHAPE"  },
	{ 177, 0, 127, "V:PW"        },
	{ 178, 0, 127, "V:FM"        },
	{ 182, 0, 127, "V:FENV1"     },
	{ 183, 0, 127, "V:FENV2"     },
	{ 184, 0, 127, "V:RES1"      },
	{ 185, 0, 127, "V:RES2"      },
	{ 188, 0, 127, "V:AMP"       },
	{ 189, 0, 127, "V:PAN"       },
	{ 192, 0,  22, "MOD1 SRC"    },
	{ 193, 0, 119, "MOD1 DST"    },
	{ 194, 0, 127, "MOD1 AMT"    },
	{ 195, 0,  22, "MOD2 SRC"    },
	{ 196, 0, 119, "MOD2A DST"   },
	{ 197, 0, 127, "MOD2A AMT"   },
	{ 198, 0, 119, "MOD2B DST"   },
	{ 199, 0, 127, "MOD2B AMT"   },
	{ 200, 0,  22, "MOD3 SRC"    },
	{ 201, 0, 119, "MOD3A DST"   },
	{ 202, 0, 127, "MOD3A AMT"   },
	{ 203, 0, 119, "MOD3B DST"   },
	{ 204, 0, 127, "MOD3B AMT"   },
	{ 205, 0, 119, "MOD3C DST"   },
	{ 206, 0, 127, "MOD3C AMT"   },
	{ 207, 0, 119, "LFO1 DEST"   },
	{ 208, 0, 127, "LFO1 AMT"    },
	{ 209, 0, 119, "LFO2 DEST"   },
	{ 210, 0, 127, "LFO2 AMT"    },
	{ 212, 0, 127, "PHAS MIX"    },
	{ 213, 0, 127, "PHAS MIX"    },
	{ 214, 0, 127, "PHAS RATE"   },
	{ 215, 0, 127, "PHAS DEPTH"  },
	{ 216, 0, 127, "PHAS FREQ"   },
	{ 217, 0, 127, "PHAS FB"     },
	{ 218, 0, 127, "PHAS SPRD"   },
	{ 220, 0, 127, "EQ LOW G"    },
	{ 221, 0, 127, "EQ MID G"    },
	{ 222, 0, 127, "EQ HIGH G"   },
	{ 223, 0, 127, "EQ MID F"    },
	{ 224, 0, 127, "EQ MID Q"    },
	{ 225, 0, 127, "BOOST INT"   },
	{ 226, 0, 127, "BOOST TUNE"  },
	{ 228, 0,  11, "DIST TYPE"   },
	{ 229, 0, 127, "DIST INT"    },
	{ 231, 0,  22, "MOD4 SRC"    },
	{ 232, 0, 119, "MOD4 DST"    },
	{ 233, 0, 127, "MOD4 AMT"    },
	{ 234, 0,  22, "MOD5 SRC"    },
	{ 235, 0, 119, "MOD5 DST"    },
	{ 236, 0, 127, "MOD5 AMT"    },
	{ 237, 0,  22, "MOD6 SRC"    },
	{ 238, 0, 119, "MOD6 DST"    },
	{ 239, 0, 127, "MOD6 AMT"    }
};

void MidiLearnParamInfo (u8 ucByte, char *pNameOut, unsigned nCap, s16 &outMin, s16 &outMax)
{
	const unsigned n = (unsigned) (sizeof (s_MLParams) / sizeof (s_MLParams[0]));
	for (unsigned i = 0; i < n; i++)
	{
		if (s_MLParams[i].ucByte == ucByte)
		{
			MLCopyStr (pNameOut, s_MLParams[i].pName, nCap);
			outMin = s_MLParams[i].sMin;
			outMax = s_MLParams[i].sMax;
			return;
		}
	}
	char buf[20];
	buf[0] = 'P'; buf[1] = 'A'; buf[2] = 'R'; buf[3] = ' ';
	buf[4] = (char) ('0' + (ucByte / 100u));
	buf[5] = (char) ('0' + ((ucByte / 10u) % 10u));
	buf[6] = (char) ('0' + (ucByte % 10u));
	buf[7] = '\0';
	MLCopyStr (pNameOut, buf, nCap);
	outMin = 0;
	outMax = 127;
}

void MidiLearnSetClear (TMidiLearnSet &set)
{
	set.ucCount = 0;
	MLZero (set.Entries, sizeof (set.Entries));
}

void MidiLearnSetRecount (TMidiLearnSet &set)
{
	u8 cnt = 0;
	for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
	{
		if (set.Entries[i].ucUsed) cnt++;
	}
	set.ucCount = cnt;
}

int MidiLearnFindTarget (const TMidiLearnSet &set, u8 ucTarget, u8 ucParam, u8 ucPart)
{
	for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
	{
		const TMidiLearnEntry &e = set.Entries[i];
		if (!e.ucUsed) continue;
		if (e.ucTarget == ucTarget && e.ucParam == ucParam && e.ucPart == ucPart)
			return (int) i;
	}
	return -1;
}

int MidiLearnUpsert (TMidiLearnSet &set, const TMidiLearnEntry &eIn, int nEditIdx)
{
	TMidiLearnEntry e = eIn;
	e.ucUsed = 1;
	MidiLearnClampEntry (e);

	if (nEditIdx >= 0 && nEditIdx < MIDI_LEARN_MAX_ENTRIES)
	{
		set.Entries[nEditIdx] = e;
		for (unsigned k = 0; k < MIDI_LEARN_MAX_ENTRIES; k++)
		{
			if (k == (unsigned) nEditIdx || !set.Entries[k].ucUsed) continue;
			if (set.Entries[k].ucTarget == e.ucTarget &&
			    set.Entries[k].ucParam  == e.ucParam  &&
			    set.Entries[k].ucPart   == e.ucPart)
			{
				MidiLearnDelete (set, (int) k);
				if ((int) k < nEditIdx) nEditIdx--;
				break;
			}
		}
		MidiLearnSetRecount (set);
		return nEditIdx;
	}

	int existing = MidiLearnFindTarget (set, e.ucTarget, e.ucParam, e.ucPart);
	if (existing >= 0)
	{
		set.Entries[existing] = e;
		MidiLearnSetRecount (set);
		return existing;
	}

	for (unsigned i = 0; i < MIDI_LEARN_MAX_ENTRIES; i++)
	{
		if (!set.Entries[i].ucUsed)
		{
			set.Entries[i] = e;
			MidiLearnSetRecount (set);
			return (int) i;
		}
	}
	return -1;
}

void MidiLearnDelete (TMidiLearnSet &set, int nIdx)
{
	if (nIdx < 0 || nIdx >= MIDI_LEARN_MAX_ENTRIES) return;
	if (!set.Entries[nIdx].ucUsed) return;
	MLZero (&set.Entries[nIdx], sizeof (TMidiLearnEntry));

	// Compact active entries so MAPPINGS list has no gaps
	unsigned w = 0;
	for (unsigned r = 0; r < MIDI_LEARN_MAX_ENTRIES; r++)
	{
		if (set.Entries[r].ucUsed)
		{
			if (w != r)
			{
				set.Entries[w] = set.Entries[r];
				MLZero (&set.Entries[r], sizeof (TMidiLearnEntry));
			}
			w++;
		}
	}
	set.ucCount = (u8) w;
}

void MidiLearnInitLibrary (TMidiLearnSet sets[MIDI_LEARN_LIB_SLOTS])
{
	MLZero (sets, sizeof (TMidiLearnSet) * MIDI_LEARN_LIB_SLOTS);
	sets[0].ucUsed = 1;
	MLCopyStr (sets[0].szName, "DEFAULT", sizeof (sets[0].szName));
	sets[0].ucCount = 0;
}

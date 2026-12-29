//
// midi_learn.h - EssenceX MIDI Learn mapping engine & Librarian data types
//
// Portable C++ header (no Circle UI dependency) so host unit tests can
// compile midi_learn.cpp directly.
//
#ifndef _essencex_midi_learn_h
#define _essencex_midi_learn_h

#include <circle/types.h>

#define MIDI_LEARN_MAX_ENTRIES	32
#define MIDI_LEARN_LIB_SLOTS	16

enum EMidiLearnTarget
{
	MLT_NONE = 0,
	MLT_SYNTH_PARAM,	// ucParam = patch byte 0..255, ucPart = 0 (ACTIVE) or 1..4 (P1..P4)
	MLT_PART_VOL,		// ucPart = 0 (ACTIVE) or 1..4 (P1..P4), [0..127]
	MLT_PART_PAN,		// ucPart = 0 (ACTIVE) or 1..4 (P1..P4), [0..127]
	MLT_PART_MUTE,		// ucPart = 0 (ACTIVE) or 1..4 (P1..P4), [0..1]
	MLT_PART_SOLO,		// ucPart = 0 (ACTIVE) or 1..4 (P1..P4), [0..1]
	MLT_LIVE_CUT,		// ucPart = 0 (ACTIVE) or 1..4 (P1..P4), [-64..63]
	MLT_LIVE_DJFLT,		// global post-mix DJ filter, [-64..63]
	MLT_LIVE_SPACE,		// global SPACE dub wash, [0..100]
	MLT_LIVE_DECAY,		// global DECAY offset, [-64..63]
	MLT_LIVE_BPM,		// global tempo, [40..240]
	MLT_LIVE_MUTE,		// ucParam = mute bit 0..5 (P1..P4, BD, DRUM), [0..1]
	MLT_LIVE_ROLL,		// global ROLL momentary, [0..1]
	MLT_LIVE_FILL,		// global FILL momentary, [0..1]
	MLT_LIVE_RST_FX,	// global RST FX trigger on rising edge, [0..1]
	MLT_OUT_GAIN		// digital output gain %, [0..100]
};

struct TMidiLearnEntry
{
	u8   ucUsed;		// 1 = active
	u8   ucDisabled;	// 0 = enabled (ON), 1 = temporarily bypassed (OFF)
	u8   ucMidiCh;		// 0 = ANY, 1..16 = specific MIDI channel
	u8   ucCC;		// 0..127, or 0xFF = waiting/not learned yet
	u8   ucTarget;		// EMidiLearnTarget
	u8   ucParam;		// patch byte (0..255) or live mute bit (0..5)
	u8   ucPart;		// 0 = ACTIVE, 1..4 = P1..P4
	s16  sSysMin;		// system-enforced minimum
	s16  sSysMax;		// system-enforced maximum
	s16  sUserMin;		// user-clamped minimum (sSysMin <= sUserMin <= sUserMax)
	s16  sUserMax;		// user-clamped maximum (sUserMin <= sUserMax <= sSysMax)
	char szName[20];	// NUL-terminated human-readable control name
};

struct TMidiLearnSet
{
	u8              ucUsed;		// 1 = populated
	char            szName[17];	// 16 chars + NUL
	u8              ucCount;	// active entry count
	TMidiLearnEntry Entries[MIDI_LEARN_MAX_ENTRIES];
};

void MidiLearnClampEntry (TMidiLearnEntry &e);
int  MidiLearnMapCC (const TMidiLearnEntry &e, u8 ucCCVal);
void MidiLearnParamInfo (u8 ucByte, char *pNameOut, unsigned nCap, s16 &outMin, s16 &outMax);
void MidiLearnSetClear (TMidiLearnSet &set);
void MidiLearnSetRecount (TMidiLearnSet &set);
int  MidiLearnFindTarget (const TMidiLearnSet &set, u8 ucTarget, u8 ucParam, u8 ucPart);
int  MidiLearnUpsert (TMidiLearnSet &set, const TMidiLearnEntry &e, int nEditIdx = -1);
void MidiLearnDelete (TMidiLearnSet &set, int nIdx);
void MidiLearnInitLibrary (TMidiLearnSet sets[MIDI_LEARN_LIB_SLOTS]);

#endif

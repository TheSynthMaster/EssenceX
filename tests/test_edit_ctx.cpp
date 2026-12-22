// Host unit test suite for EssenceX editing context, clipboard, history & double-tap
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../os/edit_ctx.h"

static void FillPatch (ec_u8 p[256], ec_u8 base)
{
	for (unsigned i = 0; i < 256; i++) p[i] = (ec_u8) ((base + i) & 0x7F);
}

static void test_primary_param_registry ()
{
	TPrimaryParamDef d;
	assert (EditGetPrimaryParam (EE_OSC, 0, d) && d.ucMin <= d.ucMax && d.ucStep > 0 && d.pElemName && d.pParamName);
	assert (EditGetPrimaryParam (EE_OSC, 1, d) && d.ucMin <= d.ucMax && d.ucStep > 0);
	assert (EditGetPrimaryParam (EE_OSC, 2, d) && d.ucMin <= d.ucMax && d.ucStep > 0);
	assert (EditGetPrimaryParam (EE_FILTER, 0, d) && d.ucByte == 40);
	assert (EditGetPrimaryParam (EE_FILTER, 1, d) && d.ucByte == 41);
	assert (EditGetPrimaryParam (EE_ENV, 0, d) && d.ucByte == 59);
	assert (EditGetPrimaryParam (EE_ENV, 1, d) && d.ucByte == 54);
	assert (EditGetPrimaryParam (EE_LFO, 0, d) && d.ucByte == 67);
	assert (EditGetPrimaryParam (EE_LFO, 1, d) && d.ucByte == 79);
	assert (EditGetPrimaryParam (EE_LFO, 2, d) && d.ucByte == 135);
	for (int s = 0; s < 9; s++)
		assert (EditGetPrimaryParam (EE_MOD_SLOT, s, d) && d.ucStep > 0);
	assert (EditGetPrimaryParam (EE_FX, 0, d) && d.ucByte == 113);
	assert (EditGetPrimaryParam (EE_FX, 1, d) && d.ucByte == 105);
	assert (EditGetPrimaryParam (EE_FX, 2, d) && d.ucByte == 212);
	assert (EditGetPrimaryParam (EE_ARP, 0, d) && d.ucStep > 0);
	assert (!EditGetPrimaryParam (EE_NONE, 0, d));
	printf ("[PASS] test_primary_param_registry\n");
}

static void test_edit_history ()
{
	CEditHistory h;
	assert (!h.CanUndo () && !h.CanRedo ());

	ec_u8 a[256], b[256], c[256], d[256];
	FillPatch (a, 1);
	memcpy (b, a, 256); b[40] = 50;
	memcpy (c, b, 256); c[40] = 80;
	memcpy (d, c, 256); d[40] = 100;

	// Identical before/after ignored
	h.Push (0, a, a, "NOOP", 100, 40);
	assert (!h.CanUndo ());

	// Gesture grouping within 600 ms on same part & groupKey
	h.Push (0, a, b, "FILT 1", 100, 40);
	h.Push (0, b, c, "FILT 1", 300, 40);
	assert (h.GetUndoDepth () == 1);

	// Beyond 600 ms creates new entry
	h.Push (0, c, d, "FILT 1", 1000, 40);
	assert (h.GetUndoDepth () == 2);

	// Undo returns merged c->d first, then a->c
	const TEditHistoryEntry *e = h.Undo ();
	assert (e && e->Before[40] == 80 && e->After[40] == 100);
	assert (h.CanRedo () && h.GetRedoDepth () == 1);

	// New edit after Undo invalidates Redo branch
	ec_u8 x[256];
	memcpy (x, c, 256); x[41] = 33;
	h.Push (0, c, x, "PASTE", 1200, -1);
	assert (!h.CanRedo () && h.GetUndoDepth () == 2);

	// Redo after Undo works
	e = h.Undo ();
	assert (e && e->After[41] == 33);
	e = h.Redo ();
	assert (e && e->After[41] == 33);

	// Capacity eviction keeps most recent EDIT_HISTORY_MAX entries
	h.Clear ();
	ec_u8 prev[256], next[256];
	FillPatch (prev, 0);
	for (unsigned i = 0; i < EDIT_HISTORY_MAX + 5; i++)
	{
		memcpy (next, prev, 256);
		next[40] = (ec_u8) ((i + 1) & 0x7F);
		h.Push (0, prev, next, "STEP", 10000 + i * 1000, -1);
		memcpy (prev, next, 256);
	}
	assert (h.GetUndoDepth () == EDIT_HISTORY_MAX);
	printf ("[PASS] test_edit_history\n");
}

static void test_clipboard ()
{
	ec_u8 src[256], dst[256], origDst[256];
	FillPatch (src, 10);
	FillPatch (dst, 60);
	memcpy (origDst, dst, 256);

	TEditClipboard clip;
	memset (&clip, 0, sizeof (clip));

	// Element copy: LFO 1 -> LFO 2 slice isolation
	assert (EditClipboardCopy (clip, EE_LFO, 0, CS_ELEMENT, 0, src));
	assert (strcmp (clip.Label, "LFO 1 - PART 1") == 0);
	// Mutate src after copy -> clipboard must remain independent!
	src[67] = 127;
	assert (clip.Data[67] != 127);

	// Incompatible destinations rejected
	assert (!EditClipboardCompatible (clip, EE_FILTER, 0, CS_ELEMENT));
	assert (!EditClipboardCompatible (clip, EE_OSC, 0, CS_ELEMENT));
	assert (!EditClipboardPaste (clip, EE_FILTER, 0, dst));
	assert (memcmp (dst, origDst, 256) == 0);

	// Compatible paste: LFO 1 -> LFO 2 changes ONLY LFO 2 bytes (79..86, 209..210)
	unsigned nCopied = 0;
	assert (EditClipboardPaste (clip, EE_LFO, 1, dst, &nCopied));
	assert (nCopied == 10);
	assert (dst[79] == clip.Data[67]);
	assert (dst[40] == origDst[40]); // Filter untouched!
	assert (dst[17] == origDst[17]); // OSC 1 untouched!
	assert (dst[59] == origDst[59]); // AMP ENV untouched!

	// Confirmation prompt formatting
	char prompt[64];
	EditFormatPastePrompt (clip, EE_LFO, 1, 1, prompt, sizeof (prompt));
	assert (strstr (prompt, "LFO 1") && strstr (prompt, "LFO 2") && strstr (prompt, "P2"));

	// Page copy: ALL LFOs
	assert (EditClipboardCopy (clip, EE_LFO, 0, CS_PAGE, 0, src));
	assert (strcmp (clip.Label, "ALL LFOs - PART 1") == 0);

	// Full Part copy (256 bytes exact)
	assert (EditClipboardCopy (clip, EE_PART, 0, CS_PAGE, 0, src));
	assert (strcmp (clip.Label, "PART 1") == 0);
	assert (EditClipboardPaste (clip, EE_PART, 2, dst, &nCopied));
	assert (nCopied == 256 && memcmp (dst, src, 256) == 0);

	EditFormatPastePrompt (clip, EE_PART, 2, 2, prompt, sizeof (prompt));
	assert (strcmp (prompt, "REPLACE PART 3 WITH PART 1?") == 0);

	// SEQ copy explicitly unsupported (steps live in CArpSequencer)
	assert (!EditClipboardCopy (clip, EE_SEQ, 0, CS_PAGE, 0, src));
	printf ("[PASS] test_clipboard\n");
}

static void test_copy_double_tap ()
{
	CCopyDoubleTap dt;
	// Single tap: press at 100, poll at 250 -> 0, poll at 450 -> 1
	assert (dt.OnPress (100) == 0);
	assert (dt.Poll (250) == 0);
	assert (dt.Poll (450) == 1);
	assert (dt.Poll (500) == 0);

	// Double tap: press at 1000, press again at 1200 -> 2 (no trailing single tap!)
	assert (dt.OnPress (1000) == 0);
	assert (dt.OnPress (1200) == 2);
	assert (dt.Poll (2000) == 0);
	printf ("[PASS] test_copy_double_tap\n");
}

int main ()
{
	test_primary_param_registry ();
	test_edit_history ();
	test_clipboard ();
	test_copy_double_tap ();
	printf ("ALL 4 TEST SUITES PASSED!\n");
	return 0;
}

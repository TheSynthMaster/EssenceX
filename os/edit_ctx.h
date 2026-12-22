//
// edit_ctx.h - EssenceX Global Editing Context:
//              * Logical element selection & Primary Parameter Registry (DECK/INC)
//              * Typed internal clipboard (Element & Page scopes, Part copy)
//              * Global multi-level Undo / Redo history with gesture grouping
//
// Pure C/C++ (no Circle dependency) so it can be unit-tested on the host!
//
#ifndef _essence_edit_ctx_h
#define _essence_edit_ctx_h

#include <stdint.h>

typedef uint8_t  ec_u8;
typedef uint32_t ec_u32;

// Logical element categories matching EssenceX pages & Virus/InfeKt patch layout
enum EEditElemType
{
	EE_NONE = 0,
	EE_PART,	// Full 256-byte patch for a Part (Multi page)
	EE_OSC,		// Instance 0=OSC1, 1=OSC2, 2=MIX/SUB/NOISE
	EE_FILTER,	// Instance 0=FILTER 1, 1=FILTER 2 / SAT
	EE_ENV,		// Instance 0=AMP ENV, 1=FILT ENV
	EE_LFO,		// Instance 0=LFO 1, 1=LFO 2, 2=LFO 3
	EE_MOD_SLOT,	// Instance 0..8 (6 slots / 9 assignments)
	EE_FX,		// Instance 0=D/R/S, 1=CHORUS, 2=PHASER/DRIVE
	EE_ARP,		// Arpeggiator section (instance 0)
	EE_SEQ		// Sequencer metadata (patch-owned placeholder; real steps live in CArpSequencer)
};

enum EClipScope
{
	CS_EMPTY = 0,
	CS_ELEMENT,	// Single logical element (short COPY)
	CS_PAGE		// Complete logical section (double COPY)
};

enum EEditParamKind
{
	EP_CONTINUOUS = 0,
	EP_DISCRETE
};

// Centralized Primary Parameter Registry entry (used by DECK & INC)
struct TPrimaryParamDef
{
	EEditElemType	eType;
	int		nInstance;
	ec_u8		ucByte;		// Virus/InfeKt patch byte offset
	ec_u8		ucMin;
	ec_u8		ucMax;
	ec_u8		ucStep;		// Step per INC/DECK press
	EEditParamKind	eKind;
	const char	*pElemName;	// e.g. "OSC 1", "LFO 2", "FILT 1"
	const char	*pParamName;	// e.g. "SHAPE", "CUTOFF", "RATE"
};

// Typed Clipboard Snapshot (completely self-contained, zero external pointers!)
struct TEditClipboard
{
	EClipScope	eScope;
	EEditElemType	eType;
	unsigned	nSrcPart;	// 0..3
	unsigned	nSrcIdx;	// element index within page
	ec_u8		Data[256];	// full snapshot copy of source patch at copy time
	unsigned	nByteCount;	// number of bytes in selected slice (metadata)
	char		Label[40];	// human-readable description e.g. "OSC 1 - PART 1"
};

// Global Undo/Redo History Entry (atomic before/after patch snapshot)
#define EDIT_HISTORY_MAX 24

struct TEditHistoryEntry
{
	unsigned	nPart;		// 0..3 target part
	ec_u8		Before[256];
	ec_u8		After[256];
	char		Label[32];	// short description e.g. "CUTOFF", "PASTE OSC 1"
	ec_u32		nTimestampMs;	// for grouping continuous encoder gestures
	int		nGroupKey;	// -1 = never merge; >=0 = merge key (e.g. byte offset)
};

class CEditHistory
{
public:
	CEditHistory ();

	void Clear ();

	// Push an atomic edit (invalidates redo branch).
	// If bMergeable and same part/groupKey within 600ms, updates top entry's After[] only!
	void Push (unsigned nPart, const ec_u8 pBefore[256], const ec_u8 pAfter[256],
		   const char *pLabel, ec_u32 nNowMs, int nGroupKey = -1);

	bool CanUndo () const { return m_nCount > 0 && m_nCursor > 0; }
	bool CanRedo () const { return m_nCursor < m_nCount; }

	const TEditHistoryEntry *Undo ();
	const TEditHistoryEntry *Redo ();

	unsigned GetUndoDepth () const { return m_nCursor; }
	unsigned GetRedoDepth () const { return (m_nCount > m_nCursor) ? (m_nCount - m_nCursor) : 0; }

private:
	TEditHistoryEntry	m_Entries[EDIT_HISTORY_MAX];
	unsigned		m_nCount;	// total valid entries [0..EDIT_HISTORY_MAX]
	unsigned		m_nCursor;	// next slot to write; undo reads [m_nCursor - 1]
};

// Registry & Clipboard pure functions
bool EditGetPrimaryParam (EEditElemType eType, int nInstance, TPrimaryParamDef &outDef);
const char *EditElemLabel (EEditElemType eType, int nInstance, EClipScope eScope, char *pBuf, unsigned nMax);

// Copy current patch slice into typed clipboard (never mutates source patch!)
bool EditClipboardCopy (TEditClipboard &Clip, EEditElemType eType, int nInstance,
			EClipScope eScope, unsigned nPart, const ec_u8 pSrcPatch[256]);

// Check compatibility between clipboard and destination element/scope
bool EditClipboardCompatible (const TEditClipboard &Clip, EEditElemType eDstType,
			      int nDstInstance, EClipScope eDstScope);

// Paste ONLY the compatible byte slice from clipboard into pDstPatch (returns false if incompatible).
bool EditClipboardPaste (const TEditClipboard &Clip, EEditElemType eDstType,
			 int nDstInstance, ec_u8 pDstPatch[256], unsigned *pOutBytesCopied = 0);

// Format confirmation prompt for destructive Paste (e.g. "PASTE OSC 1 TO PART 2?")
void EditFormatPastePrompt (const TEditClipboard &Clip, EEditElemType eDstType,
			    int nDstInstance, unsigned nDstPart, char *pOut, unsigned nMax);

// Double-press Copy detector (300 ms window)
class CCopyDoubleTap
{
public:
	CCopyDoubleTap ();
	void Reset ();

	// Call when COPY button is pressed. Returns 0 (pending single tap - wait up to 300ms),
	// 2 (immediate double tap!).
	int OnPress (ec_u32 nNowMs);

	// Poll every loop tick. Returns 1 when pending single tap times out (> 300ms), else 0.
	int Poll (ec_u32 nNowMs);

private:
	bool	m_bPending;
	ec_u32	m_nFirstPressMs;
};

#endif

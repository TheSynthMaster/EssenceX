#ifndef _help_h
#define _help_h

#include "i18n.h"
#include "ui.h"

struct THelpEntry
{
	const char *pTitle;
	const char *pBody;
};

// Resolves a contextual, translated help entry for ANY screen, tab, sub-tab, or control
// touched at (nX, nY) while Help Mode is active.
void HelpResolve (const TUIState &State, unsigned nX, unsigned nY,
		  char *pTitleOut, unsigned nTitleMax,
		  char *pBodyOut, unsigned nBodyMax);

#endif

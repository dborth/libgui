/****************************************************************************
 * libgui
 *
 * Daryl Borth 2009-2026
 * GuiKeyboard.h
 ***************************************************************************/
#pragma once

#include "libgui/Gui.h"

constexpr int KB_ROWS = 4;
constexpr int KB_COLUMNS = 11;

//!Unshifted/shifted character pair for a single keyboard key.
typedef struct _keytype {
	char ch;      //!< Unshifted character
	char chShift; //!< Character produced while shift/caps is active
} Key;

//!On-screen keyboard
//!\ingroup grp_core
class GuiKeyboard : public GuiWindow
{
	public:
		//!\param t Initial text buffer contents (copied into kbtextstr), or nullptr for empty
		//!\param m Size of the caller's buffer; typing stops at this or sizeof(kbtextstr), whichever is smaller
		GuiKeyboard(char * t, uint32_t m);
		~GuiKeyboard();
		void update(InputController * c);
		char kbtextstr[256] = {}; //!< Current entered text - read this after the keyboard closes
	protected:
		//!\cond INTERNAL
		uint32_t kbtextmaxlen;
		int shift;
		int caps;
		GuiText * kbText;
		GuiShape * backdrop;
		GuiShape * keyTextbox;
		GuiShape * keyCapsShape;
		GuiShape * keyShiftShape;
		GuiShape * keyBackShape;
		GuiShape * keySpaceShape;
		GuiShape * keyShape[KB_ROWS][KB_COLUMNS];
		GuiText * keyCapsText;
		GuiButton * keyCaps;
		GuiText * keyShiftText;
		GuiButton * keyShift;
		GuiText * keyBackText;
		GuiButton * keyBack;
		GuiButton * keySpace;
		GuiButton * keyBtn[KB_ROWS][KB_COLUMNS];
		GuiText * keyTxt[KB_ROWS][KB_COLUMNS];
		GuiTrigger * trigA;
		Key keys[KB_ROWS][KB_COLUMNS]; //!< two chars = less space than one pointer
		//!\endcond
};

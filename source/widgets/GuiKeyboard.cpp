/****************************************************************************
 * libgui
 *
 * Daryl Borth 2009-2026
 * GuiKeyboard.cpp
 ***************************************************************************/

#include "libgui/Gui.h"
#include "GuiKeyboard.h"

#define KB_FONTSIZE 20

static GuiShape * KeyShape(int w)
{
	GuiShape * s = new GuiShape(w, 40);
	s->setStyle(GuiTheme::current().cardStyle());
	s->setCorners(GuiCorners(8));
	return s;
}

// Room for the text inside the field (the capsule's rounded ends take some of its width)
#define KB_TEXT_MAXWIDTH	360 // the field is 400 wide

//! Shows str in the text field. When it is too long for the field, the END is shown (that is
//! where the typing happens) with "..." in front of it - so a long path can be checked to the last
//! character instead of being cut off after the first few.
static void SetKeyboardText(GuiText * label, const char * str)
{
	label->setRawText(str);
	if(!str || label->getTextWidth() <= KB_TEXT_MAXWIDTH)
		return;

	char shown[3 + sizeof(GuiKeyboard::kbtextstr)];
	const char * p = str;
	while(*p != 0)
	{
		do p++; while((*p & 0xC0) == 0x80); // start of the next character (UTF-8)

		snprintf(shown, sizeof(shown), "...%s", p);
		label->setRawText(shown);
		if(label->getTextWidth() <= KB_TEXT_MAXWIDTH)
			return;
	}
}

GuiKeyboard::GuiKeyboard(char * t, uint32_t max)
{
	width = 540;
	height = 400;
	shift = 0;
	caps = 0;
	selectable = true;
	focus = 0; // allow focus
	alignmentHor = ALIGN_H::CENTRE;
	alignmentVert = ALIGN_V::MIDDLE;
	snprintf(kbtextstr, sizeof(kbtextstr), "%s", t ? t : "");
	// typing must stop at whichever of the caller's buffer and ours is smaller
	kbtextmaxlen = (max < sizeof(kbtextstr)) ? max : sizeof(kbtextstr);

	Key thekeys[KB_ROWS][KB_COLUMNS] = {
	{
		{'1','!'},
		{'2','@'},
		{'3','#'},
		{'4','$'},
		{'5','%'},
		{'6','^'},
		{'7','&'},
		{'8','*'},
		{'9','('},
		{'0',')'},
		{'\0','\0'}
	},
	{
		{'q','Q'},
		{'w','W'},
		{'e','E'},
		{'r','R'},
		{'t','T'},
		{'y','Y'},
		{'u','U'},
		{'i','I'},
		{'o','O'},
		{'p','P'},
		{'-','_'}
	},
	{
		{'a','A'},
		{'s','S'},
		{'d','D'},
		{'f','F'},
		{'g','G'},
		{'h','H'},
		{'j','J'},
		{'k','K'},
		{'l','L'},
		{';',':'},
		{'\'','"'}
	},

	{
		{'z','Z'},
		{'x','X'},
		{'c','C'},
		{'v','V'},
		{'b','B'},
		{'n','N'},
		{'m','M'},
		{',','<'},
		{'.','>'},
		{'/','?'},
		{'\0','\0'}
	}
	};
	memcpy(keys, thekeys, sizeof(thekeys));

	backdrop = new GuiShape(560, 400);
	backdrop->setStyle(GuiTheme::current().cardStyle());
	backdrop->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	backdrop->setPosition(0, -12);
	this->append(backdrop);

	keyTextbox = new GuiShape(400, 40);
	keyTextbox->setStyle(GuiTheme::current().panelStyle());
	keyTextbox->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	this->append(keyTextbox);

	kbText = new GuiText(nullptr, KB_FONTSIZE, GuiTheme::current().text);
	SetKeyboardText(kbText, kbtextstr);
	kbText->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	kbText->setPosition(0, 13);
	this->append(kbText);

	trigA = new GuiTrigger;
	trigA->setPrimaryTrigger();

	keyBackShape = KeyShape(80);
	keyBackText = new GuiText("Back", KB_FONTSIZE, GuiTheme::current().text);
	keyBack = new GuiButton(80, 40);
	keyBack->setImage(keyBackShape);
	keyBack->setLabel(keyBackText);
	keyBack->setTrigger(trigA);
	keyBack->setPosition(10*42+40, 0*42+80);
	keyBack->setEffectGrow();
	this->append(keyBack);

	keyCapsShape = KeyShape(80);
	keyCapsText = new GuiText("Caps", KB_FONTSIZE, GuiTheme::current().text);
	keyCaps = new GuiButton(80, 40);
	keyCaps->setImage(keyCapsShape);
	keyCaps->setLabel(keyCapsText);
	keyCaps->setTrigger(trigA);
	keyCaps->setPosition(0, 2*42+80);
	keyCaps->setEffectGrow();
	this->append(keyCaps);

	keyShiftShape = KeyShape(80);
	keyShiftText = new GuiText("Shift", KB_FONTSIZE, GuiTheme::current().text);
	keyShift = new GuiButton(80, 40);
	keyShift->setImage(keyShiftShape);
	keyShift->setLabel(keyShiftText);
	keyShift->setTrigger(trigA);
	keyShift->setPosition(21, 3*42+80);
	keyShift->setEffectGrow();
	this->append(keyShift);

	keySpaceShape = KeyShape(200);
	keySpace = new GuiButton(200, 40);
	keySpace->setImage(keySpaceShape);
	keySpace->setTrigger(trigA);
	keySpace->setPosition(0, 4*42+80);
	keySpace->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	keySpace->setEffectGrow();
	this->append(keySpace);

	char txt[2] = { 0, 0 };

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<KB_COLUMNS; j++)
		{
			if(keys[i][j].ch != '\0')
			{
				txt[0] = keys[i][j].ch;
				keyShape[i][j] = KeyShape(40);
				keyTxt[i][j] = new GuiText(txt, KB_FONTSIZE, GuiTheme::current().text);
				keyTxt[i][j]->setAlignment(ALIGN_H::CENTRE, ALIGN_V::MIDDLE);
				keyBtn[i][j] = new GuiButton(40, 40);
				keyBtn[i][j]->setImage(keyShape[i][j]);
				keyBtn[i][j]->setTrigger(trigA);
				keyBtn[i][j]->setLabel(keyTxt[i][j]);
				keyBtn[i][j]->setPosition(j*42+21*i+40, i*42+80);
				keyBtn[i][j]->setEffectGrow();
				this->append(keyBtn[i][j]);
			}
		}
	}
}

GuiKeyboard::~GuiKeyboard()
{
	delete kbText;
	delete backdrop;
	delete keyTextbox;
	delete keyCapsText;
	delete keyCapsShape;
	delete keyCaps;
	delete keyShiftText;
	delete keyShiftShape;
	delete keyShift;
	delete keyBackText;
	delete keyBackShape;
	delete keyBack;
	delete keySpaceShape;
	delete keySpace;
	delete trigA;

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<KB_COLUMNS; j++)
		{
			if(keys[i][j].ch != '\0')
			{
				delete keyShape[i][j];
				delete keyTxt[i][j];
				delete keyBtn[i][j];
			}
		}
	}
}

void GuiKeyboard::update(InputController * c)
{
	if(_elements.size() == 0 || (state == STATE::DISABLED && parentElement))
		return;

	for (uint8_t i = 0; i < _elements.size(); i++)
	{
		_elements.at(i)->update(c);
	}

	bool update = false;

	if(keySpace->getState() == STATE::CLICKED)
	{
		size_t len = strlen(kbtextstr);
		if(len < kbtextmaxlen-1)
		{
			kbtextstr[len] = ' ';
			kbtextstr[len+1] = '\0';
			SetKeyboardText(kbText, kbtextstr);
		}
		keySpace->setState(STATE::SELECTED, c->getChannel());
	}
	else if(keyBack->getState() == STATE::CLICKED)
	{
		size_t len = strlen(kbtextstr);
		if(len > 0)
		{
			// remove the whole last character, which may be several bytes (UTF-8)
			do len--; while(len > 0 && (kbtextstr[len] & 0xC0) == 0x80);
			kbtextstr[len] = '\0';
			SetKeyboardText(kbText, kbtextstr);
		}
		keyBack->setState(STATE::SELECTED, c->getChannel());
	}
	else if(keyShift->getState() == STATE::CLICKED)
	{
		shift ^= 1;
		keyShift->setState(STATE::SELECTED, c->getChannel());
		update = true;
	}
	else if(keyCaps->getState() == STATE::CLICKED)
	{
		caps ^= 1;
		keyCaps->setState(STATE::SELECTED, c->getChannel());
		update = true;
	}

	char txt[2] = { 0, 0 };

	startloop:

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<KB_COLUMNS; j++)
		{
			if(keys[i][j].ch != '\0')
			{
				if(update)
				{
					if(shift || caps)
						txt[0] = keys[i][j].chShift;
					else
						txt[0] = keys[i][j].ch;

					keyTxt[i][j]->setText(txt);
				}

				if(keyBtn[i][j]->getState() == STATE::CLICKED)
				{
					size_t len = strlen(kbtextstr);

					if(len < kbtextmaxlen-1)
					{
						if(shift || caps)
						{
							kbtextstr[len] = keys[i][j].chShift;
						}
						else
						{
							kbtextstr[len] = keys[i][j].ch;
						}
						kbtextstr[len+1] = '\0';
					}
					SetKeyboardText(kbText, kbtextstr);
					keyBtn[i][j]->setState(STATE::SELECTED, c->getChannel());

					if(shift)
					{
						shift ^= 1;
						update = true;
						goto startloop;
					}
				}
			}
		}
	}

	this->toggleFocus(c);

	if(focus) // only send actions to this window if it's in focus
	{
		// pad/joystick navigation
		if(c->right())
			this->moveSelectionHor(1);
		else if(c->left())
			this->moveSelectionHor(-1);
		else if(c->down())
			this->moveSelectionVert(1);
		else if(c->up())
			this->moveSelectionVert(-1);
	}
}

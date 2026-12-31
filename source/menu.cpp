/****************************************************************************
 * libgui Template
 * Daryl Borth 2009-2026
 * menu.cpp
 * Menu flow routines - handles all menu logic
 ***************************************************************************/

#include <stdio.h>
#include <math.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#include "libgui/Gui.h"
#include "widgets/GuiWidgets.h"
#include "drivers/Platform.h"

#ifdef __WIIU__
#include "drivers/wut/WutInputDriver.h"
#endif

#include "menu.h"
#include "shapesdemo.h"
#include "layoutdemo.h"
#include "controllerdemo.h"
#include "demo.h"
#include "filelist.h"
#include "filebrowser.h"

static GuiImageData * pointer[4];
// Puts a "Go Back" button in the bottom left corner. B also presses it
static GuiButton& AddBackButton(UiScope& ui, GuiWindow& w, GuiTrigger * trigB)
{
	GuiTextButton& b = ui.button("Go Back").size(180, 48);
	b.setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);
	b.setPosition(40, -28);
	b.setTrigger(trigB);
	w.append(&b);
	return b;
}

static GuiLabel& AddTitle(UiScope& ui, GuiWindow& w, const char * text)
{
	GuiLabel& title = ui.label(text).fontSize(28);
	title.setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	title.setPosition(40, 32);
	w.append(&title);
	return title;
}

void DefaultSettings();

static GuiImage cursorImg[4];
static GuiImage * bgImg = nullptr;
static GuiSound * bgMusic = nullptr;
static GuiWindow * mainWindow = nullptr;

/****************************************************************************
 * UpdateGui
 *
 * Single-threaded GUI update primitive. Performs exactly one frame step,
 * updates the platform input, applies it to the element tree, draws,
 * and renders. Checks the canonical global exit signals and handles the
 * fade-out-on-exit transition before signaling the caller to stop.
 ***************************************************************************/
bool UpdateGui()
{
	if (!mainWindow)
		return true;

	int i;
	platform->getInput()->update();

	for(i = 3; i >= 0; i--)
		mainWindow->update(controller[i]);

	mainWindow->draw();

	for(i = 3; i >= 0; i--)
	{
		if(controller[i]->getPadData().validPointer)
		{
			// The art is cropped to the hand: the point, which it also turns about, is a fifth of its width left of
			// its centre and 5/14 of its height above
			const float angle = controller[i]->getPadData().cursor_angle * 0.0174532925f;
			const float offsetX = cursorImg[i].getWidth() * 0.2f;
			const float offsetY = cursorImg[i].getHeight() * (5.0f / 14.0f);
			const float centreX = controller[i]->getPadData().cursor_x + offsetX * cosf(angle) - offsetY * sinf(angle);
			const float centreY = controller[i]->getPadData().cursor_y + offsetX * sinf(angle) + offsetY * cosf(angle);
			cursorImg[i].setPosition(lroundf(centreX) - cursorImg[i].getWidth() / 2, lroundf(centreY) - cursorImg[i].getHeight() / 2);
			cursorImg[i].setAngle(controller[i]->getPadData().cursor_angle);
			cursorImg[i].draw();
		}
	}

	platform->getVideo()->render();

	SystemEvent event = platform->getSystemEvent();

	if(platform->isExiting() || event == SystemEvent::ShutdownRequested)
	{
		bool skipFade = false;
#ifdef __WIIU__
		skipFade = (event == SystemEvent::ShutdownRequested);
#endif

		if(!skipFade)
		{
			for(i = 0; i <= 255; i += 15)
			{
				mainWindow->draw();
				platform->getVideo()->getImageRenderer()->drawRectangle(0,0,platform->getVideo()->getScreenWidth(),platform->getVideo()->getScreenHeight(),(PixelColor){0, 0, 0, (uint8_t)i});
				platform->getVideo()->render();
			}
		}
		return false;
	}

	return true;
}

/****************************************************************************
 * WindowPrompt
 *
 * Displays a prompt window to user, with information, an error message, or
 * presenting a user with a choice
 ***************************************************************************/
int
WindowPrompt(const char *title, const char *msg, const char *btn1Label, const char *btn2Label)
{
	int choice = -1;

	UiScope ui;
	GuiWindow promptWindow(448, 260);
	promptWindow.setAlignment(ALIGN_H::CENTRE, ALIGN_V::MIDDLE);

	GuiLabel& message = ui.label(msg).fontSize(20);
	message.setWrap(true, 400);

	GuiTextButton& btn1 = ui.button(btn1Label).size(170, 48);
	GuiTextButton& btn2 = ui.button(btn2Label ? btn2Label : "").size(170, 48);
	GuiRow& buttons = ui.row();
	buttons.gap(20);
	buttons.add(btn1);
	if(btn2Label)
		buttons.add(btn2);
	btn1.setState(STATE::SELECTED);

	promptWindow.append(&ui.card().selectable(false).size(448, 260).pad(24, 20)
		.add(ui.column().align(LAYOUT_ALIGN::CENTRE)
			.add(ui.label(title).fontSize(26))
			.addSpace()
			.add(message)
			.addSpace()
			.add(buttons), GuiItem().stretch()));

	promptWindow.setEffect(EFFECT::SLIDE_TOP | EFFECT::SLIDE_IN, 50);
	mainWindow->setState(STATE::DISABLED);
	mainWindow->appendWithAutoRemove(&promptWindow);
	mainWindow->changeFocus(&promptWindow);

	while(choice == -1)
	{
		if(!UpdateGui()) return -1;

		if(btn1.getState() == STATE::CLICKED)
			choice = 1;
		else if(btn2.getState() == STATE::CLICKED)
			choice = 0;
	}

	promptWindow.setEffect(EFFECT::SLIDE_TOP | EFFECT::SLIDE_OUT, 50);
	while(promptWindow.getEffect() > 0)
	{
		if(!UpdateGui()) return choice;
	}

	mainWindow->setState(STATE::DEFAULT);
	return choice;
}

/****************************************************************************
 * OnScreenKeyboard
 *
 * Opens an on-screen keyboard window, with the data entered being stored
 * into the specified variable.
 ***************************************************************************/
static void OnScreenKeyboard(char * var, uint16_t maxlen)
{
	int save = -1;

	GuiKeyboard keyboard(var, maxlen);

	UiScope ui;
	GuiTextButton& okBtn = ui.button("OK").size(180, 48);
	okBtn.setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);
	okBtn.setPosition(25, -30);
	GuiTextButton& cancelBtn = ui.button("Cancel").size(180, 48);
	cancelBtn.setAlignment(ALIGN_H::RIGHT, ALIGN_V::BOTTOM);
	cancelBtn.setPosition(-25, -30);
	keyboard.append(&okBtn);
	keyboard.append(&cancelBtn);

	mainWindow->setState(STATE::DISABLED);
	mainWindow->appendWithAutoRemove(&keyboard);
	mainWindow->changeFocus(&keyboard);

	while(save == -1)
	{
		if(!UpdateGui()) return;

		if(okBtn.getState() == STATE::CLICKED)
			save = 1;
		else if(cancelBtn.getState() == STATE::CLICKED)
			save = 0;
	}

	if(save)
	{
		snprintf(var, maxlen, "%s", keyboard.kbtextstr);
	}

	mainWindow->setState(STATE::DEFAULT);
}

/****************************************************************************
 * MenuBrowseDevices
 ***************************************************************************/
static int MenuBrowseDevices()
{
	int i;

	// populate initial directory listing
	if(ParseDeviceList() <= 0)
	{
		int choice = WindowPrompt(
		"Error",
		"No devices detected.",
		"Retry",
		"Check Settings");

		if(choice)
			return MENU_BROWSE_DEVICES;
		else
			return MENU_SETTINGS;
	}

	int menu = MENU_NONE;

	UiScope ui;
	GuiTrigger trigB;
	trigB.setSecondaryTrigger();

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	AddTitle(ui, w, "Browse Files");
	GuiButton& backBtn = AddBackButton(ui, w, &trigB);

	GuiFileBrowser fileBrowser(552, 248);
	fileBrowser.setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	fileBrowser.setPosition(0, 96);

	mainWindow->appendWithAutoRemove(&fileBrowser);
	mainWindow->appendWithAutoRemove(&w);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		// A device was inserted/removed since the last check - refresh the listing
		if(browserDeviceListChanged)
		{
			browserDeviceListChanged = false;
			if(ParseDirectory() <= 0 && browserErrorMsg[0] != '\0')
			{
				WindowPrompt("Error", browserErrorMsg, "OK", nullptr);
				browserErrorMsg[0] = '\0';
			}
			fileBrowser.resetState();
			if(browser.numEntries > 0)
				fileBrowser.fileList[0]->setState(STATE::SELECTED);
			fileBrowser.triggerUpdate();
		}

		// update file browser based on arrow buttons
		// set MENU_EXIT if A button pressed on a file
		for(i=0; i < FILE_PAGESIZE; i++)
		{
			if(fileBrowser.fileList[i]->getState() == STATE::CLICKED)
			{
				fileBrowser.fileList[i]->resetState();
				// check corresponding browser entry
				if(browserList[browser.selIndex].isdir)
				{
					if(BrowserChangeFolder() > 0)
					{
						fileBrowser.resetState();
						fileBrowser.fileList[0]->setState(STATE::SELECTED);
						fileBrowser.triggerUpdate();
					}
					else
					{
						if(browserErrorMsg[0] != '\0')
						{
							WindowPrompt("Error", browserErrorMsg, "OK", nullptr);
							browserErrorMsg[0] = '\0';
						}
						menu = MENU_BROWSE_DEVICES;
						break;
					}
				}
				else
				{
					mainWindow->setState(STATE::DISABLED);
					// load file
					mainWindow->setState(STATE::DEFAULT);
				}
			}
		}
		if(backBtn.getState() == STATE::CLICKED)
			menu = MENU_SETTINGS;
	}

	return menu;
}

/****************************************************************************
 * MenuSettings
 ***************************************************************************/
static int MenuSettings()
{
	int menu = MENU_NONE;
	bool reset = false;
	bool overlay = false;

	UiScope ui;
	auto tile = [&](const char * text, std::function<void()> fn) -> GuiTextButton& {
		return ui.button(text).size(180, 84).onClick(fn);
	};

#ifdef __WIIU__
	const char * menuLabel = "Wii U Overlay";
#else
	const char * menuLabel = "Menu";
#endif

	GuiColumn& page = ui.column();
	page.size(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	page.pad(40, 28).align(LAYOUT_ALIGN::CENTRE);
	page.add(ui.label("Settings").fontSize(32));
	page.addSpace();
	page.add(ui.grid(3).gap(16)
		.add(tile("File Browser", [&]{ menu = MENU_BROWSE_DEVICES; }).tooltip("Browse storage devices"))
		.add(tile("Shapes", [&]{ menu = MENU_SHAPES; }).tooltip("Shapes drawn in code"))
		.add(tile("Saving & Loading", [&]{ menu = MENU_SETTINGS_FILE; }).tooltip("Devices and folders"))
		.add(tile(menuLabel, [&]{ overlay = true; }).tooltip("System menu"))
		.add(tile("Layout", [&]{ menu = MENU_LAYOUT; }).tooltip("Rows, columns and grids"))
		.add(tile("Network", [&]{ menu = MENU_SETTINGS_NETWORK; }).tooltip("Network share settings")));
	page.addSpace();
	page.add(ui.row().gap(24)
		.add(ui.button("Exit").size(200, 48).onClick([&]{ menu = MENU_EXIT; platform->triggerExit(); }))
		.add(ui.button("Reset Settings").size(200, 48).onClick([&]{ reset = true; })));

	mainWindow->appendWithAutoRemove(&page);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		if(overlay)
		{
			overlay = false;
#ifdef __WIIU__
			static_cast<WutInputDriver*>(platform->getInput())->openHomeButtonOverlay();
#else
			menu = MENU_SETTINGS_FILE;
#endif
		}
		if(reset)
		{
			reset = false;
			if(WindowPrompt("Reset Settings", "Are you sure that you want to reset your settings?", "Yes", "No") == 1)
				DefaultSettings();
		}
	}

	return menu;
}

/****************************************************************************
 * MenuShapes
 ***************************************************************************/
static int MenuShapes()
{
	int menu = MENU_NONE;

	GuiTrigger trigA;
	trigA.setPrimaryTrigger();

	GuiShapesDemo shapes;

	// Buttons with no image assets: a GuiShape as the button's image, a label centred on it.
	// The button mirrors its state into the shape, which fades between the style's looks.
	const GuiTheme& theme = GuiTheme::current();

	GuiShape liveShape(170, 44);
	liveShape.setCapsule();
	liveShape.setStyle(theme.buttonStyle());
	GuiText liveTxt("Highlight me", 20, theme.text);
	GuiText liveTxtOver("Highlight me", 20, theme.textOnAccent);
	liveTxt.setAlignment(ALIGN_H::CENTRE, ALIGN_V::MIDDLE);
	liveTxtOver.setAlignment(ALIGN_H::CENTRE, ALIGN_V::MIDDLE);
	GuiButton liveBtn(170, 44);
	liveBtn.setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	liveBtn.setPosition(24, 296);
	liveBtn.setImage(&liveShape);
	liveBtn.setLabel(&liveTxt);
	liveBtn.setLabelOver(&liveTxtOver);
	liveBtn.setTrigger(&trigA);
	liveBtn.setEffectGrow();

	GuiShape offShape(170, 44);
	offShape.setCapsule();
	offShape.setStyle(theme.buttonStyle());
	GuiText offTxt("Disabled", 20, theme.textMuted);
	offTxt.setAlignment(ALIGN_H::CENTRE, ALIGN_V::MIDDLE);
	GuiButton offBtn(170, 44);
	offBtn.setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	offBtn.setPosition(24, 346);
	offBtn.setImage(&offShape);
	offBtn.setLabel(&offTxt);
	offBtn.setState(STATE::DISABLED);

	UiScope ui;
	GuiTrigger trigB;
	trigB.setSecondaryTrigger();

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	w.append(&shapes);
	w.append(&liveBtn);
	w.append(&offBtn);
	GuiButton& backBtn = AddBackButton(ui, w, &trigB);

	mainWindow->appendWithAutoRemove(&w);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		if(liveBtn.getState() == STATE::CLICKED)
			liveBtn.resetState(); // lets the shape fade back from its pressed look

		if(backBtn.getState() == STATE::CLICKED)
			menu = MENU_SETTINGS;
	}

	return menu;
}

/****************************************************************************
 * MenuLayout
 ***************************************************************************/
static int MenuLayout()
{
	int menu = MENU_NONE;

	GuiTrigger trigA;
	trigA.setPrimaryTrigger();

	GuiLayoutDemo demo(&trigA, platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	w.append(&demo);

	mainWindow->appendWithAutoRemove(&w);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		if(demo.configButton().getState() == STATE::CLICKED)
			menu = MENU_CONTROLLER;

		if(demo.backButton().getState() == STATE::CLICKED)
			menu = MENU_SETTINGS;

		if(demo.schemeButton().getState() == STATE::CLICKED)
		{
			// A popover does not run itself: put it on top of the screen it came from, dim and silence that
			// screen, and wait for the popover to be dismissed
			demo.schemeButton().resetState();
			demo.setState(STATE::DISABLED);
			GuiSchemePopover ask(GuiPopover::Anchor(demo.schemeButton()), &trigA, platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
			w.append(&ask);
			bool quit = false;
			while(!ask.isDismissed())
			{
				if(!UpdateGui())
				{
					quit = true;
					break;
				}
			}
			w.remove(&ask);
			demo.setState(STATE::DEFAULT);
			if(quit)
				return MENU_EXIT;
			if(ask.chosen() >= 0)
				demo.setScheme(ask.chosen());
		}
	}

	return menu;
}

/****************************************************************************
 * MenuController
 ***************************************************************************/
static int MenuController()
{
	int menu = MENU_NONE;

	GuiTrigger trigA;
	trigA.setPrimaryTrigger();

	GuiControllerDemo demo(&trigA, platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	w.append(&demo);

	mainWindow->appendWithAutoRemove(&w);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		if(demo.backButton().getState() == STATE::CLICKED)
			menu = MENU_LAYOUT;
	}

	return menu;
}

/****************************************************************************
 * MenuSettingsFile
 ***************************************************************************/
static int MenuSettingsFile()
{
	int menu = MENU_NONE;
	int ret;
	int i = 0;
	bool firstRun = true;
	OptionList options;
	sprintf(options.name[i++], "Load Device");
	sprintf(options.name[i++], "Save Device");
	sprintf(options.name[i++], "Folder 1");
	sprintf(options.name[i++], "Folder 2");
	sprintf(options.name[i++], "Folder 3");
	sprintf(options.name[i++], "Auto Load");
	sprintf(options.name[i++], "Auto Save");
	options.length = i;

	UiScope ui;
	GuiTrigger trigB;
	trigB.setSecondaryTrigger();

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	AddTitle(ui, w, "Saving & Loading");
	GuiButton& backBtn = AddBackButton(ui, w, &trigB);

	GuiOptionBrowser optionBrowser(552, 248, &options);
	optionBrowser.setPosition(0, 96);
	optionBrowser.setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
	optionBrowser.setCol2Position(185);

	mainWindow->appendWithAutoRemove(&optionBrowser);
	mainWindow->appendWithAutoRemove(&w);

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		ret = optionBrowser.getClickedOption();

		switch (ret)
		{
			case 0:
				Settings.LoadMethod++;
				if(Settings.LoadMethod >= METHOD_LENGTH)
					Settings.LoadMethod = METHOD_AUTO;
				break;

			case 1:
				Settings.SaveMethod++;
				if(Settings.SaveMethod >= METHOD_LENGTH)
					Settings.SaveMethod = METHOD_AUTO;
				break;

			case 2:
				OnScreenKeyboard(Settings.Folder1, 256);
				break;

			case 3:
				OnScreenKeyboard(Settings.Folder2, 256);
				break;

			case 4:
				OnScreenKeyboard(Settings.Folder3, 256);
				break;

			case 5:
				Settings.AutoLoad++;
				if (Settings.AutoLoad >= AUTO_LENGTH)
					Settings.AutoLoad = AUTO_OFF;
				break;

			case 6:
				Settings.AutoSave++;
				if (Settings.AutoSave >= AUTO_LENGTH)
					Settings.AutoSave = AUTO_OFF;
				break;
		}

		if(ret >= 0 || firstRun)
		{
			firstRun = false;

			if (Settings.LoadMethod == METHOD_AUTO) sprintf (options.value[0],"Auto Detect");
			else if (Settings.LoadMethod == METHOD_SD) sprintf (options.value[0],"SD");
			else if (Settings.LoadMethod == METHOD_USB) sprintf (options.value[0],"USB");
			else if (Settings.LoadMethod == METHOD_NETWORK) sprintf (options.value[0],"Network");

			if (Settings.SaveMethod == METHOD_AUTO) sprintf (options.value[1],"Auto Detect");
			else if (Settings.SaveMethod == METHOD_SD) sprintf (options.value[1],"SD");
			else if (Settings.SaveMethod == METHOD_USB) sprintf (options.value[1],"USB");
			else if (Settings.SaveMethod == METHOD_NETWORK) sprintf (options.value[1],"Network");

			// crop names for display
			memcpy(options.value[2], Settings.Folder1, 49);
			memcpy(options.value[3], Settings.Folder2, 49);
			memcpy(options.value[4], Settings.Folder3, 49);
			options.value[2][49] = '\0';
			options.value[3][49] = '\0';
			options.value[4][49] = '\0';

			if (Settings.AutoLoad == AUTO_OFF) sprintf (options.value[5],"Off");
			else if (Settings.AutoLoad == AUTO_SOME) sprintf (options.value[5],"Some");
			else if (Settings.AutoLoad == AUTO_ALL) sprintf (options.value[5],"All");

			if (Settings.AutoSave == AUTO_OFF) sprintf (options.value[6],"Off");
			else if (Settings.AutoSave == AUTO_SOME) sprintf (options.value[6],"Some");
			else if (Settings.AutoSave == AUTO_ALL) sprintf (options.value[6],"All");

			optionBrowser.triggerUpdate();
		}

		if(backBtn.getState() == STATE::CLICKED)
		{
			menu = MENU_SETTINGS;
		}
	}

	return menu;
}

/****************************************************************************
 * MenuSettingsNetwork
 *
 * Basic network share screen: the host/share/user are hardcoded in
 * DefaultSettings() rather than editable here yet.
 ***************************************************************************/
static int MenuSettingsNetwork()
{
	int menu = MENU_NONE;

	SmbDriver * smb = platform->getFileSystem()->getSmb();

	UiScope ui;
	GuiTrigger trigB;
	trigB.setSecondaryTrigger();

	GuiWindow w(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());
	AddTitle(ui, w, "Network Share");
	GuiButton& backBtn = AddBackButton(ui, w, &trigB);

	GuiColumn& info = ui.column();
	info.gap(14);
	info.setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	info.setPosition(40, 96);
	GuiLabel& statusTxt = ui.label("Status: Not connected").fontSize(22).accent();
	GuiTextButton& connectBtn = ui.button("Connect").size(180, 48);
	GuiTextButton& disconnectBtn = ui.button("Disconnect").size(180, 48);
	info.add(ui.label(GuiFormat("Share: \\\\%s\\%s", Settings.Smb.host, Settings.Smb.share).c_str()).fontSize(20));
	info.add(ui.label(GuiFormat("User: %s", Settings.Smb.user).c_str()).fontSize(20));
	info.add(statusTxt);
	info.add(ui.row().gap(20).add(connectBtn).add(disconnectBtn));
	w.append(&info);
	mainWindow->appendWithAutoRemove(&w);

	bool firstRun = true;

	while(menu == MENU_NONE)
	{
		if(!UpdateGui()) return MENU_EXIT;

		if(firstRun)
		{
			firstRun = false;
			statusTxt.setText(smb->isConnected() ? "Status: Connected" : "Status: Not connected");
		}

		if(connectBtn.getState() == STATE::CLICKED)
		{
			connectBtn.resetState();

			SmbConnectResult result = smb->connect(Settings.Smb);
			statusTxt.setText(smb->isConnected() ? "Status: Connected" : "Status: Not connected");

			char message[256];
			const char * detail = smb->getLastError();
			if(result != SmbConnectResult::Success && detail && detail[0])
				snprintf(message, sizeof(message), "%s %s", smb->connectResultMessage(result), detail);
			else
				snprintf(message, sizeof(message), "%s", smb->connectResultMessage(result));

			WindowPrompt("Network Share", message, "OK", nullptr);
		}
		else if(disconnectBtn.getState() == STATE::CLICKED)
		{
			disconnectBtn.resetState();
			smb->disconnect();
			statusTxt.setText("Status: Not connected");
		}
		else if(backBtn.getState() == STATE::CLICKED)
		{
			menu = MENU_SETTINGS;
		}
	}

	return menu;
}

/****************************************************************************
 * MainMenu
 ***************************************************************************/
void MainMenu(int menu)
{
	ResumeDeviceCheckingThread();

	int currentMenu = menu;

	pointer[0] = new GuiImageData(player1_point_png);
	pointer[1] = new GuiImageData(player2_point_png);
	pointer[2] = new GuiImageData(player3_point_png);
	pointer[3] = new GuiImageData(player4_point_png);

	for(int i = 0; i < 4; i++)
		cursorImg[i].setImage(pointer[i]);

	mainWindow = new GuiWindow(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight());

	bgImg = new GuiImage(platform->getVideo()->getScreenWidth(), platform->getVideo()->getScreenHeight(), GuiTheme::current().background);
	bgImg->setStripe(30);
	mainWindow->append(bgImg);

	GuiTrigger trigA;
	trigA.setPrimaryTrigger();

	static GuiSound menuSoundOver(button_over_pcm, button_over_pcm_size, SOUND::PCM);
	static GuiSound menuSoundClick(button_click_pcm, button_click_pcm_size, SOUND::PCM);
	GuiSound::setDefaultSounds(&menuSoundOver, &menuSoundClick);

	bgMusic = new GuiSound(bg_music_ogg, bg_music_ogg_size, SOUND::OGG);
	bgMusic->setVolume(50);
	bgMusic->play(); // startup music

	while(currentMenu != MENU_EXIT)
	{
		switch (currentMenu)
		{
			case MENU_SETTINGS:
				currentMenu = MenuSettings();
				break;
			case MENU_SETTINGS_FILE:
				currentMenu = MenuSettingsFile();
				break;
			case MENU_SETTINGS_NETWORK:
				currentMenu = MenuSettingsNetwork();
				break;
			case MENU_BROWSE_DEVICES:
				currentMenu = MenuBrowseDevices();
				break;
			case MENU_SHAPES:
				currentMenu = MenuShapes();
				break;
			case MENU_LAYOUT:
				currentMenu = MenuLayout();
				break;
			case MENU_CONTROLLER:
				currentMenu = MenuController();
				break;
			default: // unrecognized menu
				currentMenu = MenuSettings();
				break;
		}
	}

	HaltDeviceCheckingThread();

	bgMusic->stop();
	delete bgMusic;
	delete bgImg;
	delete mainWindow;

	delete pointer[0];
	delete pointer[1];
	delete pointer[2];
	delete pointer[3];

	mainWindow = nullptr;
}

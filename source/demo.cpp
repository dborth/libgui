/****************************************************************************
 * libgui Template
 * Daryl Borth 2009-2026
 * demo.cpp
 * Basic template/demonstration of libgui capabilities. For a
 * full-featured app using many more extensions, check out Snes9x GX.
 ***************************************************************************/

#include <stdio.h>
#include <stdlib.h>

#ifdef LIBGUI_HOST
#include "HostPlatform.h"
#elif defined(__WIIU__)
#include "drivers/wut/WutPlatform.h"
#elif defined(__SWITCH__)
#include "drivers/nx/NxPlatform.h"
#elif defined(__linux__)
#include "drivers/sdl/SdlPlatform.h"
#elif defined(HW_DOL)
#include "drivers/ogc/gamecube/GameCubePlatform.h"
#else
#include "drivers/ogc/wii/WiiPlatform.h"
#endif
#include "menu.h"
#include "filelist.h"
#include "demo.h"
#include "filebrowser.h"
#include "libgui/Gui.h"
#include "drivers/Thread.h"

struct SSettings Settings;

#ifdef LIBGUI_HOST // the menu preview on a PC (test/preview)
#include "HostPlatform.h"
static HostPlatform platformInstance;
#elif defined(__WIIU__)
static WutPlatform platformInstance;
#elif defined(__SWITCH__)
static NxPlatform platformInstance;
#elif defined(__linux__)
static SdlPlatform platformInstance;
#elif defined(HW_DOL)
static GameCubePlatform platformInstance;
#else
static WiiPlatform platformInstance;
#endif
Platform* platform = &platformInstance;

#if defined(HW_RVL) || defined(HW_DOL)
#define IMAGE_DECODE_SCRATCH_SIZE ((640 * 480 * 4) + (480 * sizeof(void*)))
#else
#define IMAGE_DECODE_SCRATCH_SIZE ((1920 * 1080 * 4) + (1080 * sizeof(void*)))
#endif

void DefaultSettings()
{
	Settings.LoadMethod = METHOD_AUTO;
	Settings.SaveMethod = METHOD_AUTO;
	sprintf (Settings.Folder1,"libgui/first folder");
	sprintf (Settings.Folder2,"libgui/second folder");
	sprintf (Settings.Folder3,"libgui/third folder");
	Settings.AutoLoad = AUTO_SOME;
	Settings.AutoSave = AUTO_SOME;

	sprintf(Settings.Smb.host, "192.168.0.100");
	sprintf(Settings.Smb.share, "Files");
	sprintf(Settings.Smb.user, "Demo");
	sprintf(Settings.Smb.password, "password");
}

int main(int, char **)
{
	PlatformConfig platformConfig;
	platformConfig.appFolder = "libgui"; // Linux: data and settings go in the XDG folders
	platformConfig.appName = "libgui Demo"; // Linux: the window's title
#if defined(__WIIU__) || defined(__SWITCH__) || defined(__linux__)
	platformConfig.assetScale = 2.25f; // data/images_hd, drawn for 1080p
#endif
	platform->init(platformConfig);

	GuiImageData::setDecodeScratch(malloc(IMAGE_DECODE_SCRATCH_SIZE), IMAGE_DECODE_SCRATCH_SIZE);

	fontSystem = new GuiTextRenderer(font_ttf, font_ttf_size, platform->getVideo()->getGlyphRenderer(),
		platform->getVideo()->getTextScaleX(), platform->getVideo()->getTextScaleY());
	// English is the text in the program, so there is nothing to load. Another language: data/lang/xx.lang is compiled to
	// xx.mo by the build, and textTranslator->loadLanguage(xx_mo, xx_mo_size) starts using it (see data/lang/README.md).

	platform->getAudio()->start();

	DefaultSettings();
	InitDeviceCheckingThread();
	MainMenu(MENU_SETTINGS);

	// the menu's shapes are gone: give back the meshes they shared, and the video backend's copies
	GuiMeshCache::flush();

	// Stops the motors and keeps them off: nothing will be polling them for much longer
	platform->getInput()->haltRumble();

	Thread::JoinAll();
	platform->requestExit();
}

/****************************************************************************
 * Platform Abstraction Layer (Switch driver)
 * Daryl Borth 2026
 * NxPlatform.h
 ***************************************************************************/
#pragma once
#include "NxSwitch.h"
#include "../Platform.h"
#include "NxAudioDriver.h"
#include "NxVideoDriver.h"
#include "NxInputDriver.h"
#include "NxFileSystemDriver.h"
#include "NxThreadDriver.h"
#include "NxLoggerSvc.h"
#include "NxLoggerUdp.h"
#include "../LoggerFile.h"

//!Switch Platform: libnx applet lifecycle plus the Nx driver set.
//!Runs as a homebrew .nro, launched from the Homebrew Menu.
//!\ingroup grp_nx
class NxPlatform : public Platform
{
	public:
		NxPlatform() {}
		void init(const PlatformConfig& config) override;
		void requestExit() override;
		SystemEvent getSystemEvent() override;
		Status getStatus() const override { return status; }
		void triggerExit() override { status = Status::Exiting; }
		void setSaveHandler(SaveHandler handler) override { saveHandler = handler; }
		AudioDriver* getAudio() override { return audioDriver; }
		VideoDriver* getVideo() override { return videoDriver; }
		InputDriver* getInput() override { return inputDriver; }
		FileSystemDriver* getFileSystem() override { return fileSystemDriver; }
		ThreadDriver* getThread() override { return threadDriver; }
		Logger* getLogger() override { return logger; }

		//!\return true while the console is docked (TV output, 1080p), false in handheld mode
		bool isDocked() const { return docked; }

	protected:
		void shutdown() override;

	private:
		static void AppletHookCallback(AppletHookType type, void* param);

		AppletHookCookie hookCookie{};
		bool hookInstalled = false;
		SaveHandler saveHandler = nullptr;
		volatile Status status = Status::Running;
		bool docked = false;
		NxAudioDriver* audioDriver = nullptr;
		NxVideoDriver* videoDriver = nullptr;
		NxInputDriver* inputDriver = nullptr;
		NxFileSystemDriver* fileSystemDriver = nullptr;
		NxThreadDriver* threadDriver = nullptr;
		Logger* logger = nullptr;
};

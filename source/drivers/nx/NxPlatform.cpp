/****************************************************************************
 * Platform Abstraction Layer (Nintendo Switch driver)
 * Daryl Borth 2026
 * NxPlatform.cpp
 ***************************************************************************/
#include <stdlib.h>
#include <stdio.h>
#include "NxPlatform.h"

// Called by libnx from inside appletMainLoop() as the OS sends messages
void NxPlatform::AppletHookCallback(AppletHookType type, void* param)
{
	NxPlatform* self = static_cast<NxPlatform*>(param);

	switch(type)
	{
		case AppletHookType_OnFocusState:
			// Not in focus: HOME menu, a library applet, or the console is asleep.
			// Exiting is latched, so a late focus message cannot undo it.
			if(self->status != Status::Exiting)
				self->status = (appletGetFocusState() == AppletFocusState_InFocus) ? Status::Running : Status::Paused;
			break;
		case AppletHookType_OnOperationMode:
			self->docked = (appletGetOperationMode() == AppletOperationMode_Console);
			break;
		case AppletHookType_OnExitRequest:
			self->status = Status::Exiting;
			break;
		default:
			break;
	}
}

void NxPlatform::init(const PlatformConfig& config)
{
	this->config = config;

	docked = (appletGetOperationMode() == AppletOperationMode_Console);
	appletHook(&hookCookie, AppletHookCallback, this);
	hookInstalled = true;

	this->threadDriver = new NxThreadDriver();
	this->threadDriver->init();

	this->videoDriver = new NxVideoDriver();
	this->videoDriver->init(config.canvasWidth, config.canvasHeight);

	this->audioDriver = new NxAudioDriver();
	this->audioDriver->init();

	this->inputDriver = new NxInputDriver();
	this->inputDriver->init();

	this->fileSystemDriver = new NxFileSystemDriver();
	this->fileSystemDriver->init();

#if LOGGING_ENABLED
	this->logger = new Logger();
	this->logger->registerBackend(LOGGER_OSREPORT,	new NxLoggerSvc());
	this->logger->registerBackend(LOGGER_UDP,		new NxLoggerUdp());
	this->logger->registerBackend(LOGGER_FILE,		new LoggerFile());

	LogConfig logConfig;
	static const int deviceCandidates[] = { DEVICE_SD };
	const char * mountPath = FindFirstMountedPath(this->fileSystemDriver, deviceCandidates, 1);
	if(mountPath[0] != '\0')
		snprintf(logConfig.filePath, sizeof(logConfig.filePath), "%sdebug.log", mountPath);

	this->logger->init(logConfig);
#endif
}

void NxPlatform::shutdown()
{
	if(logger)
	{
		logger->shutdown();
		delete logger;
		logger = nullptr;
	}

	if(fileSystemDriver)
	{
		fileSystemDriver->shutdown();
		delete fileSystemDriver;
		fileSystemDriver = nullptr;
	}

	if(inputDriver)
	{
		inputDriver->shutdown();
		delete inputDriver;
		inputDriver = nullptr;
	}

	if(audioDriver)
	{
		audioDriver->shutdown();
		delete audioDriver;
		audioDriver = nullptr;
	}

	if(videoDriver)
	{
		videoDriver->shutdown();
		delete videoDriver;
		videoDriver = nullptr;
	}

	if(threadDriver)
	{
		threadDriver->shutdown();
		delete threadDriver;
		threadDriver = nullptr;
	}

	if(hookInstalled)
	{
		appletUnhook(&hookCookie);
		hookInstalled = false;
	}
}

// A homebrew NRO ends by returning to whatever launched it (the Homebrew Menu), which libnx
// does when the process exits. There is no separate "power off" path as on Wii.
void NxPlatform::requestExit()
{
	this->shutdown();
	exit(0);
}

//! Pumps the applet message queue. Call once per frame, like WHBProcIsRunning() on Wii U.
SystemEvent NxPlatform::getSystemEvent()
{
	// Once latched in Exiting, always report ShutdownRequested
	if(status == Status::Exiting)
		return SystemEvent::ShutdownRequested;

	// Handles focus, operation mode and exit messages, calling our hook for each
	if(!appletMainLoop())
	{
		status = Status::Exiting;
		return SystemEvent::ShutdownRequested;
	}

	return (status == Status::Exiting) ? SystemEvent::ShutdownRequested : SystemEvent::None;
}

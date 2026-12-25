/****************************************************************************
 * Platform Abstraction Layer (WUT driver)
 * Daryl Borth 2026
 * WutPlatform.cpp
 ***************************************************************************/
#include <stdlib.h>
#include <unistd.h>
#include <sysapp/launch.h>
#include <proc_ui/procui.h>
#include <coreinit/dynload.h>
#include <coreinit/foreground.h>

#include "WutPlatform.h"

void WutPlatform::init(const PlatformConfig& config)
{
	this->config = config;

	WHBProcInit();

	// WHBProcInit()'s save callback only acknowledges the OS. Use ours, so the app can save first
	ProcUISetSaveCallback(&WutPlatform::procSaveCallback, this);

	this->threadDriver = new WutThreadDriver();
	this->threadDriver->init();

	this->videoDriver = new WutVideoDriver();
	this->videoDriver->init(config.canvasHeight, config.displayAspect);

	this->audioDriver = new WutAudioDriver();
	this->audioDriver->init();

	this->inputDriver = new WutInputDriver();
	this->inputDriver->init();

	this->fileSystemDriver = new WutFileSystemDriver();
	this->fileSystemDriver->init();

#if LOGGING_ENABLED
	this->logger = new Logger();
	this->logger->registerBackend(LOGGER_OSREPORT,	new WutLoggerOSReport());
	this->logger->registerBackend(LOGGER_UDP,		new WutLoggerUdp());
	this->logger->registerBackend(LOGGER_SERIAL,	new WutLoggerUsbSerial());
	this->logger->registerBackend(LOGGER_FILE,		new LoggerFile());

	LogConfig logConfig;
	static const int deviceCandidates[] = { DEVICE_SD };

	const char * mountPath = FindFirstMountedPath(this->fileSystemDriver, deviceCandidates, 1);

	if(mountPath[0] != '\0') {
		// mountPath already ends in "/" (eg. "/vol/external01/") - no separator needed.
		snprintf(logConfig.filePath, sizeof(logConfig.filePath), "%sdebug.log", mountPath);
	}
	this->logger->init(logConfig);
#endif
}

void WutPlatform::shutdown()
{
	if (logger) {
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
}

//! Called by ProcUI, from inside the WHBProcIsRunning() pump, each time the OS
//! is about to take the foreground away - not only when closing (HOME menu then
//! resume lands here too), so this must only save, never tear anything down.
//! The OS doesn't take the foreground until this returns. The release callbacks
//! (which free GX2/MEM1) have already run, so nothing may be drawn.
uint32_t WutPlatform::procSaveCallback(void * context)
{
	WutPlatform * self = static_cast<WutPlatform *>(context);

	// We're losing the foreground. (Already Exiting means the app asked for this and has the foreground until we return)
	if (self->status == Status::Running)
		self->status = Status::Paused;

	if (self->saveHandler)
		self->saveHandler();

	OSSavesDone_ReadyToRelease();
	return 0;
}

//! Polls Cafe OS process events. Transitions permanently to Exiting (or Closed,
//! if we had already lost the foreground) once WHBProcIsRunning() returns false,
//! and tracks Paused vs Running via ProcUIInForeground().
SystemEvent WutPlatform::getSystemEvent()
{
	// Once latched in Exiting/Closed, always return ShutdownRequested
	if (isExiting())
		return SystemEvent::ShutdownRequested;

	// WHBProcIsRunning() pumps the ProcUI message queue - only call this once per frame
	if (!WHBProcIsRunning())
	{
		procExited = true;

		// The OS only asks us to close from the background: Paused here means the save callback has run
		status = (status == Status::Paused) ? Status::Closed : Status::Exiting;
		return SystemEvent::ShutdownRequested;
	}

	// Fast in-memory check for focus/foreground state
	if (!ProcUIInForeground())
	{
		status = Status::Paused;
	}
	else
	{
		status = Status::Running;
	}

	return SystemEvent::None;
}

//! Cemu exports these coreinit data symbols as 0xFFFFFFFF
bool WutPlatform::isCemu() {
	static int cemu = -1;

	if(cemu >= 0)
		return cemu != 0;

	static const char *syms[] = {
		"OSDynLoad_gLoaderLock", "__OSPlatformInfo",
		"__OSSchedulerLock",     "__OSCurrentThread",
	};

	bool found = false;
	OSDynLoad_Module coreinit;
	if (OSDynLoad_Acquire("coreinit", &coreinit) == OS_DYNLOAD_OK) {
		for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]) && !found; ++i) {
			void *addr = NULL;
			OSDynLoad_Error err = OSDynLoad_FindExport(coreinit, OS_DYNLOAD_EXPORT_DATA, syms[i], &addr);
			found = (err == OS_DYNLOAD_OK && addr == (void *)0xFFFFFFFF);
		}
		OSDynLoad_Release(coreinit);
	}

	cemu = found ? 1 : 0;
	return found;
}

// Either WHBProcIsRunning() returned false already and we're leaving
// because the OS requested it (eg: Close button was used in the Wii U
// menu), or the user explicitly exited from within the app - in which
// case we're still in the foreground and need to tell Cafe OS we're
// ready to shut down.
void WutPlatform::requestExit()
{
	// If the exit was user-initiated, Cafe OS has not been notified yet.
	// SYSLaunchMenu() tells Cafe OS to switch back to the system menu or loader.
	if(!procExited) {
		SYSLaunchMenu();

		if(!isCemu()) {
			const int timeoutMs = 2000; // On real hardware this resolves within a frame or two
			for (int waited = 0; waited < timeoutMs; waited++) {
				if (!WHBProcIsRunning()) {
					procExited = true;
					break;
				}
				usleep(1000);
			}
		}
	}

	if(!procExited) {
		ProcUIShutdown();
	}

	this->shutdown();
	WHBProcShutdown();
	exit(0);
}

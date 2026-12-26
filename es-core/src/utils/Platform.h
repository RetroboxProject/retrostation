#pragma once
#ifndef ES_CORE_PLATFORM_H
#define ES_CORE_PLATFORM_H

#include <string>
#ifndef WIN32
#include <sys/types.h>
#endif

#ifdef WIN32
#include <Windows.h>
#include <intrin.h>

#define sleep Sleep
#endif

class Window;

namespace Utils
{
	namespace Platform
	{
		enum QuitMode
		{
			QUIT = 0,
			RESTART = 1,
			SHUTDOWN = 2,
			REBOOT = 3,
			FAST_SHUTDOWN = 4,
			FAST_REBOOT = 5
		};

		class ProcessStartInfo
		{
		public:
			ProcessStartInfo();
			ProcessStartInfo(const std::string& cmd);

			int run() const;

#ifndef WIN32
			// The shell command run() hands to /bin/sh: it captures the logs and carries the
			// exit status of the command through the last stage of the pipe.
			std::string buildShellCommand() const;

			// Starts buildShellCommand() in a child without waiting for it. Returns the
			// child's pid, or -1 when fork() failed. The caller must reap the child.
			pid_t spawn() const;
#endif

			std::string command;			
			bool waitForExit;
			bool showWindow;
			Window* window;
#ifndef WIN32
			std::string stderrFilename;
			std::string stdoutFilename;
#endif
		};

		// Runs it and waits: true when it ended well
		bool executeCommand(const char* command);

		int quitES(QuitMode mode = QuitMode::QUIT);
		bool isFastShutdown();

		// In one of the sessions of retrobox-console-settings (labwc, Openbox), which have the frontend as their only interface and
		// export it. They are the ones where a window can be brought to the front
		bool isRetroboxSession();
		void processQuitMode();

		struct BatteryInformation
		{
			BatteryInformation()
			{
				hasBattery = false;
				level = 0;
				isCharging = false;
			}

			bool operator==(const BatteryInformation& other) const { return hasBattery == other.hasBattery && level == other.level && isCharging == other.isCharging; }

			bool hasBattery;
			bool isCharging;
			int  level;
		};

		// Reads it: what shows it asks BatteryLevelWatcher, that does it from time to time
		BatteryInformation queryBatteryInformation();

		// What the machine is connected through: a cable or not (Wi-Fi, mobile data), and how strong the signal is
		struct NetworkInformation
		{
			bool operator==(const NetworkInformation& other) const { return isConnected == other.isConnected && isWired == other.isWired && strength == other.strength; }

			bool isConnected = false;
			bool isWired = false;
			int  strength = -1; // 0 to 100, -1 when it is not known
		};

		// Reads it: what shows it asks NetworkStateWatcher, that does it from time to time
		NetworkInformation queryNetworkInformation();

		std::string queryIPAddress();
		std::string getArchString();
		unsigned long long getTotalSystemMemory();

#if WIN32
		bool isWindows10();
		bool isWindows11();
		void setDpiAwareness();
#else
		bool isBuildroot();
#endif
	}
}

#endif // ES_CORE_PLATFORM_H

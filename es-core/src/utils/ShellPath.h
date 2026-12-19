#pragma once
#ifndef ES_CORE_UTILS_SHELL_PATH_H
#define ES_CORE_UTILS_SHELL_PATH_H

// The shell that runs the commands (execl("sh", "-c", ...)): Android has none in /bin
#ifdef __ANDROID__
#define ES_SHELL_PATH "/system/bin/sh"
#else
#define ES_SHELL_PATH "/bin/sh"
#endif

#endif // ES_CORE_UTILS_SHELL_PATH_H

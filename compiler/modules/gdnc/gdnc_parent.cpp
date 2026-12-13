// GDNCCompiler::exit_with_parent(), in a file of its own to keep the
// platform headers (windows.h and its macros) out of the rest.

#include "gdnc_compiler.h"

#include <thread>

#ifdef WINDOWS_ENABLED
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

void GDNCCompiler::exit_with_parent(int64_t p_pid) {
	// A thread of its own, touching nothing of the engine's: it ends the
	// process wherever the main thread is stuck, even at exit.
	std::thread([p_pid] {
#ifdef WINDOWS_ENABLED
		// The handle holds the process, so a reused process ID cannot stand in for it.
		const HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, DWORD(p_pid));
		if (parent) {
			WaitForSingleObject(parent, INFINITE);
		}
		TerminateProcess(GetCurrentProcess(), 1);
#else
		// An orphan's parent becomes init (or a subreaper), never the editor again.
		while (getppid() == pid_t(p_pid)) {
			usleep(250000);
		}
		// Its process group when it leads one (the editor starts it with
		// setsid()): the compiles it started hold the editor's pipes too.
		::kill(getpgrp() == getpid() ? 0 : getpid(), SIGKILL);
#endif
	}).detach();
}

// Makes macOS unload GDNC's library as Windows does. macOS keeps a library
// that uses thread-local storage in memory after dlclose(), so a call into it
// then goes unnoticed; here its code can no longer be run once closed, and
// such a call ends the process with a backtrace. Injected into a copy of
// Godot by check_unload() (tools/phase3_check.py).
#include <dlfcn.h>
#include <execinfo.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static void *code = NULL;
static unsigned long code_size = 0;

static void called(int p_signal) {
	void *frames[32];
	fprintf(stderr, "unload: called after it was closed (signal %d)\n", p_signal);
	backtrace_symbols_fd(frames, backtrace(frames, 32), STDERR_FILENO);
	_exit(99);
}

// The library's own exit handlers, which only run because it is still there.
static void restore(void) {
	mprotect(code, code_size, PROT_READ | PROT_EXEC);
}

static int close_library(void *p_handle) {
	void *entry = dlsym(p_handle, "gdnc_library_init");
	Dl_info info;
	const int found = entry != NULL && dladdr(entry, &info) != 0;
	const int result = dlclose(p_handle);
	if (found && code == NULL) {
		code = getsegmentdata((const struct mach_header_64 *)info.dli_fbase, "__TEXT", &code_size);
		signal(SIGSEGV, called);
		signal(SIGBUS, called);
		atexit(restore);
		const int failed = mprotect(code, code_size, PROT_NONE);
		fprintf(stderr, failed ? "unload: could not protect it\n" : "unload: closed\n");
	}
	return result;
}

__attribute__((used, section("__DATA,__interpose"))) static struct {
	const void *replacement;
	const void *original;
} interpose = { (const void *)close_library, (const void *)dlclose };

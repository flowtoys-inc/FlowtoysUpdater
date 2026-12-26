/* Preloaded into the app by the no_libcurl test: makes libcurl look missing. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stddef.h>
#include <string.h>

void* dlopen(const char* name, int flags)
{
	static void* (*real)(const char*, int);
	if (name != NULL && strstr(name, "libcurl") != NULL) return NULL;
	if (real == NULL) real = (void* (*)(const char*, int))dlsym(RTLD_NEXT, "dlopen");
	return real(name, flags);
}

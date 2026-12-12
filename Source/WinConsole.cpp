/*
  ==============================================================================

    WinConsole.cpp

    Windows only. The app is a GUI-subsystem exe, so it starts without
    stdout. When the caller redirected stdout (CI, a pipe, "> file") that
    handle is kept; otherwise the CLI writes to the console it was started
    from. Kept apart from JUCE code so <windows.h> names can't clash.

  ==============================================================================
*/

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>

void attachParentConsole()
{
	if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN) return;
	if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;

	FILE* f = nullptr;
	freopen_s(&f, "CONOUT$", "w", stdout);
	freopen_s(&f, "CONOUT$", "w", stderr);
}

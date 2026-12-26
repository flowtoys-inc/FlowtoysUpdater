/*
  ==============================================================================

    Network.h

    isAvailable() must be true before any URL stream or download is created.
    On Linux JUCE opens libcurl on first use and crashes if it isn't
    installed, so check here first and treat a missing library as offline.

    waitForWorker() is for destructors of objects whose thread uses the
    network: destroying their members under a running thread corrupts memory.

  ==============================================================================
*/

#pragma once
#include <juce_core/juce_core.h>

namespace Network
{
inline bool isAvailable()
{
#if JUCE_LINUX || JUCE_BSD
	//The names JUCE tries (juce_Network_curl.cpp). Left open: JUCE opens it again.
	static const bool found = []
	{
		static juce::DynamicLibrary lib;
		for (auto name : {"libcurl.so", "libcurl.so.4", "libcurl.so.3", "libcurl-gnutls.so.4", "libcurl-gnutls.so.3"})
			if (lib.open(name)) return true;
		return false;
	}();
	return found;
#else
	return true;
#endif
}

// Only while the app is quitting. A request can't be interrupted, and a
// stalled connection can take minutes to give up. Ending the process is safe
// then: a part-written firmware file fails its sha256 check at the next start.
inline void waitForWorker(juce::Thread& worker)
{
	worker.signalThreadShouldExit();
	if (!worker.waitForThreadToExit(10000)) juce::Process::terminate();
}
} // namespace Network

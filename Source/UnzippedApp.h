/*
  ==============================================================================

    UnzippedApp.h

    The self-updater's last step for a zip download: copy the unzipped app over
    the old one. Depends on juce_core only, so it can be unit-tested.

  ==============================================================================
*/

#pragma once
#include <juce_core/juce_core.h>

namespace UnzippedApp
{
// Copies every entry of zip, already unzipped into unzippedDir, to appDir.
// juce::ZipFile drops the file mode, so the executable gets it back here;
// without it the updated app can't be started.
inline bool copyInto(juce::ZipFile& zip, const juce::File& unzippedDir, const juce::File& appDir, const juce::String& executable)
{
	for (int i = 0; i < zip.getNumEntries(); i++)
	{
		const juce::String name = zip.getEntry(i)->filename;
		unzippedDir.getChildFile(name).copyFileTo(appDir.getChildFile(name));
	}
	return appDir.getChildFile(executable).setExecutePermission(true);
}
} // namespace UnzippedApp

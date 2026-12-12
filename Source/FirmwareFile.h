/*
  ==============================================================================

    FirmwareFile.h

    Loads a .fwimg from disk and applies the cache's recovery policy: an empty
    or unparseable file is deleted only when it lives in the app's own
    firmware cache (it is downloaded again on the next refresh). Any other
    file, such as one the user picked via "Choose local file", is never
    deleted; the caller reports the error and the file stays where it is.

  ==============================================================================
*/

#pragma once
#include <juce_core/juce_core.h>
#include "FirmwareImage.h"

namespace FirmwareFile
{
inline bool isInCache(const juce::File& f, const juce::File& cacheFolder)
{
	return cacheFolder != juce::File() && f.isAChildOf(cacheFolder);
}

inline std::unique_ptr<FirmwareImage> load(const juce::File& f, int dataPacketMaxLength, const juce::File& cacheFolder)
{
	std::unique_ptr<FirmwareImage> img;
	if (f.getSize() > 0)
	{
		juce::FileInputStream fis(f);
		if (fis.openedOk()) img = FirmwareImage::parse(fis, dataPacketMaxLength);
	}

	if (img == nullptr)
	{
		DBG("Invalid firmware file : " << f.getFullPathName());
		if (isInCache(f, cacheFolder)) f.deleteFile();
	}

	return img;
}
} // namespace FirmwareFile

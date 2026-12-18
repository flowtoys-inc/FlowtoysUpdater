/*
  ==============================================================================

    UpdateManifest.h

    Where the self-updater reads update.json and downloads installers, and how
    it checks a download against update.json before running it. Kept free of
    network and GUI code so it can be unit-tested. Depends on juce_core only.

    update.json's optional "files" map gives the size and sha256 of each
    installer by file name (brain/SELF-UPDATE.md). Older clients ignore it.

  ==============================================================================
*/

#pragma once
#include <juce_core/juce_core.h>
#include "FirmwareCatalog.h"

namespace UpdateManifest
{
// Same S3 bucket and objects that fielded 1.x clients read over plain HTTP at
// flow-toys.com/fusion/, served here over HTTPS.
inline const juce::String baseUrl = "https://updater.flowtoys.com/fusion/";
inline const juce::String updateJsonUrl = baseUrl + "update.json";
inline const juce::String downloadBaseUrl = baseUrl + "app/";

struct Expected
{
	bool found = false;
	juce::int64 size = 0;
	juce::String sha256; // lowercase hex
};

// The entry for fileName in update.json's "files" map. Anything malformed
// counts as not found, so it can never be mistaken for a match.
inline Expected expectedFor(const juce::var& updateJson, const juce::String& fileName)
{
	const juce::var entry = updateJson.getProperty("files", juce::var()).getProperty(fileName, juce::var());
	if (!entry.isObject()) return {};

	const juce::var size = entry.getProperty("size", juce::var());
	const juce::var sha = entry.getProperty("sha256", juce::var());
	if (!(size.isInt() || size.isInt64()) || (juce::int64)size <= 0) return {};
	if (!sha.isString() || !FirmwareCatalog::isLowerHexSha256(sha.toString())) return {};

	return {true, (juce::int64)size, sha.toString()};
}

// Whether a finished download may be installed (run, or unzipped over the app).
// Fails closed: with no valid entry for the file there is nothing to check it
// against, so the user gets the error dialog and its manual-download link
// instead of running an unchecked installer.
inline bool shouldInstall(const Expected& expected, juce::int64 fileSize, const juce::String& fileSha256)
{
	return expected.found && fileSize == expected.size && fileSha256 == expected.sha256;
}
} // namespace UpdateManifest

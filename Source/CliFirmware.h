/*
  ==============================================================================

    CliFirmware.h

    Where the command line gets firmware: --list-firmware prints the server's
    catalog, and --flash accepts a local file or a name from that catalog,
    downloading just that one file if there is no current saved copy. Saved
    copies share the wizard's cache folder. The network comes in as a function
    so the tests run against an in-memory server.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <memory>
#include "Cli.h"
#include "FirmwareCatalog.h"
#include "FirmwareImage.h"

namespace CliFirmware
{
// GETs url into out. False for anything but a complete 200 response.
using Fetch = std::function<bool(const juce::String& url, juce::MemoryBlock& out)>;

int list(const Fetch& fetch, const Cli::Print& print);

// The image --flash was asked for. An existing file (relative to workingDir)
// always wins and needs no network. Otherwise a plain name is looked up in the
// catalog. Returns nullptr after printing why, with exitCode set.
std::unique_ptr<FirmwareImage> resolve(const juce::String& argument, const juce::File& workingDir, const juce::File& cacheFolder,
									   const Fetch& fetch, const Cli::Print& print, int& exitCode);
} // namespace CliFirmware

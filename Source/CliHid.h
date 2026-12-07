/*
  ==============================================================================

    CliHid.h

    Runs a headless command (Cli.h) against the real props over hidapi.

  ==============================================================================
*/

#pragma once

#include "Cli.h"

namespace CliHid
{
// Prints to stdout and returns the process exit code.
int run(const Cli::Options& options, const juce::String& appName, const juce::String& version);
} // namespace CliHid

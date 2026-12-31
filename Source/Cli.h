/*
  ==============================================================================

    Cli.h

    The headless command line: --version, --list, --flash. Argument parsing
    and the list/flash logic work on already-opened PropTransports, so they
    depend on juce_core only and are unit-tested against FakeBootloader.
    CliHid.cpp finds and opens the real props.

    --flash applies the same safety rules as the wizard:
    - only props of the image's type (its usb_pid) are flashed
    - Vision/Club props with differing hardware revisions are refused
    - Visions of different types, or several when one doesn't name its type,
      are refused, even with --force
    - a hardware revision the image isn't made for is refused unless --force,
      the command-line form of the wizard's "Are you SURE?" override
    - Capsule revisions C and D accept each other's firmware

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <memory>
#include <vector>
#include "FirmwareImage.h"
#include "PropConstants.h"
#include "PropTransport.h"

namespace Cli
{
enum class Command
{
	None, // no CLI argument: start the GUI
	Help,
	Version,
	List,
	ListFirmware,
	Flash
};

// Process exit codes.
enum ExitCode
{
	Ok = 0,
	FlashFailed = 1,   // at least one prop failed to flash
	UsageError = 2,    // bad arguments or an unreadable image
	Refused = 3,       // nothing flashed: no matching prop, or a safety rule said no
	DownloadFailed = 4 // the firmware list or file could not be downloaded
};

struct Options
{
	Command command = Command::None;
	juce::String imagePath; // --flash <file.fwimg>, a file or a name on the firmware server
	bool force = false;     // --force: flash despite a hardware-revision mismatch
	juce::String error;     // set when command is Help because the arguments were bad
};

// args excludes the program name. Arguments that don't start with "--"
// (macOS adds -psn_..., Xcode adds -NSDocumentRevisionsDebugMode YES) are
// ignored, so only an explicit "--" flag leaves GUI mode.
Options parse(const juce::StringArray& args);

juce::String usage();

// One prop found on USB. transport is null for an app-mode prop, which the
// CLI never opens.
struct FoundProp
{
	juce::String serial;
	juce::String product;
	PropType type = CAPSULE;
	bool bootloaderMode = false;
	std::unique_ptr<PropTransport> transport;
};

using Print = std::function<void(const juce::String& line)>;

int list(std::vector<FoundProp>& props, const Print& print);

// Flashes every bootloader-mode prop of the image's type, in parallel, and
// returns once all have finished. sleepMs is the state machine's poll sleep
// (a real sleep in the app, a no-op in tests).
int flash(const FirmwareImage& image, std::vector<FoundProp>& props, bool force, const Print& print,
		  const std::function<void(int)>& sleepMs);
} // namespace Cli

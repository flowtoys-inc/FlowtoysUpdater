/*
  ==============================================================================

    PropTransport.h

    The seam the flash protocol (PropSession) is written against: one open
    prop, sending and receiving 64-byte reports in strict lock-step.
    HidTransport implements it over hidapi; the unit tests implement it with
    a simulated bootloader. Depends on juce_core only.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <optional>

class PropTransport
{
public:
	virtual ~PropTransport() = default;

	// Sends one report. payload is exactly PACKET_SIZE bytes and carries no
	// report ID: adding one is the transport's job.
	virtual void write(const juce::MemoryBlock& payload) = 0;

	// The next input report, or nullopt if none arrives within timeoutMs.
	// A timeout of 0 only takes a report that is already queued.
	virtual std::optional<juce::MemoryBlock> read(int timeoutMs) = 0;
};

/*
  ==============================================================================

    HidTransport.h

    PropTransport over one open hidapi device. Owns the handle and closes it
    when destroyed.

  ==============================================================================
*/

#pragma once

#include "PropTransport.h"
#include "PropConstants.h"
#include "hidapi.h"

class HidTransport : public PropTransport
{
public:
	explicit HidTransport(hid_device* device) :
		device(device)
	{
	}

	~HidTransport() override
	{
		if (device != nullptr) hid_close(device);
	}

	HidTransport(const HidTransport&) = delete;
	HidTransport& operator=(const HidTransport&) = delete;

	void write(const juce::MemoryBlock& payload) override
	{
		//hidapi wants the report ID first: 0x00, then the 64-byte report.
		juce::MemoryBlock report(payload.getSize() + 1, true);
		report.copyFrom(payload.getData(), 1, payload.getSize());
		hid_write(device, static_cast<const unsigned char*>(report.getData()), report.getSize());
	}

	std::optional<juce::MemoryBlock> read(int timeoutMs) override
	{
		unsigned char response[PACKET_SIZE];
		int numRead = hid_read_timeout(device, response, PACKET_SIZE, timeoutMs);
		if (numRead > 0) return juce::MemoryBlock(response, (size_t)numRead);
		return std::nullopt;
	}

private:
	hid_device* device;
};

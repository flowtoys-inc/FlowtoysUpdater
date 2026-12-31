/*
  ==============================================================================

    PropSession.h

    The bootloader protocol and the flash state machine for one prop, written
    against PropTransport and kept free of hidapi, threads and GUI code so it
    can be unit-tested with a simulated bootloader. Depends on juce_core only.

    The wire format is frozen (brain/HID-PROTOCOL.md): fielded bootloaders
    depend on every byte here.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <memory>
#include "PropConstants.h"
#include "PropTransport.h"
#include "FlashOutcome.h"

class PropSession
{
public:
	//Commands and status values
	enum Command
	{
		GetStatus = 0x00,
		Reset = 0x02,
		AppReset = 0xff,
		Update = 0x01,
		Data = 0x80,
		GetVersion = 0x10
	};

	enum Subject
	{
		Bootloader = 1,
		App = 2
	};

	enum Status
	{
		NotSet = 0,
		Idle = 2,
		EraseBusy = 3,
		ProgramIdle = 4,
		ProgramBusy = 5,
		ProgramDone = 6,
		Error = 10
	};

	// How long one read waits for a reply. Combined with the
	// 20-consecutive-misses rule in sendGetStatus this gives a device ~20s
	// of total silence before it is declared gone (#10).
	static constexpr int readTimeoutMs = 1000;
	static constexpr int maxConsecutiveMisses = 20;
	// Once every byte is acknowledged, the wait between polls for
	// ProgramDone. The program phase gives up after maxConsecutiveMisses
	// such answered polls without it, about 2s.
	static constexpr int programDoneWaitMs = 100;

	// Bytes the bootloader erases before programming, for erase progress.
	static int eraseSizeFor(PropType t) { return t == CAPSULE ? 51200 : 113664; }

	// What runFlash needs from whoever drives it (a thread in the app, a
	// plain loop in tests).
	class Hooks
	{
	public:
		virtual ~Hooks() = default;
		virtual bool shouldExit() = 0;
		virtual void sleepMs(int ms) = 0;
		virtual void progressChanged(float progression) = 0;
		// Called once when a flash ends, success or not, but never when it
		// is aborted through shouldExit(). On success it is called before
		// AppReset(App) is sent.
		virtual void flashFinished(bool success) = 0;
	};

	// transport may be null: every command is then a no-op and every read
	// gets no answer.
	PropSession(std::unique_ptr<PropTransport> transport, PropType type);
	virtual ~PropSession() = default;

	PropType type;

	//Infos
	uint16_t vid = 0;
	uint16_t pid = 0;
	uint16_t hw_rev = 0;
	uint16_t fw_rev = 0;
	juce::String fw_date;
	juce::String gitRevString;
	juce::String fwIdentString;
	juce::String fwVersion;

	Status deviceStatus = NotSet;
	int deviceAckStatus = 0;
	juce::String statusRawMessage;

	float progression = 0;
	//Set by the flash thread, read on the message thread. flashSucceeded and
	//flashOutcome are written before isFlashing turns false.
	std::atomic<bool> isFlashing{false};
	bool flashSucceeded = false;

	bool bootloaderActive = false;
	bool appActive = false;

	//flashing
	const juce::MemoryBlock* dataBlock = nullptr;
	int totalBytesToSend = 0;
	int expectedFwRev = 0;  //fw_rev from the image's meta, 0 if unknown
	int numNoResponses = 0; //check disconnected

	//Result of the post-flash GetVersion(App) read-back. Written by the flash
	//thread before it reports the end of the flash, read on the message
	//thread after that.
	FlashOutcome::Outcome flashOutcome = FlashOutcome::Outcome::WrittenUnverified;

	// First contact after the device is opened. An app-mode prop is asked to
	// reboot into its bootloader; a bootloader is asked for both versions.
	// Call it as soon as the device is open (brain/HID-PROTOCOL.md).
	void identify(bool bootloaderMode);

	// The whole flash sequence: reset to Idle, Update, erase, program,
	// read-back, AppReset(App). Blocks until it ends.
	void runFlash(Hooks& hooks);

	//Flashing routine
	void sendReset();
	void sendAppReset(Subject subject);
	void sendUpdate(int _totalBytesToSend);
	void sendData(const char* data, int length);
	bool sendGetStatus();                 //false if the device did not answer
	bool sendGetVersion(Subject subject); //false if the device did not answer
	void discardPendingInput();

	// The 64-byte report for AppReset(subject), for code that has no session.
	static juce::MemoryBlock appResetPacket(Subject subject);

private:
	std::unique_ptr<PropTransport> transport;

	void sendPacket(juce::MemoryOutputStream& data);
	std::unique_ptr<juce::MemoryInputStream> readResponse();
	static juce::MemoryBlock toPacket(const juce::MemoryOutputStream& stream);

	void setProgression(float value, Hooks& hooks);
	void fail(Hooks& hooks);
};

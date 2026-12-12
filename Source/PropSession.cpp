/*
  ==============================================================================

    PropSession.cpp

    Moved out of Prop.cpp. The bytes on the wire are the ones Prop::run()
    always sent; the host-side rules around them (when Data may be sent,
    draining stale replies, bounded waits) are in brain/HID-PROTOCOL.md.

  ==============================================================================
*/

#include "PropSession.h"

#ifdef _MSC_VER
#pragma warning(disable : 4189 4244)
#endif

using namespace juce;

PropSession::PropSession(std::unique_ptr<PropTransport> _transport, PropType _type) :
	type(_type),
	transport(std::move(_transport))
{
}

void PropSession::identify(bool bootloaderMode)
{
	if (!bootloaderMode)
	{
		DBG("App mode, reset to bootloader");
		sendAppReset(Subject::Bootloader);
		sendGetStatus();
		return;
	}

	sendGetVersion(Bootloader);
	sendGetVersion(App);
}

void PropSession::sendReset()
{
	MemoryOutputStream s;
	s.writeInt(Command::Reset);
	sendPacket(s);
}

void PropSession::sendAppReset(Subject subject)
{
	MemoryOutputStream s;
	s.writeInt(Command::AppReset);
	s.writeInt(subject);
	sendPacket(s);
}

MemoryBlock PropSession::appResetPacket(Subject subject)
{
	MemoryOutputStream s;
	s.writeInt(Command::AppReset);
	s.writeInt(subject);
	return toPacket(s);
}

void PropSession::sendUpdate(int _totalBytesToSend)
{
	MemoryOutputStream s;
	s.writeInt(Command::Update);
	s.writeInt(_totalBytesToSend);
	s.writeInt(0); //CRC = 0
	s.writeShort((short)vid);
	s.writeShort((short)pid);
	s.writeShort((short)hw_rev);
	sendPacket(s);
}

void PropSession::sendData(const char* data, int length)
{
	MemoryOutputStream s;
	s.writeInt(Command::Data);
	s.write(data, (size_t)length);
	sendPacket(s);
}

bool PropSession::sendGetStatus()
{
	//A reply that came in after an earlier read timed out is still queued
	//and would be read as this request's answer, one request behind: the
	//ack would then lag the prop's real cursor for the rest of the flash.
	discardPendingInput();

	MemoryOutputStream s;
	s.writeInt(Command::GetStatus);
	sendPacket(s);
	std::unique_ptr<MemoryInputStream> result(readResponse());

	if (result != nullptr)
	{
		numNoResponses = 0; //only *consecutive* misses count towards a disconnect

		[[maybe_unused]] uint8_t cmd = (uint8_t)result->readByte();
		for (int i = 0; i < 3; i++)
			result->readByte(); //2 useless bytes
		deviceAckStatus = result->readInt();
		deviceStatus = (Status)result->readByte();

		statusRawMessage = result->readString();

		DBG("Status response : " << cmd << " / " << deviceAckStatus << " / " << deviceStatus << " : " << statusRawMessage);
		return true;
	}
	else
	{
		if (isFlashing)
		{
			numNoResponses++;
			if (numNoResponses >= maxConsecutiveMisses) deviceStatus = Error;
		}

		DBG("NO RESPONSE ! ");
	}

	return false;
}

bool PropSession::sendGetVersion(Subject subject)
{
	MemoryOutputStream s;
	s.writeInt(Command::GetVersion);
	s.writeInt(subject);
	sendPacket(s);

	std::unique_ptr<MemoryInputStream> result(readResponse());

	if (result != nullptr)
	{
		jassert(result->getDataSize() == 64);

		[[maybe_unused]] uint8_t cmd = (uint8_t)result->readByte();

		if (subject == App)
			appActive = result->readByte() == 1;
		else
			bootloaderActive = result->readByte() == 1;

		for (int i = 0; i < 2; i++)
			result->readByte(); //2 bytes padding

		int _vid = result->readShort();
		int _pid = result->readShort();
		int _hw_rev = result->readShort();
		int _fw_rev = result->readShort();
		int64 _fw_date = result->readInt();
		char git_rev[8];
		result->read(git_rev, 8);

		String _gitRevString = "unknown";
		if (CharPointer_ASCII::isValidString(git_rev, std::numeric_limits<int>::max()))
		{
			_gitRevString = String(git_rev);
		}

		if (subject == Bootloader)
		{
			vid = (uint16_t)_vid;
			pid = (uint16_t)_pid;
			hw_rev = (uint16_t)_hw_rev;
			gitRevString = _gitRevString;
		}
		else
		{
			fw_date = Time((int64)(_fw_date * 1000)).toString(true, false);
			fw_rev = (uint16_t)_fw_rev;
			fwVersion = String(fw_rev >> 8) + "." + String(fw_rev & 0xff);
		}

		DBG("Date bootloader " << (int64)(_fw_date * 1000) << " : " << fw_date);

		char fw_ident[20];
		result->read(fw_ident, 20);
		String fwString = "unknown";
		if (CharPointer_ASCII::isValidString(fw_ident, std::numeric_limits<int>::max()))
		{
			fwString = String(fw_ident);
		}

		if (subject == App) fwIdentString = fwString;

		DBG((subject == App ? "App" : "Bootloader") << " version response : cmd = " << (int)cmd << ", appActive = " << (int)appActive << ", bootloader active = " << (int)bootloaderActive << ", vid = " << String::toHexString(vid) << ", pid = " << String::toHexString(pid) << ", hw_rev = " << (int)hw_rev << ", fw_rev = " << fwVersion << ", date = " << fw_date << ", git rev = " << gitRevString << ", fwIdent = " << fwString);
		return true;
	}

	DBG("Result is null !");
	return false;
}

void PropSession::discardPendingInput()
{
	if (transport == nullptr) return;

	//The protocol is strictly lock-step with no correlation ids, so a reply
	//that arrived after its 1s read timeout would be taken as the answer to
	//the next request. Drop anything already queued (non-blocking reads).
	for (int i = 0; i < 16 && transport->read(0).has_value(); i++)
		DBG("Discarded a stale report");
}

MemoryBlock PropSession::toPacket(const MemoryOutputStream& stream)
{
	//Every report is exactly PACKET_SIZE bytes, zero-padded.
	MemoryBlock packet(stream.getData(), stream.getDataSize());
	if (packet.getSize() < PACKET_SIZE) packet.setSize(PACKET_SIZE, true);
	return packet;
}

void PropSession::sendPacket(MemoryOutputStream& stream)
{
	if (transport == nullptr)
	{
		DBG("Device null !");
		return;
	}

	transport->write(toPacket(stream));
}

std::unique_ptr<MemoryInputStream> PropSession::readResponse()
{
	if (transport == nullptr)
	{
		DBG("Device null !");
		return nullptr;
	}

	//Bounded read: a silent device must not hang the calling thread forever
	//(the old blocking hid_read did exactly that on macOS, #10).
	std::optional<MemoryBlock> response = transport->read(readTimeoutMs);
	if (!response.has_value() || response->getSize() == 0) return nullptr;

	return std::make_unique<MemoryInputStream>(*response, true);
}

void PropSession::setProgression(float value, Hooks& hooks)
{
	progression = value;
	hooks.progressChanged(progression);
}

void PropSession::fail(Hooks& hooks)
{
	progression = 0;
	isFlashing = false;
	hooks.flashFinished(false);
}

void PropSession::runFlash(Hooks& hooks)
{
	numNoResponses = 0;
	isFlashing = true;
	setProgression(0, hooks);

	sendGetStatus();

	sendGetStatus();

	if (deviceStatus != Idle)
	{
		sendReset();

		//Bounded: a device that never reaches Idle used to spin here forever (#10).
		while (deviceStatus != Idle && !hooks.shouldExit())
		{
			hooks.sleepMs(10);
			sendGetStatus();

			if (deviceStatus == Error)
			{
				DBG("ERROR while waiting for Idle: " << statusRawMessage);
				fail(hooks);
				return;
			}
		}

		if (hooks.shouldExit())
		{
			isFlashing = false;
			return;
		}
	}

	sendUpdate(totalBytesToSend);
	hooks.sleepMs(10);

	DBG("Erasing...");

	const int sizeToErase = eraseSizeFor(type);

	while (!hooks.shouldExit())
	{
		sendGetStatus();
		hooks.sleepMs(1);

		if (deviceStatus == Error)
		{
			DBG("ERROR ! " << statusRawMessage);
			fail(hooks);
			return;
		}
		else if (deviceStatus == EraseBusy)
		{
			DBG("Erasing...");
		}
		else if (deviceStatus == ProgramIdle)
		{
			DBG("Erase complete.");
			break;
		}

		DBG(deviceAckStatus);
		if (deviceAckStatus > 0)
		{
			float newProgression = jmin(deviceAckStatus * .5f / sizeToErase, .5f);
			if (newProgression - progression >= 0.005f) setProgression(newProgression, hooks);
		}
	}

	DBG("Flashing...");

	int currentPacket = 0;
	int pollsWithoutProgramDone = 0; //answered polls with every byte acknowledged

	while (!hooks.shouldExit())
	{
		bool answered = sendGetStatus();
		if (deviceStatus == Error)
		{
			DBG("ERROR ! " << statusRawMessage);
			fail(hooks);
			return;
		}
		else if (answered && deviceStatus == ProgramIdle && deviceAckStatus < totalBytesToSend)
		{
			//The device's acknowledged offset is the write cursor. Only trust
			//a fresh one: after a missed reply the device may already have
			//taken the last packet, and Data carries no offset, so bytes
			//built from the stale ack would be written further on (#68).
			char data[DATA_PACKET_MAX_LENGTH];
			memset(data, 0, sizeof(char) * DATA_PACKET_MAX_LENGTH);
			dataBlock->copyTo(data, deviceAckStatus, DATA_PACKET_MAX_LENGTH);
			sendData(data, DATA_PACKET_MAX_LENGTH);

			currentPacket++;
		}
		else if (deviceStatus == ProgramDone)
		{
			//Out of the loop
			break;
		}
		else if (answered && deviceAckStatus >= totalBytesToSend)
		{
			//Every byte is acknowledged but ProgramDone has not come. Answered
			//polls reset the disconnect count, so without this bound a prop
			//that never reports it would be polled forever.
			if (++pollsWithoutProgramDone >= maxConsecutiveMisses)
			{
				DBG("ERROR ! Every byte acknowledged, but no ProgramDone");
				fail(hooks);
				return;
			}
			hooks.sleepMs(programDoneWaitMs);
		}

		if (currentPacket % 10 == 0)
		{
			DBG("Progression : " << progression);
			setProgression(.5f + deviceAckStatus * .5f / totalBytesToSend, hooks);
		}
	}

	if (hooks.shouldExit())
	{
		isFlashing = false;
		return;
	}

	DBG("Flashing done, reading back the app version...");

	//Confirm the write before booting it. In the bootloader, GetVersion(App)
	//reads the version block from the app area of flash, so it reflects the
	//image just written. This matters most for Capsule 2.0: its app has no
	//USB, so after AppReset(App) it never reappears and this is the only
	//chance to check the result. isFlashing stays true until the outcome is
	//known, so the manager can't count this prop as finished early.
	discardPendingInput();
	bool answered = sendGetVersion(Subject::App);
	flashOutcome = FlashOutcome::classifyReadBack(answered, fw_rev, expectedFwRev);

	DBG("Read-back: " << (answered ? fwVersion : String("no answer")) << ", expected fw_rev " << expectedFwRev << " -> " << FlashOutcome::toString(flashOutcome));

	if (FlashOutcome::isFailure(flashOutcome))
	{
		//The bootloader holds a different app than the one sent. Stay in the
		//bootloader (no AppReset) so the prop can be flashed again.
		fail(hooks);
		return;
	}

	progression = 1;
	isFlashing = false;

	hooks.flashFinished(true);
	sendAppReset(Subject::App);
}

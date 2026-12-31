/*
  ==============================================================================

    FakeBootloader.h

    An in-memory flowtoys bootloader behind PropTransport, for the
    PropSession tests. It answers in strict lock-step like the real one
    (brain/HID-PROTOCOL.md): GetStatus and GetVersion get exactly one reply,
    every other command gets none. Faults are opt-in.

    What the real bootloader does in odd states (Data outside ProgramIdle, a
    second Update) was never observed; this fake ignores such commands.

  ==============================================================================
*/

#pragma once

#include <deque>
#include <optional>
#include <vector>
#include "PropSession.h"

// An image with a recognizable byte pattern, padded to whole Data packets
// like FirmwareImage does.
inline juce::MemoryBlock fakeImage(int bytes)
{
	const int padded = (bytes + DATA_PACKET_MAX_LENGTH - 1) / DATA_PACKET_MAX_LENGTH * DATA_PACKET_MAX_LENGTH;
	juce::MemoryBlock b((size_t)padded, true);
	for (int i = 0; i < bytes; i++)
		b[i] = (char)((i * 7 + 3) & 0xff);
	return b;
}

// Opt-in misbehavior for FakeBootloader. Outside the class so it can be a
// default argument there.
struct FakeBootloaderFaults
{
	// Status at power-up. Anything but Idle exercises the Reset path.
	PropSession::Status initialStatus = PropSession::Idle;
	// GetStatus polls after Reset before the device reports Idle.
	int resetPolls = 3;
	// Report Error instead of reaching Idle after Reset.
	bool errorWhileResetting = false;
	// Report Error once erasing starts.
	bool eraseError = false;
	// Report Error once the acknowledged offset reaches this.
	std::optional<int> programErrorAtOffset;
	// Ignore the first Data packet for this offset: the ack does not
	// move, so the host must send it again.
	std::optional<int> dropDataAtOffset;
	// After this many Data packets, ignore everything (like a prop that
	// dropped off the bus) until silentReplies requests have gone
	// unanswered, then answer again.
	std::optional<int> silentAfterDataPackets;
	int silentReplies = 1 << 30;
	// After ProgramDone, GetVersion(App) reports this instead of the
	// written image's fw_rev.
	std::optional<uint16_t> versionAfterFlash;
	// After ProgramDone, GetVersion(App) goes unanswered.
	bool noAppVersionAfterFlash = false;
	// After the first ProgramDone reply, queue one extra status reply, as
	// if an earlier reply had arrived after its read timed out. Only the
	// read-back's drain stands between it and GetVersion(App).
	bool lateReplyAtProgramDone = false;
	// Once this many Data packets were taken, lose the reply to the next
	// GetStatus (once). The prop did take the packet before it, so its ack
	// has moved on while the host still holds the previous one (#68).
	std::optional<int> lostStatusReplyAfterDataPackets;
	// Once this many Data packets were taken, the reply to the next
	// GetStatus (once) arrives only after the host's read timed out. It
	// then sits queued, and a host that does not drain before its next
	// request reads it as that request's reply, one request behind.
	std::optional<int> lateStatusReplyAfterDataPackets;
	// Acknowledge every byte but never report ProgramDone: the status
	// stays ProgramIdle with the ack at the image size.
	bool neverProgramDone = false;
};

class FakeBootloader : public PropTransport
{
public:
	using Status = PropSession::Status;
	using Faults = FakeBootloaderFaults;

	FakeBootloader(PropType type, uint16_t hwRev, uint16_t appFwRev, uint16_t imageFwRev, Faults faults = {}) :
		type(type),
		hwRev(hwRev),
		appFwRev(appFwRev),
		imageFwRev(imageFwRev),
		faults(faults),
		status(faults.initialStatus)
	{
	}

	// --- PropTransport

	void write(const juce::MemoryBlock& payload) override
	{
		packets.push_back(payload);
		const int command = u32(payload, 0);

		if (silent(command)) return;

		switch (command)
		{
			case PropSession::GetStatus: onGetStatus(); break;
			case PropSession::GetVersion: onGetVersion(u32(payload, 4)); break;
			case PropSession::Reset: onReset(); break;
			case PropSession::Update: onUpdate(payload); break;
			case PropSession::Data: onData(payload); break;
			case PropSession::AppReset: appResets.push_back(u32(payload, 4)); break;
			default: break;
		}
	}

	std::optional<juce::MemoryBlock> read(int timeoutMs) override
	{
		readTimeouts.push_back(timeoutMs);
		if (replies.empty())
		{
			//A held reply lands just after a waiting read gave up.
			if (lateReply.has_value() && timeoutMs > 0)
			{
				replies.push_back(*lateReply);
				lateReply.reset();
			}
			return std::nullopt;
		}
		juce::MemoryBlock r = replies.front();
		replies.pop_front();
		return r;
	}

	// --- What the host did

	juce::String appIdent = "app"; // the installed app's fw_ident; set it before the first request

	std::vector<juce::MemoryBlock> packets; // every report written, in order
	std::vector<int> readTimeouts;
	std::vector<int> appResets; // subject of each AppReset
	juce::MemoryBlock flash;    // bytes the host programmed
	int updateTotal = -1, updateCrc = -1, updateVid = -1, updatePid = -1, updateHwRev = -1;
	int dataPackets = 0;
	int eraseSize() const { return PropSession::eraseSizeFor(type); }

	int countCommand(int command) const
	{
		int n = 0;
		for (auto& p : packets)
			if (u32(p, 0) == command) n++;
		return n;
	}

	static int u32(const juce::MemoryBlock& b, size_t offset)
	{
		auto* d = static_cast<const uint8_t*>(b.getData());
		return (int)(d[offset] | (d[offset + 1] << 8) | (d[offset + 2] << 16) | ((uint32_t)d[offset + 3] << 24));
	}

	static int u16(const juce::MemoryBlock& b, size_t offset)
	{
		auto* d = static_cast<const uint8_t*>(b.getData());
		return d[offset] | (d[offset + 1] << 8);
	}

	static constexpr uint16_t vid = 0xF107;
	uint16_t pid() const { return (uint16_t)productIds[type]; }

private:
	enum class Phase
	{
		Waiting,   // before Update
		Resetting, // after Reset, counting polls to Idle
		Erasing,
		Programming,
		Done
	};

	PropType type;
	uint16_t hwRev;
	uint16_t appFwRev;
	uint16_t imageFwRev;
	Faults faults;

	Status status;
	Phase phase = Phase::Waiting;
	int ack = 0;
	int pollsInPhase = 0;
	bool droppedData = false;
	int silencedSoFar = 0; // requests left unanswered so far
	bool backOnBus = false;
	bool lostStatusReply = false;
	bool delayedStatusReply = false;
	bool queuedLateReplyAtDone = false;
	std::optional<juce::MemoryBlock> lateReply;
	juce::String message;
	std::deque<juce::MemoryBlock> replies;

	static constexpr int erasePolls = 5;

	bool silent(int command)
	{
		if (!faults.silentAfterDataPackets.has_value() || dataPackets < *faults.silentAfterDataPackets) return false;

		const bool asksReply = command == PropSession::GetStatus || command == PropSession::GetVersion;
		if (silencedSoFar < faults.silentReplies)
		{
			if (asksReply) silencedSoFar++;
			return true;
		}

		//Off the bus, the prop never saw what was sent while it was gone:
		//it is back only from the next request that expects a reply. (Data
		//has no offset field, so a Data packet the host built from a stale
		//ack would land at the wrong place: lostStatusReplyAfterDataPackets models that.)
		if (!backOnBus)
		{
			if (!asksReply) return true;
			backOnBus = true;
		}
		return false;
	}

	void reply(juce::MemoryOutputStream& s)
	{
		juce::MemoryBlock b(s.getData(), s.getDataSize());
		b.setSize(PACKET_SIZE, true);
		replies.push_back(b);
	}

	void queueStatus()
	{
		juce::MemoryOutputStream s;
		s.writeByte(PropSession::GetStatus);
		for (int i = 0; i < 3; i++)
			s.writeByte(0);
		s.writeInt(ack);
		s.writeByte((char)status);
		s.writeString(message);
		reply(s);
	}

	void onGetStatus()
	{
		pollsInPhase++;

		if (phase == Phase::Resetting && pollsInPhase >= faults.resetPolls)
		{
			if (faults.errorWhileResetting)
				setError("reset failed");
			else
			{
				status = PropSession::Idle;
				phase = Phase::Waiting;
			}
		}
		else if (phase == Phase::Erasing)
		{
			if (faults.eraseError)
				setError("erase failed");
			else if (pollsInPhase >= erasePolls)
			{
				status = PropSession::ProgramIdle;
				phase = Phase::Programming;
				ack = 0;
			}
			else
				ack = eraseSize() * pollsInPhase / erasePolls;
		}

		if (faults.lostStatusReplyAfterDataPackets.has_value() && dataPackets >= *faults.lostStatusReplyAfterDataPackets &&
			!lostStatusReply)
		{
			lostStatusReply = true;
			return;
		}

		if (faults.lateStatusReplyAfterDataPackets.has_value() && dataPackets >= *faults.lateStatusReplyAfterDataPackets &&
			!delayedStatusReply)
		{
			delayedStatusReply = true;
			queueStatus();
			lateReply = replies.back();
			replies.pop_back();
			return;
		}

		queueStatus();

		if (phase == Phase::Done && faults.lateReplyAtProgramDone && !queuedLateReplyAtDone)
		{
			queuedLateReplyAtDone = true;
			queueStatus();
		}
	}

	void onGetVersion(int subject)
	{
		if (subject == PropSession::App && phase == Phase::Done && faults.noAppVersionAfterFlash) return;

		const bool app = subject == PropSession::App;
		juce::MemoryOutputStream s;
		s.writeByte(PropSession::GetVersion);
		s.writeByte(1); //active
		s.writeByte(0);
		s.writeByte(0);
		s.writeShort((short)vid);
		s.writeShort((short)pid());
		s.writeShort((short)hwRev);
		s.writeShort((short)(app ? appFwRev : 0x0100));
		s.writeInt(1700000000); //fw_date, seconds
		const char gitRev[8] = {'a', 'b', 'c', '1', '2', '3', '4', 0};
		s.write(gitRev, 8);
		char ident[20] = {};
		(app ? appIdent : juce::String("boot")).copyToUTF8(ident, 20);
		s.write(ident, 20);
		reply(s);
	}

	void onReset()
	{
		phase = Phase::Resetting;
		pollsInPhase = 0;
	}

	void onUpdate(const juce::MemoryBlock& p)
	{
		if (status != PropSession::Idle) return;
		updateTotal = u32(p, 4);
		updateCrc = u32(p, 8);
		updateVid = u16(p, 12);
		updatePid = u16(p, 14);
		updateHwRev = u16(p, 16);
		flash.setSize((size_t)updateTotal, true);
		status = PropSession::EraseBusy;
		phase = Phase::Erasing;
		pollsInPhase = 0;
		ack = 0;
	}

	void onData(const juce::MemoryBlock& p)
	{
		if (phase != Phase::Programming || status != PropSession::ProgramIdle || ack >= updateTotal) return;
		dataPackets++;

		if (faults.dropDataAtOffset == ack && !droppedData)
		{
			droppedData = true;
			return;
		}

		const int n = juce::jmin(DATA_PACKET_MAX_LENGTH, updateTotal - ack);
		flash.copyFrom(static_cast<const char*>(p.getData()) + 4, ack, (size_t)n);
		ack += DATA_PACKET_MAX_LENGTH;

		if (faults.programErrorAtOffset.has_value() && ack >= *faults.programErrorAtOffset)
		{
			setError("program failed");
			return;
		}

		if (ack >= updateTotal)
		{
			ack = updateTotal;
			if (faults.neverProgramDone) return;
			status = PropSession::ProgramDone;
			phase = Phase::Done;
			appFwRev = faults.versionAfterFlash.value_or(imageFwRev);
		}
	}

	void setError(const juce::String& m)
	{
		status = PropSession::Error;
		message = m;
	}
};

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <algorithm>
#include <functional>
#include "FakeBootloader.h"
#include "FlashProgress.h"
#include "PropSession.h"

using Faults = FakeBootloader::Faults;
using Outcome = FlashOutcome::Outcome;

namespace
{
constexpr uint16_t oldFwRev = 0x0209;   // 2.9, in the prop before the flash
constexpr uint16_t imageFwRev = 0x020A; // 2.10, in the image being flashed

// Drives runFlash without a thread. Sleeps return at once; shouldExit()
// turns true after a bound so a broken state machine fails instead of
// hanging the test run.
struct TestHooks : PropSession::Hooks
{
	int maxPolls = 100000;
	std::optional<int> exitAfterSleeps;

	int polls = 0;
	std::vector<int> sleeps;
	std::vector<float> progress;
	std::vector<bool> finished;
	std::function<void()> onFinished;
	std::function<void()> onProgress;

	bool shouldExit() override
	{
		if (exitAfterSleeps.has_value() && (int)sleeps.size() >= *exitAfterSleeps) return true;
		return ++polls > maxPolls;
	}
	void sleepMs(int ms) override { sleeps.push_back(ms); }
	void progressChanged(float p) override
	{
		progress.push_back(p);
		if (onProgress) onProgress();
	}
	void flashFinished(bool success) override
	{
		finished.push_back(success);
		if (onFinished) onFinished();
	}
};

struct Rig
{
	std::unique_ptr<FakeBootloader> owned;
	FakeBootloader& fake;
	PropSession session;
	TestHooks hooks;
	juce::MemoryBlock image;

	explicit Rig(Faults faults = {}, PropType type = CLUB, uint16_t hwRev = 0x600, int imageBytes = 1000) :
		owned(std::make_unique<FakeBootloader>(type, hwRev, oldFwRev, imageFwRev, faults)),
		fake(*owned),
		session(std::move(owned), type),
		image(fakeImage(imageBytes))
	{
	}

	void flash(int expectedFwRev = imageFwRev)
	{
		session.identify(true);
		session.dataBlock = &image;
		session.totalBytesToSend = (int)image.getSize();
		session.expectedFwRev = expectedFwRev;
		session.runFlash(hooks);
	}

	bool flashMatchesImage() const { return fake.flash == image; }
};
} // namespace

TEST_CASE("identify asks a bootloader for both versions and reads them")
{
	Rig rig({}, CAPSULE, 0x400);
	rig.session.identify(true);

	REQUIRE(rig.fake.packets.size() == 2);
	CHECK(FakeBootloader::u32(rig.fake.packets[0], 0) == PropSession::GetVersion);
	CHECK(FakeBootloader::u32(rig.fake.packets[0], 4) == PropSession::Bootloader);
	CHECK(FakeBootloader::u32(rig.fake.packets[1], 4) == PropSession::App);

	CHECK(rig.session.vid == 0xF107);
	CHECK(rig.session.pid == 0x1000);
	CHECK(rig.session.hw_rev == 0x400);
	CHECK(rig.session.fw_rev == oldFwRev);
	CHECK(rig.session.fwVersion == "2.9");
	CHECK(rig.session.gitRevString == "abc1234");
	CHECK(rig.session.fwIdentString == "app");
}

TEST_CASE("identify sends an app-mode prop to its bootloader")
{
	Rig rig;
	rig.session.identify(false);

	CHECK(rig.fake.appResets == std::vector<int>{PropSession::Bootloader});
	CHECK(rig.fake.countCommand(PropSession::GetStatus) == 1);
	CHECK(rig.fake.countCommand(PropSession::GetVersion) == 0);
}

TEST_CASE("every report is 64 bytes, zero-padded, read with a 1s timeout")
{
	Rig rig;
	rig.flash();

	for (auto& p : rig.fake.packets)
		CHECK(p.getSize() == PACKET_SIZE);

	//GetStatus is the u32 command word and nothing else.
	auto& first = rig.fake.packets[2];
	REQUIRE(FakeBootloader::u32(first, 0) == PropSession::GetStatus);
	for (size_t i = 0; i < PACKET_SIZE; i++)
		CHECK(first[i] == 0);

	//Only the stale-report drains poll without waiting.
	for (int t : rig.fake.readTimeouts)
		CHECK((t == PropSession::readTimeoutMs || t == 0));
}

TEST_CASE("a healthy Vision flashes every byte, verifies, then boots the app")
{
	Rig rig;
	std::vector<int> appResetsWhenFinished;
	rig.hooks.onFinished = [&]
	{ appResetsWhenFinished = rig.fake.appResets; };
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
	CHECK(rig.session.flashOutcome == Outcome::Verified);
	CHECK(rig.session.flashSucceeded);
	CHECK(rig.session.progression == 1.0f);
	CHECK_FALSE(rig.session.isFlashing);

	//Success is reported first, then the prop is booted into the new app.
	CHECK(appResetsWhenFinished.empty());
	CHECK(rig.fake.appResets == std::vector<int>{PropSession::App});
	CHECK(FakeBootloader::u32(rig.fake.packets.back(), 0) == PropSession::AppReset);

	//No Reset when the device starts Idle.
	CHECK(rig.fake.countCommand(PropSession::Reset) == 0);
}

TEST_CASE("Update carries the size, a zero CRC and the bootloader's own ids")
{
	Rig rig({}, CAPSULE, 0x300, 610);
	rig.flash();

	CHECK(rig.fake.updateTotal == 660); //610 padded to 11 packets of 60
	CHECK(rig.fake.updateCrc == 0);
	CHECK(rig.fake.updateVid == 0xF107);
	CHECK(rig.fake.updatePid == 0x1000);
	CHECK(rig.fake.updateHwRev == 0x300);
	CHECK(rig.fake.dataPackets == 11);
}

TEST_CASE("erase progress uses each prop type's erase size and stays under half")
{
	for (PropType type : {CAPSULE, CLUB})
	{
		Rig rig({}, type);
		rig.flash();

		//The fake's ack climbs through the erase size in 5 polls: 1/5..4/5.
		const float firstEraseStep = 0.5f * (float)(rig.fake.eraseSize() / 5) / (float)rig.fake.eraseSize();
		REQUIRE(rig.hooks.progress.size() >= 2);
		CHECK(rig.hooks.progress[0] == 0.0f);
		CHECK_THAT(rig.hooks.progress[1], Catch::Matchers::WithinAbs(firstEraseStep, 1e-4));

		for (float p : rig.hooks.progress)
		{
			CHECK(p >= 0.0f);
			CHECK(p <= 1.0f);
		}
	}

	CHECK(PropSession::eraseSizeFor(CAPSULE) == 51200);
	CHECK(PropSession::eraseSizeFor(CLUB) == 113664);
}

TEST_CASE("a device that is not Idle is Reset and polled every 10ms until it is")
{
	Faults f;
	f.initialStatus = PropSession::ProgramIdle;
	f.resetPolls = 4;
	Rig rig(f);
	rig.flash();

	CHECK(rig.fake.countCommand(PropSession::Reset) == 1);
	REQUIRE(rig.hooks.sleeps.size() >= 4);
	for (int i = 0; i < 4; i++)
		CHECK(rig.hooks.sleeps[(size_t)i] == 10);
	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
}

TEST_CASE("an Error while waiting for Idle fails before anything is erased")
{
	Faults f;
	f.initialStatus = PropSession::EraseBusy;
	f.errorWhileResetting = true;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.fake.countCommand(PropSession::Update) == 0);
	CHECK(rig.fake.appResets.empty());
	CHECK(rig.session.progression == 0.0f);
	CHECK_FALSE(rig.session.isFlashing);
}

TEST_CASE("an Error during erase fails without sending data")
{
	Faults f;
	f.eraseError = true;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.fake.dataPackets == 0);
	CHECK(rig.fake.appResets.empty());
}

TEST_CASE("an Error while programming fails and leaves the prop in its bootloader")
{
	Faults f;
	f.programErrorAtOffset = 300;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.fake.appResets.empty());
	CHECK(rig.fake.countCommand(PropSession::GetVersion) == 2); //identify only, no read-back
}

TEST_CASE("the acknowledged offset is the write cursor: a lost packet is sent again")
{
	Faults f;
	f.dropDataAtOffset = 120;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
	CHECK(rig.fake.dataPackets == (int)rig.image.getSize() / DATA_PACKET_MAX_LENGTH + 1);
}

TEST_CASE("20 consecutive unanswered polls while flashing mean the prop is gone (#10)")
{
	Faults f;
	f.silentAfterDataPackets = 3;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.session.numNoResponses == PropSession::maxConsecutiveMisses);
	CHECK(rig.fake.appResets.empty());
}

TEST_CASE("silence shorter than 20 polls is survived and the flash completes")
{
	Faults f;
	f.silentAfterDataPackets = 3;
	f.silentReplies = PropSession::maxConsecutiveMisses - 1;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
	CHECK(rig.session.numNoResponses == 0);
}

TEST_CASE("the disconnect rule is exactly 20 consecutive misses, as brain/HID-PROTOCOL.md says")
{
	// The tests above compare against PropSession::maxConsecutiveMisses, so
	// they would follow the constant if it changed. This one pins the
	// documented number: Faults::silentAfterDataPackets starts the silence,
	// Faults::silentReplies is how many requests go unanswered before the
	// prop is back.
	for (int silentReplies : {19, 20})
	{
		Faults f;
		f.silentAfterDataPackets = 3;
		f.silentReplies = silentReplies;
		Rig rig(f);
		rig.flash();

		const bool survives = silentReplies < 20;
		CHECK(rig.hooks.finished == std::vector<bool>{survives});
		CHECK(rig.fake.appResets.empty() == !survives);
	}
}

TEST_CASE("a lost status reply never makes the host resend data from a stale offset (#68)")
{
	// The prop took Data at 120 and moved its ack to 180, but the status
	// reply saying so is lost. Data has no offset field, so bytes built from
	// the stale 120 would be written at 180.
	Faults f;
	f.lostStatusReplyAfterDataPackets = 3;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
	CHECK(rig.fake.dataPackets == (int)rig.image.getSize() / DATA_PACKET_MAX_LENGTH);
}

TEST_CASE("a status reply that arrives late is drained, not read as the next request's reply")
{
	// The reply to the poll after the 3rd Data packet lands only after its
	// read timed out. Read as the next poll's reply, every later ack is one
	// request behind: Data is built from an offset the prop has already
	// passed and written one packet further on.
	Faults f;
	f.lateStatusReplyAfterDataPackets = 3;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.flashMatchesImage());
	CHECK(rig.fake.dataPackets == (int)rig.image.getSize() / DATA_PACKET_MAX_LENGTH);
}

TEST_CASE("every GetStatus is preceded by a drain of queued reports")
{
	Rig rig;
	rig.flash();

	//Each GetStatus write is matched by one non-blocking read before it.
	const int polls = rig.fake.countCommand(PropSession::GetStatus);
	CHECK(std::count(rig.fake.readTimeouts.begin(), rig.fake.readTimeouts.end(), 0) >= polls);
}

TEST_CASE("a prop that acknowledges every byte but never reports ProgramDone fails, not hangs")
{
	Faults f;
	f.neverProgramDone = true;
	Rig rig(f);
	rig.flash();

	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.fake.appResets.empty());
	CHECK(rig.fake.countCommand(PropSession::GetVersion) == 2); //identify only: no read-back
	CHECK(rig.hooks.polls < 1000);

	//It waits between those polls instead of spinning.
	CHECK(std::count(rig.hooks.sleeps.begin(), rig.hooks.sleeps.end(), PropSession::programDoneWaitMs) ==
		  PropSession::maxConsecutiveMisses - 1);
}

TEST_CASE("a prop at 100% that then fails is never counted as finished before that")
{
	Faults f;
	f.neverProgramDone = true;
	Rig rig(f, CLUB, 0x600, 10 * DATA_PACKET_MAX_LENGTH);

	int finishedEarly = 0;
	auto summary = [&]
	{ return FlashProgress::summarize({{rig.session.isFlashing, false, rig.session.progression}}); };
	rig.hooks.onProgress = [&]
	{
		if (summary().finished) finishedEarly++;
	};
	rig.flash();

	CHECK(std::count(rig.hooks.progress.begin(), rig.hooks.progress.end(), 1.f) > 0);
	CHECK(finishedEarly == 0);
	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(summary().finished);
	CHECK(summary().numErrored == 1);
}

TEST_CASE("a failed flash after a good one doesn't keep the good result")
{
	Rig rig;
	rig.flash();
	REQUIRE(rig.session.flashSucceeded);

	rig.flash(imageFwRev + 1); //the read-back no longer matches
	CHECK(rig.hooks.finished == std::vector<bool>{true, false});
	CHECK_FALSE(rig.session.flashSucceeded);
}

TEST_CASE("misses before flashing starts are not counted towards a disconnect")
{
	struct Deaf : PropTransport
	{
		void write(const juce::MemoryBlock&) override {}
		std::optional<juce::MemoryBlock> read(int) override { return std::nullopt; }
	};
	PropSession session(std::make_unique<Deaf>(), CLUB);
	for (int i = 0; i < 30; i++)
		session.sendGetStatus();
	CHECK(session.numNoResponses == 0);
	CHECK(session.deviceStatus == PropSession::NotSet);
}

TEST_CASE("a read-back of another version fails and skips AppReset")
{
	Faults f;
	f.versionAfterFlash = (uint16_t)0x0208;
	Rig rig(f);
	rig.flash();

	CHECK(rig.session.flashOutcome == Outcome::Failed);
	CHECK(rig.hooks.finished == std::vector<bool>{false});
	CHECK(rig.fake.appResets.empty());
	CHECK(rig.session.progression == 0.0f);
}

TEST_CASE("an unanswered read-back is written-unverified, still a success")
{
	Faults f;
	f.noAppVersionAfterFlash = true;
	Rig rig(f);
	rig.flash();

	CHECK(rig.session.flashOutcome == Outcome::WrittenUnverified);
	CHECK(rig.hooks.finished == std::vector<bool>{true});
	CHECK(rig.fake.appResets == std::vector<int>{PropSession::App});
}

TEST_CASE("an image with no fw_rev in its meta is written-unverified")
{
	Rig rig;
	rig.flash(0);

	CHECK(rig.session.flashOutcome == Outcome::WrittenUnverified);
	CHECK(rig.hooks.finished == std::vector<bool>{true});
}

TEST_CASE("a late reply queued before the read-back is discarded, not misread")
{
	Faults f;
	f.lateReplyAtProgramDone = true;
	Rig rig(f);
	rig.flash();

	CHECK(rig.session.flashOutcome == Outcome::Verified);
	CHECK(rig.session.fw_rev == imageFwRev);
	CHECK(std::count(rig.fake.readTimeouts.begin(), rig.fake.readTimeouts.end(), 0) >= 2);
}

TEST_CASE("stopping the thread mid-erase ends quietly: no result, no AppReset")
{
	Rig rig;
	rig.hooks.exitAfterSleeps = 3; //Update's 10ms, then two erase polls
	rig.flash();

	CHECK(rig.hooks.finished.empty());
	CHECK_FALSE(rig.session.isFlashing);
	CHECK(rig.fake.appResets.empty());
	CHECK(rig.fake.dataPackets == 0);
}

TEST_CASE("the AppReset packet used to wake app-mode props is the same as the session's")
{
	juce::MemoryBlock p = PropSession::appResetPacket(PropSession::Bootloader);
	REQUIRE(p.getSize() == PACKET_SIZE);
	CHECK(FakeBootloader::u32(p, 0) == 0xff);
	CHECK(FakeBootloader::u32(p, 4) == 1);
	for (size_t i = 8; i < PACKET_SIZE; i++)
		CHECK(p[i] == 0);
}

TEST_CASE("without a transport every command is a no-op and reads get no answer")
{
	PropSession session(nullptr, CAPSULE);
	session.identify(true);
	CHECK_FALSE(session.sendGetVersion(PropSession::App));
	session.discardPendingInput();
	CHECK(session.deviceStatus == PropSession::NotSet);
}

#include <catch2/catch_test_macros.hpp>
#include "Cli.h"
#include "FakeBootloader.h"

using Cli::Command;

namespace
{
constexpr uint16_t oldFwRev = 0x0209;
constexpr uint16_t newFwRev = 0x020A;

Cli::Options parse(std::initializer_list<const char*> args)
{
	juce::StringArray a;
	for (auto* s : args)
		a.add(s);
	return Cli::parse(a);
}

// Hands the CLI a transport while the test keeps the fake: the CLI owns
// and destroys its transports, but the test checks the fake afterwards.
struct Borrowed : PropTransport
{
	explicit Borrowed(FakeBootloader& f) :
		fake(f)
	{
	}
	FakeBootloader& fake;
	void write(const juce::MemoryBlock& p) override { fake.write(p); }
	std::optional<juce::MemoryBlock> read(int t) override { return fake.read(t); }
};

// Props on a simulated USB bus. Keeps a pointer to each prop's fake so tests
// can see what the CLI sent after it took ownership of the transport.
struct Bus
{
	std::vector<Cli::FoundProp> props;
	std::vector<std::unique_ptr<FakeBootloader>> fakes;
	std::vector<juce::String> lines;
	Cli::Print print = [this](const juce::String& l)
	{ lines.push_back(l); };
	std::function<void(int)> noSleep = [](int) {};

	FakeBootloader& addBootloader(PropType type, uint16_t hwRev, FakeBootloader::Faults faults = {})
	{
		auto fake = std::make_unique<FakeBootloader>(type, hwRev, oldFwRev, newFwRev, faults);
		FakeBootloader& ref = *fake;
		Cli::FoundProp p;
		p.serial = "S" + juce::String((int)props.size());
		p.product = displayNames[type] + " Bootloader";
		p.type = type;
		p.bootloaderMode = true;
		p.transport = std::make_unique<Borrowed>(ref);
		props.push_back(std::move(p));
		fakes.push_back(std::move(fake));
		return ref;
	}

	void addAppMode(PropType type)
	{
		Cli::FoundProp p;
		p.serial = "A" + juce::String((int)props.size());
		p.type = type;
		props.push_back(std::move(p));
	}

	bool printed(const juce::String& text) const
	{
		for (auto& l : lines)
			if (l.contains(text)) return true;
		return false;
	}
};

FirmwareImage image(PropType type, int hwRev, int bytes = 600)
{
	FirmwareImage img;
	img.data = fakeImage(bytes);
	img.totalBytesToSend = (int)img.data.getSize();
	img.fwRev = newFwRev;
	img.versionString = "2.10";
	img.hwRev = hwRev;
	img.pid = productIds[type];
	img.vid = flowtoysVID;
	return img;
}

bool wasFlashed(const FakeBootloader& f, const FirmwareImage& img)
{
	return f.flash == img.data && f.appResets == std::vector<int>{PropSession::App};
}

bool untouched(const FakeBootloader& f)
{
	return f.countCommand(PropSession::Update) == 0 && f.countCommand(PropSession::Data) == 0 && f.appResets.empty();
}
} // namespace

// --- Parsing

TEST_CASE("cli: no arguments, or only platform ones, starts the GUI")
{
	CHECK(parse({}).command == Command::None);
	CHECK(parse({"-psn_0_12345"}).command == Command::None);
	CHECK(parse({"-NSDocumentRevisionsDebugMode", "YES"}).command == Command::None);
}

TEST_CASE("cli: each command parses")
{
	CHECK(parse({"--version"}).command == Command::Version);
	CHECK(parse({"--list"}).command == Command::List);
	CHECK(parse({"--list-firmware"}).command == Command::ListFirmware);
	CHECK(parse({"--help"}).command == Command::Help);
	CHECK(parse({"--help"}).error.isEmpty());

	auto f = parse({"--flash", "fw.fwimg"});
	CHECK(f.command == Command::Flash);
	CHECK(f.imagePath == "fw.fwimg");
	CHECK_FALSE(f.force);

	auto forced = parse({"--force", "--flash", "dir/fw.fwimg"});
	CHECK(forced.command == Command::Flash);
	CHECK(forced.imagePath == "dir/fw.fwimg");
	CHECK(forced.force);
}

TEST_CASE("cli: bad arguments become help with an error")
{
	for (auto o : {parse({"--flash"}), parse({"--flash", "--force"}), parse({"--frobnicate"}), parse({"--list", "--version"}),
				   parse({"--force"}), parse({"--list", "--force"})})
	{
		CHECK(o.command == Command::Help);
		CHECK(o.error.isNotEmpty());
		CHECK_FALSE(o.force);
	}
}

// --- --list

TEST_CASE("cli --list: nothing connected is not an error")
{
	Bus bus;
	CHECK(Cli::list(bus.props, bus.print) == Cli::Ok);
	CHECK(bus.lines == std::vector<juce::String>{"no props found"});
}

TEST_CASE("cli --list: shows each bootloader's revisions and leaves app-mode props alone")
{
	Bus bus;
	auto& capsule = bus.addBootloader(CAPSULE, 0x400);
	bus.addAppMode(CLUB);

	CHECK(Cli::list(bus.props, bus.print) == Cli::Ok);
	CHECK(bus.printed("2 props found"));
	CHECK(bus.printed("Capsule 2.0 S0: bootloader, hardware rev D (0x400), firmware 2.9 (app), bootloader abc1234"));
	CHECK(bus.printed("Vision A1: app mode"));
	CHECK(untouched(capsule));
}

TEST_CASE("cli --list: a bootloader that doesn't answer is reported, not shown as rev notset")
{
	Bus bus;
	FakeBootloader::Faults deaf;
	deaf.silentAfterDataPackets = 0;
	bus.addBootloader(CLUB, 0x600, deaf);

	CHECK(Cli::list(bus.props, bus.print) == Cli::Ok);
	CHECK(bus.printed("did not answer"));
}

// --- --flash

TEST_CASE("cli --flash: a matching Vision is flashed and verified")
{
	Bus bus;
	auto& vision = bus.addBootloader(CLUB, 0x600);
	auto img = image(CLUB, 0x600);

	CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
	CHECK(wasFlashed(vision, img));
	CHECK(bus.printed("Vision S0: done (verified)"));
	CHECK(bus.lines.back() == FlashOutcome::endScreenText(1, 0, false));
}

TEST_CASE("cli --flash: several props flash in parallel")
{
	Bus bus;
	auto& a = bus.addBootloader(CLUB, 0x600);
	auto& b = bus.addBootloader(CLUB, 0x600);
	auto& c = bus.addBootloader(CLUB, 0x600);
	auto img = image(CLUB, 0x600, 3000);

	CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
	CHECK(wasFlashed(a, img));
	CHECK(wasFlashed(b, img));
	CHECK(wasFlashed(c, img));
}

TEST_CASE("cli --flash: a hardware revision mismatch is refused without --force")
{
	Bus bus;
	auto& capsule = bus.addBootloader(CAPSULE, 0x400);

	CHECK(Cli::flash(image(CAPSULE, 0x500), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(capsule));
	CHECK(bus.printed("--force"));
}

TEST_CASE("cli --flash: --force overrides a hardware revision mismatch, with a warning")
{
	Bus bus;
	auto& capsule = bus.addBootloader(CAPSULE, 0x400);
	auto img = image(CAPSULE, 0x500);

	CHECK(Cli::flash(img, bus.props, true, bus.print, bus.noSleep) == Cli::Ok);
	CHECK(wasFlashed(capsule, img));
	CHECK(bus.printed("warning:"));
}

TEST_CASE("cli --flash: Capsule revisions C and D take each other's firmware, Vision's don't")
{
	{
		Bus bus;
		auto& capsule = bus.addBootloader(CAPSULE, 0x300);
		auto img = image(CAPSULE, 0x400);
		CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
		CHECK(wasFlashed(capsule, img));
	}
	{
		Bus bus;
		auto& vision = bus.addBootloader(CLUB, 0x300);
		CHECK(Cli::flash(image(CLUB, 0x400), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
		CHECK(untouched(vision));
	}
}

TEST_CASE("cli --flash: Visions with mixed revisions are refused, even with --force")
{
	Bus bus;
	auto& f = bus.addBootloader(CLUB, 0x600);
	auto& g = bus.addBootloader(CLUB, 0x700);

	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, true, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(f));
	CHECK(untouched(g));
}

TEST_CASE("cli --flash: Capsules D and E together are refused, even with --force")
{
	// They need different firmware, and all props flashed together get the same one.
	Bus bus;
	auto& d = bus.addBootloader(CAPSULE, 0x400);
	auto& e = bus.addBootloader(CAPSULE, 0x500);

	CHECK(Cli::flash(image(CAPSULE, 0x400), bus.props, true, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(d));
	CHECK(untouched(e));
	CHECK(bus.printed("refused: the connected Capsule 2.0 props have different hardware revisions"));
}

TEST_CASE("cli --flash: Capsules C and D together share firmware and flash")
{
	Bus bus;
	auto& c = bus.addBootloader(CAPSULE, 0x300);
	auto& d = bus.addBootloader(CAPSULE, 0x400);
	auto img = image(CAPSULE, 0x400);

	CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
	CHECK(wasFlashed(c, img));
	CHECK(wasFlashed(d, img));
}

TEST_CASE("cli --flash: Visions C and E together are refused")
{
	Bus bus;
	auto& c = bus.addBootloader(CLUB, 0x300);
	auto& e = bus.addBootloader(CLUB, 0x500);

	CHECK(Cli::flash(image(CLUB, 0x300), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(c));
	CHECK(untouched(e));
	CHECK(bus.printed("refused: the connected Vision props have different hardware revisions"));
}

TEST_CASE("cli --flash: Visions C and D together are refused, they have no shared firmware")
{
	Bus bus;
	auto& c = bus.addBootloader(CLUB, 0x300);
	auto& d = bus.addBootloader(CLUB, 0x400);

	CHECK(Cli::flash(image(CLUB, 0x300), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(c));
	CHECK(untouched(d));
}

TEST_CASE("cli --flash: Visions of different types together are refused, even with --force")
{
	Bus bus;
	auto& club = bus.addBootloader(CLUB, 0x600);
	auto& spin = bus.addBootloader(CLUB, 0x600);
	club.appIdent = "flowOS/club";
	spin.appIdent = "flowOS/spin17";

	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, true, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(club));
	CHECK(untouched(spin));
	CHECK(bus.printed("refused: different types of Vision are connected. update one kind at a time"));
}

TEST_CASE("cli --flash: a Vision that doesn't name its type goes alone")
{
	{
		Bus bus;
		auto& a = bus.addBootloader(CLUB, 0x600);
		auto& b = bus.addBootloader(CLUB, 0x600);
		a.appIdent = b.appIdent = "flowOS";
		CHECK(Cli::flash(image(CLUB, 0x600), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
		CHECK(untouched(a));
		CHECK(untouched(b));
		CHECK(bus.printed("refused: one of these props doesn't say which type it is."));
	}
	Bus bus;
	bus.addBootloader(CLUB, 0x600).appIdent = "flowOS";
	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
}

TEST_CASE("cli --flash: Capsules without firmware still flash together")
{
	Bus bus;
	bus.addBootloader(CAPSULE, 0x500).appIdent = "";
	bus.addBootloader(CAPSULE, 0x500).appIdent = "flowOS";
	CHECK(Cli::flash(image(CAPSULE, 0x500), bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
}

TEST_CASE("cli --flash: props of the other type and app-mode props are skipped")
{
	Bus bus;
	auto& capsule = bus.addBootloader(CAPSULE, 0x600);
	bus.addAppMode(CLUB);
	auto& vision = bus.addBootloader(CLUB, 0x600);
	auto img = image(CLUB, 0x600);

	CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::Ok);
	CHECK(untouched(capsule));
	CHECK(wasFlashed(vision, img));
	CHECK(bus.printed("skipping Capsule 2.0 S0"));
	CHECK(bus.printed("skipping Vision A1: in app mode"));
}

TEST_CASE("cli --flash: nothing to flash is refused")
{
	Bus bus;
	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);

	bus.addBootloader(CAPSULE, 0x400);
	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, false, bus.print, bus.noSleep) == Cli::Refused);
}

TEST_CASE("cli --flash: an image for an unknown product is refused")
{
	Bus bus;
	auto& vision = bus.addBootloader(CLUB, 0x600);
	auto img = image(CLUB, 0x600);
	img.pid = 0x1234;

	CHECK(Cli::flash(img, bus.props, true, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(untouched(vision));
}

TEST_CASE("cli --flash: a bootloader that doesn't answer is skipped, never flashed blind")
{
	Bus bus;
	FakeBootloader::Faults deaf;
	deaf.silentAfterDataPackets = 0;
	auto& silent = bus.addBootloader(CLUB, 0x600, deaf);

	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, true, bus.print, bus.noSleep) == Cli::Refused);
	CHECK(silent.countCommand(PropSession::Update) == 0);
}

TEST_CASE("cli --flash: one failure fails the run, the other props still finish")
{
	Bus bus;
	FakeBootloader::Faults broken;
	broken.eraseError = true;
	auto& bad = bus.addBootloader(CLUB, 0x600, broken);
	auto& good = bus.addBootloader(CLUB, 0x600);
	auto img = image(CLUB, 0x600);

	CHECK(Cli::flash(img, bus.props, false, bus.print, bus.noSleep) == Cli::FlashFailed);
	CHECK(bad.appResets.empty());
	CHECK(wasFlashed(good, img));
	CHECK(bus.printed("Vision S0: FAILED"));
}

TEST_CASE("cli --flash: a read-back of other firmware is reported as such")
{
	Bus bus;
	FakeBootloader::Faults wrong;
	wrong.versionAfterFlash = (uint16_t)0x0101;
	bus.addBootloader(CLUB, 0x600, wrong);

	CHECK(Cli::flash(image(CLUB, 0x600), bus.props, false, bus.print, bus.noSleep) == Cli::FlashFailed);
	CHECK(bus.printed("the read-back shows different firmware"));
}

/*
  ==============================================================================

    Cli.cpp

  ==============================================================================
*/

#include "Cli.h"
#include "FirmwareDefault.h"
#include "FlashOutcome.h"
#include "PropSession.h"
#include <mutex>
#include <thread>

using namespace juce;

namespace Cli
{
Options parse(const StringArray& args)
{
	Options o;
	auto fail = [&o](const String& message)
	{
		o = {};
		o.command = Command::Help;
		o.error = message;
		return o;
	};

	for (int i = 0; i < args.size(); i++)
	{
		const String& a = args[i];
		if (!a.startsWith("--")) continue;

		Command c = Command::None;
		if (a == "--help")
			c = Command::Help;
		else if (a == "--version")
			c = Command::Version;
		else if (a == "--list")
			c = Command::List;
		else if (a == "--list-firmware")
			c = Command::ListFirmware;
		else if (a == "--flash")
		{
			c = Command::Flash;
			if (i + 1 >= args.size() || args[i + 1].startsWith("--")) return fail("--flash needs a .fwimg file or a firmware name from --list-firmware");
			o.imagePath = args[++i];
		}
		else if (a == "--force")
		{
			o.force = true;
			continue;
		}
		else
			return fail("unknown option " + a);

		if (o.command != Command::None && o.command != c) return fail("use one command at a time");
		o.command = c;
	}

	if (o.force && o.command != Command::Flash) return fail("--force only applies to --flash");
	return o;
}

String usage()
{
	return "usage: FlowtoysUpdater [--version | --list | --list-firmware | --flash <firmware> [--force] | --help]\n"
		   "  --version         print the app version and exit\n"
		   "  --list            list connected props and exit\n"
		   "  --list-firmware   list the firmware on flowtoys' server and exit\n"
		   "  --flash           flash every connected prop of the firmware's type that is in its bootloader.\n"
		   "                    <firmware> is a .fwimg file, or a name from --list-firmware to download\n"
		   "  --force           flash even if a prop's hardware revision doesn't match the firmware\n"
		   "with no option, the app opens its window.\n"
		   "exit codes: 0 ok, 1 a flash failed, 2 bad arguments or image, 3 refused (nothing flashed),\n"
		   "4 firmware list or file could not be downloaded";
}

static String hwRevText(int hwRev)
{
	return "rev " + FirmwareImage::getHwRevNameforHwRev(hwRev) + " (0x" + String::toHexString(hwRev) + ")";
}

static String propName(const FoundProp& p)
{
	return displayNames[p.type] + " " + p.serial;
}

int list(std::vector<FoundProp>& props, const Print& print)
{
	if (props.empty())
	{
		print("no props found");
		return Ok;
	}

	print(String((int)props.size()) + (props.size() == 1 ? " prop found:" : " props found:"));
	for (auto& p : props)
	{
		if (!p.bootloaderMode || p.transport == nullptr)
		{
			print("  " + propName(p) + ": app mode (put it in its bootloader to flash it)");
			continue;
		}

		PropSession session(std::move(p.transport), p.type);
		session.identify(true);
		if (session.vid == 0)
		{
			print("  " + propName(p) + ": bootloader, did not answer (unplug it and plug it back in)");
			continue;
		}

		print("  " + propName(p) + ": bootloader, hardware " + hwRevText(session.hw_rev) + ", firmware " + session.fwVersion +
			  " (" + session.fwIdentString + "), bootloader " + session.gitRevString);
	}

	return Ok;
}

namespace
{
// Runs one prop's flash on its own thread and reports progress at 25% steps.
struct FlashJob : PropSession::Hooks
{
	FlashJob(std::unique_ptr<PropTransport> t, PropType type, String name, const Print& print, std::mutex& printLock,
			 const std::function<void(int)>& sleep) :
		session(std::move(t), type),
		name(std::move(name)),
		print(print),
		printLock(printLock),
		sleep(sleep)
	{
	}

	PropSession session;
	String name;
	const Print& print;
	std::mutex& printLock;
	const std::function<void(int)>& sleep;
	int lastQuarter = 0;
	bool success = false;

	void say(const String& line)
	{
		std::lock_guard<std::mutex> l(printLock);
		print(line);
	}

	bool shouldExit() override { return false; }
	void sleepMs(int ms) override { sleep(ms); }
	void progressChanged(float p) override
	{
		const int quarter = (int)(p * 4);
		if (quarter <= lastQuarter || quarter >= 4) return;
		lastQuarter = quarter;
		say("  " + name + ": " + String(quarter * 25) + "%");
	}
	void flashFinished(bool ok) override { success = ok; }
};
} // namespace

int flash(const FirmwareImage& image, std::vector<FoundProp>& props, bool force, const Print& print,
		  const std::function<void(int)>& sleepMs)
{
	PropType imageType = NOTSET;
	for (int i = 1; i < TYPE_MAX; i++)
		if (productIds[i] == image.pid) imageType = (PropType)i;

	if (imageType == NOTSET)
	{
		print("refused: the image is for an unknown product (usb_pid 0x" + String::toHexString(image.pid) + ")");
		return Refused;
	}

	print("image: " + displayNames[imageType] + " firmware " + image.versionString + ", hardware " + hwRevText(image.hwRev));

	std::mutex printLock;
	std::vector<std::unique_ptr<FlashJob>> jobs;

	for (auto& p : props)
	{
		if (p.type != imageType)
		{
			print("skipping " + propName(p) + ": the image is for " + displayNames[imageType]);
			continue;
		}
		if (!p.bootloaderMode || p.transport == nullptr)
		{
			print("skipping " + propName(p) + ": in app mode, put it in its bootloader first");
			continue;
		}

		auto job = std::make_unique<FlashJob>(std::move(p.transport), p.type, propName(p), print, printLock, sleepMs);
		job->session.identify(true);
		if (job->session.vid == 0)
		{
			print("skipping " + propName(p) + ": did not answer (unplug it and plug it back in)");
			continue;
		}
		jobs.push_back(std::move(job));
	}

	if (jobs.empty())
	{
		print("refused: no " + displayNames[imageType] + " in its bootloader to flash");
		return Refused;
	}

	//Same rule as the connect screen: props flashed together must take the same
	//firmware. Capsule C and D mix; any other difference is refused, even with --force.
	std::vector<int> revs;
	for (auto& j : jobs)
		revs.push_back(j->session.hw_rev);
	if (!FirmwareImage::sameFirmwareFamily(revs, imageType == CAPSULE))
	{
		print("refused: the connected " + displayNames[imageType] + " props have different hardware revisions; flash them separately");
		return Refused;
	}

	if (imageType == CLUB)
	{
		std::vector<String> idents;
		for (auto& j : jobs)
			idents.push_back(j->session.fwIdentString);
		const String issue = FirmwareDefault::visionTypesIssue(idents);
		if (issue.isNotEmpty())
		{
			print("refused: " + issue.replace("\n", " "));
			return Refused;
		}
	}

	for (auto& j : jobs)
	{
		if (FirmwareImage::isHardwareRevCompatible(image.hwRev, j->session.hw_rev, imageType == CAPSULE)) continue;

		const String mismatch = j->name + " is hardware " + hwRevText(j->session.hw_rev) + ", the image is for " + hwRevText(image.hwRev);
		if (!force)
		{
			print("refused: " + mismatch + ". Add --force only if you are sure.");
			return Refused;
		}
		print("warning: " + mismatch + ", flashing anyway (--force)");
	}

	print("flashing " + String((int)jobs.size()) + (jobs.size() == 1 ? " prop" : " props") + ", do not disconnect until complete");

	std::vector<std::thread> threads;
	for (auto& j : jobs)
	{
		j->session.dataBlock = &image.data;
		j->session.totalBytesToSend = image.totalBytesToSend;
		j->session.expectedFwRev = image.fwRev;
		threads.emplace_back([&job = *j]
							 { job.session.runFlash(job); });
	}
	for (auto& t : threads)
		t.join();

	int numVerified = 0, numUnverified = 0, numFailed = 0;
	bool anyCapsule = false;
	for (auto& j : jobs)
	{
		if (!j->success)
		{
			numFailed++;
			print("  " + j->name + ": FAILED" + (FlashOutcome::isFailure(j->session.flashOutcome) ? String(" (the read-back shows different firmware)") : String()));
			continue;
		}

		if (j->session.flashOutcome == FlashOutcome::Outcome::Verified)
			numVerified++;
		else
			numUnverified++;
		anyCapsule = anyCapsule || j->session.type == CAPSULE;
		print("  " + j->name + ": done (" + FlashOutcome::toString(j->session.flashOutcome) + ")");
	}

	if (numFailed > 0)
	{
		print(String(numFailed) + " failed. Unplug and plug those props back in, then flash again.");
		return FlashFailed;
	}

	print(FlashOutcome::endScreenText(numVerified, numUnverified, anyCapsule));
	return Ok;
}
} // namespace Cli

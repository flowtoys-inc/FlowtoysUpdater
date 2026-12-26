/*
  ==============================================================================

    CliHid.cpp

  ==============================================================================
*/

#include "CliHid.h"
#include "CliFirmware.h"
#include "HidTransport.h"
#include "Network.h"
#include "PropSession.h"
#include "hidapi.h"
#include <iostream>

using namespace juce;

//Without curl, JUCE on Linux speaks plain HTTP only, so every firmware and
//update download fails, in the wizard too. CMakeLists.txt: NEEDS_CURL.
#if (JUCE_LINUX || JUCE_BSD) && !JUCE_USE_CURL
#error "build with NEEDS_CURL: the firmware server is HTTPS only"
#endif

namespace
{
void printLine(const String& line)
{
	std::cout << line.toStdString() << std::endl;
}

bool isKnownProduct(int pid)
{
	return pid == productIds[CAPSULE] || pid == productIds[CLUB];
}

// Every flowtoys prop on USB, one entry per serial number. Bootloader-mode
// props are opened (the CLI talks to them); app-mode props are not.
std::vector<Cli::FoundProp> findProps()
{
	std::vector<Cli::FoundProp> found;
	StringArray seen;

	hid_device_info* infos = hid_enumerate(flowtoysVID, 0);
	for (hid_device_info* d = infos; d != nullptr; d = d->next)
	{
		if (!isKnownProduct(d->product_id) || d->serial_number == nullptr) continue;
		String serial(d->serial_number);
		if (seen.contains(serial)) continue;
		seen.add(serial);

		Cli::FoundProp p;
		p.serial = serial;
		p.product = String(d->product_string);
		p.type = propTypeForProductID(d->product_id);
		p.bootloaderMode = p.product.toLowerCase().contains("bootloader");

		if (p.bootloaderMode)
		{
			hid_device* h = hid_open(d->vendor_id, d->product_id, d->serial_number);
			if (h == nullptr)
			{
				printLine("could not open " + displayNames[p.type] + " " + serial + " (in use by another program? on Linux, see the udev rule in the README)");
				continue;
			}
			p.transport = std::make_unique<HidTransport>(h);
		}

		found.push_back(std::move(p));
	}
	hid_free_enumeration(infos);
	return found;
}

int countAppModeVisions()
{
	int n = 0;
	hid_device_info* infos = hid_enumerate(flowtoysVID, (unsigned short)productIds[CLUB]);
	for (hid_device_info* d = infos; d != nullptr; d = d->next)
		if (!String(d->product_string).toLowerCase().contains("bootloader")) n++;
	hid_free_enumeration(infos);
	return n;
}

// Like the wizard: a Vision in app mode is asked to reboot into its
// bootloader. Waits up to 5s for it to come back.
void rebootAppModeVisions()
{
	bool sent = false;
	hid_device_info* infos = hid_enumerate(flowtoysVID, (unsigned short)productIds[CLUB]);
	for (hid_device_info* d = infos; d != nullptr; d = d->next)
	{
		if (String(d->product_string).toLowerCase().contains("bootloader")) continue;
		if (hid_device* h = hid_open(d->vendor_id, d->product_id, d->serial_number))
		{
			HidTransport t(h);
			t.write(PropSession::appResetPacket(PropSession::Subject::Bootloader));
			sent = true;
		}
	}
	hid_free_enumeration(infos);
	if (!sent) return;

	printLine("rebooting Vision props into their bootloader...");
	for (int i = 0; i < 50 && countAppModeVisions() > 0; i++)
		Thread::sleep(100);
	Thread::sleep(500); //let the bootloader finish enumerating
}

bool fetchUrl(const String& url, MemoryBlock& out)
{
	if (!Network::isAvailable())
	{
		printLine("downloading needs libcurl, which isn't installed (Debian/Ubuntu: libcurl4)");
		return false;
	}

	int statusCode = 0;
	auto stream = URL(url).createInputStream(URL::InputStreamOptions(URL::ParameterHandling::inAddress)
												 .withConnectionTimeoutMs(10000)
												 .withStatusCode(&statusCode));
	if (stream == nullptr || statusCode != 200) return false;
	stream->readIntoMemoryBlock(out);
	return true;
}

int flashFile(const Cli::Options& o)
{
	//The wizard's cache folder (FirmwareManager), so either one can use what the other saved.
	const File cacheFolder = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("FlowtoysFirmwares");
	int exitCode = Cli::Ok;
	auto image = CliFirmware::resolve(o.imagePath, File::getCurrentWorkingDirectory(), cacheFolder, fetchUrl, printLine, exitCode);
	if (image == nullptr) return exitCode;

	if (image->pid == productIds[CLUB]) rebootAppModeVisions();

	std::vector<Cli::FoundProp> props = findProps();
	return Cli::flash(*image, props, o.force, printLine, [](int ms)
					  { Thread::sleep(ms); });
}
} // namespace

#if JUCE_WINDOWS
void attachParentConsole(); // WinConsole.cpp
#endif

namespace CliHid
{
int run(const Cli::Options& o, const String& appName, const String& version)
{
#if JUCE_WINDOWS
	attachParentConsole();
#endif

	switch (o.command)
	{
		case Cli::Command::Version:
			printLine(appName + " " + version);
			return Cli::Ok;

		case Cli::Command::List:
		{
			std::vector<Cli::FoundProp> props = findProps();
			return Cli::list(props, printLine);
		}

		case Cli::Command::ListFirmware: return CliFirmware::list(fetchUrl, printLine);

		case Cli::Command::Flash: return flashFile(o);

		case Cli::Command::Help:
		case Cli::Command::None: break;
	}

	if (o.error.isNotEmpty()) printLine(o.error);
	printLine(Cli::usage());
	return o.error.isNotEmpty() ? Cli::UsageError : Cli::Ok;
}
} // namespace CliHid

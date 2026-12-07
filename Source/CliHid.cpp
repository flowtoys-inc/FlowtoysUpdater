/*
  ==============================================================================

    CliHid.cpp

  ==============================================================================
*/

#include "CliHid.h"
#include "HidTransport.h"
#include "PropSession.h"
#include "hidapi.h"
#include <iostream>

using namespace juce;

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

int flashFile(const Cli::Options& o)
{
	File f = File::getCurrentWorkingDirectory().getChildFile(o.imagePath);
	FileInputStream in(f);
	std::unique_ptr<FirmwareImage> image = in.openedOk() ? FirmwareImage::parse(in, DATA_PACKET_MAX_LENGTH) : nullptr;
	if (image == nullptr)
	{
		printLine("cannot read " + f.getFullPathName() + " as a .fwimg firmware image");
		return Cli::UsageError;
	}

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

		case Cli::Command::Flash: return flashFile(o);

		case Cli::Command::Help:
		case Cli::Command::None: break;
	}

	if (o.error.isNotEmpty()) printLine(o.error);
	printLine(Cli::usage());
	return o.error.isNotEmpty() ? Cli::UsageError : Cli::Ok;
}
} // namespace CliHid

/*
  ==============================================================================

    CliFirmware.cpp

  ==============================================================================
*/

#include "CliFirmware.h"
#include <juce_cryptography/juce_cryptography.h>
#include "FirmwareFile.h"
#include "PropConstants.h"

using namespace juce;

namespace CliFirmware
{
namespace
{
// ok is false after printing why.
FirmwareCatalog::ParseResult fetchCatalog(const Fetch& fetch, const Cli::Print& print)
{
	FirmwareCatalog::ParseResult catalog;
	MemoryBlock json;
	if (!fetch(FirmwareCatalog::indexUrl, json))
	{
		print("could not download the firmware list from " + FirmwareCatalog::indexUrl);
		return catalog;
	}

	catalog = FirmwareCatalog::parseIndex(json.toString());
	if (!catalog.ok) print("the firmware list from " + FirmwareCatalog::indexUrl + " is not valid (" + catalog.error + ")");
	return catalog;
}

std::unique_ptr<FirmwareImage> parse(const MemoryBlock& bytes)
{
	MemoryInputStream in(bytes, false);
	return FirmwareImage::parse(in, DATA_PACKET_MAX_LENGTH);
}

bool matches(const FirmwareCatalog::Entry& e, const MemoryBlock& bytes)
{
	return FirmwareCatalog::matches(e, (int64)bytes.getSize(), SHA256(bytes).toHexString());
}
} // namespace

int list(const Fetch& fetch, const Cli::Print& print)
{
	const auto catalog = fetchCatalog(fetch, print);
	if (!catalog.ok) return Cli::DownloadFailed;

	print(String(catalog.entries.size()) + (catalog.entries.size() == 1 ? " firmware file:" : " firmware files:"));
	for (const auto& e : catalog.entries)
	{
		String details;
		for (int i = 1; i < TYPE_MAX; i++)
			if (productIds[i] == e.pid)
				details = displayNames[i] + ", rev " + FirmwareImage::getHwRevNameforHwRev(e.hwRev) + ", " +
						  String(e.fwRev >> 8) + "." + String(e.fwRev & 0xff) + ": ";
		print("  " + details + e.file);
	}
	return Cli::Ok;
}

std::unique_ptr<FirmwareImage> resolve(const String& argument, const File& workingDir, const File& cacheFolder,
									   const Fetch& fetch, const Cli::Print& print, int& exitCode)
{
	exitCode = Cli::UsageError;

	const File local = workingDir.getChildFile(argument);
	const String name = argument.endsWith(".fwimg") ? argument : argument + ".fwimg";
	if (local.existsAsFile() || !FirmwareCatalog::isSafeFileName(name))
	{
		//No cache folder passed: a file the user named is never deleted.
		auto image = FirmwareFile::load(local, DATA_PACKET_MAX_LENGTH, File());
		if (image == nullptr) print("cannot read " + local.getFullPathName() + " as a .fwimg firmware image");
		return image;
	}

	const File saved = cacheFolder.getChildFile(name);
	const auto catalog = fetchCatalog(fetch, print);
	if (!catalog.ok)
	{
		if (saved.existsAsFile())
			if (auto image = FirmwareFile::load(saved, DATA_PACKET_MAX_LENGTH, cacheFolder))
			{
				print("using the saved copy of " + name);
				return image;
			}
		print("there is no file named " + name + " here, and no saved copy to use");
		exitCode = Cli::DownloadFailed;
		return nullptr;
	}

	const FirmwareCatalog::Entry* entry = nullptr;
	for (const auto& e : catalog.entries)
		if (e.file == name) entry = &e;
	if (entry == nullptr)
	{
		print("no file here and no firmware on the server is named " + name + ". --list-firmware shows the names.");
		return nullptr;
	}

	MemoryBlock bytes;
	if (!saved.existsAsFile() || !saved.loadFileAsData(bytes) || !matches(*entry, bytes))
	{
		print("downloading " + name);
		bytes.reset();
		if (!fetch(FirmwareCatalog::fileUrl(name), bytes) || !matches(*entry, bytes))
		{
			print("the download of " + name + " failed or is damaged, try again");
			exitCode = Cli::DownloadFailed;
			return nullptr;
		}

		//Failing to save only costs a download next time.
		if (!cacheFolder.createDirectory() || !saved.replaceWithData(bytes.getData(), bytes.getSize()))
			print("could not save a copy in " + cacheFolder.getFullPathName());
	}

	auto image = parse(bytes);
	if (image == nullptr) print("cannot read " + name + " as a .fwimg firmware image");
	return image;
}
} // namespace CliFirmware

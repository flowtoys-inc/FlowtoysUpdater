#include <catch2/catch_test_macros.hpp>
#include <juce_cryptography/juce_cryptography.h>
#include <map>
#include "CliFirmware.h"

using juce::File;
using juce::MemoryBlock;
using juce::String;

namespace
{
const String capsuleE = "flowOS 2.12-capsule-e.fwimg";
const String clubF = "flowOS 2.10-club (short handle, delphin)-f.fwimg";

MemoryBlock fwimg(int pid, int hwRev, int fwRev)
{
	const String meta = "{\"usb_vid\": 61703, \"usb_pid\": " + String(pid) + ", \"fw_rev\": " + String(fwRev) + ", \"hw_rev\": " + String(hwRev) + "}";
	const String data = "some firmware bytes";
	juce::ZipFile::Builder builder;
	for (auto& [name, content] : {std::pair<String, String>{"meta", meta}, {"data", data}})
		builder.addEntry(std::make_unique<juce::MemoryInputStream>(content.toRawUTF8(), content.getNumBytesAsUTF8(), true), 5, name, juce::Time());

	juce::MemoryOutputStream out;
	builder.writeToStream(out, nullptr);
	return out.getMemoryBlock();
}

// The firmware server, in memory, plus a working folder and a cache folder on
// disk that are deleted afterwards. Records every URL asked for.
struct Server
{
	struct Item
	{
		String file;
		int pid, hwRev, fwRev;
		MemoryBlock bytes;
	};
	std::vector<Item> items;
	bool online = true;
	String indexOverride;
	std::map<String, MemoryBlock> downloadOverride;
	std::vector<String> requests;
	std::vector<String> lines;
	int exitCode = -1;

	File root = File::createTempFile("clifw");
	File work = root.getChildFile("work");
	File cache = root.getChildFile("cache");

	Server()
	{
		work.createDirectory();
		add(capsuleE, 0x1000, 0x500, 0x020C);
		add(clubF, 0x1001, 0x600, 0x020A);
	}
	~Server() { root.deleteRecursively(); }

	void add(const String& file, int pid, int hwRev, int fwRev) { items.push_back({file, pid, hwRev, fwRev, fwimg(pid, hwRev, fwRev)}); }

	String index() const
	{
		juce::StringArray entries;
		for (auto& i : items)
			entries.add("{\"file\": " + juce::JSON::toString(i.file) + ", \"size\": " + String((juce::int64)i.bytes.getSize()) +
						", \"sha256\": \"" + juce::SHA256(i.bytes).toHexString() + "\", \"pid\": " + String(i.pid) +
						", \"hw_rev\": " + String(i.hwRev) + ", \"fw_rev\": " + String(i.fwRev) + "}");
		return "{\"schema\": 1, \"firmware\": [" + entries.joinIntoString(",") + "]}";
	}

	CliFirmware::Fetch fetch = [this](const String& url, MemoryBlock& out)
	{
		requests.push_back(url);
		if (!online) return false;
		if (url == FirmwareCatalog::indexUrl)
		{
			const String json = indexOverride.isNotEmpty() ? indexOverride : index();
			out = MemoryBlock(json.toRawUTF8(), json.getNumBytesAsUTF8());
			return true;
		}
		for (auto& i : items)
		{
			if (url != FirmwareCatalog::fileUrl(i.file)) continue;
			out = downloadOverride.count(i.file) != 0 ? downloadOverride[i.file] : i.bytes;
			return true;
		}
		return false;
	};
	Cli::Print print = [this](const String& l)
	{ lines.push_back(l); };

	std::unique_ptr<FirmwareImage> resolve(const String& argument)
	{
		return CliFirmware::resolve(argument, work, cache, fetch, print, exitCode);
	}

	bool printed(const String& text) const
	{
		for (auto& l : lines)
			if (l.contains(text)) return true;
		return false;
	}
};
} // namespace

// --- --list-firmware

TEST_CASE("cli --list-firmware: shows every file on the server with its prop, revision and version")
{
	Server s;
	CHECK(CliFirmware::list(s.fetch, s.print) == Cli::Ok);
	CHECK(s.printed("2 firmware files"));
	CHECK(s.printed("Capsule 2.0, rev E, 2.12: " + capsuleE));
	CHECK(s.printed("Vision, rev F, 2.10: " + clubF));
	CHECK(s.requests == std::vector<String>{FirmwareCatalog::indexUrl}); //nothing is downloaded
}

TEST_CASE("cli --list-firmware: an index without the optional details still lists names")
{
	Server s;
	s.indexOverride = "{\"schema\": 1, \"firmware\": [{\"file\": \"a.fwimg\", \"size\": 1, \"sha256\": \"" + String::repeatedString("ab", 32) + "\"}]}";
	CHECK(CliFirmware::list(s.fetch, s.print) == Cli::Ok);
	CHECK(s.printed("a.fwimg"));
}

TEST_CASE("cli --list-firmware: no network, or a captive portal, fails with its own exit code")
{
	Server s;
	SECTION("offline") { s.online = false; }
	SECTION("captive portal") { s.indexOverride = "<html>Sign in to Wi-Fi</html>"; }
	CHECK(CliFirmware::list(s.fetch, s.print) == Cli::DownloadFailed);
}

// --- --flash <file or name>

TEST_CASE("cli --flash: a local file is used without touching the network")
{
	Server s;
	const auto bytes = fwimg(0x1000, 0x400, 0x0209);
	s.work.getChildFile(capsuleE).replaceWithData(bytes.getData(), bytes.getSize()); //even with a server file's name
	auto img = s.resolve(capsuleE);
	REQUIRE(img != nullptr);
	CHECK(img->hwRev == 0x400);
	CHECK(s.requests.empty());
}

TEST_CASE("cli --flash: a local file that isn't firmware is reported and left alone")
{
	Server s;
	const File bad = s.work.getChildFile("bad.fwimg");
	bad.replaceWithText("not a zip");
	CHECK(s.resolve("bad.fwimg") == nullptr);
	CHECK(s.exitCode == Cli::UsageError);
	CHECK(s.printed("cannot read"));
	CHECK(bad.existsAsFile());
	CHECK(s.requests.empty());
}

TEST_CASE("cli --flash: a missing path is never looked up on the server")
{
	Server s;
	CHECK(s.resolve("dir/" + capsuleE) == nullptr);
	CHECK(s.exitCode == Cli::UsageError);
	CHECK(s.requests.empty());
}

TEST_CASE("cli --flash: a server name downloads only that file and saves it")
{
	Server s;
	auto img = s.resolve(clubF);
	REQUIRE(img != nullptr);
	CHECK(img->hwRev == 0x600);
	CHECK(s.requests == std::vector<String>{FirmwareCatalog::indexUrl, FirmwareCatalog::fileUrl(clubF)});
	CHECK(s.cache.getNumberOfChildFiles(File::findFiles) == 1);
	CHECK(s.cache.getChildFile(clubF).existsAsFile());

	s.requests.clear();
	REQUIRE(s.resolve(clubF) != nullptr); //the saved copy is current, so no second download
	CHECK(s.requests == std::vector<String>{FirmwareCatalog::indexUrl});
}

TEST_CASE("cli --flash: the .fwimg ending is optional for a server name")
{
	Server s;
	CHECK(s.resolve("flowOS 2.12-capsule-e") != nullptr);
}

TEST_CASE("cli --flash: a saved copy that doesn't match the server is downloaded again")
{
	Server s;
	s.cache.createDirectory();
	s.cache.getChildFile(capsuleE).replaceWithText("damaged");
	REQUIRE(s.resolve(capsuleE) != nullptr);
	CHECK(s.cache.getChildFile(capsuleE).getSize() == (juce::int64)s.items[0].bytes.getSize());
}

TEST_CASE("cli --flash: a download that doesn't match the server's sha256 is never used or saved")
{
	Server s;
	s.downloadOverride[capsuleE] = fwimg(0x1000, 0x400, 0x020C); //valid firmware, but not the listed bytes
	CHECK(s.resolve(capsuleE) == nullptr);
	CHECK(s.exitCode == Cli::DownloadFailed);
	CHECK_FALSE(s.cache.getChildFile(capsuleE).exists());
}

TEST_CASE("cli --flash: a name the server doesn't have points to --list-firmware")
{
	Server s;
	CHECK(s.resolve("flowOS 9.9-capsule-e.fwimg") == nullptr);
	CHECK(s.exitCode == Cli::UsageError);
	CHECK(s.printed("--list-firmware"));
}

TEST_CASE("cli --flash: offline, a saved copy is used and anything else fails")
{
	Server s;
	REQUIRE(s.resolve(capsuleE) != nullptr);
	s.online = false;
	CHECK(s.resolve(capsuleE) != nullptr);
	CHECK(s.printed("using the saved copy"));

	CHECK(s.resolve(clubF) == nullptr);
	CHECK(s.exitCode == Cli::DownloadFailed);
	CHECK(s.printed("no file named " + clubF + " here")); //it may be a mistyped local file
}

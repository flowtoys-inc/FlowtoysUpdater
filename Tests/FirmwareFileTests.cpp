#include <catch2/catch_test_macros.hpp>
#include "FirmwareFile.h"

static constexpr int packetLength = 60; // DATA_PACKET_MAX_LENGTH

namespace
{
// A fresh temp directory with a "FlowtoysFirmwares" cache inside it and a
// "Downloads" folder beside it, removed again at the end of the test.
struct Dirs
{
	juce::TemporaryFile tmp;
	juce::File root = tmp.getFile();
	juce::File cache = root.getChildFile("FlowtoysFirmwares");
	juce::File user = root.getChildFile("Downloads");

	Dirs()
	{
		REQUIRE(cache.createDirectory());
		REQUIRE(user.createDirectory());
	}
	~Dirs() { root.deleteRecursively(); }
};
} // namespace

TEST_CASE("an empty file outside the cache is rejected and left in place")
{
	Dirs d;
	auto f = d.user.getChildFile("empty.fwimg");
	REQUIRE(f.create());

	CHECK(FirmwareFile::load(f, packetLength, d.cache) == nullptr);
	CHECK(f.existsAsFile());
}

TEST_CASE("an unparseable file outside the cache is rejected and left in place")
{
	Dirs d;
	auto f = d.user.getChildFile("corrupt.fwimg");
	REQUIRE(f.replaceWithText("not a zip"));

	CHECK(FirmwareFile::load(f, packetLength, d.cache) == nullptr);
	CHECK(f.existsAsFile());
	CHECK(f.loadFileAsString() == "not a zip");
}

TEST_CASE("an invalid file in the cache is deleted so it is downloaded again")
{
	Dirs d;
	auto empty = d.cache.getChildFile("empty.fwimg");
	auto corrupt = d.cache.getChildFile("corrupt.fwimg");
	REQUIRE(empty.create());
	REQUIRE(corrupt.replaceWithText("not a zip"));

	CHECK(FirmwareFile::load(empty, packetLength, d.cache) == nullptr);
	CHECK(FirmwareFile::load(corrupt, packetLength, d.cache) == nullptr);
	CHECK_FALSE(empty.exists());
	CHECK_FALSE(corrupt.exists());
}

TEST_CASE("a file beside the cache with a name sharing its prefix is not in the cache")
{
	Dirs d;
	auto sibling = d.root.getChildFile("FlowtoysFirmwaresBackup");
	REQUIRE(sibling.createDirectory());
	auto f = sibling.getChildFile("corrupt.fwimg");
	REQUIRE(f.replaceWithText("not a zip"));

	CHECK_FALSE(FirmwareFile::isInCache(f, d.cache));
	CHECK(FirmwareFile::load(f, packetLength, d.cache) == nullptr);
	CHECK(f.existsAsFile());
}

TEST_CASE("with no cache folder nothing is deleted")
{
	Dirs d;
	auto f = d.user.getChildFile("corrupt.fwimg");
	REQUIRE(f.replaceWithText("not a zip"));

	CHECK(FirmwareFile::load(f, packetLength, juce::File()) == nullptr);
	CHECK(f.existsAsFile());
}

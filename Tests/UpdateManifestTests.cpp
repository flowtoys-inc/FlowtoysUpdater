#include <catch2/catch_test_macros.hpp>
#include "UpdateManifest.h"

using juce::String;

namespace
{
const String sha = String::repeatedString("ab", 32);
const String otherSha = String::repeatedString("cd", 32);

juce::var manifest(const String& files)
{
	return juce::JSON::parse("{\"version\": \"1.3.0\", \"osxInstaller\": \"pkg\", \"files\": {" + files + "}}");
}

String fileJson(const String& name, const String& size = "5000000", const String& hash = sha)
{
	return juce::JSON::toString(name) + ": {\"size\": " + size + ", \"sha256\": \"" + hash + "\"}";
}
} // namespace

TEST_CASE("new clients read update.json and installers over HTTPS from the updater bucket")
{
	CHECK(UpdateManifest::updateJsonUrl == "https://updater.flowtoys.com/fusion/update.json");
	CHECK(UpdateManifest::downloadBaseUrl == "https://updater.flowtoys.com/fusion/app/");
}

TEST_CASE("the entry for the file being downloaded is found by its exact name")
{
	auto e = UpdateManifest::expectedFor(manifest(fileJson("FlowtoysUpdater-osx-1.3.0.zip", "1", otherSha) + "," + fileJson("FlowtoysUpdater-osx-1.3.0.pkg")), "FlowtoysUpdater-osx-1.3.0.pkg");
	REQUIRE(e.found);
	CHECK(e.size == 5000000);
	CHECK(e.sha256 == sha);
}

TEST_CASE("a manifest without a files map, or without this file, has no entry")
{
	CHECK_FALSE(UpdateManifest::expectedFor(juce::JSON::parse("{\"version\": \"1.2.0\"}"), "FlowtoysUpdater-osx-1.2.0.pkg").found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson("FlowtoysUpdater-win-x64-1.3.0.exe")), "FlowtoysUpdater-osx-1.3.0.pkg").found);
	CHECK_FALSE(UpdateManifest::expectedFor(juce::var(), "a.pkg").found);
}

TEST_CASE("a malformed entry is treated as no entry, never as a match")
{
	const String name = "FlowtoysUpdater-osx-1.3.0.pkg";
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson(name, "0")), name).found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson(name, "-1")), name).found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson(name, "\"5000000\"")), name).found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson(name, "5000000", sha.toUpperCase())), name).found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(fileJson(name, "5000000", "abc")), name).found);
	CHECK_FALSE(UpdateManifest::expectedFor(manifest(juce::JSON::toString(name) + ": \"" + sha + "\""), name).found);
}

TEST_CASE("a download is installed only when its size and sha256 match the entry")
{
	UpdateManifest::Expected e{true, 5000000, sha};
	CHECK(UpdateManifest::shouldInstall(e, 5000000, sha));
	CHECK_FALSE(UpdateManifest::shouldInstall(e, 5000000, otherSha));
	CHECK_FALSE(UpdateManifest::shouldInstall(e, 4999999, sha));
}

TEST_CASE("a download with no entry in update.json is refused, whatever its size")
{
	UpdateManifest::Expected none;
	CHECK_FALSE(UpdateManifest::shouldInstall(none, 50000000, sha));
	CHECK_FALSE(UpdateManifest::shouldInstall(none, 0, ""));
}

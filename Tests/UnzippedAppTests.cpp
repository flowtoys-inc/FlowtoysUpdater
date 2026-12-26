#include <catch2/catch_test_macros.hpp>
#include "UnzippedApp.h"

#if !JUCE_WINDOWS
#include <unistd.h>

TEST_CASE("an app updated from a zip can be started")
{
	const juce::File root = juce::File::createTempFile("unzipped");
	const juce::File unzipped = root.getChildFile("update_temp");
	const juce::File appDir = root.getChildFile("app");
	appDir.createDirectory();

	juce::ZipFile::Builder builder;
	builder.addEntry(std::make_unique<juce::MemoryInputStream>("new", 3, true), 5, "FlowtoysUpdater", juce::Time());
	juce::MemoryOutputStream out;
	builder.writeToStream(out, nullptr);

	juce::MemoryInputStream in(out.getMemoryBlock(), true);
	juce::ZipFile zip(in);
	REQUIRE(zip.getNumEntries() == 1);
	REQUIRE(zip.uncompressTo(unzipped).wasOk());

	const juce::File app = appDir.getChildFile("FlowtoysUpdater");
	CHECK(UnzippedApp::copyInto(zip, unzipped, appDir, "FlowtoysUpdater"));
	CHECK(app.loadFileAsString() == "new");
	CHECK(access(app.getFullPathName().toRawUTF8(), X_OK) == 0);
	root.deleteRecursively();
}
#endif

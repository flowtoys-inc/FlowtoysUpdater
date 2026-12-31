#include <catch2/catch_test_macros.hpp>
#include "FirmwareDefault.h"

using FirmwareDefault::indexOf;
using Options = std::vector<FirmwareDefault::Option>;
using Idents = std::vector<juce::String>;

// As the chooser lists them: newest version first, then by file name.
static Options visionList()
{
	return {{"flowOS/clava"}, {"flowOS/club"}, {"flowOS/spin17"}, {"flowOS/club"}};
}

TEST_CASE("A Vision that names its type gets the latest of that type")
{
	CHECK(indexOf(visionList(), Idents{"flowOS/club"}, true) == 1);
	CHECK(indexOf(visionList(), Idents{"flowOS/spin17"}, true) == 2);
	CHECK(indexOf(visionList(), Idents{"flowOS/club", "flowOS/club"}, true) == 1);
}

TEST_CASE("A Vision that doesn't name its type gets no default")
{
	CHECK(indexOf(visionList(), Idents{"flowOS"}, true) == -1); // old firmware
	CHECK(indexOf(visionList(), Idents{""}, true) == -1);       // no firmware
	CHECK(indexOf(visionList(), Idents{"flowOS/club", "flowOS"}, true) == -1);
	CHECK(indexOf(visionList(), Idents{"", "flowOS/club"}, true) == -1);
}

TEST_CASE("A Vision type with no firmware in the list gets no default")
{
	CHECK(indexOf(visionList(), Idents{"flowOS/other"}, true) == -1);
}

TEST_CASE("Visions of different types get no default")
{
	CHECK(indexOf(visionList(), Idents{"flowOS/club", "flowOS/spin17"}, true) == -1);
}

TEST_CASE("A pick that counts is the default, whatever the prop says")
{
	auto options = visionList();
	options[3].wasPicked = true; // an older club build
	CHECK(indexOf(options, Idents{"flowOS/club"}, true) == 3);
	CHECK(indexOf(options, Idents{"flowOS/spin17"}, true) == 3); // changing its type on purpose
	CHECK(indexOf(options, Idents{"flowOS"}, true) == 3);
}

TEST_CASE("A pick counts only for the props it was made for")
{
	using FirmwareDefault::pickCounts;
	CHECK(pickCounts({"a"}, {"a"}, false));
	CHECK(pickCounts({"a", "b"}, {"b"}, false)); // one was unplugged
	CHECK_FALSE(pickCounts({"a"}, {"b"}, false));
	CHECK_FALSE(pickCounts({"a"}, {"a", "b"}, false));
	CHECK(pickCounts({"a"}, {"b"}, true)); // "Upload same firmware to more props"
}

TEST_CASE("Visions update together only if they are known to be one type")
{
	using FirmwareDefault::visionTypesIssue;
	CHECK(visionTypesIssue({}).isEmpty());
	CHECK(visionTypesIssue({"flowOS/club"}).isEmpty());
	CHECK(visionTypesIssue({"flowOS"}).isEmpty());
	CHECK(visionTypesIssue({""}).isEmpty());
	CHECK(visionTypesIssue({"flowOS/club", "flowOS/club"}).isEmpty());

	CHECK(visionTypesIssue({"flowOS/club", "flowOS/spin17"}).startsWith("different types of Vision"));
	CHECK(visionTypesIssue({"flowOS", "flowOS/club", "flowOS/spin17"}).startsWith("different types of Vision"));

	const juce::String unknown = "one of these props doesn't say which type it is";
	CHECK(visionTypesIssue({"flowOS", "flowOS"}).startsWith(unknown));
	CHECK(visionTypesIssue({"flowOS/club", "flowOS"}).startsWith(unknown));
	CHECK(visionTypesIssue({"", "flowOS/club"}).startsWith(unknown));
}

TEST_CASE("Capsules have one type: the latest, or the earlier pick")
{
	Options options{{"flowOS"}, {"flowOS"}};
	CHECK(indexOf(options, Idents{"flowOS"}, false) == 0);
	CHECK(indexOf(options, Idents{""}, false) == 0);
	options[1].wasPicked = true;
	CHECK(indexOf(options, Idents{"flowOS"}, false) == 1);
}

TEST_CASE("A file the user chose from disk is the default, unless they then picked another")
{
	auto options = visionList();
	options.push_back({"flowOS/spin17", true});
	CHECK(indexOf(options, Idents{"flowOS"}, true) == 4);
	CHECK(indexOf(options, Idents{"flowOS/club"}, true) == 4);
	options[1].wasPicked = true;
	CHECK(indexOf(options, Idents{"flowOS/club"}, true) == 1);
}

TEST_CASE("A type the prop reported unreadably is not a known type")
{
	// PropSession turns text it can't read into "unknown".
	CHECK(FirmwareDefault::visionTypesIssue({"unknown", "unknown"}).startsWith("one of these props"));
}

TEST_CASE("Nothing to choose from, or no prop, means no default")
{
	CHECK(indexOf({}, Idents{"flowOS"}, false) == -1);
	CHECK(indexOf(visionList(), {}, true) == -1);
}

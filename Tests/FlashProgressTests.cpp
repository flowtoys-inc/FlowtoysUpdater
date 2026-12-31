#include <catch2/catch_test_macros.hpp>
#include "FlashProgress.h"

using FlashProgress::summarize;

TEST_CASE("a flash ends only when no prop is still flashing")
{
	//All bytes acknowledged, but the outcome isn't known yet.
	CHECK_FALSE(summarize({{true, false, 1.f}}).finished);
	CHECK_FALSE(summarize({{false, true, 1.f}, {true, false, 1.f}}).finished);

	CHECK(summarize({{false, true, 1.f}}).finished);
	CHECK(summarize({{false, true, 1.f}, {false, false, 0.f}}).finished);
	CHECK_FALSE(summarize({}).finished);
}

TEST_CASE("props count as updated or failed only once they are done")
{
	auto s = summarize({{true, false, .5f}, {false, true, 1.f}, {false, false, 0.f}, {true, false, 1.f}});
	CHECK(s.numSuccess == 1);
	CHECK(s.numErrored == 1);
	CHECK(s.total == .875f);
}

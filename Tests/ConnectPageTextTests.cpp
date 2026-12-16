#include <catch2/catch_test_macros.hpp>
#include "ConnectPageText.h"

using namespace ConnectPageText;

namespace
{
//Every span that is a link, in order, as {text, url}.
std::vector<std::pair<String, String>> linksIn(const Spans &spans)
{
	std::vector<std::pair<String, String>> links;
	for (auto &s : spans)
		if (s.url.isNotEmpty()) links.push_back({s.text, s.url});
	return links;
}
} // namespace

TEST_CASE("capsule page uses Sean's wording, with Asher's two phrase fixes")
{
	CHECK(plainText(bodyFor(CAPSULE)) ==
		  "Connect your capsules now (do NOT turn them on first)\n"
		  "\n"
		  "- You can connect multiple lights of the same generation at once. Use a USB hub for large qtys.\n"
		  "\n"
		  "- Capsule should light up blue and show up here.\n"
		  "\n"
		  "- Capsules often fail to connect. Leave off for more than 1 minute for more likely connection.\n"
		  "There are two ways to force connection:\n"
		  "1. RECOMMENDED: \"save\" p5m10: This works as a group: \"5-click\" (press the button 5 times quickly. light should flash 5 times to indicate page 5), then \"press\" 9 times (normal button presses, not too fast) to navigate to p5m10 (bright red) and \"hold to save\" (don't let go) for about 8 seconds, until the light fades off a few times and back on, then let go. it should connect and turn blue.\n"
		  "2. Try a RESET while plugged in and turned on.\n"
		  "\n"
		  "NOTE: saved settings and favorites are retained after update, grouping might be lost depending on version, and favorites might look different due to any update to modes or adjusts (rare).");
}

TEST_CASE("vision page uses Sean's wording word for word")
{
	CHECK(plainText(bodyFor(CLUB)) ==
		  "Connect your vision props now\n"
		  "\n"
		  "- They should turn blue and show up here.\n"
		  "\n"
		  "- You can update multiple lights of the same generation and style at once. Use a USB hub for large qtys.");
}

TEST_CASE("RESET links to the reset article, only on the capsule page")
{
	auto capsuleLinks = linksIn(bodyFor(CAPSULE));
	REQUIRE(capsuleLinks.size() == 1);
	CHECK(capsuleLinks[0].first == "RESET");
	CHECK(capsuleLinks[0].second == "https://flowtoys2.freshdesk.com/support/solutions/articles/6000243506-how-to-reset-capsule-2-0-vision-light-or-vision-club-core");

	CHECK(linksIn(bodyFor(CLUB)).empty());
}

TEST_CASE("need help line links click here to the troubleshooting article")
{
	CHECK(plainText(helpLine()) == "need help? click here");

	auto links = linksIn(helpLine());
	REQUIRE(links.size() == 1);
	CHECK(links[0].first == "click here");
	CHECK(links[0].second == "https://flowtoys2.freshdesk.com/support/solutions/articles/6000216768-flowos-firmware-updater-troubleshooting");
}

TEST_CASE("the old reset option is gone from both pages")
{
	for (auto type : {CAPSULE, CLUB})
	{
		auto text = plainText(bodyFor(type)) + plainText(helpLine());
		CHECK_FALSE(text.containsIgnoreCase("reset instructions"));
		for (auto &s : bodyFor(type))
		{
			CHECK_FALSE(s.url.contains("6000232163")); //old Capsule reset article
			CHECK_FALSE(s.url.contains("6000202797")); //old Vision grouping article
		}
	}
}

TEST_CASE("urlAt maps a character index to its span's link")
{
	Spans spans{{"ab", {}}, {"cd", "u"}, {"e", {}}};
	CHECK(urlAt(spans, 0).isEmpty());
	CHECK(urlAt(spans, 1).isEmpty());
	CHECK(urlAt(spans, 2) == "u");
	CHECK(urlAt(spans, 3) == "u");
	CHECK(urlAt(spans, 4).isEmpty());
	CHECK(urlAt(spans, 5).isEmpty());
	CHECK(urlAt(spans, -1).isEmpty());

	auto capsule = bodyFor(CAPSULE);
	int resetAt = plainText(capsule).indexOf("RESET");
	CHECK(urlAt(capsule, resetAt) == resetArticleUrl);
	CHECK(urlAt(capsule, resetAt + 4) == resetArticleUrl);
	CHECK(urlAt(capsule, resetAt - 1).isEmpty());
	CHECK(urlAt(capsule, resetAt + 5).isEmpty());
}

/*
  ==============================================================================

    ConnectPageText.h
    The words on the Connect Props screen, one set per prop type, as spans of
    text where some spans are links. Pure data so it can be unit-tested; the
    screen draws it with LinkText. Depends on juce_core only.

    The wording is Sean's, word for word (Asana tasks 1219958430687534 for
    Capsule and 1219988530902590 for Vision, 2026-12-16), except two capsule
    phrases Asher changed so every updater matches: "press the button 5 times
    quickly" and "until the light fades off". Don't change it here without
    new text from them.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include "PropConstants.h"

using namespace juce;

namespace ConnectPageText
{
struct Span
{
	String text;
	String url; //empty for plain text
};

using Spans = std::vector<Span>;

//Freshdesk articles. Installed apps open these URLs, so edit the articles in place, never delete them.
inline const String resetArticleUrl = "https://flowtoys2.freshdesk.com/support/solutions/articles/6000243506-how-to-reset-capsule-2-0-vision-light-or-vision-club-core";
inline const String troubleshootingArticleUrl = "https://flowtoys2.freshdesk.com/support/solutions/articles/6000216768-flowos-firmware-updater-troubleshooting";

inline Spans bodyFor(PropType type)
{
	if (type == PropType::CLUB)
	{
		return {{"Connect your vision props now"
				 "\n\n- They should turn blue and show up here."
				 "\n\n- You can update multiple lights of the same generation and style at once. Use a USB hub for large qtys.",
				 {}}};
	}

	return {{"Connect your capsules now (do NOT turn them on first)"
			 "\n\n- You can connect multiple lights of the same generation at once. Use a USB hub for large qtys."
			 "\n\n- Capsule should light up blue and show up here."
			 "\n\n- Capsules often fail to connect. Leave off for more than 1 minute for more likely connection."
			 "\nThere are two ways to force connection:"
			 "\n1. RECOMMENDED: \"save\" p5m10: This works as a group: \"5-click\" (press the button 5 times quickly. light should flash 5 times to indicate page 5), then \"press\" 9 times (normal button presses, not too fast) to navigate to p5m10 (bright red) and \"hold to save\" (don't let go) for about 8 seconds, until the light fades off a few times and back on, then let go. it should connect and turn blue."
			 "\n2. Try a ",
			 {}},
			{"RESET", resetArticleUrl},
			{" while plugged in and turned on."
			 "\n\nNOTE: saved settings and favorites are retained after update, grouping might be lost depending on version, and favorites might look different due to any update to modes or adjusts (rare).",
			 {}}};
}

//The same on both pages.
inline Spans helpLine()
{
	return {{"need help? ", {}}, {"click here", troubleshootingArticleUrl}};
}

inline String plainText(const Spans &spans)
{
	String s;
	for (auto &span : spans)
		s += span.text;
	return s;
}

//The link under character index i of plainText(spans), or empty.
inline String urlAt(const Spans &spans, int i)
{
	int start = 0;
	for (auto &span : spans)
	{
		int end = start + span.text.length();
		if (i >= start && i < end) return span.url;
		start = end;
	}
	return {};
}
} // namespace ConnectPageText

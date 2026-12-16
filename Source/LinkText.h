/*
  ==============================================================================

    LinkText.h
    Centred, word-wrapped text where some words are links (ConnectPageText
    spans). Clicking a link opens it in the default browser.

  ==============================================================================
*/

#pragma once

#include "JuceHeader.h"
#include "ConnectPageText.h"

class LinkText : public Component
{
public:
	LinkText();

	void setSpans(const ConnectPageText::Spans &newSpans);

	//Height the text needs at the given width.
	int getTextHeight(int width) const;

	void paint(Graphics &g) override;
	void resized() override;
	void mouseMove(const MouseEvent &e) override;
	void mouseDown(const MouseEvent &e) override;

	String urlAt(Point<float> p) const;

	Colour textColour = Colours::lightgrey;
	Colour linkColour = Colours::lightblue;

private:
	ConnectPageText::Spans spans;
	TextLayout layout;

	AttributedString attributed() const;
	void updateLayout();

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LinkText)
};

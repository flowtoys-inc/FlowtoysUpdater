/*
  ==============================================================================

    LinkText.cpp

  ==============================================================================
*/

#include "LinkText.h"

LinkText::LinkText()
{
	setInterceptsMouseClicks(true, false);
}

void LinkText::setSpans(const ConnectPageText::Spans &newSpans)
{
	spans = newSpans;
	updateLayout();
	repaint();
}

AttributedString LinkText::attributed() const
{
	AttributedString as;
	as.setJustification(Justification::centredTop);
	as.setWordWrap(AttributedString::WordWrap::byWord);

	const Font font(FontOptions(15.0f));
	const Font linkFont = font.withStyle(Font::underlined);
	for (auto &span : spans)
		as.append(span.text, span.url.isEmpty() ? font : linkFont, span.url.isEmpty() ? textColour : linkColour);

	return as;
}

int LinkText::getTextHeight(int width) const
{
	TextLayout l;
	l.createLayout(attributed(), (float)width);
	return (int)std::ceil(l.getHeight());
}

void LinkText::updateLayout()
{
	layout.createLayout(attributed(), (float)getWidth());
}

void LinkText::resized()
{
	updateLayout();
}

void LinkText::paint(Graphics &g)
{
	layout.draw(g, getLocalBounds().toFloat());
}

String LinkText::urlAt(Point<float> p) const
{
	//draw() offsets the whole layout by its justification; undo that first.
	p -= Justification(Justification::centredTop).appliedToRectangle(Rectangle<float>(layout.getWidth(), layout.getHeight()), getLocalBounds().toFloat()).getPosition();

	for (auto &line : layout)
	{
		if (!line.getLineBoundsY().contains(p.y)) continue;

		for (auto *run : line.runs)
		{
			if (run->glyphs.isEmpty()) continue;
			if (run->getRunBoundsX().contains(p.x - line.lineOrigin.x))
				return ConnectPageText::urlAt(spans, run->stringRange.getStart());
		}
	}
	return {};
}

void LinkText::mouseMove(const MouseEvent &e)
{
	setMouseCursor(urlAt(e.position).isNotEmpty() ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void LinkText::mouseDown(const MouseEvent &e)
{
	String url = urlAt(e.position);
	if (url.isNotEmpty()) URL(url).launchInDefaultBrowser();
}

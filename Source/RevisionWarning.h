/*
  ==============================================================================

    RevisionWarning.h
    How the Connect Props screen draws its "different hardware revisions"
    warning: red text in a red-bordered box, so it isn't missed (Asana
    1160610533207497). The red and the box match the web updater's
    (flowtoys-web-updater#41: --alert #ff5c5c on --danger-soft #2c1417).
    Only the look lives here; when the warning shows is
    PropConnectScreen::checkProps. Depends on juce_graphics only, so it can be
    unit-tested by drawing into an Image.

  ==============================================================================
*/

#pragma once

#include <juce_graphics/juce_graphics.h>

using namespace juce;

namespace RevisionWarning
{
inline const String text = "different hardware revisions have been detected in the connected props.\n"
						   "please only connect props of the same revision.";

inline const Colour textColour{0xffff5c5c}; //web --alert
inline const Colour fillColour{0xff2c1417}; //web --danger-soft
inline constexpr int maxWidth = 560;
inline constexpr int height = 56; //two lines plus padding
inline constexpr float cornerSize = 8.0f;
inline constexpr float borderThickness = 1.0f;

//The box for the warning: centred at the top of area, at most maxWidth wide.
inline Rectangle<int> boxIn(Rectangle<int> area)
{
	return area.removeFromTop(height).withSizeKeepingCentre(jmin(maxWidth, area.getWidth()), height);
}

inline void draw(Graphics &g, Rectangle<int> box)
{
	Graphics::ScopedSaveState state(g); //the colour and bold font stay in here
	auto b = box.toFloat().reduced(borderThickness / 2);
	g.setColour(fillColour);
	g.fillRoundedRectangle(b, cornerSize);
	g.setColour(textColour);
	g.drawRoundedRectangle(b, cornerSize, borderThickness);
	g.setFont(g.getCurrentFont().boldened());
	g.drawFittedText(text, box.reduced(12, 8), Justification::centred, 2);
}
} // namespace RevisionWarning

#include <catch2/catch_test_macros.hpp>
#include "RevisionWarning.h"

namespace
{
//WCAG relative luminance and contrast.
double luminance(Colour c)
{
	auto channel = [](uint8 v)
	{
		double s = v / 255.0;
		return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
	};
	return 0.2126 * channel(c.getRed()) + 0.7152 * channel(c.getGreen()) + 0.0722 * channel(c.getBlue());
}

double contrast(Colour a, Colour b)
{
	double la = luminance(a), lb = luminance(b);
	return (jmax(la, lb) + 0.05) / (jmin(la, lb) + 0.05);
}

bool near(Colour a, Colour b, int tolerance = 2)
{
	return std::abs(a.getRed() - b.getRed()) <= tolerance && std::abs(a.getGreen() - b.getGreen()) <= tolerance && std::abs(a.getBlue() - b.getBlue()) <= tolerance;
}

const Colour appBackground{0xff222222}; //MainComponent::paint
} // namespace

TEST_CASE("revision warning uses the web updater's red", "[revisionwarning]")
{
	CHECK(RevisionWarning::textColour == Colour(0xffff5c5c));
	CHECK(RevisionWarning::fillColour == Colour(0xff2c1417));
}

TEST_CASE("revision warning red reads on the app and in its box", "[revisionwarning]")
{
	CHECK(contrast(RevisionWarning::textColour, appBackground) >= 4.5);
	CHECK(contrast(RevisionWarning::textColour, RevisionWarning::fillColour) >= 4.5);
}

TEST_CASE("revision warning keeps its wording", "[revisionwarning]")
{
	CHECK(RevisionWarning::text == "different hardware revisions have been detected in the connected props.\n"
								   "please only connect props of the same revision.");
}

TEST_CASE("warning box draws the message it is given", "[revisionwarning]")
{
	auto drawn = [](const String& message)
	{
		Image img(Image::ARGB, RevisionWarning::maxWidth, RevisionWarning::height, true, SoftwareImageType());
		{
			Graphics g(img);
			RevisionWarning::draw(g, img.getBounds(), message);
		}
		int textPixels = 0;
		for (int y = 2; y < img.getHeight() - 2; ++y)
			for (int x = 2; x < img.getWidth() - 2; ++x)
				if (!near(img.getPixelAt(x, y), RevisionWarning::fillColour)) ++textPixels;
		return textPixels;
	};
#if !JUCE_LINUX
	//No fonts in the Linux CI container. The corners outside the box count too, hence the comparison.
	CHECK(drawn("different types") > drawn(""));
	CHECK(drawn("different types of Vision are connected") > drawn("different types"));
#else
	CHECK(drawn("different types") >= drawn(""));
#endif
	DeletedAtShutdown::deleteAll();
}

TEST_CASE("revision warning box is centred and capped in width", "[revisionwarning]")
{
	auto box = RevisionWarning::boxIn({0, 100, 800, 300});
	CHECK(box == Rectangle<int>(120, 100, RevisionWarning::maxWidth, RevisionWarning::height));

	CHECK(RevisionWarning::boxIn({0, 0, 300, 300}).getWidth() == 300);
}

TEST_CASE("revision warning draws red text in a red-bordered box", "[revisionwarning]")
{
	const int w = RevisionWarning::maxWidth, h = RevisionWarning::height;
	Image img(Image::ARGB, w, h, true, SoftwareImageType());
	{
		Graphics g(img);
		g.setColour(Colours::lightgrey);
		RevisionWarning::draw(g, {0, 0, w, h});

		//The bold font and red stay inside draw(); the props list after it is plain.
		CHECK_FALSE(g.getCurrentFont().isBold());
	}

	//Border on the straight left and top edges, fill just inside.
	CHECK(near(img.getPixelAt(0, h / 2), RevisionWarning::textColour));
	CHECK(near(img.getPixelAt(w / 2, 0), RevisionWarning::textColour));
	CHECK(near(img.getPixelAt(4, h / 2), RevisionWarning::fillColour));

	//Every text pixel is red over the fill: none is grey. Red text blended on
	//the fill keeps red well above green; grey text would bring them together.
	int textPixels = 0;
	for (int y = 2; y < h - 2; ++y)
		for (int x = 2; x < w - 2; ++x)
		{
			auto p = img.getPixelAt(x, y);
			if (near(p, RevisionWarning::fillColour)) continue;
			++textPixels;
			INFO("pixel " << x << "," << y << " = " << p.toDisplayString(false));
			CHECK(p.getRed() - p.getGreen() >= RevisionWarning::fillColour.getRed() - RevisionWarning::fillColour.getGreen());
		}

#if !JUCE_LINUX
	//The Linux CI container has no fonts installed, so no glyphs get drawn there.
	CHECK(textPixels > 0);
#endif

	//No app here to free the font caches at shutdown; without this JUCE's
	//leak detector reports them when the test binary exits.
	DeletedAtShutdown::deleteAll();
}

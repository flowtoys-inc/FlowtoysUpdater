/*
  ==============================================================================

    PropConnectScreen.cpp
    Created: 4 Sep 2018 12:44:25pm
    Author:  Ben

  ==============================================================================
*/

#include "PropConnectScreen.h"
#include "FirmwareManager.h"

PropConnectScreen::PropConnectScreen() :
	AppScreen("Connect Props", CONNECT),
	flashBT("next step"),
	multipleRevisionsDetected(false)
{
	PropManager::getInstance()->addAsyncManagerListener(this);
	addAndMakeVisible(&flashBT);
	flashBT.addListener(this);
	flashBT.setEnabled(false);

	addAndMakeVisible(&bodyText);

	helpText.setSpans(ConnectPageText::helpLine());
	addAndMakeVisible(&helpText);
}

PropConnectScreen::~PropConnectScreen()
{
	if (PropManager::getInstanceWithoutCreating() != nullptr) PropManager::getInstance()->removeAsyncManagerListener(this);
}

void PropConnectScreen::paint(Graphics &g)
{
	Rectangle<int> r = getLocalBounds();
	r.removeFromBottom(100);
	r.setTop(bodyText.getBottom() + 10);

	int numProps = PropManager::getInstance()->props.size();
	String s = "";

	if (numProps > 0)
	{
		s += "-------   CONNECTED PROPS   ----------\n\n";
		if (multipleRevisionsDetected)
		{
			s += "different hardware revisions have been detected in the connected props.\nplease only connect props of the same revision.\n\n";
		}
		else
		{
			s += String(numProps) + " " + displayNames[(int)(PropManager::getInstance()->selectedType)].toLowerCase() + " connected:\n";
		}
	}


	int index = 0;
	for (auto &p : PropManager::getInstance()->props)
	{
		if (index > 0) s += "\n";
		s += "[" + String(index) + "] " + p->infos;
		index++;
	}


	g.setColour(Colours::lightgrey);

	/*
	g.drawFittedText("firmware to be uploaded:\n" + FirmwareManager::getInstance()->selectedFirmware->infos, tr, Justification::centred, 2);
	*/

	g.drawFittedText(s, r, Justification::centredTop, numProps + 1);
}

void PropConnectScreen::resized()
{
	Rectangle<int> r = getLocalBounds();
	Rectangle<int> fr = r.removeFromBottom(100);

	helpText.setBounds(fr.removeFromTop(20));
	flashBT.setBounds(fr.withSizeKeepingCentre(100, 40));

	r.removeFromTop(10);
	r.reduce(70, 0); //clear of the previous-screen arrow
	bodyText.setBounds(r.withHeight(bodyText.getTextHeight(r.getWidth())));
}

void PropConnectScreen::reset()
{
	bodyText.setSpans(ConnectPageText::bodyFor(PropManager::getInstance()->selectedType));
	resized();

	PropManager::getInstance()->clear();


	PropManager::getInstance()->checkProps();
}

void PropConnectScreen::checkProps()
{
	//Props flashed together get one firmware, so they must all take it:
	//Capsule C and D mix, any other difference is refused (FirmwareImage.h).
	PropManager *pm = PropManager::getInstance();
	multipleRevisionsDetected = !FirmwareImage::sameFirmwareFamily(pm->hwRevs(), pm->selectedType == PropType::CAPSULE);
	if (multipleRevisionsDetected) DBG("Props need different firmware, not flashing them together");

	flashBT.setEnabled(PropManager::getInstance()->props.size() > 0 && !multipleRevisionsDetected);

	resized();
}

void PropConnectScreen::newMessage(const PropManager::PropManagerEvent &e)
{
	switch (e.type)
	{
		case PropManager::PropManagerEvent::PROPS_CHANGED:
			checkProps();
			repaint();
			break;

		default:
			break;
	}
}

void PropConnectScreen::buttonClicked(Button *b)
{
	if (b == &flashBT)
	{
		screenListeners.call(&ScreenListener::screenFinish, this);
	}
}

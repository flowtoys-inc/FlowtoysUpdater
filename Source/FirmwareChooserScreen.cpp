/*
  ==============================================================================

	FirmwareChooserScreen.cpp
	Created: 4 Sep 2018 12:39:25pm
	Author:  Ben

  ==============================================================================
*/

#include "FirmwareChooserScreen.h"
#include "FirmwareDefault.h"
#include "RevisionWarning.h"

FirmwareChooserScreen::FirmwareChooserScreen() :
	AppScreen("Firmware", FW_CHOOSE),
	selectBT("upload"),
	chooseFileBT("Choose local file")
{
	addChildComponent(selectBT);
	addChildComponent(fwChooser);
	addAndMakeVisible(chooseFileBT);

	selectBT.addListener(this);
	chooseFileBT.addListener(this);
	fwChooser.addListener(this);

	helpBT.setColour(helpBT.textColourId, Colours::lightblue);
	helpBT.setText("need help? click here.", dontSendNotification);
	helpBT.setJustificationType(Justification::centred);
	addAndMakeVisible(&helpBT);
	helpBT.setMouseCursor(MouseCursor::PointingHandCursor);
	helpBT.addMouseListener(this, false);

	FirmwareManager::getInstance()->addAsyncManagerListener(this);
	PropManager::getInstance()->addAsyncManagerListener(this);
}

FirmwareChooserScreen::~FirmwareChooserScreen()
{
	if (PropManager::getInstanceWithoutCreating() != nullptr) PropManager::getInstance()->removeAsyncManagerListener(this);
}

void FirmwareChooserScreen::updateVisibility()
{
	bool v = FirmwareManager::getInstance()->firmwaresAreLoaded();

	String noFWText = "No firmware available, are you connected to internet?";
	//A menu left open would offer the old list, perhaps for props that are gone.
	//Its click can also arrive after this, so item ids are never used twice.
	fwChooser.hidePopup();
	firstItemId += fwList.size();
	fwChooser.clear(dontSendNotification);
	fwChooser.setTextWhenNoChoicesAvailable(noFWText);

	PropManager* pm = PropManager::getInstance();
	FirmwareManager* fm = FirmwareManager::getInstance();
	listedFor = pm->serials();
	propsIssue = pm->propsIssue();

	fwList = fm->getFirmwaresForType(pm->selectedType, -1);

	//Offer only firmware that every connected prop takes, not just the first.
	std::vector<int> targetHWs = pm->hwRevs();

	const bool pickCounts = FirmwareDefault::pickCounts(fm->selectedFor, listedFor, fm->selectedForAnyProp);
	std::vector<FirmwareDefault::Option> options; //parallel to the chooser's items
	for (int i = 0; i < fwList.size(); i++)
	{
		bool isLocal = fm->localFirmware == fwList[i];
		String label = fwList[i]->infos;
		if (isLocal) label += " (local)";
#if JUCE_DEBUG && JUCE_WINDOWS
		else if (targetHWs.empty()) {} //keep for testing
#endif
		else if (targetHWs.empty() || !fwList[i]->isHardwareCompatibleWithAll(targetHWs))
		{
			DBG("Not compatible hardware !");
			continue;
		}

		fwChooser.addItem(label, firstItemId + i);
		options.push_back({fwList[i]->meta.getProperty("fw_ident", "").toString(), isLocal && fm->localIsDefault, pickCounts && isSelected(fwList[i])});
	}

	fwChooser.setTextWhenNothingSelected(fwChooser.getNumItems() > 0 ? "select a firmware" : noFWText);


	selectBT.setVisible(v);
	fwChooser.setVisible(v);
	//-1 selects nothing: the user has to say what the prop is. Without a
	//notification, so comboBoxChanged only hears the user's picks.
	fwChooser.setSelectedItemIndex(FirmwareDefault::indexOf(options, pm->fwIdents(), pm->selectedType == CLUB), dontSendNotification);
	fwChooser.setEnabled(propsIssue.isEmpty());
	selectBT.setEnabled(propsIssue.isEmpty() && chosenFirmware() != nullptr);

	repaint();
}

std::shared_ptr<Firmware> FirmwareChooserScreen::chosenFirmware() const
{
	int itemId = fwChooser.getSelectedId(); //0 if nothing is selected
	return itemId == 0 ? nullptr : fwList[itemId - firstItemId];
}

bool FirmwareChooserScreen::isCurrentScreen() const
{
	//Not isShowing(), which is false while the window is minimised.
	return getParentComponent() != nullptr;
}

bool FirmwareChooserScreen::listIsCurrent() const
{
	if (!fwChooser.isVisible()) return false; //made before any firmware was loaded

	//The hourly check loads every file again, mostly the same ones.
	auto loaded = FirmwareManager::getInstance()->getFirmwaresForType(PropManager::getInstance()->selectedType, -1);
	if (loaded.size() != fwList.size()) return false;
	for (int i = 0; i < loaded.size(); i++)
		if (loaded[i]->infos != fwList[i]->infos || loaded[i]->data != fwList[i]->data || JSON::toString(loaded[i]->meta) != JSON::toString(fwList[i]->meta)) return false;
	return true;
}

bool FirmwareChooserScreen::isSelected(const std::shared_ptr<Firmware>& fw) const
{
	FirmwareManager* fm = FirmwareManager::getInstance();
	const std::shared_ptr<Firmware>& selected = fm->selectedFirmware;
	if (selected == nullptr) return false;
	if (fw == selected) return true;
	//The hourly refresh loads every file again: same name, new object.
	return fw != fm->localFirmware && selected != fm->localFirmware && fw->infos == selected->infos;
}

void FirmwareChooserScreen::paint(Graphics& g)
{
	if (propsIssue.isNotEmpty())
	{
		RevisionWarning::draw(g, RevisionWarning::boxIn(getLocalBounds().reduced(40, 50)), propsIssue);
		return;
	}

	bool loaded = FirmwareManager::getInstance()->firmwaresAreLoaded();
	float progress = FirmwareManager::getInstance()->getFirmwaresProgress();
	bool errored = FirmwareManager::getInstance()->errored;
	bool noOnlineFW = FirmwareManager::getInstance()->onlineFirmwares == 0;
	String s = "";
	if (!loaded && !errored)
	{
		if (noOnlineFW)
			s = "No firmwares available online or locally right now.";
		else
			s = "Loading firmwares, please wait.... " + String((int)(progress * 100)) + "%";
	}

	else if (!loaded && errored)
		s = "There were errors while downloading online firmwares and no local firmwares availables.";
	else if (loaded && errored)
		s = "There were errors while downloading oneline firmwares, showing only local firmwares.";

	if (s.isNotEmpty())
		g.setColour(Colours::orange);
	else
	{
		g.setColour(Colours::lightgrey);
		//s = "leave as \"auto update\" for the latest version\nor select your preferred firmware.";

		s += "SELECT YOUR FIRMWARE \
\n\nIf your updater has been open for awhile, restart to ensure the latest firmware versions have loaded";

		if (PropManager::getInstance()->selectedType == PropType::CLUB)
		{
			s += "\nselect your club type, or for all other props select \"spin(pixel count)\" or next higher pixel count available \
\n\n\nTO FIND THE CORRECT PIXEL COUNT FOR YOUR PROP \
\nturn on your prop + count the number of pixels down the length \
\nfor staves it is 1/2 the total pixels \
\nonly count 1 column of leds down the length \
\ndon't count every LED around the prop - there are 2-4 LEDs per pixel";
		}
	}

	g.drawFittedText(s, getLocalBounds().removeFromTop(150).reduced(40, 10), Justification::centred, 20, false);
}

void FirmwareChooserScreen::reset()
{
	if (!FirmwareManager::getInstance()->firmwaresAreLoaded() || FirmwareManager::getInstance()->errored) FirmwareManager::getInstance()->initLoad();

	updateVisibility();
}

void FirmwareChooserScreen::mouseDown(const MouseEvent& e)
{
	AppScreen::mouseDown(e);

	if (e.eventComponent == &helpBT)
	{
		String link = "https://flowtoys2.freshdesk.com/support/solutions/articles/6000216768-flowos-firmware-updater-troubleshooting";
		if (PropManager::getInstance()->selectedType == PropType::CLUB)
			link = "https://flowtoys2.freshdesk.com/support/solutions/articles/6000213554-how-to-update-your-vision-prop-firmware";
		else
			link = "https://flowtoys2.freshdesk.com/support/solutions/articles/6000213534-how-to-update-your-capsule-2-0-firmware";
		URL(link).launchInDefaultBrowser();
	}
}

void FirmwareChooserScreen::resized()
{
	Rectangle<int> r = getLocalBounds();
	Rectangle<int> br = r.removeFromBottom(200);
	selectBT.setBounds(br.withSizeKeepingCentre(100, 40).translated(0, -50));
	chooseFileBT.setBounds(br.withSizeKeepingCentre(120, 40));
	helpBT.setBounds(r.withSizeKeepingCentre(450, 30).translated(0, 40));
	fwChooser.setBounds(r.withSizeKeepingCentre(450, 30).translated(0, 80));
}

void FirmwareChooserScreen::newMessage(const FirmwareManager::FirmwareManagerEvent& e)
{
	//reset() makes the list on entry, and the end of a flash makes it again.
	if (!isCurrentScreen() || PropManager::getInstance()->isFlashing) return;
	//Making the list closes an open menu, so only when there is a new one.
	if (e.type == FirmwareManager::FirmwareManagerEvent::FIRMWARE_LOADED && !listIsCurrent())
		updateVisibility();
	else
		repaint(); //the progress or error text
}

void FirmwareChooserScreen::newMessage(const PropManager::PropManagerEvent& e)
{
	//Plugged in or out after the connect screen let them through. With none
	//left (a Capsule leaves its bootloader by itself) the list stays as it is.
	bool changed = e.type == PropManager::PropManagerEvent::PROPS_CHANGED || e.type == PropManager::PropManagerEvent::FLASHING_FINISHED;
	if (changed && isCurrentScreen() && !PropManager::getInstance()->props.isEmpty()) updateVisibility();
}

void FirmwareChooserScreen::comboBoxChanged(ComboBox*)
{
	if (auto fw = chosenFirmware())
	{
		selectBT.setEnabled(propsIssue.isEmpty());
		FirmwareManager::getInstance()->select(fw, listedFor);
	}
	else
		updateVisibility(); //a click from an old menu: back to the default
}

void FirmwareChooserScreen::buttonClicked(Button* b)
{
	if (b == &selectBT)
	{
		std::shared_ptr<Firmware> fw = chosenFirmware();
		PropManager* pm = PropManager::getInstance();
		if (fw == nullptr || pm->props.isEmpty()) return;
		//The change notification is async: never upload a choice made for other props.
		if (pm->serials() != listedFor)
		{
			updateVisibility();
			return;
		}
		if (pm->propsIssue().isNotEmpty()) return;
		FirmwareManager::getInstance()->select(fw, listedFor);
		screenListeners.call(&ScreenListener::screenFinish, this);
	}
	else if (b == &chooseFileBT)
	{
		FileChooser fc("Choose a firmware file", File(), "*.fwimg");
		bool result = fc.browseForFileToOpen();
		if (result)
		{
			File f = fc.getResult();
			bool fResult = FirmwareManager::getInstance()->setLocalFirmware(f, PropManager::getInstance()->selectedType);
			if (!fResult)
			{
				AlertWindow::showMessageBox(AlertWindow::WarningIcon, "Bad file", "The file you chose is either corrupted or not a firmware for " + displayNames[PropManager::getInstance()->selectedType] + ".", "OK");
			}
			else
			{
				if (FirmwareManager::getInstance()->localFirmware != nullptr)
				{
					std::shared_ptr<Firmware> fw = FirmwareManager::getInstance()->localFirmware;

					//Warn if any connected prop doesn't take it, naming the first that doesn't.
					int targetHW = -1;
					for (int rev : PropManager::getInstance()->hwRevs())
						if (!fw->isHardwareCompatible(rev))
						{
							targetHW = rev;
							break;
						}
					bool compatibleHW = targetHW == -1 && PropManager::getInstance()->props.size() > 0;

					if (!compatibleHW)
					{
						String message = "The selected firmware is made for a different revision that the connected props "
										 "(props are rev " +
										 Firmware::getHwRevNameforHwRev(targetHW) + ", firmware is rev " + Firmware::getHwRevNameforHwRev(fw->hwRev) +
										 "\nAre you SURE you want to use this firmware ?";

						auto options = MessageBoxOptions()
										   .withIconType(MessageBoxIconType::WarningIcon)
										   .withTitle("Incompatible Hardware revision")
										   .withMessage(message)
										   .withButton("Yes", 1)
										   .withButton(MessageBoxButtonOptions("No", 0).withRole(MessageBoxButtonRole::cancel))
										   .withAssociatedComponent(this);

						// The box is async: the "No" path finishes in the callback.
						hwWarningBox = AlertWindow::showScopedAsync(options, [this](int result)
																	{
							if (result == 0)
							{
								FirmwareManager::getInstance()->localFirmware.reset();
								updateVisibility();
							} });
					}
				}
			}



			updateVisibility();
		}
	}
}

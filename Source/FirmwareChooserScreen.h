/*
  ==============================================================================

    FirmwareChooserScreen.h
    Created: 4 Sep 2018 12:39:25pm
    Author:  Ben

  ==============================================================================
*/

#pragma once

#include "Screen.h"
#include "FirmwareManager.h"
#include "PropManager.h"

class FirmwareChooserScreen : public AppScreen,
							  public Button::Listener,
							  public ComboBox::Listener,
							  public FirmwareManager::AsyncListener,
							  public PropManager::AsyncListener
{
public:
	FirmwareChooserScreen();
	~FirmwareChooserScreen();

	Array<std::shared_ptr<Firmware>> fwList; //shared: keeps entries alive across list refreshes (#9)
	ComboBox fwChooser;
	int firstItemId = 1; //fwList[i] is item firstItemId + i, see updateVisibility

	TextButton selectBT;
	TextButton chooseFileBT;
	Label helpBT;

	// Holds the open hardware-mismatch prompt; destroying it dismisses the box
	// without running its callback, so the callback never outlives this screen.
	ScopedMessageBox hwWarningBox;

	StringArray listedFor; //serials of the props the list was made for
	String propsIssue;     //why the connected props can't be updated together

	void updateVisibility();
	std::shared_ptr<Firmware> chosenFirmware() const; //or nullptr
	bool isCurrentScreen() const;
	bool listIsCurrent() const;
	bool isSelected(const std::shared_ptr<Firmware> &fw) const;

	void paint(Graphics &g) override;
	void reset() override;
	void mouseDown(const MouseEvent &e) override;

	void resized() override;

	void newMessage(const FirmwareManager::FirmwareManagerEvent &e) override;
	void newMessage(const PropManager::PropManagerEvent &e) override;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FirmwareChooserScreen)

	// Inherited via Listener
	virtual void comboBoxChanged(ComboBox *comboBoxThatHasChanged) override;

	// Inherited via Listener
	virtual void buttonClicked(Button *) override;
};
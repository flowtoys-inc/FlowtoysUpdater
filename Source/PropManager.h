/*
  ==============================================================================

    PropManager.h
    Created: 4 Sep 2018 1:36:56pm
    Author:  Ben

  ==============================================================================
*/

#pragma once

#include "Prop.h"

class Firmware;

class PropManager : public Timer,
					public Prop::AsyncListener
{
public:
	juce_DeclareSingleton(PropManager, true)

		PropManager();
	~PropManager();

	void checkProps();

	OwnedArray<Prop> props;

	//Each connected prop's hardware revision, for the FirmwareImage rules
	std::vector<int> hwRevs() const
	{
		std::vector<int> revs;
		for (auto* p : props)
			revs.push_back(p->hw_rev);
		return revs;
	}

	std::vector<String> fwIdents() const
	{
		if (isFlashing) return identsBeforeFlash;
		std::vector<String> idents;
		for (auto* p : props)
			idents.push_back(p->fwIdentString);
		return idents;
	}

	StringArray serials() const
	{
		StringArray s;
		for (auto* p : props)
			s.add(p->serial);
		return s;
	}

	//Why the connected props can't be updated together, or empty
	String propsIssue() const;

	Array<float> flashProgresses;
	Array<bool> flashSuccess;
	Array<bool> processedFlashes;

	//Outcome counts of the last finished flash, for the end screen
	int lastNumVerified = 0;
	int lastNumUnverified = 0;
	bool lastFlashedCapsule = false;

	//Settings from user choices
	//bool shouldCheck;
	PropType selectedType;
	int selectedRevision;

	bool isFlashing;

	//Holds the firmware being flashed for the whole flash duration, so a
	//background firmware-list refresh can never free it under the flash
	//threads (#9).
	std::shared_ptr<Firmware> flashingFirmware;

	//The flash threads read the props' fw_idents back while the UI may ask.
	std::vector<String> identsBeforeFlash;

	void setSelectedType(PropType t);

	void clear();
	void reset();

	Prop* getItemWithSerial(StringRef serial);

	Prop* openDevice(hid_device_info* deviceInfo);

	PropType getTypeForProductID(int productID);

	void newMessage(const Prop::PropEvent& e) override;

	void computeProgression();

	void resetPropToBootloader(hid_device_info* deviceInfo);

	void flash();


	// Inherited via Timer
	virtual void timerCallback() override;

	class PropManagerEvent
	{
	public:
		enum Type
		{
			PROPS_CHANGED,
			FLASHING_PROGRESS,
			FLASHING_FINISHED
		};
		PropManagerEvent(Type type) :
			type(type)
		{
		}
		PropManagerEvent(Type type, float progress, int numFlashed = 0, int numErrored = 0) :
			type(type),
			progress(progress),
			numFlashed(numFlashed),
			numErrored(numErrored)
		{
		}

		Type type;
		float progress;
		int numFlashed;
		int numErrored;
	};

	QueuedNotifier<PropManagerEvent> queuedNotifier;
	typedef QueuedNotifier<PropManagerEvent>::Listener AsyncListener;
	void addAsyncManagerListener(AsyncListener* newListener) { queuedNotifier.addListener(newListener); }
	void addAsyncCoalescedManagerListener(AsyncListener* newListener) { queuedNotifier.addAsyncCoalescedListener(newListener); }
	void removeAsyncManagerListener(AsyncListener* listener) { queuedNotifier.removeListener(listener); }
};

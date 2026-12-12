/*
  ==============================================================================

    Prop.h
    Created: 4 Sep 2018 12:45:57pm
    Author:  Ben

    One connected prop: a PropSession over the prop's hidapi handle, flashed
    on its own thread so a hub of props flashes in parallel. The protocol and
    the flash state machine live in PropSession.

  ==============================================================================
*/

#pragma once

#include "JuceHeader.h"
#include "hidapi.h"
#include "PropSession.h"
#include "QueuedNotifier.h"

class Prop : public Thread,
			 public PropSession,
			 private PropSession::Hooks
{
public:
	Prop(StringRef productString, StringRef serial = "", hid_device* device = nullptr, PropType type = PropType::CAPSULE, int vid = 0, int pid = 0, const wchar_t* serialNumber = 0);
	~Prop() override;

	String productString;

	//DeviceInfo from hidapi
	int dVid;
	int dPid;
	const wchar_t* dSN;

	String serial;

	//Parameters
	String infos;

	// Threaded call from CapsuleEngine
	void flash(MemoryBlock* b, int totalBytesToSend, int expectedFwRev);

	void run() override;

	class PropEvent
	{
	public:
		enum Type
		{
			FLASHING_PROGRESS,
			FLASH_ERROR,
			FLASH_SUCCESS
		};
		PropEvent(Prop* prop, Type type) :
			prop(prop),
			type(type)
		{
		}
		PropEvent(Prop* prop, Type type, float progress) :
			prop(prop),
			type(type),
			progress(progress)
		{
		}

		Prop* prop;
		Type type;
		float progress;
	};

	QueuedNotifier<PropEvent> queuedNotifier;
	typedef QueuedNotifier<PropEvent>::Listener AsyncListener;
	void addAsyncCapsuleListener(AsyncListener* newListener) { queuedNotifier.addListener(newListener); }
	void addAsyncCoalescedCapsuleListener(AsyncListener* newListener) { queuedNotifier.addAsyncCoalescedListener(newListener); }
	void removeAsyncCapsuleListener(AsyncListener* listener) { queuedNotifier.removeListener(listener); }

private:
	// PropSession::Hooks, called on the flash thread
	bool shouldExit() override { return threadShouldExit(); }
	void sleepMs(int ms) override { sleep(ms); }
	void progressChanged(float value) override;
	void flashFinished(bool success) override;
};

/*
  ==============================================================================

    Prop.cpp
    Created: 4 Sep 2018 12:45:57pm
    Author:  Ben

  ==============================================================================
*/

#include "Prop.h"
#include "HidTransport.h"

static std::unique_ptr<PropTransport> transportFor(hid_device* device)
{
	if (device == nullptr) return nullptr;
	return std::make_unique<HidTransport>(device);
}

Prop::Prop(StringRef productString, StringRef serial, hid_device* device, PropType type, int vid, int pid, const wchar_t* serialNumber) :
	Thread("Prop"),
	PropSession(transportFor(device), type),
	productString(productString),
	dVid(vid),
	dPid(pid),
	dSN(serialNumber),
	serial(serial),
	infos("[Not set]"),
	queuedNotifier(50)
{
	bool bootloaderMode = this->productString.toLowerCase().contains("bootloader");
	identify(bootloaderMode);
	if (!bootloaderMode) return;

	infos = "firmware: " + fwVersion + ", created: " + fw_date + ", hardware ID: " + String(serialNumber);
}

Prop::~Prop()
{
	//Reads time out (PropSession::readTimeoutMs), so the thread exits
	//promptly on the signal; the transport closes the handle only after
	//this, once the thread is really gone (#10).
	stopThread(3000);
}

void Prop::flash(MemoryBlock* _dataBlock, int _totalBytesToSend, int _expectedFwRev)
{
	stopThread(3000);

	this->dataBlock = _dataBlock;
	this->totalBytesToSend = _totalBytesToSend;
	this->expectedFwRev = _expectedFwRev;
	this->flashOutcome = FlashOutcome::Outcome::WrittenUnverified;

	isFlashing = true; //already now, so it can't look done before the thread runs
	startThread();
}

void Prop::run()
{
	runFlash(*this);
}

void Prop::progressChanged(float value)
{
	queuedNotifier.addMessage(new PropEvent(this, PropEvent::FLASHING_PROGRESS, value));
}

void Prop::flashFinished(bool success)
{
	//No MessageManagerLock here: the notifier already delivers to the
	//message thread, and holding the lock while the message thread waits in
	//stopThread() was a deadlock (#10).
	queuedNotifier.addMessage(new PropEvent(this, success ? PropEvent::FLASH_SUCCESS : PropEvent::FLASH_ERROR, progression));
}

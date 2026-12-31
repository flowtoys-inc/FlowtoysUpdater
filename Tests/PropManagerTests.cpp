#include <catch2/catch_test_macros.hpp>
#include "PropManager.h"

namespace
{
struct FinishedCounter : PropManager::AsyncListener
{
	int numFinished = 0, numFlashed = 0, numErrored = 0;
	void newMessage(const PropManager::PropManagerEvent& e) override
	{
		if (e.type != PropManager::PropManagerEvent::FLASHING_FINISHED) return;
		numFinished++;
		numFlashed = e.numFlashed;
		numErrored = e.numErrored;
	}
};
} // namespace

//The props have no HID device and send no event, as if the queue had dropped it.
TEST_CASE("a flash ends even if the last prop's event never arrives")
{
	ScopedJuceInitialiser_GUI juce;
	PropManager pm;
	FinishedCounter counter;
	pm.addAsyncManagerListener(&counter);

	for (int i = 0; i < 3; i++)
		pm.props.add(new Prop("bootloader", String(i)));
	pm.isFlashing = true;

	pm.props[0]->flashSucceeded = true;
	pm.props[0]->flashOutcome = FlashOutcome::Outcome::Verified;
	pm.props[1]->flashSucceeded = true;
	pm.props[2]->isFlashing = true;

	pm.timerCallback();
	CHECK(pm.isFlashing);
	CHECK(counter.numFinished == 0);

	pm.props[2]->isFlashing = false; //failed
	pm.timerCallback();
	CHECK_FALSE(pm.isFlashing);
	CHECK(counter.numFinished == 1);
	CHECK(counter.numFlashed == 2);
	CHECK(counter.numErrored == 1);
	CHECK(pm.lastNumVerified == 1);
	CHECK(pm.lastNumUnverified == 1);
}

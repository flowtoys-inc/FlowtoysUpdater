/*
  ==============================================================================

    FlashProgress.h

    Sums up a flash of several props, for the upload screen and to know when it
    has ended. Kept free of GUI code so it can be unit-tested.

  ==============================================================================
*/

#pragma once
#include <vector>

namespace FlashProgress
{
struct PropState
{
	bool flashing = false;
	bool succeeded = false; // once it is no longer flashing
	float progress = 0;     // 0 to 1, while it is flashing
};

struct Summary
{
	float total = 0; // 0 to 1
	int numSuccess = 0;
	int numErrored = 0;
	bool finished = false;
};

inline Summary summarize(const std::vector<PropState>& props)
{
	Summary s;
	if (props.empty()) return s;

	//Not from the total: a prop at 100% can still fail.
	s.finished = true;

	for (auto& p : props)
	{
		if (p.flashing)
		{
			s.total += p.progress;
			s.finished = false;
			continue;
		}
		s.total += 1;
		(p.succeeded ? s.numSuccess : s.numErrored)++;
	}
	s.total /= (float)props.size();
	return s;
}
} // namespace FlashProgress

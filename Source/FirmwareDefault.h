/*
  ==============================================================================

    FirmwareDefault.h

    Which firmware the chooser screen preselects, and which Visions may be
    updated together. Kept free of GUI code so it can be unit-tested. Depends
    on juce_core only.

    A Vision's firmware comes in dozens of types (club, spin17, ...), all at
    the same version, so "the latest" only means something within one type. The
    prop reports its type in fw_ident; old firmware leaves it out. Capsules
    have one type.

  ==============================================================================
*/

#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace FirmwareDefault
{
struct Option
{
	juce::String ident;     // the image's fw_ident, e.g. "flowOS/club"
	bool isLocal = false;   // the file the user chose from disk, until they pick another
	bool wasPicked = false; // picked by the user, and the pick still counts (pickCounts)
};

// Whether a Vision's fw_ident says which type it is.
inline bool namesType(const juce::String& ident)
{
	return ident.isNotEmpty() && ident != "flowOS" && ident != "unknown"; // "unknown": unreadable, see PropSession
}

// Why Visions with these fw_idents can't be updated together: one firmware
// goes onto all of them. Empty if they can.
inline juce::String visionTypesIssue(const std::vector<juce::String>& propIdents)
{
	if (propIdents.size() < 2) return {};

	juce::String type;
	bool unknown = false;
	for (auto& ident : propIdents)
	{
		if (!namesType(ident))
			unknown = true;
		else if (type.isEmpty())
			type = ident;
		else if (type != ident)
			return "different types of Vision are connected.\n"
				   "update one kind at a time: unplug the others.";
	}

	if (unknown)
		return "one of these props doesn't say which type it is.\n"
			   "update these props one at a time: unplug the others.";
	return {};
}

// A pick counts only for the props that were connected when it was made, so
// a newly connected prop starts on the latest again. After "Upload same
// firmware to more props" it counts for any prop (forAnyProp).
inline bool pickCounts(const juce::StringArray& pickedFor, const juce::StringArray& connected, bool forAnyProp)
{
	if (forAnyProp) return true;
	for (auto& serial : connected)
		if (!pickedFor.contains(serial)) return false;
	return true;
}

// Which option to preselect, or -1 to leave it to the user. Options are the
// ones shown, newest version first. In order: the user's pick, the user's
// own file, the latest of the props' type.
inline int indexOf(const std::vector<Option>& options, const std::vector<juce::String>& propIdents, bool isVision)
{
	if (propIdents.empty()) return -1;

	for (size_t i = 0; i < options.size(); i++)
		if (options[i].wasPicked) return (int)i;
	for (size_t i = 0; i < options.size(); i++)
		if (options[i].isLocal) return (int)i;

	if (!isVision) return options.empty() ? -1 : 0;

	const juce::String type = propIdents.front();
	if (!namesType(type) || visionTypesIssue(propIdents).isNotEmpty()) return -1;
	for (size_t i = 0; i < options.size(); i++)
		if (options[i].ident == type) return (int)i;
	return -1;
}
} // namespace FirmwareDefault

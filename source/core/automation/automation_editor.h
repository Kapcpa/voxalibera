#pragma once

#include "core/project/edit_history.h"

#include <optional>
#include <vector>

class AutomationEditor
{
public:
	AutomationEditor(Project& project, EditHistory& edits);

	size_t add_point(const ParameterAddress& address, AutomationPoint point, const juce::String& gesture);
	void move_point(const ParameterAddress& address, size_t index, std::int64_t position, float value, const juce::String& gesture);
	void remove_point(const ParameterAddress& address, size_t index);
	void set_bend(const ParameterAddress& address, size_t index, float bend, const juce::String& gesture);
	void clear(const ParameterAddress& address);

	void add_lane(TrackId track, const ParameterAddress& address);
	void change_lane(TrackId track, const ParameterAddress& from, const ParameterAddress& to);
	void remove_lane(TrackId track, const ParameterAddress& address);

private:
	Project& project;
	EditHistory& edits;
};

#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

class RouteEditor
{
public:
	RouteEditor(Project& project, EditHistory& edits, Selection& selection);

	TrackId add_bus();
	void set_output(const std::vector<TrackId>& ids, TrackId target);
	void set_output_to_new_bus(std::vector<TrackId> ids);
	void add_send(const std::vector<TrackId>& ids, TrackId bus);
	void add_send_to_new_bus(std::vector<TrackId> ids);
	void remove_send(TrackId id, TrackId bus);
	void set_send_level(TrackId id, TrackId bus, float level_db);
	void toggle_send_pre_fader(TrackId id, TrackId bus);

private:
	Track new_bus() const;
	void connect_outputs(Edit& edit, const std::vector<TrackId>& ids, TrackId target);
	void connect_sends(Edit& edit, const std::vector<TrackId>& ids, TrackId bus);
	void change_send(TrackId id, TrackId bus, const juce::String& action_name, const juce::String& merge_key, const std::function<void(Send&)>& change);

	Project& project;
	EditHistory& edits;
	Selection& selection;
};

#include "core/project/edit_history.h"

namespace
{
	double now_in_seconds()
	{
		return juce::Time::getMillisecondCounterHiRes() / 1000.0;
	}

	void revert_all(const Transaction& transaction, Project& project)
	{
		for (auto operation = transaction.operations.rbegin(); operation != transaction.operations.rend(); ++operation)
			operation->revert(project);

		++project.revision;
	}

	void relocate_track(Project& project, TrackId id, size_t position)
	{
		auto& tracks = project.tracks;
		const auto from = tracks.begin() + project.index_of(id);
		const auto to = tracks.begin() + (std::ptrdiff_t) position;

		if (from < to)
			std::rotate(from, from + 1, to + 1);
		else
			std::rotate(to, from, from + 1);
	}

	template <typename AnyClip>
	void transfer_clip(std::vector<AnyClip>& source, std::vector<AnyClip>& target, ClipId id)
	{
		const auto clip = std::ranges::find(source, id, &AnyClip::id);

		if (clip == source.end())
			return;

		target.push_back(std::move(*clip));
		source.erase(clip);
	}

	void transfer_clip(Project& project, ClipId id, TrackId target_id)
	{
		auto& source = *project.find_track_of(id);
		auto& target = *project.find_track(target_id);
		transfer_clip(source.clips, target.clips, id);
		transfer_clip(source.midi_clips, target.midi_clips, id);
	}

	void insert_plugin(Track& track, const Plugin& plugin, size_t position)
	{
		track.plugins.insert(track.plugins.begin() + (std::ptrdiff_t) std::min(position, track.plugins.size()), plugin);
	}

	void erase_plugin(Project& project, PluginId id)
	{
		std::erase_if(project.find_track_of(id)->plugins, [id](const Plugin& plugin) { return plugin.id == id; });
	}

	void relocate_plugin(Project& project, PluginId id, TrackId target, size_t position)
	{
		const auto plugin = *project.find_plugin(id);
		erase_plugin(project, id);
		insert_plugin(*project.find_track(target), plugin, position);
	}

	bool is_drum_rack(const Project& project, TrackId id)
	{
		const auto* track = project.find_track(id);
		return track != nullptr && track->kind == TrackKind::drum_rack;
	}

	void apply_all(const Transaction& transaction, Project& project)
	{
		for (const auto& operation : transaction.operations)
			operation.apply(project);

		++project.revision;
	}
}

Edit::Edit(EditHistory& history, const juce::String& name, const juce::String& merge_key) : history(&history), transaction{name, merge_key, 0.0, {}}
{
}

Edit::Edit(Edit&& other) noexcept : history(other.history), transaction(std::move(other.transaction))
{
	other.history = nullptr;
}

Edit::~Edit()
{
	commit();
}

Project& Edit::current_project()
{
	return history->project;
}

void Edit::record(Operation operation)
{
	operation.apply(current_project());
	++current_project().revision;
	transaction.operations.push_back(std::move(operation));
}

TrackId Edit::add_track(Track track, size_t position)
{
	return insert_track({&Project::tracks}, std::move(track), position);
}

TrackId Edit::add_bus(Track bus)
{
	return insert_track({&Project::buses}, std::move(bus), current_project().buses.size());
}

TrackId Edit::add_sound(TrackId rack, Track sound, size_t position)
{
	if (!is_drum_rack(current_project(), rack))
		return {};

	sound.output = rack;
	return insert_track({&Project::tracks, rack}, std::move(sound), position);
}

TrackId Edit::insert_track(TrackList list, Track track, size_t position)
{
	track.id = current_project().allocate_track_id();
	const auto id = track.id;
	position = std::min(position, list.in(current_project()).size());

	record({
		[list, track, position](Project& target) { list.in(target).insert(list.in(target).begin() + (std::ptrdiff_t) position, track); },
		[list, id](Project& target) { std::erase_if(list.in(target), [id](const Track& existing) { return existing.id == id; }); },
	});

	return id;
}

void Edit::remove_track(TrackId id)
{
	const auto* rack = current_project().find_rack_of(id);
	const auto list = rack != nullptr ? TrackList{&Project::tracks, rack->id} : TrackList{current_project().is_bus(id) ? &Project::buses : &Project::tracks};
	const auto& existing_tracks = list.in(current_project());
	const auto found = std::ranges::find(existing_tracks, id, &Track::id);

	if (found == existing_tracks.end())
		return;

	const auto position = found - existing_tracks.begin();

	record({
		[list, id](Project& target) { std::erase_if(list.in(target), [id](const Track& existing) { return existing.id == id; }); },
		[list, removed = *found, position](Project& target) { list.in(target).insert(list.in(target).begin() + position, removed); },
	});
}

void Edit::move_track(TrackId id, size_t position)
{
	const auto from = current_project().index_of(id);

	if (from == Project::NOT_FOUND || position >= current_project().tracks.size() || (size_t) from == position)
		return;

	record({[id, position](Project& project) { relocate_track(project, id, position); },
			[id, from](Project& project) { relocate_track(project, id, (size_t) from); }});
}

ClipId Edit::add_clip(TrackId track_id, Clip clip)
{
	if (current_project().find_track(track_id) == nullptr)
		return {};

	clip.id = current_project().allocate_clip_id();
	const auto id = clip.id;

	record({
		[track_id, clip](Project& target) { target.find_track(track_id)->clips.push_back(clip); },
		[track_id, id](Project& target) { std::erase_if(target.find_track(track_id)->clips, [id](const Clip& existing) { return existing.id == id; }); },
	});

	return id;
}

ClipId Edit::add_midi_clip(TrackId track_id, MidiClip clip)
{
	if (!current_project().is_instrument_track(track_id))
		return {};

	clip.id = current_project().allocate_clip_id();
	clip.number_notes();
	const auto id = clip.id;

	record({
		[track_id, clip](Project& target) { target.find_track(track_id)->midi_clips.push_back(clip); },
		[track_id, id](Project& target) { std::erase_if(target.find_track(track_id)->midi_clips, [id](const MidiClip& existing) { return existing.id == id; }); },
	});

	return id;
}

void Edit::remove_clip(ClipId id)
{
	auto* track = current_project().find_track_of(id);

	if (track == nullptr)
		return;

	if (const auto* clip = current_project().find_clip(id))
		erase_clip(track->id, &Track::clips, *clip);
	else
		erase_clip(track->id, &Track::midi_clips, *current_project().find_midi_clip(id));
}

template <typename AnyClip>
void Edit::erase_clip(TrackId track_id, std::vector<AnyClip> Track::* list, AnyClip clip)
{
	record({
		[track_id, list, id = clip.id](Project& target) { std::erase_if(target.find_track(track_id)->*list, [id](const AnyClip& existing) { return existing.id == id; }); },
		[track_id, list, clip](Project& target) { (target.find_track(track_id)->*list).push_back(clip); },
	});
}

void Edit::move_clip(ClipId id, TrackId target)
{
	const auto* source = current_project().find_track_of(id);

	if (source == nullptr || source->id == target || current_project().find_track(target) == nullptr)
		return;

	const auto source_id = source->id;
	record({[id, target](Project& project) { transfer_clip(project, id, target); }, [id, source_id](Project& project) { transfer_clip(project, id, source_id); }});
}

PatternId Edit::add_pattern(TrackId rack, Pattern pattern, size_t position)
{
	if (!is_drum_rack(current_project(), rack))
		return {};

	pattern.id = current_project().allocate_pattern_id();
	const auto id = pattern.id;
	position = std::min(position, current_project().find_track(rack)->patterns.size());

	record({
		[rack, pattern, position](Project& target) {
			auto& patterns = target.find_track(rack)->patterns;
			patterns.insert(patterns.begin() + (std::ptrdiff_t) position, pattern);
		},
		[rack, id](Project& target) { std::erase_if(target.find_track(rack)->patterns, [id](const Pattern& existing) { return existing.id == id; }); },
	});

	return id;
}

void Edit::remove_pattern(PatternId id)
{
	const auto* track = current_project().find_track_of(id);

	if (track == nullptr)
		return;

	const auto rack = track->id;
	const auto clips = track->pattern_clips;

	for (const auto& clip : clips)
		if (clip.pattern == id)
			remove_pattern_clip(clip.id);

	const auto& patterns = current_project().find_track(rack)->patterns;
	const auto found = std::ranges::find(patterns, id, &Pattern::id);
	const auto position = found - patterns.begin();

	record({
		[rack, id](Project& target) { std::erase_if(target.find_track(rack)->patterns, [id](const Pattern& existing) { return existing.id == id; }); },
		[rack, removed = *found, position](Project& target) {
			auto& target_patterns = target.find_track(rack)->patterns;
			target_patterns.insert(target_patterns.begin() + position, removed);
		},
	});
}

ClipId Edit::add_pattern_clip(TrackId rack, PatternClip clip)
{
	const auto* owner = current_project().find_track_of(clip.pattern);

	if (owner == nullptr || owner->id != rack)
		return {};

	clip.id = current_project().allocate_clip_id();
	const auto id = clip.id;

	record({
		[rack, clip](Project& target) { target.find_track(rack)->pattern_clips.push_back(clip); },
		[rack, id](Project& target) { std::erase_if(target.find_track(rack)->pattern_clips, [id](const PatternClip& existing) { return existing.id == id; }); },
	});

	return id;
}

void Edit::remove_pattern_clip(ClipId id)
{
	const auto* found = current_project().find_pattern_clip(id);

	if (found == nullptr)
		return;

	const auto rack = current_project().find_track_of(found->pattern)->id;

	record({
		[rack, id](Project& target) { std::erase_if(target.find_track(rack)->pattern_clips, [id](const PatternClip& existing) { return existing.id == id; }); },
		[rack, removed = *found](Project& target) { target.find_track(rack)->pattern_clips.push_back(removed); },
	});
}

PluginId Edit::add_plugin(TrackId track_id, Plugin plugin, size_t position)
{
	if (current_project().find_track(track_id) == nullptr)
		return {};

	plugin.id = current_project().allocate_plugin_id();
	const auto id = plugin.id;

	record({
		[track_id, plugin, position](Project& target) { insert_plugin(*target.find_track(track_id), plugin, position); },
		[id](Project& target) { erase_plugin(target, id); },
	});

	return id;
}

PluginId Edit::set_instrument(TrackId track_id, Plugin instrument)
{
	const auto* track = current_project().find_track(track_id);

	if (track == nullptr || track->kind != TrackKind::instrument)
		return {};

	instrument.id = current_project().allocate_plugin_id();
	const auto id = instrument.id;
	set(track_id, &Track::instrument, std::optional(std::move(instrument)));
	return id;
}

void Edit::remove_plugin(PluginId id)
{
	const auto* track = current_project().find_track_of(id);

	if (track == nullptr)
		return;

	const auto track_id = track->id;

	if (is_instrument(*track, id)) {
		set(track_id, &Track::instrument, std::optional<Plugin>{});
		return;
	}

	const auto* removed = current_project().find_plugin(id);
	const auto position = (size_t) (removed - track->plugins.data());

	record({
		[id](Project& target) { erase_plugin(target, id); },
		[track_id, plugin = *removed, position](Project& target) { insert_plugin(*target.find_track(track_id), plugin, position); },
	});
}

void Edit::move_plugin(PluginId id, TrackId target, size_t position)
{
	const auto* source = current_project().find_track_of(id);

	if (source == nullptr || is_instrument(*source, id) || current_project().find_track(target) == nullptr)
		return;

	const auto source_id = source->id;
	const auto source_position = (size_t) (current_project().find_plugin(id) - source->plugins.data());

	record({
		[id, target, position](Project& project) { relocate_plugin(project, id, target, position); },
		[id, source_id, source_position](Project& project) { relocate_plugin(project, id, source_id, source_position); },
	});
}

void Edit::set_automation(const ParameterAddress& address, const AutomationCurve& curve)
{
	if (!can_automate(current_project(), address))
		return;

	record({
		[address, curve](Project& target) { store_automation(target, address, curve); },
		[address, old_curve = automation_of(current_project(), address)](Project& target) { store_automation(target, address, old_curve); },
	});
}

void Edit::commit()
{
	if (history == nullptr || transaction.operations.empty())
		return;

	transaction.finished_at = now_in_seconds();
	history->commit(std::move(transaction));
	history = nullptr;
}

EditHistory::EditHistory(Project& project) : project(project)
{
}

Edit EditHistory::begin(const juce::String& name, const juce::String& merge_key)
{
	return Edit(*this, name, merge_key);
}

bool EditHistory::merges_with_last(const Transaction& transaction) const
{
	return !done.empty() && transaction.merge_key.isNotEmpty() && done.back().merge_key == transaction.merge_key && transaction.finished_at - done.back().finished_at < MERGE_SECONDS;
}

void EditHistory::commit(Transaction transaction)
{
	undone.clear();

	if (merges_with_last(transaction)) {
		auto& last = done.back();
		std::move(transaction.operations.begin(), transaction.operations.end(), std::back_inserter(last.operations));
		last.finished_at = transaction.finished_at;
		return;
	}

	done.push_back(std::move(transaction));

	if (done.size() > MAX_STEPS)
		done.erase(done.begin());
}

juce::String EditHistory::undo_name() const
{
	return can_undo() ? done.back().name : juce::String();
}

juce::String EditHistory::redo_name() const
{
	return can_redo() ? undone.back().name : juce::String();
}

void EditHistory::undo()
{
	if (!can_undo())
		return;

	revert_all(done.back(), project);
	undone.push_back(std::move(done.back()));
	done.pop_back();
}

void EditHistory::redo()
{
	if (!can_redo())
		return;

	apply_all(undone.back(), project);
	done.push_back(std::move(undone.back()));
	undone.pop_back();
}

void EditHistory::clear()
{
	done.clear();
	undone.clear();
}

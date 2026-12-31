#include "core/editing/clip_editor.h"

#include "core/clipboard.h"
#include "core/drum_rack/pattern_editor.h"
#include "core/project/routing.h"
#include "core/project/takes.h"

#include <algorithm>
#include <iterator>
#include <limits>

namespace
{
	constexpr float MIN_GAIN_DB = -48.0f;
	constexpr float MAX_GAIN_DB = 24.0f;

	std::int64_t min_clip_length(const Project& project)
	{
		return (std::int64_t) samples_per_beat(project.tempo, project.sample_rate);
	}

	ClipId split_midi_clip(Edit& edit, const Project& project, ClipId id, std::int64_t tick)
	{
		const auto* clip = project.find_midi_clip(id);

		if (clip == nullptr || tick <= clip->start || tick >= clip->end())
			return {};

		const auto left_length = tick - clip->start;
		auto right = *clip;
		right.start = tick;
		right.offset += left_length;
		right.length -= left_length;

		edit.set(id, &MidiClip::length, left_length);
		return edit.add_midi_clip(project.find_track_of(id)->id, right);
	}

	ClipId split_any_clip(Edit& edit, const Project& project, ClipId id, std::int64_t position, std::int64_t tick)
	{
		if (project.find_pattern_clip(id) != nullptr)
			return split_pattern_clip(edit, project, id, tick);

		if (project.find_midi_clip(id) != nullptr)
			return split_midi_clip(edit, project, id, tick);

		return split_clip(edit, project, id, position);
	}
}

ClipEditor::ClipEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

bool ClipEditor::can_land(int track_offset) const
{
	return std::ranges::all_of(selection.clips, [&](ClipId id) {
		const auto* track = project.find_track_of(id);
		return track == nullptr || project.tracks[(size_t) (project.index_of(track->id) + track_offset)].kind == track->kind;
	});
}

ClipMove ClipEditor::limit_move(ClipMove move, double device_rate) const
{
	auto earliest_start = std::numeric_limits<std::int64_t>::max();
	auto lowest_track = std::numeric_limits<int>::max();
	auto highest_track = 0;
	auto has_patterns = false;

	for (const auto id : selection.clips) {
		if (const auto* pattern_clip = project.find_pattern_clip(id)) {
			earliest_start = std::min(earliest_start, ticks_to_samples(pattern_clip->start, project.tempo, timeline_rate(project, device_rate)));
			has_patterns = true;
			continue;
		}

		const auto* track = project.find_track_of(id);

		if (track == nullptr)
			continue;

		const auto* midi_clip = project.find_midi_clip(id);
		const auto start = midi_clip != nullptr ? ticks_to_samples(midi_clip->start, project.tempo, timeline_rate(project, device_rate)) : project.find_clip(id)->start;
		const auto index = project.index_of(track->id);
		earliest_start = std::min(earliest_start, start);
		lowest_track = std::min(lowest_track, index);
		highest_track = std::max(highest_track, index);
	}

	if (earliest_start == std::numeric_limits<std::int64_t>::max())
		return {};

	move.delta = std::max(move.delta, -earliest_start);

	if (has_patterns)
		return {move.delta, 0};

	move.track_offset = std::clamp(move.track_offset, -lowest_track, (int) project.tracks.size() - 1 - highest_track);

	while (move.track_offset != 0 && !can_land(move.track_offset))
		move.track_offset += move.track_offset > 0 ? -1 : 1;

	return move;
}

void ClipEditor::move_selected(ClipMove move, double device_rate)
{
	move = limit_move(move, device_rate);

	if (move.is_empty())
		return;

	auto edit = edits.begin(selection.clips.size() == 1 ? "Move Clip" : "Move Clips");

	const auto ticks = samples_to_ticks(move.delta, project.tempo, timeline_rate(project, device_rate));

	for (const auto id : selection.clips) {
		if (const auto* pattern_clip = project.find_pattern_clip(id)) {
			edit.set(id, &PatternClip::start, std::max<std::int64_t>(0, pattern_clip->start + ticks));
			continue;
		}

		if (const auto* midi_clip = project.find_midi_clip(id))
			edit.set(id, &MidiClip::start, std::max<std::int64_t>(0, midi_clip->start + ticks));
		else
			edit.set(id, &Clip::start, project.find_clip(id)->start + move.delta);

		const auto track_index = project.index_of(project.find_track_of(id)->id);
		edit.move_clip(id, project.tracks[(size_t) (track_index + move.track_offset)].id);
	}
}

void ClipEditor::remove_selected()
{
	if (selection.clips.empty())
		return;

	const auto ranges = comp_ranges(project, selection.clips);
	std::vector<ClipId> plain_clips;

	for (const auto id : selection.clips)
		if (const auto* track = project.find_track_of(id); track != nullptr && !has_takes(*track))
			plain_clips.push_back(id);

	auto edit = edits.begin(selection.clips.size() == 1 ? "Delete Clip" : "Delete Clips");

	for (const auto id : plain_clips)
		edit.remove_clip(id);

	const auto selected = selection.clips;

	for (const auto id : selected)
		edit.remove_pattern_clip(id);

	for (const auto& range : ranges)
		remove_range(edit, project, range.track, range.start, range.end);

	edit.commit();
	selection.forget_missing(project);
}

void ClipEditor::split_selected(std::int64_t position, double device_rate)
{
	if (selection.clips.empty())
		return;

	auto edit = edits.begin(selection.clips.size() == 1 ? "Split Clip" : "Split Clips");

	const auto tick = samples_to_ticks(position, project.tempo, device_rate);
	position = convert_samples(position, device_rate, timeline_rate(project, device_rate));

	std::vector<ClipId> right_clips;

	for (const auto id : selection.clips)
		if (const auto right_clip_id = split_any_clip(edit, project, id, position, tick); right_clip_id.is_valid())
			right_clips.push_back(right_clip_id);

	if (right_clips.empty())
		return;

	selection.clips.insert(selection.clips.end(), right_clips.begin(), right_clips.end());
	++selection.revision;
}

void ClipEditor::comp(TrackId track, int lane, std::int64_t start, std::int64_t end)
{
	auto edit = edits.begin("Comp Takes");
	comp_lane(edit, project, track, lane, std::min(start, end), std::max(start, end));
	edit.commit();
	forget_inactive();
}

void ClipEditor::choose_take(ClipId id)
{
	const auto* clip = project.find_clip(id);
	const auto* track = project.find_track_of(id);

	if (clip == nullptr || track == nullptr)
		return;

	comp(track->id, clip->lane, clip->start, clip->end());
}

void ClipEditor::keep_comp(TrackId track)
{
	auto edit = edits.begin("Keep Comp");
	::keep_comp(edit, project, track);
	edit.commit();
	selection.forget_missing(project);
}

void ClipEditor::forget_inactive()
{
	const auto removed = std::erase_if(selection.clips, [this](ClipId id) {
		const auto* clip = project.find_clip(id);
		return !project.has_clip(id) || (clip != nullptr && !clip->active);
	});

	if (removed > 0)
		++selection.revision;
}

void ClipEditor::set_gain(ClipId id, float gain_db)
{
	edits.begin("Clip Gain", "gain:" + juce::String(id.value)).set(id, &Clip::gain_db, std::clamp(gain_db, MIN_GAIN_DB, MAX_GAIN_DB));
}

void ClipEditor::set_fade_in(ClipId id, std::int64_t fade_in)
{
	const auto* clip = project.find_clip(id);
	edits.begin("Clip Fade In", "fade:" + juce::String(id.value)).set(id, &Clip::fade_in, std::clamp<std::int64_t>(fade_in, 0, clip->length - clip->fade_out));
}

void ClipEditor::set_fade_out(ClipId id, std::int64_t fade_out)
{
	const auto* clip = project.find_clip(id);
	edits.begin("Clip Fade Out", "fade:" + juce::String(id.value)).set(id, &Clip::fade_out, std::clamp<std::int64_t>(fade_out, 0, clip->length - clip->fade_in));
}

void ClipEditor::set_trim_left(ClipId id, std::int64_t trim_left)
{
	const auto* clip = project.find_clip(id);
	const auto clip_trim = std::clamp<std::int64_t>(trim_left, -clip->source_offset, std::max<std::int64_t>(0, clip->length - min_clip_length(project)));
	const auto clip_length = clip->length - clip_trim;
	const auto fade_out = std::min(clip->fade_out, clip_length);
	const auto fade_in = std::min(clip->fade_in, clip_length - fade_out);

	auto edit = edits.begin("Clip Trim Left", "trim:" + juce::String(id.value));
	edit.set(id, &Clip::start, clip->start + clip_trim);
	edit.set(id, &Clip::source_offset, clip->source_offset + clip_trim);
	edit.set(id, &Clip::length, clip_length);
	edit.set(id, &Clip::fade_in, fade_in);
	edit.set(id, &Clip::fade_out, fade_out);
}

void ClipEditor::set_trim_right(ClipId id, std::int64_t trim_right)
{
	const auto* clip = project.find_clip(id);
	const auto source_left = clip->source_length - clip->source_offset - clip->length;
	const auto clip_trim = std::clamp<std::int64_t>(trim_right, -std::max<std::int64_t>(0, source_left), std::max<std::int64_t>(0, clip->length - min_clip_length(project)));
	const auto clip_length = clip->length - clip_trim;
	const auto fade_in = std::min(clip->fade_in, clip_length);
	const auto fade_out = std::min(clip->fade_out, clip_length - fade_in);

	auto edit = edits.begin("Clip Trim Right", "trim:" + juce::String(id.value));
	edit.set(id, &Clip::length, clip_length);
	edit.set(id, &Clip::fade_in, fade_in);
	edit.set(id, &Clip::fade_out, fade_out);
}

void ClipEditor::set_velocity_offset(ClipId id, int offset)
{
	edits.begin("Clip Velocity", "velocity:" + juce::String(id.value)).set(id, &MidiClip::velocity_offset, std::clamp(offset, -MidiClip::MAX_VELOCITY, MidiClip::MAX_VELOCITY));
}

void ClipEditor::set_midi_start(ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr)
		return;

	const auto start = std::max<std::int64_t>(0, std::min(tick, clip->end() - MidiClip::MIN_LENGTH));
	const auto moved = start - clip->start;

	if (moved == 0)
		return;

	const auto offset = clip->offset + moved;
	const auto length = clip->length - moved;
	auto edit = edits.begin("Clip Trim Left", "trim-left:" + juce::String(id.value));
	edit.set(id, &MidiClip::start, start);
	edit.set(id, &MidiClip::offset, offset);
	edit.set(id, &MidiClip::length, length);
}

void ClipEditor::set_midi_end(ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr)
		return;

	const auto length = std::max(MidiClip::MIN_LENGTH, tick - clip->start);

	if (length != clip->length)
		edits.begin("Clip Trim Right", "trim-right:" + juce::String(id.value)).set(id, &MidiClip::length, length);
}

void ClipEditor::paste_clips(const Clipboard& clipboard, std::int64_t position, double device_rate)
{
	if (clipboard.copies.is_empty())
		return;

	const auto tick = samples_to_ticks(position, project.tempo, device_rate);
	position = convert_samples(position, device_rate, timeline_rate(project, device_rate));

	auto edit = edits.begin(clipboard.copies.count() == 1 ? "Paste Clip" : "Paste Clips");
	const auto pasted_clips = add_copies(edit, clipboard.copies, position, tick);
	edit.commit();
	select_only(pasted_clips);
}

void ClipEditor::duplicate_selected(double device_rate)
{
	const auto copies = copies_of(selection, project);

	if (copies.is_empty())
		return;

	const auto rate = timeline_rate(project, device_rate);
	const auto span = span_of(copies, project.tempo, rate);
	const auto length = span.end - span.start;

	auto edit = edits.begin(selection.clips.size() == 1 ? "Duplicate Clip" : "Duplicate Clips");
	const auto duplicated_clips = add_copies(edit, copies, length, samples_to_ticks(length, project.tempo, rate));
	edit.commit();
	select_only(duplicated_clips);
}

std::vector<ClipId> ClipEditor::add_copies(Edit& edit, const CopiedClips& copies, std::int64_t offset, std::int64_t tick_offset)
{
	auto added = add_audio_copies(edit, copies.clips, offset);

	for (const auto& entry : copies.pattern_clips) {
		auto clip = entry.clip;
		clip.start += tick_offset;
		added.push_back(edit.add_pattern_clip(entry.rack, clip));
	}

	for (const auto& entry : copies.midi_clips) {
		auto clip = entry.clip;
		clip.start += tick_offset;
		added.push_back(edit.add_midi_clip(entry.track, std::move(clip)));
	}

	return added;
}

std::vector<ClipId> ClipEditor::add_audio_copies(Edit& edit, const std::vector<CopiedClip>& copies, std::int64_t offset)
{
	std::vector<TrackId> tracks;

	for (const auto& entry : copies)
		if (std::ranges::find(tracks, entry.track) == tracks.end())
			tracks.push_back(entry.track);

	std::vector<ClipId> added;

	for (const auto track_id : tracks) {
		const auto* track = project.find_track(track_id);

		if (track == nullptr)
			continue;

		std::vector<Clip> clips;

		for (const auto& entry : copies)
			if (entry.track == track_id)
				clips.push_back(entry.clip);

		for (auto& clip : clips)
			clip.start += offset;

		const auto is_comp = has_takes(*track) || std::ranges::any_of(clips, [](const Clip& clip) { return clip.lane > 0 || !clip.active; });

		if (is_comp) {
			std::ranges::copy(add_comp(edit, project, track_id, clips), std::back_inserter(added));
			continue;
		}

		for (const auto& clip : clips)
			added.push_back(edit.add_clip(track_id, clip));
	}

	return added;
}

void ClipEditor::select_only(std::vector<ClipId> ids)
{
	std::erase_if(ids, [this](ClipId id) {
		const auto* clip = project.find_clip(id);
		return !project.has_clip(id) || (clip != nullptr && !clip->active);
	});

	if (ids.empty())
		return;

	selection.clips = std::move(ids);
	++selection.revision;
}

#include "core/project/takes.h"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <vector>

namespace
{
	constexpr double EDGE_FADE_SECONDS = 0.005;

	template <typename AnyClip>
	const std::vector<AnyClip>& clips_of(const Track& track)
	{
		if constexpr (std::is_same_v<AnyClip, MidiClip>)
			return track.midi_clips;
		else
			return track.clips;
	}

	template <typename Visit>
	void with_clip_type(const Track& track, const Visit& visit)
	{
		if (track.kind == TrackKind::instrument)
			visit.template operator()<MidiClip>();
		else
			visit.template operator()<Clip>();
	}

	ClipId add(Edit& edit, TrackId track, const Clip& clip)
	{
		return edit.add_clip(track, clip);
	}

	ClipId add(Edit& edit, TrackId track, const MidiClip& clip)
	{
		return edit.add_midi_clip(track, clip);
	}

	template <typename AnyClip>
	bool overlaps(const AnyClip& clip, std::int64_t start, std::int64_t end)
	{
		return clip.start < end && start < clip.end();
	}

	bool continues(const Clip& left, const Clip& right)
	{
		return left.file == right.file && juce::exactlyEqual(left.gain_db, right.gain_db) && left.source_offset + left.length == right.source_offset;
	}

	template <typename AnyClip>
	void split_all_at(Edit& edit, const Project& project, TrackId track_id, std::int64_t position)
	{
		std::vector<ClipId> crossing;

		for (const auto& clip : clips_of<AnyClip>(*project.find_track(track_id)))
			if (clip.start < position && position < clip.end())
				crossing.push_back(clip.id);

		for (const auto id : crossing)
			split_clip(edit, project, id, position);
	}

	void set_fade(Edit& edit, const Clip& clip, std::int64_t Clip::* fade, std::int64_t Clip::* other_fade, std::int64_t wanted)
	{
		const auto value = std::clamp<std::int64_t>(wanted, 0, clip.length - clip.*other_fade);

		if (clip.*fade != value)
			edit.set(clip.id, fade, value);
	}

	void soften_edge(Edit& edit, const Project& project, TrackId track_id, std::int64_t position)
	{
		const Clip* left = nullptr;
		const Clip* right = nullptr;

		for (const auto& clip : project.find_track(track_id)->clips) {
			if (!clip.active)
				continue;

			if (clip.end() == position)
				left = &clip;

			if (clip.start == position)
				right = &clip;
		}

		const auto edge_fade = (std::int64_t) std::llround(project.sample_rate * EDGE_FADE_SECONDS);
		const auto seamless = left != nullptr && right != nullptr && continues(*left, *right);

		if (left != nullptr)
			set_fade(edit, *left, &Clip::fade_out, &Clip::fade_in, seamless ? 0 : std::max(left->fade_out, edge_fade));

		if (right != nullptr)
			set_fade(edit, *right, &Clip::fade_in, &Clip::fade_out, seamless ? 0 : std::max(right->fade_in, edge_fade));
	}

	template <typename AnyClip>
	void comp_range(Edit& edit, const Project& project, TrackId track_id, int lane, std::int64_t start, std::int64_t end)
	{
		split_all_at<AnyClip>(edit, project, track_id, start);
		split_all_at<AnyClip>(edit, project, track_id, end);

		std::vector<std::pair<ClipId, bool>> changes;

		for (const auto& clip : clips_of<AnyClip>(*project.find_track(track_id)))
			if (start <= clip.start && clip.end() <= end && clip.active != (clip.lane == lane))
				changes.emplace_back(clip.id, clip.lane == lane);

		for (const auto& [id, active] : changes)
			edit.set(id, &AnyClip::active, active);

		if constexpr (std::is_same_v<AnyClip, Clip>) {
			soften_edge(edit, project, track_id, start);
			soften_edge(edit, project, track_id, end);
		}
	}

	Clip trimmed(Clip clip, std::int64_t start, std::int64_t end)
	{
		const auto new_start = std::max(start, clip.start);
		const auto new_end = std::min(end, clip.end());
		const auto cut_left = new_start - clip.start;
		const auto cut_right = clip.end() - new_end;

		clip.start = new_start;
		clip.source_offset += cut_left;
		clip.length = new_end - new_start;
		clip.fade_in = cut_left > 0 ? 0 : std::min(clip.fade_in, clip.length);
		clip.fade_out = cut_right > 0 ? 0 : std::min(clip.fade_out, clip.length - clip.fade_in);
		return clip;
	}

	MidiClip trimmed(MidiClip clip, std::int64_t start, std::int64_t end)
	{
		const auto new_start = std::max(start, clip.start);
		const auto new_end = std::min(end, clip.end());
		clip.offset += new_start - clip.start;
		clip.start = new_start;
		clip.length = new_end - new_start;
		return clip;
	}

	template <typename AnyClip>
	void keep_active(Edit& edit, const Track& track)
	{
		std::vector<ClipId> inactive;
		std::vector<ClipId> moved;

		for (const auto& clip : clips_of<AnyClip>(track)) {
			if (!clip.active)
				inactive.push_back(clip.id);
			else if (clip.lane != 0)
				moved.push_back(clip.id);
		}

		for (const auto id : inactive)
			edit.remove_clip(id);

		for (const auto id : moved)
			edit.set(id, &AnyClip::lane, 0);
	}

	ClipId split_midi_clip(Edit& edit, const Project& project, const MidiClip& clip, std::int64_t tick)
	{
		if (tick <= clip.start || clip.end() <= tick)
			return {};

		const auto id = clip.id;
		const auto cut = tick - clip.start;
		auto right = clip;
		right.start = tick;
		right.offset += cut;
		right.length -= cut;

		edit.set(id, &MidiClip::length, cut);
		return edit.add_midi_clip(project.find_track_of(id)->id, right);
	}

	template <typename AnyClip>
	void comp_covered(Edit& edit, const Project& project, TrackId track_id, int lane, std::int64_t start, std::int64_t end)
	{
		std::vector<std::pair<std::int64_t, std::int64_t>> covered;

		for (const auto& clip : clips_of<AnyClip>(*project.find_track(track_id)))
			if (clip.lane == lane && overlaps(clip, start, end))
				covered.emplace_back(std::max(start, clip.start), std::min(end, clip.end()));

		for (const auto& [from, to] : covered)
			comp_range<AnyClip>(edit, project, track_id, lane, from, to);
	}

	template <typename AnyClip>
	void remove_inside(Edit& edit, const Project& project, TrackId track_id, std::int64_t start, std::int64_t end)
	{
		split_all_at<AnyClip>(edit, project, track_id, start);
		split_all_at<AnyClip>(edit, project, track_id, end);

		std::vector<ClipId> inside;

		for (const auto& clip : clips_of<AnyClip>(*project.find_track(track_id)))
			if (start <= clip.start && clip.end() <= end)
				inside.push_back(clip.id);

		for (const auto id : inside)
			edit.remove_clip(id);
	}

	template <typename AnyClip>
	void close_gaps(Edit& edit, const Track& track)
	{
		std::vector<int> used;

		for (const auto& clip : clips_of<AnyClip>(track))
			used.push_back(clip.lane);

		std::ranges::sort(used);
		used.erase(std::unique(used.begin(), used.end()), used.end());

		std::vector<std::pair<ClipId, int>> moves;
		std::vector<ClipId> silent;

		for (const auto& clip : clips_of<AnyClip>(track)) {
			const auto lane = (int) (std::ranges::lower_bound(used, clip.lane) - used.begin());

			if (lane != clip.lane)
				moves.emplace_back(clip.id, lane);

			if (used.size() == 1 && !clip.active)
				silent.push_back(clip.id);
		}

		for (const auto& [id, lane] : moves)
			edit.set(id, &AnyClip::lane, lane);

		for (const auto id : silent)
			edit.set(id, &AnyClip::active, true);
	}

	std::vector<TrackRange> merged(std::vector<TrackRange> ranges)
	{
		std::ranges::sort(ranges, [](const TrackRange& left, const TrackRange& right) {
			return std::pair(left.track.value, left.start) < std::pair(right.track.value, right.start);
		});

		std::vector<TrackRange> result;

		for (const auto& range : ranges) {
			if (!result.empty() && result.back().track == range.track && range.start <= result.back().end)
				result.back().end = std::max(result.back().end, range.end);
			else
				result.push_back(range);
		}

		return result;
	}
}

int lane_count(const Track& track)
{
	auto highest = 0;

	with_clip_type(track, [&]<typename AnyClip> {
		for (const auto& clip : clips_of<AnyClip>(track))
			highest = std::max(highest, clip.lane);
	});

	return highest + 1;
}

bool has_takes(const Track& track)
{
	return lane_count(track) > 1;
}

bool shows_lanes(const Track& track)
{
	return track.expanded && has_takes(track);
}

void keep_comp(Edit& edit, const Project& project, TrackId track_id)
{
	const auto* track = project.find_track(track_id);

	if (track == nullptr)
		return;

	with_clip_type(*track, [&]<typename AnyClip> { keep_active<AnyClip>(edit, *track); });

	if (track->expanded && track->automation_lanes.empty())
		edit.set(track_id, &Track::expanded, false);
}

ClipId split_clip(Edit& edit, const Project& project, ClipId id, std::int64_t position)
{
	if (const auto* midi_clip = project.find_midi_clip(id))
		return split_midi_clip(edit, project, *midi_clip, position);

	const auto* clip = project.find_clip(id);

	if (clip == nullptr || position <= clip->start || clip->end() <= position)
		return {};

	const auto cut = position - clip->start;
	const auto track_id = project.find_track_of(id)->id;

	auto right = *clip;
	right.start = position;
	right.source_offset += cut;
	right.length -= cut;
	right.fade_in = 0;
	right.fade_out = std::min(clip->fade_out, clip->length - cut);

	edit.set(id, &Clip::length, cut);
	edit.set(id, &Clip::fade_in, std::min(clip->fade_in, cut));
	edit.set(id, &Clip::fade_out, (std::int64_t) 0);

	return edit.add_clip(track_id, right);
}

void comp_lane(Edit& edit, const Project& project, TrackId track_id, int lane, std::int64_t start, std::int64_t end)
{
	const auto* track = project.find_track(track_id);

	if (track == nullptr || end <= start)
		return;

	with_clip_type(*track, [&]<typename AnyClip> { comp_covered<AnyClip>(edit, project, track_id, lane, start, end); });
}

template <typename AnyClip>
ClipId add_take(Edit& edit, const Project& project, TrackId track_id, AnyClip clip)
{
	const auto* track = project.find_track(track_id);

	if (track == nullptr)
		return {};

	clip.lane = 0;

	for (const auto& existing : clips_of<AnyClip>(*track))
		if (overlaps(existing, clip.start, clip.end()))
			clip.lane = std::max(clip.lane, existing.lane + 1);

	const auto id = add(edit, track_id, clip);

	if (clip.active)
		comp_lane(edit, project, track_id, clip.lane, clip.start, clip.end());
	return id;
}

template ClipId add_take(Edit& edit, const Project& project, TrackId track_id, Clip clip);
template ClipId add_take(Edit& edit, const Project& project, TrackId track_id, MidiClip clip);

std::vector<TrackRange> comp_ranges(const Project& project, const std::vector<ClipId>& clips)
{
	std::vector<TrackRange> ranges;

	for (const auto id : clips) {
		const auto* track = project.find_track_of(id);

		if (track == nullptr || !has_takes(*track))
			continue;

		if (const auto* clip = project.find_clip(id))
			ranges.push_back({track->id, clip->start, clip->end()});
		else if (const auto* midi_clip = project.find_midi_clip(id))
			ranges.push_back({track->id, midi_clip->start, midi_clip->end()});
	}

	return merged(std::move(ranges));
}

template <typename AnyClip>
std::vector<AnyClip> takes_in_range(const Track& track, std::int64_t start, std::int64_t end)
{
	std::vector<AnyClip> result;

	for (const auto& clip : clips_of<AnyClip>(track))
		if (overlaps(clip, start, end))
			result.push_back(trimmed(clip, start, end));

	return result;
}

template std::vector<Clip> takes_in_range(const Track& track, std::int64_t start, std::int64_t end);
template std::vector<MidiClip> takes_in_range(const Track& track, std::int64_t start, std::int64_t end);

void remove_range(Edit& edit, const Project& project, TrackId track_id, std::int64_t start, std::int64_t end)
{
	const auto* track = project.find_track(track_id);

	if (track == nullptr || end <= start)
		return;

	with_clip_type(*track, [&]<typename AnyClip> { remove_inside<AnyClip>(edit, project, track_id, start, end); });
	compact_lanes(edit, project, track_id);
}

template <typename AnyClip>
std::vector<ClipId> add_comp(Edit& edit, const Project& project, TrackId track_id, std::vector<AnyClip> clips)
{
	const auto* track = project.find_track(track_id);

	if (track == nullptr || clips.empty())
		return {};

	const auto start = std::ranges::min(clips, {}, &AnyClip::start).start;
	const auto end = std::ranges::max(clips, {}, &AnyClip::end).end();
	auto first_free_lane = 0;

	for (const auto& existing : clips_of<AnyClip>(*track))
		if (overlaps(existing, start, end))
			first_free_lane = std::max(first_free_lane, existing.lane + 1);

	std::vector<ClipId> added;

	for (auto& clip : clips) {
		clip.lane += first_free_lane;
		added.push_back(add(edit, track_id, clip));
	}

	for (const auto& clip : clips)
		if (clip.active)
			comp_lane(edit, project, track_id, clip.lane, clip.start, clip.end());

	compact_lanes(edit, project, track_id);
	return added;
}

template std::vector<ClipId> add_comp(Edit& edit, const Project& project, TrackId track_id, std::vector<Clip> clips);
template std::vector<ClipId> add_comp(Edit& edit, const Project& project, TrackId track_id, std::vector<MidiClip> clips);

void compact_lanes(Edit& edit, const Project& project, TrackId track_id)
{
	const auto* track = project.find_track(track_id);

	if (track != nullptr)
		with_clip_type(*track, [&]<typename AnyClip> { close_gaps<AnyClip>(edit, *track); });
}

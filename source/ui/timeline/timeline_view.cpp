#include "ui/timeline/timeline_view.h"

#include "core/automation/parameter_automation.h"
#include "core/drum_rack/sample_import.h"
#include "core/media/project_folders.h"
#include "core/project/takes.h"
#include "ui/theme.h"
#include "ui/timeline/clip_painter.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float PLAYHEAD_WIDTH = 1.5f;
	constexpr float HINT_FONT_SIZE = 14.0f;
	constexpr auto EMPTY_HINT = "No tracks yet. Press Ctrl+T or + Track to add one.";
	constexpr float DROP_LINE_WIDTH = 2.0f;
}

TimelineView::TimelineView(AppContext& context, const TimelineViewport& viewport) : context(context), viewport(viewport), layout{context, viewport}, mouse(context, layout)
{
}

double TimelineView::playhead_beat() const
{
	const auto rate = context.engine.sample_rate.load();
	return rate > 0.0 ? (double) context.engine.transport.position() / samples_per_beat(context.project.tempo, rate) : 0.0;
}

bool TimelineView::isInterestedInFileDrag(const juce::StringArray& files)
{
	if (context.recorder.is_recording())
		return false;

	return std::any_of(files.begin(), files.end(), [](const auto& path) { return is_importable_audio(juce::File(path)); });
}

ImportPlace TimelineView::import_place_at(int x, int y) const
{
	const auto index = layout.track_index_at(y);
	const auto& tracks = context.project.tracks;
	const auto spacing = samples_per_beat(context.project.tempo, layout.sample_rate());
	const auto snapped_beat = std::max(0.0, layout.snap(viewport.x_to_beat(x), juce::ModifierKeys::currentModifiers));

	ImportPlace place;
	place.start = spacing > 0.0 ? (std::int64_t) (snapped_beat * spacing) : 0;

	if (index >= 0 && index < (int) tracks.size())
		place.track = tracks[(size_t) index].id;

	return place;
}

void TimelineView::fileDragMove(const juce::StringArray&, int x, int y)
{
	drop_place = import_place_at(x, y);
	repaint();
}

void TimelineView::fileDragExit(const juce::StringArray&)
{
	drop_place.reset();
	repaint();
}

void TimelineView::filesDropped(const juce::StringArray& files, int x, int y)
{
	const auto place = import_place_at(x, y);
	drop_place.reset();
	repaint();

	if (const auto* track = place.track ? context.project.find_track(*place.track) : nullptr; track != nullptr && track->kind == TrackKind::drum_rack) {
		import_samples(context, track->id, files);
		return;
	}

	for (const auto& path : files)
		import_audio_file(context, juce::File(path), place);
}

void TimelineView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	paint_lanes(graphics);
	paint_grid(graphics);
	paint_loop_range(graphics);
	paint_clips(graphics);
	paint_pattern_clips(graphics);
	paint_midi_clips(graphics);
	paint_live_takes(graphics);
	paint_comp_gesture(graphics);
	paint_drop_place(graphics);
	paint_playhead(graphics);

	if (context.project.tracks.empty()) {
		graphics.setColour(theme::DIM_TEXT);
		graphics.setFont(juce::FontOptions(HINT_FONT_SIZE));
		graphics.drawText(EMPTY_HINT, getLocalBounds(), juce::Justification::centred);
	}
}

void TimelineView::paint_lanes(juce::Graphics& graphics)
{
	const auto tracks = shown_tracks(context.project);

	for (size_t position = 0; position < tracks.size(); ++position) {
		const auto& track = *tracks[position];
		const auto top = layout.track_top(position);
		const auto row = juce::Rectangle<int>(0, top, getWidth(), track_height(track));

		if (context.selection.contains(track.id)) {
			graphics.setColour(theme::LANE_SELECTED);
			graphics.fillRect(row.withHeight(TimelineViewport::TRACK_HEIGHT));
		}

		graphics.setColour(theme::TAKE_LANES);
		graphics.fillRect(row.withTrimmedTop(TimelineViewport::TRACK_HEIGHT));
		graphics.setColour(theme::GRID_BEAT);

		if (shows_lanes(track))
			for (int lane = 0; lane < lane_count(track); ++lane)
				graphics.drawHorizontalLine(layout.lane_top(position, lane), 0.0f, (float) getWidth());

		if (track.expanded)
			for (size_t lane = 0; lane <= shown_automation(track).size(); ++lane)
				graphics.drawHorizontalLine(layout.automation_top(position, lane), 0.0f, (float) getWidth());

		graphics.drawHorizontalLine(row.getBottom() - 1, 0.0f, (float) getWidth());
	}
}

void TimelineView::paint_grid(juce::Graphics& graphics)
{
	for (const auto& line : layout.visible_grid_lines(getWidth())) {
		graphics.setColour(line.is_bar ? theme::GRID_BAR : theme::GRID_BEAT);
		graphics.drawVerticalLine((int) std::round(viewport.beat_to_x(line.beat)), 0.0f, (float) getHeight());
	}
}

void TimelineView::paint_loop_range(juce::Graphics& graphics)
{
	const auto& loop = context.project.loop;

	if (loop.end <= loop.start)
		return;

	const auto start_x = layout.tick_to_x(loop.start);
	const auto end_x = layout.tick_to_x(loop.end);

	graphics.setColour(loop.enabled ? theme::LOOP_RANGE : theme::TIME_SELECTION);
	graphics.fillRect(juce::Rectangle<float>(start_x, 0.0f, end_x - start_x, (float) getHeight()));
}

void TimelineView::paint_drop_place(juce::Graphics& graphics)
{
	if (!drop_place)
		return;

	const auto y = drop_place->track ? layout.track_top((size_t) context.project.index_of(*drop_place->track)) : layout.tracks_bottom();

	graphics.setColour(theme::DROP_TARGET);
	graphics.fillRect(0, y, getWidth(), TimelineViewport::TRACK_HEIGHT);

	graphics.setColour(theme::ACCENT);
	graphics.fillRect((float) layout.sample_to_x(drop_place->start), (float) y, DROP_LINE_WIDTH, (float) TimelineViewport::TRACK_HEIGHT);
}

void TimelineView::paint_playhead(juce::Graphics& graphics)
{
	const auto x = (float) viewport.beat_to_x(playhead_beat());

	if (x < 0.0f || x > (float) getWidth())
		return;

	graphics.setColour(theme::ACCENT);
	graphics.fillRect(x, 0.0f, PLAYHEAD_WIDTH, (float) getHeight());
}

void TimelineView::paint_clips(juce::Graphics& graphics)
{
	if (layout.sample_rate() <= 0.0)
		return;

	const auto& tracks = context.project.tracks;

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].clips) {
			if (shows_lanes(tracks[index]))
				paint_take(graphics, tracks[index], clip, layout.lane_clip_area(index, clip.lane, clip.start, clip.length));

			if (!clip.active)
				continue;

			const auto& gesture = mouse.gesture();
			const auto moved = gesture && gesture->zone == ClipZone::body && context.selection.contains(clip.id);
			const auto start = moved ? clip.start + gesture->move.delta : clip.start;
			const auto row = moved ? (size_t) ((int) index + gesture->move.track_offset) : index;
			const auto area = layout.clip_area(row, start, clip.length);

			if (area.getRight() < 0.0f || area.getX() > (float) getWidth())
				continue;

			paint_clip(graphics, area, {media_display_name(clip.file), juce::Colour(tracks[index].colour), context.peaks.find(clip.file), clip.source_offset, clip.length, layout.sample_rate(), channel_count(tracks[index].channels), context.selection.contains(clip.id), false, clip.gain_db, clip.fade_in, clip.fade_out});
		}
}

void TimelineView::paint_pattern_clips(juce::Graphics& graphics)
{
	if (layout.sample_rate() <= 0.0)
		return;

	const auto& tracks = context.project.tracks;

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].pattern_clips) {
			const auto selected = context.selection.contains(clip.id);
			const auto area = layout.note_clip_area(index, clip.start + (selected ? moved_ticks() : 0), clip.length);

			if (area.getRight() < 0.0f || area.getX() > (float) getWidth())
				continue;

			ClipAppearance shown;
			shown.name = context.project.find_pattern(clip.pattern)->name;
			shown.colour = juce::Colour(tracks[index].colour);
			shown.length = clip.length;
			shown.notes = clip_notes(tracks[index], clip);
			shown.selected = selected;
			paint_clip(graphics, area, shown);
		}
}

void TimelineView::paint_midi_clips(juce::Graphics& graphics)
{
	if (layout.sample_rate() <= 0.0)
		return;

	const auto& tracks = context.project.tracks;
	const auto& gesture = mouse.gesture();
	const auto moved_rows = gesture ? gesture->move.track_offset : 0;

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].midi_clips) {
			if (shows_lanes(tracks[index]))
				paint_take(graphics, tracks[index], clip, layout.lane_clip_area(index, clip.lane, clip.start, clip.length));

			if (!clip.active)
				continue;

			const auto selected = context.selection.contains(clip.id);
			const auto row = selected ? (size_t) ((int) index + moved_rows) : index;
			const auto area = layout.note_clip_area(row, clip.start + (selected ? moved_ticks() : 0), clip.length);

			if (area.getRight() < 0.0f || area.getX() > (float) getWidth())
				continue;

			ClipAppearance shown;
			shown.name = tracks[index].name;
			shown.colour = juce::Colour(tracks[index].colour);
			shown.length = clip.length;
			shown.notes = clip_notes(clip);
			shown.selected = selected;
			shown.velocity_offset = clip.velocity_offset;
			paint_clip(graphics, area, shown);
		}
}

std::int64_t TimelineView::moved_ticks() const
{
	const auto& gesture = mouse.gesture();
	return gesture ? samples_to_ticks(gesture->move.delta, context.project.tempo, layout.sample_rate()) : 0;
}

void TimelineView::paint_take(juce::Graphics& graphics, const Track& track, const Clip& clip, juce::Rectangle<float> area)
{
	if (area.getRight() < 0.0f || area.getX() > (float) getWidth())
		return;

	const auto colour = clip.active ? juce::Colour(track.colour) : theme::INACTIVE_TAKE;
	paint_clip(graphics, area, {media_display_name(clip.file), colour, context.peaks.find(clip.file), clip.source_offset, clip.length, layout.sample_rate(), channel_count(track.channels), false, false, clip.gain_db, clip.fade_in, clip.fade_out});
}

void TimelineView::paint_take(juce::Graphics& graphics, const Track& track, const MidiClip& clip, juce::Rectangle<float> area)
{
	if (area.getRight() < 0.0f || area.getX() > (float) getWidth())
		return;

	ClipAppearance shown;
	shown.name = track.name;
	shown.colour = clip.active ? juce::Colour(track.colour) : theme::INACTIVE_TAKE;
	shown.length = clip.length;
	shown.notes = clip_notes(clip);
	shown.velocity_offset = clip.velocity_offset;
	paint_clip(graphics, area, shown);
}

void TimelineView::paint_comp_gesture(juce::Graphics& graphics)
{
	const auto& gesture = mouse.comp_gesture();

	if (!gesture || gesture->grab == gesture->current)
		return;

	const auto first = std::min(gesture->grab, gesture->current);
	const auto last = std::max(gesture->grab, gesture->current);

	graphics.setColour(theme::DROP_TARGET);
	graphics.fillRect(layout.lane_clip_area(gesture->track_index, gesture->lane, first, last - first));
}

void TimelineView::paint_live_takes(juce::Graphics& graphics)
{
	if (context.recorder.start_sample() == RecordingSession::NOT_STARTED || layout.sample_rate() <= 0.0)
		return;

	const auto device_rate = context.engine.sample_rate.load();
	const auto to_timeline = [&](std::int64_t samples) { return convert_samples(samples, device_rate, layout.sample_rate()); };
	const auto pass = context.recorder.live_range();
	const auto start = to_timeline(pass.start);
	const auto length = to_timeline(pass.length);

	for (const auto& take : context.recorder.live_takes())
		if (const auto index = context.project.index_of(take.track); index != Project::NOT_FOUND)
			paint_clip(graphics, layout.clip_area((size_t) index, start, length), {take.file.getFileNameWithoutExtension(), theme::RECORD, &take.peaks, to_timeline(pass.source_offset), length, layout.sample_rate(), channel_count(context.project.tracks[(size_t) index].channels), false, true});

	for (const auto& [track, clip] : context.recorder.live_midi_clips())
		if (const auto index = context.project.index_of(track); index != Project::NOT_FOUND) {
			ClipAppearance shown;
			shown.name = context.project.tracks[(size_t) index].name;
			shown.length = clip.length;
			shown.notes = clip_notes(clip);
			shown.recording = true;
			paint_clip(graphics, layout.note_clip_area((size_t) index, clip.start, clip.length), shown);
		}
}

void TimelineView::mouseDown(const juce::MouseEvent& event)
{
	mouse.down(event);
	repaint();
}

void TimelineView::mouseDrag(const juce::MouseEvent& event)
{
	mouse.drag(event);
	repaint();
}

void TimelineView::mouseUp(const juce::MouseEvent& event)
{
	mouse.up(event);
	setMouseCursor(mouse.cursor_at(event.getPosition()));
	repaint();
}

void TimelineView::mouseMove(const juce::MouseEvent& event)
{
	setMouseCursor(mouse.cursor_at(event.getPosition()));
}

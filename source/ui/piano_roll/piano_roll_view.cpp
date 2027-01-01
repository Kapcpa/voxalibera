#include "ui/piano_roll/piano_roll_view.h"

#include "core/project/note_slides.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int HEADER_HEIGHT = 32;
	constexpr int HEADER_MARGIN = 4;
	constexpr int NEW_CLIP_WIDTH = 96;
	constexpr int QUANTIZE_WIDTH = 80;
	constexpr int STRENGTH_WIDTH = 112;
	constexpr int SLIDE_WIDTH = 56;
	constexpr int BEND_WIDTH = 80;
	constexpr int BUTTON_GAP = 3;
	constexpr int GROUP_GAP = 8;
	constexpr double PERCENT = 100.0;
	constexpr double STRENGTH_STEP = 5.0;
	constexpr int STRENGTH_DRAG_SENSITIVITY = 150;
	constexpr int MIDDLE_PITCH = 60;
	constexpr double FIT_SHARE = 0.94;
	constexpr double MIN_FIT_PIXELS_PER_BEAT = 16.0;
	constexpr double MAX_FIT_PIXELS_PER_BEAT = 160.0;
	constexpr float HINT_FONT_SIZE = 14.0f;
	constexpr float LABEL_FONT_SIZE = 11.0f;
}

PianoRollView::PianoRollView(AppContext& context) : context(context), layout(context, viewport, shown_clip), ruler(context, viewport), keys(context, layout), grid(context, layout), velocities(context, layout)
{
	new_clip_button.setWantsKeyboardFocus(false);
	new_clip_button.onClick = [this] { this->context.notes.add_clip(find_track(), playhead_tick()); };
	quantize_button.setWantsKeyboardFocus(false);
	quantize_button.setTooltip("Move the selected notes, or all of them, to the grid (Q)");
	quantize_button.onClick = [this] { quantize(); };
	set_up_slides();
	set_up_strength();
	velocity_label.setFont(juce::FontOptions(LABEL_FONT_SIZE));
	velocity_label.setTooltip("How hard each note is hit. Drag across the bars to set them, with several notes selected they move together");
	velocities.on_point = [this](const std::vector<NoteId>& notes) {
		grid.point_at(notes);
		show_velocity();
	};

	for (auto* child : std::initializer_list<juce::Component*>{&title, &slide_button, &bend_range, &quantize_button, &strength, &new_clip_button, &ruler, &keys, &grid, &velocities, &velocity_label})
		addAndMakeVisible(child);
}

void PianoRollView::set_up_slides()
{
	slide_button.setWantsKeyboardFocus(false);
	slide_button.setColour(juce::TextButton::buttonOnColourId, theme::ACCENT);
	slide_button.setTooltip("Selected notes don't play, they pull the sounding note to their pitch (Shift+S)");
	slide_button.onClick = [this] { context.notes.toggle_slides(); };

	bend_range.setRange(1.0, Track::MAX_BEND_RANGE, 1.0);
	bend_range.setMouseDragSensitivity(STRENGTH_DRAG_SENSITIVITY);
	bend_range.setScrollWheelEnabled(false);
	bend_range.setDoubleClickReturnValue(true, Track::DEFAULT_BEND_RANGE);
	bend_range.setWantsKeyboardFocus(false);
	bend_range.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
	bend_range.setColour(juce::Slider::backgroundColourId, theme::WIDGET_BACKGROUND);
	bend_range.setTooltip("Semitones of pitch bend. Set the same range in the plugin");
	bend_range.textFromValueFunction = [](double value) { return juce::String::fromUTF8("Bend \xc2\xb1") + juce::String(juce::roundToInt(value)); };
	bend_range.valueFromTextFunction = [](const juce::String& text) { return text.retainCharacters("0123456789").getDoubleValue(); };
	bend_range.updateText();
	bend_range.onValueChange = [this] { context.notes.set_bend_range(find_track(), juce::roundToInt(bend_range.getValue())); };
}

void PianoRollView::show_slides()
{
	const auto* clip = layout.clip();
	const auto* track = layout.track();
	const auto& selected = context.selection.notes;
	const auto is_slide = [clip](const ClipNoteId& id) {
		const auto* note = clip->find_note(id.note);
		return note != nullptr && note->is_slide;
	};

	slide_button.setVisible(clip != nullptr);
	slide_button.setEnabled(!selected.empty());
	slide_button.setToggleState(clip != nullptr && !selected.empty() && std::ranges::all_of(selected, is_slide), juce::dontSendNotification);

	const auto slides = clip != nullptr ? note_slides(*clip) : std::vector<NoteSlide>{};
	const auto uses_wheel = track != nullptr && bends_by_wheel(*track) && !slides.empty();
	bend_range.setVisible(uses_wheel);

	if (!uses_wheel)
		return;

	const auto reaches_too_far = std::ranges::any_of(slides, [track](const NoteSlide& slide) { return std::abs(slide.to) > (float) track->bend_range; });
	bend_range.setValue(track->bend_range, juce::dontSendNotification);
	bend_range.setColour(juce::Slider::textBoxTextColourId, reaches_too_far ? theme::BYPASS : theme::TEXT);
}

void PianoRollView::show_velocity()
{
	velocity_label.setText(velocities.describe_pointed(), juce::dontSendNotification);
	velocity_label.setColour(juce::Label::textColourId, velocities.is_pointing() ? theme::TEXT : theme::DIM_TEXT);
}

void PianoRollView::set_up_strength()
{
	strength.setRange(0.0, PERCENT, STRENGTH_STEP);
	strength.setValue(PERCENT, juce::dontSendNotification);
	strength.setMouseDragSensitivity(STRENGTH_DRAG_SENSITIVITY);
	strength.setScrollWheelEnabled(false);
	strength.setDoubleClickReturnValue(true, PERCENT);
	strength.setWantsKeyboardFocus(false);
	strength.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
	strength.setColour(juce::Slider::backgroundColourId, theme::WIDGET_BACKGROUND);
	strength.textFromValueFunction = [](double value) { return "Strength " + juce::String(juce::roundToInt(value)) + " %"; };
	strength.valueFromTextFunction = [](const juce::String& text) { return text.retainCharacters("0123456789.").getDoubleValue(); };
	strength.updateText();
}

ClipId PianoRollView::find_clip() const
{
	const auto& project = context.project;

	for (const auto id : context.selection.clips)
		if (project.find_midi_clip(id) != nullptr)
			return id;

	if (const auto* shown = project.find_midi_clip(shown_clip); shown != nullptr && !shown->active)
		return playing_over(*shown);

	const auto selected = context.selection.tracks.empty() ? TrackId{} : context.selection.tracks.front();

	if (project.find_midi_clip(shown_clip) != nullptr && (selected == followed_track || !project.is_instrument_track(selected)))
		return shown_clip;

	if (!project.is_instrument_track(selected))
		return {};

	const auto& clips = project.find_track(selected)->midi_clips;
	const auto tick = playhead_tick();
	const auto under_playhead = std::ranges::find_if(clips, [tick](const MidiClip& clip) { return clip.active && tick >= clip.start && tick < clip.end(); });

	if (under_playhead != clips.end())
		return under_playhead->id;

	auto first = clips.end();

	for (auto clip = clips.begin(); clip != clips.end(); ++clip)
		if (clip->active && (first == clips.end() || clip->start < first->start))
			first = clip;

	return first == clips.end() ? ClipId{} : first->id;
}

ClipId PianoRollView::playing_over(const MidiClip& silent) const
{
	for (const auto& clip : context.project.find_track_of(silent.id)->midi_clips)
		if (clip.active && clip.start < silent.end() && silent.start < clip.end())
			return clip.id;

	return {};
}

TrackId PianoRollView::find_track() const
{
	if (const auto* track = layout.track())
		return track->id;

	const auto selected = std::ranges::find_if(context.selection.tracks, [this](TrackId id) { return context.project.is_instrument_track(id); });

	if (selected != context.selection.tracks.end())
		return *selected;

	const auto first = std::ranges::find(context.project.tracks, TrackKind::instrument, &Track::kind);
	return first == context.project.tracks.end() ? TrackId{} : first->id;
}

std::int64_t PianoRollView::playhead_tick() const
{
	return samples_to_ticks(context.engine.transport.position(), context.project.tempo, context.engine.sample_rate.load());
}

void PianoRollView::show_clip(ClipId id)
{
	followed_track = context.selection.tracks.empty() ? TrackId{} : context.selection.tracks.front();

	if (id == shown_clip)
		return;

	shown_clip = id;
	fits_clip = false;
}

void PianoRollView::fit_to_clip(const MidiClip& clip)
{
	const auto beats = (double) clip.length / TICKS_PER_BEAT;
	viewport.pixels_per_beat = std::clamp(grid.getWidth() * FIT_SHARE / beats, MIN_FIT_PIXELS_PER_BEAT, MAX_FIT_PIXELS_PER_BEAT);
	const auto margin = grid.getWidth() * (1.0 - FIT_SHARE) / 2.0 / viewport.pixels_per_beat;
	viewport.first_beat = std::max(0.0, (double) clip.start / TICKS_PER_BEAT - margin);

	auto middle = MIDDLE_PITCH;

	if (!clip.notes.empty()) {
		const auto [lowest, highest] = std::ranges::minmax(clip.notes, {}, &Note::pitch);
		middle = (lowest.pitch + highest.pitch) / 2;
	}

	viewport.scroll_y = (Note::MAX_PITCH - middle) * NoteLayout::ROW_HEIGHT - grid.getHeight() / 2;
	++viewport.revision;
	fits_clip = true;
}

void PianoRollView::follow_playhead()
{
	const auto* clip = layout.clip();
	const auto tick = playhead_tick();

	if (clip != nullptr && context.engine.transport.is_playing() && tick >= clip->start && tick < clip->end())
		viewport.follow_playhead((double) tick / TICKS_PER_BEAT, grid.getWidth(), true);
}

void PianoRollView::limit_scroll()
{
	viewport.scroll_y = std::clamp(viewport.scroll_y, 0, std::max(0, NoteLayout::ALL_ROWS_HEIGHT - grid.getHeight()));
}

void PianoRollView::update()
{
	if (!isVisible()) {
		shown_project_revision = -1;
		return;
	}

	if (context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision)
		show_clip(find_clip());

	if (const auto* clip = layout.clip(); clip != nullptr && !fits_clip && grid.getWidth() > 0)
		fit_to_clip(*clip);

	follow_playhead();
	limit_scroll();

	if (context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision || viewport.revision != shown_viewport_revision) {
		shown_project_revision = context.project.revision;
		shown_selection_revision = context.selection.revision;
		shown_viewport_revision = viewport.revision;
		refresh();
	}

	if (const auto position = context.engine.transport.position(); position != shown_position) {
		shown_position = position;
		grid.repaint();
	}
}

void PianoRollView::refresh()
{
	const auto has_clip = layout.clip() != nullptr;
	title.setText(describe_clip(), juce::dontSendNotification);
	new_clip_button.setEnabled(find_track().is_valid());

	for (auto* child : std::initializer_list<juce::Component*>{&quantize_button, &strength, &ruler, &keys, &grid, &velocities, &velocity_label})
		child->setVisible(has_clip);

	show_slides();
	show_velocity();
	repaint();
}

juce::String PianoRollView::describe_clip() const
{
	const auto* clip = layout.clip();
	const auto* track = context.project.find_track(find_track());

	if (track == nullptr)
		return "Piano Roll";

	if (clip == nullptr)
		return track->name;

	const auto bar = ticks_per_bar(context.project.tempo.signature);
	const auto first = clip->start / bar + 1;
	const auto last = (clip->end() - 1) / bar + 1;
	return track->name + (first == last ? ", bar " + juce::String(first) : ", bars " + juce::String(first) + "-" + juce::String(last));
}

void PianoRollView::nudge_selected(int grid_steps, int semitones)
{
	context.notes.nudge_selected(grid_steps * layout.time.grid_step(), semitones);
}

void PianoRollView::duplicate_selected()
{
	context.notes.duplicate_selected(layout.time.grid_step());
}

void PianoRollView::quantize()
{
	context.notes.quantize(clip(), layout.time.grid_step(), (float) (strength.getValue() / PERCENT));
}

void PianoRollView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::PANEL_BACKGROUND);

	if (layout.clip() != nullptr)
		return;

	graphics.setColour(theme::DIM_TEXT);
	graphics.setFont(juce::FontOptions(HINT_FONT_SIZE));
	graphics.drawText(find_track().is_valid() ? "Select a MIDI clip or add a new one" : "Add an instrument track first", getLocalBounds().withTrimmedTop(HEADER_HEIGHT), juce::Justification::centred, false);
}

void PianoRollView::resized()
{
	auto area = getLocalBounds();
	auto header = area.removeFromTop(HEADER_HEIGHT).reduced(HEADER_MARGIN);
	new_clip_button.setBounds(header.removeFromRight(NEW_CLIP_WIDTH));
	header.removeFromRight(GROUP_GAP);
	strength.setBounds(header.removeFromRight(STRENGTH_WIDTH));
	header.removeFromRight(BUTTON_GAP);
	quantize_button.setBounds(header.removeFromRight(QUANTIZE_WIDTH));
	header.removeFromRight(GROUP_GAP);
	slide_button.setBounds(header.removeFromRight(SLIDE_WIDTH));
	header.removeFromRight(BUTTON_GAP);
	bend_range.setBounds(header.removeFromRight(BEND_WIDTH));
	title.setBounds(header);
	ruler.setBounds(area.removeFromTop(RulerView::HEIGHT).withTrimmedLeft(PianoKeys::WIDTH));
	auto lane = area.removeFromBottom(VelocityLane::HEIGHT);
	velocity_label.setBounds(lane.removeFromLeft(PianoKeys::WIDTH));
	velocities.setBounds(lane);
	keys.setBounds(area.removeFromLeft(PianoKeys::WIDTH));
	grid.setBounds(area);
}

void PianoRollView::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
	viewport.follow_wheel(event, wheel, PianoKeys::WIDTH);
}

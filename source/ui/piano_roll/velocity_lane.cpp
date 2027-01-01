#include "ui/piano_roll/velocity_lane.h"

#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float STEM_WIDTH = 2.0f;
	constexpr float HEAD_SIZE = 7.0f;
	constexpr float UNTOUCHED_ALPHA = 0.3f;
	constexpr float POINTED_BRIGHTNESS = 0.5f;
	constexpr float GRAB_DISTANCE = 4.0f;
	constexpr float SAME_START_DISTANCE = 2.0f;
	constexpr float PAINT_STEP = 2.0f;
	constexpr float TOP_MARGIN = 6.0f;
	constexpr float HALF = 0.5f;
	constexpr float PERCENT = 100.0f;
	constexpr float OUTSIDE_ALPHA = 0.7f;
}

VelocityLane::VelocityLane(AppContext& context, const NoteLayout& layout) : context(context), layout(layout), audition(context)
{
}

float VelocityLane::bar_range() const
{
	return (float) getHeight() - TOP_MARGIN;
}

float VelocityLane::top_of(float velocity) const
{
	return (float) getHeight() - velocity * bar_range();
}

float VelocityLane::velocity_at(float y) const
{
	return std::clamp(((float) getHeight() - y) / bar_range(), NoteEditor::MIN_VELOCITY, 1.0f);
}

bool VelocityLane::is_selected(const Note& note) const
{
	return context.selection.contains(ClipNoteId{layout.clip_id, note.id});
}

bool VelocityLane::has_group() const
{
	const auto* clip = layout.clip();
	return clip != nullptr && std::ranges::count_if(clip->notes, [this](const Note& note) { return !note.is_slide && is_selected(note); }) > 1;
}

std::vector<const Note*> VelocityLane::notes_under(float x) const
{
	const auto* clip = layout.clip();
	std::vector<const Note*> found;

	if (clip == nullptr)
		return found;

	const auto takes_selected_only = has_group();
	const auto start_of = [&](const Note& note) { return layout.time.tick_to_x(clip->song_tick(note)); };
	auto last_start = 0.0f;

	for (const auto& note : clip->notes) {
		const auto start = start_of(note);

		if (note.is_slide || !clip->plays(note) || start > x + GRAB_DISTANCE || (takes_selected_only && !is_selected(note)))
			continue;

		if (!found.empty() && start > last_start + SAME_START_DISTANCE)
			found.clear();

		if (found.empty())
			last_start = start;

		found.push_back(&note);
	}

	if (std::ranges::any_of(found, [this](const Note* note) { return is_selected(*note); }))
		std::erase_if(found, [this](const Note* note) { return !is_selected(*note); });

	std::erase_if(found, [&](const Note* note) { return x > layout.area_of(*clip, *note).getRight() + GRAB_DISTANCE; });
	return found;
}

void VelocityLane::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(0, 0.0f, (float) getWidth());
	graphics.drawHorizontalLine((int) top_of(HALF), 0.0f, (float) getWidth());

	const auto* clip = layout.clip();
	const auto* track = layout.track();

	if (clip == nullptr || track == nullptr)
		return;

	for (const auto selected : {false, true})
		for (const auto& note : clip->notes)
			if (!note.is_slide && is_selected(note) == selected)
				paint_bar(graphics, *clip, *track, note);

	const auto area = getLocalBounds().toFloat();
	graphics.setColour(theme::TAKE_LANES.withAlpha(OUTSIDE_ALPHA));
	graphics.fillRect(area.withRight(std::clamp(layout.time.tick_to_x(clip->start), 0.0f, area.getRight())));
	graphics.fillRect(area.withLeft(std::clamp(layout.time.tick_to_x(clip->end()), 0.0f, area.getRight())));
}

void VelocityLane::paint_bar(juce::Graphics& graphics, const MidiClip& clip, const Track& track, const Note& note) const
{
	const auto x = layout.time.tick_to_x(clip.song_tick(note));
	const auto top = top_of(note.velocity);

	if (x < -HEAD_SIZE || x > (float) getWidth() + HEAD_SIZE)
		return;

	const auto is_pointed = std::ranges::find(pointed, note.id) != pointed.end();
	auto colour = is_selected(note) ? theme::TEXT : note_colour(track, note.velocity);

	if (is_pointed)
		colour = colour.brighter(POINTED_BRIGHTNESS);
	else if (has_group() && !is_selected(note))
		colour = colour.withMultipliedAlpha(UNTOUCHED_ALPHA);

	const auto stem = juce::Rectangle<float>(x, top, STEM_WIDTH, (float) getHeight() - top);
	graphics.setColour(colour);
	graphics.fillRect(stem);
	graphics.fillEllipse(juce::Rectangle<float>(HEAD_SIZE, HEAD_SIZE).withCentre({stem.getCentreX(), top}));
}

juce::String VelocityLane::describe_pointed() const
{
	const auto* clip = layout.clip();
	const auto* note = clip == nullptr || pointed.empty() ? nullptr : clip->find_note(pointed.front());

	if (note == nullptr)
		return "Velocity";

	const auto name = pointed.size() == 1 ? pitch_name(note->pitch) : juce::String((int) pointed.size()) + "x";
	return name + "  " + juce::String(juce::roundToInt(note->velocity * PERCENT)) + " %";
}

void VelocityLane::point_at(float x)
{
	std::vector<NoteId> found;

	for (const auto* note : notes_under(x))
		found.push_back(note->id);

	setMouseCursor(found.empty() ? juce::MouseCursor::NormalCursor : juce::MouseCursor::UpDownResizeCursor);

	if (found == pointed)
		return;

	pointed = std::move(found);
	repaint();

	if (on_point)
		on_point(pointed);

	if (gesture && gesture->kind == GestureKind::paint)
		play_pointed();
}

void VelocityLane::play_pointed()
{
	audition.release();

	const auto* clip = layout.clip();
	const auto* track = layout.track();
	const auto* note = clip == nullptr || pointed.empty() ? nullptr : clip->find_note(pointed.front());

	if (note != nullptr && track != nullptr && !context.engine.transport.is_playing())
		audition.press(track->id, note->pitch, note->velocity);
}

void VelocityLane::paint_to(juce::Point<float> position)
{
	const auto from = gesture->reached;
	const auto steps = std::max(1, (int) std::ceil(std::abs(position.x - from.x) / PAINT_STEP));
	auto& painted = gesture->painted;

	for (int step = 1; step <= steps; ++step) {
		const auto at = from + (position - from) * ((float) step / (float) steps);

		for (const auto* note : notes_under(at.x)) {
			const auto velocity = velocity_at(at.y);

			if (const auto known = std::ranges::find(painted, note->id, &NoteVelocity::note); known != painted.end())
				known->velocity = velocity;
			else
				painted.push_back({note->id, velocity});
		}
	}

	gesture->reached = position;
	context.notes.set_velocities(painted);
	point_at(position.x);
	repaint();
}

void VelocityLane::mouseDown(const juce::MouseEvent& event)
{
	gesture.reset();

	if (layout.clip() == nullptr || event.mods.isPopupMenu())
		return;

	if (!context.selection.contains(layout.clip_id))
		context.selection.select_only(layout.clip_id);

	if (has_group()) {
		gesture = LaneGesture{GestureKind::move_selected, event.position, {}};
		context.notes.begin_gesture();
		return;
	}

	gesture = LaneGesture{GestureKind::paint, event.position, {}};
	context.notes.begin_velocities(layout.clip_id);
	paint_to(event.position);
	play_pointed();
}

void VelocityLane::mouseDrag(const juce::MouseEvent& event)
{
	if (!gesture || !event.mouseWasDraggedSinceMouseDown())
		return;

	if (gesture->kind == GestureKind::paint) {
		paint_to(event.position);
		return;
	}

	context.notes.change_velocities(-(float) event.getDistanceFromDragStartY() / bar_range());
	repaint();
}

void VelocityLane::mouseUp(const juce::MouseEvent& event)
{
	audition.release();

	if (gesture && gesture->kind == GestureKind::move_selected && !event.mouseWasDraggedSinceMouseDown())
		context.selection.clear_notes();

	gesture.reset();
	point_at(event.position.x);
	repaint();
}

void VelocityLane::mouseMove(const juce::MouseEvent& event)
{
	point_at(event.position.x);
}

void VelocityLane::mouseExit(const juce::MouseEvent&)
{
	if (gesture || pointed.empty())
		return;

	pointed.clear();
	repaint();

	if (on_point)
		on_point(pointed);
}

#include "ui/piano_roll/velocity_lane.h"

#include "ui/theme.h"

#include <cmath>

namespace
{
	constexpr float BAR_WIDTH = 4.0f;
	constexpr float HEAD_SIZE = 7.0f;
	constexpr float GRAB_DISTANCE = 7.0f;
	constexpr float TOP_MARGIN = 6.0f;
	constexpr float SELECTED_BORDER = 1.5f;
	constexpr float OUTSIDE_ALPHA = 0.7f;
	constexpr float VALUE_WIDTH = 32.0f;
	constexpr float VALUE_HEIGHT = 14.0f;
	constexpr float VALUE_FONT_SIZE = 12.0f;
}

VelocityLane::VelocityLane(AppContext& context, const NoteLayout& layout) : context(context), layout(layout)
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

void VelocityLane::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(0, 0.0f, (float) getWidth());

	const auto* clip = layout.clip();
	const auto* track = layout.track();

	if (clip == nullptr || track == nullptr)
		return;

	const auto paint_bar = [&](const Note& note, bool is_selected) {
		const auto x = layout.time.tick_to_x(clip->song_tick(note));

		if (x < -HEAD_SIZE || x > (float) getWidth())
			return;

		const auto top = top_of(note.velocity);
		const auto bar = juce::Rectangle<float>(x, top, BAR_WIDTH, (float) getHeight() - top);
		const auto head = juce::Rectangle<float>(HEAD_SIZE, HEAD_SIZE).withCentre({bar.getCentreX(), top});
		graphics.setColour(note_colour(*track, note.velocity));
		graphics.fillRect(bar);
		graphics.fillEllipse(head);

		if (is_selected) {
			graphics.setColour(theme::TEXT);
			graphics.drawEllipse(head, SELECTED_BORDER);
		}
	};

	for (const auto is_selected : {false, true})
		for (const auto& note : clip->notes)
			if (context.selection.contains(ClipNoteId{clip->id, note.id}) == is_selected)
				paint_bar(note, is_selected);

	const auto area = getLocalBounds().toFloat();
	graphics.setColour(theme::TAKE_LANES.withAlpha(OUTSIDE_ALPHA));
	graphics.fillRect(area.withRight(std::clamp(layout.time.tick_to_x(clip->start), 0.0f, area.getRight())));
	graphics.fillRect(area.withLeft(std::clamp(layout.time.tick_to_x(clip->end()), 0.0f, area.getRight())));

	if (const auto* note = clip->find_note(grabbed)) {
		const auto value = juce::Rectangle<float>(layout.time.tick_to_x(clip->song_tick(*note)) + HEAD_SIZE, 1.0f, VALUE_WIDTH, VALUE_HEIGHT).constrainedWithin(area);
		graphics.setColour(theme::MENU_BACKGROUND);
		graphics.fillRect(value);
		graphics.setColour(theme::TEXT);
		graphics.setFont(juce::FontOptions(VALUE_FONT_SIZE));
		graphics.drawText(juce::String(juce::roundToInt(note->velocity * MidiClip::MAX_VELOCITY)), value, juce::Justification::centred, false);
	}
}

const Note* VelocityLane::note_at(juce::Point<float> position) const
{
	const auto* clip = layout.clip();
	const Note* found = nullptr;
	auto found_distance = GRAB_DISTANCE;
	auto found_is_selected = false;

	if (clip == nullptr)
		return nullptr;

	for (const auto& note : clip->notes) {
		const auto distance_x = std::abs(position.x - layout.time.tick_to_x(clip->song_tick(note)) - BAR_WIDTH / 2.0f);
		const auto distance_y = std::abs(position.y - top_of(note.velocity));
		const auto is_selected = context.selection.contains(ClipNoteId{clip->id, note.id});

		if (distance_x > GRAB_DISTANCE || (found_is_selected && !is_selected))
			continue;

		if (const auto distance = distance_x + distance_y; found == nullptr || (is_selected && !found_is_selected) || distance < found_distance) {
			found = &note;
			found_distance = distance;
			found_is_selected = is_selected;
		}
	}

	return found;
}

void VelocityLane::mouseDown(const juce::MouseEvent& event)
{
	const auto* note = layout.clip() != nullptr && !event.mods.isPopupMenu() ? note_at(event.position) : nullptr;

	if (note == nullptr) {
		if (!event.mods.isPopupMenu())
			context.selection.clear_notes();

		return;
	}

	if (!context.selection.contains(layout.clip_id))
		context.selection.select_only(layout.clip_id);

	const auto id = ClipNoteId{layout.clip_id, note->id};

	if (event.mods.isShiftDown()) {
		context.selection.toggle(id);
		return;
	}

	if (!context.selection.contains(id))
		context.selection.select_notes({id});

	context.notes.begin_gesture();
	grabbed = id.note;
	repaint();
}

void VelocityLane::mouseDrag(const juce::MouseEvent& event)
{
	if (grabbed.is_valid() && event.mouseWasDraggedSinceMouseDown())
		context.notes.change_velocities(-(float) event.getDistanceFromDragStartY() / bar_range());
}

void VelocityLane::mouseUp(const juce::MouseEvent&)
{
	grabbed = {};
	repaint();
}

void VelocityLane::mouseMove(const juce::MouseEvent& event)
{
	setMouseCursor(note_at(event.position) != nullptr ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

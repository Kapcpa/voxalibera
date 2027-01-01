#include "ui/piano_roll/piano_keys.h"

#include "core/editing/note_editor.h"
#include "ui/theme.h"

namespace
{
	constexpr int OCTAVE = 12;
	constexpr float BLACK_KEY_SHARE = 0.6f;
	constexpr float FONT_SIZE = 10.0f;
}

PianoKeys::PianoKeys(AppContext& context, const NoteLayout& layout) : layout(layout), audition(context)
{
}

void PianoKeys::show_hovered(std::optional<int> pitch)
{
	if (hovered == pitch)
		return;

	hovered = pitch;
	repaint();
}

void PianoKeys::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::FADER_CAP);
	graphics.setFont(juce::FontOptions(FONT_SIZE));

	const auto lowest = std::max(0, layout.pitch_at((float) getHeight()));
	const auto highest = std::min(Note::MAX_PITCH, layout.pitch_at(0.0f));

	for (const auto black : {false, true})
		for (int pitch = lowest - 1; pitch <= highest + 1; ++pitch)
			if (pitch >= 0 && pitch <= Note::MAX_PITCH && is_black_key(pitch) == black)
				paint_key(graphics, pitch);
}

juce::Rectangle<float> PianoKeys::area_of(int pitch) const
{
	constexpr auto HALF_ROW = (float) NoteLayout::ROW_HEIGHT / 2.0f;
	const auto row = juce::Rectangle<float>(0.0f, layout.top_of(pitch), (float) getWidth(), (float) NoteLayout::ROW_HEIGHT);

	if (is_black_key(pitch))
		return row.withWidth(row.getWidth() * BLACK_KEY_SHARE);

	const auto above = pitch < Note::MAX_PITCH && is_black_key(pitch + 1) ? HALF_ROW : 0.0f;
	const auto below = pitch > 0 && is_black_key(pitch - 1) ? HALF_ROW : 0.0f;
	return row.withTop(row.getY() - above).withBottom(row.getBottom() + below);
}

std::optional<int> PianoKeys::key_at(juce::Point<float> position) const
{
	const auto row = layout.pitch_at(position.y);

	for (const auto pitch : {row, row + 1, row - 1})
		if (pitch >= 0 && pitch <= Note::MAX_PITCH && area_of(pitch).contains(juce::jlimit(0.0f, (float) getWidth() - 1.0f, position.x), position.y))
			return pitch;

	return std::nullopt;
}

void PianoKeys::paint_key(juce::Graphics& graphics, int pitch) const
{
	const auto area = area_of(pitch);
	const auto is_black = is_black_key(pitch);
	const auto is_marked = audition.pitch() == pitch || hovered == pitch;

	graphics.setColour(is_marked ? theme::ACCENT : is_black ? theme::GROOVE
															: theme::FADER_CAP);
	graphics.fillRect(area);

	if (!is_black) {
		graphics.setColour(theme::FADER_CAP_LINE);
		graphics.fillRect(area.withTop(area.getBottom() - 1.0f));
	}

	if (pitch % OCTAVE != 0 && !is_marked)
		return;

	graphics.setColour(is_marked ? theme::ACCENT_TEXT : theme::WINDOW_BACKGROUND);
	graphics.drawText(pitch_name(pitch), is_black ? area : area.withTrimmedLeft(area.getWidth() * BLACK_KEY_SHARE), juce::Justification::centred, false);
}

void PianoKeys::mouseDown(const juce::MouseEvent& event)
{
	const auto pitch = key_at(event.position);

	if (const auto* track = layout.track(); track != nullptr && pitch && !event.mods.isPopupMenu())
		audition.press(track->id, *pitch, NoteEditor::NEW_VELOCITY);

	repaint();
}

void PianoKeys::mouseDrag(const juce::MouseEvent& event)
{
	mouseDown(event);
}

void PianoKeys::mouseUp(const juce::MouseEvent&)
{
	audition.release();
	repaint();
}

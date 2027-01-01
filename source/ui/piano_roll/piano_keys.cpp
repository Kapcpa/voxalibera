#include "ui/piano_roll/piano_keys.h"

#include "core/editing/note_editor.h"
#include "ui/theme.h"

namespace
{
	constexpr int OCTAVE = 12;
	constexpr int F_IN_OCTAVE = 5;
	constexpr float BLACK_KEY_SHARE = 0.6f;
	constexpr float FONT_SIZE = 10.0f;
	constexpr float NAME_PADDING = 4.0f;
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

	for (int pitch = lowest; pitch <= highest; ++pitch) {
		const auto row = juce::Rectangle<float>(0.0f, layout.top_of(pitch), (float) getWidth(), (float) NoteLayout::ROW_HEIGHT);
		const auto is_pressed = audition.pitch() == pitch;
		const auto is_marked = is_pressed || hovered == pitch;

		if (is_black_key(pitch)) {
			graphics.setColour(is_marked ? theme::ACCENT : theme::GROOVE);
			graphics.fillRect(row.withWidth(row.getWidth() * BLACK_KEY_SHARE));
			graphics.setColour(theme::FADER_CAP_LINE);
			graphics.fillRect(row.withTrimmedLeft(row.getWidth() * BLACK_KEY_SHARE).withSizeKeepingCentre(row.getWidth() * (1.0f - BLACK_KEY_SHARE), 1.0f));
		} else if (is_marked) {
			graphics.setColour(theme::ACCENT);
			graphics.fillRect(row);
		}

		if (pitch % OCTAVE == 0 || pitch % OCTAVE == F_IN_OCTAVE) {
			graphics.setColour(theme::FADER_CAP_LINE);
			graphics.fillRect(row.withTop(row.getBottom() - 1.0f));
		}

		if (pitch % OCTAVE == 0 || is_marked) {
			graphics.setColour(is_marked ? theme::ACCENT_TEXT : theme::WINDOW_BACKGROUND);
			graphics.drawText(pitch_name(pitch), row.reduced(NAME_PADDING, 0.0f), is_black_key(pitch) ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
		}
	}
}

void PianoKeys::mouseDown(const juce::MouseEvent& event)
{
	const auto pitch = layout.pitch_at(event.position.y);

	if (const auto* track = layout.track(); track != nullptr && !event.mods.isPopupMenu() && pitch >= 0 && pitch <= Note::MAX_PITCH)
		audition.press(track->id, pitch, NoteEditor::NEW_VELOCITY);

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

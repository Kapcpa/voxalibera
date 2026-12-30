#include "ui/drum_rack/pattern_clip_painter.h"

#include "ui/theme.h"
#include "ui/tracks/clip_painter.h"

#include <algorithm>

namespace
{
	constexpr int MIN_ROWS = 4;
	constexpr float CONTENT_MARGIN = 3.0f;
	constexpr float ROW_GAP = 1.0f;
	constexpr float NOTE_GAP = 1.0f;
	constexpr float MIN_NOTE_WIDTH = 2.0f;
	constexpr float QUIETEST_ALPHA = 0.35f;
	constexpr float REPEAT_LINE_ALPHA = 0.6f;
}

void paint_pattern_clip(juce::Graphics& graphics, juce::Rectangle<float> bounds, const Track& rack, const PatternClip& clip, bool selected)
{
	const auto pattern = std::ranges::find(rack.patterns, clip.pattern, &Pattern::id);

	if (pattern == rack.patterns.end() || pattern->length <= 0 || clip.length <= 0)
		return;

	const juce::Colour colour(rack.colour);
	const auto content = paint_clip_background(graphics, bounds, colour);
	const auto notes_area = content.reduced(0.0f, CONTENT_MARGIN);
	const auto row_height = notes_area.getHeight() / (float) std::max(MIN_ROWS, (int) rack.sounds.size());
	const auto pixels_per_tick = bounds.getWidth() / (float) clip.length;
	const auto x_of = [&](std::int64_t tick) { return bounds.getX() + (float) (tick - clip.start) * pixels_per_tick; };
	const auto visible = graphics.getClipBounds().toFloat();

	for (auto pass = clip.start - clip.offset; pass < clip.end(); pass += pattern->length) {
		if (x_of(pass + pattern->length) < visible.getX() || x_of(pass) > visible.getRight())
			continue;

		if (pass > clip.start) {
			graphics.setColour(colour.withAlpha(REPEAT_LINE_ALPHA));
			graphics.drawVerticalLine((int) x_of(pass), content.getY(), content.getBottom());
		}

		for (const auto& note : pattern->notes) {
			const auto tick = pass + note.position;
			const auto sound = std::ranges::find(rack.sounds, note.pitch, [](const Track& track) { return track.sample.pitch; });

			if (tick < clip.start || tick >= clip.end() || sound == rack.sounds.end())
				continue;

			const auto left = x_of(tick);
			const auto width = std::max(MIN_NOTE_WIDTH, x_of(std::min(tick + note.length, clip.end())) - left - NOTE_GAP);
			const auto top = notes_area.getY() + (float) (sound - rack.sounds.begin()) * row_height;
			graphics.setColour(colour.brighter().withAlpha(QUIETEST_ALPHA + (1.0f - QUIETEST_ALPHA) * note.velocity));
			graphics.fillRect(left, top, width, std::max(1.0f, row_height - ROW_GAP));
		}
	}

	paint_clip_frame(graphics, bounds, pattern->name, colour, selected);
}

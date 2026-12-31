#include "ui/drum_rack/pattern_bar.h"

#include "ui/theme.h"

#include <algorithm>
#include <array>

namespace
{
	constexpr int BUTTON_WIDTH = 28;
	constexpr int GAP = 3;
	constexpr int GROUP_GAP = 8;
	constexpr int LENGTH_WIDTH = 80;
	constexpr int SWING_WIDTH = 92;
	constexpr int LOOP_WIDTH = 52;
	constexpr int TRACK_BUTTON_WIDTH = 100;
	constexpr double PERCENT = 100.0;
	constexpr double SWING_STEP = 1.0;
	constexpr float SWING_RANGE = Pattern::MAX_SWING - Pattern::NO_SWING;
	constexpr int SWING_DRAG_SENSITIVITY = 150;
	constexpr std::array<int, 3> LENGTHS{1, 2, 4};
	constexpr int GRID_WIDTH = 72;
	constexpr int STEPS_WIDTH = 50;
	constexpr int VELOCITY_WIDTH = 62;
	constexpr int REPEAT_WIDTH = 56;

	struct StepGrid
	{
		GridDivision division = GridDivision::sixteenth;
		bool triplets = false;
	};

	constexpr std::array<StepGrid, 7> GRIDS{{
		{GridDivision::quarter, false},
		{GridDivision::eighth, false},
		{GridDivision::eighth, true},
		{GridDivision::sixteenth, false},
		{GridDivision::sixteenth, true},
		{GridDivision::thirty_second, false},
		{GridDivision::thirty_second, true},
	}};
}

PatternBar::PatternBar(AppContext& context) : context(context)
{
	set_up_buttons();
	set_up_modes();
	set_up_length();
	set_up_grid();
	set_up_swing();

	for (auto* child : std::initializer_list<juce::Component*>{&add_button, &remove_button, &steps_button, &velocity_button, &repeat_button, &length_box, &grid_box, &swing, &loop_button, &track_button}) {
		child->setWantsKeyboardFocus(false);
		addAndMakeVisible(child);
	}
}

void PatternBar::set_up_buttons()
{
	add_button.onClick = [this] {
		if (const auto added = context.patterns.add_pattern(rack, shown); added.is_valid())
			choose(added);
	};
	remove_button.onClick = [this] { remove_shown(); };
	loop_button.setColour(juce::TextButton::buttonOnColourId, theme::ACCENT);
	loop_button.onClick = [this] { toggle_loop(); };
	track_button.onClick = [this] { add_to_track(); };
}

void PatternBar::set_up_modes()
{
	for (auto* button : {&steps_button, &velocity_button, &repeat_button})
		button->setColour(juce::TextButton::buttonOnColourId, theme::ACCENT);

	steps_button.onClick = [this] { set_mode(StepMode::steps); };
	velocity_button.onClick = [this] { set_mode(StepMode::velocity); };
	repeat_button.onClick = [this] { set_mode(StepMode::repeat); };
	steps_button.setToggleState(true, juce::dontSendNotification);
}

void PatternBar::set_mode(StepMode chosen)
{
	mode = chosen;
	steps_button.setToggleState(mode == StepMode::steps, juce::dontSendNotification);
	velocity_button.setToggleState(mode == StepMode::velocity, juce::dontSendNotification);
	repeat_button.setToggleState(mode == StepMode::repeat, juce::dontSendNotification);

	if (on_mode_changed)
		on_mode_changed();
}

void PatternBar::set_up_grid()
{
	for (size_t index = 0; index < GRIDS.size(); ++index)
		grid_box.addItem(grid_division_name(GRIDS[index].division) + (GRIDS[index].triplets ? "T" : ""), (int) index + 1);

	grid_box.onChange = [this] {
		if (const auto chosen = grid_box.getSelectedId(); chosen > 0)
			context.steps.set_grid(shown, GRIDS[(size_t) chosen - 1].division, GRIDS[(size_t) chosen - 1].triplets);
	};
}

void PatternBar::show_grid(const Pattern* pattern)
{
	if (pattern == nullptr)
		return;

	const auto found = std::ranges::find_if(GRIDS, [&](const StepGrid& grid) { return grid.division == pattern->division && grid.triplets == pattern->triplets; });
	grid_box.setSelectedId(found == GRIDS.end() ? 0 : (int) (found - GRIDS.begin()) + 1, juce::dontSendNotification);
}

void PatternBar::set_up_length()
{
	for (const auto bars : LENGTHS)
		length_box.addItem(juce::String(bars) + (bars == 1 ? " bar" : " bars"), bars);

	length_box.onChange = [this] {
		if (const auto bars = length_box.getSelectedId(); bars > 0)
			context.steps.set_length(shown, bars * ticks_per_bar(context.project.tempo.signature));
	};
}

void PatternBar::set_up_swing()
{
	swing.setRange(0.0, PERCENT, SWING_STEP);
	swing.setMouseDragSensitivity(SWING_DRAG_SENSITIVITY);
	swing.setScrollWheelEnabled(false);
	swing.setDoubleClickReturnValue(true, 0.0);
	swing.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
	swing.setColour(juce::Slider::backgroundColourId, theme::WIDGET_BACKGROUND);
	swing.textFromValueFunction = [](double value) { return "Swing " + juce::String(juce::roundToInt(value)) + " %"; };
	swing.valueFromTextFunction = [](const juce::String& text) { return text.retainCharacters("0123456789.").getDoubleValue(); };
	swing.updateText();
	swing.onValueChange = [this] { context.steps.set_swing(shown, Pattern::NO_SWING + (float) (swing.getValue() / PERCENT) * SWING_RANGE); };
}

void PatternBar::show(const Track& shown_rack, PatternId current)
{
	rack = shown_rack.id;
	shown = current;
	order.clear();
	std::erase_if(buttons, [&](const auto& entry) { return std::ranges::find(shown_rack.patterns, entry.first, &Pattern::id) == shown_rack.patterns.end(); });

	for (const auto& pattern : shown_rack.patterns) {
		auto& button = buttons[pattern.id];
		order.push_back(pattern.id);

		if (button == nullptr) {
			button = std::make_unique<juce::TextButton>();
			button->setWantsKeyboardFocus(false);
			button->setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
			button->onClick = [this, id = pattern.id] {
				context.patterns.use_pattern(id);
				choose(id);
			};
			addAndMakeVisible(*button);
		}

		button->setButtonText(pattern.name);
		button->setColour(juce::TextButton::buttonOnColourId, juce::Colour(shown_rack.colour));
		button->setToggleState(pattern.id == current, juce::dontSendNotification);
	}

	const auto* pattern = std::as_const(context.project).find_pattern(current);
	remove_button.setEnabled(shown_rack.patterns.size() > 1);
	track_button.setEnabled(pattern != nullptr);
	length_box.setEnabled(pattern != nullptr);
	swing.setEnabled(pattern != nullptr);
	grid_box.setEnabled(pattern != nullptr);
	show_length(pattern);
	show_grid(pattern);
	show_loop();

	if (pattern != nullptr && !swing.isMouseButtonDown())
		swing.setValue((pattern->swing - Pattern::NO_SWING) / SWING_RANGE * PERCENT, juce::dontSendNotification);

	resized();
}

void PatternBar::show_length(const Pattern* pattern)
{
	if (pattern == nullptr)
		return;

	const auto bar = ticks_per_bar(context.project.tempo.signature);
	const auto is_offered = std::ranges::any_of(LENGTHS, [&](int bars) { return bars * bar == pattern->length; });

	if (is_offered)
		length_box.setSelectedId((int) (pattern->length / bar), juce::dontSendNotification);
	else
		length_box.setText(juce::String(pattern->length / step_length(*pattern, context.project.tempo.signature)) + " steps", juce::dontSendNotification);
}

void PatternBar::show_loop()
{
	const auto range = context.patterns.loop_range(shown, playhead_tick());
	const auto& loop = context.project.loop;
	loop_button.setEnabled(range.has_value() && !context.recorder.is_recording());
	loop_button.setToggleState(range && loop.enabled && loop.start == range->start && loop.end == range->end, juce::dontSendNotification);
}

void PatternBar::choose(PatternId id)
{
	context.selection.clear_steps();

	if (on_show)
		on_show(id);
}

void PatternBar::remove_shown()
{
	const auto removed = std::ranges::find(order, shown);

	if (removed == order.end() || order.size() < 2)
		return;

	const auto next = removed == order.begin() ? order[1] : *(removed - 1);
	context.patterns.remove_pattern(shown);
	choose(next);
}

std::int64_t PatternBar::playhead_tick() const
{
	return samples_to_ticks(context.engine.transport.position(), context.project.tempo, context.engine.sample_rate.load());
}

void PatternBar::add_to_track()
{
	if (!context.recorder.is_recording())
		context.patterns.add_to_track(shown, playhead_tick());
}

void PatternBar::toggle_loop()
{
	const auto tick = playhead_tick();
	const auto range = context.patterns.loop_range(shown, tick);

	if (!range || context.recorder.is_recording())
		return;

	if (loop_button.getToggleState()) {
		context.toggle_loop();
		return;
	}

	context.set_loop(*range);

	if (tick < range->start || tick >= range->end)
		context.locate_to_tick(range->start);
}

void PatternBar::resized()
{
	auto area = getLocalBounds();
	track_button.setBounds(area.removeFromRight(TRACK_BUTTON_WIDTH));
	area.removeFromRight(GAP);
	loop_button.setBounds(area.removeFromRight(LOOP_WIDTH));
	area.removeFromRight(GROUP_GAP);
	swing.setBounds(area.removeFromRight(SWING_WIDTH));
	area.removeFromRight(GAP);
	grid_box.setBounds(area.removeFromRight(GRID_WIDTH));
	area.removeFromRight(GAP);
	length_box.setBounds(area.removeFromRight(LENGTH_WIDTH));
	area.removeFromRight(GROUP_GAP);
	repeat_button.setBounds(area.removeFromRight(REPEAT_WIDTH));
	area.removeFromRight(GAP);
	velocity_button.setBounds(area.removeFromRight(VELOCITY_WIDTH));
	area.removeFromRight(GAP);
	steps_button.setBounds(area.removeFromRight(STEPS_WIDTH));
	area.removeFromRight(GROUP_GAP);

	const auto pattern_width = std::min(BUTTON_WIDTH, area.getWidth() / ((int) order.size() + 2) - GAP);

	for (const auto id : order) {
		buttons[id]->setBounds(area.removeFromLeft(pattern_width));
		area.removeFromLeft(GAP);
	}

	add_button.setBounds(area.removeFromLeft(pattern_width));
	area.removeFromLeft(GAP);
	remove_button.setBounds(area.removeFromLeft(pattern_width));
}

#include "ui/routing/route_column.h"

#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int ROW_GAP = 4;
	constexpr int SCROLL_BAR_WIDTH = 6;
}

RouteColumn::RouteColumn(AppContext& context) : context(context)
{
	setInterceptsMouseClicks(false, true);
	scroll_area.setInterceptsMouseClicks(false, true);
	list.setInterceptsMouseClicks(false, true);
	scroll_area.setViewedComponent(&list, false);
	scroll_area.setScrollBarsShown(true, false);
	scroll_area.setScrollBarThickness(SCROLL_BAR_WIDTH);
	scroll_area.on_scroll = [this] {
		if (on_scroll)
			on_scroll();
	};
	add_button.setWantsKeyboardFocus(false);
	add_button.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
	add_button.setColour(juce::TextButton::textColourOffId, theme::DIM_TEXT.brighter(0.5f));
	add_button.onClick = [this] {
		if (on_add)
			on_add(add_button);
	};
	list.addChildComponent(add_button);
	addAndMakeVisible(scroll_area);
}

void RouteColumn::show(const std::vector<RouteEntry>& entries, const juce::String& add_text)
{
	const auto can_add = add_text.isNotEmpty();
	const auto same_rows = std::ranges::equal(entries, rows, [](const RouteEntry& entry, const auto& row) { return entry.is_same_route(row->entry()); });
	const auto same_layout = same_rows && can_add == add_button.isVisible();
	add_button.setButtonText(add_text);
	add_button.setVisible(can_add);

	if (!same_rows)
		rebuild(entries);

	for (size_t index = 0; index < rows.size(); ++index)
		rows[index]->show(entries[index]);

	if (!same_layout)
		resized();
}

void RouteColumn::follow_automation()
{
	for (auto& row : rows)
		row->follow_automation();
}

void RouteColumn::rebuild(const std::vector<RouteEntry>& entries)
{
	rows.clear();

	for (const auto& entry : entries) {
		auto row = std::make_unique<RouteRow>(context, entry);
		row->on_choose = [this](juce::Component& target) {
			if (on_choose)
				on_choose(target);
		};
		list.addAndMakeVisible(*row);
		rows.push_back(std::move(row));
	}
}

std::vector<RouteColumn::Branch> RouteColumn::visible_branches() const
{
	std::vector<Branch> branches;

	for (const auto& row : rows) {
		const auto y = getLocalPoint(row.get(), row->getLocalBounds().toFloat().getCentre()).y;

		if (y >= 0.0f && y <= (float) getHeight())
			branches.push_back({y, row->entry().colour, row->entry().is_send});
	}

	return branches;
}

int RouteColumn::stack_height(int lines)
{
	return std::max(0, lines * (RouteRow::HEIGHT + ROW_GAP) - ROW_GAP);
}

void RouteColumn::resized()
{
	const auto row_count = (int) rows.size();
	const auto height = stack_height(row_count + (add_button.isVisible() ? 1 : 0));
	const auto scrolls = height > getHeight();
	const auto rows_centred_top = (getHeight() - stack_height(std::max(1, row_count))) / 2;
	const auto top = std::clamp(rows_centred_top, 0, std::max(0, getHeight() - height));
	scroll_area.setBounds(0, top, getWidth(), std::min(height, getHeight()));
	list.setSize(getWidth() - (scrolls ? SCROLL_BAR_WIDTH + ROW_GAP : 0), height);
	auto area = list.getLocalBounds();

	for (auto& row : rows) {
		row->setBounds(area.removeFromTop(RouteRow::HEIGHT));
		area.removeFromTop(ROW_GAP);
	}

	add_button.setBounds(area.removeFromTop(RouteRow::HEIGHT));
}

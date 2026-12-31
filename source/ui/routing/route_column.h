#pragma once

#include "ui/routing/route_row.h"

#include <memory>
#include <vector>

class RouteColumn : public juce::Component
{
public:
	struct Branch
	{
		float y = 0.0f;
		juce::Colour colour;
		bool is_send = false;
	};

	explicit RouteColumn(AppContext& context);

	void show(const std::vector<RouteEntry>& entries, const juce::String& add_text);
	void follow_automation();
	std::vector<Branch> visible_branches() const;
	void resized() override;

	std::function<void(juce::Component&)> on_add;
	std::function<void(juce::Component&)> on_choose;
	std::function<void()> on_scroll;

private:
	struct ScrollArea : juce::Viewport
	{
		void visibleAreaChanged(const juce::Rectangle<int>&) override
		{
			if (on_scroll)
				on_scroll();
		}

		std::function<void()> on_scroll;
	};

	static int stack_height(int lines);
	void rebuild(const std::vector<RouteEntry>& entries);

	AppContext& context;
	juce::Component list;
	std::vector<std::unique_ptr<RouteRow>> rows;
	juce::TextButton add_button;
	ScrollArea scroll_area;
};

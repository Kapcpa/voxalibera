#include "ui/widgets/panel_edge.h"

PanelEdge::PanelEdge()
{
	setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
}

void PanelEdge::mouseDown(const juce::MouseEvent&)
{
	height_before = panel_height();
}

void PanelEdge::mouseDrag(const juce::MouseEvent& event)
{
	on_resize(height_before - (event.getScreenY() - event.getMouseDownScreenY()));
}

void PanelEdge::mouseUp(const juce::MouseEvent&)
{
	on_resized();
}

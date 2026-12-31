#include "core/saving/automation_json.h"

#include "core/saving/project_json.h"

#include <algorithm>
#include <array>
#include <optional>

using namespace project_json;

namespace
{
	constexpr std::array<const char*, 4> PARAMETER_KINDS{"volume", "pan", "send", "effect"};

	juce::var write_curve(const AutomationCurve& curve)
	{
		juce::Array<juce::var> points;

		for (const auto& point : curve.points) {
			Object object = new juce::DynamicObject();
			object->setProperty("position", (juce::int64) point.position);
			object->setProperty("value", point.value);
			object->setProperty("bend", point.bend);
			points.add(object.get());
		}

		return points;
	}

	juce::var write_lane(const ParameterAddress& address)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("kind", PARAMETER_KINDS[(size_t) address.kind]);

		if (address.kind == ParameterAddress::Kind::send)
			object->setProperty("bus", address.bus.value);

		if (address.kind == ParameterAddress::Kind::effect) {
			object->setProperty("plugin", address.plugin.value);
			object->setProperty("parameter", address.parameter);
		}

		return object.get();
	}

	std::optional<ParameterAddress> read_lane(const juce::var& json, TrackId track)
	{
		const auto kind = std::ranges::find_if(PARAMETER_KINDS, [name = read(json, "kind", "").toString()](const char* known) { return name == known; });

		if (kind == PARAMETER_KINDS.end())
			return std::nullopt;

		switch ((ParameterAddress::Kind) (kind - PARAMETER_KINDS.begin())) {
			case ParameterAddress::Kind::volume:
				return ParameterAddress::volume_of(track);
			case ParameterAddress::Kind::pan:
				return ParameterAddress::pan_of(track);
			case ParameterAddress::Kind::send:
				return ParameterAddress::send_of(track, TrackId{(int) read(json, "bus", 0)});
			case ParameterAddress::Kind::effect:
				break;
		}

		return ParameterAddress::effect_of(PluginId{(int) read(json, "plugin", 0)}, read(json, "parameter", "").toString());
	}
}

void write_curve(juce::DynamicObject& object, const juce::String& key, const AutomationCurve& curve)
{
	if (!curve.is_empty())
		object.setProperty(key, write_curve(curve));
}

AutomationCurve read_curve(const juce::var& json)
{
	AutomationCurve curve;

	if (const auto* points = json.getArray())
		for (const auto& point : *points)
			curve.points.push_back({std::max<std::int64_t>(0, read_samples(point, "position")), (float) read(point, "value", 0.0), std::clamp((float) read(point, "bend", 0.0), -1.0f, 1.0f)});

	std::ranges::stable_sort(curve.points, {}, &AutomationPoint::position);
	return curve;
}

void write_lanes(juce::DynamicObject& object, const Track& track)
{
	object.setProperty("expanded", track.expanded);

	if (track.automation_lanes.empty())
		return;

	juce::Array<juce::var> lanes;

	for (const auto& address : track.automation_lanes)
		lanes.add(write_lane(address));

	object.setProperty("automation-lanes", lanes);
}

void read_lanes(const juce::var& json, Track& track)
{
	track.expanded = (bool) read(json, "expanded", false);

	if (const auto* lanes = read(json, "automation-lanes", juce::var()).getArray())
		for (const auto& lane : *lanes)
			if (const auto address = read_lane(lane, track.id); address && std::ranges::find(track.automation_lanes, *address) == track.automation_lanes.end())
				track.automation_lanes.push_back(*address);
}

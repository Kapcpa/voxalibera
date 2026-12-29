#include "engine/plugins/builtin/builtin_processor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
	constexpr auto FILES_KEY = "files";
	constexpr auto NOT_AUTOMATED = std::numeric_limits<float>::quiet_NaN();
}

BuiltinParameter::BuiltinParameter(BuiltinParameterInfo parameter_info) : info(std::move(parameter_info)), chosen(info.default_value), automated(NOT_AUTOMATED), range(info.minimum, info.maximum)
{
	if (info.centre)
		range.setSkewForCentre(*info.centre);
}

float BuiltinParameter::value() const
{
	const auto followed = automated.load(std::memory_order_relaxed);
	return std::isnan(followed) ? chosen_value() : followed;
}

float BuiltinParameter::value_at(float position) const
{
	return usable(range.convertFrom0to1(position));
}

juce::String BuiltinParameter::describe(float value) const
{
	if (is_choice())
		return info.choices[juce::roundToInt(value)];

	const auto number = info.decimals == 0 ? juce::String(juce::roundToInt(value)) : juce::String(value, info.decimals);
	return info.unit.isEmpty() ? number : number + " " + info.unit;
}

float BuiltinParameter::usable(float value) const
{
	const auto clamped = std::clamp(value, info.minimum, info.maximum);
	return is_choice() ? std::round(clamped) : clamped;
}

void BuiltinParameter::stop_following()
{
	automated.store(NOT_AUTOMATED, std::memory_order_relaxed);
}

void BuiltinParameter::store(float value)
{
	chosen.store(usable(value), std::memory_order_relaxed);
}

BuiltinParameter& BuiltinProcessor::add_parameter(BuiltinParameterInfo info)
{
	if (!info.choices.isEmpty()) {
		info.minimum = 0.0f;
		info.maximum = (float) (info.choices.size() - 1);
		info.decimals = 0;
	}

	return *parameter_list.emplace_back(std::make_unique<BuiltinParameter>(std::move(info)));
}

BuiltinFile& BuiltinProcessor::add_file(BuiltinFileInfo info)
{
	return *file_list.emplace_back(std::make_unique<BuiltinFile>(std::move(info)));
}

void BuiltinProcessor::set_parameter(BuiltinParameter& parameter, float value)
{
	parameter.store(value);
	mark_changed();
}

std::vector<PluginParameter> BuiltinProcessor::describe_parameters() const
{
	std::vector<PluginParameter> described;

	for (const auto& parameter : parameter_list)
		described.push_back({parameter->info.key, parameter->info.name});

	return described;
}

juce::String BuiltinProcessor::describe_value(int index, float position) const
{
	const auto& parameter = *parameter_list[(size_t) index];
	return parameter.describe(parameter.value_at(position));
}

float BuiltinProcessor::chosen_position(int index) const
{
	return parameter_list[(size_t) index]->chosen_position();
}

int BuiltinProcessor::parameter_index(const juce::String& key) const
{
	const auto found = std::ranges::find_if(parameter_list, [&](const auto& parameter) { return parameter->info.key == key; });
	return found == parameter_list.end() ? NO_PARAMETER : (int) (found - parameter_list.begin());
}

void BuiltinProcessor::follow_automation(std::span<const ParameterCurve> curves, std::int64_t position)
{
	if (curves.empty() && !following)
		return;

	for (size_t index = 0; index < parameter_list.size(); ++index) {
		const auto found = std::ranges::find(curves, (int) index, &ParameterCurve::parameter);

		if (found == curves.end())
			parameter_list[index]->stop_following();
		else
			parameter_list[index]->follow(found->curve.value_at(position));
	}

	following = !curves.empty();
}

void BuiltinProcessor::set_file(BuiltinFile& file, const juce::String& relative_path)
{
	file.relative_path = relative_path;
	file_changed(file);
	mark_changed();
}

juce::File BuiltinProcessor::resolve(const BuiltinFile& file) const
{
	if (file.relative_path.isEmpty() || media_folder == juce::File())
		return {};

	return media_folder.getChildFile(file.relative_path);
}

juce::MemoryBlock BuiltinProcessor::get_state() const
{
	auto* values = new juce::DynamicObject();

	for (const auto& parameter : parameter_list)
		values->setProperty(parameter->info.key, parameter->chosen_value());

	if (!file_list.empty()) {
		auto* paths = new juce::DynamicObject();

		for (const auto& file : file_list)
			paths->setProperty(file->info.key, file->relative_path);

		values->setProperty(FILES_KEY, juce::var(paths));
	}

	const auto text = juce::JSON::toString(juce::var(values), true);
	return {text.toRawUTF8(), text.getNumBytesAsUTF8()};
}

void BuiltinProcessor::set_state(const juce::MemoryBlock& state)
{
	const auto values = juce::JSON::parse(state.toString());

	for (const auto& parameter : parameter_list)
		if (const auto& value = values[juce::Identifier(parameter->info.key)]; !value.isVoid())
			parameter->store((float) value);

	const auto& paths = values[FILES_KEY];

	for (const auto& file : file_list) {
		file->relative_path = paths[juce::Identifier(file->info.key)].toString();
		file_changed(*file);
	}
}

juce::StringArray BuiltinProcessor::files_in_state(const juce::MemoryBlock& state)
{
	juce::StringArray found;

	if (const auto* paths = juce::JSON::parse(state.toString())[FILES_KEY].getDynamicObject())
		for (const auto& property : paths->getProperties())
			if (const auto path = property.value.toString(); path.isNotEmpty())
				found.add(path);

	return found;
}

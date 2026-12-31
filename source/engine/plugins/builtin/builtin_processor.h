#pragma once

#include "engine/playback/levels.h"
#include "engine/plugins/plugin_processor.h"

#include <atomic>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

struct BuiltinParameterInfo
{
	juce::String key;
	juce::String name;
	float minimum = 0.0f;
	float maximum = 1.0f;
	float default_value = 0.0f;
	juce::String unit = {};
	int decimals = 1;
	std::optional<float> centre = std::nullopt;
	juce::StringArray choices = {};
};

class BuiltinParameter
{
public:
	explicit BuiltinParameter(BuiltinParameterInfo info);

	float value() const;
	float chosen_value() const { return chosen.load(std::memory_order_relaxed); }
	float value_at(float position) const;
	float chosen_position() const { return range.convertTo0to1(chosen_value()); }
	bool is_automated() const { return !std::isnan(automated.load(std::memory_order_relaxed)); }
	juce::String describe(float value) const;
	bool is_choice() const { return !info.choices.isEmpty(); }

	const BuiltinParameterInfo info;

private:
	friend class BuiltinProcessor;

	void store(float value);
	void follow(float position) { automated.store(value_at(position), std::memory_order_relaxed); }
	void stop_following();
	float usable(float value) const;

	std::atomic<float> chosen;
	std::atomic<float> automated;
	juce::NormalisableRange<float> range;
};

struct BuiltinFileInfo
{
	juce::String key;
	juce::String name;
	juce::String empty_text;
};

class BuiltinFile
{
public:
	explicit BuiltinFile(BuiltinFileInfo info) : info(std::move(info)) {}

	const juce::String& path() const { return relative_path; }

	const BuiltinFileInfo info;

private:
	friend class BuiltinProcessor;

	juce::String relative_path;
};

class BuiltinProcessor : public PluginProcessor
{
public:
	const std::vector<std::unique_ptr<BuiltinParameter>>& parameters() const { return parameter_list; }
	void set_parameter(BuiltinParameter& parameter, float value);

	const std::vector<std::unique_ptr<BuiltinFile>>& files() const { return file_list; }
	void set_file(BuiltinFile& file, const juce::String& relative_path);
	juce::File resolve(const BuiltinFile& file) const;
	std::vector<PluginParameter> describe_parameters() const override;
	juce::String describe_value(int parameter, float position) const override;
	float chosen_position(int parameter) const override;
	int parameter_index(const juce::String& key) const override;
	void follow_automation(std::span<const ParameterCurve> curves, std::int64_t position) override;

	void use_media_folder(const juce::File& folder) { media_folder = folder; }

	virtual ReductionMeter* reduction_meter() { return nullptr; }

	juce::MemoryBlock get_state() const override;
	void set_state(const juce::MemoryBlock& state) override;

	static juce::StringArray files_in_state(const juce::MemoryBlock& state);

protected:
	BuiltinParameter& add_parameter(BuiltinParameterInfo info);
	BuiltinFile& add_file(BuiltinFileInfo info);
	virtual void file_changed(BuiltinFile&) {}

private:
	std::vector<std::unique_ptr<BuiltinParameter>> parameter_list;
	std::vector<std::unique_ptr<BuiltinFile>> file_list;
	juce::File media_folder;
	bool following = false;
};

#pragma once

#include "engine/dsp/filters.h"
#include "engine/plugins/builtin/builtin_processor.h"

#include <array>
#include <optional>

enum class EqShape
{
	off,
	bell,
	low_shelf,
	high_shelf,
	low_cut,
	high_cut
};

struct EqBand
{
	BuiltinParameter& shape_choice;
	BuiltinParameter& frequency;
	BuiltinParameter& gain;
	BuiltinParameter& q;

	EqShape shape() const { return (EqShape) juce::roundToInt(shape_choice.value()); }
	bool is_on() const { return shape() != EqShape::off; }
	bool has_gain() const { return shape() == EqShape::bell || shape() == EqShape::low_shelf || shape() == EqShape::high_shelf; }
};

class ParametricEq : public BuiltinProcessor
{
public:
	ParametricEq();

	void prepare(const PluginProcessContext& context) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;

	std::optional<size_t> add_band(float frequency, float gain_db);
	void set_shape(size_t band, EqShape shape);
	float band_response_db(size_t band, float frequency) const;

	const std::vector<EqBand>& bands() const { return band_list; }
	BuiltinParameter& output() const { return output_level; }

private:
	static constexpr size_t CHANNELS = 2;

	struct BandFilter
	{
		EqShape shape = EqShape::off;
		juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> frequency;
		juce::SmoothedValue<float> gain_db;
		juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> q;
		juce::SmoothedValue<float> amount;
		std::array<Svf, CHANNELS> filters;
	};

	void start(BandFilter& filter, const EqBand& band) const;
	void follow(BandFilter& filter, const EqBand& band) const;
	void update_filters(BandFilter& filter) const;
	void process_band(BandFilter& filter, juce::AudioBuffer<float>& buffer, int sample_count) const;

	std::vector<EqBand> band_list;
	std::vector<BandFilter> band_filters;
	BuiltinParameter& output_level;
	juce::SmoothedValue<float> output_gain;
	double sample_rate = 48000.0;
};

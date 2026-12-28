#include "engine/plugins/builtin/parametric_eq.h"

namespace
{
	constexpr int BANDS = 8;
	constexpr double SMOOTHING_SECONDS = 0.02;
	constexpr float BELL_Q = 1.0f;
	constexpr float FLAT_Q = 0.71f;
	const juce::StringArray SHAPE_CHOICES{"Off", "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut"};

	SvfCoefficients coefficients_for(EqShape shape, double sample_rate, float frequency, float q, float gain_db)
	{
		switch (shape) {
			case EqShape::low_shelf:
				return SvfCoefficients::make(FilterShape::low_shelf, sample_rate, frequency, q, gain_db);
			case EqShape::high_shelf:
				return SvfCoefficients::make(FilterShape::high_shelf, sample_rate, frequency, q, gain_db);
			case EqShape::low_cut:
				return SvfCoefficients::make(FilterShape::highpass, sample_rate, frequency, q);
			case EqShape::high_cut:
				return SvfCoefficients::make(FilterShape::lowpass, sample_rate, frequency, q);
			case EqShape::off:
			case EqShape::bell:
				break;
		}

		return SvfCoefficients::make(FilterShape::bell, sample_rate, frequency, q, gain_db);
	}
}

ParametricEq::ParametricEq() : band_filters(BANDS), output_level(add_parameter({.key = "output", .name = "Output", .minimum = -24.0f, .maximum = 24.0f, .unit = "dB"}))
{
	for (int number = 1; number <= BANDS; ++number) {
		const auto key = "band-" + juce::String(number) + "-";
		const auto name = "Band " + juce::String(number) + " ";
		auto& shape = add_parameter({.key = key + "shape", .name = name + "Shape", .choices = SHAPE_CHOICES});
		auto& frequency = add_parameter({.key = key + "frequency", .name = name + "Frequency", .minimum = 20.0f, .maximum = 20000.0f, .default_value = 1000.0f, .unit = "Hz", .decimals = 0, .centre = 640.0f});
		auto& gain = add_parameter({.key = key + "gain", .name = name + "Gain", .minimum = -18.0f, .maximum = 18.0f, .unit = "dB"});
		auto& q = add_parameter({.key = key + "q", .name = name + "Q", .minimum = 0.1f, .maximum = 18.0f, .default_value = BELL_Q, .decimals = 2, .centre = BELL_Q});
		band_list.push_back({shape, frequency, gain, q});
	}
}

std::optional<size_t> ParametricEq::add_band(float frequency, float gain_db)
{
	for (size_t index = 0; index < band_list.size(); ++index) {
		const auto& band = band_list[index];

		if (band.is_on())
			continue;

		set_parameter(band.frequency, frequency);
		set_parameter(band.gain, gain_db);
		set_shape(index, EqShape::bell);
		return index;
	}

	return std::nullopt;
}

void ParametricEq::set_shape(size_t index, EqShape shape)
{
	const auto& band = band_list[index];
	const auto was_bell = band.shape() == EqShape::bell;

	if (shape != EqShape::off && (!band.is_on() || was_bell != (shape == EqShape::bell)))
		set_parameter(band.q, shape == EqShape::bell ? BELL_Q : FLAT_Q);

	set_parameter(band.shape_choice, (float) shape);
}

float ParametricEq::band_response_db(size_t index, float frequency) const
{
	const auto& band = band_list[index];

	if (!band.is_on())
		return 0.0f;

	return coefficients_for(band.shape(), sample_rate, band.frequency.value(), band.q.value(), band.gain.value()).magnitude_db(sample_rate, frequency);
}

void ParametricEq::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	output_gain.reset(sample_rate, SMOOTHING_SECONDS);
	output_gain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(output_level.value()));

	for (size_t index = 0; index < band_list.size(); ++index) {
		auto& filter = band_filters[index];
		filter.frequency.reset(sample_rate, SMOOTHING_SECONDS);
		filter.gain_db.reset(sample_rate, SMOOTHING_SECONDS);
		filter.q.reset(sample_rate, SMOOTHING_SECONDS);
		filter.amount.reset(sample_rate, SMOOTHING_SECONDS);
		start(filter, band_list[index]);
		filter.amount.setCurrentAndTargetValue(band_list[index].is_on() ? 1.0f : 0.0f);
	}
}

void ParametricEq::start(BandFilter& filter, const EqBand& band) const
{
	filter.shape = band.shape();
	filter.frequency.setCurrentAndTargetValue(band.frequency.value());
	filter.gain_db.setCurrentAndTargetValue(band.gain.value());
	filter.q.setCurrentAndTargetValue(band.q.value());

	for (auto& channel : filter.filters)
		channel.reset();

	update_filters(filter);
}

void ParametricEq::follow(BandFilter& filter, const EqBand& band) const
{
	const auto wanted = band.shape();

	if (filter.shape != wanted && filter.amount.getCurrentValue() <= 0.0f)
		start(filter, band);

	if (filter.shape != wanted) {
		filter.amount.setTargetValue(0.0f);
		return;
	}

	filter.amount.setTargetValue(wanted == EqShape::off ? 0.0f : 1.0f);
	filter.frequency.setTargetValue(band.frequency.value());
	filter.gain_db.setTargetValue(band.gain.value());
	filter.q.setTargetValue(band.q.value());
}

void ParametricEq::update_filters(BandFilter& filter) const
{
	const auto coefficients = coefficients_for(filter.shape, sample_rate, filter.frequency.getCurrentValue(), filter.q.getCurrentValue(), filter.gain_db.getCurrentValue());

	for (auto& channel : filter.filters)
		channel.set(coefficients);
}

void ParametricEq::process_band(BandFilter& filter, juce::AudioBuffer<float>& buffer, int sample_count) const
{
	for (int index = 0; index < sample_count; ++index) {
		if (filter.frequency.isSmoothing() || filter.gain_db.isSmoothing() || filter.q.isSmoothing()) {
			filter.frequency.getNextValue();
			filter.gain_db.getNextValue();
			filter.q.getNextValue();
			update_filters(filter);
		}

		const auto amount = filter.amount.getNextValue();

		for (size_t channel = 0; channel < CHANNELS; ++channel) {
			auto& sample = buffer.getWritePointer((int) channel)[index];
			sample += amount * (filter.filters[channel].process(sample) - sample);
		}
	}
}

void ParametricEq::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&)
{
	for (size_t index = 0; index < band_list.size(); ++index) {
		auto& filter = band_filters[index];
		follow(filter, band_list[index]);

		if (filter.shape != EqShape::off)
			process_band(filter, buffer, sample_count);
	}

	output_gain.setTargetValue(juce::Decibels::decibelsToGain(output_level.value()));
	output_gain.applyGain(buffer, sample_count);
}

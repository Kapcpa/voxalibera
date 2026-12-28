#include "engine/dsp/fractional_delay.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace
{
	constexpr size_t INTERPOLATION_SAMPLES = 4;
}

void FractionalDelay::set_longest(float samples)
{
	const auto length = std::bit_ceil((size_t) std::ceil(samples) + INTERPOLATION_SAMPLES);
	history.assign(length, 0.0f);
	mask = length - 1;
	newest = 0;
}

void FractionalDelay::reset()
{
	std::ranges::fill(history, 0.0f);
}

void FractionalDelay::push(float input)
{
	newest = (newest + 1) & mask;
	history[newest] = input;
}

float FractionalDelay::read(float samples) const
{
	const auto whole = (size_t) samples;
	const auto fraction = samples - (float) whole;
	const auto to_next = fraction - 1.0f;
	const auto to_last = fraction - 2.0f;
	const auto to_previous = fraction + 1.0f;

	return -fraction * to_next * to_last / 6.0f * read_whole(whole - 1) + to_previous * to_next * to_last / 2.0f * read_whole(whole) - to_previous * fraction * to_last / 2.0f * read_whole(whole + 1) + to_previous * fraction * to_next / 6.0f * read_whole(whole + 2);
}

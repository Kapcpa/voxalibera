#include "engine/dsp/sliding_window.h"

void SlidingMinimum::prepare(size_t window_length)
{
	length = window_length;
	candidates.assign(length, {});
	oldest = 0;
	count = 0;
	now = 0;
}

float SlidingMinimum::process(float input)
{
	if (count > 0 && candidates[oldest].expires == now) {
		oldest = (oldest + 1) % length;
		--count;
	}

	while (count > 0 && candidates[(oldest + count - 1) % length].value >= input)
		--count;

	candidates[(oldest + count) % length] = {input, now + length};
	++count;
	++now;
	return candidates[oldest].value;
}

void SlidingAverage::prepare(size_t window_length, float initial)
{
	history.assign(window_length, initial);
	next = 0;
	sum = (double) initial * (double) window_length;
}

float SlidingAverage::process(float input)
{
	sum += (double) input - (double) history[next];
	history[next] = input;
	next = (next + 1) % history.size();
	return (float) (sum / (double) history.size());
}

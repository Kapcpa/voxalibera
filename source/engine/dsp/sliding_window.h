#pragma once

#include <cstddef>
#include <vector>

class SlidingMinimum
{
public:
	void prepare(size_t window_length);
	float process(float input);

private:
	struct Candidate
	{
		float value = 0.0f;
		size_t expires = 0;
	};

	std::vector<Candidate> candidates{1};
	size_t oldest = 0;
	size_t count = 0;
	size_t now = 0;
	size_t length = 1;
};

class SlidingAverage
{
public:
	void prepare(size_t window_length, float initial);
	float process(float input);

private:
	std::vector<float> history{0.0f};
	size_t next = 0;
	double sum = 0.0;
};

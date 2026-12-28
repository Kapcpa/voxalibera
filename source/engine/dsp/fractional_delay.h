#pragma once

#include <cstddef>
#include <vector>

class FractionalDelay
{
public:
	static constexpr float SHORTEST = 1.0f;

	void set_longest(float samples);
	void reset();

	void push(float input);
	float read(float samples) const;
	float read_whole(size_t samples) const { return history[(newest - samples) & mask]; }

private:
	std::vector<float> history{0.0f};
	size_t mask = 0;
	size_t newest = 0;
};

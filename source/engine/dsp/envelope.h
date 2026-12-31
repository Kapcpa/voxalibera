#pragma once

struct EnvelopeShape
{
	float attack_step = 1.0f;
	float decay_share = 1.0f;
	float sustain = 1.0f;
	float release_share = 1.0f;

	static EnvelopeShape make(float attack_seconds, float decay_seconds, float sustain, float release_seconds, double sample_rate);
};

class Envelope
{
public:
	void start() { stage = Stage::attack; }
	void release();
	void reset();

	bool is_active() const { return stage != Stage::idle; }
	bool is_releasing() const { return stage == Stage::release; }
	float next(const EnvelopeShape& shape);

private:
	enum class Stage
	{
		idle,
		attack,
		decay,
		release
	};

	Stage stage = Stage::idle;
	float level = 0.0f;
};

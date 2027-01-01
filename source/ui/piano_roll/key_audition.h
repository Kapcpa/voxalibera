#pragma once

#include "core/app_context.h"

#include <optional>

class KeyAudition
{
public:
	explicit KeyAudition(AppContext& context) : context(context) {}
	~KeyAudition() { release(); }

	void press(TrackId track, int pitch, float velocity)
	{
		if (pressed && pressed->track == track && pressed->pitch == pitch)
			return;

		release();
		pressed = Key{track, pitch};
		context.press_key(track, pitch, velocity);
	}

	void release()
	{
		if (pressed)
			context.release_key(pressed->track, pressed->pitch);

		pressed.reset();
	}

	std::optional<int> pitch() const { return pressed ? std::optional(pressed->pitch) : std::nullopt; }

private:
	struct Key
	{
		TrackId track;
		int pitch = 0;
	};

	AppContext& context;
	std::optional<Key> pressed;
};

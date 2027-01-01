#include "engine/playback/mix_renderer.h"

#include "engine/playback/levels.h"

#include <cmath>

namespace
{
	constexpr int LEFT = 0;
	constexpr int RIGHT = 1;
	constexpr float MONO_SUM_GAIN = 0.5f;

	constexpr int GAIN_STEP_SAMPLES = 64;
	constexpr size_t MIDI_BYTES_RESERVED = 65536;

	std::int64_t position_ahead(const Transport::Block& block, int latency)
	{
		return block.wraps_ahead() ? block.loop.wrap(block.start + latency) : block.start + latency;
	}

	std::int64_t heard_position(const Transport::Block& block, int offset)
	{
		return block.playing ? position_ahead(block, offset) : block.start;
	}

	PluginPlayhead playhead_ahead(const Transport::Block& block, int latency, const Tempo& tempo)
	{
		return {block.playing, block.recording, block.playing ? block.start + latency : block.start, tempo, block.wraps_ahead() ? block.loop : Transport::Loop{}};
	}

	float automated_level(const AutomationCurve& curve, std::int64_t position)
	{
		return curve.is_empty() ? 1.0f : fader_gain(fader_level(curve.value_at(position)));
	}

	StereoGains automated_gains(const TrackPlayback& track, std::int64_t position)
	{
		const auto volume = automated_level(track.volume, position);
		const auto pan = track.pan.is_empty() ? StereoGains{} : pan_gains(track.pan.value_at(position), track.channels);
		return {volume * pan.left, volume * pan.right};
	}

	GainSpan next_gain(RampedGain& ramp, float wanted, bool automated, int sample_count)
	{
		return automated ? ramp.follow(wanted) : ramp.glide_to(wanted, sample_count);
	}

	template <typename Step>
	void in_gain_steps(int sample_count, const Step& step)
	{
		for (int offset = 0; offset < sample_count; offset += GAIN_STEP_SAMPLES)
			step(offset, std::min(GAIN_STEP_SAMPLES, sample_count - offset));
	}
}

MixRenderer::MixRenderer()
{
	notes.ensureSize(MIDI_BYTES_RESERVED);
}

void MixRenderer::render(const EngineSnapshot& snapshot, Inputs inputs, float* const* outputs, int output_count, int sample_count, Transport::Block block, int buffer_offset)
{
	const auto just_stopped = was_playing && !block.playing;
	was_playing = block.playing;
	releases_keys = just_stopped || block.jumped;

	if (just_stopped && !snapshot.drums_ring_after_stop)
		cut_drums(snapshot);

	strike_auditions(snapshot);
	take_auditioned_keys();

	for (int offset = 0; offset < sample_count; offset += CHUNK_SAMPLES) {
		const auto chunk = std::min(CHUNK_SAMPLES, sample_count - offset);
		auto chunk_block = block;
		chunk_block.start = block.start + offset;
		chunk_block.length = chunk;

		render_chunk(snapshot, inputs, buffer_offset + offset, chunk, chunk_block);
		write_outputs(outputs, output_count, buffer_offset + offset, chunk);
		releases_keys = false;
		taken_key_count = 0;
		block.starts = false;
	}
}

void MixRenderer::cut_drums(const EngineSnapshot& snapshot)
{
	for (const auto& track : snapshot.tracks)
		if (track.drum_voices != nullptr)
			track.drum_voices->cut();
}

void MixRenderer::strike_auditions(const EngineSnapshot& snapshot)
{
	int sound = 0;

	while (auditions.pop(sound))
		for (const auto& track : snapshot.tracks)
			if (track.drum_voices != nullptr && track.sound == sound)
				track.drum_voices->strike(track.audition);
}

void MixRenderer::take_auditioned_keys()
{
	while (taken_key_count < taken_keys.size() && auditioned_keys.pop(taken_keys[taken_key_count]))
		++taken_key_count;
}

void MixRenderer::play_auditioned_keys(const TrackPlayback& track)
{
	for (const auto& key : std::span(taken_keys).first(taken_key_count)) {
		if (track.instrument_track == 0 || key.track != track.instrument_track)
			continue;

		const auto message = key.velocity > 0 ? juce::MidiMessage::noteOn(1, key.pitch, (juce::uint8) key.velocity) : juce::MidiMessage::noteOff(1, key.pitch);
		notes.addEvent(message, 0);
		track.keys->auditioned.follow({message.getRawData(), (size_t) message.getRawDataSize()});
	}
}

void MixRenderer::render_chunk(const EngineSnapshot& snapshot, Inputs inputs, int offset, int sample_count, Transport::Block block)
{
	master_buffer.clear(0, sample_count);

	for (const auto& bus : snapshot.buses)
		bus.input->clear(0, sample_count);

	for (const auto& track : snapshot.tracks)
		render_track(track, inputs, offset, sample_count, block, snapshot);

	for (const auto& bus : snapshot.buses)
		render_bus(bus, sample_count, block, snapshot);

	process_master(snapshot, sample_count, block);
	apply_master_fader(snapshot, sample_count, block);
	master_meter.measure(master_buffer.getArrayOfReadPointers(), master_buffer.getNumChannels(), sample_count);
}

void MixRenderer::process_master(const EngineSnapshot& snapshot, int sample_count, Transport::Block block)
{
	if (snapshot.master_plugins == nullptr)
		return;

	snapshot.master_plugins->process(master_buffer, sample_count, playhead_ahead(block, snapshot.master_latency(), snapshot.tempo), snapshot.master_effects);
}

void MixRenderer::apply_master_fader(const EngineSnapshot& snapshot, int sample_count, Transport::Block block)
{
	in_gain_steps(sample_count, [&](int offset, int count) {
		const auto gain = next_gain(*snapshot.master_ramp, snapshot.master_gain * automated_level(snapshot.master_volume, heard_position(block, offset + count)), !snapshot.master_volume.is_empty(), count);
		master_buffer.applyGainRamp(offset, count, gain.from, gain.to);
	});
}

void MixRenderer::render_track(const TrackPlayback& track, Inputs inputs, int offset, int sample_count, Transport::Block block, const EngineSnapshot& snapshot)
{
	const auto source_position = position_ahead(block, track.total_latency() + snapshot.master_latency());
	const auto before_loop_end = block.wraps_ahead() && source_position < block.loop.end ? (int) std::min<std::int64_t>(sample_count, block.loop.end - source_position) : sample_count;

	track_buffer.clear(0, sample_count);

	if (block.playing) {
		add_sources(track, source_position, before_loop_end, 0);

		if (before_loop_end < sample_count)
			add_sources(track, block.loop.start, sample_count - before_loop_end, before_loop_end);
	} else if (track.drum_voices != nullptr) {
		track.drum_voices->ring(track_buffer, 0, sample_count);
	}

	if (track.monitors_input)
		add_input(track, inputs, offset, sample_count);

	if (track.channels == 1)
		track_buffer.copyFrom(RIGHT, 0, track_buffer, LEFT, 0, sample_count);

	collect_notes(track, inputs, offset, sample_count, block, source_position, before_loop_end);
	process_and_route(track, sample_count, block, snapshot, &notes);
}

void MixRenderer::collect_notes(const TrackPlayback& track, Inputs inputs, int offset, int sample_count, Transport::Block block, std::int64_t source_position, int before_loop_end)
{
	auto& keys = *track.keys;
	notes.clear();

	if (!block.playing || releases_keys || keys.chain != track.plugins.get())
		keys.played.release_into(notes, 0);

	if (releases_keys || keys.source != track.midi_source || keys.chain != track.plugins.get())
		keys.held.release_into(notes, 0);

	if (releases_keys || keys.chain != track.plugins.get())
		keys.auditioned.release_into(notes, 0);

	keys.source = track.midi_source;
	keys.chain = track.plugins.get();

	if (block.playing)
		play_notes(track, sample_count, block, source_position, before_loop_end);

	play_auditioned_keys(track);

	for (const auto& event : inputs.midi) {
		const auto sample = event.sample - offset;

		if (sample < 0 || sample >= sample_count || !event.reaches(track.midi_source))
			continue;

		if (event.releases_keys()) {
			keys.held.release_into(notes, sample);
			continue;
		}

		notes.addEvent(event.bytes.data(), (int) event.size, sample);
		keys.held.follow(event.message());
	}
}

void MixRenderer::play_notes(const TrackPlayback& track, int sample_count, Transport::Block block, std::int64_t source_position, int before_loop_end)
{
	auto& played = track.keys->played;
	const auto play = [&](std::int64_t position, int count, int sample, std::int64_t late_from) {
		played.turn_wheel(track.bends, position, count, notes, sample);
		played.play(track.notes, position, count, notes, sample, late_from);
		played.bend_voices(track.bends, position, count, notes, sample);
	};

	play(source_position, before_loop_end, 0, block.starts ? block.start : source_position);

	if (before_loop_end < sample_count)
		play(block.loop.start, sample_count - before_loop_end, before_loop_end, block.loop.start);
}

void MixRenderer::add_sources(const TrackPlayback& track, std::int64_t position, int sample_count, int destination)
{
	add_clips(track, position, sample_count, destination);

	if (track.drum_voices != nullptr)
		track.drum_voices->render(track.drum_events, position, track_buffer, destination, sample_count);
}

void MixRenderer::render_bus(const BusPlayback& bus, int sample_count, Transport::Block block, const EngineSnapshot& snapshot)
{
	for (const auto channel : {LEFT, RIGHT})
		track_buffer.copyFrom(channel, 0, *bus.input, channel, 0, sample_count);

	process_and_route(bus.track, sample_count, block, snapshot);
}

void MixRenderer::process_and_route(const TrackPlayback& track, int sample_count, Transport::Block block, const EngineSnapshot& snapshot, const juce::MidiBuffer* events)
{
	if (track.plugins != nullptr)
		track.plugins->process(track_buffer, sample_count, playhead_ahead(block, track.total_latency() + snapshot.master_latency(), snapshot.tempo), track.effects, events);

	add_to_routes(track, true, sample_count, block, snapshot);
	apply_fader(track, sample_count, block, track.latency_after + snapshot.master_latency());

	if (track.meter != NO_METER && track.meter < (int) MAX_TRACK_METERS)
		track_meters[(size_t) track.meter].measure(track_buffer.getArrayOfReadPointers(), track_buffer.getNumChannels(), sample_count);

	add_to_routes(track, false, sample_count, block, snapshot);
}

void MixRenderer::apply_fader(const TrackPlayback& track, int sample_count, Transport::Block block, int latency)
{
	const auto fader = track.audible ? track.gains : StereoGains{0.0f, 0.0f};
	const auto is_automated = !track.volume.is_empty() || !track.pan.is_empty();

	in_gain_steps(sample_count, [&](int offset, int count) {
		const auto automated = automated_gains(track, heard_position(block, latency + offset + count));
		const auto left = next_gain(track.ramp->left, fader.left * automated.left, is_automated, count);
		const auto right = next_gain(track.ramp->right, fader.right * automated.right, is_automated, count);
		track_buffer.applyGainRamp(LEFT, offset, count, left.from, left.to);
		track_buffer.applyGainRamp(RIGHT, offset, count, right.from, right.to);
	});
}

void MixRenderer::add_to_routes(const TrackPlayback& track, bool pre_fader, int sample_count, Transport::Block block, const EngineSnapshot& snapshot)
{
	for (const auto& route : track.routes)
		if (route.pre_fader == pre_fader)
			add_to_route(route, sample_count, block, track.latency_after + snapshot.master_latency(), snapshot);
}

void MixRenderer::add_to_route(const RoutePlayback& route, int sample_count, Transport::Block block, int latency, const EngineSnapshot& snapshot)
{
	auto& destination = route.bus == RoutePlayback::TO_MASTER ? master_buffer : *snapshot.buses[(size_t) route.bus].input;

	in_gain_steps(sample_count, [&](int offset, int count) {
		const auto gain = next_gain(*route.ramp, route.gain * automated_level(route.level, heard_position(block, latency + offset + count)), !route.level.is_empty(), count);

		for (const auto channel : {LEFT, RIGHT}) {
			const auto* source = track_buffer.getReadPointer(channel, offset);

			if (route.delay != nullptr)
				route_buffer.copyFromWithRamp(channel, offset, source, count, gain.from, gain.to);
			else
				destination.addFromWithRamp(channel, offset, source, count, gain.from, gain.to);
		}
	});

	if (route.delay != nullptr)
		route.delay->add_to(destination, route_buffer, sample_count);
}

void MixRenderer::add_clips(const TrackPlayback& track, std::int64_t position, int sample_count, int destination)
{
	for (const auto& clip : track.clips)
		add_clip(track, clip, position, sample_count, destination);
}

void MixRenderer::add_clip(const TrackPlayback& track, const ClipPlayback& clip, std::int64_t position, int sample_count, int first_destination)
{
	const auto from = std::max(position, clip.start);
	const auto to = std::min(position + sample_count, clip.start + clip.length);

	if (from >= to)
		return;

	const auto destination = first_destination + (int) (from - position);
	const auto count = (int) (to - from);
	const auto file_channels = clip.file->channels();
	read_clip(clip, from, count, destination);
	apply_fades(clip, from, count, destination);

	if (file_channels == 1) {
		track_buffer.addFrom(LEFT, destination, clip_buffer, LEFT, destination, count, clip.gain);

		if (track.channels == 2)
			track_buffer.addFrom(RIGHT, destination, clip_buffer, LEFT, destination, count, clip.gain);

		return;
	}

	if (track.channels == 1) {
		track_buffer.addFrom(LEFT, destination, clip_buffer, LEFT, destination, count, clip.gain * MONO_SUM_GAIN);
		track_buffer.addFrom(LEFT, destination, clip_buffer, RIGHT, destination, count, clip.gain * MONO_SUM_GAIN);
		return;
	}

	track_buffer.addFrom(LEFT, destination, clip_buffer, LEFT, destination, count, clip.gain);
	track_buffer.addFrom(RIGHT, destination, clip_buffer, RIGHT, destination, count, clip.gain);
}

void MixRenderer::read_clip(const ClipPlayback& clip, std::int64_t from, int count, int destination)
{
	if (clip.resampler != nullptr) {
		read_resampled(clip, from, count, destination);
		return;
	}

	float* const targets[]{clip_buffer.getWritePointer(LEFT, destination), clip_buffer.getWritePointer(RIGHT, destination)};
	clip.file->read(targets, std::llround(clip.file_position(from)), count);
}

void MixRenderer::read_resampled(const ClipPlayback& clip, std::int64_t from, int count, int destination)
{
	const auto first = clip.file_position(from);
	const auto last = clip.file_position(from + count - 1);
	const auto half_taps = clip.resampler->half_taps();
	const auto lowest = (std::int64_t) std::floor(first) - half_taps + 1;
	const auto highest = (std::int64_t) std::floor(last) + half_taps;
	const auto needed = (int) std::min<std::int64_t>(highest - lowest + 1, RESAMPLE_SAMPLES);
	const auto readable_from = std::max<std::int64_t>(lowest, 0);
	const auto readable_to = std::min<std::int64_t>(lowest + needed, clip.file->length());

	resample_buffer.clear(0, needed);

	if (readable_from < readable_to) {
		const auto skip = (int) (readable_from - lowest);
		float* const targets[]{resample_buffer.getWritePointer(LEFT, skip), resample_buffer.getWritePointer(RIGHT, skip)};
		clip.file->read(targets, readable_from, (int) (readable_to - readable_from));
	}

	for (int channel = 0; channel < std::min(clip.file->channels(), 2); ++channel)
		clip.resampler->render(resample_buffer.getReadPointer(channel), first - (double) lowest, count, clip_buffer.getWritePointer(channel, destination));
}

void MixRenderer::add_input(const TrackPlayback& track, Inputs inputs, int offset, int sample_count)
{
	for (int channel = 0; channel < track.channels; ++channel) {
		const auto input = track.first_input + channel;

		if (input >= 0 && input < inputs.count)
			track_buffer.addFrom(channel, 0, inputs.channels[input] + offset, sample_count);
	}
}

void MixRenderer::write_outputs(float* const* outputs, int output_count, int offset, int sample_count)
{
	for (int channel = 0; channel < output_count; ++channel) {
		auto* output = outputs[channel] + offset;

		if (output_count == 1) {
			juce::FloatVectorOperations::copyWithMultiply(output, master_buffer.getReadPointer(LEFT), MONO_SUM_GAIN, sample_count);
			juce::FloatVectorOperations::addWithMultiply(output, master_buffer.getReadPointer(RIGHT), MONO_SUM_GAIN, sample_count);
		} else if (channel < master_buffer.getNumChannels()) {
			juce::FloatVectorOperations::copy(output, master_buffer.getReadPointer(channel), sample_count);
		} else {
			juce::FloatVectorOperations::clear(output, sample_count);
		}
	}
}

void MixRenderer::apply_fades(const ClipPlayback& clip, std::int64_t from, int count, int destination)
{
	const auto end = clip.start + clip.length;

	if (from >= clip.start + clip.fade_in && from + count <= end - clip.fade_out)
		return;

	const auto channels = std::min(clip.file->channels(), clip_buffer.getNumChannels());
	const auto samples = clip_buffer.getArrayOfWritePointers();

	for (auto position = from; position < from + count; ++position) {
		const auto gain = clip_fade_gain(position - clip.start, clip.length, clip.fade_in, clip.fade_out);

		for (int channel = 0; channel < channels; ++channel)
			samples[channel][destination + (position - from)] *= gain;
	}
}

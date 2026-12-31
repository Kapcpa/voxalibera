#include "core/drum_rack/kit_panning.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <ranges>

namespace
{
	constexpr float HAT_PAN = -0.6f;
	constexpr float HIGHEST_TOM_PAN = -0.5f;
	constexpr float LOWEST_TOM_PAN = 0.6f;
	constexpr float CRASH_PAN = -0.75f;
	constexpr float RIDE_PAN = 0.7f;
	constexpr float WIDEST_UNKNOWN_PAN = 0.7f;
	constexpr double CENTERED_BELOW_HZ = 200.0;
	constexpr double WIDEST_ABOVE_HZ = 8000.0;
	constexpr double LOWEST_PITCH_HZ = 40.0;
	constexpr double HIGHEST_PITCH_HZ = 500.0;
	constexpr int SPECTRUM_ORDER = 15;
	constexpr int SPECTRUM_SIZE = 1 << SPECTRUM_ORDER;
	constexpr int SHORTEST_STEM = 4;

	struct PieceWords
	{
		KitPiece piece;
		juce::StringArray words;
	};

	const std::vector<PieceWords>& piece_words()
	{
		static const std::vector<PieceWords> words{
			{KitPiece::hat, {"hat", "hats", "hihat", "openhat", "closedhat", "hh", "hhc", "hho", "chh", "ohh", "oh", "ch"}},
			{KitPiece::tom, {"tom", "toms", "lt", "mt", "ht"}},
			{KitPiece::ride, {"ride", "rides", "bell", "ridebell"}},
			{KitPiece::crash, {"crash", "cymbal", "splash", "china", "cy"}},
			{KitPiece::middle, {"kick", "bd", "bass", "sub", "snare", "sn", "sd", "rim", "rs", "rimshot", "sidestick", "clap", "cp"}},
		};
		return words;
	}

	juce::StringArray words_of(const juce::String& name)
	{
		juce::StringArray words;
		juce::String word;
		juce::juce_wchar previous = 0;

		for (auto letter = name.getCharPointer(); !letter.isEmpty(); ++letter) {
			const auto starts_word = juce::CharacterFunctions::isUpperCase(*letter) && juce::CharacterFunctions::isLowerCase(previous);

			if (starts_word || !juce::CharacterFunctions::isLetter(*letter)) {
				words.add(word);
				word.clear();
			}

			if (juce::CharacterFunctions::isLetter(*letter))
				word += juce::String::charToString(juce::CharacterFunctions::toLowerCase(*letter));

			previous = *letter;
		}

		words.add(word);
		words.removeEmptyStrings();

		for (int index = words.size() - 1; index > 0; --index)
			words.add(words[index - 1] + words[index]);

		return words;
	}

	bool means(const juce::String& word, const juce::String& known)
	{
		return word == known || (known.length() > SHORTEST_STEM && word.startsWith(known)) || (known == "kick" && word.startsWith(known));
	}

	std::vector<size_t> positions_of(const std::vector<KitSound>& sounds, KitPiece piece, double SoundCharacter::* rank)
	{
		std::vector<size_t> positions;

		for (size_t index = 0; index < sounds.size(); ++index)
			if (sounds[index].piece == piece)
				positions.push_back(index);

		std::ranges::stable_sort(positions, std::greater{}, [&](size_t index) { return sounds[index].character.*rank; });
		return positions;
	}

	float unknown_width(double brightness)
	{
		if (brightness <= CENTERED_BELOW_HZ)
			return 0.0f;

		const auto share = std::log2(brightness / CENTERED_BELOW_HZ) / std::log2(WIDEST_ABOVE_HZ / CENTERED_BELOW_HZ);
		return WIDEST_UNKNOWN_PAN * (float) std::min(1.0, share);
	}
}

KitPiece kit_piece_of(const juce::String& name)
{
	const auto words = words_of(name);

	for (const auto& [piece, known_words] : piece_words())
		for (const auto& word : words)
			if (std::ranges::any_of(known_words, [&](const juce::String& known) { return means(word, known); }))
				return piece;

	return KitPiece::unknown;
}

int named_height_of(const juce::String& name)
{
	static const juce::StringArray high{"high", "hi", "ht"};
	static const juce::StringArray low{"low", "lo", "lt", "floor"};
	const auto words = words_of(name);
	const auto has_any = [&](const juce::StringArray& known) { return std::ranges::any_of(words, [&](const juce::String& word) { return known.contains(word); }); };

	if (has_any(high))
		return 1;

	return has_any(low) ? -1 : 0;
}

SoundCharacter character_of(const SampleData& sample)
{
	std::vector<float> spectrum((size_t) SPECTRUM_SIZE * 2, 0.0f);

	for (int index = 0; index < std::min(sample.length, SPECTRUM_SIZE); ++index)
		spectrum[(size_t) index] = sample.channel(0)[index] + sample.channel(1)[index];

	juce::dsp::FFT(SPECTRUM_ORDER).performFrequencyOnlyForwardTransform(spectrum.data(), true);
	double weighted = 0.0;
	double total = 0.0;
	double loudest = 0.0;
	SoundCharacter character;

	for (int bin = 1; bin < SPECTRUM_SIZE / 2; ++bin) {
		const auto frequency = bin * sample.rate / SPECTRUM_SIZE;
		const auto power = (double) spectrum[(size_t) bin] * spectrum[(size_t) bin];
		weighted += power * frequency;
		total += power;

		if (frequency >= LOWEST_PITCH_HZ && frequency <= HIGHEST_PITCH_HZ && power > loudest) {
			loudest = power;
			character.pitch = frequency;
		}
	}

	character.brightness = total > 0.0 ? weighted / total : 0.0;
	return character;
}

std::vector<float> kit_pans(const std::vector<KitSound>& sounds)
{
	std::vector<float> pans(sounds.size(), 0.0f);

	for (const auto index : positions_of(sounds, KitPiece::hat, &SoundCharacter::brightness))
		pans[index] = HAT_PAN;

	for (const auto index : positions_of(sounds, KitPiece::ride, &SoundCharacter::brightness))
		pans[index] = RIDE_PAN;

	auto side = 1.0f;

	for (const auto index : positions_of(sounds, KitPiece::crash, &SoundCharacter::brightness) | std::views::reverse) {
		pans[index] = side * CRASH_PAN;
		side = -side;
	}

	auto toms = positions_of(sounds, KitPiece::tom, &SoundCharacter::pitch);
	std::ranges::stable_sort(toms, std::greater{}, [&](size_t index) { return sounds[index].named_height; });

	for (size_t order = 0; toms.size() > 1 && order < toms.size(); ++order)
		pans[toms[order]] = HIGHEST_TOM_PAN + (LOWEST_TOM_PAN - HIGHEST_TOM_PAN) * (float) order / (float) (toms.size() - 1);

	side = 1.0f;

	for (const auto index : positions_of(sounds, KitPiece::unknown, &SoundCharacter::brightness)) {
		pans[index] = side * unknown_width(sounds[index].character.brightness);
		side = -side;
	}

	return pans;
}

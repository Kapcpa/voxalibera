#include "core/drum_rack/kit_panning.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float HAT_PAN = -0.3f;
	constexpr float HIGHEST_TOM_PAN = -0.25f;
	constexpr float LOWEST_TOM_PAN = 0.3f;
	constexpr float CRASH_PAN = -0.4f;
	constexpr float RIDE_PAN = 0.4f;
	constexpr float WIDEST_UNKNOWN_PAN = 0.4f;
	constexpr double CENTERED_BELOW_HZ = 200.0;
	constexpr double WIDEST_ABOVE_HZ = 8000.0;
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
			{KitPiece::hat, {"hat", "hats", "hihat", "openhat", "closedhat", "hh", "oh", "ch"}},
			{KitPiece::tom, {"tom", "toms"}},
			{KitPiece::ride, {"ride", "rides"}},
			{KitPiece::crash, {"crash", "cymbal", "splash", "china"}},
			{KitPiece::middle, {"kick", "bd", "bass", "sub", "snare", "sn", "sd", "rim", "rimshot", "sidestick", "clap", "cp"}},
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
		return words;
	}

	bool means(const juce::String& word, const juce::String& known)
	{
		return word == known || (known.length() > SHORTEST_STEM && word.startsWith(known)) || (known == "kick" && word.startsWith(known));
	}

	std::vector<size_t> positions_of(const std::vector<KitSound>& sounds, KitPiece piece)
	{
		std::vector<size_t> positions;

		for (size_t index = 0; index < sounds.size(); ++index)
			if (sounds[index].piece == piece)
				positions.push_back(index);

		std::ranges::stable_sort(positions, std::greater{}, [&](size_t index) { return sounds[index].brightness; });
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

double brightness_of(const SampleData& sample)
{
	std::vector<float> spectrum((size_t) SPECTRUM_SIZE * 2, 0.0f);

	for (int index = 0; index < std::min(sample.length, SPECTRUM_SIZE); ++index)
		spectrum[(size_t) index] = sample.channel(0)[index] + sample.channel(1)[index];

	juce::dsp::FFT(SPECTRUM_ORDER).performFrequencyOnlyForwardTransform(spectrum.data(), true);
	double weighted = 0.0;
	double total = 0.0;

	for (int bin = 1; bin < SPECTRUM_SIZE / 2; ++bin) {
		const auto power = (double) spectrum[(size_t) bin] * spectrum[(size_t) bin];
		weighted += power * bin * sample.rate / SPECTRUM_SIZE;
		total += power;
	}

	return total > 0.0 ? weighted / total : 0.0;
}

std::vector<float> kit_pans(const std::vector<KitSound>& sounds, KitView view)
{
	std::vector<float> pans(sounds.size(), 0.0f);

	if (view == KitView::center)
		return pans;

	for (const auto index : positions_of(sounds, KitPiece::hat))
		pans[index] = HAT_PAN;

	for (const auto index : positions_of(sounds, KitPiece::ride))
		pans[index] = RIDE_PAN;

	auto side = 1.0f;

	for (const auto index : positions_of(sounds, KitPiece::crash)) {
		pans[index] = side * CRASH_PAN;
		side = -side;
	}

	const auto toms = positions_of(sounds, KitPiece::tom);

	for (size_t order = 0; toms.size() > 1 && order < toms.size(); ++order)
		pans[toms[order]] = HIGHEST_TOM_PAN + (LOWEST_TOM_PAN - HIGHEST_TOM_PAN) * (float) order / (float) (toms.size() - 1);

	side = 1.0f;

	for (const auto index : positions_of(sounds, KitPiece::unknown)) {
		pans[index] = side * unknown_width(sounds[index].brightness);
		side = -side;
	}

	if (view == KitView::audience)
		for (auto& pan : pans)
			pan = -pan;

	return pans;
}

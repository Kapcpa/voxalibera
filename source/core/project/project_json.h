#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>

namespace project_json
{
	using Object = juce::DynamicObject::Ptr;

	inline juce::var read(const juce::var& object, const char* key, const juce::var& fallback)
	{
		const auto* dynamic = object.getDynamicObject();
		return dynamic != nullptr && dynamic->hasProperty(key) ? dynamic->getProperty(key) : fallback;
	}

	inline std::int64_t read_samples(const juce::var& object, const char* key)
	{
		return (std::int64_t) (juce::int64) read(object, key, 0);
	}

	template <typename Item, typename Write>
	juce::Array<juce::var> write_list(const std::vector<Item>& items, Write write)
	{
		juce::Array<juce::var> list;

		for (const auto& item : items)
			list.add(write(item));

		return list;
	}

	template <typename Read>
	auto read_list(const juce::var& json, const char* key, Read read_item)
	{
		std::vector<decltype(read_item(json))> items;

		if (const auto* list = read(json, key, juce::var()).getArray())
			for (const auto& item : *list)
				items.push_back(read_item(item));

		return items;
	}
}

#include "core/plugins/plugin_pool.h"

#include "core/log.h"
#include "engine/playback/mix_renderer.h"
#include "engine/plugins/builtin/builtin_plugins.h"
#include "engine/plugins/hosted_plugin.h"

#include <cmath>

namespace
{
	PluginChain::Slot slot_for(const Track& track, const Plugin& plugin, std::shared_ptr<PluginProcessor> processor)
	{
		const auto plays_notes = is_instrument(track, plugin.id);
		return {std::move(processor), plugin.bypass || (track.plugins_bypassed && !plays_notes), plugin.id.value, plays_notes};
	}
}

PluginPool::PluginPool(PluginLibrary& library) : library(library)
{
}

void PluginPool::use_rate(double rate)
{
	if (std::lround(rate) == std::lround(sample_rate))
		return;

	while (!instances.empty())
		retire(instances.begin()->first);

	chains.clear();
	sample_rate = rate;
}

void PluginPool::use_media_folder(const juce::File& folder)
{
	if (folder == media_folder)
		return;

	media_folder = folder;

	for (const auto& [id, instance] : instances)
		if (auto* builtin = dynamic_cast<BuiltinProcessor*>(instance.processor.get()))
			builtin->use_media_folder(folder);
}

void PluginPool::forget_removed(const Project& project)
{
	std::erase_if(chains, [&](const auto& entry) { return project.find_track(entry.first) == nullptr; });

	std::vector<PluginId> removed;

	for (const auto& [id, instance] : instances)
		if (project.find_plugin(id) == nullptr)
			removed.push_back(id);

	for (const auto id : removed)
		retire(id);
}

std::shared_ptr<PluginChain> PluginPool::chain_for(const Track& track)
{
	std::vector<PluginChain::Slot> slots;

	for (const auto* plugin : plugins_of(track))
		if (auto instance = instance_for(*plugin))
			slots.push_back(slot_for(track, *plugin, std::move(instance)));

	auto& chain = chains[track.id];

	if (slots.empty())
		chain = nullptr;
	else if (chain == nullptr || chain->slots() != slots)
		chain = std::make_shared<PluginChain>(std::move(slots));

	return chain;
}

std::shared_ptr<PluginChain> PluginPool::export_chain_for(const Track& track, double rate)
{
	std::vector<PluginChain::Slot> slots;

	for (const auto* plugin : plugins_of(track)) {
		auto instance = create_instance(*plugin, current_state(*plugin), rate);

		if (instance == nullptr)
			continue;

		instance->set_non_realtime(true);
		slots.push_back(slot_for(track, *plugin, std::move(instance)));
	}

	return slots.empty() ? nullptr : std::make_shared<PluginChain>(std::move(slots));
}

juce::MemoryBlock PluginPool::current_state(const Plugin& plugin) const
{
	if (const auto processor = find_instance(plugin.id))
		return processor->get_state();

	if (const auto retired = retired_states.find(plugin.id); retired != retired_states.end())
		return retired->second;

	return plugin.state;
}

std::shared_ptr<PluginProcessor> PluginPool::find_instance(PluginId id) const
{
	const auto found = instances.find(id);
	return found == instances.end() ? nullptr : found->second.processor;
}

bool PluginPool::is_missing(PluginId id) const
{
	const auto found = instances.find(id);
	return found != instances.end() && found->second.processor == nullptr;
}

void PluginPool::retry_missing()
{
	if (std::erase_if(instances, [](const auto& entry) { return entry.second.processor == nullptr; }) > 0)
		++availability_revision;
}

bool PluginPool::take_changes()
{
	auto changed = false;

	for (auto& [id, instance] : instances) {
		if (instance.processor == nullptr || instance.processor->changes() == instance.seen_changes)
			continue;

		instance.seen_changes = instance.processor->changes();
		changed = true;
	}

	return changed;
}

void PluginPool::store_states(Project& project) const
{
	for (auto* track : project.chain_owners())
		for (auto* plugin : plugins_of(*track))
			plugin->state = current_state(*plugin);
}

void PluginPool::clear()
{
	chains.clear();
	instances.clear();
	retired_states.clear();
}

std::shared_ptr<PluginProcessor> PluginPool::instance_for(const Plugin& plugin)
{
	if (sample_rate <= 0.0)
		return nullptr;

	if (const auto found = instances.find(plugin.id); found != instances.end())
		return found->second.processor;

	const auto retired = retired_states.extract(plugin.id);
	auto processor = create_instance(plugin, retired.empty() ? plugin.state : retired.mapped(), sample_rate);
	instances[plugin.id] = {processor, processor != nullptr ? processor->changes() : 0};
	return processor;
}

std::shared_ptr<PluginProcessor> PluginPool::create_instance(const Plugin& plugin, const juce::MemoryBlock& state, double rate)
{
	auto instance = plugin.format == BUILTIN_FORMAT ? create_builtin_plugin(plugin.identifier) : create_hosted(plugin, rate);

	if (instance == nullptr && plugin.format == BUILTIN_FORMAT)
		log_plugin_problem(plugin, "is not a built-in plugin of this version");

	if (instance == nullptr)
		return nullptr;

	if (auto* builtin = dynamic_cast<BuiltinProcessor*>(instance.get()))
		builtin->use_media_folder(media_folder);

	instance->set_state(state);
	instance->prepare({rate, MixRenderer::CHUNK_SAMPLES});
	return instance;
}

std::shared_ptr<PluginProcessor> PluginPool::create_hosted(const Plugin& plugin, double rate)
{
	const auto description = library.find(plugin);

	if (description == nullptr) {
		log_plugin_problem(plugin, "is not installed");
		return nullptr;
	}

	juce::String error;
	auto loaded = library.formats.createPluginInstance(*description, rate, MixRenderer::CHUNK_SAMPLES, error);

	if (loaded == nullptr) {
		log_plugin_problem(plugin, "could not be loaded: " + error);
		return nullptr;
	}

	auto hosted = std::make_shared<HostedPlugin>(std::move(loaded));

	if (!hosted->has_usable_layout()) {
		log_plugin_problem(plugin, "needs more than two channels");
		return nullptr;
	}

	if (description->version != plugin.version)
		log_event("Plugin " + plugin.name + " was saved with version " + plugin.version + ", loading version " + description->version);

	return hosted;
}

void PluginPool::log_plugin_problem(const Plugin& plugin, const juce::String& problem) const
{
	log_event("Plugin " + plugin.name + " (" + plugin.format + " " + plugin.identifier + ") " + problem + "; its track plays without it");
}

void PluginPool::retire(PluginId id)
{
	const auto found = instances.find(id);

	if (found == instances.end())
		return;

	if (found->second.processor != nullptr)
		retired_states[id] = found->second.processor->get_state();

	instances.erase(found);
}

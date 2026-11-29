#pragma once

#include <algorithm>
#include <cstdint>
#include <lens/Handles.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Lens::Internal {

    // Where the assets of one kind live: slots that are used again after an asset is released, a generation in every slot so that an old handle does not
    // find the asset that took its place, a count of the references to each asset, and two ways to find one again: by name, and by key (what a load that is
    // asked for twice shares: the path, the options).
    //
    // An asset is made with one reference, the maker's. A load that finds the asset again, or another asset that uses it, adds one; every release takes one
    // away; the last one removes the asset from the pool and hands it back, for the caller to destroy when the GPU has finished with it.
    template<typename Tag, typename Asset>
    class AssetPool {
    public:
        using Handle = Lens::Handle<Tag>;

        struct Released {
            bool found{false};               // the handle referred to an asset of this pool
            std::unique_ptr<Asset> last;     // set when that was the last reference: the asset is out of the pool
        };

        // Adds an asset, with one reference. `name` and `key` may be empty; a name or a key that is already in use must be checked by the caller first.
        Handle add(std::unique_ptr<Asset> asset, const std::string& name, const std::string& key)
        {
            uint32_t index;
            if (!free_.empty()) {
                index = free_.back();
                free_.pop_back();
            } else {
                index = static_cast<uint32_t>(slots_.size());
                slots_.emplace_back();
            }
            Slot& slot = slots_[index];
            slot.asset = std::move(asset);
            slot.references = 1;
            slot.name = name;
            slot.key = key;
            if (!name.empty()) names_[name] = index;
            if (!key.empty()) keys_[key] = index;
            ++live_;
            return Handle{index, slot.generation};
        }

        // The asset, or null for a handle that was never set, was released, or belongs to another pool.
        [[nodiscard]] Asset* find(Handle handle) const noexcept
        {
            if (!handle.valid() || handle.index >= slots_.size()) return nullptr;
            const Slot& slot = slots_[handle.index];
            return slot.generation == handle.generation ? slot.asset.get() : nullptr;
        }

        [[nodiscard]] Handle byName(const std::string& name) const { return lookup(names_, name); }
        // Every name in use, sorted.
        [[nodiscard]] std::vector<std::string> names() const
        {
            std::vector<std::string> all;
            for (const auto& entry : names_) all.push_back(entry.first);
            std::sort(all.begin(), all.end());
            return all;
        }
        // The name an asset was given, or empty for a handle that finds nothing and for an asset that has none.
        [[nodiscard]] const std::string& nameOf(Handle handle) const noexcept
        {
            static const std::string none;
            return find(handle) != nullptr ? slots_[handle.index].name : none;
        }
        [[nodiscard]] Handle byKey(const std::string& key) const { return lookup(keys_, key); }

        // Adds a reference. False for a handle that refers to nothing.
        bool retain(Handle handle) noexcept
        {
            if (find(handle) == nullptr) return false;
            ++slots_[handle.index].references;
            return true;
        }

        // Takes a reference away.
        Released release(Handle handle)
        {
            Released result;
            if (find(handle) == nullptr) return result;
            result.found = true;
            Slot& slot = slots_[handle.index];
            if (--slot.references > 0) return result;
            if (!slot.name.empty()) names_.erase(slot.name);
            if (!slot.key.empty()) keys_.erase(slot.key);
            result.last = std::move(slot.asset);
            const auto nextGeneration = slot.generation + 1; // the next asset in this slot is not the one the old handles meant
            slot = Slot{};
            slot.generation = nextGeneration;
            free_.push_back(handle.index);
            --live_;
            return result;
        }

        // How many assets there are.
        [[nodiscard]] size_t size() const noexcept { return live_; }

    private:
        struct Slot {
            std::unique_ptr<Asset> asset;
            uint32_t generation{1}; // 0 is what a handle that was never made by a pool has
            uint32_t references{0};
            std::string name;
            std::string key;
        };

        [[nodiscard]] Handle lookup(const std::unordered_map<std::string, uint32_t>& table, const std::string& text) const
        {
            const auto found = table.find(text);
            return found == table.end() ? Handle{} : Handle{found->second, slots_[found->second].generation};
        }

        std::vector<Slot> slots_;
        std::vector<uint32_t> free_;
        std::unordered_map<std::string, uint32_t> names_;
        std::unordered_map<std::string, uint32_t> keys_;
        size_t live_{0};
    };

} // Lens::Internal

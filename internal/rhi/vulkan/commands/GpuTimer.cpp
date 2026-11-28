#include "rhi/vulkan/commands/GpuTimer.hpp"

#include <algorithm>
#include <array>
#include "util/files/Text.hpp"

namespace Lens::Rhi::Vulkan {

    GpuTimer::GpuTimer(const Device& device, uint32_t frameSlots) :
        device_(device.handle()),
        periodNanoseconds_(device.timestampPeriod()),
        validMask_(device.timestampValidBits() >= 64 ? ~0ull : ((1ull << device.timestampValidBits()) - 1)),
        enabled_(device.timestampValidBits() > 0 && device.timestampPeriod() > 0.0f)
    {
        if (!enabled_) {
            return;
        }
        slots_.resize(frameSlots);
        for (Slot& slot : slots_) {
            VkQueryPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            info.queryType = VK_QUERY_TYPE_TIMESTAMP;
            info.queryCount = maxQueries;
            LENS_VK_CHECK(vkCreateQueryPool(device_, &info, nullptr, &slot.pool));
        }
    }

    GpuTimer::~GpuTimer()
    {
        for (Slot& slot : slots_) {
            vkDestroyQueryPool(device_, slot.pool, nullptr);
        }
    }

    // The slot's previous frame has finished on the GPU: turn its timestamps into times.
    void GpuTimer::collect(Slot& slot)
    {
        if (slot.used == 0) {
            return;
        }
        std::array<uint64_t, maxQueries> ticks{};
        const VkResult result = vkGetQueryPoolResults(device_, slot.pool, 0, slot.used, sizeof(ticks), ticks.data(), sizeof(uint64_t),
                                                      VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS) {
            return; // not all written (a frame that did not run to its end): keep the last good results
        }
        // The results are filled in place, so that a frame allocates nothing for them once the list has the room for its regions (a list made again every frame grows by doubling, an allocation
        // each time). The last good results were kept above when the query failed: nothing has been touched until here.
        results_.clear();
        for (const Region& region : slot.regions) {
            if (region.last == UINT32_MAX) continue; // a region that never ended
            const uint64_t begin = ticks[region.first] & validMask_;
            const uint64_t end = ticks[region.last] & validMask_;
            const uint64_t elapsed = end >= begin ? end - begin : (validMask_ - begin) + end + 1; // the counter may wrap around
            results_.push_back({region.name, static_cast<double>(elapsed) * static_cast<double>(periodNanoseconds_) * 1e-6});
        }
    }

    void GpuTimer::beginFrame(VkCommandBuffer commandBuffer, uint32_t slotIndex)
    {
        if (!enabled_ || slotIndex >= slots_.size()) {
            return;
        }
        current_ = slotIndex;
        Slot& slot = slots_[slotIndex];
        collect(slot);
        vkCmdResetQueryPool(commandBuffer, slot.pool, 0, maxQueries);
        slot.regions.clear();
        slot.used = 0;
        open_.clear();
    }

    void GpuTimer::write(VkCommandBuffer commandBuffer, uint32_t query)
    {
        vkCmdWriteTimestamp2(commandBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, slots_[current_].pool, query);
    }

    void GpuTimer::begin(VkCommandBuffer commandBuffer, const char* name)
    {
        if (!enabled_ || slots_.empty()) return;
        Slot& slot = slots_[current_];
        // Room for this region's two timestamps and for the ends of the regions that are still open: a frame with more regions than room
        // measures the first ones and leaves the rest out. A left-out region is still pushed, so its end() pops the right entry.
        const auto measuredOpen = static_cast<uint32_t>(std::count_if(open_.begin(), open_.end(), [](uint32_t index) { return index != UINT32_MAX; }));
        if (slot.used + 1 + measuredOpen + 1 > maxQueries) {
            open_.push_back(UINT32_MAX);
            return;
        }
        const uint32_t query = slot.used++;
        write(commandBuffer, query);
        slot.regions.push_back({Internal::textOf(name), query});
        open_.push_back(static_cast<uint32_t>(slot.regions.size() - 1));
    }

    void GpuTimer::end(VkCommandBuffer commandBuffer)
    {
        if (!enabled_ || slots_.empty() || open_.empty()) return;
        Slot& slot = slots_[current_];
        const uint32_t region = open_.back();
        open_.pop_back();
        if (region == UINT32_MAX) return; // this one was left out
        const uint32_t query = slot.used++;
        write(commandBuffer, query);
        slot.regions[region].last = query;
    }

} // Lens::Rhi::Vulkan

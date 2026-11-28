#include "ModelBounds.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace Bench {

    namespace {

        struct Entry {
            const char* name;
            ModelBox box;
        };

        const Entry entries[] = {
#include "ModelBounds.inc"
        };

        struct PartEntry {
            const char* pack;
            const char* part;
            ModelBox box;
        };

        const PartEntry partEntries[] = {
#include "ModelParts.inc"
        };

    } // namespace

    const ModelBox* findPartBox(const std::string& pack, const std::string& part)
    {
        for (const PartEntry& entry : partEntries) {
            if (pack == entry.pack && part == entry.part) return &entry.box;
        }
        return nullptr;
    }

    std::vector<std::string> partNames(const std::string& pack)
    {
        std::vector<std::string> names;
        for (const PartEntry& entry : partEntries) {
            if (pack == entry.pack) names.emplace_back(entry.part);
        }
        return names;
    }

    float ModelBox::longestSide() const
    {
        return std::max(width(), depth());
    }

    const ModelBox* findModelBox(const std::string& name)
    {
        for (const Entry& entry : entries) {
            if (name == entry.name) return &entry.box;
        }
        return nullptr;
    }

    size_t modelBoxCount()
    {
        return std::size(entries);
    }

} // Bench

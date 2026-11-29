#include "engine/zoom/ZoomThumbnailAdapter.hpp"

namespace Lens::Internal {

    std::string ZoomThumbnailAdapter::unsupportedReason() const
    {
        if (backend_ == Backend::Null) return "this engine runs on the null backend, which draws nothing: start the program with a GPU backend (no --backend null)";
        if (core_.topics().find(thumbnailTopicName) == nullptr) return "this engine has no renderer (it is headless), so it makes no thumbnails";
        return {};
    }

    Zoom::ThumbnailInfo ZoomThumbnailAdapter::info() const
    {
        Zoom::ThumbnailInfo info;
        info.columns = thumbnailColumns;
        info.rows = thumbnailRows;
        info.count = ring_.size();
        if (!ring_.empty()) {
            info.oldest = ring_.oldest();
            info.newest = ring_.newest();
        }
        const Topic* topic = core_.topics().find(thumbnailTopicName);
        info.on = topic != nullptr && topic->on();
        return info;
    }

    Zoom::ThumbnailSet ZoomThumbnailAdapter::fetch(uint64_t from, uint64_t to) const
    {
        ThumbnailRing::Snapshot snapshot = ring_.snapshot(from, to);
        Zoom::ThumbnailSet set;
        set.columns = thumbnailColumns;
        set.rows = thumbnailRows;
        set.frames = std::move(snapshot.frames);
        set.pixels = std::move(snapshot.pixels);
        return set;
    }

} // Lens::Internal

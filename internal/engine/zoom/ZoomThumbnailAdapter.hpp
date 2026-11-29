#pragma once

#include <lens/app/Engine.hpp>
#include "engine/telemetry/Telemetry.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "zoom/server/analyze/ThumbnailHost.hpp"

namespace Lens::Internal {

    // What the analyze methods of the inspection server ask of the engine: the frame thumbnails the renderer keeps in its ring (see ThumbnailRing), as copies. Built only with LENS_INSPECT, like the other Zoom adapters. It is read on the
    // engine's thread at the start of a frame, when the renderer is not writing the ring.
    class ZoomThumbnailAdapter final : public Zoom::ThumbnailHost {
    public:
        ZoomThumbnailAdapter(const ThumbnailRing& ring, const Telemetry& core, Backend backend) : ring_(ring), core_(core), backend_(backend) {}

        [[nodiscard]] std::string unsupportedReason() const override;
        [[nodiscard]] Zoom::ThumbnailInfo info() const override;
        [[nodiscard]] Zoom::ThumbnailSet fetch(uint64_t from, uint64_t to) const override;

    private:
        const ThumbnailRing& ring_;
        const Telemetry& core_;
        Backend backend_;
    };

} // Lens::Internal

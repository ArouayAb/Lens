#include "engine/telemetry/Topic.hpp"

namespace Lens::Internal {

    Topic::Topic(uint32_t id, const TopicSpec& spec, FrameStore& store) :
        id_(id), name_(spec.name), owner_(spec.owner), unit_(spec.unit), label_(spec.label.empty() ? spec.name : spec.label), kind_(spec.kind), level_(spec.level), escalates_(spec.escalates), mode_(spec.pinned.value_or(TelemetryMode::Off)), pin_(spec.pinned), store_(&store)
    {
        if (kind_ == SignalKind::Record) tracker_ = std::make_unique<RecordTracker>();
    }

} // Lens::Internal

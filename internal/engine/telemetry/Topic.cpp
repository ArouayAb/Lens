#include "engine/telemetry/Topic.hpp"

namespace Lens::Internal {

    Topic::Topic(uint32_t id, const TopicSpec& spec, FrameStore& store) :
        id_(id), name_(spec.name), owner_(spec.owner), kind_(spec.kind), level_(spec.level), escalates_(spec.escalates), store_(&store)
    {
        if (kind_ == SignalKind::Record) tracker_ = std::make_unique<RecordTracker>();
    }

} // Lens::Internal

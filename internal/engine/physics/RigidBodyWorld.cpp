#include "engine/physics/RigidBodyWorld.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "engine/physics/PhysicsShapes.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        // --- Jolt, once for the whole program ------------------------------------------------------------------
        // What Jolt says goes to the log (a function: it takes a format and a list of arguments, which a lambda cannot).
        void joltTrace(const char* format, ...)
        {
            va_list arguments;
            va_start(arguments, format);
            char text[1024];
            std::vsnprintf(text, sizeof(text), format, arguments);
            va_end(arguments);
            LENS_LOG(debug, "Jolt: {}", text);
        }

#ifdef JPH_ENABLE_ASSERTS
        bool joltAssertFailed(const char* expression, const char* message, const char* file, JPH::uint line)
        {
            LENS_LOG(error, "Jolt assertion failed: {} {} ({}:{})", expression, message != nullptr ? message : "", file, line);
            return false; // go on: it is a message, not a stop
        }
#endif

        // In a build that counts allocations (util/AllocationCounter.hpp) Jolt's allocator counts too, so what physics allocates shows with the rest. It is malloc, as the
        // default allocator is; only the counting is added.
        void countJoltAllocations()
        {
#if LENS_COUNT_ALLOCATIONS
            JPH::Allocate = [](size_t size) -> void* {
                noteAllocation(size);
                return std::malloc(size);
            };
            JPH::Reallocate = [](void* block, size_t, size_t newSize) -> void* {
                noteAllocation(newSize);
                return std::realloc(block, newSize);
            };
            JPH::Free = [](void* block) { std::free(block); };
            JPH::AlignedAllocate = [](size_t size, size_t alignment) -> void* {
                noteAllocation(size);
                void* memory = nullptr;
                return posix_memalign(&memory, alignment, size) == 0 ? memory : nullptr;
            };
            JPH::AlignedFree = [](void* block) { std::free(block); };
#endif
        }

        // Jolt keeps its types in a table that is made once and torn down when the last engine goes.
        std::mutex runtimeLock;
        int runtimeUsers = 0;

        void acquireRuntime()
        {
            const std::lock_guard<std::mutex> lock(runtimeLock);
            if (runtimeUsers++ > 0) return;
            JPH::RegisterDefaultAllocator();
            countJoltAllocations();
            JPH::Trace = joltTrace;
            JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = joltAssertFailed;)
            JPH::Factory::sInstance = new JPH::Factory();
            JPH::RegisterTypes();
        }

        void releaseRuntime()
        {
            const std::lock_guard<std::mutex> lock(runtimeLock);
            if (--runtimeUsers > 0) return;
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }

        // Holds Jolt's setup for as long as a simulation lives. It is the first member of the simulation, so Jolt's allocator exists before anything is allocated
        // with it and goes last.
        struct RuntimeGuard {
            RuntimeGuard() { acquireRuntime(); }
            ~RuntimeGuard() { releaseRuntime(); }
            RuntimeGuard(const RuntimeGuard&) = delete;
            RuntimeGuard& operator=(const RuntimeGuard&) = delete;
        };

        // --- Which bodies collide ------------------------------------------------------------------------------
        // Jolt decides from a number (an object layer, 16 bits). Ours are a group and a mask of 32 bits each, so a layer of Jolt's stands for one combination of
        // (group, mask, moves): the combinations that are used are given numbers as they come, and the filters look at the table.
        struct LayerEntry {
            uint32_t layer;
            uint32_t mask;
            bool moves;
        };

        class Layers final : public JPH::BroadPhaseLayerInterface, public JPH::ObjectVsBroadPhaseLayerFilter, public JPH::ObjectLayerPairFilter {
        public:
            static constexpr JPH::BroadPhaseLayer notMoving{0};
            static constexpr JPH::BroadPhaseLayer moving{1};

            JPH::ObjectLayer layerFor(uint32_t layer, uint32_t mask, bool moves)
            {
                for (size_t i = 0; i < entries_.size(); ++i) {
                    if (entries_[i].layer == layer && entries_[i].mask == mask && entries_[i].moves == moves) return static_cast<JPH::ObjectLayer>(i);
                }
                if (entries_.size() >= 0xFFFF) throw std::runtime_error("Too many different collision groups in use");
                entries_.push_back({layer, mask, moves});
                return static_cast<JPH::ObjectLayer>(entries_.size() - 1);
            }

            JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
            JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override { return entries_[layer].moves ? moving : notMoving; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
            const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override { return layer == notMoving ? "not moving" : "moving"; }
#endif
            // Things that do not move are only looked for by things that do: two walls never test each other.
            bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broadPhase) const override
            {
                return entries_[layer].moves || broadPhase == moving;
            }
            // Two bodies collide when each is in a group the other looks at (and at least one moves).
            bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override
            {
                const LayerEntry& a = entries_[first];
                const LayerEntry& b = entries_[second];
                return (a.moves || b.moves) && (a.layer & b.mask) != 0 && (b.layer & a.mask) != 0;
            }

        private:
            std::vector<LayerEntry> entries_;
        };

        JPH::Vec3 toJolt(const Vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
        Vec3 fromJolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
        JPH::Quat toJolt(const Quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
        Quat fromJolt(JPH::QuatArg q) { return Quat{q.GetW(), q.GetX(), q.GetY(), q.GetZ()}; }

        struct Pose {
            Vec3 position;
            Quat rotation;
        };

        // How far apart two rotations are: the distance between their four numbers, or between one and the other turned inside out (q and -q are the same rotation).
        // A dot product is no good for this: near 1 it cannot tell a difference smaller than about 1e-7, and the difference that a rotation has after a trip through a
        // matrix is of that size, so "dot >= 1 - 1e-8" is "dot == 1" and sees a change in a rotation that did not change.
        float rotationDistance(const Quat& a, const Quat& b)
        {
            const auto distance = [](float w, float x, float y, float z) { return std::sqrt(w * w + x * x + y * y + z * z); };
            const float same = distance(a.w - b.w, a.x - b.x, a.y - b.y, a.z - b.z);
            const float opposite = distance(a.w + b.w, a.x + b.x, a.y + b.y, a.z + b.z);
            return std::min(same, opposite);
        }

        // Whether two scales are the same, as far as a body can tell. A scale is read back from a matrix (the lengths of its axes), and for a body that is turned
        // those lengths come out a rounding step off (0.99999994 for 1): an exact comparison called that "changed", and a body whose scale changed is made again,
        // from rest, in the air.
        bool sameScale(const Vec3& a, const Vec3& b)
        {
            constexpr float closeEnough = 1e-4f; // of the scale itself: a scale of 2 may be off by 0.0002
            const auto close = [](float x, float y) { return std::fabs(x - y) <= closeEnough * std::max(std::fabs(x), std::fabs(y)); };
            return close(a.x, b.x) && close(a.y, b.y) && close(a.z, b.z);
        }

        bool samePose(const Pose& a, const Pose& b)
        {
            constexpr float closeEnough = 1e-4f; // below this a pose is "the same": what is written to a Transform and read back differs by far less (about 1e-6)
            return length(a.position - b.position) <= closeEnough && rotationDistance(a.rotation, b.rotation) <= closeEnough;
        }

    } // namespace

    // Everything about one entity's body.
    struct BodyRecord {
        JPH::BodyID id;
        RigidBody settings;       // what it was made from, to see when the entity wants another
        Collider collider;
        Vec3 scale;
        Pose previous;            // where it was at the step before the last, and now: what a frame blends between
        Pose current;
        Pose written;             // what was last written to the entity's Transform (kinematic: what it was moved to)
        bool hasStepped{false};
    };

    struct RigidBodyWorld::Impl {
        explicit Impl(SceneImpl& sceneToUse) : scene(sceneToUse), jobs(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 0)
        {
            makeSystem(defaultMaxBodies, JPH::Vec3(0.0f, -9.81f, 0.0f));
        }
        ~Impl() { destroyBodies(); }

        // How many bodies the simulation holds (a setting; 4096 by default), and what they touch: pairs and contacts scale with it, and so does the memory a step works in (Jolt aborts when
        // a step needs more than it was given: 4 KB a body, 16 MB at least).
        static constexpr int defaultMaxBodies = 4096;

        void makeSystem(int bodyLimit, const JPH::Vec3& gravity)
        {
            const auto limit = static_cast<JPH::uint>(bodyLimit);
            system = std::make_unique<JPH::PhysicsSystem>();
            temporary = std::make_unique<JPH::TempAllocatorImpl>(std::max<size_t>(16u * 1024u * 1024u, static_cast<size_t>(limit) * 4096u));
            system->Init(limit, 0, limit * 8, limit * 4, layers, layers, layers);
            system->SetGravity(gravity);
            maxBodies = bodyLimit;
        }

        void destroyBodies()
        {
            for (const auto& [entity, record] : bodies) {
                interface().RemoveBody(record.id);
                interface().DestroyBody(record.id);
            }
            bodies.clear();
        }

        SceneImpl& scene;
        RuntimeGuard runtime; // before everything that uses Jolt
        Layers layers;
        std::unique_ptr<JPH::PhysicsSystem> system;
        std::unique_ptr<JPH::TempAllocatorImpl> temporary;
        int maxBodies{defaultMaxBodies};
        // The simulation's jobs. It starts with no workers: the thread that steps does all the work, as it always did, until setThreads says otherwise.
        JPH::JobSystemThreadPool jobs;
        int threadCount{1};
        std::unordered_map<uint32_t, BodyRecord> bodies;
        std::unordered_set<uint32_t> refused; // entities whose body could not be made, so the reason is said once

        JPH::BodyInterface& interface() { return system->GetBodyInterface(); }
        const JPH::BodyInterface& interface() const { return system->GetBodyInterface(); }

        static uint32_t key(EntityId entity) { return entity.id; }

        // Where an entity is in the world.
        Pose poseOf(EntityId entity) const
        {
            const Transform place = scene.worldTransform(entity);
            return {place.position, place.rotation};
        }

        // The shape of an entity's collider, in the entity's own space, sized by the entity's scale. Throws for a size a body cannot have.
        JPH::ShapeRefC makeShapeFor(const Collider& collider, const Vec3& scale) const
        {
            const Vec3 size{std::fabs(collider.size.x), std::fabs(collider.size.y), std::fabs(collider.size.z)};
            const Vec3 factor{std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)};
            JPH::ShapeRefC shape;
            constexpr float smallest = 1e-3f;
            switch (collider.shape) {
                case ColliderShape::Box: {
                    const Vec3 half{size.x * factor.x, size.y * factor.y, size.z * factor.z};
                    if (half.x < smallest || half.y < smallest || half.z < smallest) throw std::invalid_argument("its box collider has no size");
                    const float rounding = std::min(JPH::cDefaultConvexRadius, std::min({half.x, half.y, half.z}));
                    const JPH::Shape::ShapeResult result = JPH::BoxShapeSettings(toJolt(half), rounding).Create();
                    if (result.HasError()) throw std::invalid_argument(std::string("its box collider is refused: ") + result.GetError().c_str());
                    shape = result.Get();
                    break;
                }
                case ColliderShape::Sphere: {
                    const float radius = size.x * std::max({factor.x, factor.y, factor.z});
                    if (radius < smallest) throw std::invalid_argument("its sphere collider has no size");
                    shape = new JPH::SphereShape(radius);
                    break;
                }
                case ColliderShape::Capsule: {
                    const float radius = size.x * std::max(factor.x, factor.z);
                    const float halfLength = size.y * factor.y;
                    if (radius < smallest) throw std::invalid_argument("its capsule collider has no size");
                    if (halfLength < smallest) {
                        shape = new JPH::SphereShape(radius); // a capsule with no straight part is a sphere
                    } else {
                        const JPH::Shape::ShapeResult result = JPH::CapsuleShapeSettings(halfLength, radius).Create();
                        if (result.HasError()) throw std::invalid_argument(std::string("its capsule collider is refused: ") + result.GetError().c_str());
                        shape = result.Get();
                    }
                    break;
                }
            }
            const Vec3 offset{collider.offset.x * scale.x, collider.offset.y * scale.y, collider.offset.z * scale.z};
            if (lengthSquared(offset) > 0.0f) {
                const JPH::Shape::ShapeResult result = JPH::RotatedTranslatedShapeSettings(toJolt(offset), JPH::Quat::sIdentity(), shape).Create();
                if (result.HasError()) throw std::invalid_argument(std::string("its collider is refused: ") + result.GetError().c_str());
                shape = result.Get();
            }
            return shape;
        }

        // Makes the body of an entity. Throws, with the reason, if it cannot have one.
        void make(EntityId entity, const RigidBody& body, const Collider& collider)
        {
            if (body.type == BodyType::Dynamic && !scene.parent(entity).isNull()) throw std::invalid_argument("a dynamic body cannot have a parent");
            if (body.type == BodyType::Dynamic && !(body.mass > 0.0f)) throw std::invalid_argument("a dynamic body needs a mass of more than 0");

            const Transform place = scene.worldTransform(entity);
            const JPH::ShapeRefC shape = makeShapeFor(collider, place.scale);
            const bool moves = body.type != BodyType::Static;
            const JPH::EMotionType motion = body.type == BodyType::Static ? JPH::EMotionType::Static
                                            : body.type == BodyType::Kinematic ? JPH::EMotionType::Kinematic
                                                                               : JPH::EMotionType::Dynamic;

            JPH::BodyCreationSettings settings(shape, toJolt(place.position), toJolt(place.rotation), motion, layers.layerFor(collider.layer, collider.mask, moves));
            settings.mFriction = std::max(body.friction, 0.0f);
            settings.mRestitution = std::clamp(body.restitution, 0.0f, 1.0f);
            settings.mLinearDamping = std::clamp(body.linearDamping, 0.0f, 1.0f);
            settings.mAngularDamping = std::clamp(body.angularDamping, 0.0f, 1.0f);
            settings.mGravityFactor = body.gravityScale;
            settings.mIsSensor = collider.trigger; // a trigger sees what enters it and pushes nothing
            if (body.lockRotation) settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
            if (body.continuous && body.type == BodyType::Dynamic) settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
            if (body.type == BodyType::Dynamic) {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = body.mass;
            }

            const JPH::BodyID id = interface().CreateAndAddBody(settings, body.type == BodyType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
            if (id.IsInvalid()) throw std::runtime_error("the simulation has no room for another body");

            BodyRecord record;
            record.id = id;
            record.settings = body;
            record.collider = collider;
            record.scale = place.scale;
            record.previous = record.current = record.written = {place.position, place.rotation};
            bodies.emplace(key(entity), record);
        }

        void remove(uint32_t entity)
        {
            const auto found = bodies.find(entity);
            if (found == bodies.end()) return;
            interface().RemoveBody(found->second.id);
            interface().DestroyBody(found->second.id);
            bodies.erase(found);
        }

        // The scene says which entities have a body; the bodies are made to match.
        void reconcile()
        {
            // Bodies whose entity is gone, or lost what makes it a body, or wants another, go.
            std::vector<uint32_t> gone;
            for (const auto& [entityId, record] : bodies) {
                const EntityId entity{entityId};
                const RigidBody* body = scene.exists(entity) ? scene.component<RigidBody>(entity) : nullptr;
                const Collider* collider = body != nullptr ? scene.component<Collider>(entity) : nullptr;
                if (body == nullptr || collider == nullptr || !(*body == record.settings) || !(*collider == record.collider)) {
                    gone.push_back(entityId);
                } else if (!sameScale(scene.worldTransform(entity).scale, record.scale)) {
                    gone.push_back(entityId);
                } else if (body->type == BodyType::Dynamic && !scene.parent(entity).isNull()) {
                    gone.push_back(entityId);
                    refuse(entity, "a dynamic body cannot have a parent");
                }
            }
            for (const uint32_t entity : gone) remove(entity);

            // Entities that have a RigidBody and a Collider and no body yet get one.
            std::vector<std::pair<EntityId, std::pair<RigidBody, Collider>>> wanted;
            for (const auto [handle, body, collider] : scene.registry().view<const RigidBody, const Collider>().each()) {
                const EntityId entity{static_cast<uint32_t>(entt::to_integral(handle))};
                if (bodies.count(key(entity)) == 0) wanted.push_back({entity, {body, collider}});
            }
            for (const auto& [entity, parts] : wanted) {
                try {
                    make(entity, parts.first, parts.second);
                    refused.erase(key(entity));
                } catch (const std::exception& error) {
                    refuse(entity, error.what());
                }
            }
            // An entity that lost its RigidBody can be refused again if it gets it back.
            for (auto it = refused.begin(); it != refused.end();) {
                const EntityId entity{*it};
                it = scene.exists(entity) && scene.has<RigidBody>(entity) ? std::next(it) : refused.erase(it);
            }
        }

        void refuse(EntityId entity, const char* reason)
        {
            if (!refused.insert(key(entity)).second) return; // said already
            LENS_LOG(warn, "Entity '{}' has a RigidBody but gets no body: {}", scene.exists(entity) ? scene.name(entity) : "?", reason);
        }

        BodyRecord* recordOf(EntityId entity)
        {
            const auto found = bodies.find(key(entity));
            return found == bodies.end() ? nullptr : &found->second;
        }
        const BodyRecord* recordOf(EntityId entity) const
        {
            const auto found = bodies.find(key(entity));
            return found == bodies.end() ? nullptr : &found->second;
        }

        // The body of an entity that has just got a RigidBody, made now; throws if the entity is not a dynamic body.
        BodyRecord& dynamicBody(EntityId entity, const char* what)
        {
            if (!scene.exists(entity)) throw std::invalid_argument(std::string(what) + ": the entity does not exist");
            if (recordOf(entity) == nullptr) reconcile();
            BodyRecord* record = recordOf(entity);
            if (record == nullptr || record->settings.type != BodyType::Dynamic) {
                throw std::invalid_argument(std::string(what) + ": the entity is not a dynamic rigid body (it needs a RigidBody of type Dynamic and a Collider)");
            }
            return *record;
        }
    };

    RigidBodyWorld::RigidBodyWorld(SceneImpl& scene) : impl_(std::make_unique<Impl>(scene)) {}

    RigidBodyWorld::~RigidBodyWorld() = default;

    // --- Threads ----------------------------------------------------------------------------------------------------

    void RigidBodyWorld::setThreads(int threads)
    {
        Impl& world = *impl_;
        const int wanted = std::max(threads, 1);
        if (wanted == world.threadCount) return;
        world.jobs.SetNumThreads(wanted - 1); // the thread that steps is one of them: it runs jobs too while it waits for the others
        world.threadCount = wanted;
    }

    int RigidBodyWorld::threads() const { return impl_->threadCount; }

    // --- Capacity ---------------------------------------------------------------------------------------------------

    void RigidBodyWorld::setMaxBodies(int maxBodies)
    {
        Impl& world = *impl_;
        const int wanted = std::max(maxBodies, 1);
        if (wanted == world.maxBodies) return;
        // The simulation is made again with the room asked for. The bodies go with the old one and the next step makes them again from their entities, where the entities are now: their
        // speeds are lost, which is why this is for the settings of a game and not for something done every frame.
        const JPH::Vec3 gravity = world.system->GetGravity();
        world.destroyBodies();
        world.refused.clear();
        world.makeSystem(wanted, gravity);
    }

    int RigidBodyWorld::maxBodies() const { return impl_->maxBodies; }

    // --- Stepping ---------------------------------------------------------------------------------------------------

    void RigidBodyWorld::step(double seconds)
    {
        Impl& world = *impl_;
        world.reconcile();

        // What the entities say goes in.
        for (auto& [entityId, record] : world.bodies) {
            const EntityId entity{entityId};
            const Pose now = world.poseOf(entity);
            switch (record.settings.type) {
                case BodyType::Kinematic:
                    // Moved to where its entity is, over this step: the speed it needs to get there is what shoves the bodies in its way.
                    world.interface().MoveKinematic(record.id, toJolt(now.position), toJolt(now.rotation), static_cast<float>(seconds));
                    break;
                case BodyType::Static:
                    if (!samePose(now, record.current)) {
                        world.interface().SetPositionAndRotation(record.id, toJolt(now.position), toJolt(now.rotation), JPH::EActivation::DontActivate);
                        record.current = record.previous = now;
                    }
                    break;
                case BodyType::Dynamic:
                    if (!samePose(now, record.written)) { // somebody moved the entity: the body goes there too
                        world.interface().SetPositionAndRotation(record.id, toJolt(now.position), toJolt(now.rotation), JPH::EActivation::Activate);
                        record.current = record.previous = record.written = now;
                    }
                    break;
            }
        }

        world.system->Update(static_cast<float>(seconds), 1, world.temporary.get(), &world.jobs);

        for (auto& [entityId, record] : world.bodies) {
            if (record.settings.type != BodyType::Dynamic) continue;
            JPH::RVec3 position;
            JPH::Quat rotation;
            world.interface().GetPositionAndRotation(record.id, position, rotation);
            record.previous = record.current;
            record.current = {fromJolt(position), fromJolt(rotation)};
            record.hasStepped = true;
        }
    }

    void RigidBodyWorld::interpolate(float alpha)
    {
        Impl& world = *impl_;
        const float t = std::clamp(alpha, 0.0f, 1.0f);
        for (auto& [entityId, record] : world.bodies) {
            if (record.settings.type != BodyType::Dynamic || !record.hasStepped) continue;
            const EntityId entity{entityId};
            if (!world.scene.exists(entity)) continue;
            const Pose drawn{record.previous.position + (record.current.position - record.previous.position) * t, slerp(record.previous.rotation, record.current.rotation, t)};
            Transform& place = world.scene.transform(entity); // a dynamic body has no parent, so its Transform is its place in the world
            place.position = drawn.position;
            place.rotation = drawn.rotation;
            record.written = drawn;
        }
    }

    // --- Gravity, forces, speeds ------------------------------------------------------------------------------------

    void RigidBodyWorld::setGravity(const Vec3& gravity)
    {
        impl_->system->SetGravity(toJolt(gravity));
        // Bodies that were at rest would stay asleep, as if the gravity had not changed: they are woken so that they feel it.
        for (const auto& [entity, record] : impl_->bodies) {
            if (record.settings.type == BodyType::Dynamic) impl_->interface().ActivateBody(record.id);
        }
    }
    Vec3 RigidBodyWorld::gravity() const { return fromJolt(impl_->system->GetGravity()); }

    void RigidBodyWorld::addForce(EntityId entity, const Vec3& force)
    {
        impl_->interface().AddForce(impl_->dynamicBody(entity, "addForce").id, toJolt(force));
    }
    void RigidBodyWorld::addImpulse(EntityId entity, const Vec3& impulse)
    {
        impl_->interface().AddImpulse(impl_->dynamicBody(entity, "addImpulse").id, toJolt(impulse));
    }
    void RigidBodyWorld::addTorque(EntityId entity, const Vec3& torque)
    {
        impl_->interface().AddTorque(impl_->dynamicBody(entity, "addTorque").id, toJolt(torque));
    }
    void RigidBodyWorld::setVelocity(EntityId entity, const Vec3& velocity)
    {
        impl_->interface().SetLinearVelocity(impl_->dynamicBody(entity, "setVelocity").id, toJolt(velocity));
    }
    void RigidBodyWorld::setAngularVelocity(EntityId entity, const Vec3& spin)
    {
        impl_->interface().SetAngularVelocity(impl_->dynamicBody(entity, "setAngularVelocity").id, toJolt(spin));
    }

    Vec3 RigidBodyWorld::velocity(EntityId entity) const
    {
        const BodyRecord* record = impl_->recordOf(entity);
        return record != nullptr && record->settings.type != BodyType::Static ? fromJolt(impl_->interface().GetLinearVelocity(record->id)) : Vec3{};
    }

    Vec3 RigidBodyWorld::angularVelocity(EntityId entity) const
    {
        const BodyRecord* record = impl_->recordOf(entity);
        return record != nullptr && record->settings.type != BodyType::Static ? fromJolt(impl_->interface().GetAngularVelocity(record->id)) : Vec3{};
    }

    bool RigidBodyWorld::isSleeping(EntityId entity) const
    {
        const BodyRecord* record = impl_->recordOf(entity);
        return record != nullptr && record->settings.type == BodyType::Dynamic && !impl_->interface().IsActive(record->id);
    }

    size_t RigidBodyWorld::bodyCount() const { return impl_->bodies.size(); }
    size_t RigidBodyWorld::awakeBodyCount() const { return impl_->system->GetNumActiveBodies(JPH::EBodyType::RigidBody); }
    bool RigidBodyWorld::hasBody(EntityId entity) const { return impl_->recordOf(entity) != nullptr; }

} // Lens::Internal

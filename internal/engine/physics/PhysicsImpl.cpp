#include "engine/physics/PhysicsImpl.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include "util/diagnostics/Errors.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        constexpr float skin = 1e-3f;            // a moved character stops this far from what it hit, so the next move does not start touching
        constexpr float pushOut = 1e-4f;         // and a character that is inside something is pushed this much further than needed
        constexpr int slideSteps = 4;            // how many things a move can meet before it gives up on what is left of it
        constexpr int pushOutSteps = 4;
        constexpr float groundNormal = 0.7f;     // a surface whose normal points up this much is ground

        uint32_t idOf(EntityId entity) { return entity.id; }

        // The ray the caller gave, with a direction of length 1, or false for one with no direction.
        bool unitRay(const Ray& ray, Vec3* direction)
        {
            const float length2 = lengthSquared(ray.direction);
            if (!(length2 > 1e-12f) || !std::isfinite(length2)) return false;
            *direction = ray.direction / std::sqrt(length2);
            return true;
        }

        bool finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

    } // namespace

    std::vector<PhysicsImpl::Item> PhysicsImpl::gather() const
    {
        std::vector<Item> items;
        gatherInto(items);
        return items;
    }

    void PhysicsImpl::gatherInto(std::vector<Item>& items) const
    {
        items.clear();
        for (const auto [handle, collider] : scene_.registry().view<const Collider>().each()) {
            Item item;
            item.entity = EntityId{static_cast<uint32_t>(entt::to_integral(handle))};
            item.shape = makeShape(collider, scene_.worldMatrixOf(handle));
            item.bounds = boundsOf(item.shape);
            item.trigger = collider.trigger;
            item.layer = collider.layer;
            item.mask = collider.mask;
            item.hasObject = scene_.object(item.entity) != nullptr;
            const RigidBody* body = scene_.component<RigidBody>(item.entity);
            item.dynamicBody = body != nullptr && body->type == BodyType::Dynamic;
            items.push_back(item);
        }
    }

    // What a query needs of each collider: the ones in the layers it asks for, placed in the world. The shape and the box are made only for those (a query for one layer does not pay for the
    // others), and nothing is kept: the colliders are visited where they are, so a query allocates nothing for them.
    template <typename Visit>
    void PhysicsImpl::forEachCollider(uint32_t layers, Visit&& visit) const
    {
        for (const auto [handle, collider] : scene_.registry().view<const Collider>().each()) {
            if ((collider.layer & layers) == 0) continue;
            Item item;
            item.entity = EntityId{static_cast<uint32_t>(entt::to_integral(handle))};
            item.shape = makeShape(collider, scene_.worldMatrixOf(handle));
            item.bounds = boundsOf(item.shape);
            item.trigger = collider.trigger;
            item.layer = collider.layer;
            item.mask = collider.mask;
            visit(item);
        }
    }

    bool PhysicsImpl::seesEachOther(const Item& a, const Item& b)
    {
        return (a.layer & b.mask) != 0 && (b.layer & a.mask) != 0;
    }

    // --- Rays and sweeps --------------------------------------------------------------------------------------------

    bool PhysicsImpl::raycast(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hit) const
    {
        RayHit nearest;
        const size_t count = raycastAll(ray, maxDistance, mask, &nearest, 1);
        if (count == 0) return false;
        if (hit != nullptr) *hit = nearest;
        return true;
    }

    size_t PhysicsImpl::raycastAll(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hits, size_t capacity) const
    {
        Vec3 direction;
        if (!unitRay(ray, &direction) || !finite(ray.origin) || !(maxDistance >= 0.0f)) return 0;
        std::vector<RayHit> found;
        forEachCollider(mask, [&](const Item& item) {
            if (item.trigger) return;
            float distance = 0.0f;
            Vec3 normal;
            if (rayVsShape(item.shape, ray.origin, direction, maxDistance, &distance, &normal)) {
                found.push_back({item.entity, ray.origin + direction * distance, normal, distance});
            }
        });
        std::stable_sort(found.begin(), found.end(), [](const RayHit& a, const RayHit& b) { return a.distance < b.distance; });
        for (size_t i = 0; i < found.size() && i < capacity && hits != nullptr; ++i) hits[i] = found[i];
        return found.size();
    }

    bool PhysicsImpl::sphereCast(const Vec3& origin, float radius, const Vec3& direction, float maxDistance, uint32_t mask, RayHit* hit) const
    {
        Vec3 unit;
        if (!unitRay({origin, direction}, &unit) || !finite(origin) || !(maxDistance >= 0.0f) || !(radius >= 0.0f)) return false;
        bool found = false;
        RayHit nearest;
        nearest.distance = maxDistance;
        forEachCollider(mask, [&](const Item& item) {
            if (item.trigger) return;
            float distance = 0.0f;
            Vec3 normal;
            if (sweepVsShape(item.shape, origin, origin, radius, unit, maxDistance, &distance, &normal) && (!found || distance < nearest.distance)) {
                found = true;
                nearest = {item.entity, origin + unit * distance, normal, distance};
            }
        });
        if (found && hit != nullptr) {
            // The place of the touch is on the thing that was hit, not at the middle of the sphere: one radius back along the way the surface faces.
            nearest.point = nearest.point - nearest.normal * radius;
            *hit = nearest;
        }
        return found;
    }

    // --- Overlaps ---------------------------------------------------------------------------------------------------

    size_t PhysicsImpl::overlapping(const Shape& shape, uint32_t mask, EntityId* out, size_t capacity) const
    {
        const Aabb bounds = boundsOf(shape);
        size_t count = 0;
        forEachCollider(mask, [&](const Item& item) {
            if (!boundsOverlap(bounds, item.bounds) || !shapesOverlap(shape, item.shape)) return;
            if (out != nullptr && count < capacity) out[count] = item.entity;
            ++count;
        });
        return count;
    }

    size_t PhysicsImpl::overlapSphere(const Vec3& center, float radius, uint32_t mask, EntityId* out, size_t capacity) const
    {
        if (!finite(center) || !(radius >= 0.0f)) return 0;
        return overlapping(makeSphere(center, radius), mask, out, capacity);
    }

    size_t PhysicsImpl::overlapBox(const Transform& box, const Vec3& halfExtents, uint32_t mask, EntityId* out, size_t capacity) const
    {
        if (!finite(box.position) || !finite(halfExtents)) return 0;
        const Vec3 half{halfExtents.x * box.scale.x, halfExtents.y * box.scale.y, halfExtents.z * box.scale.z};
        return overlapping(makeBox(box.position, box.rotation, half), mask, out, capacity);
    }

    size_t PhysicsImpl::overlapCapsule(const Vec3& from, const Vec3& to, float radius, uint32_t mask, EntityId* out, size_t capacity) const
    {
        if (!finite(from) || !finite(to) || !(radius >= 0.0f)) return 0;
        return overlapping(makeCapsule(from, to, radius), mask, out, capacity);
    }

    bool PhysicsImpl::overlaps(EntityId first, EntityId second) const
    {
        if (!scene_.exists(first) || !scene_.exists(second)) return false;
        const Collider* a = scene_.component<Collider>(first);
        const Collider* b = scene_.component<Collider>(second);
        if (a == nullptr || b == nullptr) return false;
        return shapesOverlap(makeShape(*a, scene_.worldMatrix(first)), makeShape(*b, scene_.worldMatrix(second)));
    }

    // --- The screen -------------------------------------------------------------------------------------------------

    bool PhysicsImpl::screenRay(const Vec2& screenPoint, Ray* ray) const
    {
        const EntityId camera = scene_.activeCamera();
        if (!scene_.hasCamera(camera) || ray == nullptr) return false;
        const Size screen = canvas_.size();
        if (!(screen.width > 0.0f) || !(screen.height > 0.0f)) return false;

        const CameraSettings settings = scene_.camera(camera);
        const Transform place = scene_.worldTransform(camera);
        const float reach = std::tan(settings.fovY.radians() * 0.5f);
        const float aspect = screen.width / screen.height;
        // In the camera's own space: it looks down -Z, x is to the right, y up; the screen's y goes down.
        const float x = (2.0f * screenPoint.x / screen.width - 1.0f) * aspect * reach;
        const float y = (1.0f - 2.0f * screenPoint.y / screen.height) * reach;
        ray->origin = place.position;
        ray->direction = normalize(place.rotation * Vec3{x, y, -1.0f});
        return true;
    }

    // --- Moving a character -----------------------------------------------------------------------------------------

    bool PhysicsImpl::move(EntityId entity, const Vec3& motion, MoveResult* result)
    {
        thread_.check("Physics::move");
        return guarded(false, [&] {
            if (!scene_.exists(entity)) throw std::invalid_argument("move: the entity does not exist");
            const Collider* collider = scene_.component<Collider>(entity);
            if (collider == nullptr || collider->shape == ColliderShape::Box) {
                throw std::invalid_argument("move: the entity needs a sphere or a capsule collider (a box cannot be moved along walls)");
            }
            if (!finite(motion)) throw std::invalid_argument("move: the motion is not a number");

            const Mat4 world = scene_.worldMatrix(entity);
            const Shape mover = makeShape(*collider, world);

            // What can stop it: solid colliders in the groups it looks at, other than the entity's own and those of the entities below it.
            std::set<uint32_t> own{idOf(entity)};
            std::vector<EntityId> stack = scene_.children(entity);
            while (!stack.empty()) {
                const EntityId below = stack.back();
                stack.pop_back();
                own.insert(idOf(below));
                for (const EntityId child : scene_.children(below)) stack.push_back(child);
            }
            // Only what the mover can reach is looked at: the box around it, grown by the length of the motion and by what being pushed out of something can add (each of the push-out steps moves it
            // at most a radius and a little), covers everything its sweeps and its push-outs can touch. The sweeps and the signed distances are the expensive part, so most colliders never get to them.
            Aabb reach = boundsOf(mover);
            const float margin = ::Lens::length(motion) + static_cast<float>(pushOutSteps) * (mover.radius + pushOut) + 2.0f * skin;
            reach.min = reach.min - Vec3{margin, margin, margin};
            reach.max = reach.max + Vec3{margin, margin, margin};
            std::vector<Item> blockers;
            for (const Item& item : gather()) {
                // Dynamic bodies are not walls: a character goes into them and the simulation pushes them out of its way (it is a kinematic body for them).
                if (!item.trigger && !item.dynamicBody && own.count(idOf(item.entity)) == 0 && (item.layer & collider->mask) != 0 && boundsOverlap(reach, item.bounds)) blockers.push_back(item);
            }

            MoveResult outcome;
            Vec3 shift;
            const auto touched = [&](const Vec3& normal, EntityId other) {
                outcome.collided = true;
                outcome.normal = normal;
                outcome.entity = other;
                ++outcome.contacts;
                if (normal.y >= groundNormal) outcome.grounded = true;
            };

            // First out of whatever it is inside, so a character that was put into a wall is not stuck in it.
            for (int step = 0; step < pushOutSteps; ++step) {
                bool pushed = false;
                for (const Item& blocker : blockers) {
                    const SegmentContact contact = segmentVsShape(blocker.shape, mover.a + shift, mover.b + shift);
                    const float inside = mover.radius - contact.distance;
                    if (inside > 0.0f) {
                        shift += contact.normal * (inside + pushOut);
                        touched(contact.normal, blocker.entity);
                        pushed = true;
                    }
                }
                if (!pushed) break;
            }

            // Then along the motion, sliding: what is left of it after a touch is what goes along the surface.
            Vec3 remaining = motion;
            for (int step = 0; step < slideSteps; ++step) {
                const float length = ::Lens::length(remaining);
                if (length < 1e-8f) break;
                const Vec3 direction = remaining / length;

                float nearest = length;
                Vec3 normal;
                EntityId other;
                bool hit = false;
                for (const Item& blocker : blockers) {
                    float distance = 0.0f;
                    Vec3 faces;
                    if (sweepVsShape(blocker.shape, mover.a + shift, mover.b + shift, mover.radius, direction, length, &distance, &faces) && distance <= nearest) {
                        if (!hit || distance < nearest) {
                            hit = true;
                            nearest = distance;
                            normal = faces;
                            other = blocker.entity;
                        }
                    }
                }
                if (!hit) {
                    shift += remaining;
                    break;
                }
                const float advance = std::max(nearest - skin, 0.0f);
                shift += direction * advance;
                touched(normal, other);
                remaining = direction * (length - advance);
                const float into = dot(remaining, normal);
                if (into < 0.0f) remaining -= normal * into; // only what goes along the surface is left
            }

            // Where the entity goes: in the world by `shift`, which is in its parent's space a different number when the parent is turned or scaled.
            Transform& place = scene_.transform(entity);
            const Vec3 worldNow = world[3].xyz();
            const Vec3 worldThen = worldNow + shift;
            const EntityId parent = scene_.parent(entity);
            place.position = parent.isNull() ? worldThen : scene_.worldMatrix(parent).inverse().transformPoint(worldThen);

            outcome.position = worldThen;
            outcome.moved = shift;
            if (result != nullptr) *result = outcome;
            return true;
        });
    }

    // --- Rigid bodies -----------------------------------------------------------------------------------------------

    void PhysicsImpl::setGravity(const Vec3& gravity)
    {
        thread_.check("Physics::setGravity");
        if (finite(gravity)) bodies_.setGravity(gravity);
    }

    Vec3 PhysicsImpl::gravity() const { return bodies_.gravity(); }

    bool PhysicsImpl::addForce(EntityId entity, const Vec3& force)
    {
        thread_.check("Physics::addForce");
        return guarded(false, [&] { if (!finite(force)) throw std::invalid_argument("addForce: the force is not a number"); bodies_.addForce(entity, force); return true; });
    }

    bool PhysicsImpl::addImpulse(EntityId entity, const Vec3& impulse)
    {
        thread_.check("Physics::addImpulse");
        return guarded(false, [&] { if (!finite(impulse)) throw std::invalid_argument("addImpulse: the impulse is not a number"); bodies_.addImpulse(entity, impulse); return true; });
    }

    bool PhysicsImpl::addTorque(EntityId entity, const Vec3& torque)
    {
        thread_.check("Physics::addTorque");
        return guarded(false, [&] { if (!finite(torque)) throw std::invalid_argument("addTorque: the torque is not a number"); bodies_.addTorque(entity, torque); return true; });
    }

    bool PhysicsImpl::setVelocity(EntityId entity, const Vec3& velocity)
    {
        thread_.check("Physics::setVelocity");
        return guarded(false, [&] { if (!finite(velocity)) throw std::invalid_argument("setVelocity: the velocity is not a number"); bodies_.setVelocity(entity, velocity); return true; });
    }

    bool PhysicsImpl::setAngularVelocity(EntityId entity, const Vec3& spin)
    {
        thread_.check("Physics::setAngularVelocity");
        return guarded(false, [&] { if (!finite(spin)) throw std::invalid_argument("setAngularVelocity: the spin is not a number"); bodies_.setAngularVelocity(entity, spin); return true; });
    }

    Vec3 PhysicsImpl::velocity(EntityId entity) const { return bodies_.velocity(entity); }
    Vec3 PhysicsImpl::angularVelocity(EntityId entity) const { return bodies_.angularVelocity(entity); }
    bool PhysicsImpl::isSleeping(EntityId entity) const { return bodies_.isSleeping(entity); }

    // --- Events -----------------------------------------------------------------------------------------------------

    void PhysicsImpl::updateEvents()
    {
        gatherInto(items_);

        // Only a pair with an entity that has an object can make an event (nobody is there to be told otherwise), so only those pairs are looked at: for each entity with an object, every other
        // collider. A rigid body that nothing listens to costs the pass a gather and nothing more, however many there are: looking at every pair of colliders was the cost of this pass, and grew with the
        // square of the bodies (4.5 million pairs for 3000 bodies). A pair of two entities that both have objects is looked at once, from the one that comes first.
        withObject_.clear();
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].hasObject) withObject_.push_back(i);
        }
        now_.clear();
        for (const size_t i : withObject_) {
            for (size_t j = 0; j < items_.size(); ++j) {
                if (j == i || (j < i && items_[j].hasObject)) continue;
                const Item& a = items_[std::min(i, j)];
                const Item& b = items_[std::max(i, j)];
                if (!seesEachOther(a, b) || !boundsOverlap(a.bounds, b.bounds) || !shapesOverlap(a.shape, b.shape)) continue;
                const uint32_t first = idOf(a.entity);
                const uint32_t second = idOf(b.entity);
                now_.push_back({std::min(first, second), std::max(first, second), a.trigger || b.trigger});
            }
        }
        std::sort(now_.begin(), now_.end(), comesBefore);

        // What is new, what goes on, and what is over; then the entities are told (they may destroy things, so the list is made first). In the order of the pairs, the new and the continuing ones
        // first and the ones that are over after them.
        const auto contains = [](const std::vector<TouchingPair>& sorted, const TouchingPair& pair) {
            const auto found = std::lower_bound(sorted.begin(), sorted.end(), pair, comesBefore);
            return found != sorted.end() && !comesBefore(pair, *found);
        };
        events_.clear();
        for (const TouchingPair& pair : now_) {
            const Touch touch = contains(touching_, pair) ? Touch::Stay : Touch::Enter;
            events_.push_back({EntityId{pair.first}, EntityId{pair.second}, touch, pair.trigger});
            events_.push_back({EntityId{pair.second}, EntityId{pair.first}, touch, pair.trigger});
        }
        for (const TouchingPair& pair : touching_) {
            if (contains(now_, pair)) continue;
            events_.push_back({EntityId{pair.first}, EntityId{pair.second}, Touch::Exit, pair.trigger});
            events_.push_back({EntityId{pair.second}, EntityId{pair.first}, Touch::Exit, pair.trigger});
        }
        touching_.swap(now_); // what touches now is what touched at the last update, next time; the old list is the room for the next

        for (const Event& event : events_) dispatch(event);
        scene_.flushDestroyed();
    }

    void PhysicsImpl::dispatch(const Event& event)
    {
        if (!scene_.exists(event.self)) return;
        Entity* object = scene_.object(event.self);
        if (object == nullptr) return;
        switch (event.touch) {
            case Touch::Enter: event.trigger ? object->onTriggerEnter(event.other) : object->onCollisionEnter(event.other); break;
            case Touch::Stay: event.trigger ? object->onTriggerStay(event.other) : object->onCollisionStay(event.other); break;
            case Touch::Exit: event.trigger ? object->onTriggerExit(event.other) : object->onCollisionExit(event.other); break;
        }
    }

} // Lens::Internal

#include "Behaviours.hpp"

#include <algorithm>
#include <cmath>
#include "Collision.hpp"

namespace Collector {

    namespace {

        float stepOf(const Lens::ScriptContext& context)
        {
            return std::min(static_cast<float>(context.deltaTime), maxTimeStep);
        }

        bool anyDown(const Lens::Input& input, Lens::Key first, Lens::Key second)
        {
            return input.isDown(first) || input.isDown(second);
        }

    } // namespace

    Lens::Vec2 readMoveDirection(const Lens::Input& input)
    {
        Lens::Vec2 direction;
        if (anyDown(input, Lens::Key::W, Lens::Key::Up)) direction.y -= 1.0f;
        if (anyDown(input, Lens::Key::S, Lens::Key::Down)) direction.y += 1.0f;
        if (anyDown(input, Lens::Key::A, Lens::Key::Left)) direction.x -= 1.0f;
        if (anyDown(input, Lens::Key::D, Lens::Key::Right)) direction.x += 1.0f;
        return normalize(direction); // opposite keys cancel out; the zero vector stays zero
    }

    void PlayerController::onUpdate(Lens::ScriptContext& context)
    {
        if (!enabled_) {
            return;
        }
        const float dt = stepOf(context);
        const Lens::Vec2 direction = readMoveDirection(context.input);
        if (lengthSquared(direction) == 0.0f) {
            return;
        }

        Lens::Transform& transform = context.transform();

        const Lens::Vec2 moved = groundPosition(transform.position) + direction * (config_.speed * dt);
        const Lens::Vec2 inside = clampToArena(moved, config_.halfExtent, config_.radius);
        transform.position = {inside.x, config_.groundHeight, inside.y};

        // Face the direction of travel: the forward vector (-Z) turned by `yaw` about Y points along (-sin, -cos).
        const float yaw = std::atan2(-direction.x, -direction.y);
        const Lens::Quat target = Lens::Quat::angleAxis(Lens::Angle::radians(yaw), Lens::Vec3::unitY());
        const float blend = 1.0f - std::exp(-config_.turnRate * dt); // the same turn speed at any frame rate
        transform.rotation = slerp(transform.rotation, target, blend);
    }

    void Spinner::onUpdate(Lens::ScriptContext& context)
    {
        const auto time = static_cast<float>(context.time);
        Lens::Transform& transform = context.transform();
        Lens::Angle turned = Lens::Angle::degrees(config_.degreesPerSecond * time);
        turned += Lens::Angle::radians(config_.phase);
        transform.rotation = Lens::Quat::angleAxis(turned, Lens::Vec3::unitY());
        transform.position.y = config_.baseHeight + config_.bobHeight * std::sin(time * config_.bobSpeed + config_.phase);
    }

    void Attached::onUpdate(Lens::ScriptContext& context)
    {
        if (!context.scene.exists(parent_)) {
            return;
        }
        context.transform() = Lens::Transform::fromMatrix(context.scene.transform(parent_).matrix() * local_.matrix());
    }

    void Patrol::onUpdate(Lens::ScriptContext& context)
    {
        const auto time = static_cast<float>(context.time);
        Lens::Transform& transform = context.transform();
        const Lens::Vec2 ground = path_.positionAt(time);
        transform.position = {ground.x, height_, ground.y};
        transform.rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(time * 45.0f), Lens::Vec3::unitY());
    }

    void ChaseCamera::onUpdate(Lens::ScriptContext& context)
    {
        if (!context.scene.exists(target_)) {
            return;
        }
        const Lens::Vec3 focus = context.scene.transform(target_).position;
        Lens::Transform& transform = context.transform();

        const float blend = 1.0f - std::exp(-config_.stiffness * stepOf(context));
        transform.position = Lens::lerp(transform.position, focus + config_.offset, blend);
        transform.rotation = Lens::Quat::lookRotation(focus - transform.position);
    }

} // Collector

#include "Behaviours.hpp"

#include <algorithm>
#include <cmath>
#include "Collision.hpp"

namespace Collector {

    namespace {

        float stepOf(double deltaTime)
        {
            return std::min(static_cast<float>(deltaTime), maxTimeStep);
        }

    } // namespace

    Lens::Vec2 readMoveDirection(const Lens::Actions& actions, Lens::ActionHandle moveX, Lens::ActionHandle moveY)
    {
        return actions.vector(moveX, moveY); // opposite keys cancel out; the zero vector stays zero; diagonals are not longer than 1
    }

    void PlayerController::onUpdate()
    {
        if (!enabled_) {
            return;
        }
        const float dt = stepOf(deltaTime());
        const Lens::Vec2 direction = readMoveDirection(actions(), config_.moveX, config_.moveY);
        if (lengthSquared(direction) == 0.0f) {
            return;
        }

        Lens::Transform& transform = this->transform();

        physics().move(id(), {direction.x * config_.speed * dt, 0.0f, direction.y * config_.speed * dt}, nullptr); // stopped and slid by the walls
        transform.position.y = config_.groundHeight;

        // Face the direction of travel: the forward vector (-Z) turned by `yaw` about Y points along (-sin, -cos).
        const float yaw = std::atan2(-direction.x, -direction.y);
        const Lens::Quat target = Lens::Quat::angleAxis(Lens::Angle::radians(yaw), Lens::Vec3::unitY());
        const float blend = 1.0f - std::exp(-config_.turnRate * dt); // the same turn speed at any frame rate
        transform.rotation = slerp(transform.rotation, target, blend);
    }

    void CrateSound::onCollisionEnter(Lens::EntityId /*other*/)
    {
        if (!sound_.valid() || time() - lastKnock_ < pause) {
            return;
        }
        lastKnock_ = time();
        audio_.playAt(sound_, transform().position, {.volume = 0.7f, .minDistance = 4.0f, .maxDistance = 40.0f});
    }

    void Spinner::onUpdate()
    {
        const auto now = static_cast<float>(time());
        Lens::Transform& transform = this->transform();
        Lens::Angle turned = Lens::Angle::degrees(config_.degreesPerSecond * now);
        turned += Lens::Angle::radians(config_.phase);
        transform.rotation = Lens::Quat::angleAxis(turned, Lens::Vec3::unitY());
        transform.position.y = config_.baseHeight + config_.bobHeight * std::sin(now * config_.bobSpeed + config_.phase);
    }

    void Patrol::onUpdate()
    {
        const auto now = static_cast<float>(time());
        Lens::Transform& transform = this->transform();
        const Lens::Vec2 ground = path_.positionAt(now);
        transform.position = {ground.x, height_, ground.y};
        transform.rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(now * 45.0f), Lens::Vec3::unitY());
    }

    void ChaseCamera::onUpdate()
    {
        if (!scene().exists(target_)) {
            return;
        }
        const Lens::Vec3 focus = scene().transform(target_).position;
        Lens::Transform& transform = this->transform();

        const float blend = 1.0f - std::exp(-config_.stiffness * stepOf(deltaTime()));
        transform.position = Lens::lerp(transform.position, focus + config_.offset, blend);
        transform.rotation = Lens::Quat::lookRotation(focus - transform.position);
    }

} // Collector

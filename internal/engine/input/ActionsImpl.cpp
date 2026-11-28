#include "engine/input/ActionsImpl.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include "engine/input/InputNames.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/diagnostics/Log.hpp"
#include "util/files/Text.hpp"

namespace Lens::Internal {

    namespace {

        constexpr float axisDownLevel = 0.5f;     // an axis counts as down from half way
        constexpr float rebindAxisLevel = 0.7f;   // a stick has to be pushed this far to be the answer of a rebinding
        constexpr float stickRestLevel = 0.5f;    // and a stick that was held when it started has to come back below this first

        bool sameSources(const std::vector<InputSource>& a, const std::vector<InputSource>& b)
        {
            return a == b;
        }

    } // namespace

    // --- Defining -----------------------------------------------------------------------------------------------

    std::vector<InputSource> ActionsImpl::forKind(std::vector<InputSource> sources, ActionKind kind)
    {
        if (kind == ActionKind::Button) {
            for (InputSource& source : sources) source.scale = 1.0f;
        }
        return sources;
    }

    ActionHandle ActionsImpl::define(const char* name, ActionKind kind, const char* description, const InputSource* defaults, size_t count)
    {
        thread_.check("Actions::define");
        return guarded(ActionHandle{}, [&] {
            const std::string text = textOf(name);
            if (text.empty()) throw std::invalid_argument("An action needs a name");
            if (defaults == nullptr && count > 0) throw std::invalid_argument("define: the list of bindings is null");

            if (const ActionHandle existing = find(text.c_str()); existing.valid()) {
                if (actions_[existing.index].kind != kind) throw std::invalid_argument("The action '" + text + "' is defined already, as the other kind (button or axis)");
                return existing; // the first definition stays
            }

            Action action;
            action.name = text;
            action.description = textOf(description);
            action.kind = kind;
            action.defaults = forKind(std::vector<InputSource>(defaults, defaults + count), kind);
            action.bindings = action.defaults;
            if (const auto kept = pending_.find(text); kept != pending_.end()) {
                action.bindings = forKind(kept->second, kind); // the player's choice, read from the settings file before the game defined this
                pending_.erase(kept);
            }
            actions_.push_back(std::move(action));
            ++revision_;
            return ActionHandle{static_cast<uint32_t>(actions_.size() - 1), 1};
        });
    }

    const ActionsImpl::Action* ActionsImpl::find(ActionHandle action) const noexcept
    {
        if (!action.valid() || action.generation != 1 || action.index >= actions_.size()) return nullptr;
        return &actions_[action.index];
    }

    ActionsImpl::Action* ActionsImpl::find(ActionHandle action) noexcept
    {
        return const_cast<Action*>(static_cast<const ActionsImpl*>(this)->find(action));
    }

    ActionHandle ActionsImpl::find(const char* name) const
    {
        const std::string text = textOf(name);
        for (size_t i = 0; i < actions_.size(); ++i) {
            if (actions_[i].name == text) return ActionHandle{static_cast<uint32_t>(i), 1};
        }
        return {};
    }

    ActionHandle ActionsImpl::at(size_t index) const
    {
        return index < actions_.size() ? ActionHandle{static_cast<uint32_t>(index), 1} : ActionHandle{};
    }

    const char* ActionsImpl::name(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr ? found->name.c_str() : "";
    }

    const char* ActionsImpl::description(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr ? found->description.c_str() : "";
    }

    ActionKind ActionsImpl::kind(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr ? found->kind : ActionKind::Button;
    }

    // --- The state ----------------------------------------------------------------------------------------------

    bool ActionsImpl::isDown(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr && found->down;
    }

    bool ActionsImpl::wasPressed(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr && found->pressed;
    }

    bool ActionsImpl::wasReleased(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr && found->released;
    }

    float ActionsImpl::value(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr ? found->value : 0.0f;
    }

    void ActionsImpl::setMouse(float sensitivity, bool invertY)
    {
        mouseSensitivity_ = sensitivity;
        invertY_ = invertY;
    }

    void ActionsImpl::update()
    {
        if (rebind_.active) {
            const uint64_t before = revision_;
            const bool wasActive = rebind_.active;
            captureRebind();
            if (wasActive && (!rebind_.active || revision_ != before)) {
                // The press that answered (or cancelled) is not for the game: what is held is held, but for this frame nothing is pressed or released.
                for (Action& action : actions_) {
                    evaluate(action);
                    action.pressed = false;
                    action.released = false;
                }
                return;
            }
        }
        for (Action& action : actions_) evaluate(action);
    }

    // What every binding of an action says this frame, and what it comes to.
    void ActionsImpl::evaluate(Action& action)
    {
        float bounded = 0.0f;   // keys, buttons and sticks: kept within -1 to 1 together
        float unbounded = 0.0f; // the mouse: how far it moved, which may be a lot
        bool pressedEdge = false;
        bool releasedEdge = false;
        bool anyDown = false;

        for (const InputSource& source : action.bindings) {
            const auto code = static_cast<size_t>(source.code);
            bool down = false;
            float amount = 0.0f; // what this source gives, before its scale
            bool isMouseMove = false;
            switch (source.type) {
                case InputSource::Type::None: break;
                case InputSource::Type::Key:
                    if (code < static_cast<size_t>(Key::Count)) {
                        const Key key = static_cast<Key>(code);
                        down = input_.isDown(key);
                        pressedEdge = pressedEdge || input_.wasPressed(key);
                        releasedEdge = releasedEdge || input_.wasReleased(key);
                        amount = down ? 1.0f : 0.0f;
                    }
                    break;
                case InputSource::Type::MouseButton:
                    if (code < static_cast<size_t>(MouseButton::Count)) {
                        const MouseButton button = static_cast<MouseButton>(code);
                        down = input_.isDown(button);
                        pressedEdge = pressedEdge || input_.wasPressed(button);
                        releasedEdge = releasedEdge || input_.wasReleased(button);
                        amount = down ? 1.0f : 0.0f;
                    }
                    break;
                case InputSource::Type::GamepadButton:
                    if (code < static_cast<size_t>(GamepadButton::Count)) {
                        const GamepadButton button = static_cast<GamepadButton>(code);
                        for (int pad = 0; pad < maxGamepads; ++pad) {
                            down = down || input_.isDown(button, pad);
                            pressedEdge = pressedEdge || input_.wasPressed(button, pad);
                            releasedEdge = releasedEdge || input_.wasReleased(button, pad);
                        }
                        amount = down ? 1.0f : 0.0f;
                    }
                    break;
                case InputSource::Type::GamepadAxis:
                    if (code < static_cast<size_t>(GamepadAxis::Count)) {
                        for (int pad = 0; pad < maxGamepads; ++pad) { // the pad that is moved the most
                            const float moved = input_.axis(static_cast<GamepadAxis>(code), pad);
                            if (std::fabs(moved) > std::fabs(amount)) amount = moved;
                        }
                    }
                    break;
                case InputSource::Type::MouseAxis:
                    isMouseMove = true;
                    switch (static_cast<MouseAxis>(code)) {
                        case MouseAxis::MoveX: amount = input_.mouseDelta().x * mouseSensitivity_; break;
                        case MouseAxis::MoveY: amount = input_.mouseDelta().y * mouseSensitivity_ * (invertY_ ? -1.0f : 1.0f); break;
                        case MouseAxis::Scroll: amount = input_.scrollDelta(); break;
                    }
                    break;
            }

            const float contribution = amount * source.scale;
            if (action.kind == ActionKind::Button) {
                anyDown = anyDown || down || contribution >= axisDownLevel; // a trigger, the wheel: down from half way
            } else if (isMouseMove) {
                unbounded += contribution;
            } else {
                bounded += contribution;
            }
        }

        const bool wasDown = action.down;
        if (action.kind == ActionKind::Button) {
            action.value = anyDown ? 1.0f : 0.0f;
            action.down = anyDown;
        } else {
            action.value = std::clamp(bounded, -1.0f, 1.0f) + unbounded;
            action.down = std::fabs(action.value) >= axisDownLevel;
        }
        // Something went down or came up during the frame, or was down at the end of it and was not at the end of the last (a tap that is over before
        // the frame is read still counts, through the edges the input remembers).
        action.pressed = (action.down && !wasDown) || (action.kind == ActionKind::Button && pressedEdge);
        action.released = (!action.down && wasDown) || (action.kind == ActionKind::Button && releasedEdge && !action.down);
    }

    // --- The bindings -------------------------------------------------------------------------------------------

    size_t ActionsImpl::bindingCount(ActionHandle action) const
    {
        const Action* found = find(action);
        return found != nullptr ? found->bindings.size() : 0;
    }

    InputSource ActionsImpl::binding(ActionHandle action, size_t slot) const
    {
        const Action* found = find(action);
        return found != nullptr && slot < found->bindings.size() ? found->bindings[slot] : InputSource{};
    }

    bool ActionsImpl::setBindings(ActionHandle action, const InputSource* sources, size_t count)
    {
        thread_.check("Actions::setBindings");
        return guarded(false, [&] {
            Action* found = find(action);
            if (found == nullptr) throw std::invalid_argument("setBindings: the action does not exist");
            if (sources == nullptr && count > 0) throw std::invalid_argument("setBindings: the list of bindings is null");
            found->bindings = forKind(std::vector<InputSource>(sources, sources + count), found->kind);
            ++revision_;
            return true;
        });
    }

    bool ActionsImpl::resetBindings(ActionHandle action)
    {
        thread_.check("Actions::resetBindings");
        return guarded(false, [&] {
            Action* found = find(action);
            if (found == nullptr) throw std::invalid_argument("resetBindings: the action does not exist");
            found->bindings = found->defaults;
            ++revision_;
            return true;
        });
    }

    const char* ActionsImpl::bindingName(ActionHandle action, size_t slot) const
    {
        const Action* found = find(action);
        if (found == nullptr || slot >= found->bindings.size()) return "";
        found->names.resize(found->bindings.size());
        found->names[slot] = describeSource(found->bindings[slot]);
        return found->names[slot].c_str();
    }

    // --- Rebinding ----------------------------------------------------------------------------------------------

    bool ActionsImpl::startRebind(ActionHandle action, size_t slot)
    {
        thread_.check("Actions::startRebind");
        return guarded(false, [&] {
            if (find(action) == nullptr) throw std::invalid_argument("startRebind: the action does not exist");
            rebind_ = {true, action.index, slot, false};
            return true;
        });
    }

    void ActionsImpl::cancelRebind()
    {
        thread_.check("Actions::cancelRebind");
        rebind_.active = false;
    }

    // Looks for the press that answers a rebinding, at the start of a frame: the first key, mouse button or gamepad button that went down, or a stick that
    // was pushed far enough. Escape says no.
    void ActionsImpl::captureRebind()
    {
        // A stick that was held when the rebinding started is not an answer until it has been let go.
        bool sticksQuiet = true;
        for (int pad = 0; pad < maxGamepads; ++pad) {
            for (size_t axis = 0; axis < static_cast<size_t>(GamepadAxis::Count); ++axis) {
                if (std::fabs(input_.axis(static_cast<GamepadAxis>(axis), pad)) >= stickRestLevel) sticksQuiet = false;
            }
        }
        if (sticksQuiet) rebind_.sticksRested = true;

        for (size_t key = 0; key < static_cast<size_t>(Key::Count); ++key) {
            if (!input_.wasPressed(static_cast<Key>(key))) continue;
            if (static_cast<Key>(key) == Key::Escape) {
                rebind_.active = false;
                return;
            }
            finishRebind(InputSource(static_cast<Key>(key)), 0.0f);
            return;
        }
        for (size_t button = 0; button < static_cast<size_t>(MouseButton::Count); ++button) {
            if (input_.wasPressed(static_cast<MouseButton>(button))) {
                finishRebind(InputSource(static_cast<MouseButton>(button)), 0.0f);
                return;
            }
        }
        for (int pad = 0; pad < maxGamepads; ++pad) {
            for (size_t button = 0; button < static_cast<size_t>(GamepadButton::Count); ++button) {
                if (input_.wasPressed(static_cast<GamepadButton>(button), pad)) {
                    finishRebind(InputSource(static_cast<GamepadButton>(button)), 0.0f);
                    return;
                }
            }
        }
        if (!rebind_.sticksRested) return;
        for (int pad = 0; pad < maxGamepads; ++pad) {
            for (size_t axis = 0; axis < static_cast<size_t>(GamepadAxis::Count); ++axis) {
                const float moved = input_.axis(static_cast<GamepadAxis>(axis), pad);
                if (std::fabs(moved) >= rebindAxisLevel) {
                    finishRebind(InputSource(static_cast<GamepadAxis>(axis)), moved);
                    return;
                }
            }
        }
    }

    void ActionsImpl::finishRebind(const InputSource& chosen, float movement)
    {
        rebind_.active = false;
        Action& action = actions_[rebind_.action];
        InputSource source = chosen;
        if (action.kind == ActionKind::Button) {
            source.scale = 1.0f;
        } else {
            const bool hasOld = rebind_.slot < action.bindings.size();
            const float oldScale = hasOld ? action.bindings[rebind_.slot].scale : 1.0f;
            if (chosen.type == InputSource::Type::GamepadAxis) {
                // The stick pushed the way the slot should move: pushing it the other way gives the other sign.
                const float oldSign = oldScale < 0.0f ? -1.0f : 1.0f;
                source.scale = oldSign * (movement < 0.0f ? -1.0f : 1.0f);
            } else {
                source.scale = oldScale; // a key or a button keeps the direction of the slot
            }
        }
        if (rebind_.slot < action.bindings.size()) {
            action.bindings[rebind_.slot] = source;
        } else {
            action.bindings.push_back(source);
        }
        ++revision_;
    }

    // --- The list of controls -----------------------------------------------------------------------------------

    std::vector<ControlHintEntry> ActionsImpl::controlHints() const
    {
        std::vector<ControlHintEntry> hints;
        for (const Action& action : actions_) {
            if (action.description.empty() || action.bindings.empty()) continue;
            std::string keys;
            const auto add = [&](const InputSource& source, const char* between) {
                const std::string text = describeSource(source);
                if (text.empty()) return;
                if (!keys.empty()) keys += between;
                keys += text;
            };
            if (action.kind == ActionKind::Axis) {
                // One key for each way, when there are keys ("A D"), and else the first two bindings.
                const InputSource* negative = nullptr;
                const InputSource* positive = nullptr;
                for (const InputSource& source : action.bindings) {
                    if (source.type != InputSource::Type::Key) continue;
                    if (source.scale < 0.0f && negative == nullptr) negative = &source;
                    if (source.scale > 0.0f && positive == nullptr) positive = &source;
                }
                if (negative != nullptr || positive != nullptr) {
                    if (negative != nullptr) add(*negative, " ");
                    if (positive != nullptr) add(*positive, " ");
                } else {
                    for (size_t i = 0; i < action.bindings.size() && i < 2; ++i) add(action.bindings[i], " / ");
                }
            } else {
                for (size_t i = 0; i < action.bindings.size() && i < 2; ++i) add(action.bindings[i], " / ");
            }
            if (!keys.empty()) hints.push_back({keys, action.description});
        }
        return hints;
    }

    // --- The settings file --------------------------------------------------------------------------------------

    void ActionsImpl::applyOverrides(const nlohmann::json& bindings)
    {
        if (!bindings.is_object()) return;
        for (const auto& [name, list] : bindings.items()) {
            if (!list.is_array()) continue;
            std::vector<InputSource> sources;
            for (const nlohmann::json& entry : list) {
                if (!entry.is_string()) continue;
                const std::optional<InputSource> source = sourceFromText(entry.get<std::string>());
                if (source && source->type != InputSource::Type::None) sources.push_back(*source);
            }
            if (const ActionHandle handle = find(name.c_str()); handle.valid()) {
                Action& action = actions_[handle.index];
                action.bindings = forKind(std::move(sources), action.kind);
            } else {
                pending_[name] = std::move(sources);
            }
            ++revision_;
        }
    }

    nlohmann::json ActionsImpl::overrides() const
    {
        nlohmann::json result = nlohmann::json::object();
        for (const Action& action : actions_) {
            if (sameSources(action.bindings, action.defaults)) continue;
            nlohmann::json list = nlohmann::json::array();
            for (const InputSource& source : action.bindings) list.push_back(sourceToText(source, action.kind));
            result[action.name] = std::move(list);
        }
        for (const auto& [name, sources] : pending_) {
            nlohmann::json list = nlohmann::json::array();
            for (const InputSource& source : sources) list.push_back(sourceToText(source, ActionKind::Axis)); // the kind is not known: keep the direction
            result[name] = std::move(list);
        }
        return result;
    }

} // Lens::Internal

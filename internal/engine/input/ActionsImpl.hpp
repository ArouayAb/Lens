#pragma once

#include <lens/input/Actions.hpp>
#include <lens/core/Immovable.hpp>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include "engine/input/ControlHints.hpp"
#include "platform/input/InputImpl.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // The actions of a game and the bindings that make them happen. It reads the input of the engine once at the start of every frame (update) and keeps
    // the answer, so an action says the same wherever in the frame it is asked. The player's bindings come from the settings file (applyOverrides) and go back
    // to it (overrides): only what differs from what the game defined is kept, so a game that changes a default is not held to the old one by an old file.
    class ActionsImpl final : public Actions, Immovable {
    public:
        // The input must outlive the actions.
        explicit ActionsImpl(const InputImpl& input) : input_(input) {}

        // --- engine-internal ----------------------------------------------------------------------------------
        // Works out every action from the input of the frame that starts, and finishes a rebinding when a press has come.
        void update();
        // How the mouse is read for the actions that are bound to it (see InputSettings).
        void setMouse(float sensitivity, bool invertY);
        // A number that goes up whenever actions or bindings change: a reason to make the list of controls again.
        [[nodiscard]] uint64_t revision() const noexcept { return revision_; }
        // The list of controls the developer tools show: for every action with a description, the keys and what it does.
        [[nodiscard]] std::vector<ControlHintEntry> controlHints() const;

        // The `bindings` object of the settings file: { "jump": ["key:Space", "pad:A"], ... }. What does not make sense is left out (a text that names nothing
        // is skipped, an entry that is not a list is skipped). The bindings of actions that are not defined (yet) are kept until they are.
        void applyOverrides(const nlohmann::json& bindings);
        // The bindings that differ from the defaults, and the ones kept for actions that are not defined. An empty object when nothing differs.
        [[nodiscard]] nlohmann::json overrides() const;

        // --- Actions interface --------------------------------------------------------------------------------
        ActionHandle define(const char* name, ActionKind kind, const char* description, const InputSource* defaults, size_t count) override;
        using Actions::define;
        ActionHandle find(const char* name) const override;
        size_t count() const override { return actions_.size(); }
        ActionHandle at(size_t index) const override;
        const char* name(ActionHandle action) const override;
        const char* description(ActionHandle action) const override;
        ActionKind kind(ActionHandle action) const override;
        bool isDown(ActionHandle action) const override;
        bool wasPressed(ActionHandle action) const override;
        bool wasReleased(ActionHandle action) const override;
        float value(ActionHandle action) const override;
        size_t bindingCount(ActionHandle action) const override;
        InputSource binding(ActionHandle action, size_t slot) const override;
        bool setBindings(ActionHandle action, const InputSource* sources, size_t count) override;
        bool resetBindings(ActionHandle action) override;
        const char* bindingName(ActionHandle action, size_t slot) const override;
        bool startRebind(ActionHandle action, size_t slot) override;
        void cancelRebind() override;
        bool rebinding() const override { return rebind_.active; }

    private:
        struct Action {
            std::string name;
            std::string description;
            ActionKind kind{ActionKind::Button};
            std::vector<InputSource> defaults;
            std::vector<InputSource> bindings;
            mutable std::vector<std::string> names; // the text of each binding, kept so bindingName can hand out a pointer
            float value{0.0f};
            bool down{false};
            bool pressed{false};
            bool released{false};
        };
        struct Rebind {
            bool active{false};
            size_t action{0};
            size_t slot{0};
            bool sticksRested{false}; // a stick held when the rebinding started must come back to the middle before it can be the answer
        };

        [[nodiscard]] const Action* find(ActionHandle action) const noexcept;
        [[nodiscard]] Action* find(ActionHandle action) noexcept;
        [[nodiscard]] static std::vector<InputSource> forKind(std::vector<InputSource> sources, ActionKind kind); // a button's bindings have a scale of 1
        void evaluate(Action& action);
        void captureRebind();
        void finishRebind(const InputSource& source, float movement);

        const InputImpl& input_;
        ThreadGuard thread_; // every call comes from the thread that made the actions
        std::vector<Action> actions_;
        std::map<std::string, std::vector<InputSource>> pending_; // what the settings file said about actions that are not defined (yet)
        Rebind rebind_;
        float mouseSensitivity_{1.0f};
        bool invertY_{false};
        uint64_t revision_{0};
    };

} // Lens::Internal

#pragma once

#include <utility>

namespace Lens {

    // Owns an object created by the library and hands it back to the library to be destroyed. Memory must be freed by
    // the module that allocated it, so objects such as the Engine are never deleted with `delete`: they are destroyed by
    // calling their release() function, which this class does for you.
    template<typename T>
    class Ptr {
    public:
        constexpr Ptr() = default;
        explicit Ptr(T* object) : object_(object) {}
        Ptr(const Ptr&) = delete;
        Ptr& operator=(const Ptr&) = delete;
        Ptr(Ptr&& other) noexcept : object_(other.object_) { other.object_ = nullptr; }
        Ptr& operator=(Ptr&& other) noexcept
        {
            if (this != &other) {
                reset();
                object_ = std::exchange(other.object_, nullptr);
            }
            return *this;
        }
        ~Ptr() { reset(); }

        void reset()
        {
            if (object_ != nullptr) {
                object_->release();
                object_ = nullptr;
            }
        }
        // Gives up ownership without destroying the object.
        [[nodiscard]] T* detach() { return std::exchange(object_, nullptr); }

        [[nodiscard]] T* get() const { return object_; }
        [[nodiscard]] T* operator->() const { return object_; }
        [[nodiscard]] T& operator*() const { return *object_; }
        explicit operator bool() const { return object_ != nullptr; }

    private:
        T* object_{nullptr};
    };

} // Lens

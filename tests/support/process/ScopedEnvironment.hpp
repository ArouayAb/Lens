#pragma once

// Sets an environment variable for the lifetime of the object, and puts the old value (or the absence of one) back.

#include <cstdlib>
#include <optional>
#include <string>

namespace LensTest {

    class ScopedEnvironment {
    public:
        // A null `value` removes the variable.
        ScopedEnvironment(const char* name, const char* value) : name_(name)
        {
            if (const char* old = std::getenv(name)) old_ = old;
            set(value);
        }
        ~ScopedEnvironment() { set(old_ ? old_->c_str() : nullptr); }
        ScopedEnvironment(const ScopedEnvironment&) = delete;
        ScopedEnvironment& operator=(const ScopedEnvironment&) = delete;

    private:
        void set(const char* value)
        {
#if defined(_WIN32)
            _putenv_s(name_.c_str(), value != nullptr ? value : "");
#else
            if (value != nullptr) setenv(name_.c_str(), value, 1);
            else unsetenv(name_.c_str());
#endif
        }

        std::string name_;
        std::optional<std::string> old_;
    };

} // namespace LensTest

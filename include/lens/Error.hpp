#pragma once

#include <stdexcept>

namespace Lens {

    // Thrown by the convenience functions that live in the headers (such as Engine::create). The library itself
    // never lets an exception cross its boundary: exceptions are not safe between modules built by different
    // compilers, so it reports failures through return values and Lens::lastError() instead.
    class Error : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

} // Lens

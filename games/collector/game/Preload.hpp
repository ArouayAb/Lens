#pragma once

#include <lens/lens.hpp>
#include <string>
#include <vector>
#include "Palette.hpp"

namespace Collector {

    // Loads the files of the palette in the background (Lens::Assets::loadModelAsync and its kind), so that the game can show a loading screen and go on drawing frames while the pictures and models
    // are read, instead of standing still for the time they take.
    //
    // The requests keep what they made until they are released. So `Palette::create` is called while the Preload still exists: it finds the assets loaded (one more reference each) and only makes
    // the materials; then the Preload is destroyed, which gives back the requests' references and leaves the palette's.
    class Preload {
    public:
        // Starts a request for every file. A file that could not even be asked for is an error (see `error`).
        Preload(Lens::Assets& assets, const std::vector<PaletteFile>& files);
        ~Preload();

        Preload(const Preload&) = delete;
        Preload& operator=(const Preload&) = delete;

        // Looks at the requests. Call it once a frame.
        void update();

        [[nodiscard]] size_t total() const noexcept { return requests_.size(); }
        [[nodiscard]] size_t loaded() const noexcept { return loaded_; }
        // Everything is loaded, or one file failed (then `error` says why).
        [[nodiscard]] bool done() const noexcept { return loaded_ == requests_.size() || !error_.empty(); }
        // Why the first file that failed did, or empty.
        [[nodiscard]] const std::string& error() const noexcept { return error_; }

    private:
        Lens::Assets& assets_;
        std::vector<Lens::LoadHandle> requests_;
        size_t loaded_{0};
        std::string error_;
    };

} // Collector

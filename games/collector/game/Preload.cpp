#include "Preload.hpp"

namespace Collector {

    Preload::Preload(Lens::Assets& assets, const std::vector<PaletteFile>& files) : assets_(assets)
    {
        for (const PaletteFile& file : files) {
            const Lens::LoadHandle request = file.model ? assets.loadModelAsync(file.path.c_str()) : assets.loadTextureAsync(file.path.c_str(), file.space, file.name.c_str());
            if (!request.valid()) {
                if (error_.empty()) error_ = Lens::lastError();
                continue;
            }
            requests_.push_back(request);
        }
    }

    Preload::~Preload()
    {
        for (const Lens::LoadHandle request : requests_) assets_.release(request); // what was made and not taken is released with it
    }

    void Preload::update()
    {
        loaded_ = 0;
        for (const Lens::LoadHandle request : requests_) {
            const Lens::LoadState state = assets_.loadState(request);
            if (state == Lens::LoadState::Ready) {
                ++loaded_;
            } else if (state == Lens::LoadState::Failed && error_.empty()) {
                error_ = assets_.loadError(request);
            }
        }
    }

} // Collector

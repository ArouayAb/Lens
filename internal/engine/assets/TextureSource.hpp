#pragma once

#include <filesystem>
#include <lens/core/Geometry.hpp>
#include <optional>
#include <span>
#include "platform/files/Ktx2.hpp"

namespace Lens::Internal {

    // A picture read from disk and not yet made into a texture: either decoded pixels (RGBA8) or, when the texture tool made a compressed copy next to it (`wall.jpg` has `wall.ktx2`), that copy,
    // untouched. Reading it takes no part of the graphics device, so it can be done on a worker thread. The compressed form is a quarter to a ninth of the memory of the decoded one on the GPU
    // and is read from the file without decoding.
    struct TextureSource {
        ImageData image;                           // the pixels, when `compressed` is empty
        std::optional<CompressedImage> compressed;
        std::filesystem::path original;            // the picture it was read for: a device that cannot sample the compressed format decodes this one instead

        [[nodiscard]] uint32_t width() const { return compressed ? compressed->width : image.width; }
        [[nodiscard]] uint32_t height() const { return compressed ? compressed->height : image.height; }
    };

    // Reads the compressed copy of the picture if there is one, else the picture. A compressed copy that is damaged is not an error: it is left, and the picture is read (the tool can be run again).
    [[nodiscard]] TextureSource readTextureSource(const std::filesystem::path& picture);

    // Leaves out the `skip` biggest levels of the picture, so that it takes a quarter of the memory for each (never below 4 pixels on the shorter side, and a compressed copy keeps at least its
    // last level). A compressed copy only loses levels; pixels are halved by taking the mean of four, which is plain but enough for a picture that is shown smaller. Returns how many levels it left out.
    int reduceTextureSource(TextureSource& source, int skip);

    // Pixels that are already in memory (a glTF binary's own pictures).
    [[nodiscard]] TextureSource textureSourceFromPixels(ImageData image);

} // Lens::Internal

#pragma once

#include <atomic>
#include <filesystem>
#include <lens/assets/Assets.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include <vector>
#include "engine/assets/AssetPool.hpp"
#include "engine/assets/GltfImporter.hpp"
#include "platform/files/ImageIO.hpp"
#include "util/threading/WorkerPool.hpp"

namespace Lens::Internal {

    class AssetsImpl;

    // Loads of textures, models and environments that run in the background (Assets::loadModelAsync and its kind). A request is in two parts:
    //   * the part that reads and decodes the file, which takes no part of the assets and the device, and runs on a worker (or, with no workers, on the engine's thread inside `update`);
    //   * the part that makes the asset (the upload to the GPU), which runs on the engine's thread inside `update`, in the order the requests were made, and only until the frame's budget of
    //     milliseconds is used (at least one a frame, so that every request finishes).
    // A worker hands its result over through `Shared`, which the request and the job both hold: a request that is released while its job runs just drops its half, and the job's result is
    // dropped with the last half.
    class AssetLoader : Immovable {
    public:
        // Both must outlive the loader.
        AssetLoader(AssetsImpl& assets, WorkerPool& pool);

        [[nodiscard]] LoadHandle startTexture(const std::filesystem::path& path, ColorSpace colorSpace, const std::string& name, const TextureOptions& options);
        [[nodiscard]] LoadHandle startModel(const std::filesystem::path& path);
        [[nodiscard]] LoadHandle startEnvironment(const std::filesystem::path& path, float intensity, const std::string& name);

        [[nodiscard]] LoadState state(LoadHandle request) const;
        [[nodiscard]] const char* error(LoadHandle request) const;
        // Throw std::invalid_argument, with the reason, when the request is not Ready, is of another kind or was taken.
        [[nodiscard]] TextureHandle takeTexture(LoadHandle request);
        [[nodiscard]] ModelHandle takeModel(LoadHandle request);
        [[nodiscard]] EnvironmentHandle takeEnvironment(LoadHandle request);
        // Forgets the request, and releases what it made and nobody took. False when there is no such request.
        bool release(LoadHandle request);
        // How many requests are not done.
        [[nodiscard]] size_t pending() const noexcept { return order_.size(); }

        // Makes what has been decoded, in the order of the requests, for at most `budgetMilliseconds` (but always at least one thing, when something is ready). With no workers the decoding is
        // done here too, and counts against the budget. Returns how many requests it finished (made or failed).
        size_t update(double budgetMilliseconds);

    private:
        enum class Kind { Texture, Model, Environment };
        enum class Stage { Decoding = 0, Decoded = 1, Failed = 2 };

        // What the worker writes and the engine's thread reads, handed over by `stage` (release by the worker, acquire by the reader).
        struct Shared {
            std::atomic<Stage> stage{Stage::Decoding};
            std::string error;
            TextureSource texture;
            HdrImage hdr;
            PreparedModel model;
        };

        struct Request {
            Kind kind{Kind::Texture};
            std::filesystem::path path;
            ColorSpace colorSpace{ColorSpace::Srgb};
            std::string name;
            TextureOptions options;
            float intensity{1.0f};
            std::shared_ptr<Shared> shared;
            LoadState state{LoadState::Pending};
            std::string error;
            bool taken{false};
            TextureHandle texture;
            ModelHandle model;
            EnvironmentHandle environment;
        };

        LoadHandle add(std::unique_ptr<Request> request);
        const Request* find(LoadHandle handle) const { return requests_.find(handle); }
        Request& require(LoadHandle handle, Kind kind, const char* what);
        void finish(Request& request);
        void fail(Request& request, const std::string& message);

        AssetsImpl& assets_;
        WorkerPool& pool_;
        AssetPool<LoadTag, Request> requests_;
        std::vector<LoadHandle> order_; // the requests that are not done, oldest first
    };

} // Lens::Internal

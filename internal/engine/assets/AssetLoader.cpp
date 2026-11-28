#include "engine/assets/AssetLoader.hpp"

#include <chrono>
#include <stdexcept>
#include "engine/assets/AssetsImpl.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        double millisecondsSince(std::chrono::steady_clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        }

    } // namespace

    AssetLoader::AssetLoader(AssetsImpl& assets, WorkerPool& pool) : assets_(assets), pool_(pool) {}

    LoadHandle AssetLoader::add(std::unique_ptr<Request> request)
    {
        const LoadHandle handle = requests_.add(std::move(request), {}, {});
        order_.push_back(handle);
        return handle;
    }

    LoadHandle AssetLoader::startTexture(const std::filesystem::path& path, ColorSpace colorSpace, const std::string& name, const TextureOptions& options)
    {
        auto request = std::make_unique<Request>();
        request->kind = Kind::Texture;
        request->path = path;
        request->colorSpace = colorSpace;
        request->name = name;
        request->options = options;
        if (const TextureHandle loaded = assets_.loadedTexture(path, colorSpace, options); loaded.valid()) { // already there: nothing to read
            request->state = LoadState::Ready;
            request->texture = loaded;
            return requests_.add(std::move(request), {}, {});
        }
        request->shared = std::make_shared<Shared>();
        const std::shared_ptr<Shared> shared = request->shared;
        pool_.submit([shared, path] {
            try {
                shared->texture = readTextureSource(path);
                shared->stage.store(Stage::Decoded, std::memory_order_release);
            } catch (const std::exception& problem) {
                shared->error = problem.what();
                shared->stage.store(Stage::Failed, std::memory_order_release);
            }
        });
        return add(std::move(request));
    }

    LoadHandle AssetLoader::startModel(const std::filesystem::path& path)
    {
        auto request = std::make_unique<Request>();
        request->kind = Kind::Model;
        request->path = path;
        if (const ModelHandle loaded = assets_.loadedModel(path); loaded.valid()) {
            request->state = LoadState::Ready;
            request->model = loaded;
            return requests_.add(std::move(request), {}, {});
        }
        request->shared = std::make_shared<Shared>();
        const std::shared_ptr<Shared> shared = request->shared;
        pool_.submit([shared, path] {
            try {
                shared->model = prepareGltf(path);
                shared->stage.store(Stage::Decoded, std::memory_order_release);
            } catch (const std::exception& problem) {
                shared->error = problem.what();
                shared->stage.store(Stage::Failed, std::memory_order_release);
            }
        });
        return add(std::move(request));
    }

    LoadHandle AssetLoader::startEnvironment(const std::filesystem::path& path, float intensity, const std::string& name)
    {
        auto request = std::make_unique<Request>();
        request->kind = Kind::Environment;
        request->path = path;
        request->intensity = intensity;
        request->name = name;
        if (const EnvironmentHandle loaded = assets_.loadedEnvironment(path, intensity); loaded.valid()) {
            request->state = LoadState::Ready;
            request->environment = loaded;
            return requests_.add(std::move(request), {}, {});
        }
        request->shared = std::make_shared<Shared>();
        const std::shared_ptr<Shared> shared = request->shared;
        pool_.submit([shared, path] {
            try {
                shared->hdr = loadHdrImage(path);
                shared->stage.store(Stage::Decoded, std::memory_order_release);
            } catch (const std::exception& problem) {
                shared->error = problem.what();
                shared->stage.store(Stage::Failed, std::memory_order_release);
            }
        });
        return add(std::move(request));
    }

    LoadState AssetLoader::state(LoadHandle request) const
    {
        const Request* found = find(request);
        return found != nullptr ? found->state : LoadState::Failed;
    }

    const char* AssetLoader::error(LoadHandle request) const
    {
        const Request* found = find(request);
        return found != nullptr ? found->error.c_str() : "";
    }

    AssetLoader::Request& AssetLoader::require(LoadHandle handle, Kind kind, const char* what)
    {
        Request* request = requests_.find(handle);
        if (request == nullptr) throw std::invalid_argument(std::string(what) + ": the request was never made, or is released already, or is not of these assets");
        if (request->kind != kind) throw std::invalid_argument(std::string(what) + ": the request is for another kind of asset");
        if (request->state == LoadState::Pending) throw std::invalid_argument(std::string(what) + ": the load is not finished yet (see loadState)");
        if (request->state == LoadState::Failed) throw std::invalid_argument(std::string(what) + ": the load failed: " + request->error);
        if (request->taken) throw std::invalid_argument(std::string(what) + ": the result was taken already");
        return *request;
    }

    TextureHandle AssetLoader::takeTexture(LoadHandle handle)
    {
        Request& request = require(handle, Kind::Texture, "takeTexture");
        request.taken = true;
        return request.texture;
    }

    ModelHandle AssetLoader::takeModel(LoadHandle handle)
    {
        Request& request = require(handle, Kind::Model, "takeModel");
        request.taken = true;
        return request.model;
    }

    EnvironmentHandle AssetLoader::takeEnvironment(LoadHandle handle)
    {
        Request& request = require(handle, Kind::Environment, "takeEnvironment");
        request.taken = true;
        return request.environment;
    }

    bool AssetLoader::release(LoadHandle handle)
    {
        auto released = requests_.release(handle);
        if (!released.found) return false;
        std::erase(order_, handle);
        const Request& request = *released.last; // a request has one reference: its release is the last
        if (request.state == LoadState::Ready && !request.taken) {
            if (request.texture.valid()) assets_.release(request.texture);
            if (request.model.valid()) assets_.release(request.model);
            if (request.environment.valid()) assets_.release(request.environment);
        }
        return true;
    }

    void AssetLoader::fail(Request& request, const std::string& message)
    {
        request.state = LoadState::Failed;
        request.error = message;
        request.shared.reset();
        LENS_LOG(warn, "Background load of {} failed: {}", request.path.string(), request.error); // not `message`: it may be in what was just freed
    }

    // Makes the asset of a request whose file is decoded.
    void AssetLoader::finish(Request& request)
    {
        Shared& shared = *request.shared;
        if (shared.stage.load(std::memory_order_acquire) == Stage::Failed) {
            fail(request, shared.error);
            return;
        }
        try {
            switch (request.kind) {
                case Kind::Texture: request.texture = assets_.textureFromDecoded(request.path, std::move(shared.texture), request.colorSpace, request.name, request.options); break;
                case Kind::Model: request.model = assets_.modelFromPrepared(request.path, std::move(shared.model)); break;
                case Kind::Environment: request.environment = assets_.environmentFromDecoded(request.path, std::move(shared.hdr), request.intensity, request.name); break;
            }
            request.state = LoadState::Ready;
            request.shared.reset();
        } catch (const std::exception& problem) {
            fail(request, problem.what());
        }
    }

    size_t AssetLoader::update(double budgetMilliseconds)
    {
        const auto start = std::chrono::steady_clock::now();
        // With no workers nothing decodes by itself: do it here, a job at a time, while the budget lasts (one at least, or nothing would ever finish).
        bool decodedOne = false;
        while (!order_.empty() && pool_.workers() == 0 && (!decodedOne || millisecondsSince(start) < budgetMilliseconds)) {
            if (!pool_.runOne()) break;
            decodedOne = true;
        }

        size_t finished = 0;
        const std::vector<LoadHandle> waiting = order_; // finish() does not change the list, but a release between frames may have
        for (const LoadHandle handle : waiting) {
            if (finished > 0 && millisecondsSince(start) >= budgetMilliseconds) break;
            Request* request = requests_.find(handle);
            if (request == nullptr || request->shared == nullptr) continue;
            if (request->shared->stage.load(std::memory_order_acquire) == Stage::Decoding) continue; // a worker has it still: a later one may be ready
            finish(*request);
            std::erase(order_, handle);
            ++finished;
        }
        return finished;
    }

} // Lens::Internal

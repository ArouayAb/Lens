#include "engine/EngineImpl.hpp"

#include <format>
#include <iostream>
#include <stdexcept>
#include "backends/DeviceFactory.hpp"
#include "platform/ImageIO.hpp"
#include "util/Errors.hpp"

namespace Lens {

    Engine* createEngine(const EngineConfig& config)
    {
        return Internal::guarded<Engine*>(nullptr, [&]() -> Engine* { return new Internal::EngineImpl(config); });
    }

} // Lens

namespace Lens::Internal {

    EngineImpl::EngineImpl(const EngineConfig& config) :
        title_(config.title != nullptr ? config.title : "Lens"),
        showFrameRate_(config.showFrameRate),
        useFixedTime_(config.useFixedTime),
        fixedTime_(config.fixedTime)
    {
        if (!config.headless) {
            window_ = std::make_unique<GlfwWindow>(WindowSettings{title_, config.windowSize, config.resizable}, input_);
        }

        // What the graphics backend needs to know about the window.
        Rhi::NativeWindow native;
        if (window_) {
            native.handle = window_->handle();
            GlfwWindow* window = window_.get();
            native.framebufferSize = [window]() {
                const SizeI size = window->framebufferSize();
                return Rhi::Extent{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
            };
        }
        const Rhi::DeviceDesc deviceDesc{window_ ? &native : nullptr, config.validation};

        switch (config.backend) {
            case Backend::Null:
                device_ = Backends::createDevice(Rhi::BackendKind::Null, deviceDesc);
                backend_ = Backend::Null;
                break;
            case Backend::Vulkan:
                device_ = Backends::createDevice(Rhi::BackendKind::Vulkan, deviceDesc);
                backend_ = Backend::Vulkan;
                break;
            case Backend::Auto:
                try {
                    device_ = Backends::createDevice(Rhi::BackendKind::Vulkan, deviceDesc);
                    backend_ = Backend::Vulkan;
                } catch (const std::exception& error) {
                    std::clog << "Lens: Vulkan is not available (" << error.what() << "); drawing is disabled (null backend)\n";
                    device_ = Backends::createDevice(Rhi::BackendKind::Null, deviceDesc);
                    backend_ = Backend::Null;
                }
                break;
        }
        gpuName_ = device_->name();

        assets_ = std::make_unique<AssetsImpl>(*device_);
        registerBuiltinScripts(scripts_);
        scene_ = std::make_unique<SceneImpl>(*assets_, scripts_);

        if (window_) {
            target_ = device_->createWindowTarget(native);
            renderer_ = std::make_unique<Renderer>(*device_, *target_, *assets_);
        }
    }

    EngineImpl::~EngineImpl()
    {
        // The GPU may still be working on the last frames; wait before the renderer's resources are destroyed.
        if (device_) device_->waitIdle();
    }

    bool EngineImpl::beginFrame()
    {
        if (window_) {
            window_->pollEvents();
            if (window_->closeRequested()) quit_ = true;
        }
        if (quit_) return false;

        deltaTime_ = clock_.tick();
        time_ = useFixedTime_ ? fixedTime_ : clock_.elapsed();

        // Show the frame rate in the title once per second.
        if (showFrameRate_ && window_) {
            ++framesThisSecond_;
            secondTimer_ += deltaTime_;
            if (secondTimer_ >= 1.0) {
                const double fps = static_cast<double>(framesThisSecond_) / secondTimer_;
                window_->setTitle(std::format("{} [{:.2f} ms - {:.0f} FPS]", title_, 1000.0 / fps, fps).c_str());
                framesThisSecond_ = 0;
                secondTimer_ = 0.0;
            }
        }

        guardedVoid([&] { updateScripts(*scene_, *assets_, input_, deltaTime_, time_); });
        return true;
    }

    void EngineImpl::endFrame()
    {
        guardedVoid([&] {
            if (renderer_) renderer_->drawFrame(*scene_);
        });
        input_.newFrame();
        ++frameCount_;
    }

    bool EngineImpl::registerScript(const char* name, ScriptFactory factory, void* userData)
    {
        return guarded(false, [&] {
            if (name == nullptr || *name == '\0' || factory == nullptr) throw std::invalid_argument("registerScript needs a name and a factory");
            scripts_.add(name, factory, userData);
            return true;
        });
    }

    bool EngineImpl::renderToImage(SizeI size, uint8_t* rgba, size_t capacity)
    {
        return guarded(false, [&] {
            if (size.width <= 0 || size.height <= 0) throw std::invalid_argument("renderToImage needs a size");
            const size_t bytes = static_cast<size_t>(size.width) * static_cast<size_t>(size.height) * 4;
            if (rgba == nullptr || capacity < bytes) throw std::invalid_argument("renderToImage: the buffer is too small");

            auto target = device_->createOffscreenTarget({static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)});
            ImageData image;
            {
                Renderer renderer(*device_, *target, *assets_);
                renderer.drawFrame(*scene_);
                // readback() waits for the GPU, so the renderer's resources are not destroyed while still in use.
                image = target->readback();
            }
            std::copy(image.pixels.begin(), image.pixels.end(), rgba);
            return true;
        });
    }

    bool EngineImpl::renderToFile(SizeI size, const char* pngPath)
    {
        return guarded(false, [&] {
            if (pngPath == nullptr) throw std::invalid_argument("renderToFile needs a path");
            std::vector<uint8_t> pixels(static_cast<size_t>(std::max(size.width, 0)) * static_cast<size_t>(std::max(size.height, 0)) * 4);
            if (!renderToImage(size, pixels.data(), pixels.size())) throw std::runtime_error("rendering failed");
            ImageData image{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height), std::move(pixels)};
            saveImage(pngPath, image);
            return true;
        });
    }

} // Lens::Internal

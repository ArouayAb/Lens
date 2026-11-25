#include "platform/MacFullscreen.hpp"
#include "util/Log.hpp"

#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>

#import <AppKit/AppKit.h>

namespace Lens::Internal {

    struct MacFullscreen::Impl {
        NSWindow* window{nil};
        id enterObserver{nil};
        id exitObserver{nil};
    };

    MacFullscreen::MacFullscreen(GLFWwindow* glfwWindow, std::function<void(bool)> changed) : impl_(std::make_unique<Impl>())
    {
        LENS_LOG_BEGIN(info, "MacFullscreen::MacFullscreen", glfwWindow, changed);
        impl_->window = glfwGetCocoaWindow(glfwWindow);
        if (impl_->window == nil) {
            LENS_RETURN_VOID(info, "MacFullscreen::MacFullscreen");
        }
        // Without this the window cannot enter full screen (GLFW's windows have it, a borderless one would not).
        impl_->window.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;

        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        impl_->enterObserver = [center addObserverForName:NSWindowDidEnterFullScreenNotification
                                                   object:impl_->window
                                                    queue:nil
                                               usingBlock:^(NSNotification*) { changed(true); }];
        impl_->exitObserver = [center addObserverForName:NSWindowDidExitFullScreenNotification
                                                  object:impl_->window
                                                   queue:nil
                                              usingBlock:^(NSNotification*) { changed(false); }];
        LENS_LOG_END(info, "MacFullscreen::MacFullscreen");
    }

    MacFullscreen::~MacFullscreen()
    {
        LENS_LOG_BEGIN(info, "MacFullscreen::~MacFullscreen");
        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        if (impl_->enterObserver != nil) [center removeObserver:impl_->enterObserver];
        if (impl_->exitObserver != nil) [center removeObserver:impl_->exitObserver];
        LENS_LOG_END(info, "MacFullscreen::~MacFullscreen");
    }

    bool MacFullscreen::active() const
    {
        LENS_LOG_BEGIN(debug, "MacFullscreen::active");
        LENS_RETURN(debug, "MacFullscreen::active", impl_->window != nil && (impl_->window.styleMask & NSWindowStyleMaskFullScreen) != 0);
    }

    bool MacFullscreen::request(bool fullscreen)
    {
        LENS_LOG_BEGIN(debug, "MacFullscreen::request", fullscreen);
        if (impl_->window == nil || active() == fullscreen) {
            { LENS_LOG_END(debug, "MacFullscreen::request", false); return false; }
        }
        [impl_->window toggleFullScreen:nil];
        { LENS_LOG_END(debug, "MacFullscreen::request", true); return true; }
    }

} // Lens::Internal

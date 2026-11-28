#include "platform/window/MacFullscreen.hpp"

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
        impl_->window = glfwGetCocoaWindow(glfwWindow);
        if (impl_->window == nil) {
            return;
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
    }

    MacFullscreen::~MacFullscreen()
    {
        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        if (impl_->enterObserver != nil) [center removeObserver:impl_->enterObserver];
        if (impl_->exitObserver != nil) [center removeObserver:impl_->exitObserver];
    }

    bool MacFullscreen::active() const
    {
        return impl_->window != nil && (impl_->window.styleMask & NSWindowStyleMaskFullScreen) != 0;
    }

    bool MacFullscreen::request(bool fullscreen)
    {
        if (impl_->window == nil || active() == fullscreen) {
            return false;
        }
        [impl_->window toggleFullScreen:nil];
        return true;
    }

} // Lens::Internal

// GLFWCocoa.mm

#import <Cocoa/Cocoa.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>

#include "Dahlia/Platform/GLFW/GLFWCocoa.h"

namespace DH::Cocoa
{
    bool IsFullscreen(GLFWwindow* window)
    {
        NSWindow* cocoaWindow = glfwGetCocoaWindow(window);
        return cocoaWindow != nil && ([cocoaWindow styleMask] & NSWindowStyleMaskFullScreen) != 0;
    }

    void SetFullscreen(GLFWwindow* window, const bool fullscreen)
    {
        NSWindow* cocoaWindow = glfwGetCocoaWindow(window);
        if (cocoaWindow == nil || IsFullscreen(window) == fullscreen)
            return;
        // (GLFW allows it only for resizable windows)
        [cocoaWindow setCollectionBehavior:[cocoaWindow collectionBehavior] |
                                           NSWindowCollectionBehaviorFullScreenPrimary];
        [cocoaWindow toggleFullScreen:nil];
    }

    double GetMaximumFramesPerSecond(GLFWwindow* window)
    {
        NSWindow* cocoaWindow = glfwGetCocoaWindow(window);
        NSScreen* screen = cocoaWindow != nil && cocoaWindow.screen != nil ? cocoaWindow.screen : [NSScreen mainScreen];
        return screen != nil ? (double)screen.maximumFramesPerSecond : 0.0;
    }
}

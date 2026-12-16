#pragma once

struct GLFWwindow;

// macOS's own window behaviour, which GLFW doesn't expose
namespace DH::Cocoa
{
    // Whether the window is in macOS's fullscreen (its own Space), or is going into it
    bool IsFullscreen(GLFWwindow* window);
    // Puts the window into macOS's fullscreen, or takes it out, as its green button does (animated:
    // IsFullscreen changes once the transition starts)
    void SetFullscreen(GLFWwindow* window, bool fullscreen);
    // The highest refresh rate of the screen the window is on (120 on a ProMotion display), or 0
    double GetMaximumFramesPerSecond(GLFWwindow* window);
}

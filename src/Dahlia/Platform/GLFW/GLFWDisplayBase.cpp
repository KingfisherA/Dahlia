#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

#include <GLFW/glfw3.h>

#include "Dahlia/Events/Events.h"
#include "Dahlia/Events/KeyEvents.h"
#include "Dahlia/Events/MouseEvents.h"
#include "Dahlia/Events/WindowEvents.h"

#include "GLFWDisplayBase.h"

#ifdef __APPLE__
#include "Dahlia/Platform/GLFW/GLFWCocoa.h"
#endif

namespace DH
{
    //
    void GLFWDisplayBase::Show() const
    {
        glfwShowWindow(mWindow);
    }
    //
    void GLFWDisplayBase::Hide() const
    {
        glfwHideWindow(mWindow);
    }
    //
    void GLFWDisplayBase::Focus() const
    {
        glfwFocusWindow(mWindow);
    }
    //
    bool GLFWDisplayBase::CloseRequested() const
    {
        return glfwWindowShouldClose(mWindow);
    }
    //
    double GLFWDisplayBase::GetTime() const
    {
        return glfwGetTime();
    }
    //
    void GLFWDisplayBase::CreateDisplay(const DisplayProps& props)
    {
        mWidth = props.width;
        mHeight = props.height;
        mTitle = props.title;

        mWindow = glfwCreateWindow(
          (int)props.width, (int)props.height, props.title.c_str(), nullptr, nullptr);
        if (mWindow == nullptr)
        {
            // E.g. the driver doesn't support the requested OpenGL version
            const char* description = nullptr;
            glfwGetError(&description);
            throw std::runtime_error(std::string("Failed to create a window: ") +
                                     (description ? description : "unknown GLFW error"));
        }
        glfwSetWindowUserPointer(mWindow, (void*)this);

        // Set GLFW callbacks
        glfwSetWindowSizeCallback(mWindow, OnWindowResize);
        glfwSetWindowCloseCallback(mWindow, OnWindowClose);
        glfwSetKeyCallback(mWindow, OnKeyPressed);
        glfwSetCharCallback(mWindow, OnCharPressed);
        glfwSetMouseButtonCallback(mWindow, OnMousePressed);
        glfwSetScrollCallback(mWindow, OnScroll);
        glfwSetCursorPosCallback(mWindow, OnCursorPos);
    }

    //
    void GLFWDisplayBase::OnWindowResize(GLFWwindow* window, int width, int height)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);
        display.mWidth = width;
        display.mHeight = height;

        WindowResizeEvent resizeEvt(width, height);
        if (display.mEventCallback)
            display.mEventCallback(resizeEvt);
    }

    //
    void GLFWDisplayBase::OnWindowClose(GLFWwindow* window)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);

        WindowCloseEvent closeEvent;
        if (display.mEventCallback)
            display.mEventCallback(closeEvent);
    }

    //
    void GLFWDisplayBase::OnKeyPressed(GLFWwindow* window,
                                       int key,
                                       int scancode,
                                       int action,
                                       int mods)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);
        switch (action)
        {
            case GLFW_PRESS:
            {
                KeyPressedEvent event(static_cast<KeyCode>(key), mods, 0);
                if (display.mEventCallback)
                    display.mEventCallback(event);
                break;
            }

            case GLFW_RELEASE:
            {
                KeyReleasedEvent event(static_cast<KeyCode>(key), mods);
                if (display.mEventCallback)
                    display.mEventCallback(event);
                break;
            }

            case GLFW_REPEAT:
            {
                KeyPressedEvent event(static_cast<KeyCode>(key), mods, 1);
                if (display.mEventCallback)
                    display.mEventCallback(event);
                break;
            }
        }
    }

    //
    void GLFWDisplayBase::OnCharPressed(GLFWwindow* window, unsigned int keyCode)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);
        KeyTypedEvent event(keyCode);
        if (display.mEventCallback)
            display.mEventCallback(event);
    }

    //
    void GLFWDisplayBase::OnMousePressed(GLFWwindow* window, int button, int action, int mods)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);

        auto GLFWToMouseButton = [](int button)
        {
            switch (button)
            {
                case GLFW_MOUSE_BUTTON_LEFT:
                    return MouseButton::Left;
                case GLFW_MOUSE_BUTTON_MIDDLE:
                    return MouseButton::Centre;
                case GLFW_MOUSE_BUTTON_RIGHT:
                    return MouseButton::Right;
                default:
                    return MouseButton::None;
            }
        };

        switch (action)
        {
            case GLFW_PRESS:
            {
                MouseButtonPressedEvent event(GLFWToMouseButton(button));
                if (display.mEventCallback)
                    display.mEventCallback(event);
                break;
            }
            case GLFW_RELEASE:
            {
                MouseButtonReleasedEvent event(GLFWToMouseButton(button));
                if (display.mEventCallback)
                    display.mEventCallback(event);
                break;
            }
        }
    }

    //
    void GLFWDisplayBase::OnScroll(GLFWwindow* window, double xoffset, double yoffset)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);

        MouseScrollEvent event((float)xoffset, (float)yoffset);
        if (display.mEventCallback)
            display.mEventCallback(event);
    }

    //
    void GLFWDisplayBase::OnCursorPos(GLFWwindow* window, double xPos, double yPos)
    {
        GLFWDisplayBase& display = *(GLFWDisplayBase*)glfwGetWindowUserPointer(window);

        MouseMoveEvent event({ xPos, yPos });
        if (display.mEventCallback)
            display.mEventCallback(event);
    }

    //
    GLFWDisplayBase::~GLFWDisplayBase()
    {
        glfwDestroyWindow(mWindow);
    }

    //
    void GLFWDisplayBase::Refresh()
    {
        glfwPollEvents();
    }

    //
    Dimension2D GLFWDisplayBase::GetFramebufferSize() const
    {
        int width = 0, height = 0;
        glfwGetFramebufferSize(mWindow, &width, &height);
        return { (size_t)width, (size_t)height };
    }

    //
    void GLFWDisplayBase::SetSize(size_t width, size_t height)
    {
        glfwSetWindowSize(mWindow, (int)width, (int)height);
    }

    //
    glm::vec2 GLFWDisplayBase::GetContentScaling() const
    {
        glm::vec2 scaling;
        glfwGetWindowContentScale(mWindow, &scaling.x, &scaling.y);
        return scaling;
    }

    //
    GLFWmonitor* GLFWDisplayBase::GetCurrentMonitor() const
    {
        if (GLFWmonitor* monitor = glfwGetWindowMonitor(mWindow))
            return monitor;

        int x = 0, y = 0, width = 0, height = 0;
        glfwGetWindowPos(mWindow, &x, &y);
        glfwGetWindowSize(mWindow, &width, &height);
        int left = 0, top = 0, right = 0, bottom = 0;
        glfwGetWindowFrameSize(mWindow, &left, &top, &right, &bottom);
        x -= left;
        y -= top;
        width += left + right;
        height += top + bottom;

        int count = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&count);
        GLFWmonitor* best = glfwGetPrimaryMonitor();
        long bestOverlap = 0;
        for (int i = 0; i < count; i++)
        {
            int mx = 0, my = 0, mw = 0, mh = 0;
            glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
            const long overlapX = std::max(0, std::min(x + width, mx + mw) - std::max(x, mx));
            const long overlapY = std::max(0, std::min(y + height, my + mh) - std::max(y, my));
            if (overlapX * overlapY > bestOverlap)
            {
                bestOverlap = overlapX * overlapY;
                best = monitors[i];
            }
        }
        return best;
    }

    //
    double GLFWDisplayBase::GetRefreshRate() const
    {
#ifdef __APPLE__
        if (const double rate = Cocoa::GetMaximumFramesPerSecond(mWindow); rate > 0.0)
            return rate;
#endif
        GLFWmonitor* monitor = GetCurrentMonitor();
        const GLFWvidmode* mode = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        return mode != nullptr && mode->refreshRate > 0 ? (double)mode->refreshRate : 60.0;
    }

    //
    glm::vec2 GLFWDisplayBase::GetFramebufferRatio() const
    {
        int width = 0, height = 0, pixelWidth = 0, pixelHeight = 0;
        glfwGetWindowSize(mWindow, &width, &height);
        glfwGetFramebufferSize(mWindow, &pixelWidth, &pixelHeight);
        if (width <= 0 || height <= 0 || pixelWidth <= 0 || pixelHeight <= 0)
        {
            // Minimised: the monitor's scale is what the ratio will be
            float scaleX = 1.0f, scaleY = 1.0f;
#ifdef __APPLE__
            glfwGetWindowContentScale(mWindow, &scaleX, &scaleY);
#endif
            return { scaleX, scaleY };
        }
        return { (float)pixelWidth / (float)width, (float)pixelHeight / (float)height };
    }

    //
    void GLFWDisplayBase::SetDisplayMode(const DisplayMode mode)
    {
        if (mode == GetDisplayMode())
            return;

#ifdef __APPLE__
        // macOS's own fullscreen, as the window's green button: GLFW's would change the display's
        // mode, and this keeps the two in step
        Cocoa::SetFullscreen(mWindow, mode == DisplayMode::Fullscreen);
#else
        if (mode == DisplayMode::Fullscreen)
        {
            GLFWmonitor* monitor = GetCurrentMonitor();
            const GLFWvidmode* videoMode = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
            if (videoMode == nullptr)
                return;
            glfwGetWindowPos(mWindow, &mWindowedPos.x, &mWindowedPos.y);
            glfwGetWindowSize(mWindow, &mWindowedSize.x, &mWindowedSize.y);
            // Switching to another app leaves the window where it is, rather than minimising it
            glfwSetWindowAttrib(mWindow, GLFW_AUTO_ICONIFY, GLFW_FALSE);
            // The monitor's own mode, so it is not changed
            glfwSetWindowMonitor(mWindow, monitor, 0, 0, videoMode->width, videoMode->height,
                                 videoMode->refreshRate);
        }
        else
        {
            int width = mWindowedSize.x, height = mWindowedSize.y;
            if (width <= 0 || height <= 0)
            {
                width = (int)std::max<size_t>(mWidth / 2, 640);
                height = (int)std::max<size_t>(mHeight / 2, 360);
            }
            glfwSetWindowMonitor(mWindow, nullptr, mWindowedPos.x, mWindowedPos.y, width, height,
                                 GLFW_DONT_CARE);
        }

        // The resize callback may not be called for a change of monitor
        int width = 0, height = 0;
        glfwGetWindowSize(mWindow, &width, &height);
        mWidth = (size_t)std::max(width, 0);
        mHeight = (size_t)std::max(height, 0);
#endif
    }

    //
    DisplayMode GLFWDisplayBase::GetDisplayMode() const
    {
#ifdef __APPLE__
        if (Cocoa::IsFullscreen(mWindow))
            return DisplayMode::Fullscreen;
#endif
        return glfwGetWindowMonitor(mWindow) != nullptr ? DisplayMode::Fullscreen : DisplayMode::Windowed;
    }

    //
    Dimension2D GLFWDisplayBase::GetMonitorPixelSize() const
    {
        GLFWmonitor* monitor = GetCurrentMonitor();
        const GLFWvidmode* videoMode = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (videoMode == nullptr)
            return GetFramebufferSize();
        float scaleX = 1.0f, scaleY = 1.0f;
#ifdef __APPLE__
        // macOS's video modes are in points
        glfwGetMonitorContentScale(monitor, &scaleX, &scaleY);
#endif
        return { (size_t)std::lround((float)videoMode->width * scaleX),
                 (size_t)std::lround((float)videoMode->height * scaleY) };
    }

    //
    Dimension2D GLFWDisplayBase::GetMaxWindowedFramebufferSize() const
    {
        GLFWmonitor* monitor = GetCurrentMonitor();
        if (monitor == nullptr)
            return GetFramebufferSize();
        int x = 0, y = 0, width = 0, height = 0;
        glfwGetMonitorWorkarea(monitor, &x, &y, &width, &height);
        int left = 0, top = 0, right = 0, bottom = 0;
        if (GetDisplayMode() == DisplayMode::Windowed)
            glfwGetWindowFrameSize(mWindow, &left, &top, &right, &bottom);
        else
        {
            // A typical title bar, as the window has none while fullscreen
            top = 28;
        }
        width = std::max(width - left - right, 0);
        height = std::max(height - top - bottom, 0);

        float scaleX = 1.0f, scaleY = 1.0f;
#ifdef __APPLE__
        // Screen coordinates are points
        glfwGetMonitorContentScale(monitor, &scaleX, &scaleY);
#endif
        return { (size_t)std::floor((float)width * scaleX), (size_t)std::floor((float)height * scaleY) };
    }

    //
    void GLFWDisplayBase::SetFramebufferSize(const Dimension2D pixels)
    {
        if (GetDisplayMode() != DisplayMode::Windowed || pixels.x == 0 || pixels.y == 0)
            return;
        const glm::vec2 ratio = GetFramebufferRatio();
        glfwSetWindowSize(mWindow, (int)std::lround((float)pixels.x / ratio.x),
                          (int)std::lround((float)pixels.y / ratio.y));
    }

    //
} // GEng

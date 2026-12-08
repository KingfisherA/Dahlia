#include <stdexcept>
#include <string>
#include <GLFW/glfw3.h>

#include "Dahlia/Events/Events.h"
#include "Dahlia/Events/KeyEvents.h"
#include "Dahlia/Events/MouseEvents.h"
#include "Dahlia/Events/WindowEvents.h"

#include "GLFWDisplayBase.h"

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
} // GEng

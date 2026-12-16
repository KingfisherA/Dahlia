#pragma once

#include <string>

#include <glm/vec2.hpp>
#include "Dahlia/GUI/Display.h"

struct GLFWwindow;
struct GLFWmonitor;

namespace DH {
    class DH_API GLFWDisplayBase : public Display {
    public:
        ~GLFWDisplayBase() override;

        void Show() const override;
        void Hide() const override;
        void Focus() const override;

        void Refresh() override;
        [[nodiscard]] size_t GetWidth() const override { return mWidth; }
        [[nodiscard]] size_t GetHeight() const override { return mHeight; }
        void SetSize(size_t width, size_t height) override;
        [[nodiscard]] glm::vec2 GetContentScaling() const override;
        [[nodiscard]] Dimension2D GetFramebufferSize() const override;

        void SetDisplayMode(DisplayMode mode) override;
        [[nodiscard]] DisplayMode GetDisplayMode() const override;
        [[nodiscard]] Dimension2D GetMonitorPixelSize() const override;
        [[nodiscard]] Dimension2D GetMaxWindowedFramebufferSize() const override;
        void SetFramebufferSize(Dimension2D pixels) override;
        [[nodiscard]] double GetRefreshRate() const override;
        [[nodiscard]] bool GetVSync() const override { return mVSync; }

        void BindEventCallback(const EventCallbackFnc &callback) override {
            mEventCallback = callback;
        }

        [[nodiscard]] bool CloseRequested() const override;
        [[nodiscard]] double GetTime() const override;

        [[nodiscard]] void *GetAPIDisplay() const override { return (void *) mWindow; };

    protected:
        GLFWDisplayBase() = default;

        void CreateDisplay(const DisplayProps &props);

        // The monitor the window is on: its own when fullscreen, otherwise the one its frame
        // overlaps most (the primary monitor if it overlaps none)
        [[nodiscard]] GLFWmonitor *GetCurrentMonitor() const;
        // Back buffer pixels per window (screen coordinate) unit, each way
        [[nodiscard]] glm::vec2 GetFramebufferRatio() const;

        bool mVSync = true;

        static void OnWindowResize(GLFWwindow *window, int width, int height);
        static void OnWindowClose(GLFWwindow *window);
        static void OnKeyPressed(GLFWwindow *window, int key, int scancode, int action, int mods);
        static void OnCharPressed(GLFWwindow *window, unsigned int keyCode);
        static void OnMousePressed(GLFWwindow *window, int button, int action, int mods);
        static void OnScroll(GLFWwindow *window, double xoffset, double yoffset);
        static void OnCursorPos(GLFWwindow *window, double xPos, double yPos);

        GLFWwindow *mWindow = nullptr;

        size_t mWidth = 0, mHeight = 0;
        // Where the window was before it went fullscreen, to put it back
        glm::ivec2 mWindowedPos{0, 0}, mWindowedSize{0, 0};
        std::string mTitle;

        EventCallbackFnc mEventCallback;
    };
} // GEng

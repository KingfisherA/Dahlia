#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include "Dahlia/GUI/ImGuiRenderer.h"

namespace DH
{
    // imgui_impl_glfw + imgui_impl_metal drawing into the display render pass's encoder
    class MetalImGuiRenderer : public ImGuiRenderer
    {
      public:
        explicit MetalImGuiRenderer(const Display& display);
        ~MetalImGuiRenderer() override;

        void NewFrame(CommandList& cmd) override;
        void Render(ImDrawData* drawData, CommandList& cmd) override;
    };
}

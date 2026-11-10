#pragma once

#include <ImGui/imgui.h>
#include "Dahlia/Utilities/Memory.h"
#include "Dahlia/GUI/Display.h"
#include "Dahlia/Layers/LayerStack.h"
#include "Dahlia/GUI/ImGuiLayer.h"
#include "Dahlia/Scene/Camera3D.h"
#include "Dahlia/Events/WindowEvents.h"
#include "Dahlia/Application/GraphicsApp.h"
#include "Dahlia/GUI/Text.h"

namespace DH {
    class BindGroup;
    class Buffer;
    class ComputePipeline;
    class GraphicsPipeline;
    class GPUMesh;
    class Texture2D;
}

namespace DH::InfoApplication {
    class Application : public DH::GraphicsApp {
    public:
        Application();
        virtual ~Application();

        void UpdateProjectionMatrix();

        inline glm::mat4 &GetProjectionMatrix() { return projectionMatrix; }

        const DH::Camera3D &GetCamera() const { return mCam; }
        DH::Camera3D &GetCamera() { return mCam; }

    protected:
        virtual void OnRender(DH::CommandList &cmd) override;
        virtual void OnImGuiRender() override;
        virtual void OnViewportResize() override;
        virtual bool OnInit() override;
        virtual void OnDestroy() override;

        virtual bool OnMouseMove(DH::MouseMoveEvent &e) override;
        virtual bool OnMouseScroll(DH::MouseScrollEvent &e) override;

    private:
        void RenderCameraPanel();
        void RenderSceneInformation();

        // Compute self-test (Vulkan/Metal): fills a storage buffer with i * multiplier, once with
        // GPUContext::SubmitCompute at init and once on the first frame's command list
        void InitComputeTest();
        void RecordComputeTest(DH::CommandList &cmd, uint32_t multiplier);
        bool CheckComputeTest(uint32_t multiplier) const;
        // Storage image self-test: one dispatch writes a 2D and a 3D image, a second samples them
        // into storage buffers that are read back and checked
        bool RunStorageImageTest();

        DH::Camera3D mCam;
        glm::mat4 projectionMatrix{};

        DH::PolygonMode mPolygonMode = DH::PolygonMode::Solid;
        sRef<DH::GPUMesh> mSurfaceMesh;
        // Polygon mode is pipeline state, so wireframe is a second pipeline
        sRef<DH::GraphicsPipeline> mSolidPipeline;
        sRef<DH::GraphicsPipeline> mWireframePipeline;
        sRef<DH::Buffer> mMaterialBuffer;
        sRef<DH::BindGroup> mMaterialGroup;

        sRef<DH::ComputePipeline> mComputePipeline;
        sRef<DH::Buffer> mComputeBuffer;
        sRef<DH::BindGroup> mComputeGroup;
        enum class ComputeTestState { Unsupported, Failed, ImmediatePassed, FramePending, Passed };
        ComputeTestState mComputeState = ComputeTestState::Unsupported;
        bool mStorageImageTestPassed = false;
        sRef<DH::Texture2D> mStorageImage; // Shown in the Scene Information panel

        DH::FontManager mFontManager;
        sRef<DH::FontAtlas> mUbuntuLight;
        sRef<DH::Text> mText;
    };
}

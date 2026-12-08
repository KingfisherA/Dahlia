#include "Application.h"

#include <ImGui/imgui.h>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <vector>
#define GLM_RADIANS
#include <glm/glm.hpp>
#include <glm/gtx/norm.hpp>

#include "Dahlia/Events/KeyEvents.h"
#include "Dahlia/Events/MouseEvents.h"
#include "Dahlia/GUI/Display.h"
#include "Dahlia/GUI/ImGuiLayer.h"
#include "Dahlia/Graphics/BindGroup.h"
#include "Dahlia/Graphics/Buffer.h"
#include "Dahlia/Graphics/CommandList.h"
#include "Dahlia/Graphics/ComputePipeline.h"
#include "Dahlia/Graphics/Framebuffer.h"
#include "Dahlia/Graphics/GPUMesh.h"
#include "Dahlia/Graphics/GraphicsPipeline.h"
#include "Dahlia/Graphics/ShaderModule.h"
#include "Dahlia/Graphics/Texture.h"
#include "Dahlia/Platform/GPUContext.h"
#include "Dahlia/Utilities/Memory.h"

#include "Dahlia/Maths/Geometry.h"
#include "Dahlia/Utilities/Assert.h"
#include "Dahlia/Utilities/IO.h"
#include "Dahlia/Utilities/PathUtils.h"

#include <glm/gtc/matrix_transform.hpp>

#pragma region Entry Point

int
main(int argc, char** argv)
{
    // Choose the backend with --vulkan or --metal; the default is OpenGL 4.1. Every backend
    // follows OpenGL's conventions, so the application code is identical for all of them.
    //   --samples <n>       viewport MSAA sample count (1 = off, default 4)
    //   --capture <file>    write the viewport to a PNG after a few frames, then exit
    DH::GraphicsAPI api = []()
    {
#if defined(__APPLE__)
        return DH::GraphicsAPI::Metal;
#else
        return DH::GraphicsAPI::OpenGL;
#endif
    }();
    uint32_t major = 4, minor = 1;
    uint32_t samples = 0;
    std::string capturePath;
    for (int i = 1; i < argc; i++)
    {
        const std::string_view arg = argv[i];
        if (arg == "--samples" && i + 1 < argc)
        {
            samples = (uint32_t)std::stoul(argv[++i]);
        }
        else if (arg == "--capture" && i + 1 < argc)
        {
            capturePath = argv[++i];
        }
        else if (arg == "--vulkan")
        {
            api = DH::GraphicsAPI::Vulkan;
            major = 1;
            minor = 3;
        }
        else if (arg == "--metal")
        {
            api = DH::GraphicsAPI::Metal;
        }
        else if (arg == "--opengl")
        {
            api = DH::GraphicsAPI::OpenGL;
        }
    }

    DH::InfoApplication::Application app;
    try
    {
        if (!app.Init(api, major, minor))
        {
            DH_FATAL(main, "Failed to initialise application")
            return 1;
        }
    }
    catch (const std::exception& e)
    {
        DH_FATAL(main, "Failed to initialise application: " << e.what())
        return 1;
    }
    if (samples != 0)
    {
        try
        {
            app.SetViewportSamples(samples);
        }
        catch (const std::invalid_argument& e)
        {
            DH_WARN(main, e.what() << "; keeping " << app.GetViewportSamples() << "x")
        }
    }
    if (!capturePath.empty())
        app.CaptureViewport(capturePath);
    app.Run();

    return 0;
}

#pragma endregion

namespace DH::InfoApplication
{
    // Matches the push_constant block in Shaders/ColourDiffuse.vert
    struct SurfacePushConstants
    {
        glm::mat4 pvMatrix;
        glm::mat4 transformMatrix;
    };

    // Matches the Material uniform block in Shaders/ColourDiffuse.frag (std140)
    struct MaterialUniforms
    {
        glm::vec4 lightPos{ 10.0f, 10.0f, 10.0f, 0.0f };
        glm::vec4 colour{ 1.0f, 1.0f, 1.0f, 1.0f }; // a = opacity
    };

    // Matches the push_constant block in Shaders/FillBuffer.comp
    struct FillBufferPushConstants
    {
        uint32_t multiplier;
        uint32_t count;
    };
    constexpr uint32_t COMPUTE_TEST_COUNT =
      1000; // Deliberately not a multiple of the workgroup size
    constexpr uint32_t COMPUTE_TEST_IMMEDIATE_MULTIPLIER = 3;
    constexpr uint32_t COMPUTE_TEST_FRAME_MULTIPLIER = 7;

    static const uint32_t FILL_BUFFER_SPIRV[] =
#include "FillBuffer.comp.inc"
      ;
    static const uint32_t WRITE_IMAGES_SPIRV[] =
#include "WriteImages.comp.inc"
      ;
    static const uint32_t READ_IMAGES_SPIRV[] =
#include "ReadImages.comp.inc"
      ;

    // Matches the push_constant blocks in Shaders/WriteImages.comp and ReadImages.comp
    struct ImageTestPushConstants
    {
        glm::uvec4 size2D;
        glm::uvec4 size3D;
    };
    constexpr glm::uvec2 IMAGE_TEST_SIZE_2D{ 40, 24 };
    constexpr glm::uvec3 IMAGE_TEST_SIZE_3D{ 8, 6, 5 };

    // Constants
    constexpr float NEAR_PLANE = 0.1f;
    constexpr float FAR_PLANE = 100.0f;
#define BIND_EVENT_FNC(x) std::bind(&Application::x, this, std::placeholders::_1)

    Application::Application()
      : GraphicsApp("Dahlia Engine",
                    800,
                    600,
                    FramebufferSpecification{ 800,
                                              600,
                                              4, // 4x MSAA (every backend supports it)
                                              { FramebufferAttachment(Format::RGBA8),
                                                FramebufferAttachment(Format::D24S8) } })
    {
    }

    Application::~Application()
    {
        mText.reset();
    }

    void Application::UpdateProjectionMatrix()
    {
        projectionMatrix =
          glm::perspective<float>(glm::radians(45.0f),
                                  (float)mViewportFramebuffer->GetSpecification().width /
                                    (float)mViewportFramebuffer->GetSpecification().height,
                                  NEAR_PLANE,
                                  FAR_PLANE);
    }

    void Application::OnImGuiRender()
    {
        RenderCameraPanel();
        RenderSceneInformation();
    }

    void Application::OnViewportResize()
    {
        GraphicsApp::OnViewportResize();
        UpdateProjectionMatrix();
    }

    void Application::OnViewportRecreated()
    {
        GraphicsApp::OnViewportRecreated();
        // The pipelines and text were built for the old framebuffer's sample count
        CreatePipelines();
        UpdateProjectionMatrix();
    }

    void Application::CreatePipelines()
    {
        GraphicsPipelineDesc desc;
        desc.vertexShader =
          ShaderModule::Create(ShaderStage::Vertex, Res::ShaderSources::GetColourDiffuseVert());
        desc.fragmentShader =
          ShaderModule::Create(ShaderStage::Fragment, Res::ShaderSources::GetColourDiffuseFrag());
        // The shader only reads positions (location 0)
        desc.vertexBindings = { mSurfaceMesh->GetVertexBindings().front() };
        desc.vertexAttributes = { mSurfaceMesh->GetVertexAttributes().front() };
        desc.depth = { true, true, CompareOp::Less };
        desc.targetLayout = mViewportFramebuffer->GetLayout();
        desc.bindGroupLayouts = { mMaterialLayout };
        desc.pushConstantSize = sizeof(SurfacePushConstants);

        mSolidPipeline = GraphicsPipeline::Create(desc);
        desc.raster.polygonMode = PolygonMode::Lines;
        mWireframePipeline = GraphicsPipeline::Create(desc);

        mText = Text::Create(mViewportFramebuffer->GetLayout());
        LayoutDemoText();
    }

    void Application::LayoutDemoText()
    {
        // Text space is the viewport in pixels (see OnRender), y down
        mText->ClearText();
        mText->AddText(
          "Example Graphics Engine Application",
          { .position = { 16.0f, 12.0f }, .size = 36.0f, .colour = { 1.0f, 1.0f, 1.0f, 1.0f } });

        TextLayoutInfo paragraph;
        paragraph.position = { 16.0f, 64.0f };
        paragraph.size = mTextSize;
        paragraph.maxWidth = mTextWrapWidth;
        paragraph.alignment = (TextLayoutInfo::Alignment)mTextAlignment;
        paragraph.colour = { 1.0f, 0.85f, 0.4f, 1.0f };
        mText->AddText(
          "Multi-channel signed distance field text stays sharp at any size, corners "
          "included. Change the size, wrap width and alignment in Scene Information.\n"
          "UTF-8: caf\u00e9, na\u00efve, \u00a3 \u20ac \u00b5 \u00b0 \u00e6\u00f8\u00e5",
          paragraph);
        mText->LayoutText(*mUbuntuLight);
    }

    bool Application::OnInit()
    {
        GRAPHICS_APP_INIT_IMGUI_CTX

        this->mRenderViewport = true;
        this->mViewportName = "Viewport";

        std::cout << "Example Application\n";

        mCam.SetCentrePosition({ 0.0f, 0.0f, 0.0f });
        mCam.SetZoom(10.0f);
        UpdateProjectionMatrix();

        mSurfaceMesh = GPUMesh::Create(Geometry::CreateZSurface(
          { 5.0f, 5.0f, 0.5f },
          { -3.0f, -3.0f },
          { 3.0f, 3.0f },
          500,
          [](float x, float y) -> float
          { return (float)cos(x * x * x + y * y * y); })); // Geometry::CreateQuadsphere(1.0f, 40));

        // Fragment shader material (set 0, binding 0)
        const MaterialUniforms material{};
        mMaterialBuffer =
          Buffer::Create({ sizeof(MaterialUniforms), BufferUsage::Uniform }, &material);
        mMaterialLayout = BindGroupLayout::Create(
          { { 0, ShaderResourceType::UniformBuffer, ShaderStage::Fragment } });
        mMaterialGroup =
          BindGroup::Create(mMaterialLayout, { BindGroupEntry::UniformBuffer(0, mMaterialBuffer) });

        // Glyphs outside ASCII used by the demo text
        mUbuntuLight =
          mFontManager.CreateFontAtlas(Res::FontRes::GetDefaultFont(),
                                       48,
                                       std::string(FontManager::ASCII_GLYPH_SET) +
                                         "\u00e9\u00ef\u00a3\u20ac\u00b5\u00b0\u00e6\u00f8\u00e5");

        CreatePipelines();

        InitComputeTest();

        return true;
    }

    void Application::InitComputeTest()
    {
        if (!GPUContext::Get()->GetLimits().supportsCompute)
        {
            DH_LOG(BrightYellow, DH::InfoApplication, "Compute: not supported on this backend");
            mComputeState = ComputeTestState::Unsupported;
            return;
        }

        mComputeBuffer = Buffer::Create(
          { COMPUTE_TEST_COUNT * sizeof(uint32_t), BufferUsage::Storage, BufferMemory::Static });
        sRef<BindGroupLayout> layout = BindGroupLayout::Create(
          { { 0, ShaderResourceType::StorageBuffer, ShaderStage::Compute } });
        mComputeGroup =
          BindGroup::Create(layout, { BindGroupEntry::StorageBuffer(0, mComputeBuffer) });

        ComputePipelineDesc desc;
        desc.computeShader = ShaderModule::Create(ShaderStage::Compute, FILL_BUFFER_SPIRV);
        desc.bindGroupLayouts = { layout };
        desc.pushConstantSize = sizeof(FillBufferPushConstants);
        mComputePipeline = ComputePipeline::Create(desc);

        GPUContext::Get()->SubmitCompute(
          [this](CommandList& cmd) { RecordComputeTest(cmd, COMPUTE_TEST_IMMEDIATE_MULTIPLIER); });

        const bool passed = CheckComputeTest(COMPUTE_TEST_IMMEDIATE_MULTIPLIER);
        if (passed)
        {
            DH_LOG(BrightGreen, DH::InfoApplication, "Compute: SubmitCompute self-test PASS");
        }
        else
        {
            DH_FATAL(DH::InfoApplication, "Compute: SubmitCompute self-test FAIL");
        }
        mComputeState = passed ? ComputeTestState::ImmediatePassed : ComputeTestState::Failed;

        mStorageImageTestPassed = RunStorageImageTest();
        if (mStorageImageTestPassed)
        {
            DH_LOG(BrightGreen, DH::InfoApplication, "Compute: storage image self-test PASS");
        }
        else
        {
            DH_FATAL(DH::InfoApplication, "Compute: storage image self-test FAIL");
        }
    }

    bool Application::RunStorageImageTest()
    {
        const glm::uvec2 size2D = IMAGE_TEST_SIZE_2D;
        const glm::uvec3 size3D = IMAGE_TEST_SIZE_3D;
        const size_t texels2D = (size_t)size2D.x * size2D.y;
        const size_t texels3D = (size_t)size3D.x * size3D.y * size3D.z;

        mStorageImage = Texture2D::Create(
          { size2D.x, size2D.y }, nullptr, Format::RGBA8, TextureUsage::SampledStorage);
        sRef<Texture3D> image3D = Texture3D::Create(
          { size3D.x, size3D.y, size3D.z }, nullptr, Format::RGBA32F, TextureUsage::SampledStorage);
        sRef<Sampler> sampler =
          Sampler::Create({ Filter::Nearest, Filter::Nearest, MipmapMode::None });
        sRef<Buffer> out2D = Buffer::Create({ texels2D * sizeof(glm::vec4), BufferUsage::Storage });
        sRef<Buffer> out3D = Buffer::Create({ texels3D * sizeof(glm::vec4), BufferUsage::Storage });

        sRef<BindGroupLayout> writeLayout = BindGroupLayout::Create(
          { { 0, ShaderResourceType::StorageImage, ShaderStage::Compute },
            { 1, ShaderResourceType::StorageImage3D, ShaderStage::Compute } });
        sRef<BindGroup> writeGroup =
          BindGroup::Create(writeLayout,
                            { BindGroupEntry::StorageImage(0, mStorageImage),
                              BindGroupEntry::StorageImage(1, image3D) });

        sRef<BindGroupLayout> readLayout = BindGroupLayout::Create(
          { { 0, ShaderResourceType::CombinedTextureSampler, ShaderStage::Compute },
            { 1, ShaderResourceType::CombinedTextureSampler3D, ShaderStage::Compute },
            { 2, ShaderResourceType::StorageBuffer, ShaderStage::Compute },
            { 3, ShaderResourceType::StorageBuffer, ShaderStage::Compute } });
        sRef<BindGroup> readGroup =
          BindGroup::Create(readLayout,
                            { BindGroupEntry::TextureSampler(0, mStorageImage, sampler),
                              BindGroupEntry::TextureSampler(1, image3D, sampler),
                              BindGroupEntry::StorageBuffer(2, out2D),
                              BindGroupEntry::StorageBuffer(3, out3D) });

        ComputePipelineDesc desc;
        desc.pushConstantSize = sizeof(ImageTestPushConstants);
        desc.computeShader = ShaderModule::Create(ShaderStage::Compute, WRITE_IMAGES_SPIRV);
        desc.bindGroupLayouts = { writeLayout };
        sRef<ComputePipeline> writePipeline = ComputePipeline::Create(desc);
        desc.computeShader = ShaderModule::Create(ShaderStage::Compute, READ_IMAGES_SPIRV);
        desc.bindGroupLayouts = { readLayout };
        sRef<ComputePipeline> readPipeline = ComputePipeline::Create(desc);

        const ImageTestPushConstants push{ { size2D, 0, 0 }, { size3D, 0 } };
        const glm::uvec3 grid = glm::max(glm::uvec3(size2D, 1), size3D);
        const glm::uvec3 workgroup = writePipeline->GetWorkgroupSize();
        const glm::uvec3 groups = (grid + workgroup - 1u) / workgroup;

        GPUContext::Get()->SubmitCompute(
          [&](CommandList& cmd)
          {
              cmd.BindPipeline(*writePipeline);
              cmd.BindGroup(0, *writeGroup);
              cmd.PushConstants(push);
              cmd.Dispatch(groups.x, groups.y, groups.z);

              cmd.BindPipeline(*readPipeline);
              cmd.BindGroup(0, *readGroup);
              cmd.PushConstants(push);
              cmd.Dispatch(groups.x, groups.y, groups.z);
          });

        std::vector<glm::vec4> result2D(texels2D), result3D(texels3D);
        out2D->Read(result2D.data(), result2D.size() * sizeof(glm::vec4));
        out3D->Read(result3D.data(), result3D.size() * sizeof(glm::vec4));

        for (uint32_t y = 0; y < size2D.y; y++)
        {
            for (uint32_t x = 0; x < size2D.x; x++)
            {
                const glm::vec4 expected = glm::vec4(x, y, (x + y) & 255u, 255.0f) / 255.0f;
                if (glm::any(glm::greaterThan(glm::abs(result2D[y * size2D.x + x] - expected),
                                              glm::vec4(1e-3f))))
                    return false;
            }
        }
        for (uint32_t z = 0; z < size3D.z; z++)
        {
            for (uint32_t y = 0; y < size3D.y; y++)
            {
                for (uint32_t x = 0; x < size3D.x; x++)
                {
                    const glm::vec4 expected(x, y, z, x + y * 10 + z * 100);
                    if (result3D[(z * size3D.y + y) * size3D.x + x] != expected)
                        return false;
                }
            }
        }
        return true;
    }

    void Application::RecordComputeTest(CommandList& cmd, uint32_t multiplier)
    {
        const glm::uvec3 workgroup = mComputePipeline->GetWorkgroupSize();
        cmd.BindPipeline(*mComputePipeline);
        cmd.BindGroup(0, *mComputeGroup);
        cmd.PushConstants(FillBufferPushConstants{ multiplier, COMPUTE_TEST_COUNT });
        cmd.Dispatch((COMPUTE_TEST_COUNT + workgroup.x - 1) / workgroup.x);
    }

    bool Application::CheckComputeTest(uint32_t multiplier) const
    {
        std::vector<uint32_t> result(COMPUTE_TEST_COUNT);
        mComputeBuffer->Read(result.data(), result.size() * sizeof(uint32_t));
        for (uint32_t i = 0; i < COMPUTE_TEST_COUNT; i++)
        {
            if (result[i] != i * multiplier)
                return false;
        }
        return true;
    }

    void Application::OnDestroy()
    {
        mText.reset();
        mUbuntuLight.reset();
        mStorageImage.reset();
        mComputeGroup.reset();
        mComputeBuffer.reset();
        mComputePipeline.reset();
        mMaterialGroup.reset();
        mMaterialLayout.reset();
        mMaterialBuffer.reset();
        mSolidPipeline.reset();
        mWireframePipeline.reset();
        mSurfaceMesh.reset();

        GraphicsApp::OnDestroy();
    }

    bool Application::OnMouseMove(MouseMoveEvent& e)
    {
        GraphicsApp::OnMouseMove(e);

        // (The movement keys are handled each frame, in OnRender)
        if (mIsViewportFocused && mMouseButtonDown != MouseButton::None)
        {
            mDeltaMousePos /= glm::vec2((float)mWindow->GetWidth(), (float)mWindow->GetHeight());
            mCam.UpdateMovement(mDeltaMousePos, mMouseButtonDown, mKeyDown, mKeyMods);
        }

        return true;
    }

    bool Application::OnMouseScroll(MouseScrollEvent& e)
    {
        GraphicsApp::OnMouseScroll(e);

        if (mIsViewportFocused)
            mCam.UpdateZoom((float)mDeltaScroll);

        return true;
    }

    void Application::CaptureViewport(const std::string& path)
    {
        mCapturePath = path;
        mCaptureFrame = 0;
    }

    void Application::OnRender(CommandList& cmd)
    {
        // A few frames in, so the viewport has its final size. ReadData waits for the previous
        // frame, whose resolved image is read.
        if (!mCapturePath.empty() && ++mCaptureFrame == 10)
        {
            sRef<Texture2D> texture = mViewportFramebuffer->GetAttachmentTexture(0);
            std::vector<uint8_t> pixels(texture->GetReadSize());
            texture->ReadData(pixels.data());
            const bool written = WritePNG(mCapturePath,
                                          (uint32_t)texture->GetWidth(),
                                          (uint32_t)texture->GetHeight(),
                                          4,
                                          pixels.data());
            DH_LOG(BrightGreen,
                   DH::InfoApplication,
                   (written ? "Captured the viewport (" : "Could not write ")
                     << mCapturePath
                     << (written
                           ? ", " + std::to_string(mViewportFramebuffer->GetSamples()) + "x MSAA)"
                           : ""));
            mIsRunning = false;
        }

        // W/A/S/D move the camera relative to where it is looking, while the viewport is focused
        // and no text is being typed
        if (mIsViewportFocused && !ImGui::GetIO().WantTextInput)
            mCam.UpdateKeyMovement(IsKeyHeld(KeyCode::K_W),
                                   IsKeyHeld(KeyCode::K_S),
                                   IsKeyHeld(KeyCode::K_A),
                                   IsKeyHeld(KeyCode::K_D),
                                   (float)mDeltaTime);
        mCam.UpdateCamera((float)mDeltaTime);

        // In-frame compute self-test: dispatched before the render pass on the first frame and
        // read back on the next (Buffer::Read waits for the first frame to finish)
        if (mComputeState == ComputeTestState::FramePending)
        {
            const bool passed = CheckComputeTest(COMPUTE_TEST_FRAME_MULTIPLIER);
            if (passed)
            {
                DH_LOG(BrightGreen, DH::InfoApplication, "Compute: in-frame self-test PASS");
            }
            else
            {
                DH_FATAL(DH::InfoApplication, "Compute: in-frame self-test FAIL");
            }
            mComputeState = passed ? ComputeTestState::Passed : ComputeTestState::Failed;
        }
        else if (mComputeState == ComputeTestState::ImmediatePassed)
        {
            RecordComputeTest(cmd, COMPUTE_TEST_FRAME_MULTIPLIER);
            mComputeState = ComputeTestState::FramePending;
        }

        RenderPassDesc pass;
        pass.target = mViewportFramebuffer.get();
        pass.clearColour = { glm::vec3(0.2f), 1.0f };
        cmd.BeginRenderPass(pass);

        const SurfacePushConstants pushConstants{ projectionMatrix * mCam.GetViewMatrix(),
                                                  glm::mat4(1.0f) };

        cmd.BindPipeline(mPolygonMode == PolygonMode::Lines ? *mWireframePipeline
                                                            : *mSolidPipeline);
        cmd.BindGroup(0, *mMaterialGroup);
        cmd.PushConstants(pushConstants);
        mSurfaceMesh->Draw(cmd);

        // Text space is the viewport in pixels, origin at the top left
        mText->DrawText(cmd,
                        glm::ortho(0.0f,
                                   (float)mViewportFramebuffer->GetWidth(),
                                   (float)mViewportFramebuffer->GetHeight(),
                                   0.0f,
                                   -1.0f,
                                   1.0f));

        cmd.EndRenderPass();
    }

    void Application::RenderCameraPanel()
    {
        if (!ImGui::Begin("Camera"))
        {
            ImGui::End();
            return;
        }

        if (ImGui::CollapsingHeader("Camera Properties", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Indent();
            static glm::vec3 newPosition{ 0.0f };
            static float newZoom = 0.0f;
            const glm::vec3& centrePos = mCam.GetCentrePosition();
            const glm::vec3& actualPos = mCam.GetActualPosition();

            newPosition = centrePos;
            newZoom = mCam.GetZoom();

            if (ImGui::Button("Reset Camera##cam"))
            {
                newPosition = { 0.0f, 0.0f, 0.0f };
                newZoom = 10.0f;
            }

            ImGui::Text("Camera Centre Position:");
            ImGui::DragFloat3("##cam_centre_pos", &newPosition[0]);
            ImGui::SameLine();
            if (ImGui::Button("Reset##cam_pos"))
                newPosition = { 0.0f, 0.0f, 0.0f };
            if (newPosition != centrePos)
                mCam.SetCentrePosition(newPosition);

            ImGui::Text("Camera Zoom:");
            ImGui::DragFloat("##cam_zoom", &newZoom, 0.5f);
            ImGui::SameLine();
            if (ImGui::Button("Reset##cam_zoom"))
                newZoom = 10.0f;
            if (newZoom != mCam.GetZoom())
                mCam.SetZoom(newZoom);

            ImGui::Text("Camera Actual Position: X=%.2f, Y=%.2f, Z=%.2f",
                        actualPos.x,
                        actualPos.y,
                        actualPos.z);
            ImGui::Text(
              "Pitch=%.2f, Yaw=%.2f, Roll=%.2f", mCam.GetPitch(), mCam.GetYaw(), mCam.GetRoll());
            ImGui::Unindent();
        }

        if (ImGui::CollapsingHeader("Render Style", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Indent();
            const char* items[] = { "Solid", "Wireframe" };
            static int selectedItem = 0;
            ImGui::Combo("Render Style##combo", &selectedItem, items, 2);

            for (Layer* layer : mLayerStack)
                layer->SetRenderStyle((DH::PolygonMode)selectedItem);

            mPolygonMode = (DH::PolygonMode)selectedItem;

            ImGui::Unindent();
        }

        ImGui::End();
    }

    void Application::RenderSceneInformation()
    {
        if (!ImGui::Begin("Scene Information"))
        {
            ImGui::End();
            return;
        }

        if (ImGui::CollapsingHeader("Adaptor Information", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Text("Renderer API: %s", mVersionStr.c_str());
            ImGui::Text("Vendor: %s", mVendorStr.c_str());
            ImGui::Text("Device: %s%s", mDeviceStr.c_str(),
                        GPUContext::Get()->IsSoftwareRenderer() ? " (software)" : "");
            ImGui::Text("Shading Language Version: %s", mShadingLanguageStr.c_str());

            const char* compute = "not supported";
            switch (mComputeState)
            {
                case ComputeTestState::Unsupported:
                    compute = "not supported";
                    break;
                case ComputeTestState::Failed:
                    compute = "self-test FAILED";
                    break;
                case ComputeTestState::ImmediatePassed:
                case ComputeTestState::FramePending:
                    compute = "supported (testing)";
                    break;
                case ComputeTestState::Passed:
                    compute = "supported, self-tests passed";
                    break;
            }
            ImGui::Text("Compute: %s", compute);
            if (mComputeState != ComputeTestState::Unsupported)
            {
                ImGui::Text("Storage images: %s",
                            mStorageImageTestPassed ? "self-test passed" : "self-test FAILED");
                if (mStorageImage)
                {
                    // Written by a compute shader: red = x, green = y
                    ImGui::Image((ImTextureID)mStorageImage->GetImGuiID(),
                                 ImVec2((float)mStorageImage->GetWidth() * 4.0f,
                                        (float)mStorageImage->GetHeight() * 4.0f));
                }
            }
        }

        if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen))
        {
            // Applied by GraphicsApp at the start of the next frame (see OnViewportRecreated)
            const GPULimits& limits = GPUContext::Get()->GetLimits();
            const uint32_t current = GetViewportSamples();
            const std::string preview = current == 1 ? "Off" : std::to_string(current) + "x";
            if (ImGui::BeginCombo("MSAA", preview.c_str()))
            {
                for (uint32_t samples = 1; samples <= 16; samples <<= 1)
                {
                    if (!limits.SupportsSampleCount(samples))
                        continue;
                    const std::string label = samples == 1 ? "Off" : std::to_string(samples) + "x";
                    if (ImGui::Selectable(label.c_str(), samples == current))
                        SetViewportSamples(samples);
                }
                ImGui::EndCombo();
            }
        }

        if (ImGui::CollapsingHeader("Text", ImGuiTreeNodeFlags_DefaultOpen))
        {
            bool changed = ImGui::SliderFloat("Size", &mTextSize, 6.0f, 160.0f, "%.0f px");
            changed |= ImGui::SliderFloat("Wrap width", &mTextWrapWidth, 0.0f, 1200.0f, "%.0f px");
            constexpr const char* ALIGNMENTS[] = { "Left", "Centre", "Right", "Justify" };
            changed |=
              ImGui::Combo("Alignment", &mTextAlignment, ALIGNMENTS, IM_ARRAYSIZE(ALIGNMENTS));
            if (changed)
                LayoutDemoText();
            ImGui::Text("Glyphs: %zu, atlas %zux%zu",
                        mText->GetGlyphCount(),
                        mUbuntuLight->GetDimensions().x,
                        mUbuntuLight->GetDimensions().y);
        }

        if (ImGui::CollapsingHeader("Frame Information", ImGuiTreeNodeFlags_DefaultOpen))
        {
            const ImGuiIO& myIO = ImGui::GetIO();
            ImGui::Text("Frame rate: %.0f fps", myIO.Framerate);
            ImGui::Text("Frame time: %.1f ms", myIO.DeltaTime * 1000.0f);
        }

        ImGui::End();
    }
}

#include <glad/gl.h>
#include <GLFW/glfw3.h>

// Use GLAD's function pointers (loaded by OpenGLContext) instead of ImGui's bundled loader
#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM
#include "backends/imgui_impl_glfw.cpp"
#include "backends/imgui_impl_opengl3.cpp"
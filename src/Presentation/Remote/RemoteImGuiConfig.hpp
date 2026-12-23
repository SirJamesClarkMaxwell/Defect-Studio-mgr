#pragma once

// Dear ImGui user config of the remote build only (premake: DS_REMOTE=1). Every project that
// includes ImGui (ImGui, ImPlot, ImGuizmo, the app, the Test Engine) is compiled with this one
// file: a mix of two configs breaks memory layouts. Asserts log instead of stopping, as in Debug.
#include "../ImGuiUserConfig.hpp"

#define IMGUI_ENABLE_TEST_ENGINE
#define IMGUI_TEST_ENGINE_ENABLE_CAPTURE 1
#define IMGUI_TEST_ENGINE_ENABLE_STD_FUNCTION 1
#define IMGUI_TEST_ENGINE_ENABLE_COROUTINE_STDTHREAD_IMPL 1

// The app compiles its own stb_image_write implementation (stb_impl.cpp).
#define IMGUI_DISABLE_STB_IMAGE_WRITE_IMPLEMENTATION

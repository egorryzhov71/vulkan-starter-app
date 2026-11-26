#include <cstdint>
#include <climits>

#include <iostream>
#include <cstring>
#include <exception>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>

#include "graphics_internal.hpp"
#include "application.hpp"

namespace {

constexpr int32_t default_window_width = 1280;
constexpr int32_t default_window_height = 720;

constexpr char default_window_title[] = "Lab 3 - Texture Mapping";

GLFWwindow* glfw_window;

}

int main(int argc, char** argv) {
	int status = EXIT_SUCCESS;
	const bool smoke_test = argc == 2 && std::strcmp(argv[1], "--smoke-test") == 0;

	if (!glfwInit()) {
		std::cerr << "Failed to initialize GLFW\n";
		return EXIT_FAILURE;
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

	glfw_window = glfwCreateWindow(default_window_width, default_window_height,
	                               default_window_title, nullptr, nullptr);
	if (glfw_window == nullptr) {
		status = EXIT_FAILURE;
		goto err_null_window;
	}

	glfwSetFramebufferSizeCallback(glfw_window, [](GLFWwindow*, int width, int height){
		if (width == 0 || height == 0) {
			return;
		}

		graphics::internal::resize(width, height);
	});

	if (ImGui::CreateContext() == nullptr) {
		std::cerr << "Failed to create ImGUI context\n";
		status = EXIT_FAILURE;
		goto err_imgui_init;
	}

	if (!ImGui_ImplGlfw_InitForVulkan(glfw_window, true)) {
		std::cerr << "Failed to initialize ImGUI GLFW backend for Vulkan renderer\n";
		status = EXIT_FAILURE;
		goto err_imgui_glfw_init;
	}

	if (!graphics::internal::initialize(glfw_window)) {
		std::cerr << "Failed to initialize graphics\n";
		status = EXIT_FAILURE;
		goto err_graphics_init;
	}

	if (!application::initialize()) {
		std::cerr << "Failed to initialize application\n";
		status = EXIT_FAILURE;
		goto err_application_init;
	}

	try {
		uint32_t rendered_frames = 0;
		while (!glfwWindowShouldClose(glfw_window)) {
			glfwPollEvents();
			if (glfwWindowShouldClose(glfw_window)) {
				break;
			}
			int framebuffer_width = 0, framebuffer_height = 0;
			glfwGetFramebufferSize(glfw_window, &framebuffer_width, &framebuffer_height);
			if (framebuffer_width == 0 || framebuffer_height == 0) {
				glfwWaitEvents();
				continue;
			}
			const double time = glfwGetTime();
			ImGui_ImplGlfw_NewFrame();

			ImGui::NewFrame();
			application::update(time);
			ImGui::Render();

			graphics::internal::FrameData fd = graphics::internal::prepare();
			if (fd.command_buffer == VK_NULL_HANDLE || fd.framebuffer == VK_NULL_HANDLE) {
				status = EXIT_FAILURE;
				break;
			}
			application::render(fd);
			graphics::internal::submitAndPresent();
			if (smoke_test && ++rendered_frames >= 120) {
				break;
			}
		}
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		status = EXIT_FAILURE;
	}

	application::shutdown();
err_application_init:
	graphics::internal::shutdown();
err_graphics_init:
	ImGui_ImplGlfw_Shutdown();
err_imgui_glfw_init:
	ImGui::DestroyContext();
err_imgui_init:
	glfwDestroyWindow(glfw_window);
err_null_window:
	glfwTerminate();

	return status;
}

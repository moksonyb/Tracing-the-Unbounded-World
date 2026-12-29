cmake_minimum_required(VERSION 3.10)
project(TracingTheUnboundedWorld)

if(APPLE)
	enable_language(OBJC)
endif()

find_package(OpenGL REQUIRED)
find_package(OpenEXR REQUIRED)
find_package(Threads REQUIRED)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

add_subdirectory(external)

add_executable(project_ttuw
	cgproject/project_ttuw.cpp
	cgproject/animated_character.h
	cgproject/lab2/common.hpp
	cgproject/lab2/ray_geometry.hpp
	cgproject/lab2/gltf_model.hpp
	cgproject/lab2/vegetation.hpp
	cgproject/lab2/ponds.hpp
	cgproject/lab2/raytraced_shadows.hpp
	cgproject/lab2/scene_rendering.hpp
	cgproject/lab2/post_processing.hpp
	cgproject/render/shader.cpp
)

target_include_directories(project_ttuw PRIVATE
	external/glfw-3.1.2/include/
	external/glm-0.9.7.1/
	external/glad-3.3/include/
	external/tinygltf-2.9.3/
	cgproject/
)

target_compile_definitions(project_ttuw PRIVATE
	CGPROJECT_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/cgproject\"
)
target_link_libraries(project_ttuw PRIVATE
	OpenGL::GL
	glfw
	glad
	OpenEXR::OpenEXR
	Threads::Threads
)
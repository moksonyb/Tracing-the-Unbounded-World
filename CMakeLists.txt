cmake_minimum_required(VERSION 3.10)
project(cgproject)

if(APPLE)
	enable_language(OBJC)
endif()

find_package(OpenGL REQUIRED)
find_package(OpenEXR REQUIRED)
find_package(Threads REQUIRED)
set (CMAKE_CXX_STANDARD 11)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

add_subdirectory(external)

include_directories(
	external/glfw-3.1.2/include/
	external/glm-0.9.7.1/
	external/glad-opengl-3.3/include/
	external/tinygltf-2.9.3/
	cgproject/
)

add_executable(lab4_skeleton
	cgproject/lab4_skeleton.cpp
	cgproject/render/shader.cpp
)
target_compile_definitions(lab4_skeleton PRIVATE
	CGPROJECT_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/cgproject\"
)
target_link_libraries(lab4_skeleton
	${OPENGL_LIBRARY}
	glfw
	glad
)

add_executable(lab4_character
	cgproject/lab4_character.cpp
	cgproject/render/shader.cpp
)
target_compile_definitions(lab4_character PRIVATE
	CGPROJECT_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/cgproject\"
)
target_link_libraries(lab4_character
	${OPENGL_LIBRARY}
	glfw
	glad
)

add_executable(lab2_building
	cgproject/lab2_building.cpp
	cgproject/render/shader.cpp
)
target_compile_definitions(lab2_building PRIVATE
	CGPROJECT_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/cgproject\"
)
target_link_libraries(lab2_building
	${OPENGL_LIBRARY}
	glfw
	glad
	OpenEXR::OpenEXR
	Threads::Threads
)
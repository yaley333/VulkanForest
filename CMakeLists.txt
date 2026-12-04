cmake_minimum_required(VERSION 3.20)
project(ForestVulkan CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED COMPONENTS glslc)
set(SDL3_DIR "$ENV{VULKAN_SDK}/cmake")
find_package(SDL3 REQUIRED CONFIG)

add_executable(ForestVulkan
    src/main.cpp
    src/vk_core.cpp
    src/renderer.cpp
    src/world.cpp
    src/structures.cpp
    src/meshgen.cpp
    src/image_io.cpp
    src/vma_impl.cpp
)
target_include_directories(ForestVulkan PRIVATE "$ENV{VULKAN_SDK}/Include" src)
target_link_libraries(ForestVulkan PRIVATE Vulkan::Vulkan SDL3::SDL3)
target_compile_definitions(ForestVulkan PRIVATE SHADER_DIR="${CMAKE_BINARY_DIR}/shaders" NOMINMAX _CRT_SECURE_NO_WARNINGS)
if (MSVC)
    target_compile_options(ForestVulkan PRIVATE /MP /W3 /fp:fast /utf-8 $<$<CONFIG:Release>:/O2 /Ob2>)
endif()

# shaders
file(GLOB SHADER_SOURCES ${CMAKE_SOURCE_DIR}/shaders/*.vert ${CMAKE_SOURCE_DIR}/shaders/*.frag)
set(SPV_FILES)
foreach (SRC ${SHADER_SOURCES})
    get_filename_component(NAME ${SRC} NAME)
    set(OUT ${CMAKE_BINARY_DIR}/shaders/${NAME}.spv)
    add_custom_command(
        OUTPUT ${OUT}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
        COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -I ${CMAKE_SOURCE_DIR}/shaders ${SRC} -o ${OUT}
        DEPENDS ${SRC} ${CMAKE_SOURCE_DIR}/shaders/common.glsl
        COMMENT "glslc ${NAME}")
    list(APPEND SPV_FILES ${OUT})
endforeach ()
add_custom_target(Shaders DEPENDS ${SPV_FILES})
add_dependencies(ForestVulkan Shaders)

add_custom_command(TARGET ForestVulkan POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:ForestVulkan>)

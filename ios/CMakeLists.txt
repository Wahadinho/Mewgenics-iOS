cmake_minimum_required(VERSION 3.22)
project(MewgenicsIOS C CXX OBJCXX)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(GEN_DIR "${ROOT}/gen" CACHE PATH "generated recomp_*.c")
set(GUEST_OPT "-O1" CACHE STRING "optimisation for generated code")
set(ANGLE_DIR "${ROOT}/third_party/angle-ios")

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
set(SDL_METAL ON CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/SDL3-3.2.12 sdl3)

set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/glslang-14.3.0 glslang)

set(SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_MSL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_CPP OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/SPIRV-Cross-vulkan-sdk-1.4.304.0 spvc)

file(GLOB GEN_SOURCES CONFIGURE_DEPENDS ${GEN_DIR}/recomp_*.c)
add_library(mew_guest OBJECT ${GEN_SOURCES})
target_include_directories(mew_guest PRIVATE ${ROOT}/runtime/include ${GEN_DIR})
target_compile_options(mew_guest PRIVATE ${GUEST_OPT} -w -fwrapv -fno-strict-aliasing -ffp-contract=off -g0
    -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables)
if(EXISTS ${ROOT}/config/o0_units.txt)
  file(STRINGS ${ROOT}/config/o0_units.txt O0_UNITS REGEX "^[a-z]")
  foreach(u ${O0_UNITS})
    string(STRIP "${u}" u)
    set_source_files_properties(${GEN_DIR}/${u}.c PROPERTIES COMPILE_OPTIONS "-O0")
  endforeach()
endif()

file(GLOB RT_SOURCES CONFIGURE_DEPENDS ${ROOT}/runtime/src/*.c)
list(REMOVE_ITEM RT_SOURCES "${ROOT}/runtime/src/w64_jit.c")

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/AppIcon.png" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
add_executable(Mewgenics MACOSX_BUNDLE
    ${CMAKE_CURRENT_SOURCE_DIR}/AppIcon.png
    ${CMAKE_CURRENT_SOURCE_DIR}/ios_main.m
    ${CMAKE_CURRENT_SOURCE_DIR}/MewSceneDelegate.m
    ${RT_SOURCES}
    ${ROOT}/runtime/include/eh64.c
    ${ROOT}/runtime/src/glsl_xlate.cpp
    $<TARGET_OBJECTS:mew_guest>
)

target_include_directories(Mewgenics PRIVATE
    ${ROOT}/runtime/include
    ${ROOT}/runtime/src
    ${GEN_DIR}
    ${ANGLE_DIR}/include
    ${ROOT}/third_party/glslang-14.3.0
    ${ROOT}/third_party/SPIRV-Cross-vulkan-sdk-1.4.304.0
)

target_compile_options(Mewgenics PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-O2 -g -fwrapv -fno-strict-aliasing -ffp-contract=off -fsigned-char -Wno-unused-function>
    $<$<COMPILE_LANGUAGE:CXX>:-O2 -std=c++17>
)

target_link_libraries(Mewgenics PRIVATE
    SDL3::SDL3-static
    glslang
    glslang-default-resource-limits
    SPIRV
    spirv-cross-glsl
    spirv-cross-core
    "${ANGLE_DIR}/libEGL.framework"
    "${ANGLE_DIR}/libGLESv2.framework"
    "-framework QuartzCore"
    "-framework Metal"
)

set_target_properties(Mewgenics PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "www.vrkutak.com.mew"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "2"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.0"
    XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_SOURCE_DIR}/Mewgenics.entitlements"
    XCODE_EMBED_FRAMEWORKS "${ANGLE_DIR}/libEGL.framework;${ANGLE_DIR}/libGLESv2.framework"
    XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY ON
    XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks"
    LINKER_LANGUAGE CXX
)

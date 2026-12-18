cmake_minimum_required(VERSION 3.20)

project(JoltPhysicsSamplesOHOS LANGUAGES CXX)

# Repository root (this file lives in Build/OHOS)
set(PHYSICS_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# HarmonyOS: use the Vulkan renderer, CPU compute fallback, object stream and
# the debug renderer / profiler exactly like the Android Samples build.
set(ENABLE_OBJECT_STREAM ON)
set(JPH_USE_VK ON)
set(JPH_USE_DX12 OFF)
set(JPH_USE_MTL OFF)
set(JPH_USE_WGPU OFF)
set(JPH_USE_CPU_COMPUTE ON)
set(JPH_SHADER_OPTIMIZATION ON)
set(INTERPROCEDURAL_OPTIMIZATION OFF)
set(GENERATE_DEBUG_SYMBOLS OFF)
set(ENABLE_ALL_WARNINGS OFF)
set(USE_ASSERTS OFF)

# The NAPI bridge is compiled into the Samples shared library
set(OHOS_NAPI_BRIDGE "${CMAKE_CURRENT_SOURCE_DIR}/ohos_napi.cpp")

# Make the targets: Jolt library, TestFramework, Samples (shared lib)
include(${PHYSICS_REPO_ROOT}/Jolt/Jolt.cmake)
include(${PHYSICS_REPO_ROOT}/TestFramework/TestFramework.cmake)
if (NOT TEST_FRAMEWORK_AVAILABLE)
	message(FATAL_ERROR "Cannot build Samples: Vulkan is not available for shader compilation.")
endif()
include(${PHYSICS_REPO_ROOT}/Samples/Samples.cmake)

# JPH_DEBUG_RENDERER / JPH_PROFILE_ENABLED must match the Samples expectations
target_compile_definitions(Samples PUBLIC JPH_DEBUG_RENDERER JPH_PROFILE_ENABLED)
target_compile_definitions(Jolt PUBLIC JPH_DEBUG_RENDERER JPH_PROFILE_ENABLED)
target_compile_definitions(TestFramework PUBLIC JPH_DEBUG_RENDERER JPH_PROFILE_ENABLED)

# NAPI bridge dependencies: rawfile (asset extraction), ACE NDK (XComponent callbacks)
target_link_libraries(Samples PUBLIC rawfile.z ace_ndk.z)

# Also build the exact same code as a STATIC library so that DevEco Studio can
# compile only the NAPI bridge and link everything into its own module. This is
# required because importing a prebuilt .so from entry/libs does not register a
# NAPI module; the .so must be produced by DevEco's externalNativeOptions.
add_library(SamplesCore STATIC ${SAMPLES_SRC_FILES})
target_include_directories(SamplesCore PUBLIC ${SAMPLES_ROOT})
target_link_libraries(SamplesCore PUBLIC TestFramework)
target_compile_definitions(SamplesCore PUBLIC JPH_DEBUG_RENDERER JPH_PROFILE_ENABLED)

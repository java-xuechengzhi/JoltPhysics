cmake_minimum_required(VERSION 3.5.0)
project(JoltPhysicsSamples LANGUAGES CXX)

set(NATIVERENDER_ROOT_PATH ${CMAKE_CURRENT_SOURCE_DIR})

if(DEFINED PACKAGE_FIND_FILE)
    include(${PACKAGE_FIND_FILE})
endif()

include_directories(${NATIVERENDER_ROOT_PATH}
                    ${NATIVERENDER_ROOT_PATH}/include)

# Prebuilt static libraries (cross-compiled for OHOS, both archs)
foreach(LIB Jolt TestFramework SamplesCore)
    add_library(${LIB} STATIC IMPORTED)
    set_target_properties(${LIB} PROPERTIES
        IMPORTED_LOCATION ${NATIVERENDER_ROOT_PATH}/libs/${OHOS_ARCH}/lib${LIB}.a)
endforeach()

# The NAPI module: compile only the bridge, link the prebuilt Jolt Samples core
add_library(samples SHARED ohos_napi.cpp)
target_compile_definitions(samples PUBLIC JPH_DEBUG_RENDERER JPH_PROFILE_ENABLED)
target_link_libraries(samples PUBLIC
    SamplesCore TestFramework Jolt
    libace_napi.z.so libhilog_ndk.z.so
    librawfile.z.so libace_ndk.z.so
    libnative_window.so libvulkan.so)

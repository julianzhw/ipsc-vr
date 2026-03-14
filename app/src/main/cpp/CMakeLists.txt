# ─────────────────────────────────────────────────────────────────────────────
# CMakeLists.txt — IPSC VR  (Meta Quest 3 · OpenXR · OpenGL ES 3.0)
# ─────────────────────────────────────────────────────────────────────────────
cmake_minimum_required(VERSION 3.22)
project(ipsc_vr LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── Source files ─────────────────────────────────────────────────────────────
set(SOURCES
    main.cpp
    core/XRContext.cpp
    core/InputSystem.cpp
    game/GameManager.cpp
    game/IPSCScoring.cpp
    weapons/WeaponSystem.cpp
    stages/StageDefinition.cpp
    rendering/Renderer.cpp
    audio/AudioSystem.cpp
    ui/VRHUD.cpp
    physics/PhysicsSystem.cpp
)

# ── Shared library (NativeActivity requires a shared lib named "main") ──────
add_library(main SHARED ${SOURCES})

# ── Include directories ─────────────────────────────────────────────────────
target_include_directories(main PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${OCULUS_SDK_ROOT}/OpenXR/Include
    ${OCULUS_SDK_ROOT}/OpenXR/Include/openxr
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glm/glm-master
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
)

# ── OpenXR loader (pre-built shared library from Meta XR SDK) ───────────────
add_library(openxr_loader SHARED IMPORTED)
set_target_properties(openxr_loader PROPERTIES
    IMPORTED_LOCATION
        ${OCULUS_SDK_ROOT}/OpenXR/Libs/Android/arm64-v8a/libopenxr_loader.so
)

# ── System / platform libraries ─────────────────────────────────────────────
find_library(ANDROID_LIB   android)
find_library(LOG_LIB       log)
find_library(EGL_LIB       EGL)
find_library(GLESV3_LIB    GLESv3)
find_library(OPENSLES_LIB  OpenSLES)
find_library(AAUDIO_LIB    aaudio)

target_link_libraries(main PRIVATE
    openxr_loader
    ${ANDROID_LIB}
    ${LOG_LIB}
    ${EGL_LIB}
    ${GLESV3_LIB}
    ${OPENSLES_LIB}
    ${AAUDIO_LIB}
)

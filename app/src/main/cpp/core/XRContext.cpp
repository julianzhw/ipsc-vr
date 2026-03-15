// ─────────────────────────────────────────────────────────────────────────────
// XRContext.cpp — OpenXR session management for Meta Quest 3
// ─────────────────────────────────────────────────────────────────────────────
#include "XRContext.h"

#include <android_native_app_glue.h>

#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_ANDROID
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstring>
#include <vector>

namespace ipsc {

// ── EGL helpers ──────────────────────────────────────────────────────────────

bool XRContext::InitEGL() {
    eglDisplay_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (eglDisplay_ == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed");
        return false;
    }

    EGLint major, minor;
    if (!eglInitialize(eglDisplay_, &major, &minor)) {
        LOGE("eglInitialize failed");
        return false;
    }
    LOGI("EGL %d.%d initialized", major, minor);

    // Require OpenGL ES 3.0
    const EGLint configAttribs[] = {
        EGL_RED_SIZE,       8,
        EGL_GREEN_SIZE,     8,
        EGL_BLUE_SIZE,      8,
        EGL_ALPHA_SIZE,     8,
        EGL_DEPTH_SIZE,     0,      // depth handled by XR swapchain
        EGL_STENCIL_SIZE,   0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_NONE
    };

    EGLint numConfigs = 0;
    if (!eglChooseConfig(eglDisplay_, configAttribs, &eglConfig_, 1, &numConfigs)
        || numConfigs == 0) {
        LOGE("eglChooseConfig failed");
        return false;
    }

    const EGLint contextAttribs[] = {
        EGL_CONTEXT_MAJOR_VERSION, 3,
        EGL_CONTEXT_MINOR_VERSION, 0,
        EGL_NONE
    };

    eglContext_ = eglCreateContext(eglDisplay_, eglConfig_,
                                   EGL_NO_CONTEXT, contextAttribs);
    if (eglContext_ == EGL_NO_CONTEXT) {
        LOGE("eglCreateContext failed");
        return false;
    }

    // Create a tiny pbuffer surface (Quest doesn't render to an on-screen surface)
    const EGLint surfaceAttribs[] = {
        EGL_WIDTH,  16,
        EGL_HEIGHT, 16,
        EGL_NONE
    };
    eglSurface_ = eglCreatePbufferSurface(eglDisplay_, eglConfig_, surfaceAttribs);
    if (eglSurface_ == EGL_NO_SURFACE) {
        LOGE("eglCreatePbufferSurface failed");
        return false;
    }

    if (!eglMakeCurrent(eglDisplay_, eglSurface_, eglSurface_, eglContext_)) {
        LOGE("eglMakeCurrent failed");
        return false;
    }

    LOGI("EGL context created (OpenGL ES 3.0)");
    return true;
}

void XRContext::ShutdownEGL() {
    if (eglDisplay_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(eglDisplay_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (eglSurface_ != EGL_NO_SURFACE) {
            eglDestroySurface(eglDisplay_, eglSurface_);
            eglSurface_ = EGL_NO_SURFACE;
        }
        if (eglContext_ != EGL_NO_CONTEXT) {
            eglDestroyContext(eglDisplay_, eglContext_);
            eglContext_ = EGL_NO_CONTEXT;
        }
        eglTerminate(eglDisplay_);
        eglDisplay_ = EGL_NO_DISPLAY;
    }
}

// ── Initialize ───────────────────────────────────────────────────────────────

bool XRContext::Initialize(struct android_app* app) {
    LOGI("XRContext::Initialize - starting");
    
    // ── 1. Load OpenXR loader on Android ─────────────────────────────────
    PFN_xrInitializeLoaderKHR xrInitializeLoader = nullptr;
    XrResult res = xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                          reinterpret_cast<PFN_xrVoidFunction*>(&xrInitializeLoader));
    LOGI("xrGetInstanceProcAddr(xrInitializeLoaderKHR) = %d, ptr=%p", (int)res, xrInitializeLoader);
    
    if (xrInitializeLoader) {
        XrLoaderInitInfoAndroidKHR loaderInfo{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        loaderInfo.applicationVM      = app->activity->vm;
        loaderInfo.applicationContext = app->activity->clazz;
        res = xrInitializeLoader(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo));
        LOGI("xrInitializeLoaderKHR result = %d", (int)res);
        if (XR_FAILED(res)) {
            LOGE("xrInitializeLoaderKHR failed!");
        }
    }

    // ── 2. Create XrInstance ─────────────────────────────────────────────
    const char* extensions[] = {
        XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
    };

    XrInstanceCreateInfoAndroidKHR androidInfo{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    androidInfo.applicationVM      = app->activity->vm;
    androidInfo.applicationActivity = app->activity->clazz;

    XrInstanceCreateInfo createInfo{XR_TYPE_INSTANCE_CREATE_INFO};
    createInfo.next                    = &androidInfo;
    createInfo.enabledExtensionCount   = 2;
    createInfo.enabledExtensionNames   = extensions;
    std::strncpy(createInfo.applicationInfo.applicationName, "IPSC VR", XR_MAX_APPLICATION_NAME_SIZE);
    createInfo.applicationInfo.applicationVersion = 1;
    std::strncpy(createInfo.applicationInfo.engineName, "IPSC Engine", XR_MAX_ENGINE_NAME_SIZE);
    createInfo.applicationInfo.engineVersion = 1;
    createInfo.applicationInfo.apiVersion    = XR_CURRENT_API_VERSION;

    XR_CHECK_RET(xrCreateInstance(&createInfo, &instance_), false);
    LOGI("XrInstance created");

    // Log runtime info
    XrInstanceProperties instanceProps{XR_TYPE_INSTANCE_PROPERTIES};
    xrGetInstanceProperties(instance_, &instanceProps);
    LOGI("OpenXR Runtime: %s v%u.%u.%u", instanceProps.runtimeName,
         XR_VERSION_MAJOR(instanceProps.runtimeVersion),
         XR_VERSION_MINOR(instanceProps.runtimeVersion),
         XR_VERSION_PATCH(instanceProps.runtimeVersion));

    // ── 3. Get system (Head-Mounted Display) ─────────────────────────────
    XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XR_CHECK_RET(xrGetSystem(instance_, &systemInfo, &systemId_), false);
    LOGI("XrSystem acquired: id=%llu", (unsigned long long)systemId_);

    // ── 4. Verify OpenGL ES graphics requirements ────────────────────────
    PFN_xrGetOpenGLESGraphicsRequirementsKHR xrGetOpenGLESGraphicsRequirementsKHR = nullptr;
    XR_CHECK(xrGetInstanceProcAddr(instance_, "xrGetOpenGLESGraphicsRequirementsKHR",
                                   reinterpret_cast<PFN_xrVoidFunction*>(
                                       &xrGetOpenGLESGraphicsRequirementsKHR)));
    XrGraphicsRequirementsOpenGLESKHR gfxReqs{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    XR_CHECK_RET(xrGetOpenGLESGraphicsRequirementsKHR(instance_, systemId_, &gfxReqs), false);

    // ── 5. Initialize EGL ────────────────────────────────────────────────
    if (!InitEGL()) {
        LOGE("Failed to initialize EGL");
        return false;
    }

    // ── 6. Create XrSession ──────────────────────────────────────────────
    XrGraphicsBindingOpenGLESAndroidKHR gfxBinding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    gfxBinding.display = eglDisplay_;
    gfxBinding.config  = eglConfig_;
    gfxBinding.context = eglContext_;

    XrSessionCreateInfo sessionCreateInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionCreateInfo.next     = &gfxBinding;
    sessionCreateInfo.systemId = systemId_;
    XR_CHECK_RET(xrCreateSession(instance_, &sessionCreateInfo, &session_), false);
    LOGI("XrSession created");

    // ── 7. Create reference spaces ───────────────────────────────────────
    XrPosef identityPose{};
    identityPose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
    identityPose.position    = {0.0f, 0.0f, 0.0f};

    XrReferenceSpaceCreateInfo localSpaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    localSpaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    localSpaceInfo.poseInReferenceSpace = identityPose;
    XR_CHECK_RET(xrCreateReferenceSpace(session_, &localSpaceInfo, &localSpace_), false);

    XrReferenceSpaceCreateInfo stageSpaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    stageSpaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    stageSpaceInfo.poseInReferenceSpace = identityPose;
    XR_CHECK_RET(xrCreateReferenceSpace(session_, &stageSpaceInfo, &stageSpace_), false);

    XrReferenceSpaceCreateInfo viewSpaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    viewSpaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    viewSpaceInfo.poseInReferenceSpace = identityPose;
    XR_CHECK_RET(xrCreateReferenceSpace(session_, &viewSpaceInfo, &viewSpace_), false);

    LOGI("Reference spaces created (LOCAL, STAGE, VIEW)");

    // Session will be started in HandleSessionStateChange when state becomes READY

    // ── 8. Enumerate and create swapchains ───────────────────────────────
    uint32_t viewConfigViewCount = 0;
    XR_CHECK(xrEnumerateViewConfigurationViews(instance_, systemId_,
                                                viewConfigType_, 0,
                                                &viewConfigViewCount, nullptr));

    std::vector<XrViewConfigurationView> viewConfigs(viewConfigViewCount,
                                                      {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    XR_CHECK(xrEnumerateViewConfigurationViews(instance_, systemId_,
                                                viewConfigType_,
                                                viewConfigViewCount,
                                                &viewConfigViewCount,
                                                viewConfigs.data()));

    swapchains_.resize(viewConfigViewCount);

    for (uint32_t i = 0; i < viewConfigViewCount; i++) {
        const auto& vc = viewConfigs[i];
        LOGI("View %u: recommended %ux%u, max %ux%u", i,
             vc.recommendedImageRectWidth, vc.recommendedImageRectHeight,
             vc.maxImageRectWidth, vc.maxImageRectHeight);

        XrSwapchainCreateInfo swapchainInfo{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swapchainInfo.usageFlags  = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT |
                                    XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        swapchainInfo.format      = GL_SRGB8_ALPHA8;
        swapchainInfo.sampleCount = vc.recommendedSwapchainSampleCount;
        swapchainInfo.width       = vc.recommendedImageRectWidth;
        swapchainInfo.height      = vc.recommendedImageRectHeight;
        swapchainInfo.faceCount   = 1;
        swapchainInfo.arraySize   = 1;
        swapchainInfo.mipCount    = 1;

        auto& sc = swapchains_[i];
        sc.width  = (int32_t)swapchainInfo.width;
        sc.height = (int32_t)swapchainInfo.height;

        XR_CHECK_RET(xrCreateSwapchain(session_, &swapchainInfo, &sc.swapchain), false);

        uint32_t imageCount = 0;
        XR_CHECK(xrEnumerateSwapchainImages(sc.swapchain, 0, &imageCount, nullptr));
        sc.images.resize(imageCount, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        XR_CHECK(xrEnumerateSwapchainImages(
            sc.swapchain, imageCount, &imageCount,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(sc.images.data())));

        LOGI("Swapchain %u: %dx%d, %u images", i, sc.width, sc.height, imageCount);
    }

    LOGI("XRContext initialized successfully");
    return true;
}

// ── PollEvents ───────────────────────────────────────────────────────────────

void XRContext::PollEvents() {
    XrEventDataBuffer eventData{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(instance_, &eventData) == XR_SUCCESS) {
        switch (eventData.type) {
            case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: {
                auto* stateEvent =
                    reinterpret_cast<XrEventDataSessionStateChanged*>(&eventData);
                LOGI("Session state changed: %d -> %d",
                     (int)sessionState_, (int)stateEvent->state);
                HandleSessionStateChange(stateEvent->state);
                break;
            }
            case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING: {
                LOGW("Instance loss pending");
                break;
            }
            case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING: {
                LOGI("Reference space change pending");
                break;
            }
            case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED: {
                LOGI("Interaction profile changed");
                break;
            }
            default:
                LOGI("Unhandled XR event type: %d", (int)eventData.type);
                break;
        }
        eventData = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

// ── HandleSessionStateChange ─────────────────────────────────────────────────

void XRContext::HandleSessionStateChange(XrSessionState newState) {
    sessionState_ = newState;

    switch (newState) {
        case XR_SESSION_STATE_READY: {
            XrSessionBeginInfo beginInfo{XR_TYPE_SESSION_BEGIN_INFO};
            beginInfo.primaryViewConfigurationType = viewConfigType_;
            XR_CHECK(xrBeginSession(session_, &beginInfo));
            sessionRunning_ = true;
            LOGI("Session READY — begun");
            break;
        }
        case XR_SESSION_STATE_STOPPING: {
            sessionRunning_ = false;
            XR_CHECK(xrEndSession(session_));
            LOGI("Session STOPPING — ended");
            break;
        }
        case XR_SESSION_STATE_FOCUSED: {
            LOGI("Session FOCUSED");
            break;
        }
        case XR_SESSION_STATE_VISIBLE: {
            LOGI("Session VISIBLE");
            break;
        }
        case XR_SESSION_STATE_SYNCHRONIZED: {
            LOGI("Session SYNCHRONIZED");
            break;
        }
        case XR_SESSION_STATE_IDLE: {
            LOGI("Session IDLE");
            break;
        }
        case XR_SESSION_STATE_LOSS_PENDING: {
            LOGW("Session LOSS_PENDING");
            sessionRunning_ = false;
            break;
        }
        case XR_SESSION_STATE_EXITING: {
            LOGI("Session EXITING");
            sessionRunning_ = false;
            break;
        }
        default:
            break;
    }
}

// ── BeginFrame / EndFrame ────────────────────────────────────────────────────

bool XRContext::BeginFrame(XrFrameState& frameState) {
    frameState = {XR_TYPE_FRAME_STATE};
    XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
    XR_CHECK_RET(xrWaitFrame(session_, &waitInfo, &frameState), false);

    XrFrameBeginInfo beginInfo{XR_TYPE_FRAME_BEGIN_INFO};
    XR_CHECK_RET(xrBeginFrame(session_, &beginInfo), false);

    return true;
}

void XRContext::EndFrame(const XrFrameState& frameState,
                         std::vector<XrCompositionLayerProjectionView>& projViews) {
    XrCompositionLayerProjection projLayer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    projLayer.space     = localSpace_;
    projLayer.viewCount = (uint32_t)projViews.size();
    projLayer.views     = projViews.data();

    const XrCompositionLayerBaseHeader* layers[] = {
        reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projLayer)
    };

    XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
    endInfo.displayTime          = frameState.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

    if (frameState.shouldRender == XR_TRUE) {
        endInfo.layerCount = 1;
        endInfo.layers     = layers;
    } else {
        endInfo.layerCount = 0;
        endInfo.layers     = nullptr;
    }

    LOGI("EndFrame: layerCount=%d, shouldRender=%d", endInfo.layerCount, frameState.shouldRender);
    XR_CHECK(xrEndFrame(session_, &endInfo));
}

// ── GetHeadPose ──────────────────────────────────────────────────────────────

XrSpaceLocation XRContext::GetHeadPose(XrTime predictedTime) const {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    XR_CHECK(xrLocateSpace(viewSpace_, localSpace_, predictedTime, &location));
    return location;
}

// ── GetViews ─────────────────────────────────────────────────────────────────

std::vector<XrView> XRContext::GetViews(XrTime predictedTime) const {
    XrViewLocateInfo locateInfo{XR_TYPE_VIEW_LOCATE_INFO};
    locateInfo.viewConfigurationType = viewConfigType_;
    locateInfo.displayTime           = predictedTime;
    locateInfo.space                 = localSpace_;

    XrViewState viewState{XR_TYPE_VIEW_STATE};
    uint32_t viewCount = 0;
    xrLocateViews(session_, &locateInfo, &viewState, 0, &viewCount, nullptr);

    std::vector<XrView> views(viewCount, {XR_TYPE_VIEW});
    XR_CHECK(xrLocateViews(session_, &locateInfo, &viewState,
                            viewCount, &viewCount, views.data()));
    return views;
}

// ── Shutdown ─────────────────────────────────────────────────────────────────

void XRContext::Shutdown() {
    for (auto& sc : swapchains_) {
        if (sc.swapchain != XR_NULL_HANDLE) {
            xrDestroySwapchain(sc.swapchain);
            sc.swapchain = XR_NULL_HANDLE;
        }
    }
    swapchains_.clear();

    if (viewSpace_ != XR_NULL_HANDLE) {
        xrDestroySpace(viewSpace_);
        viewSpace_ = XR_NULL_HANDLE;
    }
    if (stageSpace_ != XR_NULL_HANDLE) {
        xrDestroySpace(stageSpace_);
        stageSpace_ = XR_NULL_HANDLE;
    }
    if (localSpace_ != XR_NULL_HANDLE) {
        xrDestroySpace(localSpace_);
        localSpace_ = XR_NULL_HANDLE;
    }

    if (session_ != XR_NULL_HANDLE) {
        xrDestroySession(session_);
        session_ = XR_NULL_HANDLE;
    }
    if (instance_ != XR_NULL_HANDLE) {
        xrDestroyInstance(instance_);
        instance_ = XR_NULL_HANDLE;
    }

    ShutdownEGL();
    LOGI("XRContext shut down");
}

} // namespace ipsc

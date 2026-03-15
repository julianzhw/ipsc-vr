// ─────────────────────────────────────────────────────────────────────────────
// XRContext.h — OpenXR session management for Meta Quest 3
// ─────────────────────────────────────────────────────────────────────────────
#ifndef IPSC_VR_XRCONTEXT_H
#define IPSC_VR_XRCONTEXT_H

#include "Types.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <openxr/openxr.h>

// Forward declare OpenXR types (defined in openxr_platform.h)
struct XrSwapchainImageOpenGLESKHR;
struct XrGraphicsBindingOpenGLESAndroidKHR;
struct XrGraphicsRequirementsOpenGLESKHR;
struct XrInstanceCreateInfoAndroidKHR;
struct XrLoaderInitInfoAndroidKHR;

#include <vector>
#include <string>

struct android_app;

namespace ipsc {

struct SwapchainInfo {
    XrSwapchain                          swapchain = XR_NULL_HANDLE;
    int32_t                              width     = 0;
    int32_t                              height    = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
};

class XRContext {
public:
    XRContext()  = default;
    ~XRContext() = default;

    // Non-copyable
    XRContext(const XRContext&) = delete;
    XRContext& operator=(const XRContext&) = delete;

    bool Initialize(struct android_app* app);
    void Shutdown();

    void PollEvents();
    void HandleSessionStateChange(XrSessionState newState);

    bool BeginFrame(XrFrameState& frameState);
    void EndFrame(const XrFrameState& frameState,
                  std::vector<XrCompositionLayerProjectionView>& projViews);

    XrSpaceLocation          GetHeadPose(XrTime predictedTime) const;
    std::vector<XrView>      GetViews(XrTime predictedTime) const;

    // Getters
    XrInstance      GetInstance()      const { return instance_; }
    XrSession       GetSession()       const { return session_; }
    XrSystemId      GetSystemId()      const { return systemId_; }
    XrSpace         GetLocalSpace()    const { return localSpace_; }
    XrSpace         GetStageSpace()    const { return stageSpace_; }
    XrSpace         GetViewSpace()     const { return viewSpace_; }
    XrSessionState  GetSessionState()  const { return sessionState_; }
    bool            IsSessionRunning() const { return sessionRunning_; }
    bool            IsSessionFocused() const { return sessionState_ == XR_SESSION_STATE_FOCUSED; }
    uint32_t        GetViewCount()     const { return (uint32_t)swapchains_.size(); }

    const SwapchainInfo& GetSwapchain(uint32_t eye) const { return swapchains_[eye]; }

private:
    bool InitEGL();
    void ShutdownEGL();

    XrInstance     instance_    = XR_NULL_HANDLE;
    XrSession      session_     = XR_NULL_HANDLE;
    XrSystemId     systemId_    = XR_NULL_SYSTEM_ID;

    XrSpace        localSpace_  = XR_NULL_HANDLE;
    XrSpace        stageSpace_  = XR_NULL_HANDLE;
    XrSpace        viewSpace_   = XR_NULL_HANDLE;

    XrSessionState sessionState_   = XR_SESSION_STATE_UNKNOWN;
    bool           sessionRunning_ = false;

    std::vector<SwapchainInfo> swapchains_;

    // EGL
    EGLDisplay eglDisplay_ = EGL_NO_DISPLAY;
    EGLContext eglContext_  = EGL_NO_CONTEXT;
    EGLSurface eglSurface_  = EGL_NO_SURFACE;
    EGLConfig  eglConfig_   = nullptr;

    // View configuration
    XrViewConfigurationType viewConfigType_ = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
};

} // namespace ipsc

#endif // IPSC_VR_XRCONTEXT_H

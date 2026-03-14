// ─────────────────────────────────────────────────────────────────────────────
// main.cpp — android_main entry point and game loop for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────

#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_ANDROID

#include <android_native_app_glue.h>
#include <android/native_activity.h>

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "core/Types.h"
#include "core/XRContext.h"
#include "core/InputSystem.h"
#include "game/GameManager.h"
#include "game/IPSCScoring.h"
#include "weapons/WeaponSystem.h"
#include "stages/StageDefinition.h"
#include "rendering/Renderer.h"
#include "audio/AudioSystem.h"

#include <chrono>
#include <cstdlib>

// ── Module instances ─────────────────────────────────────────────────────────

static ipsc::XRContext   s_xr;
static ipsc::InputSystem s_input;
static ipsc::GameManager s_game;
static ipsc::AudioSystem s_audio;
static WeaponSystem      s_weapon;
static Renderer          s_renderer;
static StageLibrary      s_stages;

static bool s_initialized  = false;
static bool s_windowReady  = false;

// ── XrView → glm matrix helpers ─────────────────────────────────────────────

static glm::mat4 XrPoseToViewMatrix(const XrPosef& pose) {
    glm::quat q(pose.orientation.w, pose.orientation.x,
                pose.orientation.y, pose.orientation.z);
    glm::vec3 p(pose.position.x, pose.position.y, pose.position.z);

    // View matrix is inverse of the eye transform
    glm::mat4 rot   = glm::mat4_cast(glm::inverse(q));
    glm::mat4 trans  = glm::translate(glm::mat4(1.0f), -p);
    return rot * trans;
}

static glm::mat4 XrFovToProjectionMatrix(const XrFovf& fov, float nearZ, float farZ) {
    float left   = nearZ * tanf(fov.angleLeft);
    float right  = nearZ * tanf(fov.angleRight);
    float up     = nearZ * tanf(fov.angleUp);
    float down   = nearZ * tanf(fov.angleDown);

    float width  = right - left;
    float height = up - down;

    glm::mat4 proj(0.0f);
    proj[0][0] = 2.0f * nearZ / width;
    proj[1][1] = 2.0f * nearZ / height;
    proj[2][0] = (right + left) / width;
    proj[2][1] = (up + down) / height;
    proj[2][2] = -(farZ + nearZ) / (farZ - nearZ);
    proj[2][3] = -1.0f;
    proj[3][2] = -(2.0f * farZ * nearZ) / (farZ - nearZ);
    return proj;
}

// ── App command handler ─────────────────────────────────────────────────────

static void HandleAppCmd(struct android_app* app, int32_t cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            LOGI("APP_CMD_INIT_WINDOW");
            s_windowReady = true;
            break;

        case APP_CMD_TERM_WINDOW:
            LOGI("APP_CMD_TERM_WINDOW");
            s_windowReady = false;
            break;

        case APP_CMD_DESTROY:
            LOGI("APP_CMD_DESTROY");
            break;

        default:
            break;
    }
}

// ── Initialization ──────────────────────────────────────────────────────────

static bool InitializeAll(struct android_app* app) {
    LOGI("Initializing IPSC VR...");

    // 1. XR
    if (!s_xr.Initialize(app)) {
        LOGE("Failed to initialize XRContext");
        return false;
    }

    // 2. Renderer
    if (!s_renderer.Initialize(app)) {
        LOGE("Failed to initialize Renderer");
        return false;
    }

    // Set up swapchain framebuffers for each eye
    uint32_t viewCount = s_xr.GetViewCount();
    for (uint32_t i = 0; i < viewCount; i++) {
        const ipsc::SwapchainInfo& sc = s_xr.GetSwapchain(i);
        s_renderer.InitSwapchainFramebuffers(sc.images, sc.width, sc.height);
    }

    // 3. Input
    if (!s_input.Initialize(s_xr.GetInstance(), s_xr.GetSession())) {
        LOGE("Failed to initialize InputSystem");
        return false;
    }

    // 4. Audio
    AAssetManager* assetMgr = app->activity->assetManager;
    if (!s_audio.Initialize(assetMgr)) {
        LOGE("Failed to initialize AudioSystem");
        return false;
    }
    s_audio.LoadAllSounds(assetMgr);

    // 5. Stage library
    s_stages.RegisterAll();
    LOGI("Loaded %zu stages", s_stages.GetStageCount());

    // 6. Game manager
    s_game.Initialize();

    s_game.SetBeepCallback([&]() {
        s_audio.Play(ipsc::SoundId::Beeper);
    });

    s_game.SetSoundCallback([&](ipsc::SoundId id) {
        s_audio.Play(id);
    });

    s_game.SetHapticCallback([&](ipsc::Hand hand, float amplitude, float durationSec) {
        s_input.TriggerHaptic(s_xr.GetSession(), hand, amplitude, durationSec);
    });

    // 7. Weapon
    s_weapon.Initialize(WeaponType::Production);

    s_initialized = true;
    LOGI("IPSC VR initialized successfully");
    return true;
}

// ── Shutdown ────────────────────────────────────────────────────────────────

static void ShutdownAll() {
    LOGI("Shutting down IPSC VR...");

    // Reverse order
    s_weapon = WeaponSystem();
    s_audio.Shutdown();
    s_input.Shutdown();
    s_renderer.Shutdown();
    s_xr.Shutdown();

    s_initialized = false;
    LOGI("IPSC VR shut down");
}

// ── Entry point ─────────────────────────────────────────────────────────────

void android_main(struct android_app* app) {
    app->onAppCmd = HandleAppCmd;

    // Wait for window before initializing XR
    while (!s_windowReady) {
        int events;
        struct android_poll_source* source;
        while (ALooper_pollAll(100, nullptr, &events, (void**)&source) >= 0) {
            if (source) source->process(app, source);
        }
        if (app->destroyRequested) return;
    }

    if (!InitializeAll(app)) {
        LOGE("Initialization failed — exiting");
        ShutdownAll();
        return;
    }

    // ── Timing ──────────────────────────────────────────────────────────────
    using Clock = std::chrono::steady_clock;
    auto lastFrameTime = Clock::now();

    // ── Main loop ───────────────────────────────────────────────────────────
    while (!app->destroyRequested) {

        // ── Poll Android events ─────────────────────────────────────────────
        {
            int events;
            struct android_poll_source* source;
            while (ALooper_pollAll(0, nullptr, &events, (void**)&source) >= 0) {
                if (source) source->process(app, source);
            }
        }

        // ── Poll XR events ──────────────────────────────────────────────────
        s_xr.PollEvents();

        if (!s_xr.IsSessionRunning()) {
            continue;
        }

        // ── Begin XR frame ──────────────────────────────────────────────────
        XrFrameState frameState{XR_TYPE_FRAME_STATE};
        if (!s_xr.BeginFrame(frameState)) {
            continue;
        }

        std::vector<XrCompositionLayerProjectionView> projViews;

        if (frameState.shouldRender) {

            // ── Timing ──────────────────────────────────────────────────────
            auto now = Clock::now();
            float deltaTime = std::chrono::duration<float>(now - lastFrameTime).count();
            lastFrameTime = now;

            // Clamp to avoid physics explosions on hitches
            if (deltaTime > 0.1f) deltaTime = 0.1f;

            // ── Update input ────────────────────────────────────────────────
            s_input.Update(s_xr.GetSession(), s_xr.GetStageSpace(),
                           frameState.predictedDisplayTime);

            const ipsc::InputState& input = s_input.GetState();

            // ── Update systems ──────────────────────────────────────────────
            s_game.Update(deltaTime, input);
            s_weapon.Update(deltaTime);

            // ── Input handling ──────────────────────────────────────────────
            // Right trigger → fire
            if (input.Right().triggerJustClicked) {
                if (s_weapon.CanFire()) {
                    bool fired = s_weapon.Fire();
                    if (fired) {
                        s_game.RecordShot();

                        // Ray cast from muzzle
                        ipsc::Transform gripPose = s_input.GetGripPose(ipsc::Hand::Right);
                        ::Transform weaponGrip;
                        weaponGrip.position    = gripPose.position;
                        weaponGrip.orientation = gripPose.orientation;
                        Ray muzzleRay = s_weapon.GetMuzzleRay(weaponGrip);

                        // TODO: physics ray cast
                        // RayHit hit = s_physics.Raycast(muzzleRay);
                        // if (hit.hit) {
                        //     ipsc::HitZone zone = ...;
                        //     s_game.RecordHit(hit.targetId, zone, hit.point);
                        // }

                        s_audio.Play(ipsc::SoundId::Gunshot);
                        s_input.TriggerHaptic(s_xr.GetSession(), ipsc::Hand::Right,
                                              0.8f, 0.08f);

                        // Eject brass
                        s_audio.Play(ipsc::SoundId::BrassEject);
                    }
                } else {
                    s_audio.Play(ipsc::SoundId::DryFire);
                }
            }

            // A button or left grip+thumbstick down → reload
            if (input.Right().aJustPressed ||
                (input.Left().gripClicked &&
                 input.Left().thumbstick.y < -0.5f)) {
                s_weapon.StartReload();
                s_audio.Play(ipsc::SoundId::MagOut);
            }

            // B button → start stage (if in StageSelect state)
            if (input.Right().bJustPressed &&
                s_game.GetState() == ipsc::GameState::StageSelect) {
                const auto& allStages = s_stages.GetAllStages();
                if (!allStages.empty()) {
                    s_game.StartStage(allStages[0]);
                }
            }

            // Left menu → abort stage
            if (input.Left().menuJustPressed) {
                s_game.AbortStage();
            }

            // ── Update listener for spatial audio ───────────────────────────
            XrSpaceLocation headPose = s_xr.GetHeadPose(
                frameState.predictedDisplayTime);
            if (headPose.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
                glm::vec3 headPos(headPose.pose.position.x,
                                  headPose.pose.position.y,
                                  headPose.pose.position.z);
                glm::quat headOri(headPose.pose.orientation.w,
                                  headPose.pose.orientation.x,
                                  headPose.pose.orientation.y,
                                  headPose.pose.orientation.z);
                s_audio.SetListenerPose(headPos, headOri);
            }

            // ── Render each eye ─────────────────────────────────────────────
            std::vector<XrView> views = s_xr.GetViews(
                frameState.predictedDisplayTime);
            uint32_t viewCount = s_xr.GetViewCount();

            projViews.resize(viewCount);

            for (uint32_t eye = 0; eye < viewCount; eye++) {
                const ipsc::SwapchainInfo& sc = s_xr.GetSwapchain(eye);

                // Acquire swapchain image
                XrSwapchainImageAcquireInfo acquireInfo{
                    XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                uint32_t imageIndex = 0;
                XR_CHECK(xrAcquireSwapchainImage(sc.swapchain, &acquireInfo,
                                                  &imageIndex));

                XrSwapchainImageWaitInfo waitInfo{
                    XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
                waitInfo.timeout = XR_INFINITE_DURATION;
                XR_CHECK(xrWaitSwapchainImage(sc.swapchain, &waitInfo));

                // Build view/projection matrices
                glm::mat4 viewMat = XrPoseToViewMatrix(views[eye].pose);
                glm::mat4 projMat = XrFovToProjectionMatrix(
                    views[eye].fov, 0.05f, 100.0f);

                // Render
                s_renderer.BeginEye((int)imageIndex, (int)eye, viewMat, projMat);
                s_renderer.RenderScene();
                s_renderer.EndEye();

                // Release swapchain image
                XrSwapchainImageReleaseInfo releaseInfo{
                    XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                XR_CHECK(xrReleaseSwapchainImage(sc.swapchain, &releaseInfo));

                // Fill projection view for compositor
                projViews[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
                projViews[eye].pose = views[eye].pose;
                projViews[eye].fov  = views[eye].fov;
                projViews[eye].subImage.swapchain  = sc.swapchain;
                projViews[eye].subImage.imageRect  = {
                    {0, 0}, {sc.width, sc.height}};
                projViews[eye].subImage.imageArrayIndex = 0;
            }
        }

        // ── End XR frame ────────────────────────────────────────────────────
        s_xr.EndFrame(frameState, projViews);
    }

    // ── Cleanup ─────────────────────────────────────────────────────────────
    ShutdownAll();
}

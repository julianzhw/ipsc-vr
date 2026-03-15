// ─────────────────────────────────────────────────────────────────────────────
// main.cpp — android_main entry point and game loop for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────

#include <android_native_app_glue.h>
#include <android/native_activity.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_ANDROID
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
#include "ui/VRHUD.h"
#include "audio/AudioSystem.h"
#include "physics/PhysicsSystem.h"

#include <chrono>
#include <cstdlib>

// ── Module instances ─────────────────────────────────────────────────────────

static ipsc::XRContext   s_xr;
static ipsc::InputSystem s_input;
static ipsc::GameManager s_game;
static ipsc::AudioSystem s_audio;
static WeaponSystem      s_weapon;
static ipsc::Renderer       s_renderer;
static ipsc::VRHUD          s_renderer_vrhud;
static ipsc::PhysicsSystem  s_physics;
static StageLibrary         s_stages;

static bool s_initialized  = false;
static bool s_windowReady  = false;

static glm::vec3 s_playerOffset = glm::vec3(0.0f);
static constexpr float kMoveSpeed = 2.5f;  // meters per second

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
    LOGI("HandleAppCmd: cmd=%d (INIT_WINDOW=%d, TERM_WINDOW=%d)", cmd, APP_CMD_INIT_WINDOW, APP_CMD_TERM_WINDOW);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            LOGI("APP_CMD_INIT_WINDOW - setting s_windowReady=true");
            s_windowReady = true;
            break;

        case APP_CMD_TERM_WINDOW:
            LOGI("APP_CMD_TERM_WINDOW - setting s_windowReady=false");
            s_windowReady = false;
            break;

        case APP_CMD_DESTROY:
            LOGI("APP_CMD_DESTROY");
            break;

        default:
            LOGI("Unknown cmd: %d", cmd);
            break;
    }
}

// ── Initialization ──────────────────────────────────────────────────────────

static bool InitializeAll(struct android_app* app) {
    LOGI("Initializing IPSC VR...");
    LOGI("s_windowReady = %d", s_windowReady);

    // 1. XR
    LOGI("About to initialize XR...");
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

    // Build initial scene (test stage)
    const auto& allStages = s_stages.GetAllStages();
    if (!allStages.empty()) {
        s_renderer.BuildStageScene(allStages[0], assetMgr);
        LOGI("Built initial stage scene");
    }

    // Mark current scene objects as static (weapon/HUD are dynamic each frame)
    s_renderer.BeginDynamicObjects();

    // 6. Physics
    s_physics.Initialize();
    if (!allStages.empty()) {
        s_physics.LoadStage(allStages[0]);
    }

    // 7. Game manager
    s_game.Initialize();

    // 7. VRHUD
    s_renderer_vrhud.Initialize(&s_renderer);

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
    s_physics = ipsc::PhysicsSystem();
    s_audio.Shutdown();
    s_input.Shutdown();
    s_renderer.Shutdown();
    s_xr.Shutdown();

    s_initialized = false;
    LOGI("IPSC VR shut down");
}

// ── Entry point ─────────────────────────────────────────────────────────────

void android_main(struct android_app* app) {
    LOGI("android_main started - initializing XR immediately");
    app->onAppCmd = HandleAppCmd;

    // Initialize XR immediately - Quest doesn't need window surface for VR
    // The XR session uses EGL pbuffer, not the on-screen window
    LOGI("Calling InitializeAll (XR + all systems)...");
    if (!InitializeAll(app)) {
        LOGE("Initialization failed — exiting");
        ShutdownAll();
        return;
    }

    LOGI("Initialization complete, entering main loop");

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
            LOGI("Session not running, skipping frame");
            continue;
        }

        // ── Begin XR frame ──────────────────────────────────────────────────
        XrFrameState frameState{XR_TYPE_FRAME_STATE};
        if (!s_xr.BeginFrame(frameState)) {
            LOGI("BeginFrame failed");
            continue;
        }

        std::vector<XrCompositionLayerProjectionView> projViews;

        if (frameState.shouldRender) {
            LOGI("Frame rendering...");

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
            s_physics.Update(deltaTime);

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

                        // Physics ray cast
                        ipsc::Ray castRay;
                        castRay.origin    = muzzleRay.origin;
                        castRay.direction = muzzleRay.direction;
                        ipsc::RayHit hit  = s_physics.RaycastTargets(castRay);
                        if (hit.hit) {
                            const auto& stage = s_game.GetCurrentStage();
                            for (const auto& tgt : stage.targets) {
                                if (tgt.id == hit.targetId) {
                                    HitZone zone = s_physics.DetermineHitZone(tgt, hit.point);
                                    s_game.RecordHit(hit.targetId, zone, hit.point);
                                    if (tgt.type == TargetType::SteelPopper) {
                                        s_physics.KnockDownPopper(hit.targetId);
                                    }
                                    break;
                                }
                            }
                        }

                        s_audio.Play(ipsc::SoundId::Gunshot);
                        s_input.TriggerHaptic(s_xr.GetSession(), ipsc::Hand::Right,
                                              0.8f, 0.08f);

                        // Eject brass
                        glm::vec3 ejPos = s_weapon.GetEjectionPosition(weaponGrip);
                        glm::vec3 ejVel = gripPose.orientation * glm::vec3(0.3f, 1.5f, -0.2f);
                        s_physics.SpawnBrassCasing(ejPos, ejVel);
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
                    s_physics.LoadStage(allStages[0]);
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
            glm::vec3 headPos(0.0f);
            glm::quat headOri(1.0f, 0.0f, 0.0f, 0.0f);
            if (headPose.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
                headPos = glm::vec3(headPose.pose.position.x,
                                    headPose.pose.position.y,
                                    headPose.pose.position.z)
                        + s_playerOffset;
                headOri = glm::quat(headPose.pose.orientation.w,
                                    headPose.pose.orientation.x,
                                    headPose.pose.orientation.y,
                                    headPose.pose.orientation.z);
                s_audio.SetListenerPose(headPos, headOri);
            }

            // ── Locomotion (right thumbstick) ──────────────────────────────
            {
                glm::vec2 stick = input.Right().thumbstick;
                if (glm::length(stick) > 0.15f) {  // deadzone
                    glm::vec3 headFwd = headOri * glm::vec3(0.0f, 0.0f, -1.0f);
                    headFwd.y = 0.0f;
                    if (glm::length(headFwd) > 0.001f) {
                        headFwd = glm::normalize(headFwd);
                    }
                    glm::vec3 headRight = glm::normalize(
                        glm::cross(headFwd, glm::vec3(0.0f, 1.0f, 0.0f)));

                    glm::vec3 moveDir = headFwd * stick.y + headRight * stick.x;
                    s_playerOffset += moveDir * kMoveSpeed * deltaTime;
                }
            }

            // ── Prepare dynamic scene objects (weapon + HUD) ────────────────
            s_renderer.ClearDynamicObjects();

            // Weapon model
            if (input.Right().gripValid) {
                ipsc::Transform weaponXform;
                weaponXform.position    = input.Right().gripPose.position;
                weaponXform.orientation = input.Right().gripPose.orientation;
                weaponXform.scale       = glm::vec3(0.04f, 0.02f, 0.15f);
                ipsc::RenderObject weaponObj = s_renderer.MakeWeapon(weaponXform);
                s_renderer.AddObject(weaponObj);
            }

            // HUD
            s_renderer_vrhud.Update(deltaTime, s_game.GetState(),
                                    s_game.GetStageTime(),
                                    s_weapon.GetState().currentAmmo,
                                    s_weapon.GetState().magazinesRemaining,
                                    s_game.GetResult());
            if (headPose.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
                s_renderer_vrhud.SetPlayerPose(headPos, headOri);
            }
            auto hudObjects = s_renderer_vrhud.GetRenderObjects();
            for (auto& obj : hudObjects) {
                s_renderer.AddObject(obj);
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
                viewMat = viewMat * glm::translate(glm::mat4(1.0f), -s_playerOffset);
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

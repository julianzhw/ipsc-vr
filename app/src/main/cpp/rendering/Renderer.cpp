// ─────────────────────────────────────────────────────────────────────────────
// Renderer.cpp — OpenGL ES 3.0 stereo PBR renderer for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────
#include "rendering/Renderer.h"

#include <android/asset_manager.h>
#include <android_native_app_glue.h>

#include <EGL/egl.h>
#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_ANDROID
#include <openxr/openxr_platform.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

namespace ipsc {

namespace {

const char* kPbrVertexShader = R"(
#version 300 es
precision highp float;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uMVP;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;

void main() {
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vWorldPos = worldPos.xyz;
    vNormal = normalize(uNormalMatrix * aNormal);
    vTexCoord = aTexCoord;
    gl_Position = uMVP * vec4(aPosition, 1.0);
}
)";

const char* kPbrFragmentShader = R"(
#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;

uniform vec3 uViewPos;
uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform bool uHasTexture;
uniform sampler2D uTexSampler;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;

out vec4 fragColor;

const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float num = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
    return num / denom;
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;
    float num = NdotV;
    float denom = NdotV * (1.0 - k) + k;
    return num / denom;
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);
    return ggx1 * ggx2;
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void main() {
    vec3 albedo = uAlbedo;
    if (uHasTexture) {
        albedo *= texture(uTexSampler, vTexCoord).rgb;
    }

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 L = normalize(-uLightDir);
    vec3 H = normalize(V + L);

    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, uMetallic);

    float NDF = DistributionGGX(N, H, uRoughness);
    float G = GeometrySmith(N, V, L, uRoughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= 1.0 - uMetallic;

    float NdotL = max(dot(N, L), 0.0);
    vec3 Lo = (kD * albedo / PI + specular) * uLightColor * NdotL;

    vec3 ambient = uAmbientColor * albedo;
    vec3 color = ambient + Lo;

    color = color / (color + vec3(1.0));

    fragColor = vec4(color, 1.0);
}
)";

const char* kUnlitVertexShader = R"(
#version 300 es
precision highp float;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uMVP;

out vec2 vTexCoord;

void main() {
    gl_Position = uMVP * vec4(aPosition, 1.0);
    vTexCoord = aTexCoord;
}
)";

const char* kUnlitFragmentShader = R"(
#version 300 es
precision highp float;

in vec2 vTexCoord;

uniform vec4 uColor;
uniform bool uHasTexture;
uniform sampler2D uTexSampler;

out vec4 fragColor;

void main() {
    vec4 color = uColor;
    if (uHasTexture) {
        color *= texture(uTexSampler, vTexCoord);
    }
    fragColor = color;
}
)";

} // namespace

// ─── Renderer lifecycle ───────────────────────────────────────────────────────

Renderer::~Renderer() {
    Shutdown();
}

bool Renderer::Initialize(::android_app* app) {
    LOGI("Renderer::Initialize");

    // NOTE: We do NOT create our own EGL context here.
    // The XRContext owns the single EGL context that is bound to the XR session.
    // All GL rendering must happen on that context, which is already current.

    pbrProgram = CompileAndLinkProgram(kPbrVertexShader, kPbrFragmentShader);
    if (pbrProgram == 0) {
        LOGE("Failed to compile PBR shader program");
        return false;
    }
    CacheUniforms(pbrProgram, pbrUniforms, true);

    unlitProgram = CompileAndLinkProgram(kUnlitVertexShader, kUnlitFragmentShader);
    if (unlitProgram == 0) {
        LOGE("Failed to compile unlit shader program");
        return false;
    }
    CacheUniforms(unlitProgram, unlitUniforms, false);

    cubeMesh = CreateCubeMesh();
    quadMesh = CreateQuadMesh();
    cylinderMesh = CreateCylinderMesh(16);
    sphereMesh = CreateSphereMesh(8, 16);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    LOGI("Renderer initialized successfully");
    return true;
}

void Renderer::Shutdown() {
    LOGI("Renderer::Shutdown");

    for (auto& eyeFBOs : swapchainFBOsByEye) {
        for (auto& fbo : eyeFBOs) {
            if (fbo.fbo != 0) {
                glDeleteFramebuffers(1, &fbo.fbo);
                fbo.fbo = 0;
            }
            if (fbo.depthBuffer != 0) {
                glDeleteRenderbuffers(1, &fbo.depthBuffer);
                fbo.depthBuffer = 0;
            }
        }
    }
    swapchainFBOsByEye.clear();

    for (auto& tex : textureCache) {
        if (tex.second != 0) {
            glDeleteTextures(1, &tex.second);
        }
    }
    textureCache.clear();

    if (pbrProgram != 0) {
        glDeleteProgram(pbrProgram);
        pbrProgram = 0;
    }
    if (unlitProgram != 0) {
        glDeleteProgram(unlitProgram);
        unlitProgram = 0;
    }
}

// ─── Swapchain framebuffers ───────────────────────────────────────────────────

void Renderer::InitSwapchainFramebuffers(
    const std::vector<XrSwapchainImageOpenGLESKHR>& images,
    int width, int height) {

    std::vector<SwapchainFramebuffer> eyeFBOs;
    for (size_t i = 0; i < images.size(); i++) {
        SwapchainFramebuffer fbo;
        fbo.width = width;
        fbo.height = height;

        glGenFramebuffers(1, &fbo.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);

        glGenRenderbuffers(1, &fbo.depthBuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, fbo.depthBuffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fbo.depthBuffer);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[i].image, 0);

        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            LOGE("Framebuffer incomplete for eye %zu image %zu: 0x%x",
                 swapchainFBOsByEye.size(), i, status);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        eyeFBOs.push_back(fbo);
    }
    swapchainFBOsByEye.push_back(std::move(eyeFBOs));
    LOGI("Created FBOs for eye %zu: %zu images",
         swapchainFBOsByEye.size() - 1, swapchainFBOsByEye.back().size());
}

// ─── Per-eye rendering ─────────────────────────────────────────────────────────

void Renderer::BeginEye(int swapchainIndex, int eye,
                        const glm::mat4& viewMatrix, const glm::mat4& projMatrix) {
    GLenum err = glGetError();
    if (err) LOGE("BeginEye GL error before: 0x%x", err);

    if (eye < 0 || eye >= (int)swapchainFBOsByEye.size() ||
        swapchainIndex < 0 || swapchainIndex >= (int)swapchainFBOsByEye[eye].size()) {
        LOGE("BeginEye: invalid eye %d / swapchainIndex %d", eye, swapchainIndex);
        return;
    }

    const auto& fbo = swapchainFBOsByEye[eye][swapchainIndex];
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);

    currentView = viewMatrix;
    currentProj = projMatrix;
    currentViewPos = glm::inverse(viewMatrix)[3];

    glViewport(0, 0, fbo.width, fbo.height);
    glScissor(0, 0, fbo.width, fbo.height);

    glEnable(GL_SCISSOR_TEST);
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    err = glGetError();
    if (err) LOGE("BeginEye GL error after: 0x%x", err);
}

void Renderer::EndEye() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// ─── Scene rendering ───────────────────────────────────────────────────────────

void Renderer::RenderScene() {
    GLenum err = glGetError();
    if (err) LOGE("RenderScene start GL error: %d", err);

    glm::vec3 lightDir = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));
    glm::vec3 lightColor = glm::vec3(3.0f);
    glm::vec3 ambientColor = glm::vec3(0.15f);

    glUseProgram(pbrProgram);
    err = glGetError();
    if (err) LOGE("RenderScene glUseProgram GL error: %d", err);

    glUniform3fv(pbrUniforms.lightDir, 1, &lightDir[0]);
    glUniform3fv(pbrUniforms.lightColor, 1, &lightColor[0]);
    glUniform3fv(pbrUniforms.ambientColor, 1, &ambientColor[0]);
    glUniform3fv(pbrUniforms.viewPos, 1, &currentViewPos[0]);

    LOGI("Rendering %zu opaque objects", opaqueObjects.size());

    for (const auto& obj : opaqueObjects) {
        if (!obj.visible) continue;
        RenderObject_(obj, pbrProgram, pbrUniforms);
        err = glGetError();
        if (err) LOGE("RenderObject_ GL error: %d", err);
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

    for (const auto& obj : transparentObjects) {
        if (!obj.visible) continue;
        glUseProgram(unlitProgram);
        RenderObject_(obj, unlitProgram, unlitUniforms);
    }

    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}

void Renderer::RenderObject_(const RenderObject& obj, GLuint program,
                             const ShaderUniforms& u) {
    glm::mat4 model = obj.transform.ToMatrix();
    glm::mat4 mvp = currentProj * currentView * model;
    glm::mat3 normalMatrix = glm::mat3(glm::transpose(glm::inverse(model)));

    glUniformMatrix4fv(u.mvp, 1, GL_FALSE, &mvp[0][0]);
    glUniformMatrix4fv(u.model, 1, GL_FALSE, &model[0][0]);
    glUniformMatrix3fv(u.normalMatrix, 1, GL_FALSE, &normalMatrix[0][0]);

    if (program == pbrProgram) {
        glUniform3fv(u.albedo, 1, &obj.material.albedo[0]);
        glUniform1f(u.metallic, obj.material.metallic);
        glUniform1f(u.roughness, obj.material.roughness);
        glUniform1i(u.hasTexture, obj.material.textureId != 0 ? 1 : 0);
    } else {
        glUniform4f(u.color, obj.material.albedo.r, obj.material.albedo.g,
                   obj.material.albedo.b, obj.material.albedo.a);
        glUniform1i(u.hasTexture, obj.material.textureId != 0 ? 1 : 0);
    }

    if (obj.material.textureId != 0) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, obj.material.textureId);
        glUniform1i(u.texSampler, 0);
    }

    const auto& mesh = obj.mesh;
    glBindVertexArray(mesh.vao);
    glDrawElements(mesh.primitiveType, mesh.indexCount, GL_UNSIGNED_SHORT, nullptr);
    glBindVertexArray(0);

    if (obj.material.textureId != 0) {
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

// ─── Texture loading ───────────────────────────────────────────────────────────

GLuint Renderer::LoadTexture(const std::string& assetPath, AAssetManager* mgr) {
    auto it = textureCache.find(assetPath);
    if (it != textureCache.end()) {
        return it->second;
    }

    AAsset* asset = AAssetManager_open(mgr, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        LOGW("Failed to open asset: %s", assetPath.c_str());
        return 0;
    }

    const void* data = AAsset_getBuffer(asset);
    int size = AAsset_getLength(asset);

    int width, height, channels;
    stbi_uc* pixels = stbi_load_from_memory(static_cast<const stbi_uc*>(data), size,
                                            &width, &height, &channels, 4);
    AAsset_close(asset);

    if (!pixels) {
        LOGE("Failed to decode texture: %s", assetPath.c_str());
        return 0;
    }

    GLuint textureId;
    glGenTextures(1, &textureId);
    glBindTexture(GL_TEXTURE_2D, textureId);

    GLenum format = GL_RGBA;
    GLenum internalFormat = GL_RGBA8;

    if (channels == 3) {
        format = GL_RGB;
        internalFormat = GL_RGB8;
    }

    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, 0);

    textureCache[assetPath] = textureId;
    LOGI("Loaded texture: %s (%dx%d)", assetPath.c_str(), width, height);

    return textureId;
}

// ─── Scene building ───────────────────────────────────────────────────────────

RenderObject Renderer::MakeTarget(const TargetDef& target) {
    RenderObject obj;
    obj.transform.position = target.position;
    obj.transform.orientation = target.orientation;
    obj.transform.scale = target.scale;
    obj.visible = true;
    obj.id = target.id;

    switch (target.type) {
        case TargetType::PaperIPSC:
        case TargetType::Mover:
            obj.mesh = quadMesh;
            obj.material.albedo = glm::vec4(0.95f, 0.9f, 0.8f, 1.0f); // light tan (IPSC paper)
            obj.material.metallic = 0.0f;
            obj.material.roughness = 0.9f;
            break;
        case TargetType::NoShoot:
            obj.mesh = quadMesh;
            obj.material.albedo = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f); // red (IPSC no-shoot)
            obj.material.metallic = 0.0f;
            obj.material.roughness = 0.9f;
            break;
        case TargetType::SteelPopper:
            obj.mesh = cylinderMesh;
            obj.material.albedo = glm::vec4(0.6f, 0.6f, 0.6f, 1.0f); // steel grey
            obj.material.metallic = 0.8f;
            obj.material.roughness = 0.4f;
            break;
        case TargetType::SteelPlate:
            obj.mesh = sphereMesh;
            obj.material.albedo = glm::vec4(0.7f, 0.7f, 0.7f, 1.0f); // steel grey
            obj.material.metallic = 0.8f;
            obj.material.roughness = 0.4f;
            break;
    }

    return obj;
}

RenderObject Renderer::MakeWall(const WallDef& wall) {
    RenderObject obj;
    obj.mesh = cubeMesh;
    obj.transform.position = wall.position;
    obj.transform.orientation = wall.orientation;
    obj.transform.scale = wall.size;
    obj.material.albedo = glm::vec4(0.6f, 0.55f, 0.5f, 1.0f); // light tan walls
    obj.material.metallic = 0.0f;
    obj.material.roughness = 0.8f;
    obj.visible = true;
    return obj;
}

RenderObject Renderer::MakeShootingBox(const ShootingBox& box) {
    RenderObject obj;
    obj.mesh = cubeMesh;
    obj.transform.position = box.center;
    obj.transform.orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    obj.transform.scale = glm::vec3(box.size.x, 0.05f, box.size.z); // flat on ground
    obj.material.albedo = glm::vec4(0.3f, 0.25f, 0.2f, 1.0f); // rubber mat brown
    obj.material.metallic = 0.0f;
    obj.material.roughness = 0.95f;
    obj.visible = true;
    return obj;
}

RenderObject Renderer::MakeFloor(float size) {
    RenderObject obj;
    obj.mesh = quadMesh;
    obj.transform.position = glm::vec3(0.0f, 0.0f, 0.0f);
    obj.transform.orientation = glm::quat(glm::vec3(glm::radians(-90.0f), 0.0f, 0.0f));
    obj.transform.scale = glm::vec3(size, size, 1.0f);
    obj.material.albedo = glm::vec4(0.25f, 0.2f, 0.15f, 1.0f); // darker brown floor
    obj.material.metallic = 0.0f;
    obj.material.roughness = 0.9f;
    obj.visible = true;
    return obj;
}

RenderObject Renderer::MakeWeapon(const Transform& gripPose) {
    RenderObject obj;
    obj.mesh = cubeMesh;
    obj.transform = gripPose;
    obj.transform.scale = glm::vec3(0.03f, 0.06f, 0.2f); // more visible size
    obj.material.albedo = glm::vec4(0.15f, 0.15f, 0.15f, 1.0f); // dark gray
    obj.material.metallic = 0.8f;
    obj.material.roughness = 0.4f;
    obj.visible = true;
    return obj;
}

RenderObject Renderer::MakeMuzzleFlash(const glm::vec3& pos) {
    RenderObject obj;
    obj.mesh = quadMesh;
    obj.transform.position = pos;
    obj.transform.orientation = glm::quat(glm::vec3(0.0f, 0.0f, 0.0f));
    obj.transform.scale = glm::vec3(0.1f, 0.1f, 1.0f);
    obj.material.albedo = glm::vec4(1.0f, 0.8f, 0.2f, 1.0f);
    obj.material.metallic = 0.0f;
    obj.material.roughness = 1.0f;
    obj.material.additive = true;
    obj.visible = false;
    transparentObjects.push_back(obj);
    return obj;
}

RenderObject Renderer::MakeHitDecal(const glm::vec3& pos, const glm::vec3& normal, HitZone zone) {
    RenderObject obj;
    obj.mesh = quadMesh;
    obj.transform.position = pos + normal * 0.005f;

    glm::vec3 up = glm::abs(normal.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 right = glm::normalize(glm::cross(up, normal));
    up = glm::cross(normal, right);
    glm::mat3 rotMat(right, up, normal);
    obj.transform.orientation = glm::quat(rotMat);

    obj.transform.scale = glm::vec3(0.05f, 0.05f, 1.0f);

    switch (zone) {
        case HitZone::Alpha:
            obj.material.albedo = glm::vec4(0.0f, 1.0f, 0.0f, 0.7f);
            break;
        case HitZone::Charlie:
            obj.material.albedo = glm::vec4(1.0f, 1.0f, 0.0f, 0.7f);
            break;
        case HitZone::Delta:
            obj.material.albedo = glm::vec4(1.0f, 0.5f, 0.0f, 0.7f);
            break;
        default:
            obj.material.albedo = glm::vec4(1.0f, 0.0f, 0.0f, 0.7f);
            break;
    }
    obj.material.metallic = 0.0f;
    obj.material.roughness = 1.0f;
    obj.visible = true;

    transparentObjects.push_back(obj);
    return obj;
}

void Renderer::BuildStageScene(const StageDef& stage, AAssetManager* mgr) {
    ClearScene();

    auto floor = MakeFloor(stage.floorSize > 0 ? stage.floorSize : 20.0f);
    AddObject(floor);

    for (const auto& target : stage.targets) {
        auto obj = MakeTarget(target);
        AddObject(obj);
    }

    for (const auto& wall : stage.walls) {
        auto obj = MakeWall(wall);
        AddObject(obj);
    }

    for (const auto& box : stage.shootingBoxes) {
        auto obj = MakeShootingBox(box);
        AddObject(obj);
    }

    LOGI("Built stage scene with %zu targets, %zu walls, %zu boxes",
         stage.targets.size(), stage.walls.size(), stage.shootingBoxes.size());
}

void Renderer::AddObject(RenderObject obj) {
    if (obj.material.additive || obj.material.albedo.a < 1.0f) {
        transparentObjects.push_back(obj);
    } else {
        opaqueObjects.push_back(obj);
    }
}

void Renderer::ClearScene() {
    opaqueObjects.clear();
    transparentObjects.clear();
}

void Renderer::BeginDynamicObjects() {
    staticOpaqueCount_ = opaqueObjects.size();
    staticTransparentCount_ = transparentObjects.size();
}

void Renderer::ClearDynamicObjects() {
    if (opaqueObjects.size() > staticOpaqueCount_)
        opaqueObjects.resize(staticOpaqueCount_);
    if (transparentObjects.size() > staticTransparentCount_)
        transparentObjects.resize(staticTransparentCount_);
}

// ─── Mesh creation ─────────────────────────────────────────────────────────────

Mesh Renderer::CreateCubeMesh() {
    float vertices[] = {
        -0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  0.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  1.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  1.0f, 1.0f,
        -0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  0.0f, 1.0f,

        -0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  0.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  1.0f, 1.0f,
        -0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  0.0f, 1.0f,

        -0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f,  0.0f, 0.0f,
        -0.5f,  0.5f, -0.5f, -1.0f,  0.0f,  0.0f,  1.0f, 0.0f,
        -0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f,  1.0f, 1.0f,
        -0.5f, -0.5f,  0.5f, -1.0f,  0.0f,  0.0f,  0.0f, 1.0f,

         0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f,  0.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  1.0f,  0.0f,  0.0f,  1.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f,  1.0f, 1.0f,
         0.5f, -0.5f,  0.5f,  1.0f,  0.0f,  0.0f,  0.0f, 1.0f,

        -0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,  0.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,  1.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,  1.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,  0.0f, 1.0f,

        -0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,  0.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,  1.0f, 1.0f,
        -0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,  0.0f, 1.0f,
    };

    uint16_t indices[] = {
        0, 1, 2, 2, 3, 0,
        4, 5, 6, 6, 7, 4,
        8, 9, 10, 10, 11, 8,
        12, 13, 14, 14, 15, 12,
        16, 17, 18, 18, 19, 16,
        20, 21, 22, 22, 23, 20
    };

    return UploadMesh(std::vector<float>(vertices, vertices + sizeof(vertices) / sizeof(float)),
                      std::vector<uint16_t>(indices, indices + sizeof(indices) / sizeof(uint16_t)));
}

Mesh Renderer::CreateQuadMesh() {
    float vertices[] = {
        -0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 0.0f,
         0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 0.0f,
         0.5f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 1.0f,
        -0.5f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 1.0f,
    };

    uint16_t indices[] = { 0, 1, 2, 2, 3, 0 };

    return UploadMesh(std::vector<float>(vertices, vertices + sizeof(vertices) / sizeof(float)),
                      std::vector<uint16_t>(indices, indices + sizeof(indices) / sizeof(uint16_t)));
}

Mesh Renderer::CreateCylinderMesh(int segments) {
    std::vector<float> vertices;
    std::vector<uint16_t> indices;

    for (int i = 0; i <= segments; ++i) {
        float theta = (float)i / segments * 2.0f * glm::pi<float>();
        float x = cos(theta) * 0.5f;
        float z = sin(theta) * 0.5f;

        vertices.insert(vertices.end(), { x, -0.5f, z,  x, 0.0f, 1.0f,  (float)i / segments, 0.0f });
        vertices.insert(vertices.end(), { x,  0.5f, z,  x, 0.0f, 1.0f,  (float)i / segments, 1.0f });
    }

    for (int i = 0; i < segments; ++i) {
        uint16_t base = i * 2;
        indices.insert(indices.end(), { base, base + 1, base + 3 });
        indices.insert(indices.end(), { base, base + 3, base + 2 });
    }

    return UploadMesh(vertices, indices);
}

Mesh Renderer::CreateSphereMesh(int rings, int segments) {
    std::vector<float> vertices;
    std::vector<uint16_t> indices;

    for (int ring = 0; ring <= rings; ++ring) {
        float phi = (float)ring / rings * glm::pi<float>();
        float y = cos(phi) * 0.5f;
        float sinPhi = sin(phi) * 0.5f;

        for (int seg = 0; seg <= segments; ++seg) {
            float theta = (float)seg / segments * 2.0f * glm::pi<float>();
            float x = cos(theta) * sinPhi;
            float z = sin(theta) * sinPhi;

            vertices.insert(vertices.end(), {
                x, y, z,
                x * 2.0f, y * 2.0f, z * 2.0f,
                (float)seg / segments, (float)ring / rings
            });
        }
    }

    for (int ring = 0; ring < rings; ++ring) {
        for (int seg = 0; seg < segments; ++seg) {
            uint16_t current = ring * (segments + 1) + seg;
            uint16_t next = current + segments + 1;

            indices.insert(indices.end(), { current, next, current + 1 });
            indices.insert(indices.end(), { current + 1, next, next + 1 });
        }
    }

    return UploadMesh(vertices, indices);
}

Mesh Renderer::UploadMesh(const std::vector<float>& vertices,
                          const std::vector<uint16_t>& indices,
                          GLenum primitive) {
    Mesh mesh;
    mesh.primitiveType = primitive;
    mesh.indexCount = (int)indices.size();

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ibo);

    glBindVertexArray(mesh.vao);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t), indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));

    glBindVertexArray(0);

    return mesh;
}

// ─── Shader compilation ───────────────────────────────────────────────────────

GLuint Renderer::CompileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOGE("Shader compilation failed: %s", log);
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint Renderer::LinkProgram(GLuint vert, GLuint frag) {
    GLuint program = glCreateProgram();
    glAttachShader(program, vert);
    glAttachShader(program, frag);
    glLinkProgram(program);

    GLint success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char log[512];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        LOGE("Program linking failed: %s", log);
        glDeleteProgram(program);
        return 0;
    }

    return program;
}

GLuint Renderer::CompileAndLinkProgram(const char* vertSrc, const char* fragSrc) {
    GLuint vert = CompileShader(GL_VERTEX_SHADER, vertSrc);
    if (!vert) return 0;

    GLuint frag = CompileShader(GL_FRAGMENT_SHADER, fragSrc);
    if (!frag) {
        glDeleteShader(vert);
        return 0;
    }

    GLuint program = LinkProgram(vert, frag);
    glDeleteShader(vert);
    glDeleteShader(frag);

    return program;
}

void Renderer::CacheUniforms(GLuint program, ShaderUniforms& u, bool isPBR) {
    u.mvp = glGetUniformLocation(program, "uMVP");
    u.model = glGetUniformLocation(program, "uModel");
    u.normalMatrix = glGetUniformLocation(program, "uNormalMatrix");
    u.viewPos = glGetUniformLocation(program, "uViewPos");
    u.color = glGetUniformLocation(program, "uColor");

    if (isPBR) {
        u.albedo = glGetUniformLocation(program, "uAlbedo");
        u.metallic = glGetUniformLocation(program, "uMetallic");
        u.roughness = glGetUniformLocation(program, "uRoughness");
        u.hasTexture = glGetUniformLocation(program, "uHasTexture");
        u.texSampler = glGetUniformLocation(program, "uTexSampler");
        u.lightDir = glGetUniformLocation(program, "uLightDir");
        u.lightColor = glGetUniformLocation(program, "uLightColor");
        u.ambientColor = glGetUniformLocation(program, "uAmbientColor");
    } else {
        u.hasTexture = glGetUniformLocation(program, "uHasTexture");
        u.texSampler = glGetUniformLocation(program, "uTexSampler");
    }
}

} // namespace ipsc

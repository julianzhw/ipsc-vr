// ─────────────────────────────────────────────────────────────────────────────
// Renderer.h — OpenGL ES 3.0 stereo PBR renderer for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────
#pragma once

#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>

#include <openxr/openxr.h>

// Forward declare OpenXR ES types (defined in openxr_platform.h)
struct XrSwapchainImageOpenGLESKHR;

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>

#include <android/asset_manager.h>
#include <android/asset_manager.h>

#include <vector>
#include <map>
#include <string>

struct android_app;

#include "../stages/StageDefinition.h"
#include "../core/Types.h"

namespace ipsc {

// ─── Render-specific types ────────────────────────────────────────────────────

// Note: HitZone, TargetType, TargetDef, WallDef, StageDef are defined in StageDefinition.h
// Transform is defined in Types.h

// ─── Mesh ────────────────────────────────────────────────────────────────────

struct Mesh {
    GLuint  vao        = 0;
    GLuint  vbo        = 0;
    GLuint  ibo        = 0;
    int     indexCount  = 0;
    GLenum  primitiveType = GL_TRIANGLES;
};

// ─── Material ────────────────────────────────────────────────────────────────

struct Material {
    glm::vec4 albedo{0.8f, 0.8f, 0.8f, 1.0f};
    float     metallic  = 0.0f;
    float     roughness = 0.5f;
    GLuint    textureId = 0; // 0 = no texture, use solid albedo
    bool      additive  = false; // for muzzle flash
};

// ─── RenderObject ────────────────────────────────────────────────────────────

struct RenderObject {
    Mesh      mesh;
    Material  material;
    Transform transform;
    bool      visible = true;
    int       id      = -1;
};

// ─── Uniform cache for a compiled shader ─────────────────────────────────────

struct ShaderUniforms {
    GLint mvp          = -1;
    GLint model        = -1;
    GLint normalMatrix = -1;
    GLint viewPos      = -1;
    GLint albedo       = -1;
    GLint metallic     = -1;
    GLint roughness    = -1;
    GLint hasTexture   = -1;
    GLint texSampler   = -1;
    GLint lightDir     = -1;
    GLint lightColor   = -1;
    GLint ambientColor = -1;
    GLint color        = -1; // unlit shader only
};

// ─── Framebuffer per swapchain image ─────────────────────────────────────────

struct SwapchainFramebuffer {
    GLuint fbo          = 0;
    GLuint depthBuffer  = 0;
    int    width        = 0;
    int    height       = 0;
};

// ─── Renderer ────────────────────────────────────────────────────────────────

class Renderer {
public:
    Renderer()  = default;
    ~Renderer();

    // --- Lifecycle ---
    bool Initialize(::android_app* app);
    void Shutdown();

    // --- Swapchain ---
    void InitSwapchainFramebuffers(
        const std::vector<XrSwapchainImageOpenGLESKHR>& images,
        int width, int height);

    // --- Per-eye rendering ---
    void BeginEye(int swapchainIndex, int eye,
                  const glm::mat4& viewMatrix, const glm::mat4& projMatrix);
    void EndEye();

    // --- Scene rendering ---
    void RenderScene();

    // --- Texture ---
    GLuint LoadTexture(const std::string& assetPath, AAssetManager* mgr);

    // --- Scene building ---
    RenderObject MakeTarget(const TargetDef& target);
    RenderObject MakeWall(const WallDef& wall);
    RenderObject MakeShootingBox(const ShootingBox& box);
    RenderObject MakeFloor(float size);
    RenderObject MakeWeapon(const Transform& gripPose);
    RenderObject MakeMuzzleFlash(const glm::vec3& pos);
    RenderObject MakeHitDecal(const glm::vec3& pos,
                              const glm::vec3& normal, HitZone zone);

    void BuildStageScene(const StageDef& stage, AAssetManager* mgr);
    void AddObject(RenderObject obj);
    void ClearScene();
    void BeginDynamicObjects();   // marks current object count as "static"
    void ClearDynamicObjects();   // removes objects added after BeginDynamicObjects

    // --- Primitive meshes (shared) ---
    Mesh cubeMesh;
    Mesh quadMesh;
    Mesh cylinderMesh;
    Mesh sphereMesh;

private:
    // --- Shaders ---
    GLuint         pbrProgram   = 0;
    GLuint         unlitProgram = 0;
    ShaderUniforms pbrUniforms;
    ShaderUniforms unlitUniforms;

    // --- Scene ---
    std::vector<RenderObject> opaqueObjects;
    std::vector<RenderObject> transparentObjects;

    // --- Swapchain FBOs --- [eye][imageIndex]
    std::vector<std::vector<SwapchainFramebuffer>> swapchainFBOsByEye;

    // --- Current eye state ---
    glm::mat4 currentView;
    glm::mat4 currentProj;
    glm::vec3 currentViewPos;

    // --- Dynamic object tracking ---
    size_t staticOpaqueCount_ = 0;
    size_t staticTransparentCount_ = 0;

    // --- Texture cache ---
    std::map<std::string, GLuint> textureCache;

    // --- Helpers ---
    GLuint CompileShader(GLenum type, const char* source);
    GLuint LinkProgram(GLuint vert, GLuint frag);
    GLuint CompileAndLinkProgram(const char* vertSrc, const char* fragSrc);
    void   CacheUniforms(GLuint program, ShaderUniforms& u, bool isPBR);

    Mesh CreateCubeMesh();
    Mesh CreateQuadMesh();
    Mesh CreateCylinderMesh(int segments = 16);
    Mesh CreateSphereMesh(int rings = 8, int segments = 16);

    Mesh UploadMesh(const std::vector<float>& vertices,
                    const std::vector<uint16_t>& indices,
                    GLenum primitive = GL_TRIANGLES);

    void RenderObject_(const RenderObject& obj, GLuint program,
                       const ShaderUniforms& u);
};

} // namespace ipsc



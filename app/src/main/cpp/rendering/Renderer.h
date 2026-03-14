// ─────────────────────────────────────────────────────────────────────────────
// Renderer.h — OpenGL ES 3.0 stereo PBR renderer for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────
#pragma once

#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#include <EGL/egl.h>

#include <openxr/openxr.h>
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr_platform.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>

#include <android_native_app_glue.h>
#include <android/asset_manager.h>

#include <vector>
#include <map>
#include <string>

// ─── Forward declarations from game types ────────────────────────────────────

enum class HitZone {
    Alpha,   // A-zone
    Charlie, // C-zone
    Delta,   // D-zone
    Miss,
    Steel    // steel target (popper / plate)
};

enum class TargetType {
    Paper,
    Popper,
    Plate
};

struct TargetDef {
    int         id;
    TargetType  type;
    glm::vec3   position;
    glm::quat   rotation;
    glm::vec3   scale;
    std::string texturePath; // asset path for paper target face texture
};

struct WallDef {
    glm::vec3   position;
    glm::quat   rotation;
    glm::vec3   scale;       // (width, height, 1) for quad
    std::string texturePath;
};

struct StageDef {
    std::vector<TargetDef>  targets;
    std::vector<WallDef>    walls;
    float                   floorSize;
    std::string             floorTexturePath;
};

// ─── Transform ───────────────────────────────────────────────────────────────

struct Transform {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};

    glm::mat4 Matrix() const {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
        m *= glm::mat4_cast(rotation);
        m = glm::scale(m, scale);
        return m;
    }
};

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
    glm::vec3 albedo{0.8f, 0.8f, 0.8f};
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
    bool Initialize(struct android_app* app);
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
    RenderObject MakeFloor(float size);
    RenderObject MakeWeapon(const Transform& gripPose);
    RenderObject MakeMuzzleFlash(const glm::vec3& pos);
    RenderObject MakeHitDecal(const glm::vec3& pos,
                              const glm::vec3& normal, HitZone zone);

    void BuildStageScene(const StageDef& stage, AAssetManager* mgr);
    void AddObject(RenderObject obj);
    void ClearScene();

    // --- Primitive meshes (shared) ---
    Mesh cubeMesh;
    Mesh quadMesh;
    Mesh cylinderMesh;
    Mesh sphereMesh;

private:
    // --- EGL ---
    EGLDisplay eglDisplay = EGL_NO_DISPLAY;
    EGLContext eglContext  = EGL_NO_CONTEXT;
    EGLSurface eglSurface = EGL_NO_SURFACE;
    EGLConfig  eglConfig  = nullptr;

    // --- Shaders ---
    GLuint         pbrProgram   = 0;
    GLuint         unlitProgram = 0;
    ShaderUniforms pbrUniforms;
    ShaderUniforms unlitUniforms;

    // --- Scene ---
    std::vector<RenderObject> opaqueObjects;
    std::vector<RenderObject> transparentObjects;

    // --- Swapchain FBOs ---
    std::vector<SwapchainFramebuffer> swapchainFBOs;

    // --- Current eye state ---
    glm::mat4 currentView;
    glm::mat4 currentProj;
    glm::vec3 currentViewPos;

    // --- Texture cache ---
    std::map<std::string, GLuint> textureCache;

    // --- Helpers ---
    GLuint CompileShader(GLenum type, const char* source);
    GLuint LinkProgram(GLuint vert, GLuint frag);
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



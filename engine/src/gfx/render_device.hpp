#pragma once
// The GPU API: OpenGL 3.3 / GLES 3.0 (gl_device.cpp) or Vulkan 1.3 (vk_device.cpp), Vulkan the
// default - CR1:U's device layer, carried over: a device only sees drawable pixels, GL-style
// clip-space matrices and per-draw material state (here MVGL's: GL blend factors, culling, depth,
// and either the game's generated shaders' shading - shading.glsl - or a fixed path).

#include "platform/ui_text.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/image.hpp"
#include "gfx/shaders/shade_flags.h"

struct SDL_Window;

namespace cr3 {

struct Texture {
    unsigned id = 0; // opaque device handle (0 = none)
    int width = 0, height = 0;
    bool alphaOnly = false;
    bool bottomUp = false; // (RenderDevice::copyFrame's on GL: row 0 the frame's bottom; uploads' row 0 is the top)
};

// A mesh uploaded to the GPU: interleaved vertices (kVertexStride bytes: position 3 f32 at 0,
// uv 2 f32 at 12, colour 4 u8 at 20, normal 3 f32 at 24, tangent 3 f32 at 36, binormal 3 f32 at
// 48, uv1 2 f32 at 60) plus a triangle index buffer
struct GpuMesh {
    unsigned vao = 0, vbo = 0, ebo = 0; // opaque mesh handle in vao (0 = none); vbo/ebo reserved
    int indexCount = 0;
    int texture = -1;
};
constexpr size_t kVertexStride = 68;

enum class Backend { OpenGL, Vulkan };
const char* backendName(Backend b);

// How a texture is sampled: clamp or mirrored repeat (else repeat) per axis, linear (else
// nearest) per filter
struct Sampling {
    bool clampS = false, clampT = false, mirrorS = false, mirrorT = false;
    bool minLinear = true, magLinear = true;
};

// A mesh draw's fixed-function state (a material's render states)
struct DrawState {
    bool blend = false;
    // factor codes: source 0 ZERO, 1 ONE, 2 DST_COLOR, 3 ONE_MINUS_DST_COLOR, 4 SRC_ALPHA,
    // 5 ONE_MINUS_SRC_ALPHA, 6 DST_ALPHA, 7 ONE_MINUS_DST_ALPHA, 8 SRC_ALPHA_SATURATE; destination
    // the same with 2 SRC_COLOR, 3 ONE_MINUS_SRC_COLOR (blendCode() maps GL enums)
    uint8_t blendSrc = 4, blendDst = 5;
    // blend_equation (render state 0xa3; CR2's 0x7b): 0 ADD, 1 SUBTRACT, 2 REVERSE_SUBTRACT (the
    // battle effects' dark parts: the frame minus them), 3 MIN, 4 MAX
    uint8_t blendOp = 0;
    uint8_t cull = 0;                   // 0 none, 1 front, 2 back
    bool depthTest = true, depthWrite = true;
    Sampling sampling; // the texture's
};

// What the mesh shaders need. `shade` 0: the fixed path (the colour, a GL ES 1.1 texture mode, an
// alpha test, a simple light); SHADE_ON | ...: the game's shading (shading.glsl), with the
// material's parameters below and the scene's lights (setLighting)
struct MeshShading {
    float color[4] = {1, 1, 1, 1}; // (the game's shading: DiffuseColor)
    int texMode = -1;   // 0 replace, 1 add, 2 blend, 3 decal, 4 modulate, -1 untextured
    bool alphaTex = false;
    float alphaRef = -1; // fixed: alpha <= ref discarded (< 0: off); the game's: texture alpha < ref
    bool lit = false;    // fixed: a directional light over the vertices' normals
    float light[3] = {0.4f, 0.8f, 0.45f};

    uint32_t shade = 0; // SHADE_* (shade_flags.h)
    float bumpiness = 1, specularStrength = 0, specularPower = 1, rollOff = 0, velvetStrength = 0;
    float surfaceColor[3] = {1, 1, 1}, fuzzySpecColor[3] = {0, 0, 0}, subColor[3] = {0, 0, 0};
    float scrollSpeed[2] = {0, 0}, offset[2] = {0, 0};
    float scrollSpeed2[2] = {0, 0}, offset2[2] = {0, 0}; // (uv1's)
    float overlayStrength = 0, distortionStrength = 0;
    const Texture* normalMap = nullptr; // SHADE_NORMAL_MAP
    Sampling normalSampling;
    const Texture* extraMap = nullptr;  // SHADE_CLUT's CLUT, SHADE_LIGHT_MAP's light map or SHADE_OVERLAY's overlay
    Sampling extraSampling;
};

// The scene's lights for the game's shading (MVGL's RenderContext; the defaults are its own),
// in the space of the vertices drawn
struct SceneLighting {
    float lightDir[3] = {0.5307f, -0.7581f, 0.3790f}; // DirLamp01Dir: towards the light
    float lightColor[3] = {0.5f, 0.5f, 0.5f};
    float ambient[3] = {0.5f, 0.5f, 0.5f};
    float ground[3] = {0.3f, 0.3f, 0.3f};
    float skyDir[3] = {0, -1, 0};
    float fogParams[3] = {1.5f, -0.005f, 1.0f}; // far / (far - near), -1 / (far - near), alpha
    float fogColor[3] = {1, 1, 1};
    float camera[3] = {0, 0, 0};
    float time = 0; // seconds (scrolling textures)
    float pointPos[4] = {0, 0, 0, 0}; // PointLamp01Pos: where, and its radius (0: none)
    float pointColor[3] = {0, 0, 0};  // PointLamp01Color
};

// The shaders' Material block (shading.glsl), std140
struct ShadingBlock {
    float diffuse[4];
    float params[4]; // Bumpiness, SpecularStrength, SpecularPower, AlphaRef
    float velvet[4]; // RollOff, VelvetStrength, Time, -
    int32_t flags[4];
    float surface[4], fuzzy[4], sub[4];
    float uvAnim[4]; // ScrollSpeedSet1, OffsetSet1
    float lightDir[4], lightColor[4], ambient[4], ground[4], skyDir[4], fogParams[4], fogColor[4], camera[4];
    float uvAnim2[4]; // ScrollSpeedSet2, OffsetSet2
    float strengths[4]; // OverlayStrength, DistortionStrength, -, -
    float pointPos[4], pointColor[4]; // PointLamp01Pos (w: the radius), PointLamp01Color
};
static_assert(sizeof(ShadingBlock) == 320, "Material block layout");
ShadingBlock shadingBlock(const MeshShading& sh, const SceneLighting& scene);

// A GL blend factor enum as a DrawState code (source, or destination with `dst`)
uint8_t blendCode(uint32_t glFactor, bool dst);

// Temporal upscalers (Vulkan): the scene renders smaller (or at the same size: Native AA /
// DLAA) with sub-pixel jitter, motion vectors and a reactive mask, then is resolved at the
// frame's size before the UI draws over it
enum class Upscaler { Off, Fsr3, Dlss, MetalFx, Fsr4 }; // (MetalFX: Apple's, macOS 13+; FSR 4: AMD's DLLs in fsr4/, Linux and Windows)
// where FSR 4's files are looked for (gfx/vk_fsr4.cpp: the Vulkan build's)
void setFsr4Dirs(std::vector<std::string> dirs);
// where the Vulkan device keeps its pipeline cache between runs ("" none: compiled anew each run)
void setPipelineCacheFile(std::string path);
struct UpscaleSettings {
    Upscaler mode = Upscaler::Off;
    float ratio = 1.0f;     // output / render size per axis (1 = native AA)
    float sharpness = 0.0f; // 0..1
};

// Texture filtering (the options' Graphics): anisotropic filtering at up to `anisotropy` samples
// (1 off; clamped to the GPU's), `sharp` magnifies by the nearest texel (pixels kept square up
// close; minified as before), `lodBias` shifts the mip chosen (negative: sharper - the upscalers'
// log2(scene / output), as DLSS and FSR ask; Vulkan only)
struct TextureFiltering {
    int anisotropy = 16;
    bool sharp = false;
    float lodBias = 0.0f;
    bool operator==(const TextureFiltering& o) const { return anisotropy == o.anisotropy && sharp == o.sharp && lodBias == o.lodBias; }
    bool operator!=(const TextureFiltering& o) const { return !(*this == o); }
};

// macOS: SDL told of the .app's own Vulkan loader (Contents/Frameworks: engine/cmake/apple-vulkan.cmake)
// before a Vulkan window is made; nothing elsewhere
void useBundledVulkan();

class RenderDevice {
public:
    virtual ~RenderDevice() = default;
    // Window flags the device needs when the window is created
    virtual uint64_t windowFlags() const = 0;
    virtual bool init(SDL_Window* window) = 0;
    virtual void shutdown() = 0;
    // SDL_EVENT_RENDER_DEVICE_RESET: rebuild live GPU resources in SDL's new
    // current GL context, preserving opaque client handles and scene state.
    virtual bool restoreAfterContextLoss() { return false; }
    virtual std::string description() const = 0;

    virtual Texture upload(const Image& img) = 0;
    virtual void destroy(Texture& tex) = 0;
    // Interleaved vertices as GpuMesh describes (kVertexStride bytes each)
    virtual GpuMesh upload(const std::vector<uint8_t>& vertices, const std::vector<uint32_t>& indices, int texture) = 0;
    virtual void updateVertices(GpuMesh& mesh, const std::vector<uint8_t>& vertices) = 0;
    virtual void destroy(GpuMesh& mesh) = 0;

    // A frame: colour cleared to black, depth to 1. endFrame shows it when `present`; after
    // endFrame(false) readPixels can read it back (after a present, OpenGL's back buffer is
    // undefined: read before showing it).
    virtual void beginFrame(int drawableW, int drawableH) = 0;
    virtual void endFrame(bool present) = 0;
    // The window's drawing surface may be another now (the app back from a phone's background): the
    // Vulkan surface and swapchain made anew before the next present (GL: nothing to do)
    virtual void surfaceChanged() {}
    // Drawable pixels, top-left origin (fractional where the API allows: a scene smaller than
    // the frame keeps the frame's layout exactly)
    virtual void setViewport(float x, float y, float w, float h) = 0;
    virtual void clearDepth() = 0;
    virtual void setColorWrite(bool on) = 0;
    // The depth test's comparison for the meshes drawn from here on (Framework::RenderSystem::EntryDepthFunc /
    // ResetDepthFunc: LEQUAL the default; GL_GREATER - 0x204 - for Fld2TaskMap's <kit>m2, drawn only where it's behind
    // what's there)
    enum class DepthCompare { LessEqual, Greater };
    virtual void setDepthCompare(DepthCompare c) = 0;
    // What's drawn kept inside a rectangle (drawable pixels, top-left origin) until switched off -
    // the menus' mask sprites (a list's or a text's window)
    virtual void setClip(bool /*on*/, float /*x*/ = 0, float /*y*/ = 0, float /*w*/ = 0, float /*h*/ = 0) {}
    // 2D quads drawn additively (src alpha, one) until switched back - the scene effects' tex2d flag
    virtual void setQuadAdditive(bool /*on*/) {}
    // A textured quad: six vertices of (x, y, u, v); `proj` maps them to clip space (GL style)
    virtual void drawQuad(const Texture& tex, const float* vertices24, const float* proj16, const float* rgba) = 0;
    virtual void drawMesh(const GpuMesh& mesh, const Texture* tex, const float* mvp16, const MeshShading& shading,
                          const DrawState& state) = 0;
    // The lights (and camera, time) the game's shading uses from here on
    void setLighting(const SceneLighting& l) { lighting_ = l; }
    const SceneLighting& lighting() const { return lighting_; }

    // The last frame's pixels, RGBA, top row first
    virtual bool readPixels(std::vector<uint8_t>& rgba, int& w, int& h) = 0;
    // API errors since the last call (glGetError / failed Vulkan calls)
    virtual int takeErrors() = 0;
    virtual void setVSync(bool on) = 0;
    // How the mipmapped textures (the world's) are sampled - the menus' and the text's stay as they are
    virtual void setFiltering(const TextureFiltering& /*f*/) {}
    virtual int maxAnisotropy() const { return 1; } // (1: none)
    // Offscreen frames: the frame can be smaller / larger than the window (render scale) and
    // multisampled; false = frames are the window's size, single-sampled
    virtual bool offscreen() const { return false; }
    virtual int maxSamples() const { return 1; }
    virtual void setSamples(int /*n*/) {}

    // Temporal upscaling: whether a mode can run here ("" = yes, else why not)
    virtual std::string upscalerProblem(Upscaler m) const { return m == Upscaler::Off ? "" : N_("needs the Vulkan renderer"); }
    virtual void setUpscaler(const UpscaleSettings& /*s*/) {}
    // The scene's size in a frame of this size (smaller while an upscaler is on)
    virtual void sceneSize(int w, int h, int& sw, int& sh) const {
        sw = w;
        sh = h;
    }
    // The scene ends: what follows (the UI) draws over the resolved frame at full size
    virtual void endScene() {}
    // The frame drawn so far - all of the drawable, after endScene - copied on the GPU into `tex`,
    // made (or remade) at the drawable's size and read with alpha 1; drawing goes on after it.
    // For frame feedback: the original's PostEffectBlur ping-pong buffers. false: not supported
    virtual bool copyFrame(Texture& /*tex*/) { return false; }
    // Full-screen filters into small targets of their own (the bloom's - MVGL::Draw::PostEffects:
    // CustomFigure types 4 copy, 5 filterBrightFP, 6 filterBlurVP / FP - into RGB565 render targets,
    // linear and clamped, blending off, nothing cleared). Between beginFilters() and endFilters():
    // filterPass draws `src` (a texture, a frame copy or another pass's target) through the filter
    // into `dst`, made (or remade) w x h; endFilters goes back to drawing the frame (`frame`: the
    // frame copied just before - drawn back where the frame's samples aren't kept). readTexture: a
    // target's pixels, RGBA, row 0 the bottom; false where it can't. false throughout: unsupported
    enum class Filter { Copy, Bright, Blur };
    struct FilterParams {
        float limit = 0;           // (Bright: bloomLimit - colour x 2 kept where r + g + b exceeds it)
        float offset[2] = {0, 0};  // (Blur: blurOffset, UV - taps at -2, -1, 0, 1, 2 times it)
        float scale = 1;           // (Blur: bloomScale, the sum's gain)
    };
    virtual bool beginFilters() { return false; }
    virtual bool filterPass(Filter /*f*/, const Texture& /*src*/, Texture& /*dst*/, int /*w*/, int /*h*/, const FilterParams& /*p*/) { return false; }
    virtual void endFilters(const Texture& /*frame*/) {}
    virtual bool readTexture(const Texture& /*tex*/, std::vector<uint8_t>& /*rgba*/) { return false; }
    // The scene's projection (temporal upscalers turn depth into distance with it) and a cut:
    // last frame's pixels say nothing about this one
    virtual void setCamera(float /*near*/, float /*far*/, float /*fovY*/) {}
    virtual void resetHistory() {}

protected:
    SceneLighting lighting_;
};

std::unique_ptr<RenderDevice> makeGlDevice();
std::unique_ptr<RenderDevice> makeVkDevice(); // nullptr when built without Vulkan

} // namespace cr3

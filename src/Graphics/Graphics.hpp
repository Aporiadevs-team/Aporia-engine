#pragma once

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "Aporia/Graphics/Graphics.hpp"
#include "Aporia/Math/Matrix4.hpp"

#include "Device/Device.hpp"
#include "Device/MemoryManager/MemoryManager.hpp"
#include "Graphics/Pipeline/PipelineFactory.hpp"
#include "Device/SceneManager/RenderPass/RenderPass.hpp"
#include "Device/SceneManager/QualityTargets/QualityTargets.hpp"
#include "Device/SceneManager/SceneBindings/SceneBindings.hpp"
#include "Device/SceneManager/TimeManager/TimeManager.hpp"
#include "Device/Swapchain/Swapchain.hpp"
#include "Device/MemoryManager/Threading/JobSystem.hpp"
#include "Graphics/UI/Font/FontStore.hpp"
#include "Graphics/Hdr/HdrRenderer.hpp"
#include "Graphics/UI/Layers/UiLayerStack.hpp"
#include "Graphics/Materials/MaterialStore.hpp"
#include "Graphics/Meshes/Render/MeshRenderer.hpp"
#include "Graphics/Meshes/Store/MeshStore.hpp"
#include "Graphics/UI/Rects/RectRenderer.hpp"
#include "Graphics/Shadows/ShadowRenderer.hpp"
#include "Graphics/Lights/LightStore.hpp"
#include "Device/SceneManager/Shaders/ShaderManager.hpp"
#include "Graphics/Skybox/Sky/SkyRenderer.hpp"
#if defined(APORIA_SEASONS)
#include "Graphics/Skybox/Weather/PrecipitationRenderer.hpp"
#endif
#include "Core/Support/Support.hpp"
#include "Graphics/UI/Font/TextRenderer.hpp"
#include "Graphics/Skybox/Volumetric/VolumetricRenderer.hpp"
#include "Graphics/UI/TextureRender/TextureManager/TextureStore.hpp"
#include "Graphics/UI/TextureRender/TextureManager/TextureManager.hpp"

#if defined(_WIN32) && !defined(VK_USE_PLATFORM_WIN32_KHR)
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Aporia {

// Offscreen target edge used when GraphicsConfig leaves the headless size at 0.
inline constexpr std::uint32_t kDefaultHeadlessExtent = 64;

// Private implementation of the Graphics facade. Declared here so its member
// functions can be spread across several translation units by responsibility.
struct Graphics::Impl : graphics_internal::QualityTargets {
    graphics_internal::Device deviceService;
    graphics_internal::MeshRenderer meshRenderer;
    graphics_internal::ShadowRenderer shadowRenderer;
    graphics_internal::HdrRenderer hdrRenderer;
    graphics_internal::TextRenderer textRenderer;
    graphics_internal::RectRenderer rectRenderer;
    graphics_internal::TextureManager textureManager;
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    PFN_vkDestroyDebugUtilsMessengerEXT destroyDebugMessenger = nullptr;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    PFN_vkDestroySurfaceKHR destroySurface = nullptr;
#if defined(_WIN32)
    HWND window = nullptr;
#endif
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR getPhysicalDeviceSurfaceSupport = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR getPhysicalDeviceSurfaceCapabilities = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR getPhysicalDeviceSurfaceFormats = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR getPhysicalDeviceSurfacePresentModes = nullptr;
    PFN_vkCreateSwapchainKHR createSwapchain = nullptr;
    PFN_vkDestroySwapchainKHR destroySwapchain = nullptr;
    PFN_vkGetSwapchainImagesKHR getSwapchainImages = nullptr;
    PFN_vkAcquireNextImageKHR acquireNextImage = nullptr;
    PFN_vkQueuePresentKHR queuePresent = nullptr;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t graphicsFamily = 0;
    // Utility command buffer for one-shot uploads/readback (internally waited).
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    // Per-frame-slot render command pools/buffers: each in-flight frame owns
    // its own recording resources, so frames no longer serialize on a shared
    // command buffer through vkQueueWaitIdle.
    VkCommandPool renderCommandPools[graphics_internal::Device::MaxFramesInFlight] = {};
    VkCommandBuffer renderCommandBuffers[graphics_internal::Device::MaxFramesInFlight] = {};
    // Secondary command buffers, one per renderer/pass and frame slot. Each is
    // recorded with RENDER_PASS_CONTINUE and executed by the primary, so every
    // renderer owns its own command buffer.
    static constexpr std::uint32_t kSecondaryReflectMesh = 0;
    static constexpr std::uint32_t kSecondaryMainMesh = 1;
    static constexpr std::uint32_t kSecondaryUiRect = 2;
    static constexpr std::uint32_t kSecondaryUiText = 3;
    static constexpr std::uint32_t kSecondaryTonemap = 4;
    static constexpr std::uint32_t kSecondarySky = 5;
    static constexpr std::uint32_t kSecondaryPresent = 6;
    static constexpr std::uint32_t kSecondaryPrecipitation = 7;
    static constexpr std::uint32_t kSecondaryCount = 8;
    VkCommandPool secondaryPools[graphics_internal::Device::MaxFramesInFlight][kSecondaryCount] = {};
    VkCommandBuffer secondaryBuffers[graphics_internal::Device::MaxFramesInFlight][kSecondaryCount] = {};
    VkImage colorImage = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::vector<VkImage> swapchainImages;
    std::vector<VkImageView> swapchainViews;
    std::vector<VkFramebuffer> swapchainFramebuffers;
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    VkExtent2D swapchainExtent{0, 0};
    VkSurfaceFormatKHR surfaceFormat{};
    VkColorSpaceKHR swapchainColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    // Shader modules, pipeline layouts and pipelines for every pass. The
    // manager owns every VkShaderModule and must outlive the pipelines.
    graphics_internal::ShaderManager shaders;
    graphics_internal::PipelineSet pipelines;
    // Texture handles, the albedo descriptor set and the geometry store.
    graphics_internal::TextureStore textureStore;

    // Per-frame-in-flight presentation synchronization: each frame slot owns
    // its acquire/render-finished semaphores and a GPU fence, so a fast host
    // never reuses GPU objects still pending from the previous frame.
    static constexpr std::uint32_t maxFramesInFlight = graphics_internal::Device::MaxFramesInFlight;
    graphics_internal::Device::FrameSync frameSync;
    std::uint32_t currentFrameSlot = 0;
    VkSemaphore acquireSemaphore = VK_NULL_HANDLE; // legacy single-slot, headless path
    VkSemaphore renderFinishedSemaphore = VK_NULL_HANDLE;

    // Quality pass resources. One scene uniform buffer + descriptor set per
    // frame-in-flight slot; shadow/reflection maps are stable shared images.
    graphics_internal::SceneBindings scene;
    // Dynamic lights, packed into the scene uniform buffer each frame.
    graphics_internal::LightStore lightStore;
    std::uint32_t maxLights = 16;
    // Procedural infinite sky drawn as the scene background.
    graphics_internal::SkyRenderer sky;
    // Weather submitted by the host. Inert (clear, zero fog) by default; the
    // precipitation batch and the fog uniforms are compiled with APORIA_SEASONS.
    Aporia::WeatherState weather{};
    float frameDeltaSeconds = 1.0f / 60.0f;
#if defined(APORIA_SEASONS)
    graphics_internal::PrecipitationRenderer precipitation;
    Aporia::Season season = Aporia::Season::Summer;
    Aporia::SeasonPreset seasonAtmosphere{};
    bool seasonActive = false;
#endif
    // Time-of-day clock (drives sunsets in the sky once wired up).
    graphics_internal::TimeManager timeManager;
    bool timeDrivenSun = false;
    // Sky-ambient multiplier for the current sun elevation (1 = day). Only the
    // time-driven sun changes it; a host-driven sun keeps the full ambient.
    float nightAmbientScale = 1.0f;
#if defined(APORIA_EXPERIMENTAL)
    // EXPERIMENTAL per-item multi-layer materials (set = 1).
    graphics_internal::MaterialStore materialStore;
    // EXPERIMENTAL froxel volumetric fog producer (inject compute pass).
    graphics_internal::VolumetricRenderer volumetric;
    // EXPERIMENTAL 2D layer compositor: buckets the UI draw list into ordered
    // layers so rects/text interleave without the renderers knowing about layers.
    graphics_internal::UiLayerStack layerStack;
    // EXPERIMENTAL worker pool used by the frame recorder.
    std::unique_ptr<graphics_internal::JobSystem> jobs;
    // EXPERIMENTAL per-slot command pool + buffer for the shadow pass, recorded
    // on a worker thread. A dedicated pool per slot keeps the Vulkan external
    // synchronization rule (one pool, one recording thread) intact.
    VkCommandPool shadowCommandPools[graphics_internal::Device::MaxFramesInFlight] = {};
    VkCommandBuffer shadowCommandBuffers[graphics_internal::Device::MaxFramesInFlight] = {};
    // Atomic flag: set to true by the worker thread AFTER shadow map recording
    // completes. The main thread reads this atomically before dispatching the
    // tonemap pass — prevents reading an empty shadow map on the first frame.
    std::atomic<bool> shadowRecordedThisFrame{false};
    bool multithreadedRender = true;
#endif
    std::uint32_t shadowMapSize = 0;
    Aporia::ShadowConfig shadowConfig{};
    bool playerUltraShadows = false;

    // Temporal anti-aliasing: a resolve pass reprojects the previous frame with
    // the scene depth. The scene renders with a sub-pixel jitter so the history
    // accumulates into a supersampled image. Resources live in TaaRenderer.
    graphics_internal::TaaRenderer taa;
    float taaViewProj[16]{};
    float taaPrevViewProj[16]{};
    float taaInvViewProj[16]{};
    std::uint32_t taaFrameIndex = 0;
    bool hdrEnabled = false;
    std::uint32_t antiAliasing = 1;
    float antiAliasingStrength = 0.75f;
    bool reflectionsEnabled = false;
    int shadowTaps = 9;
    float reflectionScale = 0.0f;
    float shadowStrength = 0.35f;
    bool shadowsEnabled = true;
    double avgFrameMs = 0.0;
    Aporia::EnvironmentState environment{};
    Aporia::UiDrawList uiDrawList{};
    Aporia::BlurConfig blurConfig{};
    // Persistent text batch: laid-out glyphs are reused while the draw list
    // content is unchanged, so static HUD/menus skip layout and UBO upload.
    std::vector<graphics_internal::TextGlyph> cachedUiGlyphs;
    std::uint64_t cachedUiTextSignature = 0;
    bool cachedUiTextValid = false;

    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    std::vector<VkImageView> swapchainDepthViews;
    std::vector<VkDeviceMemory> swapchainDepthMemory;
    std::vector<VkImage> swapchainDepthImages;

    graphics_internal::MeshStore meshStore;
    graphics_internal::FontStore fontStore;

    struct PushConstants {
        float viewProj[16];
        float model[16];
        float color[4];
        float emissive;
    };

    static constexpr std::uint32_t kMaxLights = graphics_internal::LightStore::kMaxLights;
    struct SceneUniforms {
        float sunViewProj[16];
        float viewProj[16];
        float sunDirection[4];
        float cameraPosition[4];
        float shadingParams[4];
        float screenParams[4];
        float shadowParams[4];
        float lightInfo[4]; // x = active light count
        float lightPosition[kMaxLights][4];
        float lightDirection[kMaxLights][4];
        float lightColor[kMaxLights][4];
        float lightParams[kMaxLights][4];
        float fogColor[4];  // rgb fog colour, a density (1/m, 0 = off)
        float fogParams[4]; // x height falloff (1/m), y fog base height
    };
    static_assert(sizeof(SceneUniforms) == 144 + 64 + 16 + 32 + 4 * 16 * 16,
                  "SceneUniforms layout must match shaders/world/mesh.frag");

    CameraState pendingCamera{};
    float pendingViewProj[16]{};
    float pendingProjection[16]{};
    std::vector<RenderItem> pendingItems;
    bool drawDebugTriangle = true;
    // Non-zero: blit this texture fullscreen into the final target this frame
    // (one-shot, consumed by renderFrameCommands).
    std::uint64_t pendingFullscreenTexture = 0;

    // Headless main target size. Members shadow the 64x64 defaults for every
    // Impl member function; Graphics::readbackPixels reads them explicitly.
    std::uint32_t renderWidth = kDefaultHeadlessExtent;
    std::uint32_t renderHeight = kDefaultHeadlessExtent;

    VkPhysicalDeviceMemoryProperties memoryProperties{};
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    std::uint64_t frameCount = 0;
    std::uint64_t presentCount = 0;
    std::uint32_t validationMessageCount = 0;
    bool headless = true;
    bool validationEnabled = false;
    std::string deviceName;
    std::string lastError;

    Aporia::GraphicsQuality activeQuality = Aporia::GraphicsQuality::Medium;
    float shadowExtent = 30.0f;

    // ---- inline helpers -----------------------------------------------------
    void setError(std::string message) {
        Aporia::graphics_internal::engineLog("[error] %s", message.c_str());
        lastError = std::move(message);
    }

    // Column-major 4x4 multiply: out = a * b (a, b, out are float[16]).
    static void multiplyMat4(const float* a, const float* b, float* out) noexcept {
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int index = 0; index < 4; ++index) {
                    sum += a[index * 4 + row] * b[column * 4 + index];
                }
                out[column * 4 + row] = sum;
            }
        }
    }

    // Radical-inverse sequence used for the sub-pixel TAA jitter.
    static double halton(std::uint32_t index, std::uint32_t base) noexcept {
        double result = 0.0;
        double fraction = 1.0;
        while (index > 0) {
            fraction /= static_cast<double>(base);
            result += fraction * static_cast<double>(index % base);
            index /= base;
        }
        return result;
    }

    // Sun view-projection keeps the light camera aimed at the scene center;
    // the light travels opposite to the direction toward the sun.
    void buildSunMatrix(float outMatrix[16]) const noexcept {
        graphics_internal::ShadowRenderer::buildSunMatrix(
            environment.sunDirection, pendingCamera.position, shadowExtent, shadowMapSize, outMatrix);
    }

    // Season presets modulate the host environment instead of replacing it: the
    // sun direction always comes from EnvironmentState, the preset only scales
    // intensity and sets the ambient floor.
    [[nodiscard]] float effectiveSunIntensity() const noexcept {
#if defined(APORIA_SEASONS)
        if (seasonActive) {
            return environment.sunIntensity * seasonAtmosphere.sunIntensityScale;
        }
#endif
        return environment.sunIntensity;
    }

    [[nodiscard]] float effectiveAmbient() const noexcept {
#if defined(APORIA_SEASONS)
        if (seasonActive) {
            return seasonAtmosphere.ambient;
        }
#endif
        return environment.ambient;
    }

    // Camera mirrored across z = environment.mirrorZ for the planar reflection
    // pass (Z-up world). Forward direction comes from the view matrix third column.
    Mat4 reflectViewMatrix() const noexcept;

    // Column-major 4x4 inverse (gluInvertMatrix); returns false if singular.
    static bool invertMat4(const float* m, float* out) noexcept;

    // ---- members defined per domain ----------------------------------------
    void applyQualityPreset(Aporia::GraphicsQuality quality) noexcept;
    bool rebuildMeshPipelines();
    void destroyDepthResources() noexcept;
    void writeSceneUniforms(std::uint32_t slot, const float sunMatrix[16]);
    bool ensureDepthForExtent(std::uint32_t width, std::uint32_t height);
    bool createHdrRenderPass();
    bool createShadowResources();
    bool rebuildQualityTargets();
    void destroyQualityTargets() noexcept;
    bool configureNativeSurface();
    bool createRenderPass();
    void destroyHeadlessTarget() noexcept;
    bool createHeadlessTarget();
    void destroySwapchainResources() noexcept;
    bool createSwapchainResources();
    bool recreateSwapchain() noexcept;
    void renderShadowMap(VkCommandBuffer buffer, const float sunMatrix[16], std::uint32_t uniformSlot);
    // Renders the text runs of `ui` (a plain UiDrawList; the caller passes a
    // layer bucket, so this pass never sees a UiLayer).
    void renderUiText(VkCommandBuffer buffer, std::uint32_t width, std::uint32_t height, const Aporia::UiDrawList& ui);

#if defined(APORIA_EXPERIMENTAL)
    // Layered text: lay out every run in layer order into one glyph batch, upload
    // it once, then draw each layer's contiguous range separately so interlacing
    // with rects does not clobber the shared uniform buffer.
    void prepareUiText(std::uint32_t width, std::uint32_t height, const Aporia::UiDrawList& ui);
    void drawUiTextLayer(VkCommandBuffer buffer, Aporia::UiLayer layer);

    struct UiTextRange {
        std::uint32_t first = 0;
        std::uint32_t count = 0;
    };
    UiTextRange uiTextRanges[Aporia::kUiLayerCount]{};
    float cachedUiOutlineWidth = 0.0f;
    graphics_internal::TextColor cachedUiOutlineColor{};
#endif
    void renderTonemap(VkCommandBuffer cmd, VkFramebuffer target, std::uint32_t width, std::uint32_t height);
    bool renderFrameCommands(VkFramebuffer targetFramebuffer, std::uint32_t width, std::uint32_t height) noexcept;
    void destroy() noexcept;
};

} // namespace Aporia

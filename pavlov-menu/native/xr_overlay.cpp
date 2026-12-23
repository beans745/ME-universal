// ME (Pavlov) OpenXR in-VR overlay backend.
//
// The overlay mirrors the game's own OpenXR action set and action spaces (it
// does not attach a second action set, which OpenXR forbids after session
// start) and appends a single world-locked quad composition layer in xrEndFrame.
// Rendering supports both OpenGL ES (the RHI Pavlov's Unreal build links) and
// Vulkan, selected automatically from the graphics binding passed to
// xrCreateSession.
//
// The OpenXR entry points are substituted by the Frida spawn script through
// pv_xr_wrapper(); no game or system library is patched on disk.

#define XR_USE_GRAPHICS_API_VULKAN
#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_ANDROID
#define XR_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <jni.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "imgui_impl_opengl3.h"
#include "menu_ui.hpp"
#include "ue_sdk.hpp"

#include <android/log.h>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#define PV_LOG_TAG "IIPavlovMenu"
#define PV_LOG(...) __android_log_print(ANDROID_LOG_INFO, PV_LOG_TAG, __VA_ARGS__)
#define PV_ERR(...) __android_log_print(ANDROID_LOG_ERROR, PV_LOG_TAG, __VA_ARGS__)
#define PV_API extern "C" __attribute__((visibility("default")))

namespace {

std::recursive_mutex g_queueMutex, g_stateMutex;
std::atomic<bool> g_enabled{true};
std::atomic<bool> g_visible{false};   // menu starts closed; press right A to open
std::atomic<unsigned> g_rendered{0}, g_queueSubmits{0}, g_layersInjected{0};
std::string g_error = "Waiting for OpenXR session";

XrInstance g_instance = XR_NULL_HANDLE;
XrSession g_session = XR_NULL_HANDLE;
PFN_xrGetInstanceProcAddr g_gipa = nullptr;
XrSpace g_localSpace = XR_NULL_HANDLE, g_viewSpace = XR_NULL_HANDLE;
XrSpace g_leftGripSpace = XR_NULL_HANDLE, g_leftAimSpace = XR_NULL_HANDLE;
XrSpace g_rightGripSpace = XR_NULL_HANDLE, g_rightAimSpace = XR_NULL_HANDLE;
XrSpace g_ownLeftGripSpace = XR_NULL_HANDLE, g_ownLeftAimSpace = XR_NULL_HANDLE;
XrSpace g_ownRightGripSpace = XR_NULL_HANDLE, g_ownRightAimSpace = XR_NULL_HANDLE;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
XrSwapchain g_espSwapchain[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
PFN_xrLocateViews xrLocateViews = nullptr;
int64_t g_swapchainFormat = 0;
XrPath g_leftPath = 0, g_rightPath = 0;

struct Binding {
    XrAction action = XR_NULL_HANDLE;
    XrPath hand = 0;
};
Binding g_leftGrip, g_leftAim, g_rightGrip, g_rightAim;
Binding g_leftTrigger, g_rightTrigger, g_leftGripValue, g_rightGripValue;
Binding g_leftX, g_leftY, g_rightA, g_rightB, g_leftMenu, g_rightMenu;
Binding g_leftStick, g_rightStick;

// Private action set created by the overlay inside xrGetInstanceProcAddr.
// Mirroring the game's action set is kept as a fallback, but the game may
// share one action between both hands or hide its action spaces, so the menu
// owns a small action set for look/aim and controller buttons.
XrAction g_ownLeftGripPose = XR_NULL_HANDLE, g_ownLeftAimPose = XR_NULL_HANDLE;
XrAction g_ownRightGripPose = XR_NULL_HANDLE, g_ownRightAimPose = XR_NULL_HANDLE;
Binding g_ownLeftTrigger, g_ownRightTrigger, g_ownLeftSqueeze, g_ownRightSqueeze;
Binding g_ownLeftStick, g_ownRightStick;
Binding g_ownLeftX, g_ownLeftY, g_ownRightA, g_ownRightB, g_ownLeftMenu, g_ownRightMenu;
XrActionSet g_ownSet = XR_NULL_HANDLE;
bool g_ownAttached = false;
bool g_ownSuggestLogged = false;
// Own action bindings are merged into the game's xrSuggestInteractionProfileBindings
// calls. A separate call for the same profile would REPLACE the game's suggested
// bindings per the OpenXR spec, leaving the game without controller input.
std::vector<std::pair<XrAction, XrPath>> g_ownBindings;
XrPath g_touchProfilePath = XR_NULL_PATH, g_touchPlusProfilePath = XR_NULL_PATH;
bool g_ownBindingsMerged = false;
bool g_dbgOwnA = false, g_dbgGameA = false;
float g_dbgOwnRt = 0.f, g_dbgGameRt = 0.f;

bool g_focused = false, g_backend = false, g_failed = false;
bool g_poseValid = false, g_pointerHit = false, g_clickArmed = false;
// Local test harness pointer injection (pv_click_point). While active it
// replaces the controller ray for a few frames so automated clicks reach ImGui.
float g_simX = 0.f, g_simY = 0.f;
bool g_simDown = false;
std::chrono::steady_clock::time_point g_simUntil{};

struct InputSample {
    float lx = 0, ly = 0, rx = 0, ry = 0;
    float lt = 0, rt = 0, lg = 0, rg = 0;
    unsigned buttons = 0;
} g_input;
bool g_aOwned = false;  // A press was consumed by the menu; keep suppressing until release

std::unordered_map<XrAction, std::vector<XrPath>> g_actionPaths;

enum class GraphicsMode { None, Vulkan, OpenGLES };
GraphicsMode g_graphicsMode = GraphicsMode::None;

EGLDisplay g_eglDisplay = EGL_NO_DISPLAY;
EGLContext g_eglContext = EGL_NO_CONTEXT;
struct GLFrame { GLuint texture = 0, framebuffer = 0; };
std::vector<GLFrame> g_glFrames;
std::vector<GLFrame> g_espGlFrames[2];

VkInstance g_vkInstance = VK_NULL_HANDLE;
VkPhysicalDevice g_vkPhysical = VK_NULL_HANDLE;
VkDevice g_vkDevice = VK_NULL_HANDLE;
VkQueue g_vkQueue = VK_NULL_HANDLE;
uint32_t g_vkQueueFamily = 0, g_vkQueueIndex = 0;
VkRenderPass g_vkRenderPass = VK_NULL_HANDLE;
VkCommandPool g_vkCommandPool = VK_NULL_HANDLE;
struct VkFrame {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    bool submitted = false;
};
std::vector<VkFrame> g_vkFrames;
std::vector<VkFrame> g_espVkFrames[2];

ImGuiContext* g_imgui = nullptr;
ImGuiContext* g_espImgui = nullptr;
bool g_espBackend = false;
constexpr uint32_t kCanvasW = 1600, kCanvasH = 960;
constexpr float kQuadAspect = float(kCanvasH) / float(kCanvasW);
constexpr uint32_t kEspSize = 1024;
constexpr float kEspQuadDistance = 1.6f;
uint32_t g_maxLayers = 16;
XrTime g_lastTime = 0, g_lastRenderedTime = 0, g_lastEspTime = 0, g_lastEspRenderedTime = 0;
std::atomic<unsigned> g_espRendered{0}, g_espLayersInjected{0};
XrTime g_espViewsTime = 0;
int g_espEyeCount = 0;
bool g_espFailed = false;
float g_espRenderMs = 0;
XrPosef g_panelPose{{0, 0, 0, 1}, {0, 0, 0}};
XrPosef g_panelAnchorPose{{0, 0, 0, 1}, {0, 0, 0}};
bool g_panelAnchorValid = false;
constexpr float kPanelHeadDistance = 1.15f;
float g_panelWidth = 1.10f, g_renderMs = 0;
float g_scrollAccum = 0;
unsigned g_inputClicks = 0, g_toggleCount = 0, g_frames = 0;
std::chrono::steady_clock::time_point g_lastInputPoll{};

#define PV_XR_FUNCTIONS(X) \
    X(GetSystemProperties) X(CreateSession) X(DestroySession) X(DestroyInstance) X(EndFrame) X(PollEvent) \
    X(SuggestInteractionProfileBindings) X(CreateAction) X(CreateActionSet) X(DestroyActionSet) \
    X(AttachSessionActionSets) X(SyncActions) \
    X(CreateReferenceSpace) X(CreateActionSpace) X(DestroySpace) X(LocateSpace) X(StringToPath) X(PathToString) \
    X(EnumerateSwapchainFormats) X(CreateSwapchain) X(DestroySwapchain) X(EnumerateSwapchainImages) \
    X(AcquireSwapchainImage) X(WaitSwapchainImage) X(ReleaseSwapchainImage) \
    X(GetActionStateFloat) X(GetActionStateBoolean) X(GetActionStatePose) X(GetActionStateVector2f)

#define PV_DECLARE_XR(n) PFN_xr##n xr##n = nullptr;
PV_XR_FUNCTIONS(PV_DECLARE_XR)
#undef PV_DECLARE_XR

PFN_vkQueueSubmit g_realQueueSubmit = nullptr;
PFN_vkQueueSubmit2 g_realQueueSubmit2 = nullptr;
PFN_vkQueueWaitIdle g_realQueueWaitIdle = nullptr;
PFN_vkQueueBindSparse g_realQueueBindSparse = nullptr;
PFN_vkQueuePresentKHR g_realQueuePresent = nullptr;

bool xr_ok(XrResult r, const char* op) {
    if (XR_SUCCEEDED(r)) return true;
    g_error = std::string(op) + ": " + std::to_string(r);
    PV_ERR("%s", g_error.c_str());
    return false;
}

XrPosef identity_pose() { return {{0, 0, 0, 1}, {0, 0, 0}}; }

XrVector3f v_add(XrVector3f a, XrVector3f b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
XrVector3f v_sub(XrVector3f a, XrVector3f b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
XrVector3f v_rot(XrQuaternionf q, XrVector3f v) {
    const XrVector3f t{2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z),
                       2 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + q.y * t.z - q.z * t.y,
            v.y + q.w * t.y + q.z * t.x - q.x * t.z,
            v.z + q.w * t.z + q.x * t.y - q.y * t.x};
}

void clear_own_action_fields() {
    g_ownSet = XR_NULL_HANDLE;
    g_ownAttached = false;
    g_ownSuggestLogged = false;
    g_ownLeftGripPose = g_ownLeftAimPose = g_ownRightGripPose = g_ownRightAimPose = XR_NULL_HANDLE;
    g_ownLeftTrigger = g_ownRightTrigger = g_ownLeftSqueeze = g_ownRightSqueeze = {};
    g_ownLeftStick = g_ownRightStick = {};
    g_ownLeftX = g_ownLeftY = g_ownRightA = g_ownRightB = g_ownLeftMenu = g_ownRightMenu = {};
    g_ownBindings.clear();
    g_touchProfilePath = g_touchPlusProfilePath = XR_NULL_PATH;
    g_ownBindingsMerged = false;
}

void destroy_own_actions_locked() {
    if (g_ownSet && xrDestroyActionSet) {
        const XrResult r = xrDestroyActionSet(g_ownSet);
        if (XR_FAILED(r)) PV_LOG("own action set destroy: %d", int(r));
    }
    clear_own_action_fields();
}

void cleanup() {
    std::lock_guard<std::recursive_mutex> guard(g_queueMutex);
    if (g_vkDevice) {
        for (auto* list : {&g_vkFrames, &g_espVkFrames[0], &g_espVkFrames[1]}) {
            for (auto& f : *list) {
                if (f.submitted) {
                    VkResult unused = vkWaitForFences(g_vkDevice, 1, &f.fence, VK_TRUE, 1000000000ull);
                    (void) unused;
                }
            }
        }
    }
    if (g_espImgui) {
        ImGui::SetCurrentContext(g_espImgui);
        if (g_espBackend) {
            if (g_graphicsMode == GraphicsMode::Vulkan) ImGui_ImplVulkan_Shutdown();
            else if (g_graphicsMode == GraphicsMode::OpenGLES) ImGui_ImplOpenGL3_Shutdown();
        }
        ImGui::DestroyContext(g_espImgui);
        g_espImgui = nullptr;
        g_espBackend = false;
    }
    if (g_imgui) {
        ImGui::SetCurrentContext(g_imgui);
        if (g_backend) {
            if (g_graphicsMode == GraphicsMode::Vulkan) ImGui_ImplVulkan_Shutdown();
            else if (g_graphicsMode == GraphicsMode::OpenGLES) ImGui_ImplOpenGL3_Shutdown();
        }
        pvui::shutdown();
        ImGui::DestroyContext(g_imgui);
        g_imgui = nullptr;
        g_backend = false;
    }
    if (g_vkDevice) {
        for (auto* list : {&g_vkFrames, &g_espVkFrames[0], &g_espVkFrames[1]}) {
            for (auto& f : *list) {
                if (f.fence) vkDestroyFence(g_vkDevice, f.fence, nullptr);
                if (f.framebuffer) vkDestroyFramebuffer(g_vkDevice, f.framebuffer, nullptr);
                if (f.view) vkDestroyImageView(g_vkDevice, f.view, nullptr);
            }
            list->clear();
        }
        if (g_vkCommandPool) vkDestroyCommandPool(g_vkDevice, g_vkCommandPool, nullptr);
        if (g_vkRenderPass) vkDestroyRenderPass(g_vkDevice, g_vkRenderPass, nullptr);
    }
    if (g_graphicsMode == GraphicsMode::OpenGLES && g_eglContext != EGL_NO_CONTEXT &&
        eglGetCurrentContext() == g_eglContext) {
        for (int e = 0; e < 2; ++e)
            for (auto& f : g_espGlFrames[e]) if (f.framebuffer) glDeleteFramebuffers(1, &f.framebuffer);
        for (auto& f : g_glFrames) if (f.framebuffer) glDeleteFramebuffers(1, &f.framebuffer);
    }
    g_vkFrames.clear();
    g_espVkFrames[0].clear();
    g_espVkFrames[1].clear();
    g_glFrames.clear();
    g_espGlFrames[0].clear();
    g_espGlFrames[1].clear();
    g_vkCommandPool = VK_NULL_HANDLE;
    g_vkRenderPass = VK_NULL_HANDLE;
    g_vkDevice = VK_NULL_HANDLE;
    g_vkQueue = VK_NULL_HANDLE;
    for (int e = 0; e < 2; ++e) {
        if (g_espSwapchain[e]) xrDestroySwapchain(g_espSwapchain[e]);
        g_espSwapchain[e] = XR_NULL_HANDLE;
    }
    if (g_swapchain) xrDestroySwapchain(g_swapchain);
    g_swapchain = XR_NULL_HANDLE;
    g_swapchainFormat = 0;
    g_lastEspTime = g_lastEspRenderedTime = 0;
    g_espViewsTime = 0;
    g_espEyeCount = 0;
    g_espRendered = 0;
    g_espLayersInjected = 0;
    g_espRenderMs = 0;
    g_espFailed = false;
    // Only the overlay owns its own action spaces; game spaces belong to the
    // game/session and are merely forgotten here so we never double-destroy.
    for (XrSpace* space : {&g_ownLeftGripSpace, &g_ownLeftAimSpace, &g_ownRightGripSpace, &g_ownRightAimSpace,
                           &g_viewSpace, &g_localSpace}) {
        if (*space && xrDestroySpace) xrDestroySpace(*space);
        *space = XR_NULL_HANDLE;
    }
    g_leftGripSpace = g_leftAimSpace = g_rightGripSpace = g_rightAimSpace = XR_NULL_HANDLE;
    destroy_own_actions_locked();
    g_lastTime = g_lastRenderedTime = 0;
    g_poseValid = false;
    g_panelAnchorValid = false;
    g_pointerHit = false;
    g_clickArmed = false;
    g_aOwned = false;
    g_rendered = 0;
}

// ---------------------------------------------------------------------------
// OpenGL ES renderer
// ---------------------------------------------------------------------------
bool create_renderer_gl() {
    uint32_t count = 0;
    if (!xr_ok(xrEnumerateSwapchainFormats(g_session, 0, &count, nullptr), "GL formats") || !count || count > 256)
        return false;
    std::vector<int64_t> formats(count);
    if (!xr_ok(xrEnumerateSwapchainFormats(g_session, count, &count, formats.data()), "GL formats")) return false;
    int64_t format = 0;
    for (auto candidate : {int64_t(GL_SRGB8_ALPHA8), int64_t(GL_RGBA8)}) {
        if (std::find(formats.begin(), formats.end(), candidate) != formats.end()) {
            format = candidate;
            break;
        }
    }
    if (!format) {
        g_error = "No OpenGL ES RGBA swapchain format";
        return false;
    }
    g_swapchainFormat = format;
    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    sci.format = format;
    sci.sampleCount = 1;
    sci.width = kCanvasW;
    sci.height = kCanvasH;
    sci.faceCount = 1;
    sci.arraySize = 1;
    sci.mipCount = 1;
    if (!xr_ok(xrCreateSwapchain(g_session, &sci, &g_swapchain), "create GL menu swapchain")) return false;
    if (!xr_ok(xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr), "GL image count") || count < 2 ||
        count > 16) {
        g_error = "Unsupported GL swapchain image count";
        return false;
    }
    std::vector<XrSwapchainImageOpenGLESKHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
    if (!xr_ok(xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),
               "GL images"))
        return false;

    GLint previousFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    g_glFrames.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        g_glFrames[i].texture = images[i].image;
        glGenFramebuffers(1, &g_glFrames[i].framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, g_glFrames[i].framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_glFrames[i].texture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
            g_error = "OpenGL ES menu framebuffer incomplete";
            return false;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));

    g_imgui = ImGui::CreateContext();
    ImGui::SetCurrentContext(g_imgui);
    pvui::init();
    g_backend = ImGui_ImplOpenGL3_Init("#version 300 es");
    if (!g_backend) {
        g_error = "ImGui OpenGL ES initialization failed";
        return false;
    }
    g_error.clear();
    PV_LOG("OpenGL ES overlay renderer ready (%u swapchain images, format %lld)", count, (long long) format);
    return true;
}

// ---------------------------------------------------------------------------
// Vulkan renderer
// ---------------------------------------------------------------------------
bool vk_ok(VkResult r, const char* op) {
    if (r == VK_SUCCESS) return true;
    g_error = std::string(op) + ": " + std::to_string((int) r);
    PV_ERR("%s", g_error.c_str());
    return false;
}

bool create_renderer_vk() {
    uint32_t count = 0;
    if (!xr_ok(xrEnumerateSwapchainFormats(g_session, 0, &count, nullptr), "VK formats") || !count || count > 256)
        return false;
    std::vector<int64_t> formats(count);
    if (!xr_ok(xrEnumerateSwapchainFormats(g_session, count, &count, formats.data()), "VK formats")) return false;
    VkFormat format = VK_FORMAT_UNDEFINED;
    for (auto candidate : {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM,
                           VK_FORMAT_B8G8R8A8_UNORM}) {
        if (std::find(formats.begin(), formats.end(), int64_t(candidate)) != formats.end()) {
            format = candidate;
            break;
        }
    }
    if (format == VK_FORMAT_UNDEFINED) {
        g_error = "No supported RGBA Vulkan swapchain format";
        return false;
    }
    g_swapchainFormat = int64_t(format);
    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    sci.format = format;
    sci.sampleCount = 1;
    sci.width = kCanvasW;
    sci.height = kCanvasH;
    sci.faceCount = 1;
    sci.arraySize = 1;
    sci.mipCount = 1;
    if (!xr_ok(xrCreateSwapchain(g_session, &sci, &g_swapchain), "create VK menu swapchain")) return false;
    if (!xr_ok(xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr), "VK image count") || count < 2 ||
        count > 16) {
        g_error = "Unsupported VK swapchain image count";
        return false;
    }
    std::vector<XrSwapchainImageVulkanKHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    if (!xr_ok(xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),
               "VK images"))
        return false;

    VkAttachmentDescription attachment{};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount = 1;
    rp.pAttachments = &attachment;
    rp.subpassCount = 1;
    rp.pSubpasses = &sub;
    rp.dependencyCount = 1;
    rp.pDependencies = &dep;
    if (!vk_ok(vkCreateRenderPass(g_vkDevice, &rp, nullptr, &g_vkRenderPass), "render pass")) return false;

    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cp.queueFamilyIndex = g_vkQueueFamily;
    if (!vk_ok(vkCreateCommandPool(g_vkDevice, &cp, nullptr, &g_vkCommandPool), "command pool")) return false;

    g_vkFrames.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        auto& f = g_vkFrames[i];
        f.image = images[i].image;
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = f.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (!vk_ok(vkCreateImageView(g_vkDevice, &vi, nullptr, &f.view), "image view")) return false;
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = g_vkRenderPass;
        fb.attachmentCount = 1;
        fb.pAttachments = &f.view;
        fb.width = kCanvasW;
        fb.height = kCanvasH;
        fb.layers = 1;
        if (!vk_ok(vkCreateFramebuffer(g_vkDevice, &fb, nullptr, &f.framebuffer), "framebuffer")) return false;
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool = g_vkCommandPool;
        ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ca.commandBufferCount = 1;
        if (!vk_ok(vkAllocateCommandBuffers(g_vkDevice, &ca, &f.cmd), "commands")) return false;
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        if (!vk_ok(vkCreateFence(g_vkDevice, &fi, nullptr, &f.fence), "fence")) return false;
    }

    g_imgui = ImGui::CreateContext();
    ImGui::SetCurrentContext(g_imgui);
    pvui::init();
    ImGui_ImplVulkan_InitInfo ii{};
    ii.ApiVersion = VK_API_VERSION_1_0;
    ii.Instance = g_vkInstance;
    ii.PhysicalDevice = g_vkPhysical;
    ii.Device = g_vkDevice;
    ii.QueueFamily = g_vkQueueFamily;
    ii.Queue = g_vkQueue;
    ii.DescriptorPoolSize = 64;
    ii.MinImageCount = 2;
    ii.ImageCount = count;
    ii.RenderPass = g_vkRenderPass;
    ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    if (!ImGui_ImplVulkan_Init(&ii)) {
        g_error = "ImGui Vulkan initialization failed";
        return false;
    }
    g_backend = true;
    g_error.clear();
    PV_LOG("Vulkan overlay renderer ready (%u swapchain images, format %d)", count, (int) format);
    return true;
}

bool locate(XrSpace space, XrTime time, XrPosef& pose) {
    if (!space || !g_localSpace) return false;
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(space, g_localSpace, time, &location))) return false;
    const auto required = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if ((location.locationFlags & required) != required) return false;
    pose = location.pose;
    return true;
}

float action_value(Binding& binding, bool boolean, bool* active = nullptr) {
    if (active) *active = false;
    if (!binding.action) return 0;
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    gi.action = binding.action;
    gi.subactionPath = binding.hand;
    if (boolean) {
        XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
        XrResult r = xrGetActionStateBoolean(g_session, &gi, &state);
        if (r == XR_ERROR_PATH_UNSUPPORTED && gi.subactionPath) {
            gi.subactionPath = XR_NULL_PATH;
            r = xrGetActionStateBoolean(g_session, &gi, &state);
            if (XR_SUCCEEDED(r)) binding.hand = XR_NULL_PATH;
        }
        if (XR_SUCCEEDED(r) && state.isActive) {
            if (active) *active = true;
            return state.currentState ? 1.f : 0.f;
        }
        return 0.f;
    }
    XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
    XrResult r = xrGetActionStateFloat(g_session, &gi, &state);
    if (r == XR_ERROR_PATH_UNSUPPORTED && gi.subactionPath) {
        gi.subactionPath = XR_NULL_PATH;
        r = xrGetActionStateFloat(g_session, &gi, &state);
        if (XR_SUCCEEDED(r)) binding.hand = XR_NULL_PATH;
    }
    if (XR_SUCCEEDED(r) && state.isActive) {
        if (active) *active = true;
        return state.currentState;
    }
    return 0.f;
}

void action_axis(Binding& binding, float& x, float& y, bool* active = nullptr) {
    x = y = 0;
    if (active) *active = false;
    if (!binding.action) return;
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    gi.action = binding.action;
    gi.subactionPath = binding.hand;
    XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F};
    XrResult r = xrGetActionStateVector2f(g_session, &gi, &s);
    if (r == XR_ERROR_PATH_UNSUPPORTED && gi.subactionPath) {
        gi.subactionPath = XR_NULL_PATH;
        r = xrGetActionStateVector2f(g_session, &gi, &s);
    }
    if (XR_SUCCEEDED(r) && s.isActive) {
        if (active) *active = true;
        x = s.currentState.x;
        y = s.currentState.y;
    }
}

float preferred_value(Binding& own, Binding& game, bool boolean) {
    if (own.action) {
        bool active = false;
        const float v = action_value(own, boolean, &active);
        if (active) return v;
    }
    return game.action ? action_value(game, boolean) : 0.f;
}

void preferred_axis(Binding& own, Binding& game, float& x, float& y) {
    if (own.action) {
        bool active = false;
        action_axis(own, x, y, &active);
        if (active) return;
    }
    if (game.action) action_axis(game, x, y);
    else x = y = 0;
}

bool is_own_action(XrAction action) {
    if (!action || !g_ownSet) return false;
    for (XrAction a : {g_ownLeftGripPose, g_ownLeftAimPose, g_ownRightGripPose, g_ownRightAimPose,
                       g_ownLeftTrigger.action, g_ownRightTrigger.action, g_ownLeftSqueeze.action,
                       g_ownRightSqueeze.action, g_ownLeftStick.action, g_ownRightStick.action,
                       g_ownLeftX.action, g_ownLeftY.action, g_ownRightA.action, g_ownRightB.action,
                       g_ownLeftMenu.action, g_ownRightMenu.action}) {
        if (a && action == a) return true;
    }
    return false;
}

// Create the overlay's own action set before the game attaches action sets.
// Game action mirroring remains the fallback; this own set guarantees that
// right-hand aim/grip poses and controller buttons work even when the game
// shares actions between hands or hides its action space handles.
bool ensure_own_actions_locked() {
    if (g_ownSet) return true;
    if (!g_instance || !xrCreateActionSet || !xrCreateAction || !xrSuggestInteractionProfileBindings ||
        !xrStringToPath) {
        if (!g_ownSuggestLogged) {
            g_ownSuggestLogged = true;
            PV_LOG("own action set unavailable: OpenXR entry points missing");
        }
        return false;
    }
    XrActionSetCreateInfo sci{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::snprintf(sci.actionSetName, sizeof(sci.actionSetName), "me_overlay");
    std::snprintf(sci.localizedActionSetName, sizeof(sci.localizedActionSetName), "ME Overlay");
    sci.priority = 0;
    XrResult r = xrCreateActionSet(g_instance, &sci, &g_ownSet);
    if (XR_FAILED(r)) {
        g_ownSet = XR_NULL_HANDLE;
        PV_LOG("own action set creation failed: %d", int(r));
        return false;
    }
    auto make_action = [](const char* name, XrActionType type, XrAction* out) -> bool {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO};
        std::snprintf(ci.actionName, sizeof(ci.actionName), "%s", name);
        std::snprintf(ci.localizedActionName, sizeof(ci.localizedActionName), "%s", name);
        ci.actionType = type;
        return XR_SUCCEEDED(xrCreateAction(g_ownSet, &ci, out));
    };
    const bool actions_ok =
        make_action("me_left_grip_pose", XR_ACTION_TYPE_POSE_INPUT, &g_ownLeftGripPose) &&
        make_action("me_left_aim_pose", XR_ACTION_TYPE_POSE_INPUT, &g_ownLeftAimPose) &&
        make_action("me_right_grip_pose", XR_ACTION_TYPE_POSE_INPUT, &g_ownRightGripPose) &&
        make_action("me_right_aim_pose", XR_ACTION_TYPE_POSE_INPUT, &g_ownRightAimPose) &&
        make_action("me_left_trigger", XR_ACTION_TYPE_FLOAT_INPUT, &g_ownLeftTrigger.action) &&
        make_action("me_right_trigger", XR_ACTION_TYPE_FLOAT_INPUT, &g_ownRightTrigger.action) &&
        make_action("me_left_squeeze", XR_ACTION_TYPE_FLOAT_INPUT, &g_ownLeftSqueeze.action) &&
        make_action("me_right_squeeze", XR_ACTION_TYPE_FLOAT_INPUT, &g_ownRightSqueeze.action) &&
        make_action("me_left_stick", XR_ACTION_TYPE_VECTOR2F_INPUT, &g_ownLeftStick.action) &&
        make_action("me_right_stick", XR_ACTION_TYPE_VECTOR2F_INPUT, &g_ownRightStick.action) &&
        make_action("me_left_x", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownLeftX.action) &&
        make_action("me_left_y", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownLeftY.action) &&
        make_action("me_right_a", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownRightA.action) &&
        make_action("me_right_b", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownRightB.action) &&
        make_action("me_left_menu", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownLeftMenu.action) &&
        make_action("me_right_menu", XR_ACTION_TYPE_BOOLEAN_INPUT, &g_ownRightMenu.action);
    if (!actions_ok) {
        PV_LOG("own action creation failed");
        destroy_own_actions_locked();
        return false;
    }
    g_ownLeftTrigger.hand = g_ownRightTrigger.hand = XR_NULL_PATH;
    g_ownLeftSqueeze.hand = g_ownRightSqueeze.hand = XR_NULL_PATH;
    g_ownLeftStick.hand = g_ownRightStick.hand = XR_NULL_PATH;
    g_ownLeftX.hand = g_ownLeftY.hand = g_ownRightA.hand = g_ownRightB.hand = XR_NULL_PATH;
    g_ownLeftMenu.hand = g_ownRightMenu.hand = XR_NULL_PATH;

    struct OwnBindingDef { XrAction action; const char* path; bool optional; };
    const OwnBindingDef defs[] = {
        {g_ownLeftGripPose, "/user/hand/left/input/grip/pose", false},
        {g_ownLeftAimPose, "/user/hand/left/input/aim/pose", false},
        {g_ownRightGripPose, "/user/hand/right/input/grip/pose", false},
        {g_ownRightAimPose, "/user/hand/right/input/aim/pose", false},
        {g_ownLeftTrigger.action, "/user/hand/left/input/trigger/value", false},
        {g_ownRightTrigger.action, "/user/hand/right/input/trigger/value", false},
        {g_ownLeftSqueeze.action, "/user/hand/left/input/squeeze/value", false},
        {g_ownRightSqueeze.action, "/user/hand/right/input/squeeze/value", false},
        {g_ownLeftStick.action, "/user/hand/left/input/thumbstick", false},
        {g_ownRightStick.action, "/user/hand/right/input/thumbstick", false},
        {g_ownLeftX.action, "/user/hand/left/input/x/click", false},
        {g_ownLeftY.action, "/user/hand/left/input/y/click", false},
        {g_ownRightA.action, "/user/hand/right/input/a/click", false},
        {g_ownRightB.action, "/user/hand/right/input/b/click", false},
        // Left Touch controller carries the menu button; touch profiles do not
        // define right menu/click, so keep it optional (and normally unused).
        {g_ownLeftMenu.action, "/user/hand/left/input/menu/click", true},
    };
    // Intern this action set's binding paths now; they are appended to the
    // game's own xrSuggestInteractionProfileBindings calls (see below).
    g_ownBindings.clear();
    for (const auto& def : defs) {
        XrPath path = XR_NULL_PATH;
        if (def.action && XR_SUCCEEDED(xrStringToPath(g_instance, def.path, &path)) && path != XR_NULL_PATH) {
            g_ownBindings.push_back({def.action, path});
        }
    }
    xrStringToPath(g_instance, "/interaction_profiles/oculus/touch_controller", &g_touchProfilePath);
    xrStringToPath(g_instance, "/interaction_profiles/meta/touch_controller_plus", &g_touchPlusProfilePath);
    g_ownSuggestLogged = true;
    PV_LOG("own action set created (%zu bindings ready to merge)", g_ownBindings.size());
    return true;
}

void try_create_own_space(XrAction action, XrSpace& space) {
    if (!action || space || !g_session) return;
    XrActionSpaceCreateInfo ci{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    ci.action = action;
    ci.subactionPath = XR_NULL_PATH;
    ci.poseInActionSpace = identity_pose();
    XrResult r = xrCreateActionSpace(g_session, &ci, &space);
    if (XR_FAILED(r)) {
        space = XR_NULL_HANDLE;
        static bool logged = false;
        if (!logged && g_ownAttached) {
            logged = true;
            PV_LOG("own action space creation pending: %d", (int) r);
        }
    }
}

void create_own_spaces() {
    if (!g_ownSet || !g_ownAttached || !g_session || !g_localSpace) return;
    try_create_own_space(g_ownLeftGripPose, g_ownLeftGripSpace);
    try_create_own_space(g_ownLeftAimPose, g_ownLeftAimSpace);
    try_create_own_space(g_ownRightGripPose, g_ownRightGripSpace);
    try_create_own_space(g_ownRightAimPose, g_ownRightAimSpace);
}

bool make_spaces() {
    if (!g_localSpace) {
        XrReferenceSpaceCreateInfo ci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        ci.poseInReferenceSpace = identity_pose();
        if (!xr_ok(xrCreateReferenceSpace(g_session, &ci, &g_localSpace), "local space")) return false;
        ci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        if (!xr_ok(xrCreateReferenceSpace(g_session, &ci, &g_viewSpace), "view space")) return false;
    }
    create_own_spaces();
    const bool haveRight = g_ownRightAimSpace || g_ownRightGripSpace || g_rightAimSpace || g_rightGripSpace;
    if (!haveRight) {
        if (!g_error.empty() && g_error.rfind("Waiting for Vulkan", 0) != 0 &&
            g_error.rfind("Waiting for OpenGL", 0) != 0)
            g_error = "Waiting for right-hand pose action/space";
        return false;
    }
    if (g_error.rfind("Waiting for game right-hand", 0) == 0 ||
        g_error.rfind("Waiting for right-hand pose", 0) == 0) {
        g_error.clear();
    }
    return true;
}

bool render_gl(XrTime time) {
    if (!g_imgui) return false;
    ImGui::SetCurrentContext(g_imgui);
    auto& io = ImGui::GetIO();
    io.DeltaTime = g_lastTime ? std::clamp(float(time - g_lastTime) / 1e9f, .001f, .1f) : 1.f / 72;
    g_lastTime = time;
    io.DisplaySize = {float(kCanvasW), float(kCanvasH)};
    io.DisplayFramebufferScale = {1.f, 1.f};

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult r = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(r)) {
        g_error = "GL acquire: " + std::to_string(r);
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = 100000000;
    r = xrWaitSwapchainImage(g_swapchain, &wait);
    if (r != XR_SUCCESS) {
        g_error = "GL swapchain wait: " + std::to_string(r);
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    if (index >= g_glFrames.size()) {
        g_error = "Invalid GL swapchain index";
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }

    GLint drawFbo = 0, readFbo = 0, viewport[4];
    GLfloat clear[4];
    GLboolean mask[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, g_glFrames[index].framebuffer);
    glViewport(0, 0, kCanvasW, kCanvasH);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_NewFrame();
    pvui::draw();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glFlush();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(drawFbo));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(readFbo));
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    glColorMask(mask[0], mask[1], mask[2], mask[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);

    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    if (!xr_ok(xrReleaseSwapchainImage(g_swapchain, &release), "GL release")) return false;
    ++g_rendered;
    return true;
}

bool render_vk(XrTime time) {
    if (!g_imgui || !g_vkDevice) return false;
    ImGui::SetCurrentContext(g_imgui);
    auto& io = ImGui::GetIO();
    io.DeltaTime = g_lastTime ? std::clamp(float(time - g_lastTime) / 1e9f, .001f, .1f) : 1.f / 72;
    g_lastTime = time;
    io.DisplaySize = {float(kCanvasW), float(kCanvasH)};
    io.DisplayFramebufferScale = {1.f, 1.f};

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult r = xrAcquireSwapchainImage(g_swapchain, &ai, &index);
    if (XR_FAILED(r)) {
        g_error = "VK acquire: " + std::to_string(r);
        return false;
    }
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = 100000000;
    const XrResult waited = xrWaitSwapchainImage(g_swapchain, &wi);
    if (waited != XR_SUCCESS) {
        g_error = "VK swapchain wait: " + std::to_string(waited);
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    if (index >= g_vkFrames.size()) {
        g_error = "Invalid VK swapchain index";
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    auto& f = g_vkFrames[index];
    if (f.submitted && !vk_ok(vkWaitForFences(g_vkDevice, 1, &f.fence, VK_TRUE, 1000000000ull), "frame fence")) {
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    if (!vk_ok(vkResetCommandBuffer(f.cmd, 0), "reset command")) {
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    ImGui_ImplVulkan_NewFrame();
    pvui::draw();
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (!vk_ok(vkBeginCommandBuffer(f.cmd, &begin), "begin")) {
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    VkClearValue clear{};
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass = g_vkRenderPass;
    rp.framebuffer = f.framebuffer;
    rp.renderArea.extent = {kCanvasW, kCanvasH};
    rp.clearValueCount = 1;
    rp.pClearValues = &clear;
    vkCmdBeginRenderPass(f.cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), f.cmd);
    vkCmdEndRenderPass(f.cmd);
    if (!vk_ok(vkEndCommandBuffer(f.cmd), "end")) {
        f.submitted = false;
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &f.cmd;
    if (!vk_ok(vkResetFences(g_vkDevice, 1, &f.fence), "reset fence")) {
        f.submitted = false;
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    if (!vk_ok(vkQueueSubmit(g_vkQueue, 1, &submit, f.fence), "queue submit")) {
        f.submitted = false;
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain, &rel);
        return false;
    }
    f.submitted = true;
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    if (!xr_ok(xrReleaseSwapchainImage(g_swapchain, &release), "VK release")) return false;
    ++g_rendered;
    return true;
}

// ---------------------------------------------------------------------------
// ESP renderer: two per-eye transparent swapchains. World-space Unreal targets
// are projected through the live OpenXR eye poses and asymmetric lens FOVs,
// then submitted as eye-specific composition quads so markers stay attached to
// players in 3D instead of a head-locked 90-degree HUD plane.
// ---------------------------------------------------------------------------
struct EspEyeFrame {
    XrPosef pose{{0, 0, 0, 1}, {0, 0, 0}};
    XrFovf fov{};
    XrVector3f F{0, 0, -1}, R{1, 0, 0}, U{0, 1, 0};
    float tanL = -1.f, tanR = 1.f, tanU = 1.f, tanD = -1.f;
    bool valid = false;
};
EspEyeFrame g_espEyes[2];
XrVector3f g_espCenterPos{0, 0, 0}, g_espCenterF{0, 0, -1}, g_espCenterR{1, 0, 0}, g_espCenterU{0, 1, 0};
double g_espCamT[3] = {0, 0, 0};
XrVector3f g_espCamFwd{1, 0, 0}, g_espCamRight{0, 1, 0}, g_espCamUp{0, 0, 1};
bool g_espMapValid = false;

XrQuaternionf q_normalize(XrQuaternionf q) {
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(n > 1e-6f)) return {0, 0, 0, 1};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

void configure_esp_eye(int e, const XrPosef& pose, const XrFovf& fov) {
    EspEyeFrame& E = g_espEyes[e];
    E.pose = pose;
    E.fov = fov;
    E.F = v_rot(pose.orientation, {0, 0, -1});
    E.R = v_rot(pose.orientation, {1, 0, 0});
    E.U = v_rot(pose.orientation, {0, 1, 0});
    const float lim = 1.52f;
    auto tt = [&](float a) { return std::tan(std::clamp(a, -lim, lim)); };
    float tanL = tt(fov.angleLeft), tanR = tt(fov.angleRight);
    float tanU = tt(fov.angleUp), tanD = tt(fov.angleDown);
    if (tanL > tanR) std::swap(tanL, tanR);
    if (tanD > tanU) std::swap(tanD, tanU);
    if (tanR - tanL < 0.2f) {
        tanL = -1.f;
        tanR = 1.f;
    }
    if (tanU - tanD < 0.2f) {
        tanD = -1.f;
        tanU = 1.f;
    }
    E.tanL = tanL;
    E.tanR = tanR;
    E.tanU = tanU;
    E.tanD = tanD;
    E.valid = true;
}

bool locate_esp_views(XrTime time) {
    if (g_espViewsTime == time && g_espEyeCount == 2 && g_espMapValid) return true;
    g_espEyeCount = 0;
    g_espMapValid = false;
    g_espViewsTime = 0;
    double camT[3] = {0, 0, 0}, camQ[4] = {0, 0, 0, 1};
    const bool haveCam = pvsdk::esp_camera(camT, camQ);
    XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    bool got = false;
    if (xrLocateViews && g_session && g_localSpace) {
        XrViewLocateInfo vi{XR_TYPE_VIEW_LOCATE_INFO};
        vi.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        vi.displayTime = time;
        vi.space = g_localSpace;
        XrViewState vs{XR_TYPE_VIEW_STATE};
        uint32_t count = 0;
        const XrResult r = xrLocateViews(g_session, &vi, &vs, 2, &count, views);
        const XrViewStateFlags need = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
        if (XR_SUCCEEDED(r) && count >= 2 && (vs.viewStateFlags & need) == need) {
            configure_esp_eye(0, views[0].pose, views[0].fov);
            configure_esp_eye(1, views[1].pose, views[1].fov);
            got = true;
        }
    }
    if (!got) {
        // Fallback: symmetric 90-degree stereo views from the tracked head pose.
        XrPosef head{};
        if (!locate(g_viewSpace, time, head)) return false;
        XrFovf fov{};
        fov.angleLeft = -1.05f;
        fov.angleRight = 1.05f;
        fov.angleUp = 0.95f;
        fov.angleDown = -0.95f;
        configure_esp_eye(0, head, fov);
        configure_esp_eye(1, head, fov);
    }
    g_espEyeCount = 2;
    const XrPosef& p0 = g_espEyes[0].pose;
    const XrPosef& p1 = g_espEyes[1].pose;
    g_espCenterPos = {(p0.position.x + p1.position.x) * 0.5f, (p0.position.y + p1.position.y) * 0.5f,
                      (p0.position.z + p1.position.z) * 0.5f};
    XrQuaternionf q0 = p0.orientation, q1 = p1.orientation;
    const float dq = q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w;
    if (dq < 0.f) {
        q1.x = -q1.x;
        q1.y = -q1.y;
        q1.z = -q1.z;
        q1.w = -q1.w;
    }
    const XrQuaternionf cq = q_normalize({q0.x + q1.x, q0.y + q1.y, q0.z + q1.z, q0.w + q1.w});
    g_espCenterF = v_rot(cq, {0, 0, -1});
    g_espCenterR = v_rot(cq, {1, 0, 0});
    g_espCenterU = v_rot(cq, {0, 1, 0});
    if (haveCam) {
        for (int i = 0; i < 3; ++i) g_espCamT[i] = camT[i];
        const auto rot_axis = [&](const double v[3], XrVector3f& out) {
            const double qx = camQ[0], qy = camQ[1], qz = camQ[2], qw = camQ[3];
            const double tx = 2.0 * (qy * v[2] - qz * v[1]);
            const double ty = 2.0 * (qz * v[0] - qx * v[2]);
            const double tz = 2.0 * (qx * v[1] - qy * v[0]);
            out.x = float(v[0] + qw * tx + (qy * tz - qz * ty));
            out.y = float(v[1] + qw * ty + (qz * tx - qx * tz));
            out.z = float(v[2] + qw * tz + (qx * ty - qy * tx));
        };
        const double ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1};
        rot_axis(ax, g_espCamFwd);
        rot_axis(ay, g_espCamRight);
        rot_axis(az, g_espCamUp);
        g_espMapValid = true;
    }
    g_espViewsTime = time;
    return true;
}

template <typename T>
bool project_esp_point(const T* p, int eye, float& px, float& py, float& depth) {
    const EspEyeFrame& E = g_espEyes[eye];
    if (!E.valid || !g_espMapValid) return false;
    const double vx = p[0] - g_espCamT[0], vy = p[1] - g_espCamT[1], vz = p[2] - g_espCamT[2];
    // Camera-relative components in metres (Unreal camera axes: +X fwd, +Y right, +Z up).
    const double f = (vx * g_espCamFwd.x + vy * g_espCamFwd.y + vz * g_espCamFwd.z) * 0.01;
    const double r = (vx * g_espCamRight.x + vy * g_espCamRight.y + vz * g_espCamRight.z) * 0.01;
    const double u = (vx * g_espCamUp.x + vy * g_espCamUp.y + vz * g_espCamUp.z) * 0.01;
    // Same physical direction expressed relative to the OpenXR center-eye pose,
    // then offset to the individual eye so IPD parallax matches the real lens.
    XrVector3f rel;
    rel.x = float(f * g_espCenterF.x + r * g_espCenterR.x + u * g_espCenterU.x) + (g_espCenterPos.x - E.pose.position.x);
    rel.y = float(f * g_espCenterF.y + r * g_espCenterR.y + u * g_espCenterU.y) + (g_espCenterPos.y - E.pose.position.y);
    rel.z = float(f * g_espCenterF.z + r * g_espCenterR.z + u * g_espCenterU.z) + (g_espCenterPos.z - E.pose.position.z);
    const float x = rel.x * E.R.x + rel.y * E.R.y + rel.z * E.R.z;
    const float y = rel.x * E.U.x + rel.y * E.U.y + rel.z * E.U.z;
    const float z = rel.x * E.F.x + rel.y * E.F.y + rel.z * E.F.z;
    if (!(z > 0.05f) || !std::isfinite(z)) return false;
    const float uu = (x / z - E.tanL) / (E.tanR - E.tanL);
    const float vv = (E.tanU - y / z) / (E.tanU - E.tanD);
    if (!std::isfinite(uu) || !std::isfinite(vv)) return false;
    px = uu * float(kEspSize);
    py = vv * float(kEspSize);
    depth = z;
    return true;
}

void draw_esp_eye(int eye) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;
    pvsdk::EspTarget targets[48];
    const int n = pvsdk::esp_targets(targets, 48);
    if (n <= 0) return;
    const pvsdk::EspStyle st = pvsdk::esp_style();
    ImFont* font = nullptr;
    if (!ImGui::GetIO().Fonts->Fonts.empty()) font = ImGui::GetIO().Fonts->Fonts[0];
    const float W = float(kEspSize), H = float(kEspSize);
    const ImU32 enemyCol = IM_COL32(255, 86, 92, 255);
    const ImU32 teamCol = IM_COL32(92, 232, 152, 255);
    const ImU32 deadCol = IM_COL32(158, 164, 180, 205);
    const ImU32 shadow = IM_COL32(0, 0, 0, 180);
    const float ps = W / 1024.f;
    for (int i = 0; i < n; ++i) {
        const auto& t = targets[i];
        float hx = 0, hy = 0, hz = 0, fx = 0, fy = 0, fz = 0;
        const bool okH = project_esp_point(t.head, eye, hx, hy, hz);
        const bool okF = project_esp_point(t.feet, eye, fx, fy, fz);
        if (!okH && !okF) continue;
        auto offscreen = [&](float x, float y) {
            return x < -W * 0.25f || x > W * 1.25f || y < -H * 0.25f || y > H * 1.25f;
        };
        if ((!okH || offscreen(hx, hy)) && (!okF || offscreen(fx, fy))) continue;
        const ImU32 col = t.dead ? deadCol : ((st.teamColors && !t.enemy) ? teamCol : enemyCol);
        const bool haveBox = okH && okF;
        float top = 0.f, bottom = 0.f, cx = 0.f;
        if (haveBox) {
            top = std::min(hy, fy);
            bottom = std::max(hy, fy);
            cx = 0.5f * (hx + fx);
        } else {
            top = okH ? hy : fy;
            bottom = top + std::clamp(1400.f / std::max(t.distance, 1.f), 48.f, 280.f) * ps;
            cx = okH ? hx : fx;
        }
        float h = bottom - top;
        if (h < 10.f * ps) {
            h = 10.f * ps;
            bottom = top + h;
        }
        const float bw = std::max(h * 0.50f, 10.f * ps);
        const float bx0 = cx - bw * 0.5f;
        const float bx1 = cx + bw * 0.5f;

        // Faint tracer from the bottom of the view to the target's upper chest.
        if (st.lines) {
            const ImU32 lineCol = (col & 0x00FFFFFFu) | (78u << 24);
            dl->AddLine(ImVec2(W * 0.5f, H - 2.f * ps), ImVec2(cx, top + h * 0.18f), lineCol, 1.0f * ps);
        }

        if (st.boxes && haveBox) {
            // Thin 1.2px outline over a soft 1.4px dark halo, plus short bright
            // corner brackets so the box stays readable on any background.
            const ImU32 halo = IM_COL32(0, 0, 0, 140);
            dl->AddRect(ImVec2(bx0 - 0.9f * ps, top - 0.9f * ps), ImVec2(bx1 + 0.9f * ps, bottom + 0.9f * ps),
                        halo, 0.f, 0, 2.3f * ps);
            dl->AddRect(ImVec2(bx0, top), ImVec2(bx1, bottom), (col & 0x00FFFFFFu) | (235u << 24), 0.f, 0,
                        1.2f * ps);
            const float cl = std::clamp(bw * 0.24f, 6.f * ps, 14.f * ps);
            const float ct = 1.9f * ps;
            dl->AddLine(ImVec2(bx0, top), ImVec2(bx0 + cl, top), col, ct);
            dl->AddLine(ImVec2(bx0, top), ImVec2(bx0, top + cl), col, ct);
            dl->AddLine(ImVec2(bx1, top), ImVec2(bx1 - cl, top), col, ct);
            dl->AddLine(ImVec2(bx1, top), ImVec2(bx1, top + cl), col, ct);
            dl->AddLine(ImVec2(bx0, bottom), ImVec2(bx0 + cl, bottom), col, ct);
            dl->AddLine(ImVec2(bx0, bottom), ImVec2(bx0, bottom - cl), col, ct);
            dl->AddLine(ImVec2(bx1, bottom), ImVec2(bx1 - cl, bottom), col, ct);
            dl->AddLine(ImVec2(bx1, bottom), ImVec2(bx1, bottom - cl), col, ct);
        } else if (!st.skeleton) {
            const ImVec2 dot(cx, top + h * 0.14f);
            dl->AddCircleFilled(dot, 4.0f * ps, IM_COL32(0, 0, 0, 165), 16);
            dl->AddCircleFilled(dot, 2.6f * ps, col, 16);
        }
        if (st.skeleton && t.boneCount > 1) {
            float bx[pvsdk::kEspMaxBones], by[pvsdk::kEspMaxBones];
            bool bok[pvsdk::kEspMaxBones] = {};
            const int nb = std::min(t.boneCount, int(pvsdk::kEspMaxBones));
            for (int k = 0; k < nb; ++k) {
                const double p[3] = {t.bones[k].pos[0], t.bones[k].pos[1], t.bones[k].pos[2]};
                float dz = 0.f;
                bok[k] = project_esp_point(p, eye, bx[k], by[k], dz);
            }
            const ImU32 skelDark = IM_COL32(0, 0, 0, 85);
            const ImU32 skelCol = (col & 0x00FFFFFFu) | (178u << 24);
            for (int k = 0; k < nb; ++k) {
                const int par = t.bones[k].parent;
                if (!bok[k] || par < 0 || par >= nb || !bok[par]) continue;
                dl->AddLine(ImVec2(bx[par], by[par]), ImVec2(bx[k], by[k]), skelDark, 2.2f * ps);
            }
            for (int k = 0; k < nb; ++k) {
                const int par = t.bones[k].parent;
                if (!bok[k] || par < 0 || par >= nb || !bok[par]) continue;
                dl->AddLine(ImVec2(bx[par], by[par]), ImVec2(bx[k], by[k]), skelCol, 1.1f * ps);
            }
            const ImU32 jointCol = (col & 0x00FFFFFFu) | (215u << 24);
            for (int k = 0; k < nb; ++k) {
                if (!bok[k]) continue;
                dl->AddCircleFilled(ImVec2(bx[k], by[k]), 1.35f * ps, jointCol, 8);
            }
        }
        if (st.health && t.maxHealth > 0.01f) {
            const float frac = std::clamp(t.health / t.maxHealth, 0.f, 1.f);
            const float barW = 3.0f * ps;
            const float barX = bx0 - 6.0f * ps - barW;
            const ImU32 shell = IM_COL32(0, 0, 0, 165);
            dl->AddRectFilled(ImVec2(barX - 1.0f * ps, top - 1.0f * ps),
                              ImVec2(barX + barW + 1.0f * ps, bottom + 1.0f * ps), shell, 1.5f * ps);
            const float fillH = std::max(h * frac, frac > 0.f ? 1.5f * ps : 0.f);
            const ImU32 hc = frac > 0.5f ? IM_COL32(92, 236, 122, 255)
                              : frac > 0.25f ? IM_COL32(255, 200, 70, 255)
                                             : IM_COL32(255, 80, 80, 255);
            if (fillH > 0.f)
                dl->AddRectFilled(ImVec2(barX, bottom - fillH), ImVec2(barX + barW, bottom), hc, 1.0f * ps);
        }
        if (font && st.names) {
            char txt[40];
            std::snprintf(txt, sizeof(txt), "%s", t.name[0] ? t.name : "Player");
            const float fs = 17.f * ps;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, txt);
            const float tx = std::clamp(cx - ts.x * 0.5f, 2.f, std::max(2.f, W - ts.x - 2.f));
            const float ty = top - ts.y - 4.f * ps;
            dl->AddText(font, fs, ImVec2(tx + 1.f, ty + 1.f), shadow, txt);
            dl->AddText(font, fs, ImVec2(tx, ty), (col & 0x00FFFFFFu) | (242u << 24), txt);
        }
        if (font && st.distance) {
            char txt[32];
            std::snprintf(txt, sizeof(txt), "%.0fm", t.distance);
            const float fs = 14.f * ps;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, txt);
            const float tx = std::clamp(cx - ts.x * 0.5f, 2.f, std::max(2.f, W - ts.x - 2.f));
            const float ty = bottom + 4.f * ps;
            dl->AddText(font, fs, ImVec2(tx + 1.f, ty + 1.f), shadow, txt);
            dl->AddText(font, fs, ImVec2(tx, ty), IM_COL32(232, 238, 250, 228), txt);
        }
    }
}

void init_esp_imgui_common(ImGuiContext*& ctx, const char* platformName, const char* rendererName) {
    ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(ctx);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.BackendPlatformName = platformName;
    io.BackendRendererName = rendererName;
    io.DisplaySize = {float(kEspSize), float(kEspSize)};
    io.DisplayFramebufferScale = {1.f, 1.f};
    ImFontConfig cfg;
    cfg.SizePixels = 24.f;
    io.Fonts->AddFontDefault(&cfg);
    ImGui::StyleColorsDark();
}

bool ensure_esp_gl() {
    if (g_espSwapchain[0] && g_espSwapchain[1] && g_espImgui) return true;
    if (!g_session || !g_swapchainFormat) return false;
    for (int e = 0; e < 2; ++e) {
        if (g_espSwapchain[e]) continue;
        XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        sci.format = g_swapchainFormat;
        sci.sampleCount = 1;
        sci.width = kEspSize;
        sci.height = kEspSize;
        sci.faceCount = 1;
        sci.arraySize = 1;
        sci.mipCount = 1;
        if (!xr_ok(xrCreateSwapchain(g_session, &sci, &g_espSwapchain[e]), "create GL ESP swapchain")) {
            g_espSwapchain[e] = XR_NULL_HANDLE;
            return false;
        }
        uint32_t count = 0;
        if (!xr_ok(xrEnumerateSwapchainImages(g_espSwapchain[e], 0, &count, nullptr), "GL ESP image count") ||
            count < 2 || count > 16) {
            g_error = "Unsupported GL ESP swapchain image count";
            return false;
        }
        std::vector<XrSwapchainImageOpenGLESKHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        if (!xr_ok(xrEnumerateSwapchainImages(g_espSwapchain[e], count, &count,
                                              reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),
                   "GL ESP images"))
            return false;
        GLint previousFbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
        g_espGlFrames[e].resize(count);
        for (uint32_t i = 0; i < count; ++i) {
            g_espGlFrames[e][i].texture = images[i].image;
            glGenFramebuffers(1, &g_espGlFrames[e][i].framebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, g_espGlFrames[e][i].framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_espGlFrames[e][i].texture, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
                g_error = "OpenGL ESP framebuffer incomplete";
                return false;
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
    }
    if (!g_espImgui) {
        init_esp_imgui_common(g_espImgui, "pavlov_esp_eyes", "me_pavlov_esp_eyes");
        g_espBackend = ImGui_ImplOpenGL3_Init("#version 300 es");
        if (!g_espBackend) {
            g_error = "ImGui OpenGL ES ESP initialization failed";
            ImGui::DestroyContext(g_espImgui);
            g_espImgui = nullptr;
            return false;
        }
    }
    PV_LOG("ESP OpenGL ES per-eye HUD ready (2 swapchains)");
    return true;
}

bool ensure_esp_vk() {
    if (g_espSwapchain[0] && g_espSwapchain[1] && g_espImgui) return true;
    if (!g_session || !g_vkDevice || !g_vkRenderPass || !g_vkCommandPool || !g_swapchainFormat) return false;
    for (int e = 0; e < 2; ++e) {
        if (g_espSwapchain[e]) continue;
        XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        sci.format = g_swapchainFormat;
        sci.sampleCount = 1;
        sci.width = kEspSize;
        sci.height = kEspSize;
        sci.faceCount = 1;
        sci.arraySize = 1;
        sci.mipCount = 1;
        if (!xr_ok(xrCreateSwapchain(g_session, &sci, &g_espSwapchain[e]), "create ESP VK swapchain")) {
            g_espSwapchain[e] = XR_NULL_HANDLE;
            return false;
        }
        uint32_t count = 0;
        if (!xr_ok(xrEnumerateSwapchainImages(g_espSwapchain[e], 0, &count, nullptr), "ESP VK image count") ||
            count < 2 || count > 16) {
            g_error = "Unsupported ESP VK swapchain image count";
            return false;
        }
        std::vector<XrSwapchainImageVulkanKHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
        if (!xr_ok(xrEnumerateSwapchainImages(g_espSwapchain[e], count, &count,
                                              reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),
                   "ESP VK images"))
            return false;
        const VkFormat format = VkFormat(g_swapchainFormat);
        g_espVkFrames[e].assign(count, {});
        for (uint32_t i = 0; i < count; ++i) {
            auto& f = g_espVkFrames[e][i];
            f.image = images[i].image;
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = f.image;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = format;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (!vk_ok(vkCreateImageView(g_vkDevice, &vi, nullptr, &f.view), "ESP image view")) return false;
            VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fb.renderPass = g_vkRenderPass;
            fb.attachmentCount = 1;
            fb.pAttachments = &f.view;
            fb.width = kEspSize;
            fb.height = kEspSize;
            fb.layers = 1;
            if (!vk_ok(vkCreateFramebuffer(g_vkDevice, &fb, nullptr, &f.framebuffer), "ESP framebuffer")) return false;
            VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ca.commandPool = g_vkCommandPool;
            ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ca.commandBufferCount = 1;
            if (!vk_ok(vkAllocateCommandBuffers(g_vkDevice, &ca, &f.cmd), "ESP commands")) return false;
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            if (!vk_ok(vkCreateFence(g_vkDevice, &fi, nullptr, &f.fence), "ESP fence")) return false;
        }
    }
    if (!g_espImgui) {
        init_esp_imgui_common(g_espImgui, "pavlov_esp_eyes", "me_pavlov_esp_eyes");
        ImGui_ImplVulkan_InitInfo ii{};
        ii.ApiVersion = VK_API_VERSION_1_0;
        ii.Instance = g_vkInstance;
        ii.PhysicalDevice = g_vkPhysical;
        ii.Device = g_vkDevice;
        ii.QueueFamily = g_vkQueueFamily;
        ii.Queue = g_vkQueue;
        ii.DescriptorPoolSize = 32;
        ii.MinImageCount = 2;
        ii.ImageCount = 2;
        ii.RenderPass = g_vkRenderPass;
        ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        if (!ImGui_ImplVulkan_Init(&ii)) {
            g_error = "ImGui Vulkan ESP initialization failed";
            ImGui::DestroyContext(g_espImgui);
            g_espImgui = nullptr;
            return false;
        }
        g_espBackend = true;
    }
    PV_LOG("ESP Vulkan per-eye HUD ready (2 swapchains, format %d)", int(g_swapchainFormat));
    return true;
}

bool ensure_esp_renderer() {
    if (g_espSwapchain[0] && g_espSwapchain[1] && g_espImgui) return true;
    if (g_graphicsMode == GraphicsMode::Vulkan) return ensure_esp_vk();
    if (g_graphicsMode == GraphicsMode::OpenGLES) return ensure_esp_gl();
    return false;
}

bool render_esp_gl(XrTime time) {
    if (!g_espImgui || !g_espSwapchain[0] || !g_espSwapchain[1]) return false;
    ImGui::SetCurrentContext(g_espImgui);
    auto& io = ImGui::GetIO();
    io.DeltaTime = g_lastEspTime ? std::clamp(float(time - g_lastEspTime) / 1e9f, .001f, .1f) : 1.f / 72;
    g_lastEspTime = time;
    io.DisplaySize = {float(kEspSize), float(kEspSize)};
    io.DisplayFramebufferScale = {1.f, 1.f};
    bool allOk = true;
    for (int eye = 0; eye < 2; ++eye) {
        XrSwapchain sc = g_espSwapchain[eye];
        uint32_t index = 0;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrResult r = xrAcquireSwapchainImage(sc, &acquire, &index);
        if (XR_FAILED(r)) {
            g_error = "ESP GL acquire: " + std::to_string(r);
            allOk = false;
            break;
        }
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = 100000000;
        r = xrWaitSwapchainImage(sc, &wait);
        if (r != XR_SUCCESS) {
            g_error = "ESP GL swapchain wait: " + std::to_string(r);
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        if (index >= g_espGlFrames[eye].size()) {
            g_error = "Invalid ESP GL swapchain index";
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        GLint drawFbo = 0, readFbo = 0, viewport[4];
        GLfloat clear[4];
        GLboolean mask[4];
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, g_espGlFrames[eye][index].framebuffer);
        glViewport(0, 0, kEspSize, kEspSize);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
        draw_esp_eye(eye);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glFlush();
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(drawFbo));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(readFbo));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glClearColor(clear[0], clear[1], clear[2], clear[3]);
        glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if (!xr_ok(xrReleaseSwapchainImage(sc, &release), "ESP GL release")) {
            allOk = false;
            break;
        }
        ++g_espRendered;
    }
    return allOk;
}

bool render_esp_vk(XrTime time) {
    if (!g_espImgui || !g_vkDevice || !g_espSwapchain[0] || !g_espSwapchain[1]) return false;
    ImGui::SetCurrentContext(g_espImgui);
    auto& io = ImGui::GetIO();
    io.DeltaTime = g_lastEspTime ? std::clamp(float(time - g_lastEspTime) / 1e9f, .001f, .1f) : 1.f / 72;
    g_lastEspTime = time;
    io.DisplaySize = {float(kEspSize), float(kEspSize)};
    io.DisplayFramebufferScale = {1.f, 1.f};
    bool allOk = true;
    for (int eye = 0; eye < 2; ++eye) {
        XrSwapchain sc = g_espSwapchain[eye];
        uint32_t index = 0;
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrResult r = xrAcquireSwapchainImage(sc, &ai, &index);
        if (XR_FAILED(r)) {
            g_error = "ESP VK acquire: " + std::to_string(r);
            allOk = false;
            break;
        }
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout = 100000000;
        const XrResult waited = xrWaitSwapchainImage(sc, &wi);
        if (waited != XR_SUCCESS) {
            g_error = "ESP VK swapchain wait: " + std::to_string(waited);
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        if (index >= g_espVkFrames[eye].size()) {
            g_error = "Invalid ESP VK swapchain index";
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        auto& f = g_espVkFrames[eye][index];
        if (f.submitted && !vk_ok(vkWaitForFences(g_vkDevice, 1, &f.fence, VK_TRUE, 1000000000ull), "ESP fence")) {
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        if (!vk_ok(vkResetCommandBuffer(f.cmd, 0), "ESP reset command")) {
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();
        draw_esp_eye(eye);
        ImGui::Render();
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (!vk_ok(vkBeginCommandBuffer(f.cmd, &begin), "ESP begin")) {
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        VkClearValue clear{};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = g_vkRenderPass;
        rp.framebuffer = f.framebuffer;
        rp.renderArea.extent = {kEspSize, kEspSize};
        rp.clearValueCount = 1;
        rp.pClearValues = &clear;
        vkCmdBeginRenderPass(f.cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), f.cmd);
        vkCmdEndRenderPass(f.cmd);
        if (!vk_ok(vkEndCommandBuffer(f.cmd), "ESP end")) {
            f.submitted = false;
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &f.cmd;
        if (!vk_ok(vkResetFences(g_vkDevice, 1, &f.fence), "ESP reset fence")) {
            f.submitted = false;
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        if (!vk_ok(vkQueueSubmit(g_vkQueue, 1, &submit, f.fence), "ESP queue submit")) {
            f.submitted = false;
            XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sc, &rel);
            allOk = false;
            break;
        }
        f.submitted = true;
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if (!xr_ok(xrReleaseSwapchainImage(sc, &release), "ESP VK release")) {
            allOk = false;
            break;
        }
        ++g_espRendered;
    }
    return allOk;
}

bool render_esp_hud(XrTime time) {
    if (!locate_esp_views(time)) return false;
    if (g_graphicsMode == GraphicsMode::Vulkan) return render_esp_vk(time);
    if (g_graphicsMode == GraphicsMode::OpenGLES) return render_esp_gl(time);
    return false;
}

void input_frame(XrTime time) {
    // Mirror the game's action state. Polling is throttled like GILLA's proven
    // overlay, but the states themselves only change after the game syncs.
    const auto now = std::chrono::steady_clock::now();
    const bool poll = g_lastInputPoll.time_since_epoch().count() == 0 ||
                      std::chrono::duration_cast<std::chrono::milliseconds>(now - g_lastInputPoll).count() >= 2;
    if (poll) {
        g_lastInputPoll = now;
        preferred_axis(g_ownLeftStick, g_leftStick, g_input.lx, g_input.ly);
        preferred_axis(g_ownRightStick, g_rightStick, g_input.rx, g_input.ry);
        g_input.lt = preferred_value(g_ownLeftTrigger, g_leftTrigger, false);
        g_input.rt = preferred_value(g_ownRightTrigger, g_rightTrigger, false);
        g_input.lg = preferred_value(g_ownLeftSqueeze, g_leftGripValue, false);
        g_input.rg = preferred_value(g_ownRightSqueeze, g_rightGripValue, false);
        // Raw diagnostics: prove the game's own action handles still receive
        // input alongside the overlay's merged actions.
        g_dbgOwnRt = g_ownRightTrigger.action ? action_value(g_ownRightTrigger, false) : 0.f;
        g_dbgGameRt = g_rightTrigger.action ? action_value(g_rightTrigger, false) : 0.f;
        g_dbgOwnA = g_ownRightA.action && action_value(g_ownRightA, true) > .5f;
        g_dbgGameA = g_rightA.action && action_value(g_rightA, true) > .5f;
        unsigned bits = 0;
        auto bit = [&](Binding& own, Binding& game, unsigned n) {
            if (preferred_value(own, game, true) > .5f) bits |= 1u << n;
        };
        bit(g_ownLeftX, g_leftX, 0);
        bit(g_ownLeftY, g_leftY, 1);
        bit(g_ownRightA, g_rightA, 2);
        bit(g_ownRightB, g_rightB, 3);
        bit(g_ownLeftMenu, g_leftMenu, 4);
        bit(g_ownRightMenu, g_rightMenu, 5);
        if (g_input.lt > .65f) bits |= 1u << 8;
        if (g_input.rt > .65f) bits |= 1u << 9;
        if (g_input.lg > .65f) bits |= 1u << 10;
        if (g_input.rg > .65f) bits |= 1u << 11;
        g_input.buttons = bits;
    }

    // The right-A rising edge is handled in wrappedSyncActions so the press is
    // consumed before the game reads its own actions for the same frame.
    if (pvui::take_close_request()) {
        g_visible = false;
        g_clickArmed = false;
    }

    auto& io = ImGui::GetIO();
    g_poseValid = false;
    g_pointerHit = false;
    if (!g_visible.load()) {
        g_panelAnchorValid = false;  // next open floats in front of where you look
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        io.AddMouseButtonEvent(0, false);
        return;
    }

    XrPosef head{}, hand{}, aim{};
    if (!locate(g_viewSpace, time, head)) return;
    const auto& ui = pvui::settings();
    g_panelWidth = ui.large ? 1.32f : 1.10f;
    if (ui.handDock) {
        // Hand dock follows the left controller by design.
        g_panelAnchorValid = false;
        g_panelPose = head;
        XrSpace handDockSpace = g_ownLeftGripSpace ? g_ownLeftGripSpace : g_leftGripSpace;
        if (locate(handDockSpace, time, hand)) {
            g_panelPose.position = v_add(hand.position, v_rot(head.orientation, {0.0f, 0.12f, -0.10f}));
        }
    } else if (ui.followHead) {
        // Legacy face-locked mode: re-centres on the head every frame.
        g_panelAnchorValid = false;
        g_panelPose = head;
        g_panelPose.position = v_add(head.position, v_rot(head.orientation, {0, -0.065f, -kPanelHeadDistance}));
    } else {
        // Float in place: capture the pose once when the menu opens, then keep
        // it anchored in the LOCAL world space instead of gluing it to the face.
        if (!g_panelAnchorValid) {
            g_panelAnchorPose = head;
            g_panelAnchorPose.position =
                v_add(head.position, v_rot(head.orientation, {0, -0.065f, -kPanelHeadDistance}));
            g_panelAnchorValid = true;
        }
        g_panelPose = g_panelAnchorPose;
    }
    g_poseValid = true;

    float xPixel = -FLT_MAX, yPixel = -FLT_MAX;
    XrSpace aimSpace = g_ownRightAimSpace ? g_ownRightAimSpace :
                       g_ownRightGripSpace ? g_ownRightGripSpace :
                       g_rightAimSpace ? g_rightAimSpace : g_rightGripSpace;
    if (aimSpace && locate(aimSpace, time, aim)) {
        const auto q = g_panelPose.orientation;
        const XrQuaternionf inverse{-q.x, -q.y, -q.z, q.w};
        const auto origin = v_rot(inverse, v_sub(aim.position, g_panelPose.position));
        const auto direction = v_rot(inverse, v_rot(aim.orientation, {0, 0, -1}));
        if (std::fabs(direction.z) > .0001f) {
            const float t = -origin.z / direction.z;
            const float panelH = g_panelWidth * kQuadAspect;
            const float u = (origin.x + t * direction.x) / g_panelWidth + .5f;
            const float v = .5f - (origin.y + t * direction.y) / panelH;
            g_pointerHit = t >= 0 && t <= 8 && u >= 0 && u <= 1 && v >= 0 && v <= 1;
            if (g_pointerHit) {
                xPixel = u * float(kCanvasW);
                yPixel = v * float(kCanvasH);
            }
        }
    }

    // Trigger click with hysteresis.
    if (g_input.rt < .25f) g_clickArmed = true;
    const bool down = g_pointerHit && g_clickArmed && g_input.rt > .65f;
    static bool previousDown = false;
    if (down && !previousDown) {
        ++g_inputClicks;
        g_clickArmed = false;  // require trigger release before another click
    }
    previousDown = down;

    if (std::chrono::steady_clock::now() < g_simUntil) {
        io.AddMousePosEvent(g_simX, g_simY);
        io.AddMouseButtonEvent(0, g_simDown);
    } else {
        io.AddMousePosEvent(xPixel, yPixel);
        io.AddMouseButtonEvent(0, down);
    }

    // Right thumbstick scrolls the mod list while pointing at the menu.
    if (g_pointerHit && g_visible) {
        if (std::fabs(g_input.ry) > .25f) {
            g_scrollAccum += -g_input.ry * 0.22f;
            if (std::fabs(g_scrollAccum) >= 1.f) {
                io.AddMouseWheelEvent(0, g_scrollAccum > 0 ? 1.f : -1.f);
                g_scrollAccum = std::fmod(g_scrollAccum, 1.f);
            }
        } else {
            g_scrollAccum = 0;
        }
    }
}

bool suppress_game_action(const XrActionStateGetInfo* gi) {
    if (!gi || !gi->action || !g_visible.load()) return false;
    // Right trigger: only while the ray is over the menu, so the click edits UI
    // instead of firing a weapon.
    if (g_pointerHit && g_rightTrigger.action && gi->action == g_rightTrigger.action &&
        (gi->subactionPath == g_rightTrigger.hand || gi->subactionPath == XR_NULL_PATH)) {
        return true;
    }
    // Right A is owned by the menu while it is open or held down from opening.
    if (g_rightA.action && gi->action == g_rightA.action &&
        (gi->subactionPath == g_rightA.hand || gi->subactionPath == XR_NULL_PATH)) {
        return g_aOwned || (g_input.buttons & (1u << 2)) != 0;
    }
    // Right stick scrolls the list when the pointer is on the panel.
    if (g_pointerHit && g_rightStick.action && gi->action == g_rightStick.action &&
        (gi->subactionPath == g_rightStick.hand || gi->subactionPath == XR_NULL_PATH)) {
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// OpenXR interception callbacks
// ---------------------------------------------------------------------------
bool reset_game_bindings_locked();
bool bind_instance_locked(XrInstance inst, PFN_xrGetInstanceProcAddr gipa);

XrResult XRAPI_CALL wrappedCreateSession(XrInstance inst, const XrSessionCreateInfo* ci, XrSession* out) {
    {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        if (inst && inst != g_instance) {
            PV_LOG("create session: adopting OpenXR instance %p -> %p", (void*) g_instance, (void*) inst);
            if (g_instance) {
                if (g_session) cleanup();
                else destroy_own_actions_locked();
            } else {
                destroy_own_actions_locked();
            }
            g_session = XR_NULL_HANDLE;
            g_panelAnchorValid = false;
            g_focused = false;
            g_failed = false;
            g_instance = inst;
            reset_game_bindings_locked();
            clear_own_action_fields();
        }
    }
    XrResult result = xrCreateSession(inst, ci, out);
    if (XR_FAILED(result)) return result;
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    g_session = *out;
    g_failed = false;
    g_graphicsMode = GraphicsMode::None;
    XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
    if (XR_SUCCEEDED(xrGetSystemProperties(inst, ci->systemId, &properties)))
        g_maxLayers = properties.graphicsProperties.maxLayerCount;
    for (auto next = reinterpret_cast<const XrBaseInStructure*>(ci->next); next; next = next->next) {
        if (next->type == XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR) {
            auto binding = reinterpret_cast<const XrGraphicsBindingVulkanKHR*>(next);
            g_vkInstance = binding->instance;
            g_vkPhysical = binding->physicalDevice;
            g_vkDevice = binding->device;
            g_vkQueueFamily = binding->queueFamilyIndex;
            g_vkQueueIndex = binding->queueIndex;
            vkGetDeviceQueue(g_vkDevice, g_vkQueueFamily, g_vkQueueIndex, &g_vkQueue);
            g_graphicsMode = GraphicsMode::Vulkan;
            g_error = "Waiting for Vulkan frames";
            PV_LOG("session bound: Vulkan queue family %u index %u", g_vkQueueFamily, g_vkQueueIndex);
            return result;
        }
        if (next->type == XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR) {
            auto binding = reinterpret_cast<const XrGraphicsBindingOpenGLESAndroidKHR*>(next);
            g_eglDisplay = binding->display;
            g_eglContext = binding->context;
            g_graphicsMode = GraphicsMode::OpenGLES;
            g_error = "Waiting for OpenGL ES frames";
            PV_LOG("session bound: OpenGL ES");
            return result;
        }
    }
    g_error = "Unsupported OpenXR graphics binding";
    g_failed = true;
    PV_ERR("%s", g_error.c_str());
    return result;
}

XrResult XRAPI_CALL wrappedDestroySession(XrSession s) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (s == g_session) {
        cleanup();
        g_session = XR_NULL_HANDLE;
        g_focused = false;
    }
    return xrDestroySession(s);
}

XrResult XRAPI_CALL wrappedDestroyInstance(XrInstance inst) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    PV_LOG("destroying OpenXR instance %p (bound=%p)", (void*) inst, (void*) g_instance);
    if (inst == g_instance) {
        if (g_session) cleanup();
        destroy_own_actions_locked();
        g_session = XR_NULL_HANDLE;
        g_instance = XR_NULL_HANDLE;
        g_focused = false;
        g_panelAnchorValid = false;
    }
    return xrDestroyInstance(inst);
}

XrResult XRAPI_CALL wrappedPollEvent(XrInstance inst, XrEventDataBuffer* event) {
    XrResult r = xrPollEvent(inst, event);
    if (r == XR_SUCCESS && event->type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
        auto state = reinterpret_cast<XrEventDataSessionStateChanged*>(event);
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        if (state->session == g_session) {
            g_focused = state->state == XR_SESSION_STATE_FOCUSED;
            if (!g_focused) g_pointerHit = false;
        }
    }
    return r;
}

XrResult XRAPI_CALL wrappedCreateAction(XrActionSet set, const XrActionCreateInfo* ci, XrAction* out) {
    XrResult r = xrCreateAction(set, ci, out);
    if (XR_SUCCEEDED(r)) {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        auto& paths = g_actionPaths[*out];
        if (ci->countSubactionPaths) paths.assign(ci->subactionPaths, ci->subactionPaths + ci->countSubactionPaths);
    }
    return r;
}

Binding binding_for(XrAction action, XrPath hand) {
    auto found = g_actionPaths.find(action);
    if (found != g_actionPaths.end() && found->second.empty()) hand = XR_NULL_PATH;
    return {action, hand};
}

XrResult XRAPI_CALL wrappedSuggestInteractionProfileBindings(
        XrInstance inst, const XrInteractionProfileSuggestedBinding* bindings) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (!bindings || !bindings->suggestedBindings || !bindings->countSuggestedBindings) {
        return xrSuggestInteractionProfileBindings(inst, bindings);
    }
    XrResult r = XR_SUCCESS;
    // OpenXR spec: calling xrSuggestInteractionProfileBindings again for the
    // same interaction profile REPLACES all previous suggestions, even those
    // belonging to another action set. So never suggest our own actions in a
    // separate call. Instead append them to the game's suggestion for the
    // Touch profiles in the very same call, keeping the game's bindings intact.
    const bool mergeOwn =
        g_instance == inst && ensure_own_actions_locked() && !g_ownBindings.empty() &&
        bindings->interactionProfile &&
        (bindings->interactionProfile == g_touchProfilePath ||
         bindings->interactionProfile == g_touchPlusProfilePath);
    if (mergeOwn) {
        std::vector<XrActionSuggestedBinding> merged;
        merged.reserve(size_t(bindings->countSuggestedBindings) + g_ownBindings.size());
        for (uint32_t i = 0; i < bindings->countSuggestedBindings; ++i) {
            merged.push_back({bindings->suggestedBindings[i].action, bindings->suggestedBindings[i].binding});
        }
        for (const auto& ob : g_ownBindings) merged.push_back({ob.first, ob.second});
        XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        sb.interactionProfile = bindings->interactionProfile;
        sb.countSuggestedBindings = uint32_t(merged.size());
        sb.suggestedBindings = merged.data();
        r = xrSuggestInteractionProfileBindings(inst, &sb);
        if (XR_SUCCEEDED(r)) {
            if (!g_ownBindingsMerged) {
                g_ownBindingsMerged = true;
                PV_LOG("suggested profile merged: game=%u + own=%zu", bindings->countSuggestedBindings,
                       g_ownBindings.size());
            }
        } else {
            // Merged call failed: restore the game's exact suggestion so its
            // controller bindings are never lost.
            PV_LOG("merged profile suggestion failed: %d; restoring game bindings", int(r));
            r = xrSuggestInteractionProfileBindings(inst, bindings);
        }
    } else {
        r = xrSuggestInteractionProfileBindings(inst, bindings);
    }
    for (uint32_t i = 0; i < bindings->countSuggestedBindings; i++) {
        char path[XR_MAX_PATH_LENGTH]{};
        uint32_t len = 0;
        auto& b = bindings->suggestedBindings[i];
        if (XR_FAILED(xrPathToString(inst, b.binding, sizeof(path), &len, path))) continue;
        const XrPath handPath = std::strncmp(path, "/user/hand/left/", 16) == 0 ? g_leftPath :
                                std::strncmp(path, "/user/hand/right/", 17) == 0 ? g_rightPath : XR_NULL_PATH;
        if (!std::strcmp(path, "/user/hand/left/input/grip/pose")) g_leftGrip = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/aim/pose")) g_leftAim = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/grip/pose")) g_rightGrip = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/aim/pose")) g_rightAim = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/trigger/value")) g_rightTrigger = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/trigger/value")) g_leftTrigger = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/squeeze/value")) g_leftGripValue = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/squeeze/value")) g_rightGripValue = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/x/click")) g_leftX = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/y/click")) g_leftY = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/a/click")) g_rightA = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/b/click")) g_rightB = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/menu/click")) g_leftMenu = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/menu/click")) g_rightMenu = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/left/input/thumbstick")) g_leftStick = binding_for(b.action, handPath);
        else if (!std::strcmp(path, "/user/hand/right/input/thumbstick")) g_rightStick = binding_for(b.action, handPath);
    }
    return r;
}

void capture_game_space(XrAction action, XrPath subactionPath, XrSpace space) {
    if (!action || !space || is_own_action(action)) return;
    auto matches = [&](const Binding& b) { return b.action && action == b.action; };
    const bool gripAction = matches(g_leftGrip) || matches(g_rightGrip);
    const bool aimAction = matches(g_leftAim) || matches(g_rightAim);
    if (!gripAction && !aimAction) return;
    int side = 0;
    if (subactionPath == g_leftPath) side = -1;
    else if (subactionPath == g_rightPath) side = 1;
    else {
        auto it = g_actionPaths.find(action);
        if (it != g_actionPaths.end() && it->second.size() == 1) {
            if (it->second[0] == g_leftPath) side = -1;
            else if (it->second[0] == g_rightPath) side = 1;
        }
        if (side == 0) {
            const bool left = matches(g_leftGrip) || matches(g_leftAim);
            const bool right = matches(g_rightGrip) || matches(g_rightAim);
            if (left && !right) side = -1;
            else if (right && !left) side = 1;
        }
    }
    if (side == 0) {
        PV_LOG("game pose space action=%p has ambiguous hand; relying on own actions", (void*) action);
        return;
    }
    if (side < 0) {
        if (gripAction) g_leftGripSpace = space;
        if (aimAction) g_leftAimSpace = space;
    } else {
        if (gripAction) g_rightGripSpace = space;
        if (aimAction) g_rightAimSpace = space;
    }
    PV_LOG("captured game pose space hand=%s action=%p", side < 0 ? "L" : "R", (void*) action);
}

XrResult XRAPI_CALL wrappedCreateActionSpace(XrSession s, const XrActionSpaceCreateInfo* ci, XrSpace* out) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    XrResult r = xrCreateActionSpace(s, ci, out);
    if (XR_SUCCEEDED(r) && s == g_session && ci && out) {
        // Always resolve the hand from subactionPath first. Games may share a
        // single pose action between both hands, so matching on action alone
        // would overwrite the left space and leave the right space unset.
        capture_game_space(ci->action, ci->subactionPath, *out);
    }
    return r;
}

XrResult XRAPI_CALL wrappedAttachSessionActionSets(XrSession s, const XrSessionActionSetsAttachInfo* info) {
    std::vector<XrActionSet> sets;
    XrSessionActionSetsAttachInfo copy{};
    const XrSessionActionSetsAttachInfo* use = info;
    bool merged = false;
    {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        if (info && s == g_session && ensure_own_actions_locked()) {
            if (info->countActionSets && info->actionSets)
                sets.assign(info->actionSets, info->actionSets + info->countActionSets);
            if (std::find(sets.begin(), sets.end(), g_ownSet) == sets.end()) sets.push_back(g_ownSet);
            copy = *info;
            copy.countActionSets = uint32_t(sets.size());
            copy.actionSets = sets.data();
            use = &copy;
            merged = true;
        }
    }
    const XrResult r = xrAttachSessionActionSets(s, use);
    if (s == g_session) {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        if (merged && XR_SUCCEEDED(r) && g_ownSet) {
            g_ownAttached = true;
            PV_LOG("own action set attached (%u total action sets)", copy.countActionSets);
        } else if (merged && XR_FAILED(r)) {
            PV_LOG("attach session action sets failed: %d", int(r));
        }
    }
    return r;
}

void process_a_edge_locked(bool aDown) {
    if (aDown) {
        if (!g_aOwned) {
            g_aOwned = true;
            const bool next = !g_visible.load();
            g_visible = next;
            g_clickArmed = false;
            ++g_toggleCount;
            if (next) g_error.clear();
            PV_LOG("menu %s (A pressed, toggles=%u)", next ? "OPEN" : "CLOSED", g_toggleCount);
        }
    } else {
        g_aOwned = false;
    }
}

XrResult XRAPI_CALL wrappedSyncActions(XrSession s, const XrActionsSyncInfo* info) {
    std::vector<XrActiveActionSet> active;
    XrActionsSyncInfo copy{};
    const XrActionsSyncInfo* use = info;
    if (info && s == g_session) {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        if (g_ownSet && g_ownAttached) {
            if (info->countActiveActionSets && info->activeActionSets)
                active.assign(info->activeActionSets, info->activeActionSets + info->countActiveActionSets);
            bool present = false;
            for (const auto& entry : active) {
                if (entry.actionSet == g_ownSet) {
                    present = true;
                    break;
                }
            }
            if (!present) active.push_back({g_ownSet, XR_NULL_PATH});
            copy = *info;
            copy.countActiveActionSets = uint32_t(active.size());
            copy.activeActionSets = active.data();
            use = &copy;
        }
    }
    XrResult r = xrSyncActions(s, use);
    if (XR_SUCCEEDED(r) && s == g_session) {
        std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
        // Prefer the overlay's own right-A action; fall back to the game's
        // mirrored action when the own action set is inactive/unavailable.
        const bool aDown = preferred_value(g_ownRightA, g_rightA, true) > .5f;
        if (aDown) g_input.buttons |= 1u << 2;
        else g_input.buttons &= ~(1u << 2);
        process_a_edge_locked(aDown);
    }
    return r;
}

XrResult XRAPI_CALL wrappedGetActionStateFloat(XrSession s, const XrActionStateGetInfo* gi, XrActionStateFloat* state) {
    XrResult r = xrGetActionStateFloat(s, gi, state);
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (XR_SUCCEEDED(r) && s == g_session && suppress_game_action(gi)) {
        state->currentState = 0;
        state->changedSinceLastSync = XR_FALSE;
    }
    return r;
}

XrResult XRAPI_CALL wrappedGetActionStateBoolean(XrSession s, const XrActionStateGetInfo* gi, XrActionStateBoolean* state) {
    XrResult r = xrGetActionStateBoolean(s, gi, state);
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (XR_SUCCEEDED(r) && s == g_session && suppress_game_action(gi)) {
        state->currentState = XR_FALSE;
        state->changedSinceLastSync = XR_FALSE;
    }
    return r;
}

XrResult XRAPI_CALL wrappedGetActionStateVector2f(XrSession s, const XrActionStateGetInfo* gi, XrActionStateVector2f* state) {
    XrResult r = xrGetActionStateVector2f(s, gi, state);
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (XR_SUCCEEDED(r) && s == g_session && suppress_game_action(gi)) {
        state->currentState.x = 0;
        state->currentState.y = 0;
        state->changedSinceLastSync = XR_FALSE;
    }
    return r;
}

XrResult XRAPI_CALL wrappedEndFrame(XrSession s, const XrFrameEndInfo* info) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    std::lock_guard<std::recursive_mutex> queueLock(g_queueMutex);
    ++g_frames;
    if (s != g_session || g_graphicsMode == GraphicsMode::None) return xrEndFrame(s, info);
    if (!g_enabled) {
        if (g_imgui || g_localSpace) cleanup();
        return xrEndFrame(s, info);
    }

    // Drive SDK features every frame even while the menu is closed. Feed the
    // latest controller sample first so Fly Mode sees HMD/thumbstick input and
    // drops to a hover while the menu is open.
    pvsdk::set_controller_input(g_input.lx, g_input.ly, g_input.rx, g_input.ry, g_visible.load());
    pvsdk::tick();
    const bool menuVisible = g_visible.load();
    const bool espActive = pvsdk::esp_active();
    if (!espActive) {
        g_espFailed = false;
        g_espViewsTime = 0;
        g_espEyeCount = 0;
    }

    const size_t layerCap = std::min<size_t>(size_t(g_maxLayers), 66);
    if (g_failed || !g_focused || !info->layerCount || info->layerCount + 2 > layerCap)
        return xrEndFrame(s, info);
    if (g_graphicsMode == GraphicsMode::Vulkan && (!g_vkDevice || !g_vkQueue)) {
        g_error = "Waiting for Vulkan device/queue";
        return xrEndFrame(s, info);
    }
    if (g_graphicsMode == GraphicsMode::OpenGLES && eglGetCurrentContext() != g_eglContext) {
        g_error = "Waiting for GLES rendering context";
        return xrEndFrame(s, info);
    }
    if (!make_spaces()) return xrEndFrame(s, info);
    if (!g_imgui) {
        const bool ok = g_graphicsMode == GraphicsMode::Vulkan ? create_renderer_vk() : create_renderer_gl();
        if (!ok) {
            g_failed = true;
            cleanup();
            return xrEndFrame(s, info);
        }
    }

    ImGui::SetCurrentContext(g_imgui);
    input_frame(info->displayTime);

    // ESP: two per-eye transparent swapchains rendered with the live OpenXR eye
    // poses/FOVs and submitted as eye-specific quads. Rendering every display
    // frame keeps markers locked to world-space targets during head motion.
    bool espLayerReady = false;
    if (espActive && !g_espFailed) {
        if (!ensure_esp_renderer()) {
            g_espFailed = true;
            PV_ERR("ESP HUD init failed: %s", g_error.c_str());
        } else if (locate_esp_views(info->displayTime)) {
            const bool espDue = g_lastEspRenderedTime != info->displayTime || g_espRendered.load() == 0;
            if (espDue) {
                const auto begin = std::chrono::steady_clock::now();
                const bool okay = render_esp_hud(info->displayTime);
                const float elapsed =
                        std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begin).count();
                g_espRenderMs = g_espRenderMs == 0 ? elapsed : g_espRenderMs * .95f + elapsed * .05f;
                if (okay) g_lastEspRenderedTime = info->displayTime;
            }
            espLayerReady = g_espRendered.load() >= 2 && g_espEyeCount == 2;
        }
    }

    bool menuLayerReady = false;
    if (menuVisible && g_poseValid) {
        const bool due = !g_lastRenderedTime || info->displayTime - g_lastRenderedTime >= 25000000;
        if (due || g_rendered.load() == 0) {
            const auto begin = std::chrono::steady_clock::now();
            const bool okay = g_graphicsMode == GraphicsMode::Vulkan ? render_vk(info->displayTime)
                                                                     : render_gl(info->displayTime);
            const float elapsed =
                    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begin).count();
            g_renderMs = g_renderMs == 0 ? elapsed : g_renderMs * .95f + elapsed * .05f;
            if (okay) g_lastRenderedTime = info->displayTime;
            // A transient swapchain timeout is retried on the next frame; rendering
            // failures keep the UI usable instead of permanently latching "failed".
        }
        menuLayerReady = g_rendered.load() > 0;
    }
    if (!menuLayerReady && !espLayerReady) return xrEndFrame(s, info);

    const size_t maxLayers = layerCap;
    const XrCompositionLayerBaseHeader* layers[68];
    size_t count = info->layerCount;
    std::copy_n(info->layers, info->layerCount, layers);

    XrCompositionLayerQuad espQuads[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
    int espQueued = 0;
    if (espLayerReady && count + 2 <= maxLayers && g_espEyeCount == 2) {
        for (int e = 0; e < 2; ++e) {
            const EspEyeFrame& E = g_espEyes[e];
            if (!E.valid) continue;
            const float d = kEspQuadDistance;
            const float w = d * (E.tanR - E.tanL);
            const float h = d * (E.tanU - E.tanD);
            const float cx = d * (E.tanL + E.tanR) * 0.5f;
            const float cy = d * (E.tanD + E.tanU) * 0.5f;
            XrCompositionLayerQuad& q = espQuads[e];
            q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            q.space = g_localSpace;
            q.eyeVisibility = e == 0 ? XR_EYE_VISIBILITY_LEFT : XR_EYE_VISIBILITY_RIGHT;
            q.subImage.swapchain = g_espSwapchain[e];
            q.subImage.imageRect = {{0, 0}, {int32_t(kEspSize), int32_t(kEspSize)}};
            q.subImage.imageArrayIndex = 0;
            q.pose = E.pose;
            q.pose.position = v_add(E.pose.position, v_rot(E.pose.orientation, {cx, cy, -d}));
            q.size = {w, h};
            layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&q);
            ++espQueued;
        }
    }

    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    bool menuQueued = false;
    if (menuLayerReady && count < maxLayers) {
        quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        quad.space = g_localSpace;
        quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        quad.subImage.swapchain = g_swapchain;
        quad.subImage.imageRect = {{0, 0}, {int32_t(kCanvasW), int32_t(kCanvasH)}};
        quad.pose = g_panelPose;
        quad.size = {g_panelWidth, g_panelWidth * kQuadAspect};
        layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
        menuQueued = true;
    }
    if (count == info->layerCount) return xrEndFrame(s, info);

    XrFrameEndInfo copy = *info;
    copy.layerCount = uint32_t(count);
    copy.layers = layers;
    const XrResult endResult = xrEndFrame(s, &copy);
    if (XR_SUCCEEDED(endResult)) {
        if (menuQueued) ++g_layersInjected;
        if (espQueued > 0) g_espLayersInjected += unsigned(espQueued);
    }
    return endResult;
}

VkResult VKAPI_CALL wrappedVkSubmit(VkQueue q, uint32_t count, const VkSubmitInfo* info, VkFence f) {
    std::lock_guard<std::recursive_mutex> lock(g_queueMutex);
    ++g_queueSubmits;
    return g_realQueueSubmit(q, count, info, f);
}

VkResult VKAPI_CALL wrappedVkSubmit2(VkQueue q, uint32_t count, const VkSubmitInfo2* info, VkFence f) {
    std::lock_guard<std::recursive_mutex> lock(g_queueMutex);
    ++g_queueSubmits;
    return g_realQueueSubmit2(q, count, info, f);
}

VkResult VKAPI_CALL wrappedVkWaitIdle(VkQueue q) {
    std::lock_guard<std::recursive_mutex> lock(g_queueMutex);
    return g_realQueueWaitIdle(q);
}

VkResult VKAPI_CALL wrappedVkBindSparse(VkQueue q, uint32_t count, const VkBindSparseInfo* info, VkFence f) {
    std::lock_guard<std::recursive_mutex> lock(g_queueMutex);
    return g_realQueueBindSparse(q, count, info, f);
}

VkResult VKAPI_CALL wrappedVkPresent(VkQueue q, const VkPresentInfoKHR* info) {
    std::lock_guard<std::recursive_mutex> lock(g_queueMutex);
    return g_realQueuePresent(q, info);
}

bool reset_game_bindings_locked() {
    g_actionPaths.clear();
    g_leftGrip = g_leftAim = g_rightGrip = g_rightAim = {};
    g_leftTrigger = g_rightTrigger = g_leftGripValue = g_rightGripValue = {};
    g_leftX = g_leftY = g_rightA = g_rightB = g_leftMenu = g_rightMenu = {};
    g_leftStick = g_rightStick = {};
    g_leftPath = g_rightPath = 0;
    return true;
}

bool bind_instance_locked(XrInstance inst, PFN_xrGetInstanceProcAddr gipa) {
    if (!inst || !gipa) return false;
    if (g_instance == inst) {
        g_gipa = gipa;
        return xrCreateSession && xrEndFrame;
    }
    if (g_instance) {
        if (g_session) cleanup();
        else destroy_own_actions_locked();
        g_session = XR_NULL_HANDLE;
        g_focused = false;
        g_failed = false;
    }
    g_instance = inst;
    g_gipa = gipa;
    g_panelAnchorValid = false;
    reset_game_bindings_locked();
    clear_own_action_fields();
#define PV_LOAD_XR(n) \
    if (XR_FAILED(gipa(inst, "xr" #n, reinterpret_cast<PFN_xrVoidFunction*>(&xr##n)))) { \
        g_error = "Missing xr" #n; \
        PV_ERR("%s for instance %p", g_error.c_str(), (void*) inst); \
        g_instance = XR_NULL_HANDLE; \
        return false; \
    }
    PV_XR_FUNCTIONS(PV_LOAD_XR)
#undef PV_LOAD_XR
    // Optional per-eye view locator for world-space ESP projection.
    xrLocateViews = nullptr;
    if (XR_FAILED(gipa(inst, "xrLocateViews", reinterpret_cast<PFN_xrVoidFunction*>(&xrLocateViews))))
        xrLocateViews = nullptr;
    xrStringToPath(inst, "/user/hand/left", &g_leftPath);
    xrStringToPath(inst, "/user/hand/right", &g_rightPath);
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Exported API consumed by frida/pavlov_spawn.js
// ---------------------------------------------------------------------------
PV_API int pv_bind(XrInstance inst, PFN_xrGetInstanceProcAddr gipa) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (!inst || !gipa) return 0;
    if (g_instance == inst && xrCreateSession && xrEndFrame) {
        g_gipa = gipa;
        return 1;
    }
    if (!bind_instance_locked(inst, gipa)) return 0;
    pvsdk::init();
    PV_LOG("bound OpenXR instance %p (gipa=%p)", (void*) inst, (void*) gipa);
    return 1;
}

PV_API void* pv_xr_wrapper(const char* name) {
    if (!name) return nullptr;
#define PV_WRAP(n) if (!std::strcmp(name, "xr" #n)) return reinterpret_cast<void*>(wrapped##n);
    PV_WRAP(CreateSession)
    PV_WRAP(DestroySession)
    PV_WRAP(DestroyInstance)
    PV_WRAP(EndFrame)
    PV_WRAP(PollEvent)
    PV_WRAP(SuggestInteractionProfileBindings)
    PV_WRAP(CreateAction)
    PV_WRAP(GetActionStateFloat)
    PV_WRAP(GetActionStateBoolean)
    PV_WRAP(GetActionStateVector2f)
    PV_WRAP(AttachSessionActionSets)
    PV_WRAP(SyncActions)
    PV_WRAP(CreateActionSpace)
#undef PV_WRAP
    return nullptr;
}

PV_API void* pv_vk_wrapper(const char* name, void* original) {
    if (!name) return nullptr;
#define PV_WRAP_VK(n, member) \
    if (!std::strcmp(name, "vkQueue" #n)) { \
        if (original && !member) member = reinterpret_cast<decltype(member)>(original); \
        return reinterpret_cast<void*>(wrappedVk##n); \
    }
    PV_WRAP_VK(Submit, g_realQueueSubmit)
    PV_WRAP_VK(Submit2, g_realQueueSubmit2)
    PV_WRAP_VK(WaitIdle, g_realQueueWaitIdle)
    PV_WRAP_VK(BindSparse, g_realQueueBindSparse)
#undef PV_WRAP_VK
    if (!std::strcmp(name, "vkQueueSubmit2KHR")) {
        if (original && !g_realQueueSubmit2) g_realQueueSubmit2 = reinterpret_cast<PFN_vkQueueSubmit2>(original);
        return reinterpret_cast<void*>(wrappedVkSubmit2);
    }
    if (!std::strcmp(name, "vkQueuePresentKHR")) {
        if (original && !g_realQueuePresent) g_realQueuePresent = reinterpret_cast<PFN_vkQueuePresentKHR>(original);
        return reinterpret_cast<void*>(wrappedVkPresent);
    }
    return nullptr;
}

PV_API void pv_stop() {
    g_enabled = false;
    g_visible = false;
}

PV_API void pv_show(int value) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    g_visible = value != 0;
    g_clickArmed = false;
    if (!value) g_aOwned = true;  // ignore A hold until released
}

PV_API void pv_toggle() {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    g_visible = !g_visible.load();
    g_clickArmed = false;
}

PV_API int pv_visible() { return g_visible.load() ? 1 : 0; }

PV_API int pv_click_point(int x, int y, int down) {
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    if (!g_imgui) return 0;
    g_simX = float(x);
    g_simY = float(y);
    g_simDown = down != 0;
    // Keep the synthetic pointer pinned at the click point while held and for a
    // short release tail so ImGui observes the button-up while still hovering.
    g_simUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(g_simDown ? 5000 : 500);
    return 1;
}

PV_API const char* pv_debug() {
    static thread_local char text[2048];
    std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    std::snprintf(text, sizeof(text),
                  "mode=%s session=%d focus=%d backend=%d visible=%d pose=%d hit=%d rendered=%u clicks=%u "
                  "toggles=%u frames=%u queueSubmits=%u cpu_ms=%.2f layers=%u maxLayers=%u panel=%.2f "
                  "input=%.2f,%.2f,%.2f,%.2f rt=%.2f buttons=0x%x aOwned=%d gameA=%d ownA=%d gameRt=%.2f ownRt=%.2f "
                  "glctx=%d esp=%d espN=%d espEyes=%d espRendered=%u espLayers=%u espMs=%.2f error=%s sdk=%s",
                  g_graphicsMode == GraphicsMode::Vulkan ? "vk" : g_graphicsMode == GraphicsMode::OpenGLES ? "gles" : "pending",
                  g_session != XR_NULL_HANDLE, g_focused, g_backend, g_visible.load(), g_poseValid, g_pointerHit,
                  g_rendered.load(), g_inputClicks, g_toggleCount, g_frames, g_queueSubmits.load(), g_renderMs,
                  g_layersInjected.load(), g_maxLayers, g_panelWidth, g_input.lx, g_input.ly, g_input.rx, g_input.ry, g_input.rt, g_input.buttons,
                  g_aOwned, g_dbgGameA ? 1 : 0, g_dbgOwnA ? 1 : 0, g_dbgGameRt, g_dbgOwnRt,
                  (int) (eglGetCurrentContext() == g_eglContext), pvsdk::esp_active() ? 1 : 0, pvsdk::esp_count(),
                  g_espEyeCount, g_espRendered.load(), g_espLayersInjected.load(), g_espRenderMs, g_error.c_str(),
                  pvsdk::status());
    return text;
}

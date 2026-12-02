#pragma once
#include "gpu.hpp"
#include "hud.hpp"
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D12
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <string>
#include <utility>
#include <vector>

namespace xi12::vrhost {
class Xr {
public:
    ~Xr();
    void initialize(float scale);
    void create_session(Gpu &);
    bool poll();
    bool running() const { return running_; }
    // Asks the runtime to end the running session: it stops it (poll ends it), then poll answers false.
    bool leave() { return XR_SUCCEEDED(xrRequestExitSession(session_)); }
    void begin();
    bool locate(vr::HostState &);
    bool recenter();
    // The controllers move the panels (and work the chat and Controls panels); elsewhere they are the game's gamepad, as
    // their mapping says (controls.hpp; `controls_folder`/vr-controls-<kind>.txt).
    vr::Pad input(Hud &, Layout &, const vr::HostState &);
    bool take_recenter() { return std::exchange(recenter_, false); }   // a control asked to recenter
    std::wstring controls_folder;
    // `visible`: there is a game picture. `alone`: the HUD shows without one too (a check of the headset path).
    // `eyes` (an array of two) is shown from `poses`: the frame's own, or the ones spacewarp moved it to.
    void end(Gpu &, bool visible, ID3D12Resource *eyes, const vr::Eye (&poses)[2], Hud *, const Layout &, bool alone);
    bool should_render() const { return frame_.shouldRender; }
    LUID adapter{};
    D3D_FEATURE_LEVEL minimum = D3D_FEATURE_LEVEL_11_0;
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    float ui_distance = 1.5f, ui_width_degrees = 70, ui_down_degrees = 10;
    bool show_ui = true;
    unsigned most_layers = 0;
    XrTime display_time() const { return frame_.predictedDisplayTime; }
private:
    void make_space(const XrPosef &);
    void make_ui(Gpu &, ID3D12Resource *);
    // A picture of ours as its own swapchain: a HUD panel, a controller's ray, the dot it ends in.
    struct Picture {
        XrSwapchain chain = XR_NULL_HANDLE;
        std::vector<XrSwapchainImageD3D12KHR> images;
        ComPtr<ID3D12Resource> upload[3];
        uint32_t width = 0, height = 0;
        unsigned serial = 0;
    };
    void make_picture(Gpu &, Picture &, uint32_t across, uint32_t down);
    void fill(ID3D12GraphicsCommandList *, Picture &, const std::vector<uint32_t> &bgra);
    void make_input();
    void add_quad(const Picture &, const Place &, float across, float down, float used, float distance);
    Picture panels_[panel_count], ray_, dot_;
    struct Quad { XrCompositionLayerQuad layer; float distance; };
    std::vector<Quad> quads_;
    std::vector<XrSwapchain> filled_;
    uint32_t layer_limit_ = 16;
    XrActionSet actions_ = XR_NULL_HANDLE;
    void find_controllers(bool say);
    void use_controls(int profile);
    // One action a physical control (each hand's own): its meaning is the mapping's.
    XrAction aim_ = XR_NULL_HANDLE, grip_ = XR_NULL_HANDLE, trigger_ = XR_NULL_HANDLE, squeeze_ = XR_NULL_HANDLE, lower_ = XR_NULL_HANDLE,
        upper_ = XR_NULL_HANDLE, menu_ = XR_NULL_HANDLE, stick_ = XR_NULL_HANDLE, stick_click_ = XR_NULL_HANDLE, pad_ = XR_NULL_HANDLE,
        pad_click_ = XR_NULL_HANDLE;
    XrPath sides_[2]{};
    XrSpace aim_space_[2]{}, grip_space_[2]{};
    Hand hands_[2];
    Controls controls_;
    unsigned controls_shown_ = 0;
    float find_after_ = 1;
    bool pad_down_[2]{}, recenter_ = false, hint_seen_ = true;   // seen: the Controls panel was opened with this kind of controller
    std::string hint_;
    int carried_[2] = {-1, -1};
    float still_[2]{};
    Vec was_[2], head_;
    XrTime last_input_ = 0;
    XrInstance instance_ = XR_NULL_HANDLE;
    XrSystemId system_ = XR_NULL_SYSTEM_ID;
    XrSession session_ = XR_NULL_HANDLE;
    XrSpace local_ = XR_NULL_HANDLE, view_ = XR_NULL_HANDLE, app_ = XR_NULL_HANDLE;
    XrSwapchain chain_ = XR_NULL_HANDLE, ui_chain_ = XR_NULL_HANDLE;
    DXGI_FORMAT swapchain_format_ = DXGI_FORMAT_UNKNOWN;
    std::vector<XrSwapchainImageD3D12KHR> images_, ui_images_;
    uint32_t ui_width_ = 0, ui_height_ = 0;
    bool running_ = false;
    XrFrameState frame_{XR_TYPE_FRAME_STATE};
    std::array<Command, 3> commands_;
    unsigned command_ = 0;
};
}

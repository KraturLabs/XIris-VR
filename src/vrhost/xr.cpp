#include "xr.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace xi12::vrhost {
static void xr_check(XrResult result, const char *operation) {
    if (XR_FAILED(result)) { char message[192]; sprintf_s(message, "%s failed: OpenXR %d", operation, result); throw std::runtime_error(message); }
}
Xr::~Xr() {
    for (auto &p : panels_) if (p.chain) xrDestroySwapchain(p.chain);
    for (auto *p : {&ray_, &dot_}) if (p->chain) xrDestroySwapchain(p->chain);
    for (auto space : {aim_space_[0], aim_space_[1], grip_space_[0], grip_space_[1]}) if (space) xrDestroySpace(space);
    if (actions_) xrDestroyActionSet(actions_);
    if (ui_chain_) xrDestroySwapchain(ui_chain_);
    if (chain_) xrDestroySwapchain(chain_);
    if (app_) xrDestroySpace(app_);
    if (view_) xrDestroySpace(view_);
    if (local_) xrDestroySpace(local_);
    if (session_) xrDestroySession(session_);
    if (instance_) xrDestroyInstance(instance_);
}
void Xr::initialize(float scale) {
    const char *extensions[] = {XR_KHR_D3D12_ENABLE_EXTENSION_NAME};
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(info.applicationInfo.applicationName, "XIris VR");
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    info.enabledExtensionCount = 1; info.enabledExtensionNames = extensions;
    xr_check(xrCreateInstance(&info, &instance_), "xrCreateInstance D3D12");
    XrSystemGetInfo system{XR_TYPE_SYSTEM_GET_INFO}; system.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    xr_check(xrGetSystem(instance_, &system, &system_), "xrGetSystem");
    XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
    if (XR_SUCCEEDED(xrGetSystemProperties(instance_, system_, &properties))) layer_limit_ = properties.graphicsProperties.maxLayerCount;
    std::printf("OpenXR system %s, up to %u layers\n", properties.systemName, layer_limit_);
    PFN_xrGetD3D12GraphicsRequirementsKHR requirements = nullptr;
    xr_check(xrGetInstanceProcAddr(instance_, "xrGetD3D12GraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction *>(&requirements)), "D3D12 graphics requirements function");
    XrGraphicsRequirementsD3D12KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    xr_check(requirements(instance_, system_, &req), "D3D12 graphics requirements"); adapter = req.adapterLuid; minimum = req.minFeatureLevel;
    XrViewConfigurationView views[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    uint32_t count = 0;
    xr_check(xrEnumerateViewConfigurationViews(instance_, system_, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &count, views), "stereo view configuration");
    if (count != 2) throw std::runtime_error("OpenXR runtime did not provide two stereo views");
    for (const auto &v : views) {
        width = std::max(width, std::min(v.maxImageRectWidth, static_cast<uint32_t>(std::max(1.f, v.recommendedImageRectWidth * scale))));
        height = std::max(height, std::min(v.maxImageRectHeight, static_cast<uint32_t>(std::max(1.f, v.recommendedImageRectHeight * scale))));
    }
}
void Xr::create_session(Gpu &gpu) {
    XrGraphicsBindingD3D12KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR}; binding.device = gpu.device(); binding.queue = gpu.queue();
    XrSessionCreateInfo info{XR_TYPE_SESSION_CREATE_INFO}; info.next = &binding; info.systemId = system_;
    xr_check(xrCreateSession(instance_, &info, &session_), "xrCreateSession D3D12");
    XrReferenceSpaceCreateInfo reference{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; reference.poseInReferenceSpace.orientation.w = 1;
    reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    xr_check(xrCreateReferenceSpace(session_, &reference, &local_), "local reference space");
    reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    xr_check(xrCreateReferenceSpace(session_, &reference, &view_), "view reference space");
    XrPosef identity{}; identity.orientation.w = 1; make_space(identity);
    make_input();
    uint32_t count = 0; xr_check(xrEnumerateSwapchainFormats(session_, 0, &count, nullptr), "swapchain formats");
    std::vector<int64_t> formats(count); xr_check(xrEnumerateSwapchainFormats(session_, count, &count, formats.data()), "swapchain formats");
    // The legacy renderer writes display-encoded RGB into UNORM targets. Keep
    // those bytes unchanged and tell the compositor to interpret them as sRGB.
    for (auto candidate : {DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB})
        if (std::find(formats.begin(), formats.end(), int64_t(candidate)) != formats.end()) { swapchain_format_ = candidate; break; }
    if (swapchain_format_ == DXGI_FORMAT_UNKNOWN) throw std::runtime_error("OpenXR has no supported 8-bit sRGB eye format");
    format = swapchain_format_ == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    sc.format = swapchain_format_; sc.sampleCount = 1; sc.width = width; sc.height = height; sc.faceCount = 1; sc.arraySize = 2; sc.mipCount = 1;
    xr_check(xrCreateSwapchain(session_, &sc, &chain_), "stereo array swapchain");
    xr_check(xrEnumerateSwapchainImages(chain_, 0, &count, nullptr), "stereo images");
    images_.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xr_check(xrEnumerateSwapchainImages(chain_, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader *>(images_.data())), "stereo images");
    std::printf("OpenXR native D3D12 eyes: %ux%u transport format %u, sRGB swapchain %u, array size 2\n", width, height, format, swapchain_format_);
}
void Xr::make_space(const XrPosef &pose) {
    XrReferenceSpaceCreateInfo info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; info.poseInReferenceSpace = pose;
    XrSpace next; xr_check(xrCreateReferenceSpace(session_, &info, &next), "recentered reference space");
    if (app_) xrDestroySpace(app_); app_ = next;
}
bool Xr::poll() {
    XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
    XrResult result;
    while ((result = xrPollEvent(instance_, &event)) == XR_SUCCESS) {
        if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) return false;
        if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            const auto &change = reinterpret_cast<const XrEventDataSessionStateChanged &>(event);
            if (change.state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO}; begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                xr_check(xrBeginSession(session_, &begin), "xrBeginSession"); running_ = true;
            } else if (change.state == XR_SESSION_STATE_STOPPING) { xr_check(xrEndSession(session_), "xrEndSession"); running_ = false; }
            else if (change.state == XR_SESSION_STATE_EXITING || change.state == XR_SESSION_STATE_LOSS_PENDING) return false;
            std::printf("OpenXR session state %d\n", change.state);
        }
        if (event.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) find_controllers(true);
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
    xr_check(result, "xrPollEvent"); return true;
}
void Xr::begin() {
    XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO}; frame_ = {XR_TYPE_FRAME_STATE};
    xr_check(xrWaitFrame(session_, &wait, &frame_), "xrWaitFrame");
    XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO}; xr_check(xrBeginFrame(session_, &begin), "xrBeginFrame");
}
bool Xr::locate(vr::HostState &host) {
    XrViewLocateInfo info{XR_TYPE_VIEW_LOCATE_INFO}; info.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    info.displayTime = frame_.predictedDisplayTime; info.space = app_;
    XrViewState state{XR_TYPE_VIEW_STATE}; XrView views[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t count = 0;
    xr_check(xrLocateViews(session_, &info, &state, 2, &count, views), "xrLocateViews");
    constexpr XrViewStateFlags valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    if (count != 2 || (state.viewStateFlags & valid) != valid) return false;
    for (unsigned i = 0; i < 2; ++i) {
        const auto &p = views[i].pose; const auto &f = views[i].fov;
        host.eyes[i] = {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w, p.position.x, p.position.y, p.position.z, 0},
            {f.angleLeft, f.angleRight, f.angleUp, f.angleDown}};
    }
    host.display_time = frame_.predictedDisplayTime; return true;
}
bool Xr::recenter() {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    xr_check(xrLocateSpace(view_, local_, frame_.predictedDisplayTime, &location), "recenter head position");
    constexpr XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if ((location.locationFlags & valid) != valid) return false;
    const auto &q = location.pose.orientation;
    const float yaw = std::atan2(2 * (q.w * q.y + q.x * q.z), 1 - 2 * (q.y * q.y + q.x * q.x));
    XrPosef pose = location.pose; pose.orientation = {0, std::sin(yaw * .5f), 0, std::cos(yaw * .5f)};
    make_space(pose); return true;
}
static uint32_t acquire(XrSwapchain chain) {
    uint32_t image;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO}; xr_check(xrAcquireSwapchainImage(chain, &acquire, &image), "xrAcquireSwapchainImage");
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wait.timeout = XR_INFINITE_DURATION;
    xr_check(xrWaitSwapchainImage(chain, &wait), "xrWaitSwapchainImage"); return image;
}
void Xr::make_ui(Gpu &gpu, ID3D12Resource *texture) {
    const auto desc = texture->GetDesc();
    if (ui_chain_ && ui_width_ == desc.Width && ui_height_ == desc.Height) return;
    gpu.idle(); if (ui_chain_) xrDestroySwapchain(ui_chain_); ui_chain_ = XR_NULL_HANDLE;
    XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    sc.format = swapchain_format_; sc.sampleCount = 1; sc.width = static_cast<uint32_t>(desc.Width); sc.height = desc.Height;
    sc.faceCount = sc.arraySize = sc.mipCount = 1;
    xr_check(xrCreateSwapchain(session_, &sc, &ui_chain_), "UI swapchain");
    uint32_t count; xr_check(xrEnumerateSwapchainImages(ui_chain_, 0, &count, nullptr), "UI images");
    ui_images_.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xr_check(xrEnumerateSwapchainImages(ui_chain_, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader *>(ui_images_.data())), "UI images");
    ui_width_ = sc.width; ui_height_ = sc.height;
}
void Xr::make_picture(Gpu &gpu, Picture &p, uint32_t across, uint32_t down) {
    XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    sc.format = swapchain_format_; sc.sampleCount = 1; sc.width = p.width = across; sc.height = p.height = down;
    sc.faceCount = sc.arraySize = sc.mipCount = 1;
    xr_check(xrCreateSwapchain(session_, &sc, &p.chain), "HUD swapchain");
    uint32_t count = 0; xr_check(xrEnumerateSwapchainImages(p.chain, 0, &count, nullptr), "HUD images");
    p.images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xr_check(xrEnumerateSwapchainImages(p.chain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader *>(p.images.data())), "HUD images");
    D3D12_RESOURCE_DESC buffer{}; buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; buffer.Width = uint64_t((across * 4 + 255) & ~255u) * down;
    buffer.Height = 1; buffer.DepthOrArraySize = buffer.MipLevels = 1; buffer.SampleDesc.Count = 1; buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    for (auto &u : p.upload) check(gpu.device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&u)), "HUD upload");
}
// On the frame's own command list: its ring slot's upload buffer is free by then (Gpu::begin waited for it).
void Xr::fill(ID3D12GraphicsCommandList *list, Picture &p, const std::vector<uint32_t> &bgra) {
    auto *upload = p.upload[(command_ - 1) % commands_.size()].Get();
    const uint32_t pitch = (p.width * 4 + 255) & ~255u;
    uint8_t *to = nullptr; const D3D12_RANGE none{};
    check(upload->Map(0, &none, reinterpret_cast<void **>(&to)), "HUD upload map");
    const bool swap = swapchain_format_ == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    for (uint32_t y = 0; y < p.height; ++y) {
        auto *row = reinterpret_cast<uint32_t *>(to + size_t(y) * pitch);
        const uint32_t *from = bgra.data() + size_t(y) * p.width;
        if (!swap) std::memcpy(row, from, p.width * 4);
        else for (uint32_t x = 0; x < p.width; ++x) row[x] = (from[x] & 0xff00ff00u) | (from[x] >> 16 & 255) | (from[x] & 255) << 16;
    }
    upload->Unmap(0, nullptr);
    const auto image = acquire(p.chain);
    barrier(list, p.images[image].texture, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
    dst.pResource = p.images[image].texture; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.pResource = upload; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint.Footprint = {swapchain_format_, p.width, p.height, 1, pitch};
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier(list, p.images[image].texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
    filled_.push_back(p.chain);
}
void Xr::find_controllers(bool say) {
    int found = -1;   // shortcut: one mapping for both hands (the first known kind); a mixed pair gets the left hand's kind
    for (unsigned side = 0; side < 2; ++side) {
        XrInteractionProfileState profile{XR_TYPE_INTERACTION_PROFILE_STATE};
        char name[XR_MAX_PATH_LENGTH] = "none"; uint32_t length = 0;
        if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(session_, sides_[side], &profile)) && profile.interactionProfile)
            xrPathToString(instance_, profile.interactionProfile, sizeof name, &length, name);
        if (say) std::printf("%s controller: %s\n", side ? "right" : "left", name);
        for (int i = 0; i < profile_count && found < 0; ++i) if (!std::strcmp(name, profiles[i].path)) found = i;
    }
    if (found >= 0 && found != controls_.profile()) use_controls(found);
}
static std::wstring controls_file(const std::wstring &folder, int profile) {
    const char *kind = profiles[profile].file;
    return folder + L"\\vr-controls-" + std::wstring(kind, kind + std::strlen(kind)) + L".txt";
}
// The kinds of controller the Controls panel was opened with, a line each: the hint card is not shown for them again.
static std::wstring seen_file(const std::wstring &folder) { return folder + L"\\vr-controls-seen.txt"; }
static bool seen(const std::wstring &folder, const char *kind) {
    FILE *f = nullptr;
    if (folder.empty() || _wfopen_s(&f, seen_file(folder).c_str(), L"r") || !f) return false;
    char line[64]; bool found = false;
    while (!found && std::fgets(line, sizeof line, f)) { line[std::strcspn(line, "\r\n")] = 0; found = !std::strcmp(line, kind); }
    std::fclose(f);
    return found;
}
void Xr::use_controls(int profile) {
    std::string text;
    FILE *f = nullptr;
    const bool own = !controls_folder.empty() && !_wfopen_s(&f, controls_file(controls_folder, profile).c_str(), L"rb") && f;
    if (own) {
        char part[4096];
        for (size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) text.append(part, n);
        std::fclose(f);
    }
    controls_.use(profile, own ? text.c_str() : nullptr);
    hint_seen_ = seen(controls_folder, profiles[profile].file);
    std::printf("controls: %s, %s\n", profiles[profile].label, own ? "the player's own (vr-controls file)" : "as they start");
}
void Xr::make_input() {
    controls_.game_names(game_pad_layout().c_str());
    XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
    strcpy_s(set.actionSetName, "controls"); strcpy_s(set.localizedActionSetName, "Controllers (set in the headset: Controls panel)");
    xr_check(xrCreateActionSet(instance_, &set, &actions_), "controller actions");
    const auto path = [&](const char *s) { XrPath p = XR_NULL_PATH; xr_check(xrStringToPath(instance_, s, &p), s); return p; };
    sides_[0] = path("/user/hand/left"); sides_[1] = path("/user/hand/right");
    const auto make = [&](XrAction &action, XrActionType type, const char *name, const char *label) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO}; info.actionType = type; info.countSubactionPaths = 2; info.subactionPaths = sides_;
        strcpy_s(info.actionName, name); strcpy_s(info.localizedActionName, label);
        xr_check(xrCreateAction(actions_, &info, &action), name);
    };
    make(aim_, XR_ACTION_TYPE_POSE_INPUT, "aim", "Point"); make(grip_, XR_ACTION_TYPE_POSE_INPUT, "hand", "Hand");
    make(trigger_, XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger"); make(squeeze_, XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grip");
    make(lower_, XR_ACTION_TYPE_BOOLEAN_INPUT, "lower", "A or X"); make(upper_, XR_ACTION_TYPE_BOOLEAN_INPUT, "upper", "B or Y");
    make(menu_, XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Menu");
    make(stick_, XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Stick"); make(stick_click_, XR_ACTION_TYPE_BOOLEAN_INPUT, "stick_click", "Stick click");
    make(pad_, XR_ACTION_TYPE_VECTOR2F_INPUT, "trackpad", "Trackpad"); make(pad_click_, XR_ACTION_TYPE_FLOAT_INPUT, "trackpad_click", "Trackpad press");
    for (const auto &p : profiles) {   // (controls.hpp)
        std::vector<XrActionSuggestedBinding> bindings;
        for (unsigned side = 0; side < 2; ++side) {
            const std::string at = std::string(side ? "/user/hand/right" : "/user/hand/left") + "/input/";
            const auto bind = [&](XrAction action, const char *input) { if (input) bindings.push_back({action, path((at + input).c_str())}); };
            bind(aim_, "aim/pose"); bind(grip_, "grip/pose"); bind(trigger_, p.trigger); bind(squeeze_, p.grip); bind(lower_, p.lower[side]);
            bind(upper_, p.upper[side]); bind(menu_, p.menu[side]); bind(stick_, p.stick); bind(stick_click_, p.stick_click); bind(pad_, p.pad);
            bind(pad_click_, p.pad_click);
        }
        XrInteractionProfileSuggestedBinding suggest{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggest.interactionProfile = path(p.path); suggest.suggestedBindings = bindings.data(); suggest.countSuggestedBindings = uint32_t(bindings.size());
        if (const XrResult r = xrSuggestInteractionProfileBindings(instance_, &suggest); XR_FAILED(r)) std::printf("controller profile %s not taken: OpenXR %d\n", p.path, r);
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; attach.countActionSets = 1; attach.actionSets = &actions_;
    xr_check(xrAttachSessionActionSets(session_, &attach), "HUD actions attach");
    for (unsigned side = 0; side < 2; ++side) {
        XrActionSpaceCreateInfo space{XR_TYPE_ACTION_SPACE_CREATE_INFO}; space.subactionPath = sides_[side]; space.poseInActionSpace.orientation.w = 1;
        space.action = aim_; xr_check(xrCreateActionSpace(session_, &space, &aim_space_[side]), "aim space");
        space.action = grip_; xr_check(xrCreateActionSpace(session_, &space, &grip_space_[side]), "hand space");
    }
}
vr::Pad Xr::input(Hud &hud, Layout &layout, const vr::HostState &host) {
    const float seconds = last_input_ ? std::clamp(float(frame_.predictedDisplayTime - last_input_) * 1e-9f, 0.f, .1f) : 0;
    last_input_ = frame_.predictedDisplayTime;
    head_ = Vec{host.eyes[0].pose.px + host.eyes[1].pose.px, host.eyes[0].pose.py + host.eyes[1].pose.py, host.eyes[0].pose.pz + host.eyes[1].pose.pz} * .5f;
    const XrActiveActionSet active{actions_, XR_NULL_PATH};
    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO}; sync.countActiveActionSets = 1; sync.activeActionSets = &active;
    const bool focused = xrSyncActions(session_, &sync) == XR_SUCCESS;   // (anything else: another program has the controllers)
    // (a runtime that never says which controllers it has: asked now and then, since without that they do nothing)
    if (focused && controls_.profile() < 0 && (find_after_ -= seconds) < 0) { find_after_ = 1; find_controllers(false); }
    Controls::Hand in[2];
    // (a Vive wand's trackpad moves, sizes and scrolls the panels as a stick does)
    const bool has_stick = controls_.profile() < 0 || profiles[controls_.profile()].stick;
    for (unsigned side = 0; side < 2; ++side) {
        Hand &hand = hands_[side];
        const auto locate = [&](XrSpace space, Place &place) {
            XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
            constexpr XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
            if (XR_FAILED(xrLocateSpace(space, app_, frame_.predictedDisplayTime, &l)) || (l.locationFlags & valid) != valid) return false;
            const auto &o = l.pose.orientation; const auto &p = l.pose.position;
            place = {{o.x, o.y, o.z, o.w}, {p.x, p.y, p.z}};
            return true;
        };
        hand.valid = focused && locate(aim_space_[side], hand.aim) && locate(grip_space_[side], hand.grip);
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO}; get.subactionPath = sides_[side];
        XrActionStateFloat value{XR_TYPE_ACTION_STATE_FLOAT};
        const auto amount = [&](XrAction action) {
            get.action = action;
            return XR_SUCCEEDED(xrGetActionStateFloat(session_, &get, &value)) && value.isActive ? value.currentState : 0.f;
        };
        const auto two = [&](XrAction action) {
            XrActionStateVector2f at{XR_TYPE_ACTION_STATE_VECTOR2F}; get.action = action;
            return XR_SUCCEEDED(xrGetActionStateVector2f(session_, &get, &at)) && at.isActive ? at.currentState : XrVector2f{};
        };
        const auto button = [&](XrAction action) {
            XrActionStateBoolean down{XR_TYPE_ACTION_STATE_BOOLEAN}; get.action = action;
            return XR_SUCCEEDED(xrGetActionStateBoolean(session_, &get, &down)) && down.isActive && down.currentState;
        };
        auto &c = in[side];   // (pressed half way and back is not two presses)
        hand.grab = c.grip = amount(squeeze_) > (hand.grab ? .25f : .5f); hand.click = c.trigger = amount(trigger_) > (hand.click ? .3f : .5f);
        c.lower = button(lower_); c.upper = button(upper_); c.menu = button(menu_); c.stick_click = button(stick_click_);
        c.pad_click = pad_down_[side] = amount(pad_click_) > (pad_down_[side] ? .1f : .2f);
        const XrVector2f stick = two(stick_), pad = two(pad_);
        c.stick[0] = stick.x; c.stick[1] = stick.y; c.pad[0] = pad.x; c.pad[1] = pad.y;
        hand.stick_x = has_stick ? stick.x : pad.x; hand.stick_y = has_stick ? stick.y : pad.y;
        // A controller lying still shows no ray.
        still_[side] = hand.valid && length(hand.grip.at - was_[side]) < .002f ? still_[side] + seconds : 0;
        was_[side] = hand.grip.at;
    }
    const bool was_open = controls_.open();
    if (controls_.listening()) for (auto &hand : hands_) hand.grab = hand.click = false;   // (a press now answers the Controls panel)
    layout.update(hands_, head_, seconds);
    for (unsigned side = 0; side < 2; ++side) {
        const auto &point = layout.pointing[side];
        auto &c = in[side];
        c.valid = hands_[side].valid; c.busy = point.held;   // (a hand that carries a panel does nothing else)
        c.trigger_free = !layout.click_used[side]; c.grip_free = !layout.grab_used[side]; c.stick_free = !(side && point.panel == ChatPanel);
    }
    const auto out = controls_.frame(in, seconds);
    if (out.toggle) hud.toggle();
    recenter_ |= out.recenter;
    if (controls_.open() && !was_open) {   // it opens ahead of where you look, a little low
        const auto &e = host.eyes[0].pose;
        Vec ahead = rotate({e.x, e.y, e.z, e.w}, {0, 0, -1}); ahead.y = 0; ahead = unit(ahead);
        auto &panel = layout.panels[ControlsPanel];
        panel.anchor = Room; panel.place.at = head_ + ahead * 1.3f + Vec{0, -.12f, 0}; panel.place.turn = facing(panel.place.at, head_);
    }
    if (controls_.open() && !hint_seen_) {
        hint_seen_ = true;
        FILE *f = nullptr;
        if (!controls_folder.empty() && !_wfopen_s(&f, seen_file(controls_folder).c_str(), L"a") && f) { std::fprintf(f, "%s\n", profiles[controls_.profile()].file); std::fclose(f); }
    }
    // The hint card, until then: above the hand whose control opens the panel, facing you (it rides on that hand).
    int hint_hand = -1;
    const std::string opener = controls_.opener(hint_hand), hint = !hint_seen_ && !controls_.open() ? opener : std::string();
    if (hint != hint_) { hint_ = hint; hud.hint(hint); }
    if (hint_hand >= 0 && hands_[hint_hand].valid) {
        const Vec at = hands_[hint_hand].grip.at + Vec{0, .14f, 0};
        auto &panel = layout.panels[HintPanel];
        panel.anchor = Anchor(hint_hand + 1); panel.place = back(hands_[hint_hand].grip) * Place{facing(at, head_), at};
    }
    int lit = -1; bool held = false;
    for (unsigned side = 0; side < 2; ++side) {
        const auto &point = layout.pointing[side];
        const Hand &hand = hands_[side];
        if (const int now = point.held ? point.panel : -1; now != carried_[side]) {
            std::printf("%s hand %s %s%s\n", side ? "right" : "left", now >= 0 ? "takes" : "puts down", layout.panels[now >= 0 ? now : carried_[side]].name,
                now < 0 ? "" : layout.by_click[side] ? " (trigger)" : " (grip)");
            carried_[side] = now;
        }
        if (point.panel < 0) continue;
        if (lit < 0 || point.held) lit = point.panel;
        held |= point.held;
        if (point.clicked && point.panel == ControlsPanel) controls_.click(point.u * controls_width, point.v * controls_height);
        else if (point.clicked) hud.click(point.panel, point.u, point.v);
        if (side && point.panel == ChatPanel && !point.held && std::fabs(hand.stick_y) > .3f) hud.scroll(hand.stick_y * 12 * seconds);
    }
    hud.point(lit, held);
    if (controls_.revision() != controls_shown_) {
        controls_shown_ = controls_.revision();
        const auto view = controls_.view();
        hud.controls(controls_.open() ? &view : nullptr);
    }
    if (controls_.changed && controls_.profile() >= 0) {
        controls_.changed = false;
        const auto path = controls_file(controls_folder, controls_.profile());
        const auto text = controls_.text();
        FILE *f = nullptr;
        const bool saved = !controls_folder.empty() && !_wfopen_s(&f, path.c_str(), L"wb") && f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
        if (f) std::fclose(f);
        std::printf("controls for %s %s\n", profiles[controls_.profile()].label, saved ? "saved" : "NOT saved");
    }
    return out.pad;
}
void Xr::add_quad(const Picture &p, const Place &place, float across, float down, float used, float distance) {
    XrCompositionLayerQuad q{XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; q.space = app_; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage = {p.chain, {{0, 0}, {int32_t(p.width), (std::max)(1, int32_t(float(p.height) * used + .5f))}}, 0};
    q.pose = {{place.turn.x, place.turn.y, place.turn.z, place.turn.w}, {place.at.x, place.at.y, place.at.z}};
    q.size = {across, down};
    quads_.push_back({q, distance});
}
void Xr::end(Gpu &gpu, bool visible, ID3D12Resource *eyes, const vr::Eye (&poses)[2], Hud *hud, const Layout &layout, bool alone) {
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    XrCompositionLayerProjectionView views[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
    XrCompositionLayerQuad ui{XR_TYPE_COMPOSITION_LAYER_QUAD};
    std::vector<const XrCompositionLayerBaseHeader *> layers;
    quads_.clear(); filled_.clear();
    if (alone || (visible && frame_.shouldRender)) {
        auto &command = commands_[command_++ % commands_.size()]; gpu.begin(command);
        auto *list = command.list.Get();
        if (visible) {
            const auto image = acquire(chain_); filled_.push_back(chain_);
            barrier(list, images_[image].texture, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
            list->CopyResource(images_[image].texture, eyes);
            barrier(list, images_[image].texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
            for (unsigned i = 0; i < 2; ++i) {
                const auto &eye = poses[i];
                views[i].pose = {{eye.pose.x, eye.pose.y, eye.pose.z, eye.pose.w}, {eye.pose.px, eye.pose.py, eye.pose.pz}};
                views[i].fov = {eye.fov.left, eye.fov.right, eye.fov.up, eye.fov.down};
                views[i].subImage = {chain_, {{0, 0}, {static_cast<int32_t>(width), static_cast<int32_t>(height)}}, i};
            }
            layer.space = app_; layer.viewCount = 2; layer.views = views; layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&layer));
        }
        const bool submit_ui = visible && show_ui && gpu.ui() != nullptr;
        if (submit_ui) {
            make_ui(gpu, gpu.ui());
            const auto ui_image = acquire(ui_chain_); filled_.push_back(ui_chain_);
            barrier(list, ui_images_[ui_image].texture, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
            list->CopyResource(ui_images_[ui_image].texture, gpu.ui());
            barrier(list, ui_images_[ui_image].texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
            ui.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            ui.space = app_; ui.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            ui.subImage = {ui_chain_, {{0, 0}, {static_cast<int32_t>(ui_width_), static_cast<int32_t>(ui_height_)}}, 0};
            const float down = ui_down_degrees * 3.14159265359f / 180.f;
            ui.pose.orientation = {-std::sin(down * .5f), 0, 0, std::cos(down * .5f)};
            ui.pose.position = {0, -ui_distance * std::sin(down), -ui_distance * std::cos(down)};
            const float panel_width = 2 * ui_distance * std::tan(ui_width_degrees * .5f * 3.14159265359f / 180.f);
            ui.size = {panel_width, panel_width * ui_height_ / ui_width_};
            layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&ui));
        }
        std::vector<uint32_t> pixels;
        for (int i = 0; hud && i < panel_count; ++i) {
            auto &p = panels_[i];
            if (!layout.visible(layout.panels[i], hands_)) continue;
            if (!p.chain) make_picture(gpu, p, Hud::width(i), Hud::height(i));
            if (hud->picture(i, p.serial, pixels)) fill(list, p, pixels);
            const Place place = layout.filled(layout.panels[i], hands_);
            if (p.serial) add_quad(p, place, layout.panels[i].width, layout.height(layout.panels[i]), layout.panels[i].used, length(place.at - head_));
        }
        if (hud && !ray_.chain) {   // a ray that fades towards its end, and the dot where it meets a panel
            make_picture(gpu, ray_, 64, 8); make_picture(gpu, dot_, 32, 32);
            pixels.assign(64 * 8, 0);
            for (unsigned i = 0; i < pixels.size(); ++i) { const unsigned a = (64 - i % 64) * 3; pixels[i] = a << 24 | a << 16 | a << 8 | a; }
            fill(list, ray_, pixels);
            pixels.assign(32 * 32, 0);
            for (unsigned i = 0; i < pixels.size(); ++i) {
                const float x = float(i % 32) - 15.5f, y = float(i / 32) - 15.5f;
                const unsigned a = unsigned(255 * std::clamp(15 - std::sqrt(x * x + y * y), 0.f, 1.f)); pixels[i] = a << 24 | a << 16 | a << 8 | a;
            }
            fill(list, dot_, pixels);
        }
        for (unsigned side = 0; hud && side < 2; ++side) {
            const Hand &hand = hands_[side];
            const auto &point = layout.pointing[side];
            if (!hand.valid || (still_[side] > 3 && point.panel < 0)) continue;
            const float reach = point.panel >= 0 ? point.distance : .25f;
            const Vec along = rotate(hand.aim.turn, {0, 0, -1}), middle = hand.aim.at + along * (reach / 2);
            const Vec towards = unit(head_ - middle), up = unit(cross(towards, along));
            add_quad(ray_, {turn_of(along, up, cross(along, up)), middle}, reach, .004f, 1, .02f);
            if (point.panel >= 0 && !point.held) {
                const Vec at = hand.aim.at + along * (reach - .003f);
                add_quad(dot_, {facing(at, head_), at}, .012f, .012f, 1, .01f);
            }
        }
        std::stable_sort(quads_.begin(), quads_.end(), [](const Quad &a, const Quad &b) { return a.distance > b.distance; });
        for (const auto &q : quads_) if (layers.size() < layer_limit_) layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&q.layer));
        gpu.execute(command);
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        for (auto chain : filled_) xr_check(xrReleaseSwapchainImage(chain, &release), "release a swapchain image");
    }
    most_layers = std::max(most_layers, unsigned(layers.size()));
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO}; end.displayTime = frame_.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; end.layerCount = uint32_t(layers.size()); end.layers = layers.data();
    xr_check(xrEndFrame(session_, &end), "xrEndFrame");
}
}

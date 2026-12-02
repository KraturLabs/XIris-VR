#include "xr.hpp"
#include "warp.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace xi12;
volatile LONG interrupted = 0;
BOOL WINAPI stop(DWORD) { InterlockedExchange(&interrupted, 1); return TRUE; }
struct Mapping {
    HANDLE handle = nullptr;
    vr::Header *header = nullptr;
    ~Mapping() { if (header) UnmapViewOfFile(header); if (handle) CloseHandle(handle); }
    void open(bool create) {
        if (create) handle = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(vr::Header), vr::mapping_name);
        else handle = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, vr::mapping_name);
        if (!handle) vrhost::check(HRESULT_FROM_WIN32(GetLastError()), "VR shared mapping");
        const bool fresh = create && GetLastError() != ERROR_ALREADY_EXISTS;
        header = static_cast<vr::Header *>(MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(vr::Header)));
        if (!header) vrhost::check(HRESULT_FROM_WIN32(GetLastError()), "VR mapping view");
        if (fresh) { std::memset(header, 0, sizeof *header); header->magic_value = vr::magic; header->version_value = vr::version; }
        if (header->magic_value != vr::magic || header->version_value != vr::version) throw std::runtime_error("VR transport version mismatch");
        if (create && !fresh) {
            vr::HostState previous{};
            if (vr::snapshot(header->host_sequence, header->host, previous) && previous.pid) {
                HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, previous.pid);
                const bool live = process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
                if (process) CloseHandle(process);
                if (live) throw std::runtime_error("A VR presenter is already running in this desktop session");
            }
            InterlockedExchange(&header->host_sequence, 0);
        }
    }
};
struct Options {
    bool fake = false, debug = false, asymmetric = false, warp = true;
    uint32_t width = 1280, height = 720, frames = 0, capture_frames = 0;
    float scale = 1, yaw = 0, x = 0, units_per_metre = 1, sway = 0;
    float ui_distance = 1.5f, ui_angle = 70, ui_down = 10;
    bool ui = true;
    double duration = 0;
    std::wstring capture, capture_flag, control, hud_layout, hud_dump, pad, controls;
    bool hud = true, hud_alone = false;
};
Options parse(int argc, wchar_t **argv) {
    Options result;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        auto value = [&]() -> const wchar_t * { if (++i >= argc) throw std::runtime_error("Missing command option value"); return argv[i]; };
        if (arg == L"--fake") result.fake = true;
        else if (arg == L"--asymmetric") result.asymmetric = true;
        else if (arg == L"--debug") result.debug = true;
        else if (arg == L"--no-warp") result.warp = false;
        else if (arg == L"--sway") result.sway = std::stof(value());
        else if (arg == L"--width") result.width = std::stoul(value());
        else if (arg == L"--height") result.height = std::stoul(value());
        else if (arg == L"--frames") result.frames = std::stoul(value());
        else if (arg == L"--duration") result.duration = std::stod(value());
        else if (arg == L"--scale") result.scale = std::stof(value());
        else if (arg == L"--units-per-metre") result.units_per_metre = std::stof(value());
        else if (arg == L"--ui-distance") result.ui_distance = std::stof(value());
        else if (arg == L"--ui-angle") result.ui_angle = std::stof(value());
        else if (arg == L"--ui-down") result.ui_down = std::stof(value());
        else if (arg == L"--no-ui") result.ui = false;
        else if (arg == L"--no-hud") result.hud = false;
        else if (arg == L"--hud-alone") result.hud_alone = true;
        else if (arg == L"--hud-layout") result.hud_layout = value();
        else if (arg == L"--hud-dump") result.hud_dump = value();
        else if (arg == L"--pad") result.pad = value();
        else if (arg == L"--controls") result.controls = value();
        else if (arg == L"--yaw") result.yaw = std::stof(value());
        else if (arg == L"--translate-x") result.x = std::stof(value());
        else if (arg == L"--capture") result.capture = value();
        else if (arg == L"--capture-frames") result.capture_frames = std::stoul(value());
        else if (arg == L"--capture-flag") result.capture_flag = value();
        else if (arg == L"--control") result.control = value();
        else throw std::runtime_error("Unknown option; use --fake, --asymmetric, --debug, --no-warp, --sway, --width, --height, --frames, --duration, --scale, --units-per-metre, --yaw, --translate-x, --capture, --capture-frames, --capture-flag, --control, --ui-distance, --ui-angle, --ui-down, --no-ui, --no-hud, --hud-alone, --hud-layout, --hud-dump, --pad, --controls");
    }
    if (result.capture_frames > 3600 || ((result.capture_frames || !result.capture_flag.empty()) && result.capture.empty()) ||
        !result.width || !result.height || result.width > 16384 || result.height > 16384 ||
        !std::isfinite(result.scale) || result.scale <= 0 || !std::isfinite(result.units_per_metre) || result.units_per_metre <= 0 ||
        !std::isfinite(result.yaw) || !std::isfinite(result.x) || !std::isfinite(result.sway) || std::abs(result.sway) > 90 || !std::isfinite(result.duration) || result.duration < 0 ||
        !std::isfinite(result.ui_distance) || result.ui_distance <= 0 || !std::isfinite(result.ui_angle) || result.ui_angle <= 0 || result.ui_angle >= 170 ||
        !std::isfinite(result.ui_down) || std::abs(result.ui_down) >= 90)
        throw std::runtime_error("Invalid VR image size, scale or synthetic pose");
    return result;
}
// The HUD panels that show now, as pictures and their places (a check without a headset: nothing composes them then).
void dump_hud(const std::wstring &prefix, vrhost::Hud &hud, const vrhost::Layout &layout) {
    FILE *f = nullptr;
    if (_wfopen_s(&f, (prefix + L".txt").c_str(), L"w") || !f) return;
    const vrhost::Hand none[2];
    std::vector<uint32_t> pixels;
    for (int i = 0; i < vrhost::panel_count; ++i) {
        const auto &p = layout.panels[i];
        unsigned serial = 0;
        if (!layout.visible(p, none) || !hud.picture(i, serial, pixels)) continue;
        const std::wstring name(p.name, p.name + std::strlen(p.name));
        vrhost::write_png(prefix + L"-" + name + L".png", reinterpret_cast<const uint8_t *>(pixels.data()), vrhost::Hud::width(i), vrhost::Hud::height(i), vrhost::Hud::width(i) * 4, true);
        const auto at = layout.filled(p, none);
        std::fprintf(f, "%s %f %f %f %f %f %f %f %f %f %f\n", p.name, at.at.x, at.at.y, at.at.z, at.turn.x, at.turn.y, at.turn.z, at.turn.w, p.width, layout.height(p), p.used);
    }
    std::fclose(f);
}
// A check without controllers: the pad from a file ("buttons left-x left-y right-x right-y"), no file: none.
vr::Pad pad_file(const std::wstring &path) {
    vr::Pad pad{};
    FILE *f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"r") || !f) return pad;
    int v[5];
    if (fscanf_s(f, "%i %i %i %i %i", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5)
        pad = {1, uint16_t(v[0]), {}, {int16_t(v[1]), int16_t(v[2])}, {int16_t(v[3]), int16_t(v[4])}, 0};
    std::fclose(f);
    return pad;
}
// (`sway`: the synthetic head turns to and fro by this many degrees, a full swing every two seconds: spacewarp's check.)
void fake_eyes(vr::HostState &host, const Options &options, double seconds) {
    const float yaw = (options.yaw + options.sway * float(std::sin(seconds * 3.14159265359))) * 3.14159265359f / 180.f;
    const float half_y = .7f, half_x = std::atan(std::tan(half_y) * host.width / host.height);
    for (unsigned i = 0; i < 2; ++i) {
        const float eye_x = i ? .032f : -.032f;
        const float shift = options.asymmetric ? (i ? .12f : -.12f) : 0;
        host.eyes[i] = {{0, std::sin(yaw / 2), 0, std::cos(yaw / 2), options.x + eye_x * std::cos(yaw), 0, -eye_x * std::sin(yaw), 0},
            {std::atan(-std::tan(half_x) + shift), std::atan(std::tan(half_x) + shift), half_y, -half_y}};
    }
}
}

int wmain(int argc, wchar_t **argv) {
    using namespace xi12;
    try {
        Options options = parse(argc, argv);
        Mapping mapping;
        if (!options.control.empty()) {
            mapping.open(false);
            LONG request;
            if (options.control == L"on") request = vr::Enable;
            else if (options.control == L"off") request = vr::Disable;
            else if (options.control == L"recenter") request = vr::Recenter;
            else if (options.control == L"quit") request = vr::Quit;
            else throw std::runtime_error("Control must be on, off, recenter or quit");
            InterlockedOr(&mapping.header->requests, request); return 0;
        }
        vrhost::check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "COM initialization");
        SetConsoleCtrlHandler(stop, TRUE);
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        mapping.open(true);
        auto &header = *mapping.header;
        InterlockedExchange(&header.consumer_generation, 0);
        std::wstring settings;   // %APPDATA%\XIris: the panels' places, the controllers' mappings
        if (wchar_t folder[MAX_PATH]{}; GetEnvironmentVariableW(L"APPDATA", folder, MAX_PATH)) {
            settings = std::wstring(folder) + L"\\XIris"; CreateDirectoryW(settings.c_str(), nullptr);
        }
        if (options.hud_layout.empty() && !settings.empty()) options.hud_layout = settings + L"\\vr-hud.txt";
        vrhost::Layout layout; layout.load(options.hud_layout.c_str());
        vrhost::Hud hud; if (options.hud) hud.start();
        if (!options.controls.empty()) {   // (a check without a headset: the Controls panel open, for --hud-dump)
            vrhost::Controls controls; controls.game_names(vrhost::game_pad_layout().c_str());
            for (int i = 0; i < vrhost::profile_count; ++i) if (options.controls == std::wstring(vrhost::profiles[i].file, vrhost::profiles[i].file + std::strlen(vrhost::profiles[i].file))) controls.use(i, nullptr);
            controls.show(true); controls.click(30, vrhost::controls_top + 10);   // (and asking for A)
            const auto view = controls.view(); hud.controls(&view);
            int hand = -1; hud.hint(controls.opener(hand));
        }
        // The game that fed the presenter: once its process has ended, the presenter ends too. Only that: a zone loading, the
        // login screen, a minimized window or the view switched off stop the frames for long while the game is still there.
        std::unique_ptr<void, decltype(&CloseHandle)> game(nullptr, CloseHandle);
        for(;;) { // A settings restart tears down GPU/XR cleanly, then renegotiates images.
        bool restart=false;
        std::unique_ptr<vrhost::Xr> xr;
        vrhost::Gpu gpu;
        if (!options.fake) {
            xr = std::make_unique<vrhost::Xr>(); xr->initialize(options.scale); xr->controls_folder = settings;
            xr->ui_distance = options.ui_distance; xr->ui_width_degrees = options.ui_angle; xr->ui_down_degrees = options.ui_down; xr->show_ui = options.ui;
        }
        gpu.initialize(xr ? &xr->adapter : nullptr, xr ? xr->minimum : D3D_FEATURE_LEVEL_11_0, options.debug);
        if (xr) xr->create_session(gpu);
        vr::HostState host{};
        host.pid = GetCurrentProcessId(); host.generation = GetTickCount() ^ host.pid; host.space_generation = 1;
        host.width = xr ? xr->width : options.width; host.height = xr ? xr->height : options.height;
        host.format = xr ? xr->format : DXGI_FORMAT_B8G8R8A8_UNORM;
        host.fake = options.fake; host.near_z = .1f; host.units_per_metre = options.units_per_metre; host.adapter_luid = vr::luid_bits(gpu.luid());
        bool wanted = true, connected = false, recenter_pending = bool(xr);
        vr::ProducerState producer{};
        LARGE_INTEGER frequency; QueryPerformanceFrequency(&frequency);
        const auto start = vr::qpc_now();
        // Spacewarp: each frame is shown moved to the head pose of the moment and its world motion carried on, by the
        // share of the game's frame time since the frame would be shown at a steady delay (`latency`: from the game's
        // frame start to the first tick that has it, smoothed), so the world moves evenly even when frames come unevenly.
        vrhost::Warp warp;
        warp.initialize(gpu, host.width, host.height, static_cast<DXGI_FORMAT>(host.format));   // (--no-warp: drawn unmoved, for the names)
        bool warp_wanted = false, latency_known = false;
        int64_t leave_by = 0;   // (leaving: the runtime is ending the session)
        double latency = 0;
        uint64_t warp_copy = 0, fresh_frames = 0, warped_ticks = 0;
        // How evenly the world moves as shown: each tick, the game time its picture shows (warped: carried on by the step)
        // against the time that passed since the tick before. Off by 0 at every tick is perfectly even motion.
        double shown_time = 0, plain_time = 0, shown_off = 0, plain_off = 0; int64_t shown_tick = 0; uint64_t pace_samples = 0;
        uint64_t ticks = 0, age_samples = 0, captured_copy = 0;
        uint32_t captures = 0;
        double age_sum = 0, age_max = 0;
        std::printf("presenter mode=%s generation=%u space=%u, eyes=%ux%u\n", options.fake ? "synthetic (no OpenXR instance)" : "OpenXR D3D12", host.generation, host.space_generation, host.width, host.height);
        if (options.fake && options.asymmetric) std::printf("synthetic asymmetric optics: horizontal tangent shifts left=-0.12 right=+0.12\n");
        try {
            while (!InterlockedCompareExchange(&interrupted, 0, 0)) {
                const LONG request = InterlockedExchange(&header.requests, 0);
                // Quit, or the game gone: the session ends as OpenXR has it (asked to, the runtime stops it, poll ends it and
                // then answers false), with a few seconds for a runtime that does not.
                const bool game_gone = game && WaitForSingleObject(game.get(), 0) == WAIT_OBJECT_0;
                if (((request & vr::Quit) || game_gone) && !leave_by) {
                    if (game_gone) std::printf("the game has closed\n");
                    if (!xr || !xr->running() || !xr->leave()) break;
                    leave_by = vr::qpc_now() + 3 * frequency.QuadPart;
                }
                if (leave_by && vr::qpc_now() > leave_by) break;
                if(request & vr::Restart) {
                    vr::ProducerState requested{};
                    if(vr::snapshot(header.producer_sequence,header.producer,requested) && requested.pid &&
                        requested.host_generation==host.generation && std::isfinite(requested.panel.scale) &&
                        requested.panel.scale>=.25f && requested.panel.scale<=1.5f) {
                        options.scale=requested.panel.scale;restart=true;
                        std::printf("restarting presenter at eye scale %.3f\n",options.scale);break;
                    }
                }
                if (request & vr::Disable) { wanted = false; gpu.invalidate_frame(); }
                if (request & vr::Enable) { wanted = true; ++host.space_generation; gpu.invalidate_frame(); }
                if (xr && !xr->poll()) break;
                const bool running = !xr || xr->running();
                if (xr && running) xr->begin();
                if (request & vr::Recenter) recenter_pending = true;
                if (recenter_pending) {
                    const bool centered = xr ? running && xr->recenter() : true;
                    if (centered) {
                        if (!xr) { options.yaw = 0; options.x = 0; }
                        recenter_pending = false;
                        ++host.space_generation; gpu.invalidate_frame();
                        std::printf("recenter space generation %u\n", host.space_generation);
                    }
                }
                bool pose_valid = true;
                if (xr) pose_valid = running && xr->locate(host);
                else { fake_eyes(host, options, double(vr::qpc_now() - start) / frequency.QuadPart); host.display_time = static_cast<int64_t>((vr::qpc_now() - start) * 1e9 / frequency.QuadPart); }
                host.qpc = vr::qpc_now(); host.enabled = wanted && running && pose_valid && !recenter_pending;
                vr::publish(header.host_sequence, header.host, host);
                vr::ProducerState state{};
                if (vr::snapshot(header.producer_sequence, header.producer, state) && state.pid && state.host_generation == host.generation) {
                    if (!connected || state.pid != producer.pid || state.generation != producer.generation) {
                        if (state.width != host.width || state.height != host.height || state.format != host.format)
                            throw std::runtime_error("producer differs from negotiated headset image size/format");
                        InterlockedExchange(&header.consumer_generation, 0);
                        game.reset(OpenProcess(SYNCHRONIZE, FALSE, state.pid));
                        if (!game) std::printf("the game (process %u) cannot be watched: the presenter will not end with it\n", state.pid);
                        gpu.connect(state); producer = state; producer.panel.revision=0; connected = true;
                        for (auto &slot : header.slots) InterlockedExchange(&slot.state, vr::Free);
                        InterlockedExchange(&header.consumer_generation, static_cast<LONG>(state.generation));
                    }
                }
                if(connected && vr::snapshot(header.producer_sequence,header.producer,state) &&
                    state.pid==producer.pid && state.generation==producer.generation && state.panel.revision &&
                    state.panel.revision!=producer.panel.revision) {
                    const auto &p=state.panel;
                    if(std::isfinite(p.distance) && p.distance>=.5f && p.distance<=5 &&
                        std::isfinite(p.angle) && p.angle>=20 && p.angle<=140 &&
                        std::isfinite(p.down) && p.down>=-60 && p.down<=60) {
                        if(xr){xr->ui_distance=p.distance;xr->ui_width_degrees=p.angle;xr->ui_down_degrees=p.down;}
                        std::printf("panel settings revision=%u distance=%.3f angle=%.3f tilt=%.3f\n",p.revision,p.distance,p.angle,p.down);
                    }
                    producer.panel=state.panel;
                }
                if (connected && state.pid == producer.pid && state.generation == producer.generation && (state.warp != 0) != warp_wanted) {
                    warp_wanted = state.warp != 0;
                    std::printf("spacewarp %s (the game's setting)\n", warp_wanted ? "on" : "off");
                }
                if (connected) { gpu.release_completed(header); gpu.consume(header, host.space_generation); }
                const bool warping = warp_wanted && gpu.have_frame() && gpu.warp_pictures(gpu.current());
                if (gpu.have_frame() && gpu.copied != warp_copy) {   // a new frame: its delay, and now and then the self-check
                    warp_copy = gpu.copied;
                    const double sample = double(host.qpc - gpu.frame().render_qpc);
                    latency = latency_known ? latency + .1 * (sample - latency) : sample; latency_known = true;
                    if (warping && ++fresh_frames % 8 == 0) warp.self_check(gpu, host.units_per_metre);
                }
                double age = 0;
                if (gpu.have_frame()) {
                    age = double(vr::qpc_now() - gpu.frame().render_qpc) * 1000 / frequency.QuadPart;
                }
                const bool visible = host.enabled && gpu.have_frame() && age >= 0 && age < 500;
                if (options.hud) {
                    hud.frame(layout, visible);
                    if (hud.take_reset()) { layout.reset(); layout.changed = true; }
                    if (gpu.have_frame()) { const auto &up = gpu.frame().world_up; layout.stand(hud.room_level() ? vrhost::Vec{0, 1, 0} : vrhost::Vec{up[0], up[1], up[2]}); }
                    host.pad = xr && running && pose_valid ? xr->input(hud, layout, host) : !xr && !options.pad.empty() ? pad_file(options.pad) : vr::Pad{};
                    if (xr && xr->take_recenter()) recenter_pending = true;
                    if (layout.changed) { layout.changed = false; layout.save(options.hud_layout.c_str()); }
                    if (!options.hud_dump.empty() && DeleteFileW((options.hud_dump + L"-now").c_str())) dump_hud(options.hud_dump, hud, layout);
                }
                if (visible) { age_sum += age; age_max = std::max(age_max, age); ++age_samples; }
                // (`--capture-flag`: a file that, once there, asks for this tick's pictures: the frame and, warped, what is shown;
                // with spacewarp also its check's: the frame before, and it warped to this frame's poses and time)
                const bool asked = !options.capture_flag.empty() && gpu.have_frame() && DeleteFileW(options.capture_flag.c_str());
                const auto prefix = options.capture + L"-" + std::to_wstring(captures + 1);
                if (asked && warping && warp.self_check(gpu, host.units_per_metre)) {
                    warp.capture(gpu, prefix + L"-check"); gpu.capture(prefix + L"-before", int(gpu.current() ^ 1));
                }
                vr::Eye shown[2];
                std::memcpy(shown, gpu.frame().eyes, sizeof shown);
                bool warped = false;
                if (warping && visible && (!xr || (running && xr->should_render()))) {
                    const auto &f = gpu.frame();
                    const double between = double(f.render_qpc - f.previous_qpc);
                    double step = 0;
                    if (f.previous_qpc && between > 0 && between < .25 * double(frequency.QuadPart))
                        step = std::clamp((double(host.qpc - f.render_qpc) - latency) / between, -.5, 1.25);
                    if (!options.warp) step = 0;   // (unmoved: the frame's own poses, its names laid over)
                    warp.draw(gpu, gpu.current(), options.warp ? host.eyes : f.eyes, float(step), host.units_per_metre);
                    std::memcpy(shown, options.warp ? host.eyes : f.eyes, sizeof shown);
                    warped = true; ++warped_ticks;
                    const double at = double(f.render_qpc) + step * between, plain = double(f.render_qpc);
                    if (shown_tick) {
                        const double tick = double(host.qpc - shown_tick), ms = 1000. / double(frequency.QuadPart);
                        shown_off += std::abs((at - shown_time) - tick) * ms; plain_off += std::abs((plain - plain_time) - tick) * ms; ++pace_samples;
                    }
                    shown_time = at; plain_time = plain; shown_tick = host.qpc;
                } else shown_tick = 0;
                if ((captures < options.capture_frames && gpu.have_frame() && gpu.copied != captured_copy) || asked) {
                    captured_copy = gpu.copied; ++captures;
                    gpu.capture(prefix);
                    if (warped) warp.capture(gpu, prefix);
                }
                if (xr && running) xr->end(gpu, visible, warped ? warp.output() : gpu.eyes(), shown, options.hud ? &hud : nullptr, layout, options.hud_alone);
                if (visible && (!xr || (running && xr->should_render()))) { ++host.presented; if (warped) ++host.warped; }   // (the game's frame rate box)
                if (ticks % 900 == 899) { warp.collect(gpu); warp.report(false); }
                ++ticks;
                if ((options.frames && ticks >= options.frames) || (options.duration > 0 && double(vr::qpc_now() - start) / frequency.QuadPart >= options.duration)) break;
                if (!xr || !running) Sleep(11);
            }
            if (!options.capture.empty() && options.capture_flag.empty()) gpu.capture(options.capture);
            gpu.idle(); if (connected) gpu.release_completed(header);
        } catch (...) {
            InterlockedExchange(&header.consumer_generation, 0);
            host.enabled = 0; host.pid = 0; vr::publish(header.host_sequence, header.host, host); throw;
        }
        InterlockedExchange(&header.consumer_generation, 0);
        host.enabled = 0; host.pid = 0; vr::publish(header.host_sequence, header.host, host);
        std::printf("presenter ticks=%llu copied=%llu discarded=%llu image_age_mean_ms=%.3f max_ms=%.3f warped=%llu\n",
            ticks, gpu.copied, gpu.dropped, age_samples ? age_sum / age_samples : 0, age_max, warped_ticks);
        warp.collect(gpu); warp.report(true);
        if (pace_samples) std::printf("spacewarp pacing over %llu ticks: the world's motion off even by %.2f ms a tick on average, %.2f ms without the warp\n", pace_samples, shown_off / pace_samples, plain_off / pace_samples);
        if (xr) std::printf("layers in one frame: up to %u\n", xr->most_layers);
        gpu.idle(); xr.reset();
        if(!restart)return 0;
        }

    } catch (const std::exception &e) { std::fprintf(stderr, "VR presenter: %s\n", e.what()); return 1; }
}

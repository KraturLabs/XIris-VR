#pragma once
#include "controls.hpp"
#include "hud_layout.hpp"
#include "../vr/hud.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace xi12::vrhost {
// The HUD's panels as pictures. A thread of its own reads what the game's add-on shares (src/vr/hud.hpp) and draws a
// panel again when something on it changed; the frame loop only picks up finished pictures.
class Hud {
public:
    // Pictures as the headset's compositor takes a quad: premultiplied in linear light, sRGB-encoded, BGRA.
    struct Shown { bool shown = false; float used = 1; unsigned serial = 0; std::vector<uint32_t> pixels; };
    ~Hud() { stop(); }
    void start();
    void stop();
    static unsigned width(int panel);
    static unsigned height(int panel);
    // Frame loop: the panels' state into `layout`; `drawn`: something shows them (the add-on is told).
    void frame(Layout &layout, bool drawn);
    // A newer picture than `serial`, if there is one.
    bool picture(int panel, unsigned &serial, std::vector<uint32_t> &pixels);
    void click(int panel, float u, float v);
    void scroll(float lines);
    void point(int panel, bool held);   // the panel a controller points at or holds (-1: none): its frame lights up
    void controls(const Controls::View *);   // the Controls panel as it is now; null: closed
    void hint(const std::string &opener);     // the hint card: the control that opens the Controls panel; empty: no card
    void toggle() { hidden_ = !hidden_; }
    bool take_reset() { return reset_.exchange(false); }
    bool room_level() const { return room_level_; }
private:
    struct Line { uint8_t kind; std::wstring time, text; };
    void run();
    bool open();
    std::thread thread_;
    std::atomic<bool> stop_{false}, reset_{false}, hidden_{false}, room_level_{false};
    std::mutex mutex_;
    Shown shown_[panel_count];
    // What the controllers did (under the mutex).
    int lit_ = -1, tab_ = 0;
    bool held_ = false, controls_open_ = false;
    float scroll_ = 0;
    Controls::View controls_;
    std::string hint_;
    HANDLE mapping_ = nullptr;
    std::atomic<vr::hud::Shared *> shared_{nullptr};
    std::deque<Line> lines_;
};
} // namespace xi12::vrhost

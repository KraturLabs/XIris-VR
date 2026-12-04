#pragma once

// The controllers' own mapping, set on the Controls panel: each control of each hand, for each kind of controller, to a
// gamepad button, a stick or a headset action, and a second set while Shift is held. Plain numbers only (no OpenXR, no
// drawing), so tests/vr-hud-test.cpp can check it.
#include "../../xiris/src/vr/transport.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace xi12::vrhost {
// What a control does. A pad button does in the game what the game's own gamepad settings say.
enum Target : uint8_t { None, PadA, PadB, PadX, PadY, PadLB, PadRB, PadLT, PadRT, PadBack, PadStart, PadLS, PadRS, DpadUp, DpadDown,
    DpadLeft, DpadRight, LeftStick, RightStick, ShowHide, Recenter, Shift, target_count, Unset = 255 };
inline constexpr const char *target_names[target_count] = {"none", "a", "b", "x", "y", "lb", "rb", "lt", "rt", "back", "start", "ls", "rs",
    "dpad-up", "dpad-down", "dpad-left", "dpad-right", "left-stick", "right-stick", "show-hide", "recenter", "shift"};
inline constexpr const char *target_labels[target_count] = {"", "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Back", "Start",
    "LS", "RS", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Left stick", "Right stick",
    "Show or hide panels", "Recenter", "Shift (modifier)"};
inline constexpr uint16_t target_bits[target_count] = {0, 0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0, 0, 0x20, 0x10, 0x40, 0x80, 1, 2, 4, 8};   // XInput's
inline bool is_stick(int t) { return t == LeftStick || t == RightStick; }

// What the game does with each pad button: its gamepad settings (padsin000, XInput mode), a game action a slot holding the
// button's number (docs.ashitaxi.com, "Configurations": the slots and XInput's numbers; 32/33 the left stick's axes, 35/36
// the right's, negative: reversed). The same as the FFXI Config tool's XInput layout by default.
inline constexpr const char default_pad_layout[] = "8,9,13,12,10,0,1,3,2,15,-1,-1,14,-33,-33,32,32,-36,-36,35,35,6,7,5,4,11,-1";
inline void game_actions(const char *padsin, std::string (&names)[target_count]) {
    static constexpr const char *slots[] = {"Auto-run", "Macros (Ctrl)", "1st/3rd person", "Macros (Alt)", "Heal, lock target", "Cancel",
        "Main menu", "Confirm", "Active window", "Hide windows", "Menu with stick", "Camera with stick", "Logout", "Move", "Move", "Move",
        "Move", "Camera", "Camera", "Camera", "Camera", "Menu/target up", "Menu/target down", "Menu/target left", "Menu/target right",
        "Screenshot", "Switch stick use"};
    static constexpr Target buttons[16] = {PadB, PadX, PadY, PadA, DpadRight, DpadLeft, DpadUp, DpadDown, PadLB, PadLT, PadLS, PadRB, PadRT, PadRS, PadStart, PadBack};
    for (auto &n : names) n.clear();
    const char *at = padsin;
    for (const char *slot : slots) {
        if (!at || !*at) break;
        const int v = std::atoi(at), a = std::abs(v);
        const Target t = v >= 0 && v < 16 ? buttons[v] : a == 32 || a == 33 ? LeftStick : a == 35 || a == 36 ? RightStick : None;
        if (t != None && names[t].find(slot) == std::string::npos) names[t] += (names[t].empty() ? "" : " / ") + std::string(slot);
        at = std::strchr(at, ',');
        if (at) ++at;
    }
}
// The game's gamepad settings as the FFXI Config tool keeps them in the registry, in XInput mode (padmode000's sixth
// flag); else the usual ones.
// shortcut: under Ashita the launch profile's padsin000 is the game's and is not read here; read it in the game (XIris) if
// the names come out wrong there.
inline std::string game_pad_layout() {
    for (const char *region : {"PlayOnlineUS", "PlayOnline", "PlayOnlineEU"}) {
        const std::string key = std::string("SOFTWARE\\WOW6432Node\\") + region + "\\SquareEnix\\FinalFantasyXI";
        char mode[64]{}, sin[512]{};
        DWORD m = sizeof mode, s = sizeof sin;
        if (RegGetValueA(HKEY_LOCAL_MACHINE, key.c_str(), "padmode000", RRF_RT_REG_SZ, nullptr, mode, &m) ||
            RegGetValueA(HKEY_LOCAL_MACHINE, key.c_str(), "padsin000", RRF_RT_REG_SZ, nullptr, sin, &s)) continue;
        const char *xinput = std::strrchr(mode, ',');
        if (xinput && !std::strcmp(xinput, ",1") && std::strchr(sin, ',')) return sin;
    }
    return default_pad_layout;
}

// A hand's controls. A stick or trackpad moves a stick. A trackpad pressed: where it is pressed says which control it is
// (the middle, or an edge: up, down, left, right, in that order after it). A stick's click is one, wherever it is held
// (clicks of a stick pushed aside moved the player as well). A stick pushed to an edge is a button only in the Shift set,
// so without Shift a stick always moves.
enum Control : uint8_t { Trigger, Grip, Lower, Upper, Menu, Stick, StickUp, StickDown, StickLeft, StickRight, StickClick,
    Trackpad, PadClick, PadClickUp, PadClickDown, PadClickLeft, PadClickRight, control_count };
inline constexpr const char *control_names[control_count] = {"trigger", "grip", "lower", "upper", "menu", "stick", "stick-up", "stick-down",
    "stick-left", "stick-right", "stick-click", "trackpad", "trackpad-click", "trackpad-click-up", "trackpad-click-down", "trackpad-click-left",
    "trackpad-click-right"};
inline bool is_move(int c) { return c == Stick || c == Trackpad; }
inline bool is_push(int c) { return c >= StickUp && c <= StickRight; }
// Where a stick or trackpad is held: 1 up, 2 down, 3 left, 4 right; 0 near the middle, if that counts.
inline int zone(float x, float y, bool middle) {
    if (middle && x * x + y * y < .25f) return 0;
    return std::fabs(x) > std::fabs(y) ? (x < 0 ? 3 : 4) : (y > 0 ? 1 : 2);
}

// The controllers we know, an OpenXR interaction profile a row: the inputs under /user/hand/<side>/input/ (a pair: left,
// right), the names of its two face buttons, and the mapping it starts with (lines as in its file, after `common`).
// (The Index controller's squeeze/value says how far the fingers are round it, which a hand that holds it always is.)
struct Profile {
    const char *path, *label, *file;
    const char *trigger, *grip, *lower[2], *upper[2], *menu[2], *stick, *stick_click, *pad, *pad_click;
    const char *lower_label[2], *upper_label[2];
    const char *defaults;
};
inline constexpr const char common_defaults[] = "left trigger lt\nright trigger rt\nleft grip lb\nright grip rb\n";
inline constexpr Profile profiles[] = {
    {"/interaction_profiles/valve/index_controller", "Valve Index", "index", "trigger/value", "squeeze/force", {"a/click", "a/click"},
        {"b/click", "b/click"}, {}, "thumbstick", "thumbstick/click", "trackpad", "trackpad/force", {"A", "A"}, {"B", "B"},
        "left lower x\nleft upper y\nright lower a\nright upper b\nleft stick left-stick\nright stick right-stick\nleft stick-click show-hide\n"
        "right stick-click rs\nleft trackpad-click-up dpad-up\nleft trackpad-click-down dpad-down\nleft trackpad-click-left dpad-left\n"
        "left trackpad-click-right dpad-right\nright trackpad-click-up start\nright trackpad-click-down back\n"},
    {"/interaction_profiles/htc/vive_controller", "HTC Vive", "vive", "trigger/value", "squeeze/click", {}, {}, {"menu/click", "menu/click"},
        nullptr, nullptr, "trackpad", "trackpad/click", {}, {},
        "left trackpad left-stick\nright trackpad right-stick\nleft menu show-hide\nright menu rs\nleft trackpad-click x\nright trackpad-click a\n"
        "left trackpad-click-up dpad-up\nleft trackpad-click-down dpad-down\nleft trackpad-click-left dpad-left\nleft trackpad-click-right dpad-right\n"
        "right trackpad-click-up start\nright trackpad-click-down back\n"},
    {"/interaction_profiles/oculus/touch_controller", "Touch (Quest, Rift)", "touch", "trigger/value", "squeeze/value", {"x/click", "a/click"},
        {"y/click", "b/click"}, {"menu/click", nullptr}, "thumbstick", "thumbstick/click", nullptr, nullptr, {"X", "A"}, {"Y", "B"},
        "left lower x\nleft upper y\nright lower a\nright upper b\nleft stick left-stick\nright stick right-stick\nleft stick-click show-hide\n"
        "right stick-click rs\nleft menu shift\nshift right stick-up dpad-up\nshift right stick-down dpad-down\nshift right stick-left dpad-left\n"
        "shift right stick-right dpad-right\nshift right lower start\nshift right upper back\n"},
    {"/interaction_profiles/microsoft/motion_controller", "Windows Mixed Reality", "wmr", "trigger/value", "squeeze/click", {}, {},
        {"menu/click", "menu/click"}, "thumbstick", "thumbstick/click", "trackpad", "trackpad/click", {}, {},
        "left menu y\nright menu b\nleft stick left-stick\nright stick right-stick\nleft stick-click show-hide\nright stick-click rs\n"
        "left trackpad-click x\nright trackpad-click a\nleft trackpad-click-up dpad-up\nleft trackpad-click-down dpad-down\n"
        "left trackpad-click-left dpad-left\nleft trackpad-click-right dpad-right\nright trackpad-click-up start\nright trackpad-click-down back\n"},
    {"/interaction_profiles/khr/simple_controller", "Simple controller", "simple", "select/click", nullptr, {}, {}, {"menu/click", "menu/click"},
        nullptr, nullptr, nullptr, nullptr, {}, {}, "left menu show-hide\nright menu rs\n"}};
inline constexpr int profile_count = int(sizeof profiles / sizeof *profiles);
inline bool has(const Profile &p, int hand, int c) {
    switch (c) {
    case Trigger: return p.trigger; case Grip: return p.grip; case Lower: return p.lower[hand]; case Upper: return p.upper[hand];
    case Menu: return p.menu[hand];
    default: return c < Trackpad ? (c < StickClick ? p.stick : p.stick_click) : (c == Trackpad ? p.pad : p.pad_click);
    }
}
// What a controller has, on each hand, for the panel: a line each, "# " a heading, "- " an item, else a paragraph.
inline std::string about(const Profile &p) {
    std::string s = "# Buttons\n";
    if (p.lower[0] && p.lower[1] && !std::strcmp(p.lower_label[0], p.lower_label[1])) s += std::string("- ") + p.lower_label[0] + " and " + p.upper_label[0] + "\n";
    else if (p.lower[0] && p.lower[1])
        s += std::string("- ") + p.lower_label[0] + " and " + p.upper_label[0] + " (left), " + p.lower_label[1] + " and " + p.upper_label[1] + " (right)\n";
    if (p.menu[0]) s += p.menu[1] ? "- Menu\n" : "- Menu (left)\n";
    s += p.grip ? "- Trigger\n- Grip\n" : "- Trigger\n";
    if (p.stick) s += "# Thumbstick\n- Analog movement\n- Click\n- Pushed to a side, with Shift held\n";
    if (p.pad) s += "# Trackpad\n- Analog movement, touched\n- Center click\n- Top, bottom, left and right clicks\n";
    const std::string b = p.lower[1] ? p.lower_label[1] : "Menu";
    return s + "# Shift modifier\nAssign a control as Shift to unlock a second set of bindings. Hold Shift while using another control to "
        "activate its secondary binding.\nFor example, " + b + " could confirm a selection, while Shift + " + b + " could open the main menu.";
}

// The Controls panel, in its own units: a title and a line, a row a target in two columns, what the controller has to
// their right, then its two buttons.
inline constexpr float controls_width = 1420, controls_height = 680, controls_top = 96, controls_row = 40, controls_column = 520,
    controls_about = 20 + 2 * controls_column + 30;
inline constexpr int controls_rows = 11;
inline void controls_row_at(int target, float &x, float &y) {
    x = 20 + float((target - 1) / controls_rows) * controls_column; y = controls_top + float((target - 1) % controls_rows) * controls_row;
}
struct ControlsHit { enum Kind { Nothing, Row, Clear, Defaults, Done } kind = Nothing; int target = 0; };
inline ControlsHit controls_hit(float x, float y) {
    if (y >= controls_height - 64) return {x < 240 ? ControlsHit::Defaults : x > controls_width - 240 ? ControlsHit::Done : ControlsHit::Nothing};
    for (int t = 1; t < target_count; ++t) {
        float rx, ry; controls_row_at(t, rx, ry);
        if (x >= rx && x < rx + controls_column && y >= ry && y < ry + controls_row) return {x >= rx + controls_column - 48 ? ControlsHit::Clear : ControlsHit::Row, t};
    }
    return {};
}

class Controls {
public:
    // A hand this frame: its controls (a trigger or grip pressed past its point), its stick and trackpad (-1 to 1), and what
    // the panels leave it: `busy`, it carries a panel and does nothing else; a trigger or grip press that is a panel's; a
    // stick that scrolls the chat.
    struct Hand {
        bool valid = false, busy = false, trigger_free = true, grip_free = true, stick_free = true;
        bool trigger = false, grip = false, lower = false, upper = false, menu = false, stick_click = false, pad_click = false;
        float stick[2]{}, pad[2]{};
    };
    struct Out { vr::Pad pad{}; bool toggle = false, recenter = false; };
    // The panel: each target's controls and what it does in the game, the controller and what it has, a line on what
    // happens now.
    struct View { std::string controller, about, note; int listening = -1; std::string rows[target_count], games[target_count]; };
    static constexpr float hold_seconds = 1.5f, listen_seconds = 8;

    Controls() { clear(); game_actions(default_pad_layout, games_); }
    // What the pad buttons do in the game: its gamepad settings (padsin000).
    void game_names(const char *padsin) { game_actions(padsin, games_); ++revision_; }
    std::string name(int t) const { return games_[t].empty() ? target_labels[t] : games_[t] + " (" + target_labels[t] + ")"; }
    int profile() const { return profile_; }
    bool open() const { return open_; }
    bool listening() const { return listening_ >= 0; }
    unsigned revision() const { return revision_; }
    bool changed = false;   // a mapping of the player's own: save it
    Target at(int shift, int hand, int c) const { return map_[shift][hand][c]; }

    // The controller, and its mapping: its file's text, or the one it starts with (null).
    void use(int profile, const char *text) {
        profile_ = profile; clear(); forget(); listening_ = -1; note_.clear(); ++revision_;
        if (profile < 0) return;
        if (text) apply(text); else { apply(common_defaults); apply(profiles[profile].defaults); }
        if (!count(ShowHide)) {   // (the control that opens this panel is always there)
            Controls start; start.use(profile, nullptr);
            for (int h = 0; h < 2; ++h) for (int c = 0; c < control_count; ++c) if (start.map_[0][h][c] == ShowHide) map_[0][h][c] = ShowHide;
        }
    }
    // Lines "[shift] left|right <control> <target>"; others are left out. Returns the lines taken.
    int apply(const char *text) {
        int taken = 0;
        if (profile_ < 0) return 0;
        for (const char *line = text; line && *line;) {
            const char *end = std::strchr(line, '\n');
            const std::string one(line, end ? end : line + std::strlen(line));
            line = end ? end + 1 : nullptr;
            char w[4][24]{};
            const int n = sscanf_s(one.c_str(), "%23s %23s %23s %23s", w[0], 24u, w[1], 24u, w[2], 24u, w[3], 24u);
            const int shift = n == 4 && !std::strcmp(w[0], "shift");
            if (n != 3 + shift || w[0][0] == '#') continue;
            const int hand = !std::strcmp(w[shift], "right") ? 1 : !std::strcmp(w[shift], "left") ? 0 : -1;
            const int c = find(control_names, w[shift + 1]), t = find(target_names, w[shift + 2]);
            if (hand < 0 || c < 0 || t < 0 || !has(profiles[profile_], hand, c) || (t != None && is_stick(t) != is_move(c)) || (shift && t == Shift) ||
                (!shift && is_push(c))) continue;
            map_[shift][hand][c] = Target(t); ++taken;
        }
        return taken;
    }
    // The mapping as its file has it.
    std::string text() const {
        if (profile_ < 0) return {};
        std::string s = std::string("# XIris VR controls: ") + profiles[profile_].label + ". A line: [shift] left|right <control> <what it does>.\n"
            "# Set on the Controls panel (hold the Show or hide panels control); delete this file for the controls it starts with.\n";
        for (int shift = 0; shift < 2; ++shift) for (int h = 0; h < 2; ++h) for (int c = 0; c < control_count; ++c) {
            const Target t = map_[shift][h][c];
            if (has(profiles[profile_], h, c) && t != (shift ? Unset : None))
                s += std::string(shift ? "shift " : "") + (h ? "right " : "left ") + control_names[c] + " " + target_names[t] + "\n";
        }
        return s;
    }
    void show(bool on) { if (open_ != on) { open_ = on; listening_ = -1; note_.clear(); forget(); ++revision_; } }

    // One frame of both hands. A press takes what its control does when it starts (Shift held then or not) and keeps it
    // until it ends; while the panel is open the game gets nothing.
    Out frame(const Hand (&in)[2], float seconds) {
        Out out;
        bool shift = false;
        for (const auto &hand : held_) for (const Target t : hand) shift |= t == Shift;
        recenter_ = false;
        for (int h = 0; h < 2; ++h) {
            const Hand &c = in[h];
            if (c.valid) out.pad.active = 1;
            const bool on = c.valid && !c.busy;
            const float stick = std::hypot(c.stick[0], c.stick[1]), pad = std::hypot(c.pad[0], c.pad[1]);
            const bool now[source_count] = {on && c.trigger && c.trigger_free, on && c.grip && c.grip_free, on && c.lower, on && c.upper, on && c.menu,
                on && stick > (down_[h][Push] ? .4f : .6f), on && c.stick_click, on && c.pad_click, on && pad > (down_[h][PadPush] ? .4f : .6f)};
            for (int s = 0; s < source_count; ++s) {
                if (now[s] && !down_[h][s]) press(h, s, c, shift);
                else if (!now[s]) held_[h][s] = None;
                down_[h][s] = now[s];
            }
        }
        out.recenter = recenter_;
        bool showing = false;   // a tap of Show or hide shows or hides the panels; held, it opens or closes this panel
        for (const auto &hand : held_) for (const Target t : hand) showing |= t == ShowHide;
        if (showing && (hold_ += seconds) >= hold_seconds && !fired_) { fired_ = true; show(!open_); }
        if (!showing) { out.toggle = hold_ > 0 && !fired_ && !open_; hold_ = 0; fired_ = false; }
        if (listening_ >= 0) {   // (the panel counts the seconds down)
            const int was = int(listen_left_);
            listen_left_ -= seconds;
            if (listen_left_ <= 0) listening_ = -1;
            if (listening_ < 0 || int(listen_left_) != was) ++revision_;
        }
        if (open_) return out;
        for (int h = 0; h < 2; ++h) {
            const Hand &c = in[h];
            if (!c.valid || c.busy) continue;
            for (const Target t : held_[h]) { out.pad.buttons |= target_bits[t]; if (t == PadLT || t == PadRT) out.pad.trigger[t == PadRT] = 255; }   // (to the game any pull is a press)
            for (int pad = 0; pad < 2; ++pad) {
                const Target t = resolve(h, pad ? Trackpad : Stick, shift);
                const float *v = pad ? c.pad : c.stick;
                const int click = pad ? PadClickSource : StickClickSource;
                // A trackpad pressed at an edge, or a stick whose pushes are buttons, does not walk or turn the camera as well.
                if (!is_stick(t) || !c.stick_free || (down_[h][click] && slot_[h][click] != (pad ? PadClick : StickClick)) ||
                    (!pad && (pushes(h, shift) || held_[h][Push] != None)) ||
                    std::hypot(v[0], v[1]) <= .12f) continue;
                int16_t *to = t == LeftStick ? out.pad.left : out.pad.right;
                to[0] = int16_t(32767 * std::clamp(v[0], -1.f, 1.f)); to[1] = int16_t(32767 * std::clamp(v[1], -1.f, 1.f));
            }
        }
        return out;
    }
    // A click on the panel, in its units.
    void click(float x, float y) {
        const auto hit = controls_hit(x, y);
        if (profile_ < 0 && hit.kind != ControlsHit::Done) return;
        if (hit.kind == ControlsHit::Row) { listening_ = hit.target; listen_left_ = listen_seconds; note_.clear(); }
        else if (hit.kind == ControlsHit::Clear && hit.target == ShowHide) note_ = "Show or hide panels opens this panel: give it another control to move it.";
        else if (hit.kind == ControlsHit::Clear) {
            for (int shift = 0; shift < 2; ++shift) for (auto &hand : map_[shift]) for (Target &t : hand) if (t == hit.target) t = shift ? Unset : None;
            changed = true; note_ = name(hit.target) + " has no control now.";
        } else if (hit.kind == ControlsHit::Defaults && profile_ >= 0) { use(profile_, nullptr); show(true); changed = true; note_ = "Back to the controls it starts with."; }
        else if (hit.kind == ControlsHit::Done) show(false);
        else return;
        ++revision_;
    }
    View view() const {
        View v;
        v.controller = profile_ >= 0 ? profiles[profile_].label : "No controllers seen yet";
        v.listening = listening_;
        v.note = listening_ == Shift ? "Press what you want for Shift: while you hold it, other controls do their Shift actions  " +
                std::to_string(int(std::ceil(listen_left_))) :
            listening_ >= 0 ? (is_stick(listening_) ? "Move the stick or trackpad you want for " : "Press or click what you want for ") + name(listening_) +
                (is_stick(listening_) || profile_ < 0 || !profiles[profile_].stick ? ". Hold Shift as well for the Shift set." :
                    ". Hold Shift as well for the Shift set, where a stick pushed aside counts too.") +
                "  " + std::to_string(int(std::ceil(listen_left_))) :
            !note_.empty() ? note_ : "Point at a row and pull the trigger, then use the control you want for it. Hold Show or hide panels to close.";
        for (int t = 0; t < target_count; ++t) v.games[t] = games_[t];
        if (profile_ < 0) return v;
        v.about = about(profiles[profile_]);
        for (int shift = 0; shift < 2; ++shift) for (int h = 0; h < 2; ++h) for (int c = 0; c < control_count; ++c) {
            const Target t = map_[shift][h][c];
            if (t == None || t == Unset || !has(profiles[profile_], h, c)) continue;
            auto &row = v.rows[t];
            row += (row.empty() ? "" : ", ") + label(shift, h, c);
        }
        return v;
    }
    // The control that opens this panel (the first, without Shift) and its hand; none: empty, -1.
    std::string opener(int &hand) const {
        hand = -1;
        if (profile_ >= 0) for (int h = 0; h < 2; ++h) for (int c = 0; c < control_count; ++c)
            if (map_[0][h][c] == ShowHide && has(profiles[profile_], h, c)) { hand = h; return label(0, h, c); }
        return {};
    }
    std::string label(int shift, int hand, int c) const {
        std::string name = c == Lower ? profiles[profile_].lower_label[hand] : c == Upper ? profiles[profile_].upper_label[hand] : control_names[c];
        std::replace(name.begin(), name.end(), '-', ' ');
        return (shift ? "Shift + " : "") + std::string(hand ? "Right " : "Left ") + name;
    }

private:
    // What a press comes from: the buttons (the controls of those numbers), a stick pushed to an edge, a click of the stick
    // or trackpad, and the trackpad pushed (only to answer the panel: the trackpad as a stick).
    enum Source { Push = Menu + 1, StickClickSource, PadClickSource, PadPush, source_count };
    template<size_t N> static int find(const char *const (&names)[N], const char *name) {
        for (size_t i = 0; i < N; ++i) if (!std::strcmp(names[i], name)) return int(i);
        return -1;
    }
    void clear() { for (int shift = 0; shift < 2; ++shift) for (auto &hand : map_[shift]) for (Target &t : hand) t = shift ? Unset : None; }
    void forget() { for (auto &hand : held_) for (Target &t : hand) t = None; }   // (a press under way does nothing more)
    int count(Target t) const { int n = 0; for (const auto &hand : map_[0]) for (const Target m : hand) n += m == t; return n; }
    Target resolve(int h, int c, bool shift) const { return shift && map_[1][h][c] != Unset ? map_[1][h][c] : map_[0][h][c]; }
    bool pushes(int h, bool shift) const {
        for (int c = StickUp; c <= StickRight; ++c) if (resolve(h, c, shift) != None) return true;
        return false;
    }
    void press(int h, int s, const Hand &c, bool shift) {
        const float *v = s == PadClickSource ? c.pad : c.stick;
        int slot = s <= Menu ? s : s == Push ? Stick + zone(v[0], v[1], false) : s == PadPush ? Trackpad : s == StickClickSource ? StickClick :
            PadClick + zone(v[0], v[1], true);
        held_[h][s] = None;
        if (listening_ >= 0) {
            if (listening_ != Shift && map_[0][h][slot] == Shift) held_[h][s] = Shift;   // held for the Shift set
            else listen(h, s, slot, shift);
            return;
        }
        Target t = resolve(h, slot, shift);
        if (t == None && s == PadClickSource) {   // a part of a trackpad without its own: the middle's, or the nearest edge's
            slot = slot == PadClick ? PadClick + zone(v[0], v[1], false) : PadClick;
            t = resolve(h, slot, shift);
        }
        slot_[h][s] = slot;
        if (s == PadPush || is_stick(t)) return;
        held_[h][s] = t;
        recenter_ |= t == Recenter;
    }
    void listen(int h, int s, int slot, bool shift) {
        const Target t = Target(listening_);
        if (is_stick(t) ? s != Push && s != PadPush : s == PadPush) return;
        if (is_stick(t)) slot = s == Push ? Stick : Trackpad;
        const int layer = shift && t != Shift;
        if (s == Push && !is_stick(t) && !layer) return;   // (a stick pushed aside is a button only with Shift)
        listening_ = -1; ++revision_;
        if (!layer && map_[0][h][slot] == ShowHide && t != ShowHide && count(ShowHide) == 1) {
            note_ = label(0, h, slot) + " opens this panel: give Show or hide panels another control first.";
            return;
        }
        map_[layer][h][slot] = t;
        if (is_stick(t) && slot == Stick) for (int c = StickUp; c <= StickRight; ++c) map_[layer][h][c] = layer ? Unset : None;   // (it walks again)
        changed = true;
        note_ = label(layer, h, slot) + " is now " + name(t) + ".";
    }
    int profile_ = -1, listening_ = -1;
    Target map_[2][2][control_count];   // [shift][hand][control]; in the Shift set, Unset: as without it
    Target held_[2][source_count]{};
    int slot_[2][source_count]{};
    bool down_[2][source_count]{}, open_ = false, fired_ = false, recenter_ = false;
    float hold_ = 0, listen_left_ = 0;
    unsigned revision_ = 1;
    std::string note_, games_[target_count];
};
} // namespace xi12::vrhost

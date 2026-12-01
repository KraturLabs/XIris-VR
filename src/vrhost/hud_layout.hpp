#pragma once

// Where the HUD's panels are, and moving them with the controllers. Plain numbers only (no OpenXR, no drawing), so
// tools/vr-hud-test.cpp can check it. Metres, the recentred room's axes as OpenXR has them: x right, y up, -z ahead.
// A panel faces along its own +z (towards you).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace xi12::vrhost {
struct Vec { float x = 0, y = 0, z = 0; };
struct Turn { float x = 0, y = 0, z = 0, w = 1; };
struct Place { Turn turn; Vec at; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a) { const float n = length(a); return n > 1e-9f ? a * (1 / n) : Vec{0, 0, 1}; }
inline Turn operator*(Turn a, Turn b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Turn back(Turn a) { return {-a.x, -a.y, -a.z, a.w}; }
inline Vec rotate(Turn q, Vec v) {
    const Vec u{q.x, q.y, q.z}, t = cross(u, v) * 2;
    return v + t * q.w + cross(u, t);
}
inline Place operator*(Place a, Place b) { return {a.turn * b.turn, a.at + rotate(a.turn, b.at)}; }   // b, given in a's frame
inline Place back(Place a) { const Turn t = back(a.turn); return {t, rotate(t, a.at) * -1.f}; }
// The turn whose axes are these (orthonormal, right-handed).
inline Turn turn_of(Vec x, Vec y, Vec z) {
    const float t = x.x + y.y + z.z;
    if (t > 0) { const float s = std::sqrt(t + 1) * 2; return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4}; }
    if (x.x > y.y && x.x > z.z) { const float s = std::sqrt(1 + x.x - y.y - z.z) * 2; return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; }
    if (y.y > z.z) { const float s = std::sqrt(1 + y.y - x.x - z.z) * 2; return {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; }
    const float s = std::sqrt(1 + z.z - x.x - y.y) * 2; return {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
}
// Its front towards z, its sides level for what `up` is (z along `up`: its sides along x).
inline Turn standing(Vec z, Vec up) {
    z = unit(z);
    Vec x = cross(up, z);
    x = length(x) > .02f ? unit(x) : Vec{1, 0, 0};
    return turn_of(x, cross(z, x), z);
}
// The same, facing `eye` from `at`.
inline Turn facing(Vec at, Vec eye, Vec up = {0, 1, 0}) { return standing(eye - at, up); }
// At an azimuth (right positive) and elevation in degrees, `distance` away, facing the room's centre.
inline Place around(float azimuth, float elevation, float distance) {
    const float r = 3.14159265f / 180, a = azimuth * r, e = elevation * r;
    const Vec at{distance * std::sin(a) * std::cos(e), distance * std::sin(e), -distance * std::cos(a) * std::cos(e)};
    return {facing(at, {}), at};
}

enum PanelId { SelfPanel, PartyPanel, TargetPanel, ChatPanel, AlliancePanel, panel_count };
enum Anchor { Room, LeftHand, RightHand };
struct Panel {
    const char *name;
    float azimuth, elevation, distance, degrees;   // where it starts
    Anchor anchor = Room;
    Place place{};                                  // in its anchor's frame: the middle of its full-height picture
    float width = 0;                                // metres
    float aspect = 1;                               // full picture height over width
    float used = 1;                                 // the part of that height its picture fills now (from the top)
    bool shown = false;
};
struct Hand { bool valid = false; Place aim, grip; bool grab = false, click = false; float stick_x = 0, stick_y = 0; };

class Layout {
public:
    Panel panels[panel_count] = {
        {"self", 0, -27, 1.5f, 22}, {"party", 29, -9, 1.5f, 23}, {"target", 0, 21, 2.2f, 19},
        {"chat", -28, -14, 1.5f, 25}, {"alliance", 50, -9, 1.6f, 21}};
    Layout() { reset(); }
    void reset() {
        for (auto &p : panels) {
            p.anchor = Room; p.place = around(p.azimuth, p.elevation, p.distance);
            p.width = 2 * p.distance * std::tan(p.degrees * 3.14159265f / 360);
        }
        held_[0] = held_[1] = -1;
    }
    // The panels in the room stand straight in the game's world: its camera mostly looks down at you, so the headset sees
    // that world leaning, and a panel level with your floor would lean against it.
    void stand(Vec world_up) {
        const float n = length(world_up);
        if (!(n > .5f && n < 2)) return;   // (none yet)
        up_ = unit(world_up);
        for (auto &p : panels) if (p.anchor == Room) p.place.turn = standing(rotate(p.place.turn, {0, 0, 1}), up_);
    }
    // In the room: the middle of the part that is filled, and its height.
    float height(const Panel &p) const { return p.width * p.aspect * p.used; }
    Place filled(const Panel &p, const Hand (&hands)[2]) const {
        Place full = p.anchor == Room ? p.place : hands[p.anchor - 1].grip * p.place;
        full.at = full.at + rotate(full.turn, {0, p.width * p.aspect * (1 - p.used) / 2, 0});
        return full;
    }
    bool visible(const Panel &p, const Hand (&hands)[2]) const { return p.shown && (p.anchor == Room || hands[p.anchor - 1].valid); }
    // The panel a ray meets first, or -1; `u` and `v` from 0 to 1 across its filled part (from the left, from the top).
    int hit(const Place &ray, const Hand (&hands)[2], float &distance, float &u, float &v) const {
        int found = -1;
        for (int i = 0; i < panel_count; ++i) {
            const auto &p = panels[i];
            if (!visible(p, hands)) continue;
            const Place to = back(filled(p, hands)) * ray;   // the ray in the panel's frame
            const Vec d = rotate(to.turn, {0, 0, -1});
            if (std::fabs(d.z) < 1e-4f) continue;
            const float t = -to.at.z / d.z;
            const Vec at = to.at + d * t;
            const float w = p.width, h = height(p);
            const float edge = .015f * t;   // (a little beside it counts: just under a degree)
            if (t <= .02f || t > 6 || std::fabs(at.x) > w / 2 + edge || std::fabs(at.y) > h / 2 + edge || (found >= 0 && t >= distance)) continue;
            found = i; distance = t; u = std::clamp(at.x / w + .5f, 0.f, 1.f); v = std::clamp(.5f - at.y / h, 0.f, 1.f);
        }
        return found;
    }
    struct Pointing { int panel = -1; float distance = 0, u = 0, v = 0; bool held = false, clicked = false; };
    Pointing pointing[2];
    bool changed = false;   // a panel was put down, resized or brought back: save
    bool by_click[2]{};     // the panel a hand carries was taken with the trigger (else the grip)
    bool grab_used[2]{}, click_used[2]{};   // this press, from its start, is a panel's: not the game's
    // One frame of both controllers. `head`: where the eyes are; `seconds`: since the last call.
    void update(const Hand (&hands)[2], Vec head, float seconds) {
        for (int i = 0; i < 2; ++i) {
            const Hand &hand = hands[i];
            auto &point = pointing[i];
            point = {};
            const bool grab = hand.valid && hand.grab, click = hand.valid && hand.click;
            if (!hand.valid) {   // (a press it comes back with is an old one)
                changed |= held_[i] >= 0; held_[i] = -1; grab_[i] = click_[i] = grab_used[i] = click_used[i] = true; continue;
            }
            const bool clicked = held_[i] >= 0 && !(by_click[i] ? click : grab) && release(i, hands);
            grab_used[i] = grab && grab_used[i]; click_used[i] = click && click_used[i];
            if (held_[i] < 0) {
                point.panel = hit(hand.aim, hands, point.distance, point.u, point.v);
                // Not the panel that rides on this same hand: it cannot be reached by its own pointer.
                if (point.panel >= 0 && panels[point.panel].anchor == Anchor(i + 1)) point.panel = -1;
                if (clicked) { point = press_[i]; point.clicked = true; }
                else if (point.panel >= 0) {
                    const bool grabbed = grab && !grab_[i], pressed = click && !click_[i];
                    grab_used[i] |= grabbed; click_used[i] |= pressed;
                    if ((grabbed || pressed) && held_[1 - i] != point.panel) { by_click[i] = !grabbed; take(i, hands); }
                }
            }
            if (held_[i] >= 0) carry(i, hands, head, seconds);
            grab_[i] = grab; click_[i] = click;
        }
    }
    bool save(const wchar_t *path) const {
        FILE *f = nullptr;
        if (_wfopen_s(&f, path, L"w") || !f) return false;
        for (const auto &p : panels)
            fprintf(f, "%s %d %.5f %.5f %.5f %.6f %.6f %.6f %.6f %.5f\n", p.name, int(p.anchor), p.place.at.x, p.place.at.y, p.place.at.z,
                p.place.turn.x, p.place.turn.y, p.place.turn.z, p.place.turn.w, p.width);
        return fclose(f) == 0;
    }
    // Lines that do not fit a panel are left alone (a panel without one stays where it starts).
    void load(const wchar_t *path) {
        FILE *f = nullptr;
        if (_wfopen_s(&f, path, L"r") || !f) return;
        char line[256], name[32];
        while (fgets(line, sizeof line, f)) {
            Place at; float w; int anchor;
            if (sscanf_s(line, "%31s %d %f %f %f %f %f %f %f %f", name, unsigned(sizeof name), &anchor, &at.at.x, &at.at.y, &at.at.z,
                    &at.turn.x, &at.turn.y, &at.turn.z, &at.turn.w, &w) != 10) continue;
            const Turn q = at.turn;
            const float n = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
            if (!(std::fabs(n - 1) < .01f) || !(length(at.at) < 20) || !(w >= smallest && w <= largest) || anchor < Room || anchor > RightHand) continue;
            for (auto &p : panels) if (std::string(p.name) == name) { p.anchor = Anchor(anchor); p.place = at; p.width = w; }
        }
        fclose(f);
    }
    static constexpr float smallest = .08f, largest = 4;
private:
    void take(int i, const Hand (&hands)[2]) {
        const auto &p = panels[held_[i] = pointing[i].panel];
        // The middle of the full picture from the point on the panel the ray holds, in the panel's own frame.
        offset_[i] = {(.5f - pointing[i].u) * p.width, (pointing[i].v - .5f) * height(p) - p.width * p.aspect * (1 - p.used) / 2, 0};
        reach_[i] = pointing[i].distance;
        press_[i] = pointing[i]; start_[i] = ahead(hands[i], reach_[i]); since_[i] = 0; moved_[i] = !by_click[i];
    }
    static Vec ahead(const Hand &hand, float reach) { return hand.aim.at + rotate(hand.aim.turn, {0, 0, -reach}); }
    void carry(int i, const Hand (&hands)[2], Vec head, float seconds) {
        auto &p = panels[held_[i]];
        const Hand &hand = hands[i];
        if (!moved_[i]) {   // a short press in one place is a click: the panel stays where it is
            since_[i] += seconds;
            if (since_[i] < .4f && length(ahead(hand, reach_[i]) - start_[i]) < .02f * reach_[i]) { pointing[i] = press_[i]; return; }
            moved_[i] = true;
        }
        const auto push = [](float s) { return std::fabs(s) > .25f ? (s > 0 ? s - .25f : s + .25f) / .75f : 0; };
        reach_[i] = std::clamp(reach_[i] * std::exp(1.5f * push(hand.stick_y) * seconds), .12f, 5.f);
        const float wanted = std::clamp(p.width * std::exp(1.2f * push(hand.stick_x) * seconds), smallest, largest);
        offset_[i] = offset_[i] * (wanted / p.width);
        p.width = wanted;
        const Vec held = ahead(hand, reach_[i]);
        p.anchor = Room;
        p.place.turn = facing(held, head, up_);
        p.place.at = held + rotate(p.place.turn, offset_[i]);
        pointing[i] = {held_[i], reach_[i], 0, 0, true, false};
    }
    // True: it was not moved, a click.
    bool release(int i, const Hand (&hands)[2]) {
        auto &p = panels[held_[i]];
        held_[i] = -1;
        if (!moved_[i]) return true;
        changed = true;
        // Put down at the other hand: it stays on that hand from now on (take it again to bring it off).
        const Hand &other = hands[1 - i];
        if (other.valid && length(filled(p, hands).at - other.grip.at) < .2f) {
            p.place = back(other.grip) * p.place; p.anchor = Anchor(2 - i);
        }
        return false;
    }
    Vec up_{0, 1, 0};
    int held_[2] = {-1, -1};
    bool grab_[2]{}, click_[2]{};
    Vec offset_[2], start_[2];
    float reach_[2]{}, since_[2]{};
    bool moved_[2]{};
    Pointing press_[2];
};

// The controllers' suggested bindings, an OpenXR interaction profile a row: inputs under /user/hand/<side>/input/, a pair
// left and right. `touchpad` pressed is the D-pad on the left hand, Start (upper half) or Back (lower half) on the right.
// Vive, Touch and WMR have no pad of its own for that: their trackpad or stick, clicked, is also A and X or the stick
// pressed in (`share_press`).
struct Profile { const char *name, *grab, *click, *stick, *stick_press, *lower[2], *upper[2], *touchpad, *touchpad_press; };
inline constexpr Profile profiles[] = {
    {"/interaction_profiles/valve/index_controller", "squeeze/force", "trigger/value", "thumbstick", "thumbstick/click", {"a/click", "a/click"}, {"b/click", "b/click"}, "trackpad", "trackpad/force"},
    {"/interaction_profiles/htc/vive_controller", "squeeze/click", "trigger/value", "trackpad", "menu/click", {"trackpad/click", "trackpad/click"}, {}, "trackpad", "trackpad/click"},
    {"/interaction_profiles/oculus/touch_controller", "squeeze/value", "trigger/value", "thumbstick", "thumbstick/click", {"x/click", "a/click"}, {"y/click", "b/click"}, "thumbstick", "thumbstick/click"},
    {"/interaction_profiles/microsoft/motion_controller", "squeeze/click", "trigger/value", "thumbstick", "thumbstick/click", {"trackpad/click", "trackpad/click"}, {"menu/click", "menu/click"}, "trackpad", "trackpad/click"},
    {"/interaction_profiles/khr/simple_controller", nullptr, "select/click", nullptr, "menu/click", {}, {}, nullptr, nullptr}};
// A pad press (at x, y) that is also another button's press, one click bound to both: near the middle it is that button,
// towards the edge the pad's. (Index's pad and buttons are apart: both at once does not happen there.)
inline void share_press(bool &pad, bool &other, float x, float y) {
    if (pad && other) { if (std::hypot(x, y) > .5f) other = false; else pad = false; }
}
} // namespace xi12::vrhost

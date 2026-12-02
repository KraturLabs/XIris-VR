// The HUD panels' places and moving them (src/vrhost/hud_layout.hpp), and the controllers' bindings and mapping
// (src/vrhost/controls.hpp), without a headset.
#include "../src/vrhost/controls.hpp"
#include "../src/vrhost/hud_layout.hpp"
#include <cstdlib>
#include <cstring>
#include <windows.h>
using namespace xi12::vrhost;
static int checks = 0;
static void check(bool ok, const char *what) { ++checks; if (!ok) { std::printf("FAIL: %s\n", what); std::exit(1); } }
static bool near_(Vec a, Vec b, float e = .002f) { return length(a - b) < e; }
static Hand pointing_at(Vec from, Vec at) {
    Hand h; h.valid = true; h.aim.at = h.grip.at = from;
    h.aim.turn = facing(from, from + (from - at));   // (-z ahead: the hand's back faces away from the target)
    return h;
}
// The inputs each interaction profile has (OpenXR 1.1, "Interaction Profile Paths"): both hands, left only, right only.
// A stick or trackpad as a whole is a vector2 binding.
struct Spec { const char *name, *both, *left, *right; };
static const Spec spec[] = {
    {"/interaction_profiles/khr/simple_controller", " select/click menu/click grip/pose aim/pose ", "", ""},
    {"/interaction_profiles/htc/vive_controller", " system/click squeeze/click menu/click trigger/click trigger/value trackpad trackpad/x trackpad/y"
        " trackpad/click trackpad/touch grip/pose aim/pose ", "", ""},
    {"/interaction_profiles/microsoft/motion_controller", " menu/click squeeze/click trigger/value thumbstick thumbstick/x thumbstick/y thumbstick/click"
        " trackpad trackpad/x trackpad/y trackpad/click trackpad/touch grip/pose aim/pose ", "", ""},
    {"/interaction_profiles/oculus/touch_controller", " squeeze/value trigger/value trigger/touch thumbstick thumbstick/x thumbstick/y thumbstick/click"
        " thumbstick/touch thumbrest/touch grip/pose aim/pose ", " x/click x/touch y/click y/touch menu/click ", " a/click a/touch b/click b/touch system/click "},
    {"/interaction_profiles/valve/index_controller", " system/click system/touch a/click a/touch b/click b/touch squeeze/value squeeze/force trigger/click"
        " trigger/value trigger/touch thumbstick thumbstick/x thumbstick/y thumbstick/click thumbstick/touch trackpad trackpad/x trackpad/y"
        " trackpad/force trackpad/touch grip/pose aim/pose ", "", ""}};
static bool listed(const char *list, const char *input) { return std::strstr(list, (std::string(" ") + input + " ").c_str()) != nullptr; }
static int lines(const char *text) { int n = 0; for (; *text; ++text) n += *text == '\n'; return n; }
static void bindings() {
    for (int i = 0; i < profile_count; ++i) {
        const auto &p = profiles[i];
        const Spec *s = nullptr;
        for (const auto &c : spec) if (!std::strcmp(c.name, p.path)) s = &c;
        check(s != nullptr, p.path);
        for (int side = 0; side < 2; ++side)
            for (const char *input : {"aim/pose", "grip/pose", p.trigger, p.grip, p.lower[side], p.upper[side], p.menu[side], p.stick, p.stick_click, p.pad, p.pad_click})
                if (input) check(listed(s->both, input) || listed(side ? s->right : s->left, input), (std::string(p.path) + " has no " + input).c_str());
        check((!p.stick || !std::strcmp(p.stick, "thumbstick")) && (!p.pad || !std::strcmp(p.pad, "trackpad")), "a stick or pad as a whole");
        // Its own mapping: every line taken, and the D-pad, Start, Back and the control that opens the panel are there.
        Controls c; check(c.apply(common_defaults) == 0, "no controller, no lines");
        c.use(i, nullptr);
        Controls bare; bare.use(i, "");
        check(c.apply(p.defaults) == lines(p.defaults) && c.apply(common_defaults) == 2 + 2 * (p.grip != nullptr), (std::string(p.label) + ": its lines").c_str());
        const auto v = c.view();
        const bool two_d = p.stick || p.pad;
        for (int t = DpadUp; t <= DpadRight; ++t) check(!two_d || !v.rows[t].empty(), (std::string(p.label) + " has a D-pad").c_str());
        check((!two_d || (!v.rows[PadStart].empty() && !v.rows[PadBack].empty())) && !v.rows[ShowHide].empty() && !bare.view().rows[ShowHide].empty(),
            (std::string(p.label) + " has Start, Back, and Show or hide even with an empty file").c_str());
    }
}
// One frame of the mapping: the hands as given, a sixtieth of a second.
static Controls::Out step(Controls &c, const Controls::Hand (&h)[2], float seconds = 1 / 60.f) { return c.frame(h, seconds); }
static void mapping() {
    const auto kind = [](const char *file) { for (int i = 0; i < profile_count; ++i) if (!std::strcmp(profiles[i].file, file)) return i; return -1; };
    Controls index; index.use(kind("index"), nullptr);
    Controls::Hand h[2]; h[0].valid = h[1].valid = true;
    check(step(index, h).pad.active == 1 && !step(index, h).pad.buttons, "there, nothing pressed");
    h[1].pad_click = true; h[1].pad[1] = .8f;
    check(step(index, h).pad.buttons == 0x10, "Index: the right trackpad's upper half is Start");
    h[1].pad[1] = -.8f;
    check(step(index, h).pad.buttons == 0x10, "a press keeps what it started as");
    h[1].pad_click = false; step(index, h); h[1].pad_click = true;
    check(step(index, h).pad.buttons == 0x20, "and the lower half is Back");
    h[1].pad_click = false; h[1].pad[1] = 0;
    h[0].pad_click = true; h[0].pad[0] = -.1f; h[0].pad[1] = .05f;
    check(step(index, h).pad.buttons == 4, "the left trackpad near its middle: the nearest edge's D-pad");
    h[0].pad_click = false; h[0].pad[0] = h[0].pad[1] = 0;
    h[0].stick[0] = .5f; h[1].trigger = true; h[1].trigger_free = false; h[0].trigger = true;
    auto out = step(index, h);
    check(out.pad.left[0] > 16000 && out.pad.trigger[0] == 255 && out.pad.trigger[1] == 0, "the left stick walks; a trigger press that is a panel's is not the game's");
    h[0].busy = true;
    check(!step(index, h).pad.left[0] && !step(index, h).pad.trigger[0], "a hand that carries a panel does nothing else");
    h[0] = {}; h[0].valid = true; h[1] = h[0];

    // Touch: Shift (the left menu button) held, the right stick pushed aside is the D-pad and does not turn the camera;
    // without it, it does. The left stick clicked, pushed aside or not, is Show or hide (a tap).
    Controls touch; touch.use(kind("touch"), nullptr);
    h[0].menu = true; step(touch, h); h[1].stick[0] = -.9f;
    out = step(touch, h);
    check(out.pad.buttons == 4 && !out.pad.right[0], "Touch: Shift + the right stick pushed left is D-pad left, and does not turn the camera");
    h[0].menu = false; h[1].stick[0] = 0; step(touch, h); h[1].stick[0] = -.9f;
    out = step(touch, h);
    check(!out.pad.buttons && out.pad.right[0] < -16000, "without Shift it turns the camera");
    h[1].stick[0] = 0; h[0].menu = true; step(touch, h); h[1].lower = true;
    check(step(touch, h).pad.buttons == 0x10, "Shift + A is Start");
    h[1].lower = h[0].menu = false; step(touch, h);
    h[0].stick[0] = -.9f; h[0].stick_click = true;
    out = step(touch, h);
    check(!out.pad.buttons && out.pad.left[0] < -16000, "the left stick clicked while pushed: no D-pad, and it still walks");
    h[0].stick[0] = 0; h[0].stick_click = false;
    check(step(touch, h).toggle, "the left stick clicked, a tap: show or hide the panels");
    h[0].stick_click = true;
    for (int i = 0; i < 100; ++i) step(touch, h);
    check(touch.open(), "held: the Controls panel opens");
    h[0].stick_click = false; h[1].lower = true;
    out = step(touch, h);
    check(!out.toggle && !out.pad.buttons, "letting go is no tap, and the game gets nothing while it is open");

    // Asking for a control: A, then Shift on the left grip, then the D-pad on Shift + the right stick.
    h[1].lower = false; step(touch, h);
    float x, y; controls_row_at(PadA, x, y);
    touch.click(x + 40, y + 10);
    check(touch.listening() && touch.view().listening == PadA, "a row asks for its control");
    h[1].upper = true; step(touch, h); h[1].upper = false; step(touch, h);
    check(!touch.listening() && touch.at(0, 1, Upper) == PadA && touch.changed, "right B is A now");
    check(touch.view().note == "Right B is now Confirm (A).", "named by what it does in the game");
    controls_row_at(Shift, x, y); touch.click(x + 40, y + 10);
    check(touch.view().note.find("other controls do their Shift actions") != std::string::npos, "Shift says it is a modifier");
    h[0].grip = true; step(touch, h); h[0].grip = false; step(touch, h);
    check(touch.at(0, 0, Grip) == Shift, "the left grip is Shift");
    controls_row_at(Recenter, x, y); touch.click(x + 40, y + 10);
    h[0].stick[1] = .9f; step(touch, h);
    check(touch.listening(), "a stick pushed aside without Shift is no answer");
    h[0].stick[1] = 0; step(touch, h);
    h[0].grip = true; step(touch, h);
    check(touch.listening(), "holding Shift is not the answer");
    h[0].stick[1] = .9f; step(touch, h);
    check(touch.at(1, 0, StickUp) == Recenter && touch.at(0, 0, StickUp) == None, "Shift + left stick up is Recenter");
    h[0].grip = false; h[0].stick[1] = 0; step(touch, h);
    controls_row_at(PadA, x, y); touch.click(x + 40, y + 10);
    h[0].stick_click = true; step(touch, h); h[0].stick_click = false; step(touch, h);
    check(touch.at(0, 0, StickClick) == ShowHide && touch.view().note.find("opens this panel") != std::string::npos,
        "the only control that opens the panel stays as it is");
    controls_row_at(ShowHide, x, y); touch.click(x + controls_column - 20, y + 10);
    check(touch.at(0, 0, StickClick) == ShowHide, "and cannot be cleared");
    controls_row_at(PadRB, x, y); touch.click(x + controls_column - 20, y + 10);
    check(touch.at(0, 1, Grip) == None && touch.at(0, 0, Grip) == Shift && touch.view().rows[PadRB].empty(), "clearing RB");
    check(controls_hit(controls_width - 100, controls_height - 30).kind == ControlsHit::Done, "Done");
    touch.click(controls_width - 100, controls_height - 30);
    check(!touch.open(), "and closed");

    // Playing with it: Shift held, the right stick is the D-pad and does not turn the camera; without it, it does.
    h[0].grip = true; step(touch, h);
    h[1].stick[1] = .9f; out = step(touch, h);
    check(out.pad.buttons == 1 && !out.pad.right[1], "Shift + right stick up: D-pad up, no camera");
    h[0].grip = false; out = step(touch, h);
    check(out.pad.buttons == 1 && !out.pad.right[1], "letting go of Shift: the push keeps what it started as, and turns nothing");
    h[1].stick[1] = 0; step(touch, h); h[1].stick[1] = .9f; out = step(touch, h);
    check(!out.pad.buttons && out.pad.right[1] > 16000, "and a new push turns the camera");
    h[1].stick[1] = 0; h[1].upper = true;
    check(step(touch, h).pad.buttons == 0x1000, "right B gives A");

    // Its file: as saved, back again; a file with nothing for Show or hide keeps it.
    Controls again; again.use(kind("touch"), touch.text().c_str());
    for (int shift = 0; shift < 2; ++shift) for (int hand = 0; hand < 2; ++hand) for (int c = 0; c < control_count; ++c)
        check(again.at(shift, hand, c) == touch.at(shift, hand, c), "loaded as saved");
    Controls odd; odd.use(kind("touch"), "left trigger left-stick\nleft stick a\nshift left grip shift\nright banana a\nleft trackpad a\nright lower recenter\n"
        "left stick-up a\nshift left stick-down b\nleft stick-click-up a\n");
    check(odd.at(0, 0, Trigger) == None && odd.at(0, 0, Stick) == None && odd.at(1, 0, Grip) == Unset && odd.at(0, 1, Lower) == Recenter &&
        odd.at(0, 0, StickUp) == None && odd.at(1, 0, StickDown) == PadB && odd.at(0, 0, StickClick) == ShowHide, "lines that do not fit are left out");
    Controls::Hand r[2]; r[1].valid = true; r[1].lower = true;
    check(step(odd, r).recenter && !step(odd, r).recenter, "a control can recenter, once a press");
}
// The game's gamepad settings: a game action a slot, holding the number of the pad button that does it.
static void game_names() {
    std::string n[target_count];
    game_actions(default_pad_layout, n);
    check(n[PadA] == "Confirm" && n[PadB] == "Cancel" && n[PadX] == "Main menu" && n[PadY] == "Active window" && n[PadLB] == "Auto-run" &&
        n[PadRB] == "Screenshot" && n[PadLT] == "Macros (Ctrl)" && n[PadRT] == "Macros (Alt)" && n[PadLS] == "Heal, lock target" &&
        n[PadRS] == "1st/3rd person" && n[PadBack] == "Hide windows" && n[PadStart] == "Logout" && n[DpadUp] == "Menu/target up" &&
        n[DpadRight] == "Menu/target right" && n[LeftStick] == "Move" && n[RightStick] == "Camera" && n[Shift].empty(), "the usual XInput layout");
    game_actions("3,3,-1,-1,-1,0", n);
    check(n[PadA] == "Auto-run / Macros (Ctrl)" && n[PadB] == "Cancel" && n[PadX].empty() && n[LeftStick].empty(), "a layout of the player's own");
    game_actions("", n);
    check(n[PadA].empty(), "none");
    Controls c; c.use(0, nullptr);
    check(c.view().games[PadA] == "Confirm" && c.name(PadA) == "Confirm (A)" && c.name(Recenter) == "Recenter", "the panel's names");
    c.game_names("3,3,-1,-1,-1,0");
    check(c.name(PadA) == "Auto-run / Macros (Ctrl) (A)", "named from the game's settings");
    for (int i = 0; i < profile_count; ++i) {
        const std::string a = about(profiles[i]);
        check(a.find("# Shift modifier") != std::string::npos && (a.find("# Thumbstick") != std::string::npos) == (profiles[i].stick != nullptr) &&
            (a.find("# Trackpad") != std::string::npos) == (profiles[i].pad != nullptr), (std::string(profiles[i].label) + ": what it has").c_str());
    }
    check(about(profiles[2]).find("- X and Y (left), A and B (right)\n- Menu (left)\n") != std::string::npos, "Touch's buttons");
    // The hint card names the control that opens the Controls panel, as the mapping has it.
    int hand = 0;
    Controls none; check(none.opener(hand).empty() && hand == -1, "no controller, no hint");
    Controls touch; touch.use(2, nullptr);
    check(touch.opener(hand) == "Left stick click" && hand == 0, "Touch: the left stick click");
    Controls moved; moved.use(1, "right menu show-hide\n");
    check(moved.opener(hand) == "Right menu" && hand == 1, "moved: the hint follows it");
}
int main() {
    bindings();
    mapping();
    game_names();
    const Place a = around(30, 10, 2), id = a * back(a);
    check(near_(id.at, {}) && std::fabs(std::fabs(id.turn.w) - 1) < 1e-4f, "a place and its inverse");
    check(std::fabs(length(a.at) - 2) < 1e-4f && a.at.x > 0 && a.at.y > 0 && a.at.z < 0, "right, up, ahead");
    check(near_(rotate(a.turn, {0, 0, 1}), unit(a.at * -1)), "a panel faces the middle");
    check(std::fabs(rotate(a.turn, {1, 0, 0}).y) < 1e-4f, "and stands level");

    Layout l;
    for (auto &p : l.panels) { p.aspect = .5f; p.shown = true; }
    l.panels[AlliancePanel].shown = l.panels[ControlsPanel].shown = false;
    Hand none[2];
    float d, u, v;
    for (int i = 0; i < panel_count; ++i) if (i != AlliancePanel && i != ControlsPanel && i != HintPanel) {
        Hand h[2] = {pointing_at({-.2f, -.4f, -.1f}, l.panels[i].place.at), {}};
        check(l.hit(h[0].aim, h, d, u, v) == i && std::fabs(u - .5f) < .01f && std::fabs(v - .5f) < .01f, "pointing at a panel's middle meets it");
    }
    Hand at_hint[2] = {pointing_at({0, -.3f, 0}, l.panels[HintPanel].place.at), {}};
    check(l.hit(at_hint[0].aim, at_hint, d, u, v) != HintPanel, "the hint card cannot be pointed at");
    Hand away[2] = {pointing_at({}, {0, 0, 5}), {}};
    check(l.hit(away[0].aim, away, d, u, v) < 0, "pointing behind meets none");
    check(!l.visible(l.panels[AlliancePanel], none), "a panel with nothing to show is not there");

    // A half-filled panel keeps its top where it is.
    auto &party = l.panels[PartyPanel];
    const Vec top = l.filled(party, none).at + rotate(party.place.turn, {0, l.height(party) / 2, 0});
    party.used = .5f;
    check(near_(top, l.filled(party, none).at + rotate(party.place.turn, {0, l.height(party) / 2, 0})), "a shorter panel keeps its top");
    Hand low[2] = {pointing_at({}, party.place.at - rotate(party.place.turn, {0, .1f, 0})), {}};
    check(l.hit(low[0].aim, low, d, u, v) != PartyPanel, "its empty part is not there");

    // Taking a panel by a point off its middle: it does not jump, follows the hand, and stays where it is put.
    auto &chat = l.panels[ChatPanel];
    const Vec corner = chat.place.at + rotate(chat.place.turn, {.1f, .05f, 0}), eye{0, 0, 0};
    Hand h[2] = {pointing_at({-.2f, -.4f, -.1f}, corner), {}};
    l.update(h, eye, .011f);
    check(l.pointing[0].panel == ChatPanel && !l.pointing[0].held, "pointing first");
    const Vec before = chat.place.at;
    h[0].grab = true; l.update(h, eye, .011f);
    check(l.pointing[0].held && near_(chat.place.at, before, .02f), "taken without a jump");
    h[0].aim = around(0, 0, 1); h[0].aim.turn = {}; h[0].aim.at = {}; h[0].grip = h[0].aim;
    l.update(h, eye, .011f);
    check(chat.place.at.z < -1 && std::fabs(rotate(chat.place.turn, {1, 0, 0}).y) < 1e-3f, "carried to where the hand points, level");
    const float reach = length(chat.place.at), width = chat.width;
    h[0].stick_y = 1; h[0].stick_x = 1;
    for (int i = 0; i < 30; ++i) l.update(h, eye, .011f);
    check(length(chat.place.at) > reach * 1.3f && chat.width > width * 1.2f, "the stick pushes it away and makes it larger");
    h[0].stick_y = -1; h[0].stick_x = -1;
    for (int i = 0; i < 2000; ++i) l.update(h, eye, .011f);
    check(chat.width >= Layout::smallest && chat.width < .09f, "down to the smallest, no further");
    const Vec put = chat.place.at;
    l.changed = false; h[0].grab = false; l.update(h, eye, .011f);
    check(l.changed && chat.anchor == Room && near_(chat.place.at, put), "put down");

    // Put down on the other hand it rides there; taken off again by the first hand, not by the hand it rides on.
    h[0] = pointing_at({0, 0, 0}, chat.place.at); l.update(h, eye, .011f);
    h[0].grab = true; l.update(h, eye, .011f);
    h[1].valid = true; h[1].grip.at = h[1].aim.at = chat.place.at + Vec{.05f, -.05f, 0};
    h[1].aim.turn = facing(h[1].aim.at, {0, -5, 0});
    h[0].grab = false; l.update(h, eye, .011f);
    check(chat.anchor == RightHand, "dropped at the right hand it stays on it");
    const Vec ridden = l.filled(chat, h).at;
    h[1].grip.at = h[1].grip.at + Vec{.3f, 0, 0}; h[1].aim.at = h[1].grip.at;
    check(near_(l.filled(chat, h).at, ridden + Vec{.3f, 0, 0}), "and moves with it");
    Hand gone[2] = {h[0], {}};
    check(!l.visible(chat, gone), "a hand that is gone takes it along");
    h[1].grab = true; h[1].aim = pointing_at(h[1].grip.at + Vec{0, 0, .3f}, l.filled(chat, h).at).aim; l.update(h, eye, .011f);
    check(chat.anchor == RightHand, "its own hand cannot take it");
    h[1].grab = false;
    h[0] = pointing_at({0, 0, 0}, l.filled(chat, h).at); l.update(h, eye, .011f);
    h[0].grab = true; l.update(h, eye, .011f);
    check(chat.anchor == Room && near_(chat.place.at, l.filled(chat, h).at), "the first hand takes it off");
    h[0].valid = false; l.update(h, eye, .011f);
    h[0].valid = true; h[0].grab = true; l.update(h, eye, .011f);
    check(!l.pointing[0].held, "a hand lost while holding lets go, and holding on does not take it again");

    // The trigger: a short press in one place is a click (once), else it drags.
    auto &target = l.panels[TargetPanel];
    const auto part = [&](float v) { return l.filled(target, h).at + rotate(target.place.turn, {0, (.5f - v) * l.height(target), 0}); };
    const Vec target_was = target.place.at;
    h[0] = pointing_at({0, 0, 0}, part(.1f)); l.update(h, eye, .011f);
    l.changed = false; h[0].click = true; l.update(h, eye, .011f); l.update(h, eye, .011f);
    check(l.pointing[0].panel == TargetPanel && !l.pointing[0].held && !l.pointing[0].clicked && l.click_used[0], "pressed: not yet a drag, not the game's");
    h[0].click = false; l.update(h, eye, .011f);
    check(l.pointing[0].clicked && l.pointing[0].panel == TargetPanel && std::fabs(l.pointing[0].v - .1f) < .01f && !l.changed &&
        near_(target.place.at, target_was, 1e-5f), "a click where it was pressed, and nothing moved");
    l.update(h, eye, .011f);
    check(!l.pointing[0].clicked, "once");
    h[0].click = true; l.update(h, eye, .011f);
    h[0].aim = pointing_at({0, 0, 0}, part(.1f) + Vec{-.3f, 0, 0}).aim; l.update(h, eye, .011f);
    check(l.pointing[0].held && l.by_click[0] && near_(target.place.at, target_was + Vec{-.3f, 0, 0}, .05f), "dragged with the trigger, by its top as well");
    h[0].grab = true; l.update(h, eye, .011f); h[0].grab = false; l.update(h, eye, .011f);
    check(l.pointing[0].held, "the grip does not drop what the trigger holds");
    h[0].click = false; l.update(h, eye, .011f);
    check(!l.pointing[0].held && !l.pointing[0].clicked && !l.click_used[0] && l.changed, "let go");
    h[0] = pointing_at({0, 0, 0}, part(.6f)); l.update(h, eye, .011f);
    h[0].click = true; for (int i = 0; i < 50; ++i) l.update(h, eye, .011f);
    check(l.pointing[0].held, "held for long, it is taken without moving it first");
    h[0].click = false; l.update(h, eye, .011f);
    check(!l.pointing[0].clicked, "and that is no click");
    // A press that starts beside every panel is the game's, also when the ray then meets one.
    h[0] = pointing_at({0, 0, 0}, {0, 0, 5}); l.update(h, eye, .011f);
    h[0].click = true; l.update(h, eye, .011f);
    h[0].aim = pointing_at({0, 0, 0}, part(.6f)).aim; l.update(h, eye, .011f);
    check(l.pointing[0].panel == TargetPanel && !l.pointing[0].held && !l.click_used[0], "a press from beside stays the game's");
    h[0].click = false; l.update(h, eye, .011f);
    // Just outside its edge still meets it.
    const Vec beside = l.filled(target, h).at + rotate(target.place.turn, {target.width / 2 + .01f, 0, 0});
    check(l.hit(pointing_at({0, 0, 0}, beside).aim, h, d, u, v) == TargetPanel && u == 1, "a little beside it counts");

    // The game's camera looks down: the panels stand with its world (their faces where they were), also one being carried.
    const Vec face = rotate(l.panels[PartyPanel].place.turn, {0, 0, 1}), up = unit({0, .9f, .4f});
    l.stand(up);
    check(near_(rotate(l.panels[PartyPanel].place.turn, {0, 0, 1}), face) && std::fabs(dot(rotate(l.panels[PartyPanel].place.turn, {1, 0, 0}), up)) < 1e-4f,
        "straight in the game's world");
    h[0] = pointing_at({0, 0, 0}, part(.6f)); l.update(h, eye, .011f);
    h[0].click = true; l.update(h, eye, .011f);
    h[0].aim = pointing_at({0, 0, 0}, {-1, .3f, -1}).aim; l.update(h, eye, .011f);
    check(l.pointing[0].held && std::fabs(dot(rotate(target.place.turn, {1, 0, 0}), up)) < 1e-4f && std::fabs(rotate(target.place.turn, {1, 0, 0}).y) > .1f, "carried straight");
    h[0].click = false; l.update(h, eye, .011f);
    const Turn kept = target.place.turn;
    l.stand({}); l.stand({NAN, 0, 0});
    check(near_(rotate(target.place.turn, {1, 0, 0}), rotate(kept, {1, 0, 0})), "no up yet: as they are");

    // Saving, loading, a broken file, back to the start.
    wchar_t path[MAX_PATH], folder[MAX_PATH];
    GetTempPathW(MAX_PATH, folder); GetTempFileNameW(folder, L"hud", 0, path);
    l.panels[ChatPanel].anchor = LeftHand;
    check(l.save(path), "saved");
    Layout other; other.load(path);
    check(near_(other.panels[ChatPanel].place.at, l.panels[ChatPanel].place.at, .0001f) && other.panels[ChatPanel].anchor == LeftHand &&
        std::fabs(other.panels[ChatPanel].width - l.panels[ChatPanel].width) < .0001f, "loaded as saved");
    FILE *f = nullptr; _wfopen_s(&f, path, L"w");
    fprintf(f, "chat 0 nan 0 0 0 0 0 1 .5\nparty 7 0 0 -1 0 0 0 1 .5\ntarget 0 0 0 -1 0 0 0 1 90\nself 0 0 0 -1 0 0 0 9 .5\nnothing\nself 0 1 2");
    fclose(f);
    Layout fresh, broken; broken.load(path);
    for (int i = 0; i < panel_count; ++i) check(near_(broken.panels[i].place.at, fresh.panels[i].place.at) && broken.panels[i].width == fresh.panels[i].width, "a broken line changes nothing");
    l.reset();
    for (int i = 0; i < panel_count; ++i) check(near_(l.panels[i].place.at, fresh.panels[i].place.at) && l.panels[i].anchor == Room, "put back");
    DeleteFileW(path);
    std::printf("VR HUD panels: %d checks passed\n", checks);
}

// The HUD panels' places and moving them, and the controllers' bindings (src/vrhost/hud_layout.hpp), without a headset.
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
static bool has(const char *list, const char *input) { return std::strstr(list, (std::string(" ") + input + " ").c_str()) != nullptr; }
static void bindings() {
    for (const auto &p : profiles) {
        const Spec *s = nullptr;
        for (const auto &c : spec) if (!std::strcmp(c.name, p.name)) s = &c;
        check(s != nullptr, p.name);
        for (int side = 0; side < 2; ++side)
            for (const char *input : {"aim/pose", "grip/pose", p.grab, p.click, p.stick, p.stick_press, p.lower[side], p.upper[side], p.touchpad, p.touchpad_press})
                if (input) check(has(s->both, input) || has(side ? s->right : s->left, input), (std::string(p.name) + " has no " + input).c_str());
        for (const char *whole : {p.stick, p.touchpad}) check(!whole || !std::strcmp(whole, "thumbstick") || !std::strcmp(whole, "trackpad"), "a stick or pad as a whole");
        // Every controller with a stick or pad gives the D-pad, Start and Back.
        check(!p.stick || (p.touchpad && p.touchpad_press), (std::string(p.name) + " has a D-pad, Start and Back").c_str());
    }
    // Vive's trackpad and WMR's, clicked: A or X in the middle, the pad's towards the edge. Touch's stick: pressed in, or the pad.
    bool pad = true, other = true; share_press(pad, other, .1f, -.2f); check(!pad && other, "a click in the middle is the button");
    pad = other = true; share_press(pad, other, 0, -.8f); check(pad && !other, "a click at the edge is the pad's");
    pad = true; other = false; share_press(pad, other, 0, .1f); check(pad && !other, "a pad press of its own stays (Index)");
    pad = false; other = true; share_press(pad, other, .9f, 0); check(!pad && other, "a button press of its own stays");
}
int main() {
    bindings();
    const Place a = around(30, 10, 2), id = a * back(a);
    check(near_(id.at, {}) && std::fabs(std::fabs(id.turn.w) - 1) < 1e-4f, "a place and its inverse");
    check(std::fabs(length(a.at) - 2) < 1e-4f && a.at.x > 0 && a.at.y > 0 && a.at.z < 0, "right, up, ahead");
    check(near_(rotate(a.turn, {0, 0, 1}), unit(a.at * -1)), "a panel faces the middle");
    check(std::fabs(rotate(a.turn, {1, 0, 0}).y) < 1e-4f, "and stands level");

    Layout l;
    for (auto &p : l.panels) { p.aspect = .5f; p.shown = true; }
    l.panels[AlliancePanel].shown = false;
    Hand none[2];
    float d, u, v;
    for (int i = 0; i < panel_count; ++i) if (i != AlliancePanel) {
        Hand h[2] = {pointing_at({-.2f, -.4f, -.1f}, l.panels[i].place.at), {}};
        check(l.hit(h[0].aim, h, d, u, v) == i && std::fabs(u - .5f) < .01f && std::fabs(v - .5f) < .01f, "pointing at a panel's middle meets it");
    }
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

#include "hud.hpp"
#include "gpu.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <memory>
#include <tuple>

namespace xi12::vrhost {
namespace h = vr::hud;
namespace {
// The panels are laid out in the units of HeadsUp's plates and drawn at 1.6 picture pixels a unit: about the headset's
// own pixels at the size they start with.
// shortcut: a panel made much smaller keeps this picture and can shimmer; draw it again at its new size if that shows.
constexpr float unit_pixels = 1.6f;
struct Size { float w, h; };
constexpr Size sizes[panel_count] = {{640, 168}, {620, 560}, {560, 232}, {640, 420}, {620, 300}, {controls_width, controls_height}, {600, 150}};
constexpr float row_height = 88, pad = 16, side = 20;
struct Colour { float r, g, b, a; };
constexpr Colour rgb(uint32_t v, float a = 1) { return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, a}; }
// HeadsUp's colours.
constexpr Colour hp_colour = rgb(0xff8c8c), mp_colour = rgb(0x7ae69c), tp_colour = rgb(0x52bfff), empty_colour = rgb(0x576370, .75f),
    text_colour = rgb(0xf5f7ff), selected_colour = rgb(0xffb833), outline_colour = rgb(0x0a121a, .95f), card_colour = rgb(0x101720, .62f);
Colour job_colour(const char (&job)[4]) {
    static const struct { char name[4]; uint32_t colour; } jobs[] = {{"WAR", 0xE05545}, {"MNK", 0xE0913F}, {"WHM", 0xD8D0C0}, {"BLM", 0x9A6FD6},
        {"RDM", 0xE0607E}, {"THF", 0x67B04F}, {"PLD", 0x6FB2E6}, {"DRK", 0xA24E78}, {"BST", 0xB98F57}, {"BRD", 0xD96AC8}, {"RNG", 0x3F9E6F},
        {"SAM", 0xD95F38}, {"NIN", 0x8790CC}, {"DRG", 0x5772D6}, {"SMN", 0x4FB59A}, {"BLU", 0x4F9BE0}, {"COR", 0xE0B64A}, {"PUP", 0xB3763C},
        {"DNC", 0xEF9AB6}, {"SCH", 0x74C0A0}, {"GEO", 0xAAC24F}, {"RUN", 0x57C4CC}};
    for (const auto &j : jobs) if (!std::strncmp(j.name, job, 3)) return rgb(j.colour);
    return text_colour;
}
Colour hp_number(unsigned percent) { return percent < 25 ? rgb(0xff0000) : percent < 50 ? rgb(0xffa500) : percent < 75 ? rgb(0xffff00) : rgb(0xffffff); }
constexpr uint32_t kind_colours[h::ChatKinds] = {0xfff2b0, 0xffffff, 0xffa366, 0xff9bd2, 0x8fd3ff, 0x9df0b0, 0x66d98a, 0xc9b6ff, 0xd6dae2, 0xe8e2c8, 0xb8c0cc};
constexpr struct { const wchar_t *name; uint32_t kinds; } tabs[] = {
    {L"All", 0xffffffff},
    {L"Chat", 1u << h::Say | 1u << h::Shout | 1u << h::Tell | 1u << h::Party | 1u << h::Linkshell | 1u << h::Linkshell2 | 1u << h::Emote},
    {L"Party", 1u << h::Party}, {L"Linkshell", 1u << h::Linkshell | 1u << h::Linkshell2}, {L"Tell", 1u << h::Tell}, {L"Battle", 1u << h::Battle}};
constexpr int tab_count = int(std::size(tabs));
constexpr float tab_top = 12, tab_height = 30, tab_left[tab_count + 1] = {20, 76, 150, 230, 348, 412, 500};
constexpr size_t history = 400;
template<size_t N> std::wstring wide(const char (&text)[N]) {   // the game's text: code page 932
    wchar_t out[N * 2];
    const int n = MultiByteToWideChar(932, 0, text, int(strnlen(text, N)), out, int(std::size(out)));
    return std::wstring(out, n > 0 ? n : 0);
}
std::wstring number(uint32_t v) { return std::to_wstring(v); }
std::wstring tenth(float v) { wchar_t s[32]; swprintf_s(s, L"%.1f", v); return s; }

// One panel's drawing surface (a picture in memory: the card has no part in it).
class Painter {
public:
    Painter() {
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()), "Direct2D");
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(write_.GetAddressOf())), "DirectWrite");
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_)), "imaging");
        for (unsigned i = 0; i < 256; ++i) { const float s = i / 255.f; linear_[i] = s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f); }
        for (unsigned i = 0; i < 4096; ++i) { const float l = i / 4095.f; encoded_[i] = uint8_t((l <= .0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - .055f) * 255 + .5f); }
    }
    void begin(int panel) {
        auto &s = surfaces_[panel];
        if (!s.target) {
            check(wic_->CreateBitmap(Hud::width(panel), Hud::height(panel), GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &s.bitmap), "panel picture");
            const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            check(d2d_->CreateWicBitmapRenderTarget(s.bitmap.Get(), props, &s.target), "panel target");
            s.target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            check(s.target->CreateSolidColorBrush(D2D1::ColorF(0, 0), &s.brush), "brush");
        }
        now_ = &s;
        s.target->BeginDraw();
        s.target->SetTransform(D2D1::Matrix3x2F::Scale(unit_pixels, unit_pixels));
        s.target->Clear(D2D1::ColorF(0, 0.f));
    }
    void end(std::vector<uint32_t> &pixels) {
        check(now_->target->EndDraw(), "panel drawing");
        UINT w = 0, hh = 0; now_->bitmap->GetSize(&w, &hh);
        pixels.resize(size_t(w) * hh);
        check(now_->bitmap->CopyPixels(nullptr, w * 4, UINT(pixels.size() * 4), reinterpret_cast<BYTE *>(pixels.data())), "panel pixels");
        // Direct2D blends as numbers; the compositor blends light: the same colours, premultiplied in linear light.
        for (auto &p : pixels) {
            const unsigned a = p >> 24;
            if (a == 0 || a == 255) continue;
            uint32_t out = a << 24;
            for (unsigned shift = 0; shift < 24; shift += 8) {
                const unsigned c = (std::min)(255u, ((p >> shift) & 255) * 255 / a);
                out |= uint32_t(encoded_[unsigned(linear_[c] * a / 255 * 4095 + .5f)]) << shift;
            }
            p = out;
        }
    }
    void card(float w, float height, bool lit, bool held, Colour c = card_colour) {
        const D2D1_ROUNDED_RECT r{{1, 1, w - 1, height - 1}, 14, 14};
        now_->target->FillRoundedRectangle(r, brush(c));
        if (lit || held) now_->target->DrawRoundedRectangle(r, brush(held ? selected_colour : rgb(0x9fc6ff, .9f)), 2.5f);
    }
    void box(float l, float t, float r, float b, float round, Colour c) { now_->target->FillRoundedRectangle({{l, t, r, b}, round, round}, brush(c)); }
    void line(float x1, float y1, float x2, float y2, Colour c) { now_->target->DrawLine({x1, y1}, {x2, y2}, brush(c), 1); }
    // HeadsUp's slanted bar, filled from the left.
    void bar(float x, float y, float w, float height, float fill, Colour c, Colour empty = empty_colour) {
        slant(x - 1, y - 1, w + 2, height + 2, 1, outline_colour);
        slant(x, y, w, height, 1, empty);
        if (fill > 0) slant(x, y, w, height, (std::min)(1.f, fill), c);
    }
    void mark(float x, float y, float w, float height, Colour c) { polygon({{x, y}, {x + w, y + height / 2}, {x, y + height}}, c); }
    void slant(float x, float y, float w, float height, float fill, Colour c) {
        const float lean = height * .4375f, span = (w - lean) * fill;
        polygon({{x + lean, y}, {x + lean + span, y}, {x + span, y + height}, {x, y + height}}, c);
    }
    void polygon(std::initializer_list<D2D1_POINT_2F> points, Colour c) {
        ComPtr<ID2D1PathGeometry> path; ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2d_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        sink->BeginFigure(*points.begin(), D2D1_FIGURE_BEGIN_FILLED);
        for (auto at = points.begin() + 1; at != points.end(); ++at) sink->AddLine(*at);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED); sink->Close();
        now_->target->FillGeometry(path.Get(), brush(c));
    }
    // Text with HeadsUp's dark outline; returns its width. `right`: x is its right edge. `room`: cut with "..." past it.
    float text(const std::wstring &s, float x, float y, float size, Colour c, bool right = false, float room = 0, bool outline = true, const wchar_t *family = L"Arial", DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_BOLD) {
        if (s.empty()) return 0;
        auto layout = lay(s, size, family, weight, room > 0 ? room : 2000, false);
        DWRITE_TEXT_METRICS m{}; layout->GetMetrics(&m);
        if (right) x -= m.width;
        if (outline) for (const auto &d : {D2D1_POINT_2F{-1, 0}, {1, 0}, {0, -1}, {0, 1}})
            now_->target->DrawTextLayout({x + d.x, y + d.y}, layout.Get(), brush(outline_colour));
        now_->target->DrawTextLayout({x, y}, layout.Get(), brush(c));
        return m.width;
    }
    ComPtr<IDWriteTextLayout> lay(const std::wstring &s, float size, const wchar_t *family, DWRITE_FONT_WEIGHT weight, float room, bool wrap) {
        auto &format = formats_[{size, family, int(weight)}];
        if (!format) check(write_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &format), "text format");
        ComPtr<IDWriteTextLayout> layout;
        check(write_->CreateTextLayout(s.c_str(), UINT32(s.size()), format.Get(), room, 2000, &layout), "text");
        if (!wrap) {
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            ComPtr<IDWriteInlineObject> dots;
            if (SUCCEEDED(write_->CreateEllipsisTrimmingSign(format.Get(), &dots))) { const DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; layout->SetTrimming(&t, dots.Get()); }
        }
        return layout;
    }
    ID2D1RenderTarget *target() const { return now_->target.Get(); }
    ID2D1SolidColorBrush *brush(Colour c) { now_->brush->SetColor({c.r, c.g, c.b, c.a}); return now_->brush.Get(); }
    void icon(unsigned id, float x, float y, float size, const std::wstring &file) {
        auto &bitmap = now_->icons[id];
        if (!bitmap && !now_->missing[id]) {
            std::vector<uint32_t> pixels; unsigned w = 0, hh = 0;
            now_->missing[id] = !read_icon(file, id, pixels, w, hh) ||
                FAILED(now_->target->CreateBitmap({w, hh}, pixels.data(), w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bitmap));
        }
        if (bitmap) now_->target->DrawBitmap(bitmap.Get(), {x, y, x + size, y + size});
    }
private:
    struct Surface {
        ComPtr<IWICBitmap> bitmap; ComPtr<ID2D1RenderTarget> target; ComPtr<ID2D1SolidColorBrush> brush;
        std::map<unsigned, ComPtr<ID2D1Bitmap>> icons; std::map<unsigned, bool> missing;
    };
    // A status icon from the game's own file: records of 0x1800 bytes, each holding a bitmap (8-bit with a palette, or
    // 32-bit; half-scale alpha).
    static bool read_icon(const std::wstring &file, unsigned id, std::vector<uint32_t> &pixels, unsigned &w, unsigned &height) {
        FILE *f = nullptr;
        if (_wfopen_s(&f, file.c_str(), L"rb") || !f) return false;
        std::vector<uint8_t> r(0x1800);
        const bool read = !std::fseek(f, long(id) * 0x1800, SEEK_SET) && std::fread(r.data(), 1, r.size(), f) == r.size();
        std::fclose(f);
        for (size_t at = 0; read && at <= 1024; ++at) {
            if (std::memcmp(&r[at], "\x28\0\0\0", 4)) continue;
            int32_t bw, bh; uint16_t depth;
            std::memcpy(&bw, &r[at + 4], 4); std::memcpy(&bh, &r[at + 8], 4); std::memcpy(&depth, &r[at + 14], 2);
            const int rows = std::abs(bh);
            if (bw <= 0 || bw > 256 || rows <= 0 || rows > 256 || (depth != 8 && depth != 32)) continue;
            const size_t palette = at + 40, data = palette + (depth == 8 ? 1024 : 0), stride = depth == 32 ? size_t(bw) * 4 : size_t(bw + 3) / 4 * 4;
            if (data + stride * rows > r.size()) continue;
            w = unsigned(bw); height = unsigned(rows); pixels.resize(size_t(w) * height);
            for (int y = 0; y < rows; ++y) for (int x = 0; x < bw; ++x) {
                const size_t line = data + size_t(bh > 0 ? rows - 1 - y : y) * stride;
                const uint8_t *p = depth == 32 ? &r[line + size_t(x) * 4] : &r[palette + size_t(r[line + x]) * 4];
                const unsigned a = (std::min)(255u, p[3] * 2u);
                pixels[size_t(y) * w + x] = a << 24 | (p[2] * a / 255) << 16 | (p[1] * a / 255) << 8 | (p[0] * a / 255);
            }
            return true;
        }
        return false;
    }
    ComPtr<ID2D1Factory> d2d_; ComPtr<IDWriteFactory> write_; ComPtr<IWICImagingFactory> wic_;
    std::map<std::tuple<float, std::wstring, int>, ComPtr<IDWriteTextFormat>> formats_;
    Surface surfaces_[panel_count], *now_ = nullptr;
    float linear_[256]; uint8_t encoded_[4096];
};

// HeadsUp's plate in `w` units, its statuses to the right (two rows) or, for a target, under the bar.
void plate(Painter &p, const h::Person &row, const h::TargetOf *of, float x, float y, float w, const std::wstring &icons) {
    const bool away = row.flags & h::Away, target = of != nullptr, numbers = (row.flags & h::HasHp) && !target;
    const std::wstring job = wide(row.job);
    const float name_x = job.empty() ? 0.f : 48.f, bar_y = y + 31;
    if (row.flags & h::Selected) p.mark(x - 16, bar_y - 1, 12, 18, selected_colour);
    p.text(job, x, y + 7, 16, job_colour(row.job));
    p.text(wide(row.name), x + name_x, y, 25, row.flags & h::Selected ? selected_colour : text_colour, false, w - name_x - 95);
    if (!(row.flags & h::NoHp)) {
        if (!away) p.text(numbers ? number(row.hp) : std::to_wstring(row.hp_percent) + L"%", x + w, y, 25, hp_number(row.hp_percent), true);
        p.bar(x, bar_y, w, 16, away ? 0 : row.hp_percent / 100.f, hp_colour);
    }
    const bool mp = numbers && (row.flags & h::HasMp);
    if (mp) p.bar(x + 4, bar_y + 20, w - 4, 4, away ? 0 : row.mp_percent / 100.f, mp_colour);
    const float detail_y = y + 58;
    if (numbers && !away) for (unsigned i = 0, full = (std::min)(3u, row.tp / 1000); i < full; ++i) p.bar(x + w - 33 * float(full - i) + 2, detail_y, 30, 15, 1, tp_colour);
    float dx = x;
    const auto detail = [&](const std::wstring &s, Colour c) { if (!s.empty()) dx += p.text(s, dx, detail_y - 2, 19, c) + 12; };
    if (away) { detail(wide(row.note), text_colour); return; }
    if (mp) detail(number(row.mp), mp_colour);
    if (numbers) detail(number(row.tp), tp_colour);
    if (row.distance >= 0) detail(tenth(row.distance), text_colour);
    if (numbers && (row.flags & h::Leader)) detail(L"Leader", text_colour);
    if (numbers && (row.flags & h::Sync)) detail(L"Sync", text_colour);
    if (target) {
        float end = x + w;
        if (of->name[0]) {
            std::wstring to = L"\x2192 " + wide(of->name) + (of->uncertain ? L" ?" : L"");
            if (of->known) to += L"  " + std::to_wstring(of->hp_percent) + L"%";
            end -= p.text(to, end, detail_y - 2, 19, rgb(0xd6dae2), true, 230) + 10;
        }
        for (unsigned i = 0; i < row.statuses && dx + 26 <= end; ++i, dx += 28) p.icon(row.status[i], dx, detail_y - 4, 26, icons);
    } else for (unsigned i = 0; i < row.statuses && i < 10; ++i)
        p.icon(row.status[i], x + w + 14 + float(i % 5) * 29, y + 22 + float(i / 5) * 29, 26, icons);
}
void small_row(Painter &p, const h::Person &row, float x, float y, float w) {
    const bool away = row.flags & h::Away;
    p.text(wide(row.name), x, y, 19, row.flags & h::Selected ? selected_colour : text_colour, false, w - 70);
    if (!away) p.text(number(row.hp), x + w, y, 19, hp_number(row.hp_percent), true);
    p.bar(x, y + 24, w, 9, away ? 0 : row.hp_percent / 100.f, hp_colour);
}
} // namespace

unsigned Hud::width(int panel) { return unsigned(sizes[panel].w * unit_pixels); }
unsigned Hud::height(int panel) { return unsigned(sizes[panel].h * unit_pixels); }
void Hud::start() { thread_ = std::thread([this] { run(); }); }
void Hud::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    if (auto *shared = shared_.exchange(nullptr)) UnmapViewOfFile(shared);
    if (mapping_) { CloseHandle(mapping_); mapping_ = nullptr; }
}
bool Hud::open() {
    if (shared_) return true;
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(h::Shared), h::mapping_name);
    auto *view = mapping_ ? static_cast<h::Shared *>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(h::Shared))) : nullptr;
    if (!view && mapping_) { CloseHandle(mapping_); mapping_ = nullptr; }
    shared_ = view;
    return view != nullptr;
}
void Hud::frame(Layout &layout, bool drawn) {
    if (auto *shared = shared_.load(); shared && drawn && !stop_) shared->reader_ticks = GetTickCount();
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < panel_count; ++i) {
        auto &p = layout.panels[i];
        p.aspect = sizes[i].h / sizes[i].w; p.shown = shown_[i].shown && shown_[i].serial && (!hidden_ || i == ControlsPanel); p.used = shown_[i].used;
    }
}
void Hud::controls(const Controls::View *view) {
    std::lock_guard<std::mutex> lock(mutex_);
    controls_open_ = view != nullptr;
    if (view) controls_ = *view;
}
void Hud::hint(const std::string &opener) { std::lock_guard<std::mutex> lock(mutex_); hint_ = opener; }
bool Hud::picture(int panel, unsigned &serial, std::vector<uint32_t> &pixels) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shown_[panel].serial == serial) return false;
    serial = shown_[panel].serial; pixels = shown_[panel].pixels;
    return true;
}
void Hud::click(int panel, float u, float v) {
    if (panel != ChatPanel) return;
    const float x = u * sizes[ChatPanel].w, y = v * sizes[ChatPanel].h;
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < tab_count; ++i) if (y < tab_top + tab_height + 6 && x >= tab_left[i] && x < tab_left[i + 1]) { tab_ = i; scroll_ = 0; }
}
void Hud::scroll(float lines) { std::lock_guard<std::mutex> lock(mutex_); scroll_ = std::clamp(scroll_ + lines, 0.f, float(history)); }
void Hud::point(int panel, bool held) { std::lock_guard<std::mutex> lock(mutex_); lit_ = panel; held_ = held; }

void Hud::run() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    try {
        Painter p;
        std::string keys[panel_count];
        auto state = std::make_unique<h::State>();
        uint32_t chat_seen = 0, reset_seen = 0, line_serial = 0;
        bool first = true;
        for (; !stop_; Sleep(33)) {
            if (!open()) continue;
            auto *shared = shared_.load();
            if (!vr::snapshot(shared->state.sequence, shared->state, *state)) continue;
            const bool live = state->magic_value == h::magic && state->version_value == h::version && state->bytes == sizeof(h::State) &&
                state->in_game && state->show & 1 && GetTickCount() - state->ticks < 3000;
            if (live) room_level_ = (state->show & 2) != 0;
            if (first && live) { reset_seen = state->reset; first = false; }
            if (live && state->reset != reset_seen) { reset_seen = state->reset; reset_ = true; }
            if (live) {
                if (state->chat_last < chat_seen) chat_seen = 0;   // (the add-on started again)
                for (uint32_t s = (std::max)(chat_seen + 1, state->chat_last > h::chat_lines - 1 ? state->chat_last - (h::chat_lines - 1) : 1); s <= state->chat_last; ++s) {
                    const auto &line = state->chat[s % h::chat_lines];
                    if (line.serial != s) continue;
                    lines_.push_back({(std::min)(line.kind, uint8_t(h::ChatKinds - 1)), wide(line.time), wide(line.text)});
                    if (lines_.size() > history) lines_.pop_front();
                    ++line_serial;
                }
                chat_seen = state->chat_last;
            }
            int lit, tab; bool held, controls_open; float scroll; Controls::View controls; std::string hint;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                lit = lit_; tab = tab_; held = held_; scroll = scroll_; controls_open = controls_open_; controls = controls_; hint = hint_;
            }
            const std::wstring icons = wide(state->icons);
            for (auto *person = state->party; person != state->party + h::party_rows; ++person) person->distance = std::round(person->distance * 10) / 10;
            for (auto *person : {&state->target, &state->subtarget}) person->distance = std::round(person->distance * 10) / 10;
            unsigned members = 0, allies = 0;
            for (unsigned i = 0; i < 6; ++i) members += state->party[i].flags & h::Present;
            for (unsigned i = 6; i < h::party_rows; ++i) allies += state->party[i].flags & h::Present;
            const bool target = state->target.flags & h::Present, sub = state->subtarget.flags & h::Present, casting = state->cast >= 0;
            const bool there[panel_count] = {live, live && members > 1, live && (target || sub), live, live && allies > 0, controls_open, !hint.empty()};
            for (int i = 0; i < panel_count; ++i) {
                const Size size = sizes[i];
                std::string key;
                float height = size.h;
                if (there[i]) {
                    const auto add = [&](const void *data, size_t bytes) { key.append(static_cast<const char *>(data), bytes); };
                    const bool flags[]{lit == i, lit == i && held};
                    add(flags, sizeof flags);
                    switch (i) {
                    case SelfPanel: height = casting ? size.h : size.h - 40; add(&state->party[0], sizeof(h::Person)); if (casting) { add(&state->cast, 4); add(state->cast_name, 32); } break;
                    case PartyPanel: height = pad * 2 + row_height * float(members); add(state->party, 6 * sizeof(h::Person)); break;
                    case TargetPanel: height = pad * 2 + row_height * float(target + sub) - 4; add(&state->target, 2 * sizeof(h::Person) + 2 * sizeof(h::TargetOf)); break;
                    case ChatPanel: { const int lines = int(scroll); add(&line_serial, 4); add(&tab, 4); add(&lines, 4); break; }
                    case AlliancePanel: add(state->party + 6, 12 * sizeof(h::Person)); break;
                    case ControlsPanel:
                        for (const auto *s : {&controls.controller, &controls.about, &controls.note}) key += *s + '\n';
                        for (const auto &row : controls.rows) key += row + '\n';
                        for (const auto &game : controls.games) key += game + '\n';
                        add(&controls.listening, 4); break;
                    case HintPanel: key += hint; break;
                    }
                }
                if (key == keys[i]) continue;
                keys[i] = key;
                if (key.empty()) { std::lock_guard<std::mutex> lock(mutex_); shown_[i].shown = false; continue; }
                const bool is_lit = lit == i, is_held = is_lit && held;
                p.begin(i);
                if (i != HintPanel) p.card(size.w, height, is_lit, is_held, i == ChatPanel ? rgb(0x101720, .74f) : i == ControlsPanel ? rgb(0x101720, .9f) : card_colour);
                const float w = size.w - side * 2;
                switch (i) {
                case SelfPanel:
                    plate(p, state->party[0], nullptr, side, pad, w - 150, icons);
                    if (casting) {
                        p.bar(side, pad + 98, w, 22, state->cast, rgb(0xc9b6ff), rgb(0x2c3542, .85f));
                        p.text(wide(state->cast_name), side + 14, pad + 97, 19, text_colour, false, w - 80);
                    }
                    break;
                case PartyPanel: {
                    float y = pad;
                    for (unsigned m = 0; m < 6; ++m) if (state->party[m].flags & h::Present) { plate(p, state->party[m], nullptr, side, y, w - 150, icons); y += row_height; }
                    break;
                }
                case TargetPanel: {
                    float y = pad;
                    if (target) { plate(p, state->target, &state->target_of, side, y, w, icons); y += row_height; }
                    if (sub) plate(p, state->subtarget, &state->subtarget_of, side, y, w, icons);
                    break;
                }
                case AlliancePanel:
                    for (unsigned m = 0; m < 12; ++m) if (state->party[m + 6].flags & h::Present)
                        small_row(p, state->party[m + 6], side + float(m / 6) * (w / 2 + 10), pad + float(m % 6) * 45, w / 2 - 10);
                    break;
                case ChatPanel: {
                    for (int t = 0; t < tab_count; ++t) {
                        if (t == tab) p.box(tab_left[t], tab_top, tab_left[t + 1] - 6, tab_top + tab_height, 9, rgb(0x3d5a80));
                        p.text(tabs[t].name, tab_left[t] + 12, tab_top + 3, 18, t == tab ? text_colour : rgb(0xaab4c2), false, 0, false, L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD);
                    }
                    const float top = tab_top + tab_height + 10;
                    float y = height - 12;
                    int skip = int(scroll);
                    p.target()->PushAxisAlignedClip({0, top, size.w, height - 6}, D2D1_ANTIALIAS_MODE_ALIASED);
                    for (auto line = lines_.rbegin(); line != lines_.rend() && y > top; ++line) {
                        if (!(tabs[tab].kinds >> line->kind & 1) || skip-- > 0) continue;
                        auto layout = p.lay(line->time + L"  " + line->text, 23, L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, w, true);
                        layout->SetFontSize(17, {0, UINT32(line->time.size())});
                        DWRITE_TEXT_METRICS m{}; layout->GetMetrics(&m);
                        y -= m.height;
                        ComPtr<ID2D1SolidColorBrush> grey;
                        p.target()->CreateSolidColorBrush(D2D1::ColorF(0x9aa4b2), &grey);
                        layout->SetDrawingEffect(grey.Get(), {0, UINT32(line->time.size())});
                        p.target()->DrawTextLayout({side, y}, layout.Get(), p.brush(rgb(kind_colours[line->kind])));
                    }
                    p.target()->PopAxisAlignedClip();
                    if (scroll >= 1) p.text(L"\x25BC newer below", size.w - side, tab_top + 3, 18, selected_colour, true, 0, false, L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD);
                    break;
                }
                case HintPanel: {   // a card with a glow round it (in the room left for it)
                    const float m = 12;
                    const D2D1_ROUNDED_RECT r{{m, m, size.w - m, height - m}, 16, 16};
                    for (const auto &[stroke, alpha] : {std::pair{22.f, .14f}, std::pair{15.f, .28f}, std::pair{8.f, .55f}})
                        p.target()->DrawRoundedRectangle(r, p.brush(rgb(0xffb833, alpha)), stroke);
                    p.target()->FillRoundedRectangle(r, p.brush(rgb(0x101720, .92f)));
                    p.target()->DrawRoundedRectangle(r, p.brush(selected_colour), 2.5f);
                    const auto line = [&](const std::string &s, float x, float y, float size, Colour c, DWRITE_FONT_WEIGHT weight) {
                        return p.text(std::wstring(s.begin(), s.end()), x, y, size, c, false, 0, false, L"Segoe UI", weight);   // (ours: ASCII)
                    };
                    line("Change your controls", 34, 24, 22, selected_colour, DWRITE_FONT_WEIGHT_SEMI_BOLD);
                    float x = 34;
                    x += line("Hold", x, 62, 18, text_colour, DWRITE_FONT_WEIGHT_NORMAL) + 5;
                    x += line(hint, x, 62, 18, selected_colour, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 5;
                    line("to open the Controls panel.", x, 62, 18, text_colour, DWRITE_FONT_WEIGHT_NORMAL);
                    line("Tap it to show or hide the panels.", 34, 96, 16, rgb(0xaab4c2), DWRITE_FONT_WEIGHT_NORMAL);
                    break;
                }
                case ControlsPanel: {   // (its places: controls.hpp, where the clicks are taken apart)
                    const auto ui = [&](const std::string &s, float x, float y, float size, Colour c, float room, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_SEMI_BOLD) {
                        return p.text(std::wstring(s.begin(), s.end()), x, y, size, c, false, room, false, L"Segoe UI", weight);   // (ours: ASCII)
                    };
                    p.text(L"Controls: " + std::wstring(controls.controller.begin(), controls.controller.end()), side, 16, 26, text_colour);
                    ui(controls.note, side, 56, 18, controls.listening >= 0 ? selected_colour : rgb(0xaab4c2), w);
                    constexpr float name_room = 250;   // a row: what it does in the game and the pad button that does it, its controls, its x
                    for (int t = 1; t < target_count; ++t) {
                        float x, y; controls_row_at(t, x, y);
                        const std::string &row = controls.rows[t], &game = controls.games[t];
                        if (t == controls.listening) p.box(x - 8, y + 2, x + controls_column - 12, y + controls_row - 2, 8, rgb(0x3d5a80));
                        const float used = ui(game.empty() ? target_labels[t] : game, x, y + 8, 17, text_colour, name_room - 8);
                        if (!game.empty() && used < name_room - 30) ui(target_labels[t], x + used + 7, y + 12, 13, rgb(0x8893a2), name_room - 8 - used - 7, DWRITE_FONT_WEIGHT_NORMAL);
                        ui(row.empty() ? "-" : row, x + name_room, y + 10, 16, row.empty() ? rgb(0x6b7684) : rgb(0xd6dae2), controls_column - name_room - 52, DWRITE_FONT_WEIGHT_NORMAL);
                        if (!row.empty() && t != ShowHide) p.text(L"\x00D7", x + controls_column - 40, y + 4, 22, rgb(0xaab4c2), false, 0, false, L"Segoe UI");
                    }
                    if (!controls.about.empty()) {   // what the controller has: "# " a heading, "- " an item, else a paragraph
                        const float room = controls_width - controls_about - side;
                        p.box(controls_about - 16, controls_top, controls_about - 15, controls_top + controls_rows * controls_row, 0, rgb(0x2c3542));
                        ui("Available controls", controls_about, controls_top, 19, text_colour, room);
                        float y = controls_top + 30;
                        for (size_t at = 0; at < controls.about.size();) {
                            const size_t end = (std::min)(controls.about.find('\n', at), controls.about.size());
                            const std::string line = controls.about.substr(at, end - at);
                            at = end + 1;
                            if (line.rfind("# ", 0) == 0) {
                                y += 8;
                                ui(line.substr(2), controls_about, y, 16, line.find("Shift") != std::string::npos ? selected_colour : text_colour, room);
                                y += 24;
                                continue;
                            }
                            const bool item = line.rfind("- ", 0) == 0;
                            const std::string body = item ? line.substr(2) : line;
                            if (item) p.text(L"\x2022", controls_about + 2, y, 15, rgb(0x8893a2), false, 0, false, L"Segoe UI");
                            const float indent = item ? 16.f : 0.f;
                            auto layout = p.lay(std::wstring(body.begin(), body.end()), 15, L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, room - indent, true);
                            DWRITE_TEXT_METRICS m{}; layout->GetMetrics(&m);
                            p.target()->DrawTextLayout({controls_about + indent, y}, layout.Get(), p.brush(rgb(0xc4cad4)));
                            y += m.height + (item ? 2.f : 6.f);
                        }
                    }
                    for (const auto &[x, name] : {std::pair{20.f, "Defaults"}, std::pair{controls_width - 230, "Done"}}) {
                        p.box(x, controls_height - 60, x + 210, controls_height - 16, 10, rgb(0x2c3542));
                        ui(name, x + 24, controls_height - 51, 20, text_colour, 180);
                    }
                    break;
                }
                }
                std::vector<uint32_t> pixels;
                p.end(pixels);
                std::lock_guard<std::mutex> lock(mutex_);
                auto &s = shown_[i];
                s.shown = true; s.used = height / size.h; s.pixels = std::move(pixels); ++s.serial;
            }
        }
    } catch (const std::exception &e) {   // the HUD goes; the game's picture stays
        std::fprintf(stderr, "VR HUD: %s\n", e.what());
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto &s : shown_) s.shown = false;
        stop_ = true;
    }
    CoUninitialize();
}
} // namespace xi12::vrhost

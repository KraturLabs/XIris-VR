#pragma once

// The VR HUD's numbers, from the add-on in the game (addons/vrhud, which declares the same layout to LuaJIT) to the
// 64-bit presenter that draws them. One writer; the sequence is odd while it writes. Text is as the game has it
// (code page 932). The renderer has no part in this.
#include <windows.h>
#include <cstdint>
#include <cstddef>

namespace xi12::vr::hud {
constexpr wchar_t mapping_name[] = L"Local\\XIris-VR-HUD";
constexpr uint32_t magic = 0x55485258, version = 1;
enum PersonFlags : uint8_t { Present = 1, Away = 2, Leader = 4, Sync = 8, Selected = 16, HasMp = 32, HasHp = 64, NoHp = 128 };   // (HasHp: the number, not only the percent)
// What a chat line is (its colour and its tab).
enum ChatKind : uint8_t { System, Say, Shout, Tell, Party, Linkshell, Linkshell2, Emote, Battle, Npc, Echo, ChatKinds };

struct Person {
    char name[28], job[4];
    uint8_t flags, hp_percent, mp_percent, statuses;
    uint32_t hp, mp, tp;
    float distance;             // below 0: not known
    uint16_t status[32];        // debuffs first
    char note[28];              // the zone's name when away
};
struct TargetOf { char name[28]; uint8_t known, hp_percent, uncertain, pad; };
struct ChatLine {
    uint32_t serial;            // 1 is the first line; kept at (serial % chat_lines)
    uint8_t kind, pad[3];
    char time[8], text[256];
};
constexpr uint32_t party_rows = 18, chat_lines = 64;
struct State {
    uint32_t magic_value, version_value, bytes;
    volatile LONG sequence;
    uint32_t in_game, ticks;    // ticks: GetTickCount at the write (a stale HUD hides)
    float cast;                 // 0 to 1 while casting, below 0 otherwise
    uint32_t chat_last;         // the newest line's serial
    uint32_t show, reset;       // the add-on's switches: 1 show, 2 panels level with your room (else with the game's world);
                                // counts up for "put the panels back"
    char cast_name[32], icons[260];   // icons: the status icons' DAT file
    Person party[party_rows], target, subtarget;
    TargetOf target_of, subtarget_of;
    ChatLine chat[chat_lines];
};
struct Shared {
    State state;
    volatile uint32_t reader_ticks;   // GetTickCount of the presenter's last look: the add-on hides the game's own HUD
                                      // only while something draws ours
};
static_assert(sizeof(Person) == 144 && sizeof(TargetOf) == 32 && sizeof(ChatLine) == 272);
static_assert(offsetof(State, party) == 332 && sizeof(State) == 332 + 20 * 144 + 2 * 32 + 64 * 272);
} // namespace xi12::vr::hud

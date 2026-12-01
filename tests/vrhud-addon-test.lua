-- Offline test of addons/vrhud (no game, no Ashita): luajit tests\vrhud-addon-test.lua [--hold seconds]
-- A stand-in game (party, targets, chat) runs the real add-on; what it shares is read back as the presenter would.
-- --hold keeps it running with the real mapping's name, so the presenter's panels can be looked at.
local ffi, bit = require('ffi'), require('bit');
local root = (arg and arg[0] or ''):match('^(.*)[\\/]tests[\\/]') or '.';
local hold = arg[1] == '--hold' and tonumber(arg[2]) or 0;
if hold == 0 then vrhud_mapping = 'Local\\XIris-VR-HUD-TEST'; end
package.path = root .. '\\addons\\vrhud\\?.lua;' .. package.path;
local tests = 0;
local function check(ok, what) tests = tests + 1; if not ok then error('FAIL: ' .. what, 2); end end

-- ---- the stand-in game
local game = { tick = 0, sent = {}, blocked = {} };
local names = { 'Rowan', 'Aster', 'Brann', 'Mira', 'Kestrel', 'Sylvie' };
local members = {};
for i = 1, 6 do
    members[i - 1] = { name = names[i], id = 1000 + i, index = 0x400 + i, zone = i == 5 and 110 or 245, hp = 1803 - i * 37, mp = 188 + i * 40,
        tp = ({ 1750, 999, 1000, 2000, 2500, 3000 })[i], hpp = 100 - i * 8, mpp = 65, job = ({ 1, 2, 3, 4, 5, 6 })[i], sub = 3, flags = i == 3 and 0x100 or 0 };
end
for i = 6, 9 do members[i] = { name = 'Ally' .. i, id = 2000 + i, index = 0x500 + i, zone = 245, hp = 1500 - i * 90, mp = 100, tp = 0, hpp = 100 - i * 5, mpp = 50, job = 1, sub = 0, flags = 0 }; end
local entities = { [0x40] = { name = 'Forest Hare', id = 0x10F5040, hpp = 76, distance = 8.6 * 8.6, spawn = 0x10, tot = 0x401 } };
for _, m in pairs(members) do if m.zone == 245 then entities[m.index] = { name = m.name, id = m.id, hpp = m.hpp, distance = 25, spawn = 0x0D, tot = 0 }; end end
local main, sub, sub_active = 0x40, 0x403, 0;
local function m(i) return members[i]; end
local party = {
    GetMemberIsActive = function(_, i) return m(i) and 1 or 0; end, GetMemberServerId = function(_, i) return m(i) and m(i).id or 0; end,
    GetMemberTargetIndex = function(_, i) return m(i) and m(i).index or 0; end, GetMemberZone = function(_, i) return m(i) and m(i).zone or 0; end,
    GetMemberMainJob = function(_, i) return m(i).job; end, GetMemberSubJob = function(_, i) return m(i).sub; end,
    GetMemberName = function(_, i) return m(i).name; end, GetMemberHP = function(_, i) return m(i).hp; end, GetMemberMP = function(_, i) return m(i).mp; end,
    GetMemberTP = function(_, i) return m(i).tp; end, GetMemberHPPercent = function(_, i) return m(i).hpp; end,
    GetMemberMPPercent = function(_, i) return m(i).mpp; end, GetMemberFlagMask = function(_, i) return m(i).flags; end,
    GetAlliancePartyLeaderServerId1 = function() return 1001; end, GetAlliancePartyLeaderServerId2 = function() return 0; end,
    GetAlliancePartyLeaderServerId3 = function() return 0; end };
local logged_in, cast_percent = 2, 1;
local player = { GetLoginStatus = function() return logged_in; end, GetMPMax = function() return 300; end,
    GetBuffs = function() return { [0] = 33, 40, 43, 13, 255, 255 }; end };
local entity = { GetServerId = function(_, i) return entities[i] and entities[i].id or 0; end, GetName = function(_, i) return entities[i].name; end,
    GetHPPercent = function(_, i) return entities[i].hpp; end, GetDistance = function(_, i) return entities[i].distance; end,
    GetTargetedIndex = function(_, i) return entities[i].tot; end, GetSpawnFlags = function(_, i) return entities[i].spawn; end };
local target = { GetTargetIndex = function(_, i) return i == 0 and (sub_active == 1 and sub or main) or main; end,
    GetIsSubTargetActive = function() return sub_active; end, GetIsActive = function() return main ~= 0 and 1 or 0; end };
local memory = { GetParty = function() return party; end, GetPlayer = function() return player; end, GetEntity = function() return entity; end,
    GetTarget = function() return target; end, GetCastBar = function() return { GetPercent = function() return cast_percent; end }; end };
local resources = { GetString = function(_, _, id) return 'Zone ' .. id; end, GetSpellById = function(_, id) return { Name = { 'Spell ' .. id } }; end };
local install = (os.getenv('TEMP') or '.') .. '\\vrhud-test-none';
local icons_dat = os.getenv('VRHUD_ICONS');
AshitaCore = { GetMemoryManager = function() return memory; end, GetResourceManager = function() return resources; end, GetInstallPath = function() return install; end,
    GetPointerManager = function() return { Get = function() return 0; end }; end,
    GetChatManager = function() return { ParseAutoTranslate = function(_, s) return s; end }; end };
ashita = { events = { register = function(event, _, f) game[event] = f; end }, memory = {}, bits = {} };
addon = {};
function T(t) return t; end
string.strip_colors = function(s) return (s:gsub('[\30\31].', '')); end
string.strip_translate = function(s) return s; end
string.args = function(s) local out = {}; for w in s:gmatch('%S+') do out[#out + 1] = w; end return out; end
ImGuiCond_FirstUseEver = 4;
package.preload['common'] = function() return {}; end
package.preload['settings'] = function() return { load = function(d) return d; end, register = function() end, save = function() game.saved = true; end }; end
local click = {};
package.preload['imgui'] = function() return setmetatable({ Begin = function() return true; end,
    Checkbox = function(label, v) if click[label] then click[label] = nil; v[1] = not v[1]; return true; end return false; end,
    Button = function(label) local c = click[label]; click[label] = nil; return c; end }, { __index = function() return function() end; end }); end

dofile(root .. '\\addons\\vrhud\\vrhud.lua');
local kernel = ffi.load('kernel32');
ffi.cdef[[ void __stdcall Sleep(uint32_t); ]]
local name = vrhud_mapping or 'Local\\XIris-VR-HUD';
local mapping = kernel.CreateFileMappingA(ffi.cast('void*', -1), nil, 4, 0, ffi.sizeof('vrhud_shared'), name);
local shared = ffi.cast('vrhud_shared*', kernel.MapViewOfFile(mapping, 0xF001F, 0, 0, ffi.sizeof('vrhud_shared')));
local s = shared.state;
local function frame() kernel.Sleep(90); game.d3d_present(); end   -- (the add-on's 66 ms, plus a step of GetTickCount: about 16)
local function say(mode, text) game.text_in({ mode = mode, message_modified = text, blocked = false }); end
local function str(p) return ffi.string(p); end

frame();
check(s.magic == 0x55485258 and s.version == 1 and s.bytes == ffi.sizeof('vrhud_state') and s.sequence % 2 == 0 and s.in_game == 1, 'the state is there');
check(str(s.party[0].name) == 'Rowan' and str(s.party[0].job) == 'WAR' and s.party[0].hp == 1766 and s.party[0].tp == 1750, 'yourself');
check(bit.band(s.party[0].flags, 1 + 4 + 32 + 64) == 1 + 4 + 32 + 64, 'present, leader, with MP and HP');
check(s.party[0].statuses == 4 and s.party[0].status[0] == 13, 'your statuses, the debuff first');
check(bit.band(s.party[4].flags, 2) == 2 and str(s.party[4].note) == 'Zone 110' and s.party[4].distance < 0, 'a member in another zone');
check(bit.band(s.party[2].flags, 8) == 8 and s.party[10].flags == 0 and str(s.party[6].name) == 'Ally6', 'sync, an empty row, the alliance');
check(str(s.target.name) == 'Forest Hare' and s.target.hp_percent == 76 and math.abs(s.target.distance - 8.6) < .01 and bit.band(s.target.flags, 64) == 0, 'the target');
check(str(s.target_of.name) == 'Rowan' and s.target_of.uncertain == 1 and s.subtarget.flags == 0 and s.cast < 0, 'the target\'s target; no sub-target, no cast');
entities[0x41] = { name = 'Zauko', id = 0x10F5041, hpp = 100, distance = 50, spawn = 2, tot = 0 }; main = 0x41; frame();
check(bit.band(s.target.flags, 128) == 128 and s.target_of.name[0] == 0, 'a plain NPC shows no HP'); main = 0x40;
sub_active = 1; frame();
check(str(s.subtarget.name) == 'Brann' and bit.band(s.party[2].flags, 16) == 16 and bit.band(s.party[0].flags, 16) == 0, 'a sub-target, marked in the party');
sub_active = 0; cast_percent = .4; frame();
check(math.abs(s.cast - .4) < .01, 'casting');
for _ = 1, 8 do frame(); end
check(s.cast < 0, 'a cast bar that stopped moving is over');
local before = s.chat_last;
say(13, '(Aster) ready to pull'); say(0x114, '\30\2<Mira>\30\1 selling\7two lines'); say(12, 'Brann>> \239\39x\0\0y'); say(20, '   '); frame();
check(s.chat_last == before + 4, 'chat lines, one per line, empty ones left out');
local function line(i) return s.chat[(before + i) % 64]; end
check(line(1).kind == 4 and str(line(1).text) == '(Aster) ready to pull' and line(1).serial == before + 1, 'party chat');
check(line(2).kind == 8 and str(line(2).text) == '<Mira> selling' and str(line(3).text) == 'two lines', 'colour codes out, a mode\'s low byte, lines split');
check(line(4).kind == 3 and #str(line(1).time) == 5, 'a tell; the time');
say(1, ('x'):rep(600)); frame();
check(#str(line(5).text) == 255, 'a long line is cut to its place');
game.text_in({ mode = 1, message_modified = 'hidden', blocked = true }); frame();
check(s.chat_last == before + 5, 'a blocked line is not shown');
-- The game's own windows go only while something draws ours.
check(#game.sent == 0, 'nothing asked of the renderer without one');
shared.reader_ticks = kernel.GetTickCount(); frame();
click['Put the panels back'] = true; local reset = s.reset;
game.command({ command = '/vrhud', blocked = false }); frame(); frame();
check(s.reset == reset + 1, 'the panels put back');
click['Our HUD in the headset'] = true; frame(); frame();
check(s.show == 0 and game.saved, 'switched off, and remembered');
click['Our HUD in the headset'] = true; frame(); frame();
check(s.show == 1, 'and on again');
game.command({ command = '/vrhud level', blocked = false }); frame(); check(s.show == 3, 'panels level with the room');
game.command({ command = '/vrhud level', blocked = false }); frame(); check(s.show == 1, 'and with the world again');
logged_in = 0; frame(); check(s.in_game == 0, 'nothing shown at the title'); logged_in = 2; frame();

if hold > 0 then
    if icons_dat then ffi.copy(s.icons, icons_dat); end
    local lines = { { 9, 'Aster : anyone need a raise?' }, { 14, '<Mira> selling crystals in Jeuno' }, { 12, 'Brann>> need a raise later?' }, { 13, '(Kestrel) pulling the next one' },
        { 20, 'Rowan hits the Forest Hare for 84 points of damage.' }, { 60, 'Kestrel casts Haste on Rowan.' }, { 121, '=== Area: Lower Jeuno ===' }, { 0x96, 'Moogle : Welcome home, kupo! Your Mog House is just as you left it, and a little dusty.' } };
    for _, l in ipairs(lines) do say(l[1], l[2]); end
    local stop = os.time() + hold;
    sub_active = 1;
    while os.time() < stop do
        cast_percent = (cast_percent + .03) % 1; frame();
        if icons_dat then ffi.copy(s.icons, icons_dat); end
    end
end
game.unload();
check(s.in_game == 0, 'gone when the add-on is unloaded');
print(('vrhud add-on: %d checks passed'):format(tests));

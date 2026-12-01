addon.name    = 'vrhud';
addon.author  = 'KraturLabs';
addon.version = '0.1';
addon.desc    = 'The numbers of the headset\'s own HUD (party, target, chat): /vrhud opens the settings';
-- Reads the party, targets, cast bar and chat and writes them to shared memory (src/vr/hud.hpp), where the VR presenter
-- draws them as panels around you. Draws nothing in the game itself. While the presenter draws them, the game's own HUD
-- windows are left out of the headset's menu panel (the renderer's "hud_hide"; the desktop's picture is unchanged).
-- The party, target and status code is HeadsUp's.
require('common');
local ffi, bit = require('ffi'), require('bit');
local imgui, settings = require('imgui'), require('settings');
local model, status = require('model'), require('status');
ffi.cdef[[
typedef struct { char name[28], job[4]; uint8_t flags, hp_percent, mp_percent, statuses; uint32_t hp, mp, tp;
    float distance; uint16_t status[32]; char note[28]; } vrhud_person;
typedef struct { char name[28]; uint8_t known, hp_percent, uncertain, pad; } vrhud_target_of;
typedef struct { uint32_t serial; uint8_t kind, pad[3]; char time[8], text[256]; } vrhud_line;
typedef struct { uint32_t magic, version, bytes; int32_t sequence; uint32_t in_game, ticks; float cast;
    uint32_t chat_last, show, reset; char cast_name[32], icons[260]; vrhud_person party[18], target, subtarget;
    vrhud_target_of target_of, subtarget_of; vrhud_line chat[64]; } vrhud_state;
typedef struct { vrhud_state state; uint32_t reader_ticks; } vrhud_shared;
void* __stdcall CreateFileMappingA(void*, void*, uint32_t, uint32_t, uint32_t, const char*);
void* __stdcall MapViewOfFile(void*, uint32_t, uint32_t, uint32_t, size_t);
int __stdcall UnmapViewOfFile(const void*);
int __stdcall CloseHandle(void*);
uint32_t __stdcall GetTickCount(void);
void* __stdcall GetModuleHandleA(const char*);
void* __stdcall GetProcAddress(void*, const char*);
unsigned long __stdcall GetModuleFileNameA(void*, char*, unsigned long);
]]
local kernel = ffi.load('kernel32');
assert(ffi.sizeof('vrhud_state') == 332 + 20 * 144 + 2 * 32 + 64 * 272, 'vrhud: layout differs from src/vr/hud.hpp');
local state = ffi.new('vrhud_state');
local mapping, shared;
local PRESENT, AWAY, LEADER, SYNC, SELECTED, HAS_MP, HAS_HP, NO_HP = 1, 2, 4, 8, 16, 32, 64, 128;
-- The game's windows ours replace (UiWindows::Part), and the player's choice of each.
local PARTS = { { 'party', 1, 'Party list' }, { 'target', 2, 'Target box' }, { 'cast', 4, 'Cast bar' }, { 'chat', 8, 'Chat windows' },
    { 'buffs', 16, 'Buff icons' }, { 'compass', 32, 'Compass and clock' }, { 'network', 64, 'Connection arrows' } };
local config = settings.load(T{ show = true, room = false, hide = T{ party = true, target = true, cast = true, chat = true, buffs = true,
    compass = true, network = true } });
settings.register('settings', 'vrhud_settings', function(s) if s then config = s; end end);
local open, reset, hidden_sent = { false }, 0, nil;

-- ---- the party and targets (HeadsUp's data.lua) --------------------------------------------------------------------
local jobs = { 'WAR', 'MNK', 'WHM', 'BLM', 'RDM', 'THF', 'PLD', 'DRK', 'BST', 'BRD', 'RNG', 'SAM', 'NIN', 'DRG', 'SMN', 'BLU', 'COR', 'PUP', 'DNC', 'SCH', 'GEO', 'RUN' };
local mp_jobs = { [3] = true, [4] = true, [5] = true, [7] = true, [8] = true, [15] = true, [16] = true, [20] = true, [21] = true, [22] = true };
local known_jobs, owner = {}, nil;
local leaders = { 'GetAlliancePartyLeaderServerId1', 'GetAlliancePartyLeaderServerId2', 'GetAlliancePartyLeaderServerId3' };
local function observed_target(entities, party, id)
    local entry = status.last_target(id);
    if not entry then return; end
    for i = 0, 17 do
        if party:GetMemberIsActive(i) ~= 0 and party:GetMemberServerId(i) == entry.id then
            local here = party:GetMemberZone(i) == party:GetMemberZone(0);
            return party:GetMemberName(i), os.time() - entry.time > 6 or not entry.attack, here and party:GetMemberHPPercent(i) or nil;
        end
    end
    if entry.index == nil then
        entry.index = 0;
        if bit.band(entry.id, 0x1000000) ~= 0 then
            local index = bit.band(entry.id, 0xFFF);
            if index >= 0x900 then index = index - 0x100; end
            if index > 0 and index < 0x900 and entities:GetServerId(index) == entry.id then entry.index = index; end
        else
            for index = 1, 0x8FF do
                if entities:GetServerId(index) == entry.id then entry.index = index; break; end
            end
        end
    end
    if entry.index > 0 and entities:GetServerId(entry.index) == entry.id then
        return entities:GetName(entry.index), os.time() - entry.time > 6 or not entry.attack, entities:GetHPPercent(entry.index);
    end
end
local function member(party, player, entities, i)
    if party:GetMemberIsActive(i) == 0 then return nil; end
    local id, index, zone = party:GetMemberServerId(i), party:GetMemberTargetIndex(i), party:GetMemberZone(i);
    local here = zone == party:GetMemberZone(0);
    local visible = here and index > 0 and entities:GetServerId(index) == id;
    local job, subjob = party:GetMemberMainJob(i), party:GetMemberSubJob(i);
    local known = known_jobs[id];
    if jobs[job] then   -- (remote updates can omit the job: the last one reported is kept)
        if not known then known = {}; known_jobs[id] = known; end
        known.main, known.sub = job, subjob;
    elseif here then known_jobs[id] = nil;
    elseif known then job, subjob = known.main, known.sub; end
    local has_mp = true;
    if i == 0 then has_mp = player:GetMPMax() > 0;
    elseif jobs[job] then has_mp = mp_jobs[job] or mp_jobs[subjob] or (subjob ~= 0 and not jobs[subjob]); end
    local buffs = i == 0 and model.status_order(player:GetBuffs()) or status.list(id, true);
    return { name = party:GetMemberName(i), index = index, job = jobs[job] or '', hp = party:GetMemberHP(i), mp = party:GetMemberMP(i),
        tp = party:GetMemberTP(i), hpp = party:GetMemberHPPercent(i), mpp = party:GetMemberMPPercent(i), has_mp = has_mp, numeric = true,
        leader = party[leaders[math.floor(i / 6) + 1]](party) == id, sync = bit.band(party:GetMemberFlagMask(i), 0x100) ~= 0,
        statuses = buffs, distance = i > 0 and visible and math.sqrt(entities:GetDistance(index)) or nil, away = not here,
        note = not here and (AshitaCore:GetResourceManager():GetString('zones.names', zone) or '') or '' };
end
local function target(entities, party, player, index)
    if index <= 0 or index >= 0x900 or entities:GetServerId(index) == 0 then return nil; end
    local id, row = entities:GetServerId(index), nil;
    for i = 0, 17 do
        if party:GetMemberIsActive(i) ~= 0 and party:GetMemberServerId(i) == id then row = member(party, player, entities, i); break; end
    end
    row = row or { name = entities:GetName(index), job = '', hpp = entities:GetHPPercent(index), statuses = status.list(id, false),
        npc = bit.band(entities:GetSpawnFlags(index), 0x02) ~= 0 };
    if index ~= party:GetMemberTargetIndex(0) then row.distance = math.sqrt(entities:GetDistance(index)); end
    local tot = entities:GetTargetedIndex(index);
    local native = tot > 0 and tot < 0x900 and entities:GetServerId(tot) ~= 0 and entities:GetName(tot) or nil;
    if bit.band(entities:GetSpawnFlags(index), 0x01) ~= 0 then row.tot = native; row.tot_hpp = native and entities:GetHPPercent(tot) or nil;
    else
        row.tot, row.tot_uncertain, row.tot_hpp = observed_target(entities, party, id);
        if not row.tot then row.tot = native; row.tot_uncertain = native ~= nil; row.tot_hpp = native and entities:GetHPPercent(tot) or nil; end
    end
    return row;
end
local function party_cursor()
    local ptr = AshitaCore:GetPointerManager():Get('party');
    if ptr == 0 or ptr == nil then return; end
    ptr = ashita.memory.read_uint32(ptr);
    if ptr == 0 then return; end
    ptr = ashita.memory.read_uint32(ptr);
    if ptr ~= 0 and ashita.memory.read_uint32(ptr + 0x54) ~= 0 then
        local i = ashita.memory.read_uint8(ptr + 0x50);
        if i < 18 then return i; end
    end
end

-- ---- filling the shared state --------------------------------------------------------------------------------------
local function put(dest, size, text)
    text = (text or ''):sub(1, size - 1);
    ffi.fill(dest, size); ffi.copy(dest, text, #text);
end
local function byte(v) return math.max(0, math.min(255, math.floor(v or 0))); end
local function person(p, row)
    ffi.fill(p, ffi.sizeof('vrhud_person'));
    p.distance = -1;
    if not row then return; end
    put(p.name, 28, row.name); put(p.job, 4, row.job); put(p.note, 28, row.note);
    p.flags = PRESENT + (row.away and AWAY or 0) + (row.leader and LEADER or 0) + (row.sync and SYNC or 0) +
        (row.selected and SELECTED or 0) + (row.has_mp and HAS_MP or 0) + (row.numeric and HAS_HP or 0) + (row.npc and NO_HP or 0);
    p.hp_percent, p.mp_percent = byte(row.hpp), byte(row.mpp);
    p.hp, p.mp, p.tp = row.hp or 0, row.mp or 0, row.tp or 0;
    if row.distance then p.distance = row.distance; end
    p.statuses = math.min(32, #row.statuses);
    for i = 1, p.statuses do p.status[i - 1] = row.statuses[i]; end
end
local function target_of(t, row)
    ffi.fill(t, ffi.sizeof('vrhud_target_of'));
    if not row or not row.tot then return; end
    put(t.name, 28, row.tot);
    t.known, t.hp_percent, t.uncertain = row.tot_hpp and 1 or 0, byte(row.tot_hpp), row.tot_uncertain and 1 or 0;
end
local cast = { name = '', percent = 1, changed = 0 };
local function read_game(now)
    local mm = AshitaCore:GetMemoryManager();
    local party, player, entities, targets = mm:GetParty(), mm:GetPlayer(), mm:GetEntity(), mm:GetTarget();
    state.in_game = 0;
    if player:GetLoginStatus() ~= 2 or party:GetMemberTargetIndex(0) == 0 then return; end
    state.in_game = 1;
    local me = party:GetMemberServerId(0);
    if owner ~= me then known_jobs, owner = {}, me; end
    local first, second = targets:GetTargetIndex(0), targets:GetTargetIndex(1);
    local main, sub = model.target_slots(first, second, targets:GetIsSubTargetActive() == 1);
    local cursor = party_cursor();
    if cursor then main, sub = first, party:GetMemberTargetIndex(cursor); end
    if targets:GetIsActive(0) == 0 and not cursor and targets:GetIsSubTargetActive() == 0 then main = 0; end
    local selected = sub > 0 and sub or main;
    for i = 0, 17 do
        local row = member(party, player, entities, i);
        if row then row.selected = selected > 0 and row.index == selected; end
        person(state.party[i], row);
    end
    local row, subrow = target(entities, party, player, main), target(entities, party, player, sub);
    person(state.target, row); target_of(state.target_of, row);
    person(state.subtarget, subrow); target_of(state.subtarget_of, subrow);
    local percent = mm:GetCastBar():GetPercent();
    if percent ~= cast.percent then cast.percent, cast.changed = percent, now; end
    state.cast = percent < 1 and now - cast.changed < 400 and percent or -1;
    put(state.cast_name, 32, cast.name);
end

-- ---- chat ----------------------------------------------------------------------------------------------------------
local SYSTEM, SAY, SHOUT, TELL, PARTY, LS, LS2, EMOTE, BATTLE, NPC, ECHO = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10;
local kinds = { [1] = SAY, [9] = SAY, [2] = SHOUT, [10] = SHOUT, [3] = SHOUT, [11] = SHOUT, [4] = TELL, [12] = TELL, [5] = PARTY, [13] = PARTY,
    [0xD2] = PARTY, [6] = LS, [14] = LS, [0xCD] = LS, [0xD5] = LS2, [0xD6] = LS2, [0xD9] = LS2, [7] = EMOTE, [15] = EMOTE, [0xD0] = EMOTE,
    [0xBE] = NPC, [206] = ECHO };
for mode = 0x8E, 0x99 do kinds[mode] = NPC; end
for mode = 20, 114 do kinds[mode] = BATTLE; end
for mode = 162, 189 do kinds[mode] = BATTLE; end
local function add_line(mode, text)
    local serial = state.chat_last + 1;
    local line = state.chat[serial % 64];
    line.serial, line.kind = serial, kinds[mode] or SYSTEM;
    put(line.time, 8, os.date('%H:%M')); put(line.text, 256, text);
    state.chat_last = serial;
end
ashita.events.register('text_in', 'vrhud_text', function(e)
    if e.blocked then return; end
    local text = e.message_modified;
    if not text or #text == 0 then return; end
    text = AshitaCore:GetChatManager():ParseAutoTranslate(text, true);
    text = text:strip_colors():strip_translate(true):gsub('\7', '\n');
    for line in text:gmatch('[^\r\n]+') do
        line = line:gsub('\127.', ''):gsub('[%z\1-\31]', '');   -- (the wait-for-a-key marks)
        if line:find('%S') then add_line(bit.band(e.mode, 0xFF), line); end
    end
end);
local CASTING = { [8] = 'GetSpellById', [9] = 'GetItemById' };
ashita.events.register('packet_in', 'vrhud_packets', function(e)
    local action = status.packet(e);
    local party = AshitaCore:GetMemoryManager():GetParty();
    if not action or action.actor ~= party:GetMemberServerId(0) then return; end
    local find, result = CASTING[action.category], action.targets[1] and action.targets[1].results[1];
    if find and result and action.param == 24931 then
        local resource = AshitaCore:GetResourceManager();
        local found = resource[find](resource, result.value);
        cast.name = found and found.Name[1] or '';
    end
end);

-- ---- the shared memory, the renderer's switch, the frame -----------------------------------------------------------
local function icons_path()
    local install = AshitaCore:GetInstallPath():gsub('[/\\]+$', '');
    local ini = io.open(install .. '\\config\\pivot\\pivot.ini', 'r');
    local root, overlays = nil, {};
    if ini then
        for line in ini:lines() do
            local key, value = line:match('^%s*([^=]-)%s*=%s*(.-)%s*$');
            if key == 'root_path' then root = value;
            elseif key and tonumber(key) and value ~= '' then overlays[#overlays + 1] = { priority = tonumber(key), name = value }; end
        end
        ini:close();
    end
    table.sort(overlays, function(a, b) return a.priority < b.priority; end);
    for _, overlay in ipairs(root and overlays or {}) do
        local path = root .. '\\' .. overlay.name .. '\\ROM\\119\\57.DAT';
        local f = io.open(path, 'rb');
        if f then f:close(); return path; end
    end
    local path = ffi.new('char[1024]');
    local n = kernel.GetModuleFileNameA(kernel.GetModuleHandleA('FFXiMain.dll'), path, 1024);
    if n > 0 and n < 1024 then return ffi.string(path, n):gsub('[^\\/]+$', '') .. 'ROM\\119\\57.DAT'; end
    return '';
end
local function connect()
    if shared then return true; end
    mapping = kernel.CreateFileMappingA(ffi.cast('void*', -1), nil, 4, 0, ffi.sizeof('vrhud_shared'), vrhud_mapping or 'Local\\XIris-VR-HUD');   -- (the offline test names its own)
    if mapping == nil then return false; end
    local view = kernel.MapViewOfFile(mapping, 0xF001F, 0, 0, ffi.sizeof('vrhud_shared'));
    if view == nil then kernel.CloseHandle(mapping); mapping = nil; return false; end
    shared = ffi.cast('vrhud_shared*', view);
    state.chat_last = 0; reset = shared.state.reset;
    put(state.icons, 260, icons_path());
    return true;
end
local function hide_game_windows(parts)
    if parts == hidden_sent then return; end
    local module = kernel.GetModuleHandleA('d3d8.dll');
    local p = module ~= nil and kernel.GetProcAddress(module, 'xi12_vr_command') or nil;
    if p ~= nil and ffi.cast('int (__cdecl *)(const char*)', p)('hud_hide ' .. parts) ~= 0 then hidden_sent = parts; end
end
local last = 0;
local function update()
    local now = kernel.GetTickCount();
    if now - last < 66 or not connect() then return; end
    last = now;
    read_game(now);
    state.magic, state.version, state.bytes, state.ticks = 0x55485258, 1, ffi.sizeof('vrhud_state'), now;
    state.show, state.reset = (config.show and 1 or 0) + (config.room and 2 or 0), reset;
    local sequence = shared.state.sequence;
    shared.state.sequence = sequence + 1;
    state.sequence = sequence + 1;
    ffi.copy(shared, state, ffi.sizeof('vrhud_state'));
    shared.state.sequence = sequence + 2;
    -- The game's own HUD goes while the presenter looks at ours (within the last two seconds).
    local parts = 0;
    if config.show and now - shared.reader_ticks < 2000 then
        for _, part in ipairs(PARTS) do if config.hide[part[1]] then parts = parts + part[2]; end end
    end
    hide_game_windows(parts);
end
local function window()
    if not open[1] then return; end
    imgui.SetNextWindowSize({ 380, 0 }, ImGuiCond_FirstUseEver);
    if imgui.Begin('VR HUD', open) then
        local changed = false;
        local function check(label, t, key)
            local v = { t[key] };
            if imgui.Checkbox(label, v) then t[key] = v[1]; changed = true; end
        end
        check('Our HUD in the headset', config, 'show');
        check('Panels level with your room (off: with the game\'s world)', config, 'room');
        imgui.Separator();
        imgui.TextDisabled('Game windows left out of the headset:');
        for _, part in ipairs(PARTS) do check(part[3], config.hide, part[1]); end
        imgui.Separator();
        if imgui.Button('Put the panels back') then reset = reset + 1; end
        if changed then settings.save(); end
    end
    imgui.End();
end
ashita.events.register('d3d_present', 'vrhud_present', function() update(); window(); end);
ashita.events.register('command', 'vrhud_command', function(e)
    local args = e.command:args();
    if #args == 0 or args[1]:lower() ~= '/vrhud' then return; end
    e.blocked = true;
    local what = (args[2] or ''):lower();
    if what == '' then open[1] = not open[1];
    elseif what == 'on' or what == 'off' then config.show = what == 'on'; settings.save();
    elseif what == 'level' then config.room = not config.room; settings.save();
    elseif what == 'reset' then reset = reset + 1; end
end);
ashita.events.register('unload', 'vrhud_unload', function()
    hide_game_windows(0);
    if shared then shared.state.in_game = 0; kernel.UnmapViewOfFile(shared); shared = nil; end
    if mapping then kernel.CloseHandle(mapping); mapping = nil; end
end);

-- From HeadsUp (status.lua, 0.1.21): the statuses and targets seen in the game's packets.
local model = require 'model';
local M = {};
local party, observed, last_targets = {}, {}, {};
local targeting_actions = {[1]=true,[4]=true,[7]=true,[11]=true};
local landed, removed, defeated, damage = {}, {}, {}, {};
for _, id in ipairs({127,141,160,164,166,186,194,203,205,230,236,237,242,243,266,267,268,269,270,271,272,277,278,279,280,319,320,374,375,412,645,754,755,804}) do landed[id] = true; end
for _, id in ipairs({64,159,168,204,206,321,322,341,342,343,344,350,378,531,647,805,806}) do removed[id] = true; end
for _, id in ipairs({6,20,97,113,406,605,646}) do defeated[id] = true; end
for _, id in ipairs({1,2,67,110,163,185,187,229,252,264,265,317,352,353,379,576,577,802}) do damage[id] = true; end
local spell_status = {};
for _, id in ipairs({23,24,25,26,27,33,34,35,36,37}) do spell_status[id] = 134; end
for id = 230,234 do spell_status[id] = 135; end
for id = 278,285 do spell_status[id] = 186; end
for id = 885,892 do spell_status[id] = 186; end
function M.clear() party, observed, last_targets = {}, {}, {}; end
local function remove(id, status)
    if observed[id] then observed[id][status] = nil; end
end
local function add(id, status)
    observed[id] = observed[id] or {};
    observed[id][status] = os.time();
end
function M.apply(action)
    local primary=action.targets[1];
    if action.actor and targeting_actions[action.category] and #action.targets==1 and primary.id~=action.actor then
        local previous=last_targets[action.actor];
        local now=os.time();
        local attack=action.category==1;
        if attack or not previous or not previous.attack or now-previous.time>6 then
            last_targets[action.actor]={id=primary.id,time=now,attack=attack,
                index=previous and previous.id==primary.id and previous.index or nil};
        end
    end
    for _, target in ipairs(action.targets) do
        for _, result in ipairs(target.results) do
            local id, msg = target.id, result.message;
            if defeated[msg] then observed[id] = nil; last_targets[id] = nil;
            else
                if damage[msg] then for _, status in ipairs({2,19,193}) do remove(id,status); end end
                if removed[msg] then remove(id,result.value);
                elseif landed[msg] then add(id,result.value);
                elseif action.category == 4 and (msg == 2 or msg == 252) and spell_status[action.param] then add(id,spell_status[action.param]); end
                if result.extra_message and landed[result.extra_message] then add(id,result.extra_value); end
            end
        end
    end
end
-- Bounds matter here: action packets contain variable-length bit fields.
local function parse(data,size)
    local offset,limit = 40,size*8;
    local function read(n)
        if offset + n > limit then error('short action packet'); end
        local v = ashita.bits.unpack_be(data, 0, offset, n); offset = offset + n; return v;
    end
    local function skip(n)
        offset = offset + n;
        if offset > limit then error('short action packet'); end
    end
    local action = {actor = read(32), targets = {}};
    local count = read(6); skip(4); action.category = read(4);
    action.param = read(32); skip(32);
    for t = 1, count do
        local target = {id = read(32), results = {}};
        local results = read(4);
        for r = 1, results do
            skip(27);
            local result = {value = read(17), message = read(10)}; skip(31);
            if read(1) == 1 then skip(10); result.extra_value = read(17); result.extra_message = read(10); end
            if read(1) == 1 then skip(34); end
            target.results[r] = result;
        end
        action.targets[t] = target;
    end
    return action;
end
function M.packet(e)
    if e.blocked then return; end
    local data = e.data;
    if e.id == 0x00A or e.id == 0x00B then M.clear();
    elseif e.id == 0x076 then party = model.party_packet(data);
    elseif e.id == 0x028 then
        -- Ashita's bit reader accepts the event's raw pointer, not its Lua string.
        -- Keep that pointer inside this callback and bound every read by packet size.
        local ok, action = pcall(parse, e.data_raw,e.size);
        if ok then M.apply(action); return action; end
    elseif e.id == 0x029 and #data >= 26 then
        local id, value, msg = model.le(data,8,4), model.le(data,12,4), model.le(data,24,2) % 32768;
        if defeated[msg] then observed[id] = nil; last_targets[id] = nil;
        elseif removed[msg] then remove(id,value); end
    end
end
function M.last_target(id)
    local entry=last_targets[id];
    if entry and os.time()-entry.time<=30 then return entry; end
    last_targets[id]=nil;
end
function M.list(id, is_party)
    if is_party and party[id] then return party[id]; end
    local list, now = {}, os.time();
    for status, time in pairs(observed[id] or {}) do
        -- Observed statuses have no authoritative duration; retire stale observations.
        if now - time <= 300 then list[#list + 1] = status;
        else observed[id][status] = nil; end
    end
    table.sort(list);
    return model.status_order(list);
end
return M;

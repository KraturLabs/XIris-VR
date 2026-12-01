-- From HeadsUp (model.lua, 0.1.21): packet fields (zero-based offsets), status order, target slots.
local M = {};
function M.le(data, offset, count)
    local v = 0;
    for i = count, 1, -1 do v = v * 256 + data:byte(offset + i); end
    return v;
end
local debuff = {};
for i = 1, 31 do debuff[i] = true; end
for i = 128, 149 do debuff[i] = true; end
for _, i in ipairs({156,167,168,174,175,177,186,189,192,193,194,223,259,260,261,262,263,264,404}) do debuff[i] = true; end
function M.status_order(list)
    local negative, positive = {}, {};
    list = list or {};
    -- Buffs keep the game's slot order; player buffs are zero-indexed.
    for i = list[0] and 0 or 1, #list do
        local id = list[i];
        if id > 0 and id < 1023 and id ~= 255 then
            local dest = debuff[id] and negative or positive;
            dest[#dest + 1] = id;
        end
    end
    table.sort(negative);
    for _, id in ipairs(positive) do negative[#negative + 1] = id; end
    return negative;
end
function M.party_packet(data)
    local members = {};
    for n = 0, 4 do
        local base = 4 + n * 48;
        if #data < base + 48 then break; end
        local id, list = M.le(data, base, 4), {};
        if id ~= 0 then
            for slot = 0, 31 do
                local low = data:byte(base + 16 + slot + 1);
                local packed = data:byte(base + 8 + math.floor(slot / 4) + 1);
                local status = low + (math.floor(packed / 4 ^ (slot % 4)) % 4) * 256;
                if status == 255 then break; end
                list[#list + 1] = status;
            end
            members[id] = M.status_order(list);
        end
    end
    return members;
end
function M.target_slots(first, second, subactive)
    if subactive then return second, first; end
    return first, 0;
end
return M;

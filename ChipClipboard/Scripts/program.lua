-- A chip's program as the text that is passed around, read, checked and written.
--
-- The form is the game's own for its data, (Inputs=((ID=1,Port=0,...)),...),
-- after a mark that says what it is. Nothing goes to the game as it came: what
-- was read is written out anew from the fields named here, so whatever else is
-- in a clipboard never reaches it.
local M = {}

M.MARK = "[SignalChip:1]"
M.NEWER = "a newer form"

local SOURCE = { { "Kind", "enum" }, { "ID", "int" }, { "Constant", "float" }, { "bOnOff", "bool" } }
-- name, what it is, for a fixed array its length
local LISTS = {
    { "Inputs", { { "ID", "int" }, { "Port", "port" }, { "Key", "name" }, { "SourceModuleAddress", "address" }, { "Name", "string" } } },
    { "Rows", { { "ID", "int" }, { "Kind", "enum" }, { "Operation", "enum" }, { "Flags", "byte" }, { "Sources", "source", 3 },
        { "Params", "float", 3 }, { "ValueId", "int" }, { "Name", "string" } } },
    { "Values", { { "ID", "int" }, { "Name", "string" } } },
    { "Outputs", { { "ID", "int" }, { "Port", "port" }, { "OutputKey", "name" }, { "TargetModuleAddress", "address" }, { "Mode", "enum" },
        { "Source", "source" }, { "Trigger", "source" }, { "bReleaseWhenUnset", "bool" }, { "OverrideCondition", "source" },
        { "OverrideValue", "source" } } },
}
-- Rows that take no cell (the game's CanHoldProgram).
local FREE = { If = true, Else = true, End = true, Sequence = true, Repeat = true }

local ESCAPES = { n = "\n", r = "\r", t = "\t" }

-- The text as nested tables: a "(" is a table, by name (in lower case, the
-- game does not tell them apart) or by number; everything else is a string.
-- Quoted ones are taken apart. A fixed array's Sources[1] is ["sources[1]"].
local function parse(s)
    local at = 1
    local function fail(what) error({ what = what .. " at " .. at }, 0) end
    local function space() at = s:find("%S", at) or #s + 1 end
    local function quoted()
        local out = {}
        at = at + 1
        while true do
            local to = s:find('["\\]', at)
            if not to then fail("an open quote") end
            out[#out + 1] = s:sub(at, to - 1)
            if s:sub(to, to) == '"' then at = to + 1 return table.concat(out) end
            local c = s:sub(to + 1, to + 1)
            local hex = c == "u" and s:match("^%x%x%x%x", to + 2) or c == "x" and s:match("^%x%x", to + 2)
            if hex then
                out[#out + 1] = utf8.char(tonumber(hex, 16))
                at = to + 2 + #hex
            else
                out[#out + 1] = ESCAPES[c] or c
                at = to + 2
            end
        end
    end
    local value
    local function list(depth)
        if depth > 8 then fail("too deep") end
        local t = {}
        at = at + 1
        space()
        while s:sub(at, at) ~= ")" do
            if at > #s then fail("an open bracket") end
            local key, to = s:match("^([%a_][%w_]*[%[%(]?%d*[%]%)]?)%s*=%s*()", at)
            if key then
                at = to
                key = key:lower():gsub("%(", "["):gsub("%)", "]")
                t[key] = value(depth)
            else
                t[#t + 1] = value(depth)
            end
            space()
            local c = s:sub(at, at)
            if c == "," then at = at + 1 space() elseif c ~= ")" then fail("no comma") end
        end
        at = at + 1
        return t
    end
    value = function(depth)
        local c = s:sub(at, at)
        if c == "(" then return list(depth + 1) end
        if c == '"' then return quoted() end
        local word, to = s:match("^([^,%(%)\"%s]*)()", at)
        at = to
        return word
    end
    space()
    if s:sub(at, at) ~= "(" then fail("no bracket") end
    local t = list(1)
    space()
    if at <= #s then fail("more text") end
    return t
end

local function int(v)
    local n = tonumber(v)
    n = n and math.tointeger(n)
    return n and n >= -2147483648 and n <= 2147483647 and n or nil
end
-- As the game keeps it: 32 bits.
local function float(v)
    local n = tonumber(v)
    if not n or n ~= n or n > 3e38 or n < -3e38 then return nil end
    return (string.unpack("f", string.pack("f", n)))
end
local readers = {
    int = int,
    byte = function(v) v = int(v) return v and v >= 0 and v <= 255 and v or nil end,
    port = function(v) v = int(v) return v and v >= 0 and v < 256 and v or nil end,
    float = float,
    bool = function(v)
        v = type(v) == "string" and v:lower()
        if v == "true" or v == "1" then return true end
        if v == "false" or v == "0" then return false end
    end,
    -- Which module of one world: means nothing in another. The game's own
    -- "Copy program" leaves it out too.
    address = function() return 0 end,
    name = function(v) if type(v) == "string" then return v == "None" and "" or v end end,
    string = function(v) if type(v) == "string" then return v end end,
    enum = function(v) return type(v) == "string" and (v:match("^[%w_]+::([%a_][%w_]*)$") or v:match("^[%a_][%w_]*$")) or nil end,
}

local function record(from, fields, where)
    if type(from) ~= "table" then error({ what = where .. " is no list" }, 0) end
    local to = {}
    for _, f in ipairs(fields) do
        local name, kind, count = f[1], f[2], f[3]
        local function one(key)
            local v = from[key:lower()]
            local out
            if v ~= nil and kind == "source" then out = record(v, SOURCE, where .. "." .. key)
            elseif v ~= nil then out = readers[kind](v) end
            if out == nil and kind ~= "address" then error({ what = where .. " has no good " .. key }, 0) end
            return out == nil and 0 or out
        end
        if count then
            to[name] = {}
            for i = 1, count do to[name][i] = one(name .. "[" .. (i - 1) .. "]") end
        else
            to[name] = one(name)
        end
    end
    return to
end

-- A source naming something that is not in the program is none (the game does
-- the same when it is given one).
local NONE = { Kind = "None", ID = 0, Constant = 0.0, bOnOff = false }
local OF = { Input = "Inputs", Row = "Rows", Value = "Values" }

-- The game's text of a program (without the mark) -> the program; nil, why
function M.parse(text)
    local ok, p = pcall(function()
        local t = parse(text)
        local p, ids, last = {}, {}, 0
        for _, l in ipairs(LISTS) do
            local name = l[1]
            local from = t[name:lower()]
            -- An empty list may come as nothing at all.
            if from == nil or from == "" then from = {} end
            if type(from) ~= "table" then error({ what = name .. " is no list" }, 0) end
            p[name], ids[name] = {}, {}
            for i, e in ipairs(from) do
                local r = record(e, l[2], name .. " " .. i)
                if r.ID <= 0 or ids[name][r.ID] then error({ what = name .. " " .. i .. " has no number of its own" }, 0) end
                ids[name][r.ID] = true
                last = math.max(last, r.ID)
                p[name][i] = r
            end
        end
        local function known(s) return not OF[s.Kind] or ids[OF[s.Kind]][s.ID] end
        for _, r in ipairs(p.Rows) do
            for i, s in ipairs(r.Sources) do if not known(s) then r.Sources[i] = NONE end end
            if r.ValueId ~= 0 and not ids.Values[r.ValueId] then r.ValueId = 0 end
        end
        for _, o in ipairs(p.Outputs) do
            for _, k in ipairs({ "Source", "Trigger", "OverrideCondition", "OverrideValue" }) do if not known(o[k]) then o[k] = NONE end end
        end
        p.NextId = math.max(int(t.nextid) or 0, last + 1)
        return p
    end)
    if ok then return p end
    return nil, type(p) == "table" and p.what or tostring(p)
end

local QUOTE = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function quote(s) return '"' .. s:gsub('["\\\n\r\t]', QUOTE):gsub("%c", "") .. '"' end
local writers = {
    int = tostring,
    byte = tostring,
    port = tostring,
    address = tostring,
    float = function(v) return (string.format("%.6f", v)) end,
    bool = function(v) return v and "True" or "False" end,
    name = function(v) return quote(v == "" and "None" or v) end,
    string = quote,
    enum = tostring,
}
local function written(r, fields)
    local out = {}
    local function one(kind, v) return kind == "source" and written(v, SOURCE) or writers[kind](v) end
    for _, f in ipairs(fields) do
        local name, kind, count = f[1], f[2], f[3]
        if count then
            for i = 1, count do out[#out + 1] = name .. "[" .. (i - 1) .. "]=" .. one(kind, r[name][i]) end
        else
            out[#out + 1] = name .. "=" .. one(kind, r[name])
        end
    end
    return "(" .. table.concat(out, ",") .. ")"
end

-- The program as the game reads it.
function M.text(p)
    local out = {}
    for _, l in ipairs(LISTS) do
        local each = {}
        for i, r in ipairs(p[l[1]]) do each[i] = written(r, l[2]) end
        out[#out + 1] = l[1] .. "=(" .. table.concat(each, ",") .. ")"
    end
    out[#out + 1] = "NextId=" .. p.NextId
    return "(" .. table.concat(out, ",") .. ")"
end

-- Text out of a clipboard -> the program; nil when it is none; nil, why when it
-- is one but broken.
-- Its blocks have to close: the editor keeps them so.
function M.read(text)
    local _, to = text:find(M.MARK, 1, true)
    if not to then
        if text:find("[SignalChip:", 1, true) then return nil, M.NEWER end
        return nil
    end
    local p, why = M.parse((text:sub(to + 1):gsub("%s+$", "")))
    if not p then return nil, why end
    local open = {}
    for i, r in ipairs(p.Rows) do
        local k = r.Kind
        if k == "If" or k == "Sequence" or k == "Repeat" then open[#open + 1] = k
        elseif k == "Else" and open[#open] ~= "If" then return nil, "Rows " .. i .. " is an Else without an If"
        elseif k == "End" and not table.remove(open) then return nil, "Rows " .. i .. " is an End too many" end
    end
    if #open > 0 then return nil, "a block without an End" end
    return p
end

function M.share(p) return M.MARK .. M.text(p) end

function M.cells(p)
    local n = 0
    for _, r in ipairs(p.Rows) do if not FREE[r.Kind] then n = n + 1 end end
    return n
end

function M.empty(p) return #p.Inputs + #p.Rows + #p.Outputs == 0 end

-- What a chip lacks for the program, in the game's own order of checking:
-- "inputs" | "outputs" | "cells", needed, has; nil when it fits.
function M.lacks(p, chip)
    local function ports(list)
        local n = 0
        for _, r in ipairs(list) do n = math.max(n, r.Port + 1) end
        return n
    end
    if #p.Inputs > chip.inputs then return "inputs", #p.Inputs, chip.inputs end
    if #p.Outputs > chip.outputs then return "outputs", #p.Outputs, chip.outputs end
    if M.cells(p) > chip.cells then return "cells", M.cells(p), chip.cells end
    if ports(p.Inputs) > chip.inPorts then return "inputs", ports(p.Inputs), chip.inPorts end
    if ports(p.Outputs) > chip.outPorts then return "outputs", ports(p.Outputs), chip.outPorts end
end

return M

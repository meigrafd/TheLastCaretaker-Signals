-- ChipClipboard: a signal chip's program out of the game as text, and back in,
-- by the clipboard or a file.
-- The keys are in config.lua. Nothing runs between two key
-- presses, but for the wait on an open file window.
local program = require("program")
local words = require("words")
local config = require("config")

local CHIP = "/Script/Voyage.VoyageModuleSignalChipActor"
local HERE = debug.getinfo(1, "S").source:gsub("^@", ""):gsub("[^/\\]*$", "")
-- Beside Scripts: what a paste has replaced, to be had back by hand.
local REPLACED = HERE .. "../replaced_programs.txt"

local function log(fmt, ...) print(string.format("[ChipClipboard] " .. fmt .. "\n", ...)) end

local function live(o) return o and o:IsValid() and o or nil end
local function real(o) return live(o) and not o:GetFullName():find("Default__", 1, true) end

-- The game's own language setting; the engine's stays "en" when the player
-- picks one in the options. 0 = the system's.
local GERMAN, SYSTEM = 4, 0
local function language()
    if words[config.LANGUAGE] then return words[config.LANGUAGE] end
    local ok, german = pcall(function()
        for _, o in ipairs(FindAllOf("VoyageGameUserSettings") or {}) do
            if real(o) then
                local l = o.CustomSettings.LanguageType
                if l ~= SYSTEM then return l == GERMAN end
            end
        end
        local lib = StaticFindObject("/Script/Engine.Default__KismetInternationalizationLibrary")
        return lib:GetCurrentLanguage():ToString():lower():sub(1, 2) == "de"
    end)
    return ok and german and words.de or words.en
end

local function player()
    for _, pc in ipairs(FindAllOf("PlayerController") or {}) do
        if live(pc) and pc:IsLocalController() then return pc end
    end
end

-- One of the game's small messages, three seconds.
local function say(pc, what, ...)
    local w = language()[what]
    local head, body = w[1], string.format(w[2], ...)
    log("%s: %s", head, body)
    if not pc then return end
    local ok, why = pcall(function()
        local utils = StaticFindObject("/Script/Voyage.Default__VoyageGameUtils")
        -- No class of message given: the list on the screen takes its own.
        utils:SendMessage("ChipClipboard", pc, nil, FText(head), FText(body), FText(""), false, 0.0)
    end)
    if not ok then log("no message on the screen: %s", tostring(why)) end
end

-- An open editor and the chip it shows. The editor listens to its chip's
-- changes and to no other's, and stops when it is closed.
local function edited()
    for _, e in ipairs(FindAllOf("VoyageSignalChipEditorWidget") or {}) do
        if real(e) then
            local path = e:GetFullName():match("^%S+ (.+)$")
            for _, chip in ipairs(FindAllOf("VoyageModuleSignalChipActor") or {}) do
                if real(chip) then
                    local ears = ChipTextGet(chip:GetAddress(), "OnChipStateChanged")
                    if ears and ears:find(path .. ".HandleChipStateChanged", 1, true) then return chip, e end
                end
            end
        end
    end
end

local function lookedAt(pc)
    local pawn = live(pc.Pawn)
    if not (pawn and pawn:IsA(StaticFindObject("/Script/Voyage.VoyageCharacter"))) then return nil end
    local eye = live(pawn.InteractiveDetectorPointerComponent)
    if not eye then return nil end
    local class = StaticFindObject(CHIP)
    for _, what in ipairs({ "GetInteractiveReference", "GetInteractiveHoverReference" }) do
        local part = live(eye[what](eye))
        local owner = part and live(part:GetOwner())
        if owner and owner:IsA(class) then return owner end
    end
end

local function chipOf(pc)
    local chip, editor = edited()
    if chip then return chip, editor end
    return lookedAt(pc)
end

local function held(chip)
    local text, why = ChipTextGet(chip:GetAddress(), "Program")
    if not text then error("reading the program: " .. tostring(why), 0) end
    local p, bad = program.parse(text)
    if not p then error("the game's text is not understood, " .. bad .. ": " .. text, 0) end
    return p
end

local function copy(pc)
    local chip = chipOf(pc)
    if not chip then return say(pc, "look") end
    local p = held(chip)
    if program.empty(p) then return say(pc, "empty") end
    local ok, why = ChipClipSet(program.share(p))
    if not ok then log("clipboard: %s", why) return say(pc, "busy") end
    say(pc, "ready", program.cells(p), #p.Inputs, #p.Outputs)
end

-- The program about to be replaced goes to a file first.
local function keep(chip, p)
    if program.empty(p) then return end
    local f, why = io.open(REPLACED, "a")
    if not f then return log("the replaced program was not kept: %s", tostring(why)) end
    f:write(os.date("%Y-%m-%d %H:%M:%S"), "  ", chip:GetFullName():match("[^.:]*$"), "\n", program.share(p), "\n\n")
    f:close()
end

-- A program as text into the chip. from: the file it came out of, nil for the
-- clipboard.
local function put(pc, text, chip, editor, from)
    local p, why = program.read(text)
    if not p then
        if not why then return say(pc, from and "fileNone" or "none", from) end
        log("the program: %s", why)
        if why == program.NEWER then return say(pc, "newer") end
        return say(pc, from and "fileBroken" or "broken", from)
    end
    if not chip then return say(pc, "look") end
    local lacks, needed, has = program.lacks(p, {
        inputs = chip.MaxInputs, outputs = chip.MaxOutputs, cells = chip.MaxCells,
        inPorts = #chip.InputSockets, outPorts = #chip.OutputSockets,
    })
    if lacks then return say(pc, lacks, needed, has) end
    local before = held(chip)
    keep(chip, before)
    -- The game's own function: it checks once more and starts the program anew.
    local ok, took = ChipTextCall(chip:GetAddress(), "SetProgram", program.text(p), "True")
    if not ok or took ~= "True" then
        log("SetProgram: %s", tostring(took))
        return say(pc, "refused")
    end
    -- An editor on the screen still shows, and would write back, the old one.
    if editor then editor:SetChip(chip) end
    local now = held(chip)
    now.NextId = p.NextId
    if program.text(now) ~= program.text(p) then
        log("sent %s", program.text(p))
        log("kept %s", program.text(now))
        return say(pc, "differs")
    end
    say(pc, "pasted", program.cells(p), #p.Inputs, #p.Outputs)
end

local function paste(pc)
    local text, no = ChipClipGet()
    if not text and no == "busy" then return say(pc, "busy") end
    put(pc, text or "", chipOf(pc))
end

local function guarded(what, fn)
    local pc
    local ok, why = pcall(function()
        pc = player()
        if pc then fn(pc) end
    end)
    if ok then return end
    log("[ERROR] %s: %s", what, tostring(why))
    pcall(say, pc, "failed")
end

-- While a file window is open, and only then, its end is looked for.
local LOOK_MS = 200
local function whenClosed(what, fn)
    ExecuteInGameThreadWithDelay(LOOK_MS, function()
        local result, path, text = ChipFileResult()
        if result == "open" then return whenClosed(what, fn) end
        guarded(what, function(pc)
            if result == "failed" then
                log("the file: %s", path)
                return say(pc, "fileFailed")
            end
            if result == "saved" or result == "opened" then fn(pc, path:match("[^/\\]*$"), text) end
        end)
    end)
end

local function opened(pc, ok, why)
    if ok then return true end
    if why == "busy" then say(pc, "window") else error("the file window: " .. tostring(why), 0) end
end

local function save(pc)
    local chip = chipOf(pc)
    if not chip then return say(pc, "look") end
    local p = held(chip)
    if program.empty(p) then return say(pc, "empty") end
    local w = language()
    if opened(pc, ChipFileSave(program.share(p) .. "\n", w.fileName .. os.date(" %Y-%m-%d %H-%M"), w.saveTitle)) then
        whenClosed("save", function(now, name) say(now, "saved", name) end)
    end
end

local function load(pc)
    local chip = chipOf(pc)
    if not chip then return say(pc, "look") end
    -- By name: the object may be gone by the time a file is chosen.
    local name = chip:GetFullName()
    if not opened(pc, ChipFileOpen(language().openTitle)) then return end
    whenClosed("load", function(now, file, text)
        local shown, editor = edited()
        for _, c in ipairs(FindAllOf("VoyageModuleSignalChipActor") or {}) do
            if real(c) and c:GetFullName() == name then
                return put(now, text, c, shown and shown:GetFullName() == name and editor or nil, file)
            end
        end
        say(now, "gone")
    end)
end

local function bind(keys, what, fn)
    local extra = {}
    for i = 2, #keys do extra[#extra + 1] = ModifierKey[keys[i]] or error("config.lua: no such key " .. tostring(keys[i])) end
    local key = Key[keys[1]] or error("config.lua: no such key " .. tostring(keys[1]))
    -- UE4SS reads the keys on a thread of its own.
    local function pressed()
        ExecuteInGameThread(function() guarded(what, fn) end)
    end
    if #extra > 0 then RegisterKeyBind(key, extra, pressed) else RegisterKeyBind(key, pressed) end
    log("%s: %s", what, table.concat(keys, "+"))
end

if not ChipTextGet then
    log("[ERROR] dlls/main.dll is missing or does not fit this UE4SS (it needs v4.0.0); no keys were set")
    return
end
bind(config.COPY, "copy", copy)
bind(config.PASTE, "paste", paste)
bind(config.SAVE, "save", save)
bind(config.LOAD, "load", load)

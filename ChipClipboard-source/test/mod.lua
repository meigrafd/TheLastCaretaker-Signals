-- The mod's own main.lua with the real DLL and a stand-in for the game around
-- it: every key press as a player would do it. Run by test.py in out/test.
local at = os.getenv("CHIP_SCRIPTS")
package.path = at .. "/?.lua;" .. package.path
local SAMPLES = os.getenv("CHIP_SAMPLES")
local function check(ok, what) if not ok then error("failed: " .. tostring(what), 2) end end

-- The clipboard is the machine's: the test uses one of its own, the DLL's is
-- tried at the end only when asked to.
local clip, busy
local realGet, realSet = ChipClipGet, ChipClipSet
ChipClipGet = function() if busy then return nil, "busy" end if not clip then return nil, "no text" end return clip end
ChipClipSet = function(t) if busy then return nil, "busy" end clip = t return true end

local function object(name, is)
    local o = { name = name, is = is or {}, valid = true }
    function o:IsValid() return self.valid end
    function o:GetFullName() return self.name end
    function o:IsA(c) return self.is[c.name] == true end
    return o
end
local CLASS = "/Script/Voyage.VoyageModuleSignalChipActor"
local function chip(name, i, o, cells)
    local c = object("BP_Chip_C /Game/Map.Map:PersistentLevel." .. name, { [CLASS] = true })
    c.MaxInputs, c.MaxOutputs, c.MaxCells, c.InputSockets, c.OutputSockets = i, o, cells, {}, {}
    for k = 1, i do c.InputSockets[k] = k end
    for k = 1, o do c.OutputSockets[k] = k end
    c.address = FakeChip(i, o, cells)
    FakeEars(c.address, "()")
    function c:GetAddress() return self.address end
    return c
end
local small, large, crate = chip("Small", 2, 2, 24), chip("Large", 8, 8, 64), object("Crate /Game/Map.Map:PersistentLevel.Crate", {})
local seen, said, printed = nil, nil, {}
local eye = object("Eye")
local function part() if not seen then return nil end local p = object("Part") function p:GetOwner() return seen end return p end
function eye:GetInteractiveReference() return part() end
function eye:GetInteractiveHoverReference() return part() end
local pawn = object("Pawn", { ["/Script/Voyage.VoyageCharacter"] = true })
pawn.InteractiveDetectorPointerComponent = eye
local pc = object("PC")
pc.Pawn = pawn
function pc:IsLocalController() return true end
local settings = object("Settings /Game/S")
settings.CustomSettings = { LanguageType = 4 }
local editors = {}
local all = { PlayerController = { pc }, VoyageGameUserSettings = { object("S Default__S"), settings },
    VoyageSignalChipEditorWidget = editors, VoyageModuleSignalChipActor = { small, large } }
function FindAllOf(n) return all[n] end
function FText(s) return { s = s } end
function StaticFindObject(p)
    local o = object(p)
    function o:SendMessage(key, to, class, head, body, foot, primary, throttle)
        check(to == pc and class == nil and foot.s == "" and primary == false and throttle == 0.0, "the message's inputs")
        said = head.s
    end
    return o
end
Key, ModifierKey = { F9 = 0x78 }, { SHIFT = 0x10, CONTROL = 0x11 }
local keys = {}
function RegisterKeyBind(key, extra, fn)
    if type(extra) == "function" then keys[key] = extra return end
    for _, k in ipairs(extra) do key = key + k * 256 end
    keys[key] = fn
end
function ExecuteInGameThread(fn) fn() end
local waiting = {}
function ExecuteInGameThreadWithDelay(ms, fn) check(ms > 0, "a wait") waiting[#waiting + 1] = fn end
local function turn() local w = waiting waiting = {} for _, fn in ipairs(w) do fn() end return #waiting end
-- The file windows are the DLL's own in windows.lua.
local window, ending
ChipFileSave = function(text, name, title) if window then return nil, "busy" end window = { text = text, name = name, title = title } return true end
ChipFileOpen = function(title) if window then return nil, "busy" end window = { title = title } return true end
ChipFileResult = function()
    if not window then return end
    if not ending then return "open" end
    local e = ending
    window, ending = nil, nil
    return table.unpack(e)
end
function print(s) printed[#printed + 1] = s end
os.remove(at .. "/../replaced_programs.txt")
dofile(at .. "/main.lua")
local function press(shift) said = nil keys[0x78 + (shift and 0x1000 or 0)]() return said end
local function log() return table.concat(printed) end
local function file(shift) said = nil keys[0x78 + 0x1100 + (shift and 0x1000 or 0)]() return said end
local function close(...) ending, said = { ... }, nil check(turn() == 0, "still waiting") return said end

-- nothing in view, a crate in view, an empty chip
check(press() == "Kein Signalchip", said)
seen = crate
check(press() == "Kein Signalchip", said)
seen = small
check(press() == "Der Chip hat kein Programm" and clip == nil, said)
check(press(true) == "Kein Chip-Programm in der Zwischenablage", said)
clip = "hello (Inputs=())"
check(press(true) == "Kein Chip-Programm in der Zwischenablage", said)

-- every program of the sandbox into the chip and out again, the same
local program = require("program")
local n, used = 0, nil
for line in io.lines(SAMPLES) do
    clip = line
    seen = large
    check(press(true) == "Programm ist im Chip", tostring(said) .. " for " .. line .. "\n" .. log())
    local sent = assert(program.read(line))
    clip = nil
    check(press() == "Signalchip kopiert", said)
    local back = assert(program.read(clip))
    back.NextId = sent.NextId
    check(program.text(back) == program.text(sent), "came back different:\n" .. program.text(sent) .. "\n" .. program.text(back))
    n = n + 1
end
check(n >= 15, "samples: " .. n)

-- names with everything in them
local odd = [[[SignalChip:1](Inputs=((ID=1,Port=0,Key="Fill %",SourceModuleAddress=140737488355328,Name="a\"b\\c\nGrün, (x)=€ \u00e4")),Rows=((ID=2,Kind=Formula,Operation=Pass,Flags=3,Sources[0]=(Kind=Input,ID=1,Constant=0.0,bOnOff=False),Sources[1]=(Kind=Row,ID=77,Constant=0.0,bOnOff=False),Sources[2]=(Kind=Constant,ID=0,Constant=-1.5,bOnOff=True),Params[0]=0.25,Params[1]=1000000,Params[2]=0,ValueId=9,Name="")),Values=,Outputs=(),NextId=1)]]
clip = odd
check(press(true) == "Programm ist im Chip", tostring(said) .. log())
clip = nil press()
local p = assert(program.read(clip))
check(p.Inputs[1].Name == 'a"b\\c\nGrün, (x)=€ ä', p.Inputs[1].Name)
check(p.Inputs[1].SourceModuleAddress == 0 and p.Inputs[1].Key == "Fill %", "address and key")
check(p.Rows[1].Sources[2].Kind == "None" and p.Rows[1].ValueId == 0 and p.Rows[1].Sources[3].Constant == -1.5, "a source of nothing")
check(p.Rows[1].Params[2] == 1000000 and p.Rows[1].Flags == 3 and p.NextId == 3, "numbers")

-- what does not fit, is broken or newer never reaches the chip
local before = ChipTextGet(large:GetAddress(), "Program")
local mark = "[SignalChip:1]"
local row = '(ID=%d,Kind=%s,Operation=Add,Flags=0,Sources[0]=(Kind=None,ID=0,Constant=0,bOnOff=False),Sources[1]=(Kind=None,ID=0,Constant=0,bOnOff=False),Sources[2]=(Kind=None,ID=0,Constant=0,bOnOff=False),Params[0]=0,Params[1]=0,Params[2]=0,ValueId=0,Name="")'
local function rows(...)
    local t = {}
    for i, k in ipairs({ ... }) do t[i] = row:format(i, k) end
    return mark .. "(Rows=(" .. table.concat(t, ",") .. "),NextId=99)"
end
for _, bad in ipairs({ mark, mark .. "(", odd:sub(1, 300), odd .. "x", mark .. "(Rows=7)", mark .. "(Inputs=((ID=1,Port=-1,Key=\"a\",Name=\"\")))",
    mark .. "(Values=((ID=1,Name=\"\"),(ID=1,Name=\"\")))", rows("If"), rows("End"), rows("Else", "End"), rows("Sequence", "Else", "End"),
    mark .. string.rep("(", 5000) }) do
    clip = bad
    check(press(true) == "Das Programm in der Zwischenablage ist beschädigt", tostring(said) .. " for " .. bad:sub(1, 200))
end
clip = rows("Formula", "Dance")
check(press(true) == "Das Spiel hat das Programm nicht angenommen", said)
clip = "[SignalChip:2](x)"
check(press(true) == "Das Programm braucht ein neueres ChipClipboard", said)
busy = true
check(press(true) == "Die Zwischenablage ist belegt" and press() == "Die Zwischenablage ist belegt", said)
busy = false
check(ChipTextGet(large:GetAddress(), "Program") == before, "the chip was changed")
local many = {}
for i = 1, 25 do many[i] = "Formula" end
clip, seen = rows(table.unpack(many)), small
check(press(true) == "Das Programm passt nicht in diesen Chip", said)
seen = large
check(press(true) == "Programm ist im Chip", said)
clip = rows("If", "Formula", "Else", "Else", "Formula", "End", "Sequence", "Repeat", "Pulse", "End", "End")
check(press(true) == "Programm ist im Chip", said)
clip = nil press()
check(program.cells(program.read(clip)) == 3, "blocks take no cell")

-- an open editor decides, whatever is in view, and is built anew
local editor = object("Editor_C /Engine/Transient.GI:Editor_C_7")
local shown
function editor:SetChip(c) shown = c end
editors[1] = object("Editor_C /Engine/Transient.GI:Editor_C_70")
editors[2] = editor
FakeEars(small.address, "(/Engine/Transient.GI:Editor_C_7.HandleChipStateChanged)")
seen, clip = large, rows("Formula")
check(press(true) == "Programm ist im Chip" and shown == small, "the open editor")
clip = nil press()
check(program.cells(program.read(clip)) == 1, "copied from the open one")
FakeEars(small.address, "()")

-- into a file and out of it
seen = crate
check(file() == "Kein Signalchip" and file(true) == "Kein Signalchip" and not window, "no chip, no window")
seen = large
clip = nil press()
local whole = clip
check(file() == nil and window.text == whole .. "\n" and window.name:find("^Signalchip %d+%-%d%d%-%d%d %d%d%-%d%d$")
    and window.title == "Programm des Chips speichern", window and window.name)
check(turn() == 1 and turn() == 1 and #waiting == 1, "waits while it is open")
check(file() == "Es ist schon ein Dateifenster offen" and file(true) == "Es ist schon ein Dateifenster offen" and #waiting == 1, said)
check(close("saved", "C:\\Grün\\50 % voll.txt") == "Programm gespeichert" and log():find("Programm gespeichert: 50 % voll.txt", 1, true), said)
file()
check(close("cancelled", "") == nil, said)
file()
check(close("failed", "the file cannot be made, Windows error 5") == "Mit der Datei hat es nicht geklappt" and log():find("Windows error 5", 1, true), said)
check(turn() == 0 and #waiting == 0, "nothing runs on")
clip = rows("Formula") press(true)
file(true)
seen = small -- what is looked at by then does not matter
check(close("opened", "C:\\a\\Tor.txt", whole .. "\r\n") == "Programm ist im Chip", tostring(said) .. log())
seen, clip = large, nil
press()
check(clip == whole, "the chip of the key press has it")
for text, answer in pairs({ ["hello"] = "Kein Chip-Programm in dieser Datei", [""] = "Kein Chip-Programm in dieser Datei",
    [whole:sub(1, -9)] = "Das Programm in dieser Datei ist beschädigt", ["[SignalChip:2](x)"] = "Das Programm braucht ein neueres ChipClipboard" }) do
    file(true)
    check(close("opened", "C:\\x.txt", text) == answer, tostring(said) .. " for " .. text:sub(1, 40))
end
file(true)
large.valid = false
check(close("opened", "C:\\x.txt", whole) == "Der Chip ist nicht mehr da", said)
large.valid = true
press()
check(clip == whole, "unchanged")
do
    local shownThen = shown
    FakeEars(small.address, "(/Engine/Transient.GI:Editor_C_7.HandleChipStateChanged)")
    file(true)
    shown = nil
    check(close("opened", "C:\\x.txt", rows("Formula")) == "Programm ist im Chip" and shown == small, "the open editor's chip")
    FakeEars(small.address, "()")
end

-- the other language, a failing call, the kept programs
settings.CustomSettings.LanguageType = 1
check(press() == "Signal chip copied", said)
large.valid = false
check(press() == "No signal chip", said)
large.valid = true
FakeKill(large.address)
check(press() == "That did not work" and log():find("[ERROR] copy: reading the program: no object", 1, true), said)
local kept = 0
for line in io.lines(at .. "/../replaced_programs.txt") do if line:sub(1, #mark) == mark then kept = kept + 1 assert(program.parse(line:sub(#mark + 1))) end end
check(kept > n, "kept " .. kept)
os.remove(at .. "/../replaced_programs.txt")

-- no memory is left behind
FakeEars(small.address, "()")
seen = small
local function round() clip = nil press() press(true) end
round()
local a, b = FakeUsed()
for _ = 1, 50 do round() end
os.remove(at .. "/../replaced_programs.txt")
local a2, b2 = FakeUsed()
check(a == a2 and b == 0 and b2 == 0, ("memory %d %d, values %d %d"):format(a, a2, b, b2))

if os.getenv("CHIP_CLIPBOARD") then
    local was = realGet()
    for _, s in ipairs({ clip, "Grün € \u{1F600}\r\nzwei", "" }) do
        check(realSet(s) == true and realGet() == s, "the machine's clipboard")
    end
    if was then realSet(was) end
end
io.write("ok  the mod with ", n, " programs\n")

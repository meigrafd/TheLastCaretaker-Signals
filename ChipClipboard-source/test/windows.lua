-- The DLL's own file windows, on a desktop nobody sees (host.cpp).
local function check(ok, what) if not ok then error("failed: " .. tostring(what), 2) end end
local function wait()
    for _ = 1, 200 do
        local r = { ChipFileResult() }
        if r[1] ~= "open" then return table.unpack(r) end
        FakeSleep(50)
    end
    error("the window stayed open")
end
-- os.getenv would not read the letters right.
local folder = os.getenv("CHIP_FOLDER") .. "\\Dateien ü €"
local whole = "[SignalChip:1](Name=\"Grün\")"
local target = folder .. "\\Grün € 1.txt"
check(ChipFileResult() == nil, "none yet")
check(ChipFileSave(whole .. "\n", "Vorschlag", "Titel ü") == true, "a window")
local r, why = ChipFileSave("x", "x", "x")
check(r == nil and why == "busy", "one at a time")
FakeWindow("Titel ü", "Vorschlag", target)
local how, path = wait()
check(how == "saved" and path == target, tostring(how) .. " " .. tostring(path))
check(ChipFileResult() == nil, "told once")
check(ChipFileOpen("Auf ü") == true, "a window to open")
FakeWindow("Auf ü", "", target)
local text
how, path, text = wait()
check(how == "opened" and path == target and text == whole .. "\n", tostring(how) .. " " .. tostring(path))
for _, name in ipairs({ "mark.txt", "wide.txt" }) do
    ChipFileOpen("Auf ü")
    FakeWindow("Auf ü", "", folder .. "\\" .. name)
    how, path, text = wait()
    check(how == "opened" and text == "Grün €", name .. ": " .. tostring(how) .. " " .. tostring(text))
end
ChipFileOpen("Auf ü")
FakeWindow("Auf ü", "", nil)
check(wait() == "cancelled", "cancelled")
io.write("ok  the real file windows\n")

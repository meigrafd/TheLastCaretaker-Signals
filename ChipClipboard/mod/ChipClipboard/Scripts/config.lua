-- The keys and the language. Key names: UE4SS' own (F9, INS, NUM_ONE, ...),
-- with SHIFT, CONTROL and ALT as extra keys. The game itself uses F1 to F8,
-- UE4SS' console F10; F9 is free (Update 8).
return {
    COPY = { "F9" },            -- the chip's program into the clipboard
    PASTE = { "F9", "SHIFT" },  -- the program in the clipboard into the chip
    SAVE = { "F9", "CONTROL" },          -- the chip's program into a file
    LOAD = { "F9", "CONTROL", "SHIFT" }, -- a program from a file into the chip
    LANGUAGE = "auto",          -- "auto" (the game's), "de" or "en"
}

# ChipClipboard

Ein eigener kleiner UE4SS-Mod für The Last Caretaker (Update 8): Programme von Signalchips in die Windows-Zwischenablage kopieren oder als Datei speichern und wieder in einen Chip einsetzen. Er arbeitet mit dem [Sandkasten der Signal-Anleitung](https://meigrafd.github.io/TheLastCaretaker-Signals/#box) zusammen und braucht den Multiplayer-Mod nicht.

**Stand:** Ein Programm aus dem Sandkasten in einen Chip einsetzen (`Umschalt+F9`) ist im Spiel erprobt. Das Kopieren aus dem Spiel und die Dateien sind bisher nur außerhalb des Spiels getestet.

## Einbauen

Benötigt UE4SS v4.0.0. Spiel beenden und diesen Ordner `ChipClipboard` nach `…\Voyage\Binaries\Win64\ue4ss\Mods\` kopieren. Direkt darin müssen `enabled.txt`, `dlls` und `Scripts` liegen; `enabled.txt` ist leer und schaltet den Mod ein. Zum Entfernen den Ordner dort löschen.

## Benutzen

| Taste | Was passiert |
| --- | --- |
| `F9` | Programm des angeschauten Signalchips kopieren |
| `Umschalt+F9` | Programm aus der Zwischenablage in den angeschauten Chip einsetzen |
| `Strg+F9` | Programm des angeschauten Chips als Datei speichern |
| `Strg+Umschalt+F9` | Programm aus einer Datei in den angeschauten Chip laden |

- Name und Ordner wählst du im normalen Windows-Fenster. Beim ersten Mal öffnet es „Dokumente“, danach den zuletzt benutzten Ordner. Das Spiel läuft währenddessen weiter.
- Die Datei ist eine Textdatei. Ihr Inhalt lässt sich kopieren und im Sandkasten mit `Strg+V` einsetzen.
- Ist ein Chip-Editor offen, gilt dessen Chip.
- Das Programm beginnt nach dem Einsetzen von vorn.
- Module, die bei einem Ein- oder Ausgang fest ausgewählt waren, sind nicht dabei. Das Spiel lässt sie beim eigenen „Programm kopieren“ ebenfalls weg. Im Editor neu auswählen.
- Passt das Programm nicht in den Chip oder ist der Text beschädigt, bleibt der Chip unverändert.
- Ersetzte Programme stehen in `Mods\ChipClipboard\replaced_programs.txt` und lassen sich von dort wieder kopieren.
- Tasten und Sprache stehen in `Scripts\config.lua`.

## English

A small stand-alone UE4SS mod: copies a signal chip's program to the clipboard as text (`F9`) and puts one from the clipboard into a chip (`Shift+F9`), or saves it as a file (`Ctrl+F9`) and loads one (`Ctrl+Shift+F9`). Needs UE4SS v4.0.0; copy this folder `ChipClipboard` into `ue4ss\Mods`, so that `enabled.txt`, `dlls` and `Scripts` lie directly in it. Putting a program from the sandbox into a chip (`Shift+F9`) has been tried in the game; copying from the game and the files have been tested outside the game only.

## Building

The source is in `ChipClipboard-source`; run from there:

    py -3 build.py <UE4SS.dll> ../ChipClipboard/dlls
    py -3 test/test.py <RE-UE4SS source at v4.0.0> <fmt 11.2.0 source> [<UE4SS.dll>] [--clipboard] [--windows]

Needs the MSVC build tools.

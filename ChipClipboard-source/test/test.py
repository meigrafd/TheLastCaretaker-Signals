"""Runs the built DLL and the mod's Lua files outside the game.

    py -3 test/test.py <RE-UE4SS source at v4.0.0> <fmt 11.2.0 source> [<a real UE4SS.dll>] [--clipboard] [--windows]

test/samples.txt holds one program a line as the sandbox writes them.
--clipboard also tries the machine's own clipboard (a text in it is put back),
--windows the file windows, on a desktop of their own that nobody sees.
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build  # noqa: E402

OUT = build.OUT / "test"


def virtuals(text):
    """The virtual functions in order, names of parameters and types evened out."""
    text = text[text.index("class CppUserModBase\n"):]
    found = re.findall(r"virtual auto (\w+)\((.*?)\)\s*->", text, re.S)
    kinds = ("vector", "StringViewType", r"Lua\*", "Lua&")
    return [(name, [next(k for k in kinds if re.search(k, p)) for p in args.split(",") if p.strip()]) for name, args in found]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    source, fmt = Path(args[0]).resolve(), Path(args[1]).resolve()
    real = virtuals((source / "UE4SS/include/Mod/CppUserModBase.hpp").read_text(encoding="utf-8"))
    ours = virtuals((HERE.parent / "src/ue4ss_abi.hpp").read_text(encoding="utf-8"))
    assert len(real) == 15 and real == ours, f"order of the virtual functions differs:\n{real}\n{ours}"
    print("ok  virtual functions in UE4SS' order")

    OUT.mkdir(parents=True, exist_ok=True)
    first = source / "deps/first"
    lua = [p for p in (first / "LuaRaw/src").glob("*.c") if p.name not in ("lua.c", "luac.c")]
    if not all((OUT / p.with_suffix(".obj").name).exists() for p in lua):
        build.run("cl", "/nologo", "/c", "/O2", "/MD", "/W0", f"/I{first / 'LuaRaw/include'}", "/DRC_LUA_RAW_BUILD_STATIC", *lua, cwd=OUT)
    made = [OUT / "UE4SS.dll", OUT / "host.exe"]
    of = [HERE / "fake_ue4ss.cpp", HERE / "host.cpp", HERE.parent / "src/ue4ss_abi.hpp", HERE / "test.py"]
    if not all(m.exists() for m in made) or min(m.stat().st_mtime for m in made) < max(f.stat().st_mtime for f in of):
        includes = [f"/I{first / d / 'include'}" for d in ("LuaMadeSimple", "LuaRaw", "Helpers", "String")] + [f"/I{fmt / 'include'}"]
        flags = [f for f in build.FLAGS if f != "/WX"]
        build.run("cl", *flags, "/W0", "/LD", "/DFMT_HEADER_ONLY", "/DRC_LUA_MADE_SIMPLE_EXPORTS", "/DRC_LUA_RAW_BUILD_STATIC",
                  "/DRC_HELPERS_BUILD_STATIC", *includes, HERE / "fake_ue4ss.cpp", *(first / "LuaMadeSimple/src").glob("*.cpp"),
                  *[p.with_suffix(".obj").name for p in lua], "/Fe:UE4SS.dll", "/link", "/implib:fake.lib", "user32.lib", cwd=OUT)
        build.run("cl", *flags, HERE / "host.cpp", "/Fe:host.exe", "/link", "fake.lib", "user32.lib", cwd=OUT)
    build.build(OUT / "UE4SS.dll")

    scripts = OUT / "ChipClipboard/Scripts"
    shutil.rmtree(scripts, ignore_errors=True)
    shutil.copytree(HERE.parent.parent / "ChipClipboard/Scripts", scripts)
    env = dict(os.environ, CHIP_SCRIPTS=scripts.as_posix(), CHIP_SAMPLES=(HERE / "samples.txt").as_posix())
    if "--clipboard" in sys.argv:
        env["CHIP_CLIPBOARD"] = "1"
    runs = [(HERE / "mod.lua", env)]
    if "--windows" in sys.argv:
        folder = OUT / "files/Dateien ü €"
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        (folder / "mark.txt").write_text("Grün €", encoding="utf-8-sig")
        (folder / "wide.txt").write_bytes(b"\xff\xfe" + "Grün €".encode("utf-16-le"))
        runs.append((HERE / "windows.lua", dict(env, CHIP_FOLDER=str(folder.parent))))
    going = [subprocess.Popen([OUT / "host.exe", build.DLL, lua], cwd=OUT, env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
             for lua, e in runs]
    for p in going:
        print(p.communicate(timeout=70)[0].decode("utf-8", "replace").strip())
    if any(p.returncode for p in going):
        sys.exit(1)
    if len(args) > 2:
        build.build(Path(args[2]).resolve(), HERE.parent.parent / "ChipClipboard/dlls")
        print("ok  the real UE4SS.dll has every function the DLL needs")


main()

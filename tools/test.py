"""Host-side regressions and lossless RGB565 screenshot export."""
import os
from pathlib import Path
import struct
import subprocess
import zlib

root = Path(__file__).resolve().parents[1]
os.chdir(root)
build = root / ".build"
screens = build / "screens"
screens.mkdir(exist_ok=True, parents=True)
rules = ["battle"]
link = rules + ["link", "net_crypto"]
explore = rules + ["training", "world", "save", "cardgfx_canvas"]
game = explore + ["game", "trail", "link", "net_crypto", "circuit", "story", "story_screen"]
desktop = game + ["screen", "art", "desktop"]
suites = {
    "nvs_guard": ["nvs_guard"], "movement": game + ["cardgfx_input", "screen", "art"],
    "input": ["cardgfx_input"], "battle": rules, "link": link,
    "training": rules + ["training"], "world": ["world","cardgfx_canvas"],
    "circuit": rules + ["training","world","cardgfx_canvas","circuit"],
    "story": game + ["screen","art"], "save": explore, "progression": explore, "trail": game + ["screen", "art"], "game": desktop, "screen": desktop,
}
flags = [os.getenv("CXX","clang++"), "-std=c++17", "-O1", "-g",
         "-DCARDGFX_USE_PSRAM=0", "-Ilib/cardgfx/src", "-Isrc",
         "-fsanitize=address,undefined","-fno-sanitize-recover=all",
         "-fno-omit-frame-pointer"]
compiled = set()
for test, sources in suites.items():
    for name in sources:
        if name in compiled:
            continue
        folder = "lib/cardgfx/src" if name.startswith("cardgfx_") else "tools" if name=="desktop" else "src"
        stubs = ["-Itest/stubs"] if name in ("cardgfx_input", "nvs_guard") else []
        subprocess.run([*flags, *stubs, "-c", f"{folder}/{name}.cpp", "-o",build/f"{name}.o"], check=True)
        compiled.add(name)
    program = build / f"{test}_test"
    mocks = ["-Itest/stubs"] if test in ("input", "movement", "nvs_guard") else []
    subprocess.run([*flags, *mocks, *(build/f"{n}.o" for n in sources),
                    f"test/{test}_test.cpp", "-o", program], check=True)
    subprocess.run([program], cwd=screens, check=True)


def chunk(tag, data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))


def rgb(value):
    return bytes(((value >> 11)*255//31, ((value >> 5)&63)*255//63, (value&31)*255//31))


def capture(path, grid, scale):
    lines = []
    for row in grid:
        frames = [struct.unpack("=32400H", (screens / name).read_bytes()) for name in row]
        for y in range(135):
            line = b"\0"+b"".join(rgb(p)*scale for frame in frames for p in frame[y*240:(y+1)*240])
            lines.extend([line]*scale)
    header = struct.pack(">IIBBBBB", 240*scale*len(grid[0]), 135*scale*len(grid), 8,2,0,0,0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",header)+chunk(b"IDAT",zlib.compress(b"".join(lines)))+chunk(b"IEND",b""))


capture(build/"gallery.png", [("home","rivals","lead"),("reserve","battle","roster"),
        ("attack","hit","result"),("lobby","code","linked"),("locked","next","leave"),
        ("guide1","guide2","guide3")], 2)
capture(build/"adventure.png", [("home","starter","world"),("wild","ready","catch"),
        ("reward","pack","habitat"),("pause","resume","continued")], 2)
capture(build/"six.png", [("all-six",)], 3)
capture(build/"battle.png", [("battle",)], 4)
capture(build/"story.png", [("map","journal","pico"),("challenge","forecast","prize"),
        ("tune","tuned","restored"),("encore","chorus","world")], 2)
Path("dist").mkdir(exist_ok=True)
capture(Path("dist/preview.png"), [("world","ready"),("map","challenge"),("tune","forecast")], 2)
print("Framebuffer captures in .build/")

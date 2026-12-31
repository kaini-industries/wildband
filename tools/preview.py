"""Build a self-contained offline browser edition of the same C++ game."""
import os
from pathlib import Path
import subprocess
from version import VERSION

base = Path(__file__).resolve().parents[1]
os.chdir(base)
Path(".build").mkdir(exist_ok=True)
Path("dist").mkdir(exist_ok=True)
os.environ.setdefault("EM_CACHE", str(base / ".build/emcache"))
stamp = subprocess.check_output(["node", "tools/site.cjs", "--fingerprint"], text=True).strip()
sources = ["tools/desktop.cpp", "lib/cardgfx/src/cardgfx_canvas.cpp"]
sources += [f"src/{name}.cpp" for name in ("game", "battle", "link", "net_crypto", "art", "screen", "world", "circuit", "story", "story_screen", "save", "trail", "training")]
subprocess.run(["em++", "-std=c++17", "-Os", "-DCARDGFX_USE_PSRAM=0",
                "-Ilib/cardgfx/src", "-Isrc", *sources,
                "-sENVIRONMENT=web", "-sSINGLE_FILE=1", "-sFILESYSTEM=0",
                "-sEXPORTED_FUNCTIONS=_wb_init,_wb_page,_wb_overlay,_wb_selected,_wb_waiting,_wb_lamps,_wb_assist,_wb_swap,_wb_frame,_wb_save,_wb_gated,_wb_skipped,_wb_dirty",
                "-sEXPORTED_RUNTIME_METHODS=HEAPU16,UTF8ToString", "-o", ".build/wildband.js"], check=True)
wrapper = Path("tools/play.html").read_text()
if wrapper.count("%%VERSION%%") != 2 or any(
        wrapper.count(marker) != 1 for marker in ("/*WASM*/", "/*TRANSFERS*/", "<!--NOTICE-->", "</body>")):
    raise ValueError("Unexpected browser template")
wrapper = wrapper.replace("%%VERSION%%", VERSION)
output = Path("dist/Play-Wildband.html")
js = Path(".build/wildband.js").read_text().replace("</script", r"<\/script")
notice = Path("LICENSE.chess").read_text()
transfers = Path("tools/save-transfer.js").read_text().replace("</script", r"<\/script")
wrapper = wrapper.replace("<!--NOTICE-->", f"<!-- Wildband sources {stamp} -->\n<!--\n{notice}-->")
# A playable page must have received the backup controls, even on a short
# download. The callbacks read Module only once the runtime is ready.
output.write_text(wrapper.replace("/*TRANSFERS*/", transfers).replace("/*WASM*/", js))
print(output.resolve())

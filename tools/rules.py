"""Build the server's standalone battle engine from the client rules."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
os.chdir(root)
build = root / ".build"
build.mkdir(exist_ok=True)
os.environ.setdefault("EM_CACHE", str(build / "emcache"))

# A standard WebAssembly custom section. The tag and digest fit in a
# single-byte length. Node checks this before serving any online matches.
digest = hashlib.sha256()
for path in ("src/battle.h", "src/battle.cpp", "src/online.h", "server/rules.cpp", "tools/rules.py"):
    digest.update(Path(path).read_text(encoding="utf8").encode() + b"\0")
section = b"\x08wildband" + digest.digest()

with tempfile.TemporaryDirectory(dir=build) as temp:
    target = Path(temp) / "battle.wasm"
    subprocess.run([
        "em++", "-std=c++17", "-Oz", "-Isrc", "src/battle.cpp", "server/rules.cpp",
        "--no-entry", "-sINITIAL_MEMORY=131072",
        "-sEXPORTED_FUNCTIONS=_snapshot,_valid,_start,_legal,_resolve", "-o", target,
    ], check=True)
    with target.open("ab") as output:
        output.write(bytes([0, len(section)]) + section)
    target.chmod(0o644)  # Loaded as data by Node
    target.replace("server/battle.wasm")
print("Built server/battle.wasm")

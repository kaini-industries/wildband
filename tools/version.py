"""Keep firmware, WebAssembly wrapper and package names on one version."""
from pathlib import Path
import re

header = Path(__file__).resolve().parents[1] / "src/version.h"
match = re.search(r'^#define WILDBAND_VERSION "(\d+\.\d+\.\d+)"$', header.read_text(), re.M)
if not match:
    raise ValueError("Missing Wildband version in src/version.h")
VERSION = match.group(1)

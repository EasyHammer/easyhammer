"""Allow `python3 -m easyhammer` and standalone `easyhammer/__main__.py`.

Works both as a package module and as a frozen PyInstaller entry point.
"""

from __future__ import annotations

import os
import sys

# Ensure the directory containing the easyhammer package is importable
# when this file is executed directly (e.g. by PyInstaller).
_HERE = os.path.dirname(os.path.abspath(__file__))
_ROOT = os.path.dirname(_HERE)
if _ROOT not in sys.path:
    sys.path.insert(0, _ROOT)

from easyhammer.views import run

run()

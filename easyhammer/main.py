"""EasyHammer — unified Hammer editor entry point.

Run:
    python3 -m easyhammer
or
    python3 easyhammer/main.py
"""

from __future__ import annotations

from .views import run


def main():
    run()


if __name__ == "__main__":
    main()

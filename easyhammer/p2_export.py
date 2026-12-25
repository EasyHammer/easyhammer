"""Portal 2 map export and chamber validation.

Adds Portal 2-specific export (VMF with gameinfo/testing-chamber settings)
and validates that a chamber has the minimum required elements.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import List

from .project import Entity, Project


@dataclass
class ChamberIssue:
    level: str   # "error" | "warning" | "info"
    message: str
    suggestion: str = ""


@dataclass
class ChamberReport:
    valid: bool
    issues: List[ChamberIssue] = field(default_factory=list)

    def add(self, level, message, suggestion=""):
        self.issues.append(ChamberIssue(level, message, suggestion))
        if level == "error":
            self.valid = False


def validate_chamber(project: Project) -> ChamberReport:
    """Check that the map looks like a playable Portal 2 testing chamber."""
    report = ChamberReport(valid=True)
    ents = project.doc.entities
    classes = [e.classname for e in ents]

    if not project.doc.worldspawn.classname:
        report.add("error", "No worldspawn found.",
                   "Add a worldspawn so the map has a world.")
    if not project.doc.brushes:
        report.add("error", "No brushes (world geometry) found.",
                   "Build at least one sealed room with the room prefab.")
    if "info_player_start" not in classes:
        report.add("warning", "No player start found.",
                   "Place an info_player_start so the player can spawn.")
    if "light" not in classes and "light_spot" not in classes:
        report.add("warning", "No lights found.",
                   "Add a light entity so the chamber isn't pitch black.")
    # prop_cube / func_button presence (classic chamber)
    if "prop_cube" not in classes and "func_button" not in classes:
        report.add("info", "No button or cube found.",
                   "Add a button_panel or weighted_cube prefab for a puzzle.")

    return report


def portal2_gameinfo_kv() -> dict:
    """Default gameinfo keyvalues for a Portal 2 map."""
    return {
        "classname": "worldspawn",
        "mapversion": "100",
        "skyname": "portal_skybox",
    }


def export_portal2_vmf(project: Project) -> str:
    """Export the project as a Portal 2-ready VMF string."""
    vmf = project.export_vmf()
    # Portal 2 maps benefit from an explicit header comment
    header = (
        "// EasyHammer Portal 2 export\n"
        "// Built with the EasyHammer unified Hammer editor\n"
        "// Convert .vmf -> compile with vbsp/vrad/vvis for Portal 2\n"
    )
    return header + "\n" + vmf

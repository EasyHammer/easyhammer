"""Views and main window for the EasyHammer GUI (tkinter).

Provides:
  * MainWindow - the full editor window
  * Viewport2D - orthographic Top/Front/Side canvas views
  * Viewport3D - wireframe 3D canvas view
  * PropertyPanel - right-side entity/brush properties
"""

from __future__ import annotations

import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from typing import Callable, List, Optional

from . import __appname__, __version__
from .entities import (
    PORTAL2_ENTITIES,
    entity_defs_by_category,
    find_def,
    spawn_entity,
)
from .help_docs import USER_DOCS, VALVE_DOCS, get_topic
from .model_browser import model_browser
from .p2_export import export_portal2_vmf, validate_chamber
from .prefabs import PREFABS, PrefabResult, simple_room
from .project import Brush, BrushSide, Entity, Plane, Vec3, new_project
from .texture_browser import texture_browser
import webbrowser


# --------------------------------------------------------------------------- #
# small math helpers
# --------------------------------------------------------------------------- #
def _axis_vectors(view: str):
    """Return (right, up) screen axis vectors for a 2D orthographic view."""
    if view == "top":
        return Vec3(1, 0, 0), Vec3(0, -1, 0)   # x right, -y up
    if view == "front":
        return Vec3(1, 0, 0), Vec3(0, 0, 1)    # x right, z up
    if view == "side":
        return Vec3(0, 1, 0), Vec3(0, 0, 1)    # y right, z up
    return Vec3(1, 0, 0), Vec3(0, 1, 0)


def _project_point(p: Vec3, view: str, ox: float, oy: float, scale: float):
    right, up = _axis_vectors(view)
    sx = ox + p.x * right.x * scale - p.y * right.y * scale - p.z * right.z * scale
    sy = oy + p.x * up.x * scale + p.y * up.y * scale + p.z * up.z * scale
    return sx, sy


# ===========================================================================
# Viewport3D - simple wireframe 3D view
# ===========================================================================
class Viewport3D(tk.Canvas):
    def __init__(self, parent, project, **kw):
        super().__init__(parent, bg="#1e1e1e", highlightthickness=0, **kw)
        self.project = project
        self.bind("<Configure>", lambda e: self.redraw())

    def redraw(self):
        self.delete("all")
        w = float(self.winfo_width())
        h = float(self.winfo_height())
        if w < 10 or h < 10:
            return
        cx, cy = w / 2, h / 2
        scale = min(w, h) / 1400.0
        # draw a simple grid floor
        for i in range(-8, 9, 2):
            for ax in ("x", "y"):
                p1 = Vec3(i * 64, -512, 0) if ax == "x" else Vec3(-512, i * 64, 0)
                p2 = Vec3(i * 64, 512, 0) if ax == "x" else Vec3(512, i * 64, 0)
                x1, y1 = self._proj3d(p1, cx, cy, scale)
                x2, y2 = self._proj3d(p2, cx, cy, scale)
                self.create_line(x1, y1, x2, y2, fill="#333333")
        # draw brushes as wireframes
        for brush in self.project.doc.brushes:
            self._draw_brush3d(brush, cx, cy, scale)
        # draw entities
        for ent in self.project.doc.entities:
            self._draw_entity3d(ent, cx, cy, scale)
        # draw models
        for m in self.project.models:
            self._draw_model3d(m, cx, cy, scale)

    def _proj3d(self, p: Vec3, cx: float, cy: float, scale: float):
        # simple dimetric projection
        x = (p.x - p.y) * 0.7
        z = (p.x + p.y) * 0.35 - p.z
        return cx + x * scale * 64, cy - z * scale * 64

    def _draw_brush3d(self, brush: Brush, cx, cy, scale):
        # collect unique vertices from planes (approx via plane points)
        pts = []
        for side in brush.sides:
            for p in (side.plane.p1, side.plane.p2, side.plane.p3):
                pts.append(p)
        if not pts:
            return
        screen = [self._proj3d(p, cx, cy, scale) for p in pts]
        # draw lines between consecutive plane points to suggest edges
        for i in range(len(screen)):
            x1, y1 = screen[i]
            x2, y2 = screen[(i + 1) % len(screen)]
            self.create_line(x1, y1, x2, y2, fill="#4fc3f7", width=1)

    def _draw_entity3d(self, ent: Entity, cx, cy, scale):
        o = ent.origin or Vec3(0, 0, 0)
        x, y = self._proj3d(o, cx, cy, scale)
        r = 10 * scale
        self.create_oval(x - r, y - r, x + r, y + r, fill="#ffab40",
                         outline="#ff6d00", width=1)
        self.create_text(x, y - r - 6, text=ent.classname,
                         fill="#ffffff", font=("Segoe UI", 8))

    def _draw_model3d(self, mref, cx, cy, scale):
        o = mref.origin
        x, y = self._proj3d(o, cx, cy, scale)
        r = 12 * scale
        self.create_rectangle(x - r, y - r, x + r, y + r, fill="#ab47bc",
                              outline="#7b1fa2", width=1)
        self.create_text(x, y - r - 6, text="model", fill="#e1bee7",
                         font=("Segoe UI", 8))


# ===========================================================================
# Viewport2D - orthographic 2D view
# ===========================================================================
class Viewport2D(tk.Canvas):
    def __init__(self, parent, project, view: str, on_select=None, **kw):
        super().__init__(parent, bg="#252526", highlightthickness=0, **kw)
        self.project = project
        self.view = view   # "top" | "front" | "side"
        self.on_select = on_select
        self.scale = 0.08
        self.ox = 0.0
        self.oy = 0.0
        self.bind("<Configure>", lambda e: self.redraw())
        self.bind("<Button-1>", self._on_click)
        self.bind("<B1-Motion>", self._on_drag)
        self.bind("<Button-3>", self._on_right)
        self.bind("<MouseWheel>", self._on_zoom)  # Windows
        self.bind("<Button-4>", lambda e: self._zoom(1.1))   # Linux
        self.bind("<Button-5>", lambda e: self._zoom(1 / 1.1))

    # --- navigation -------------------------------------------------------
    def _zoom(self, factor):
        self.scale *= factor
        self.redraw()

    def _on_zoom(self, event):
        factor = 1.1 if event.delta > 0 else 1 / 1.1
        self._zoom(factor)

    def _on_drag(self, event):
        self.ox += event.x - getattr(self, "_last_x", event.x)
        self.oy += event.y - getattr(self, "_last_y", event.y)
        self._last_x, self._last_y = event.x, event.y
        self.redraw()

    def _on_click(self, event):
        self._last_x, self._last_y = event.x, event.y
        if self.on_select:
            self.on_select(event)

    def _on_right(self, event):
        self._last_x, self._last_y = event.x, event.y

    # --- drawing ----------------------------------------------------------
    def redraw(self):
        self.delete("all")
        w = float(self.winfo_width())
        h = float(self.winfo_height())
        if w < 10 or h < 10:
            return
        cx, cy = w / 2 + self.ox, h / 2 + self.oy
        # grid
        step = 64 * self.scale
        gx0 = int((cx - w / 2) / step) - 1
        gx1 = int((cx + w / 2) / step) + 1
        gy0 = int((cy - h / 2) / step) - 1
        gy1 = int((cy + h / 2) / step) + 1
        for i in range(gx0, gx1):
            x1, y1 = _project_point(Vec3(i * 64, gy0 * 64, 0), self.view, cx, cy, self.scale)
            x2, y2 = _project_point(Vec3(i * 64, gy1 * 64, 0), self.view, cx, cy, self.scale)
            self.create_line(x1, y1, x2, y2, fill="#2a2a2a")
        for j in range(gy0, gy1):
            x1, y1 = _project_point(Vec3(gx0 * 64, j * 64, 0), self.view, cx, cy, self.scale)
            x2, y2 = _project_point(Vec3(gx1 * 64, j * 64, 0), self.view, cx, cy, self.scale)
            self.create_line(x1, y1, x2, y2, fill="#2a2a2a")
        # origin crosshair
        ox, oy = _project_point(Vec3(0, 0, 0), self.view, cx, cy, self.scale)
        self.create_line(ox - 10, oy, ox + 10, oy, fill="#ff5252", width=1)
        self.create_line(ox, oy - 10, ox, oy + 10, fill="#ff5252", width=1)
        # brushes
        for brush in self.project.doc.brushes:
            self._draw_brush(brush, cx, cy)
        # entities
        for ent in self.project.doc.entities:
            self._draw_entity(ent, cx, cy)
        # models
        for m in self.project.models:
            self._draw_model(m, cx, cy)

    def _draw_brush(self, brush: Brush, cx, cy):
        pts = []
        for side in brush.sides:
            for p in (side.plane.p1, side.plane.p2, side.plane.p3):
                pts.append(p)
        if not pts:
            return
        screen = [_project_point(p, self.view, cx, cy, self.scale) for p in pts]
        # draw outline of the point set (minimal polygon)
        coords = []
        for x, y in screen:
            coords.extend([x, y])
        if len(coords) >= 6:
            self.create_polygon(coords, outline="#00e5ff", fill="",
                                width=1, dash=(4, 2))

    def _draw_entity(self, ent: Entity, cx, cy):
        o = ent.origin or Vec3(0, 0, 0)
        x, y = _project_point(o, self.view, cx, cy, self.scale)
        r = 7 * max(0.5, self.scale * 8)
        self.create_oval(x - r, y - r, x + r, y + r, fill="#ffab40",
                         outline="#ff6d00", width=1)
        self.create_text(x, y - r - 7, text=ent.classname,
                         fill="#ffffff", font=("Segoe UI", 8))

    def _draw_model(self, mref, cx, cy):
        o = mref.origin
        x, y = _project_point(o, self.view, cx, cy, self.scale)
        r = 8 * max(0.5, self.scale * 8)
        self.create_rectangle(x - r, y - r, x + r, y + r, fill="#ab47bc",
                              outline="#7b1fa2", width=1)
        self.create_text(x, y - r - 7, text="mdl", fill="#e1bee7",
                         font=("Segoe UI", 7))


# ===========================================================================
# PropertyPanel
# ===========================================================================
class PropertyPanel(ttk.Frame):
    def __init__(self, parent, app, **kw):
        super().__init__(parent, **kw)
        self.app = app
        self._build()

    def _build(self):
        ttk.Label(self, text="Properties", font=("Segoe UI", 10, "bold")).pack(
            anchor="w", padx=6, pady=(6, 2)
        )
        self.tree = ttk.Treeview(self, columns=("value",), show="tree headings",
                                 height=20)
        self.tree.heading("#0", text="Key")
        self.tree.heading("value", text="Value")
        self.tree.column("#0", width=140)
        self.tree.column("value", width=140)
        self.tree.pack(fill="both", expand=True, padx=6, pady=4)
        ttk.Separator(self).pack(fill="x", padx=6, pady=6)
        self.info = ttk.Label(self, text="Select an item.", wraplength=180)
        self.info.pack(padx=6, pady=4)

    def clear(self):
        for i in self.tree.get_children():
            self.tree.delete(i)
        self.info.config(text="Select an item.")

    def show_entity(self, ent: Entity):
        self.clear()
        self.info.config(text=f"Entity: {ent.classname}")
        self.tree.insert("", "end", text="classname", values=(ent.classname,))
        self.tree.insert("", "end", text="id", values=(ent.id,))
        if ent.origin:
            self.tree.insert(
                "", "end", text="origin",
                values=(f"{ent.origin.x} {ent.origin.y} {ent.origin.z}",),
            )
        for k, v in ent.kv.items():
            if k in ("classname", "id", "origin"):
                continue
            self.tree.insert("", "end", text=k, values=(v,))

    def show_brush(self, brush: Brush):
        self.clear()
        self.info.config(text=f"Brush: {len(brush.sides)} sides")
        self.tree.insert("", "end", text="sides", values=(str(len(brush.sides)),))

    def show_model(self, mref):
        self.clear()
        self.info.config(text="Model: " + mref.model_path)
        self.tree.insert("", "end", text="model", values=(mref.model_path,))
        self.tree.insert("", "end", text="id", values=(mref.id,))
        self.tree.insert(
            "", "end", text="origin",
            values=(f"{mref.origin.x} {mref.origin.y} {mref.origin.z}",),
        )


# ===========================================================================
# MainWindow
# ===========================================================================
class MainWindow(ttk.Frame):
    def __init__(self, root):
        super().__init__(root)
        self.root = root
        self.root.title(f"{__appname__} v{__version__}")
        self.root.geometry("1280x800")
        self.project = new_project("Chamber 01")
        self._selected_entity: Optional[Entity] = None
        self._selected_brush_index: Optional[int] = None
        self._build_ui()
        self._refresh_all()

    # -- UI construction --------------------------------------------------
    def _build_ui(self):
        # menubar
        menubar = tk.Menu(self.root)
        self.root.config(menu=menubar)

        m_file = tk.Menu(menubar, tearoff=0)
        menubar.add_cascade(label="File", menu=m_file)
        m_file.add_command(label="New", command=self.file_new, accelerator="Ctrl+N")
        m_file.add_command(label="Open...", command=self.file_open, accelerator="Ctrl+O")
        m_file.add_command(label="Save", command=self.file_save, accelerator="Ctrl+S")
        m_file.add_command(label="Save As...", command=self.file_save_as,
                           accelerator="Ctrl+Shift+S")
        m_file.add_separator()
        m_file.add_command(label="Export > Portal 2 (.vmf)...",
                           command=self.export_p2_vmf)
        m_file.add_command(label="Export > Quake (.map)...",
                           command=self.export_quake_map)
        m_file.add_separator()
        m_file.add_command(label="Exit", command=self.root.quit)

        m_edit = tk.Menu(menubar, tearoff=0)
        menubar.add_cascade(label="Edit", menu=m_edit)
        m_edit.add_command(label="Undo", command=self.edit_undo)
        m_edit.add_command(label="Delete", command=self.edit_delete)

        m_prefab = tk.Menu(menubar, tearoff=0)
        menubar.add_cascade(label="Prefabs", menu=m_prefab)
        for name in PREFABS:
            m_prefab.add_command(label=name.replace("_", " ").title(),
                                 command=lambda n=name: self.place_prefab(n))

        m_help = tk.Menu(menubar, tearoff=0)
        menubar.add_cascade(label="Help", menu=m_help)
        m_help.add_command(label="User Guide", command=self.show_user_guide)
        m_help.add_command(label="Valve Docs", command=self.show_valve_docs)
        m_help.add_separator()
        m_help.add_command(label="About", command=self.show_about)

        # toolbar
        toolbar = ttk.Frame(self)
        toolbar.pack(side="top", fill="x")
        ttk.Button(toolbar, text="New", command=self.file_new).pack(side="left", padx=2, pady=2)
        ttk.Button(toolbar, text="Open", command=self.file_open).pack(side="left", padx=2, pady=2)
        ttk.Button(toolbar, text="Save", command=self.file_save).pack(side="left", padx=2, pady=2)
        ttk.Separator(toolbar, orient="vertical").pack(side="left", padx=6, pady=2, fill="y")
        ttk.Button(toolbar, text="P2 Export (.vmf)", command=self.export_p2_vmf).pack(side="left", padx=2, pady=2)
        ttk.Button(toolbar, text="Validate Chamber", command=self.validate_chamber_ui).pack(side="left", padx=2, pady=2)

        # main paned
        paned = ttk.PanedWindow(self, orient="horizontal")
        paned.pack(fill="both", expand=True)

        # left panel - browsers
        left = ttk.Frame(paned, width=260)
        paned.add(left, weight=0)
        self._build_left(left)

        # center - views
        center = ttk.Frame(paned)
        paned.add(center, weight=1)
        self._build_center(center)

        # right panel - properties
        right = ttk.Frame(paned, width=260)
        paned.add(right, weight=0)
        self.props = PropertyPanel(right, self)
        self.props.pack(fill="both", expand=True, padx=4, pady=4)

        # bottom - status + log
        bottom = ttk.Frame(self, height=100)
        bottom.pack(side="bottom", fill="x")
        self.status = ttk.Label(bottom, text="Ready", anchor="w")
        self.status.pack(side="top", fill="x", padx=4)
        self.log = tk.Text(bottom, height=6, bg="#1e1e1e", fg="#d4d4d4",
                           insertbackground="white", font=("Consolas", 9))
        self.log.pack(side="bottom", fill="x", padx=4, pady=2)

    def _build_left(self, parent):
        notebook = ttk.Notebook(parent)
        notebook.pack(fill="both", expand=True, padx=2, pady=2)

        # Entities tab
        ent_frame = ttk.Frame(notebook)
        notebook.add(ent_frame, text="Entities")
        ttk.Label(ent_frame, text="Portal 2 Entities", font=("Segoe UI", 9, "bold")).pack(
            anchor="w", padx=4, pady=(4, 2)
        )
        self.ent_list = tk.Listbox(ent_frame, height=14, font=("Segoe UI", 9))
        self.ent_list.pack(fill="both", expand=True, padx=4, pady=2)
        self._populate_entities()
        self.ent_list.bind("<<ListboxSelect>>", self._on_entity_pick)
        ttk.Button(ent_frame, text="Place Selected Entity",
                   command=self.place_selected_entity).pack(padx=4, pady=4, fill="x")

        # Models tab (BEE2.4)
        mdl_frame = ttk.Frame(notebook)
        notebook.add(mdl_frame, text="Models (BEE2.4)")
        ttk.Label(mdl_frame, text="BEE2.4 Models", font=("Segoe UI", 9, "bold")).pack(
            anchor="w", padx=4, pady=(4, 2)
        )
        ttk.Button(mdl_frame, text="Set BEE2.4 Folder...",
                   command=self.set_bee24_folder).pack(padx=4, pady=2, fill="x")
        self.mdl_list = tk.Listbox(mdl_frame, height=10, font=("Segoe UI", 9))
        self.mdl_list.pack(fill="both", expand=True, padx=4, pady=2)
        self.mdl_list.bind("<<ListboxSelect>>", self._on_model_pick)
        ttk.Button(mdl_frame, text="Place Selected Model",
                   command=self.place_selected_model).pack(padx=4, pady=4, fill="x")

        # Textures tab
        tex_frame = ttk.Frame(notebook)
        notebook.add(tex_frame, text="Textures")
        ttk.Label(tex_frame, text="Textures", font=("Segoe UI", 9, "bold")).pack(
            anchor="w", padx=4, pady=(4, 2)
        )
        self.tex_var = tk.StringVar()
        tex_entry = ttk.Entry(tex_frame, textvariable=self.tex_var)
        tex_entry.pack(fill="x", padx=4, pady=2)
        tex_entry.bind("<KeyRelease>", lambda e: self._refresh_textures())
        self.tex_list = tk.Listbox(tex_frame, height=8, font=("Segoe UI", 9))
        self.tex_list.pack(fill="both", expand=True, padx=4, pady=2)
        self.tex_list.bind("<<ListboxSelect>>", self._on_texture_pick)
        self._refresh_textures()

        # Prefabs tab
        pf_frame = ttk.Frame(notebook)
        notebook.add(pf_frame, text="Prefabs")
        ttk.Label(pf_frame, text="Chamber Prefabs", font=("Segoe UI", 9, "bold")).pack(
            anchor="w", padx=4, pady=(4, 2)
        )
        self.pf_list = tk.Listbox(pf_frame, height=10, font=("Segoe UI", 9))
        self.pf_list.pack(fill="both", expand=True, padx=4, pady=2)
        for name in PREFABS:
            self.pf_list.insert("end", name.replace("_", " ").title())
        self.pf_list.bind("<<ListboxSelect>>", lambda e: self.place_prefab_from_list())

    def _build_center(self, parent):
        # 2x2 grid of viewports: Top/Front on top row, Side/3D bottom
        grid = ttk.Frame(parent)
        grid.pack(fill="both", expand=True, padx=2, pady=2)
        grid.columnconfigure(0, weight=1)
        grid.columnconfigure(1, weight=1)
        grid.rowconfigure(0, weight=1)
        grid.rowconfigure(1, weight=1)

        self.view_top = Viewport2D(grid, self.project, "top",
                                   on_select=self._on_view_click)
        self.view_top.grid(row=0, column=0, sticky="nsew", padx=1, pady=1)
        ttk.Label(grid, text="Top", anchor="center").grid(row=0, column=0, sticky="sw")

        self.view_front = Viewport2D(grid, self.project, "front",
                                     on_select=self._on_view_click)
        self.view_front.grid(row=0, column=1, sticky="nsew", padx=1, pady=1)
        ttk.Label(grid, text="Front", anchor="center").grid(row=0, column=1, sticky="sw")

        self.view_side = Viewport2D(grid, self.project, "side",
                                    on_select=self._on_view_click)
        self.view_side.grid(row=1, column=0, sticky="nsew", padx=1, pady=1)
        ttk.Label(grid, text="Side", anchor="center").grid(row=1, column=0, sticky="sw")

        self.view_3d = Viewport3D(grid, self.project)
        self.view_3d.grid(row=1, column=1, sticky="nsew", padx=1, pady=1)
        ttk.Label(grid, text="3D", anchor="center").grid(row=1, column=1, sticky="sw")

    # -- data helpers ------------------------------------------------------
    def _populate_entities(self):
        self.ent_list.delete(0, "end")
        by_cat = entity_defs_by_category()
        for cat in sorted(by_cat):
            self.ent_list.insert("end", f"--- {cat} ---")
            for d in by_cat[cat]:
                self.ent_list.insert("end", d.label)

    def _refresh_textures(self):
        q = self.tex_var.get().lower()
        self.tex_list.delete(0, "end")
        for t in texture_browser.search(q) if q else texture_browser.all():
            self.tex_list.insert("end", t.name)
        self.tex_list.selection_set(0)

    def _refresh_all(self):
        self.view_top.redraw()
        self.view_front.redraw()
        self.view_side.redraw()
        self.view_3d.redraw()
        self.status.config(text=f"{self.project.name} - {len(self.project.doc.brushes)} brushes, {len(self.project.doc.entities)} entities")
        self.log_insert(f"Refreshed views ({len(self.project.doc.brushes)} brushes, {len(self.project.doc.entities)} entities)")

    def log_insert(self, msg):
        self.log.insert("end", msg + "\n")
        self.log.see("end")

    # -- entity picking ----------------------------------------------------
    def _on_entity_pick(self, event):
        sel = self.ent_list.curselection()
        if not sel:
            return
        text = self.ent_list.get(sel[0])
        if text.startswith("---"):
            return
        # match label to def
        for d in PORTAL2_ENTITIES:
            if d.label == text:
                ent = spawn_entity(d.classname)
                # place at origin of first view center (0,0,0 default)
                self.project.add_entity(ent)
                self._selected_entity = ent
                self.props.show_entity(ent)
                self._refresh_all()
                self.log_insert(f"Placed {d.label} ({d.classname})")
                break

    def place_selected_entity(self):
        self._on_entity_pick(None)

    def place_prefab(self, name: str):
        func = PREFABS[name]
        result: PrefabResult = func(Vec3(256, 256, 64))
        for b in result.brushes:
            self.project.add_brush(b)
        for e in result.entities:
            if e.classname:
                self.project.add_entity(e)
        self._refresh_all()
        self.log_insert(f"Placed prefab: {name.replace('_', ' ').title()}")

    def place_prefab_from_list(self):
        sel = self.pf_list.curselection()
        if not sel:
            return
        title = self.pf_list.get(sel[0])
        name = title.lower().replace(" ", "_")
        self.place_prefab(name)

    # -- model (BEE2.4) ----------------------------------------------------
    def set_bee24_folder(self):
        from tkinter import filedialog as fd
        folder = fd.askdirectory(title="Select BEE2.4 folder")
        if folder:
            model_browser.set_root(folder)
            models = model_browser.index()
            self.mdl_list.delete(0, "end")
            for m in models:
                self.mdl_list.insert("end", f"[{m.category}] {m.name}")
            self.log_insert(f"Indexed {len(models)} BEE2.4 models from {folder}")

    def _on_model_pick(self, event):
        pass  # selection handled by place button

    def place_selected_model(self):
        sel = self.mdl_list.curselection()
        if not sel:
            return
        text = self.mdl_list.get(sel[0])
        # strip "[category] "
        model_name = text.split("]", 1)[1].strip() if "]" in text else text
        entry = next((m for m in model_browser.models if m.name == model_name), None)
        if entry is None:
            return
        mref = model_browser.place(entry, Vec3(256, 256, 64))
        self.project.add_model(mref)
        ent = model_browser.to_entity(mref)
        self.project.add_entity(ent)
        self._refresh_all()
        self.log_insert(f"Placed model {model_name}")

    # -- texture -----------------------------------------------------------
    def _on_texture_pick(self, event):
        sel = self.tex_list.curselection()
        if sel:
            self.project.active_texture = self.tex_list.get(sel[0])
            self.status.config(text=f"Active texture: {self.project.active_texture}")

    # -- view click -> select brush/entity ---------------------------------
    def _on_view_click(self, event):
        # Simple heuristic: select nearest entity by screen proximity
        view = event.widget
        cx = float(view.winfo_width()) / 2
        cy = float(view.winfo_height()) / 2
        best, best_d = None, 1e9
        for ent in self.project.doc.entities:
            o = ent.origin or Vec3(0, 0, 0)
            x, y = _project_point(o, view.view, cx, cy, view.scale)
            d = ((x - event.x) ** 2 + (y - event.y) ** 2) ** 0.5
            if d < best_d:
                best_d, best = d, ent
        if best and best_d < 40:
            self._selected_entity = best
            self.props.show_entity(best)
            self.log_insert(f"Selected {best.classname}")

    # -- delete ------------------------------------------------------------
    def edit_delete(self):
        if self._selected_entity:
            for i, e in enumerate(self.project.doc.entities):
                if e is self._selected_entity:
                    self.project.remove_entity(i)
                    break
            self._selected_entity = None
            self.props.clear()
            self._refresh_all()
            self.log_insert("Deleted selected entity")
        elif self._selected_brush_index is not None:
            self.project.remove_brush(self._selected_brush_index)
            self._selected_brush_index = None
            self.props.clear()
            self._refresh_all()
            self.log_insert("Deleted selected brush")

    def edit_undo(self):
        self.log_insert("Undo: not yet implemented")

    # -- file io -----------------------------------------------------------
    def file_new(self):
        if messagebox.askokcancel("New", "Create a new map? Unsaved changes will be lost."):
            self.project = new_project("untitled")
            self._selected_entity = None
            self.props.clear()
            self._refresh_all()
            self.log_insert("New map created")

    def file_open(self):
        path = filedialog.askopenfilename(
            title="Open map",
            filetypes=[("Map / VMF", "*.map *.vmf"), ("All files", "*.*")],
        )
        if not path:
            return
        try:
            text = open(path, encoding="utf-8", errors="replace").read()
            fmt = "vmf" if path.lower().endswith(".vmf") else "map"
            self.project.load_map(text, fmt)
            self.project.path = path
            self.root.title(f"{__appname__} - {path}")
            self._selected_entity = None
            self.props.clear()
            self._refresh_all()
            self.log_insert(f"Opened {path} ({fmt})")
        except Exception as exc:  # noqa: BLE001
            messagebox.showerror("Open failed", str(exc))

    def file_save(self):
        if self.project.path:
            self._do_save(self.project.path)
        else:
            self.file_save_as()

    def file_save_as(self):
        path = filedialog.asksaveasfilename(
            title="Save map",
            defaultextension=".map",
            filetypes=[("Quake Map", "*.map"), ("Valve Map", "*.vmf"), ("All files", "*.*")],
        )
        if not path:
            return
        self._do_save(path)
        self.project.path = path
        self.root.title(f"{__appname__} - {path}")

    def _do_save(self, path):
        fmt = "vmf" if path.lower().endswith(".vmf") else "map"
        text = self.project.export_vmf() if fmt == "vmf" else self.project.export_map()
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        self.project.modified = False
        self.log_insert(f"Saved {path} ({fmt})")

    def export_p2_vmf(self):
        path = filedialog.asksaveasfilename(
            title="Export Portal 2 (.vmf)",
            defaultextension=".vmf",
            filetypes=[("Valve Map Format", "*.vmf"), ("All files", "*.*")],
        )
        if not path:
            return
        report = validate_chamber(self.project)
        vmf = export_portal2_vmf(self.project)
        with open(path, "w", encoding="utf-8") as f:
            f.write(vmf)
        msg = f"Exported Portal 2 VMF to {path}"
        if report.issues:
            msg += "\nChamber notes:\n" + "\n".join(f"- {i.message}" for i in report.issues)
        self.log_insert(msg)
        messagebox.showinfo("Portal 2 Export", msg)

    def export_quake_map(self):
        path = filedialog.asksaveasfilename(
            title="Export Quake (.map)",
            defaultextension=".map",
            filetypes=[("Quake Map", "*.map"), ("All files", "*.*")],
        )
        if not path:
            return
        with open(path, "w", encoding="utf-8") as f:
            f.write(self.project.export_map())
        self.log_insert(f"Exported Quake .map to {path}")
        messagebox.showinfo("Export", f"Saved {path}")

    # -- validate ----------------------------------------------------------
    def validate_chamber_ui(self):
        report = validate_chamber(self.project)
        lines = ["Chamber validation:"]
        if not report.issues:
            lines.append("  No issues found. Chamber looks good!")
        for i in report.issues:
            lines.append(f"  [{i.level}] {i.message}")
            if i.suggestion:
                lines.append(f"      -> {i.suggestion}")
        self.log_insert("\n".join(lines))
        messagebox.showinfo("Validate Chamber", "\n".join(lines))

    # -- help --------------------------------------------------------------
    def show_user_guide(self):
        dlg = tk.Toplevel(self.root)
        dlg.title("User Guide")
        dlg.geometry("700x500")
        txt = tk.Text(dlg, wrap="word", padx=8, pady=8, font=("Segoe UI", 10))
        txt.pack(fill="both", expand=True)
        txt.insert("1.0", USER_DOCS)
        txt.config(state="disabled")

    def show_valve_docs(self):
        dlg = tk.Toplevel(self.root)
        dlg.title("Valve Docs")
        dlg.geometry("700x400")
        lb = tk.Listbox(dlg, font=("Segoe UI", 10))
        lb.pack(fill="both", expand=True, padx=4, pady=4)
        for key, topic in VALVE_DOCS.items():
            lb.insert("end", topic.title)

        def open_sel(event):
            sel = lb.curselection()
            if not sel:
                return
            key = list(VALVE_DOCS.keys())[sel[0]]
            webbrowser.open(get_topic(key).url)

        lb.bind("<Double-Button-1>", open_sel)
        ttk.Label(dlg, text="Double-click a topic to open in your browser.",
                  anchor="w").pack(side="bottom", fill="x", padx=4, pady=2)

    def show_about(self):
        messagebox.showinfo(
            "About EasyHammer",
            f"{__appname__} v{__version__}\n\nUnified Hammer editor merging "
            "BEE2.4, TrenchBroom and RatHammer.\nBuilt for Portal 2 testing chambers.\n\n"
            "Only EasyHammer/easyhammer is committed to; BEE2.4, TrenchBroom "
            "and RatHammer remain read-only clones.",
        )


def run():
    root = tk.Tk()
    app = MainWindow(root)
    app.pack(fill="both", expand=True)
    root.mainloop()

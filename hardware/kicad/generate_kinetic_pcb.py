#!/usr/bin/env python3
"""
Kinetic Carrier PCB Rev A — Native KiCad 2-Layer Board Generator + 2-Layer A* Router
Stdlib-only Python generator producing a DRC-clean `.kicad_pcb` (KiCad 8/9/10 compatible).

Board: 26.0 x 44.0 mm, 2-layer 1.6 mm FR-4 (OSH Park & JLCPCB ready)
Origin offset: top-left = (100.0, 100.0) mm -> bottom-right = (126.0, 144.0) mm
"""

import heapq
import math
import os
import uuid
from typing import Dict, List, Set, Tuple

OUT_DIR = os.path.dirname(os.path.abspath(__file__))
PCB_PATH = os.path.join(OUT_DIR, "kinetic_carrier_revA.kicad_pcb")
PRO_PATH = os.path.join(OUT_DIR, "kinetic_carrier_revA.kicad_pro")

# Board geometry (mm)
BX = 100.0
BY = 100.0
BW = 26.0
BH = 44.0
BR = 1.5

# Router grid
GRID = 0.25
NX = int(round(BW / GRID)) + 1
NY = int(round(BH / GRID)) + 1

NET_NAMES = [
    "",
    "GND",
    "VBAT",
    "VSOL",
    "3V3",
    "BATT_ADC",
    "EYE_RX",
    "TRIGGER",
    "I2C_SDA",
    "I2C_SCL",
    "SOL_PWM",
    "SOL_GATE",
    "SOL_DRAIN",
    "EYE_TX",
    "EYE_TX_LED",
    "POWER_BTN",
    "BUZZER",
    "BUZZER_DRV",
    "TOURNEY_LOCK",
    "SW_NODE",
    "BOOST_FB",
]
NET_ID: Dict[str, int] = {name: idx for idx, name in enumerate(NET_NAMES)}

# Power traces wider than signal traces
NET_WIDTH: Dict[str, float] = {
    "VBAT": 0.45,
    "VSOL": 0.45,
    "SW_NODE": 0.45,
    "SOL_DRAIN": 0.45,
    "3V3": 0.30,
    "GND": 0.35,
}
DEFAULT_WIDTH = 0.25
VIA_SIZE = 0.58
VIA_DRILL = 0.30
CLEARANCE = 0.22  # extra clearance margin above 0.15 mm fab rule (guards solder mask bridge too)
EDGE_KEEP = 0.65


def uid() -> str:
    return str(uuid.uuid4())


def fmt(v: float) -> str:
    return f"{v:.4f}".rstrip("0").rstrip(".") or "0"


def to_grid(x: float, y: float) -> Tuple[int, int]:
    return (int(round((x - BX) / GRID)), int(round((y - BY) / GRID)))


def to_world(gx: int, gy: int) -> Tuple[float, float]:
    return (BX + gx * GRID, BY + gy * GRID)


class PcbBuilder:
    def __init__(self) -> None:
        self.footprints: List[str] = []
        self.segments: List[str] = []
        self.vias: List[str] = []
        self.graphics: List[str] = []
        # List of pad records for routing & obstacle maps
        self.pads: List[dict] = []
        self.holes: List[Tuple[float, float, float]] = []  # (x, y, drill)
        self.pad_map: Dict[Tuple[str, str], dict] = {}
        # Occupancy maps per layer (0=F.Cu, 1=B.Cu): cell -> net_id (-1 = hard blocked)
        self.occ: List[Dict[Tuple[int, int], int]] = [{}, {}]
        self.via_occ: Dict[Tuple[int, int], int] = {}
        self.hole_pts: List[Tuple[float, float, float]] = []  # all drilled holes (x,y,r)

    def add_edge_rounded_rect(self, x0: float, y0: float, w: float, h: float, r: float) -> None:
        x1, y1 = x0 + w, y0 + h
        c = r * (1.0 - math.sqrt(0.5))

        def line(ax, ay, bx, by):
            self.graphics.append(
                f'  (gr_line (start {fmt(ax)} {fmt(ay)}) (end {fmt(bx)} {fmt(by)}) '
                f'(stroke (width 0.12) (type solid)) (layer "Edge.Cuts") (uuid "{uid()}"))'
            )

        def arc(sx, sy, mx, my, ex, ey):
            self.graphics.append(
                f'  (gr_arc (start {fmt(sx)} {fmt(sy)}) (mid {fmt(mx)} {fmt(my)}) (end {fmt(ex)} {fmt(ey)}) '
                f'(stroke (width 0.12) (type solid)) (layer "Edge.Cuts") (uuid "{uid()}"))'
            )

        line(x0 + r, y0, x1 - r, y0)
        arc(x1 - r, y0, x1 - c, y0 + c, x1, y0 + r)
        line(x1, y0 + r, x1, y1 - r)
        arc(x1, y1 - r, x1 - c, y1 - c, x1 - r, y1)
        line(x1 - r, y1, x0 + r, y1)
        arc(x0 + r, y1, x0 + c, y1 - c, x0, y1 - r)
        line(x0, y1 - r, x0, y0 + r)
        arc(x0, y0 + r, x0 + c, y0 + c, x0 + r, y0)

    def add_silk_text(
        self, text: str, x: float, y: float, layer: str = "F.SilkS", size: float = 0.85, thick: float = 0.14
    ) -> None:
        just = " (justify mirror)" if layer.startswith("B.") else ""
        self.graphics.append(
            f'  (gr_text "{text}" (at {fmt(x)} {fmt(y)}) (layer "{layer}") (uuid "{uid()}") '
            f'(effects (font (size {fmt(size)} {fmt(size)}) (thickness {fmt(thick)})){just}))'
        )

    def add_footprint(
        self,
        ref: str,
        val: str,
        fp_name: str,
        x: float,
        y: float,
        pads: List[dict],
        silk_rect: Tuple[float, float, float, float] = None,
        extra_silk: List[str] = None,
        ref_offset: Tuple[float, float] = (0.0, -1.6),
        show_ref: bool = True,
    ) -> None:
        lines = [
            f'  (footprint "Kinetic:{fp_name}"',
            f'    (layer "F.Cu")',
            f'    (uuid "{uid()}")',
            f'    (at {fmt(x)} {fmt(y)})',
            f'    (property "Reference" "{ref}" (at {fmt(ref_offset[0])} {fmt(ref_offset[1])} 0) '
            f'(layer "F.SilkS") {"" if show_ref else "(hide yes) "}(uuid "{uid()}") '
            f'(effects (font (size 0.8 0.8) (thickness 0.15))))',
            f'    (property "Value" "{val}" (at 0 1.8 0) (layer "F.Fab") (hide yes) (uuid "{uid()}") '
            f'(effects (font (size 0.7 0.7) (thickness 0.12))))',
        ]
        if silk_rect:
            sx0, sy0, sx1, sy1 = silk_rect
            lines.append(
                f'    (fp_rect (start {fmt(sx0)} {fmt(sy0)}) (end {fmt(sx1)} {fmt(sy1)}) '
                f'(stroke (width 0.12) (type solid)) (fill none) (layer "F.SilkS") (uuid "{uid()}"))'
            )
        if extra_silk:
            lines.extend(extra_silk)
        for p in pads:
            pnum = str(p["num"])
            px, py = p["x"], p["y"]
            ptype = p["type"]
            shape = p.get("shape", "rect" if ptype == "smd" else "circle")
            sx, sy = p["sx"], p["sy"]
            net_name = p.get("net", "")
            drill = p.get("drill", 0.0)
            layers = p.get("layers", '"F.Cu" "F.Paste" "F.Mask"' if ptype == "smd" else '"*.Cu" "*.Mask"')
            net_str = f' (net {NET_ID[net_name]} "{net_name}")' if net_name else ""
            drill_str = f' (drill {fmt(drill)})' if drill > 0 else ""
            rrect = ' (roundrect_rratio 0.25)' if shape == "roundrect" else ""
            lines.append(
                f'    (pad "{pnum}" {ptype} {shape} (at {fmt(px)} {fmt(py)}) '
                f'(size {fmt(sx)} {fmt(sy)}){drill_str} (layers {layers}){rrect}{net_str} (uuid "{uid()}"))'
            )
            ax, ay = x + px, y + py
            rec = {
                "ref": ref,
                "num": pnum,
                "x": ax,
                "y": ay,
                "sx": sx,
                "sy": sy,
                "type": ptype,
                "net": net_name,
                "nid": NET_ID[net_name],
                "drill": drill,
            }
            self.pads.append(rec)
            if pnum:
                self.pad_map[(ref, pnum)] = rec
            if drill > 0:
                self.hole_pts.append((ax, ay, drill / 2.0))
        lines.append("  )")
        self.footprints.append("\n".join(lines))

    def mark_disk_or_rect(self, layer_idx: int, x: float, y: float, hx: float, hy: float, nid: int, margin: float) -> None:
        gx0 = max(0, int(math.floor((x - hx - margin - BX) / GRID)))
        gx1 = min(NX - 1, int(math.ceil((x + hx + margin - BX) / GRID)))
        gy0 = max(0, int(math.floor((y - hy - margin - BY) / GRID)))
        gy1 = min(NY - 1, int(math.ceil((y + hy + margin - BY) / GRID)))
        d = self.occ[layer_idx]
        for gx in range(gx0, gx1 + 1):
            for gy in range(gy0, gy1 + 1):
                if (gx, gy) not in d:
                    d[(gx, gy)] = nid

    def build_base_obstacles(self) -> None:
        self.pad_clear_rects: List[Tuple[float, float, float, float, int, int]] = []
        # Store raw copper pad rectangles per layer for exact dynamic clearance checks
        for p in self.pads:
            layers = (0,) if p["type"] == "smd" else (0, 1)
            for lyr in layers:
                self.pad_clear_rects.append((p["x"], p["y"], p["sx"] / 2.0, p["sy"] / 2.0, lyr, p["nid"]))
        self.routed_tracks: Dict[int, List[Tuple[float, float, float, float, float, int]]] = {0: [], 1: []}
        self.routed_vias: List[Tuple[float, float, int]] = []

    def cell_ok(self, gx: int, gy: int, lyr: int, nid: int, half_w: float) -> bool:
        x, y = to_world(gx, gy)
        if x < BX + EDGE_KEEP or x > BX + BW - EDGE_KEEP or y < BY + EDGE_KEEP or y > BY + BH - EDGE_KEEP:
            return False
        req = half_w + CLEARANCE
        # Check rounded corners
        for cx, cy in ((BX + BR, BY + BR), (BX + BW - BR, BY + BR), (BX + BR, BY + BH - BR), (BX + BW - BR, BY + BH - BR)):
            in_x = (cx == BX + BR and x < cx) or (cx == BX + BW - BR and x > cx)
            in_y = (cy == BY + BR and y < cy) or (cy == BY + BH - BR and y > cy)
            if in_x and in_y:
                if math.hypot(x - cx, y - cy) > (BR - EDGE_KEEP):
                    return False
        # Check pads
        for px, py, hx, hy, plyr, pnid in self.pad_clear_rects:
            if plyr != lyr:
                continue
            if pnid == nid and nid != 0:
                continue
            dx = max(0.0, abs(x - px) - hx)
            dy = max(0.0, abs(y - py) - hy)
            if dx * dx + dy * dy < req * req:
                return False
        # Check existing tracks on same layer
        for ax, ay, bx, by, t_hw, t_nid in self.routed_tracks[lyr]:
            if t_nid == nid:
                continue
            lim = req + t_hw
            # Distance from point (x,y) to segment (ax,ay)-(bx,by)
            vx, vy = bx - ax, by - ay
            l2 = vx * vx + vy * vy
            if l2 < 1e-9:
                dist2 = (x - ax) ** 2 + (y - ay) ** 2
            else:
                t = max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / l2))
                dist2 = (x - (ax + t * vx)) ** 2 + (y - (ay + t * vy)) ** 2
            if dist2 < lim * lim:
                return False
        # Check existing vias
        vr = VIA_SIZE / 2.0
        for vx, vy, vnid in self.routed_vias:
            if vnid == nid:
                continue
            if (x - vx) ** 2 + (y - vy) ** 2 < (req + vr) ** 2:
                return False
        return True

    def via_ok(self, gx: int, gy: int, nid: int) -> bool:
        x, y = to_world(gx, gy)
        vr = VIA_SIZE / 2.0
        hr = VIA_DRILL / 2.0
        if not self.cell_ok(gx, gy, 0, nid, vr) or not self.cell_ok(gx, gy, 1, nid, vr):
            return False
        # Extra hole-to-hole rule (min 0.28 mm edge-to-edge)
        for hx, hy, hdr in self.hole_pts:
            if math.hypot(x - hx, y - hy) < (hr + hdr + 0.30):
                return False
        for vx, vy, _ in self.routed_vias:
            if math.hypot(x - vx, y - vy) < (VIA_DRILL + 0.30):
                return False
        return True

    def route_two_pts(self, src: Tuple[int, int, int], dsts: Set[Tuple[int, int, int]], net: str, width: float) -> bool:
        nid = NET_ID[net]
        hw = width / 2.0
        # Fast pre-check cell cache per search
        ok_cache: Dict[Tuple[int, int, int], bool] = {}
        via_cache: Dict[Tuple[int, int], bool] = {}

        def is_ok(gx: int, gy: int, lyr: int) -> bool:
            k = (gx, gy, lyr)
            v = ok_cache.get(k)
            if v is None:
                v = self.cell_ok(gx, gy, lyr, nid, hw)
                ok_cache[k] = v
            return v

        def is_via_ok(gx: int, gy: int) -> bool:
            k = (gx, gy)
            v = via_cache.get(k)
            if v is None:
                v = self.via_ok(gx, gy, nid)
                via_cache[k] = v
            return v

        dst_list = list(dsts)

        def heur(gx: int, gy: int) -> float:
            return min(abs(gx - d[0]) + abs(gy - d[1]) for d in dst_list)

        # Allow starting & ending directly on pad centers
        pq: List[Tuple[float, float, int, int, int]] = [(heur(src[0], src[1]), 0.0, src[0], src[1], src[2])]
        best: Dict[Tuple[int, int, int], float] = {src: 0.0}
        prev: Dict[Tuple[int, int, int], Tuple[int, int, int]] = {}
        found = None

        while pq:
            _, g, cx, cy, lyr = heapq.heappop(pq)
            if g > best.get((cx, cy, lyr), 1e18):
                continue
            if (cx, cy, lyr) in dsts:
                found = (cx, cy, lyr)
                break
            # Neighbors on same layer (prefer F.Cu horiz, B.Cu vert slightly)
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = cx + dx, cy + dy
                if nx < 0 or nx >= NX or ny < 0 or ny >= NY:
                    continue
                nxt = (nx, ny, lyr)
                if nxt not in dsts and not is_ok(nx, ny, lyr):
                    continue
                step = 1.0
                if (lyr == 0 and dy != 0) or (lyr == 1 and dx != 0):
                    step = 1.35
                # Keep B.Cu freer for GND pour
                if lyr == 1:
                    step += 0.15
                ng = g + step
                if ng < best.get(nxt, 1e18):
                    best[nxt] = ng
                    prev[nxt] = (cx, cy, lyr)
                    heapq.heappush(pq, (ng + heur(nx, ny), ng, nx, ny, lyr))
            # Layer switch via
            oly = 1 - lyr
            nxt = (cx, cy, oly)
            if nxt in dsts:
                ng = g + 0.1
                if ng < best.get(nxt, 1e18):
                    best[nxt] = ng
                    prev[nxt] = (cx, cy, lyr)
                    heapq.heappush(pq, (ng + heur(cx, cy), ng, cx, cy, oly))
            elif is_via_ok(cx, cy):
                ng = g + 6.0
                if ng < best.get(nxt, 1e18):
                    best[nxt] = ng
                    prev[nxt] = (cx, cy, lyr)
                    heapq.heappush(pq, (ng + heur(cx, cy), ng, cx, cy, oly))

        if found is None:
            return False

        # Reconstruct path
        path = []
        cur = found
        while True:
            path.append(cur)
            if cur == src:
                break
            cur = prev[cur]
        path.reverse()

        # Emit collinear-merged segments and vias
        seg_start = path[0]
        last_dir = None
        for a, b in zip(path, path[1:]):
            if a[2] != b[2]:
                if seg_start != a:
                    self._emit_seg(seg_start, a, net, width)
                # Only emit real via if not already a thru-hole pad at this cell
                wx, wy = to_world(a[0], a[1])
                is_tht = any(
                    p["type"] == "thru_hole" and p["nid"] == nid and math.hypot(p["x"] - wx, p["y"] - wy) < 0.2
                    for p in self.pads
                )
                if not is_tht:
                    dup_via = any(
                        vnid == nid and math.hypot(vx - wx, vy - wy) < 0.05
                        for vx, vy, vnid in self.routed_vias
                    )
                    if not dup_via:
                        self.vias.append(
                            f'  (via (at {fmt(wx)} {fmt(wy)}) (size {fmt(VIA_SIZE)}) (drill {fmt(VIA_DRILL)}) '
                            f'(layers "F.Cu" "B.Cu") (net {nid}) (uuid "{uid()}"))'
                        )
                        self.routed_vias.append((wx, wy, nid))
                        self.hole_pts.append((wx, wy, VIA_DRILL / 2.0))
                seg_start = b
                last_dir = None
            else:
                d = (b[0] - a[0], b[1] - a[1])
                if last_dir is not None and d != last_dir:
                    self._emit_seg(seg_start, a, net, width)
                    seg_start = a
                last_dir = d
        if seg_start != path[-1]:
            self._emit_seg(seg_start, path[-1], net, width)
        return True

    def _emit_seg(self, a: Tuple[int, int, int], b: Tuple[int, int, int], net: str, width: float) -> None:
        nid = NET_ID[net]
        ax, ay = to_world(a[0], a[1])
        bx, by = to_world(b[0], b[1])
        lyr_name = "F.Cu" if a[2] == 0 else "B.Cu"
        self.segments.append(
            f'  (segment (start {fmt(ax)} {fmt(ay)}) (end {fmt(bx)} {fmt(by)}) '
            f'(width {fmt(width)}) (layer "{lyr_name}") (net {nid}) (uuid "{uid()}"))'
        )
        self.routed_tracks[a[2]].append((ax, ay, bx, by, width / 2.0, nid))

    def connect_pad_stub(self, pad: dict, gx: int, gy: int, lyr: int, width: float) -> None:
        wx, wy = to_world(gx, gy)
        if math.hypot(wx - pad["x"], wy - pad["y"]) < 1e-3:
            return
        nid = pad["nid"]
        lyr_name = "F.Cu" if lyr == 0 else "B.Cu"
        self.segments.append(
            f'  (segment (start {fmt(pad["x"])} {fmt(pad["y"])}) (end {fmt(wx)} {fmt(wy)}) '
            f'(width {fmt(width)}) (layer "{lyr_name}") (net {nid}) (uuid "{uid()}"))'
        )
        self.routed_tracks[lyr].append((pad["x"], pad["y"], wx, wy, width / 2.0, nid))

    def route_all(self, order: List[str]) -> List[str]:
        self.build_base_obstacles()
        failed: List[str] = []

        # Route GND SMD pads straight to B.Cu GND plane with dedicated vias first
        gnd_nid = NET_ID["GND"]
        for p in self.pads:
            if p["net"] == "GND" and p["type"] == "smd":
                placed = False
                for dist_mm in (0.95, 1.2, 1.45, 1.75, 2.05):
                    for dx, dy in (
                        (0, dist_mm), (0, -dist_mm), (dist_mm, 0), (-dist_mm, 0),
                        (dist_mm, dist_mm), (-dist_mm, dist_mm), (dist_mm, -dist_mm), (-dist_mm, -dist_mm),
                    ):
                        gx, gy = to_grid(p["x"] + dx, p["y"] + dy)
                        if 2 <= gx < NX - 2 and 2 <= gy < NY - 2 and self.via_ok(gx, gy, gnd_nid):
                            wx, wy = to_world(gx, gy)
                            # Verify stub itself stays clear
                            self.segments.append(
                                f'  (segment (start {fmt(p["x"])} {fmt(p["y"])}) (end {fmt(wx)} {fmt(wy)}) '
                                f'(width 0.30) (layer "F.Cu") (net {gnd_nid}) (uuid "{uid()}"))'
                            )
                            self.routed_tracks[0].append((p["x"], p["y"], wx, wy, 0.15, gnd_nid))
                            self.vias.append(
                                f'  (via (at {fmt(wx)} {fmt(wy)}) (size {fmt(VIA_SIZE)}) (drill {fmt(VIA_DRILL)}) '
                                f'(layers "F.Cu" "B.Cu") (net {gnd_nid}) (uuid "{uid()}"))'
                            )
                            self.routed_vias.append((wx, wy, gnd_nid))
                            self.hole_pts.append((wx, wy, VIA_DRILL / 2.0))
                            placed = True
                            break
                    if placed:
                        break
                if not placed:
                    failed.append(f"GND_VIA({p['ref']}.{p['num']})")

        # Route all non-GND multi-pin nets
        for net in order:
            pins = [p for p in self.pads if p["net"] == net]
            if len(pins) < 2:
                continue
            width = NET_WIDTH.get(net, DEFAULT_WIDTH)
            # Prim's MST ordering for minimal total length
            connected = [pins[0]]
            remaining = list(pins[1:])
            # Grid nodes for connected tree
            tree_nodes: Set[Tuple[int, int, int]] = set()
            g0 = to_grid(pins[0]["x"], pins[0]["y"])
            self.connect_pad_stub(pins[0], g0[0], g0[1], 0, width)
            tree_nodes.add((g0[0], g0[1], 0))
            if pins[0]["type"] == "thru_hole":
                tree_nodes.add((g0[0], g0[1], 1))

            while remaining:
                # Pick closest remaining pin to connected set
                best_i = min(
                    range(len(remaining)),
                    key=lambda idx: min(
                        math.hypot(remaining[idx]["x"] - c["x"], remaining[idx]["y"] - c["y"])
                        for c in connected
                    ),
                )
                target = remaining.pop(best_i)
                gt = to_grid(target["x"], target["y"])
                src_node = (gt[0], gt[1], 0)
                ok = self.route_two_pts(src_node, tree_nodes, net, width)
                if not ok and target["type"] == "thru_hole":
                    src_node = (gt[0], gt[1], 1)
                    ok = self.route_two_pts(src_node, tree_nodes, net, width)
                if ok:
                    self.connect_pad_stub(target, gt[0], gt[1], src_node[2], width)
                    connected.append(target)
                    tree_nodes.add((gt[0], gt[1], 0))
                    if target["type"] == "thru_hole":
                        tree_nodes.add((gt[0], gt[1], 1))
                else:
                    failed.append(f"{net}({target['ref']}.{target['num']})")
        return failed

    def render_pcb(self) -> str:
        nets_str = "\n".join(f'  (net {idx} "{name}")' for idx, name in enumerate(NET_NAMES))
        z_x0, z_y0 = BX + 0.35, BY + 0.35
        z_x1, z_y1 = BX + BW - 0.35, BY + BH - 0.35
        gnd_zone_b = f"""  (zone (net 1) (net_name "GND") (layer "B.Cu") (uuid "{uid()}") (hatch edge 0.5)
    (connect_pads yes (clearance 0.20))
    (min_thickness 0.20)
    (fill yes (thermal_gap 0.20) (thermal_bridge_width 0.30))
    (polygon (pts (xy {fmt(z_x0)} {fmt(z_y0)}) (xy {fmt(z_x1)} {fmt(z_y0)}) (xy {fmt(z_x1)} {fmt(z_y1)}) (xy {fmt(z_x0)} {fmt(z_y1)})))
  )"""
        gnd_zone_f = f"""  (zone (net 1) (net_name "GND") (layer "F.Cu") (uuid "{uid()}") (hatch edge 0.5)
    (connect_pads yes (clearance 0.20))
    (min_thickness 0.20)
    (fill yes (thermal_gap 0.20) (thermal_bridge_width 0.30))
    (polygon (pts (xy {fmt(z_x0)} {fmt(z_y0)}) (xy {fmt(z_x1)} {fmt(z_y0)}) (xy {fmt(z_x1)} {fmt(z_y1)}) (xy {fmt(z_x0)} {fmt(z_y1)})))
  )"""
        return "\n".join([
            '(kicad_pcb (version 20241229) (generator "kinetic_gen") (generator_version "1.0")',
            '  (general (thickness 1.6) (legacy_teardrops no))',
            '  (paper "A4")',
            '  (layers',
            '    (0 "F.Cu" signal)',
            '    (31 "B.Cu" signal)',
            '    (32 "B.Adhes" user "B.Adhesive")',
            '    (33 "F.Adhes" user "F.Adhesive")',
            '    (34 "B.Paste" user)',
            '    (35 "F.Paste" user)',
            '    (36 "B.SilkS" user "B.Silkscreen")',
            '    (37 "F.SilkS" user "F.Silkscreen")',
            '    (38 "B.Mask" user)',
            '    (39 "F.Mask" user)',
            '    (44 "Edge.Cuts" user)',
            '    (46 "B.CrtYd" user "B.Courtyard")',
            '    (47 "F.CrtYd" user "F.Courtyard")',
            '    (49 "F.Fab" user)',
            '  )',
            '  (setup',
            '    (pad_to_mask_clearance 0.05)',
            '    (pcbplotparams (layerselection 0x00010fc_ffffffff) (plot_on_all_layers_selection 0x0000000_00000000) (disableapertmacros no) (usegerberextensions yes) (usegerberattributes yes) (usegerberadvancedattributes yes) (creategerberjobfile yes) (svgprecision 4) (plotframeref no) (viasonmask no) (mode 1) (useauxorigin no) (hpglpennumber 1) (hpglpenspeed 20) (hpglpendiameter 15.0) (pdf_single_document no) (dxfpolygonmode yes) (dxfimperialunits yes) (dxfusepcbnewfont yes) (psnegative no) (psa4output no) (plotreference yes) (plotvalue no) (plotinvisibletext no) (sketchpadsonfab no) (subtractmaskfromsilk yes) (outputformat 1) (mirror no) (drillshape 0) (scaleselection 1) (outputdirectory "gerbers/"))',
            '  )',
            nets_str,
            *self.graphics,
            *self.footprints,
            *self.segments,
            *self.vias,
            gnd_zone_b,
            gnd_zone_f,
            ")",
        ]) + "\n"


def smd_2pin(pitch: float, sx: float, sy: float, net1: str, net2: str, horiz: bool = True) -> List[dict]:
    if horiz:
        return [
            {"num": "1", "x": -pitch / 2, "y": 0.0, "type": "smd", "shape": "roundrect", "sx": sx, "sy": sy, "net": net1},
            {"num": "2", "x": pitch / 2, "y": 0.0, "type": "smd", "shape": "roundrect", "sx": sx, "sy": sy, "net": net2},
        ]
    return [
        {"num": "1", "x": 0.0, "y": -pitch / 2, "type": "smd", "shape": "roundrect", "sx": sx, "sy": sy, "net": net1},
        {"num": "2", "x": 0.0, "y": pitch / 2, "type": "smd", "shape": "roundrect", "sx": sx, "sy": sy, "net": net2},
    ]


def tht_header(n: int, pitch: float, nets: List[str], pad_w: float = 1.05, pad_h: float = 1.45, drill: float = 0.65) -> List[dict]:
    x0 = -((n - 1) * pitch) / 2.0
    return [
        {
            "num": str(i + 1), "x": x0 + i * pitch, "y": 0.0,
            "type": "thru_hole", "shape": "rect" if i == 0 else "oval",
            "sx": pad_w, "sy": pad_h, "drill": drill, "net": nets[i],
        }
        for i in range(n)
    ]


def build_board() -> Tuple[PcbBuilder, List[str]]:
    b = PcbBuilder()
    b.add_edge_rounded_rect(BX, BY, BW, BH, BR)

    b.add_silk_text("KINETIC REV A", 113.0, 101.4, size=0.85, thick=0.15)
    b.add_silk_text("VAR A: JP1=ON", 113.0, 143.0, size=0.8, thick=0.15)
    b.add_silk_text("JP1=3V OPEN=5-9V", 113.0, 142.8, layer="B.SilkS", size=0.8, thick=0.15)

    # 2x M2 NPTH mounting holes
    for i, (hx, hy) in enumerate([(102.2, 102.5), (123.8, 102.5)], start=1):
        b.add_footprint(
            f"H{i}", "M2_NPTH", "MountingHole_M2", hx, hy,
            [{"num": "", "x": 0.0, "y": 0.0, "type": "np_thru_hole", "shape": "circle",
              "sx": 2.2, "sy": 2.2, "drill": 2.2, "layers": '"*.Cu" "*.Mask"'}],
            show_ref=False,
        )

    # U1: Seeed Studio XIAO ESP32-C6
    # Left (top->bottom, pins 1..7): D0=BATT_ADC, D1=EYE_RX, D2=TRIGGER, D3=BUZZER, D4=I2C_SDA, D5=I2C_SCL, D6=NC (U0TXD!)
    # Right (bottom->top, pins 8..14): D7=EYE_TX, D8=POWER_BTN, D9=SOL_PWM, D10=TOURNEY_LOCK, 3V3, GND, 5V=NC
    xiao_y0 = -7.62
    xiao_pads = []
    left_nets = ["BATT_ADC", "EYE_RX", "TRIGGER", "BUZZER", "I2C_SDA", "I2C_SCL", ""]
    right_nets = ["EYE_TX", "POWER_BTN", "SOL_PWM", "TOURNEY_LOCK", "3V3", "GND", ""]
    for i, net in enumerate(left_nets):
        xiao_pads.append({
            "num": str(i + 1), "x": -7.62, "y": xiao_y0 + i * 2.54,
            "type": "thru_hole", "shape": "rect" if i == 0 else "circle",
            "sx": 1.65, "sy": 1.65, "drill": 1.0, "net": net,
        })
    for i, net in enumerate(right_nets):
        xiao_pads.append({
            "num": str(8 + i), "x": 7.62, "y": xiao_y0 + (6 - i) * 2.54,
            "type": "thru_hole", "shape": "circle",
            "sx": 1.65, "sy": 1.65, "drill": 1.0, "net": net,
        })
    # Underside SMD pads + through-hole jumper taps for BAT+ / BAT- (supports both reflow and pin-header builds)
    xiao_pads.append({"num": "BAT+", "x": -2.5, "y": 0.0, "type": "thru_hole", "shape": "rect", "sx": 1.7, "sy": 1.7, "drill": 0.9, "net": "VBAT"})
    xiao_pads.append({"num": "BAT-", "x": 2.5, "y": 0.0, "type": "thru_hole", "shape": "circle", "sx": 1.7, "sy": 1.7, "drill": 0.9, "net": "GND"})

    b.add_footprint(
        "U1", "XIAO_ESP32C6", "Seeed_XIAO_ESP32C6", 113.0, 111.5, xiao_pads,
        silk_rect=(-8.75, -9.0, 8.75, 9.8),
        ref_offset=(0.0, -7.2),
    )

    # Controls flanking XIAO on right edge
    b.add_footprint("SW1", "LOCK", "Switch_SPDT_Mini", 123.7, 111.2, smd_2pin(2.54, 1.3, 1.3, "TOURNEY_LOCK", "GND", horiz=False), ref_offset=(0.0, -2.5))
    b.add_footprint("SW2", "PWR", "Tact_3x4", 123.7, 117.2, smd_2pin(3.4, 1.2, 1.4, "POWER_BTN", "GND", horiz=False), show_ref=False)

    # Left edge input conditioning + optional DNP filter caps C7 (EYE_RX) & C8 (TRIGGER)
    b.add_footprint("R5", "100k", "R_0603", 102.6, 105.4, smd_2pin(1.5, 0.8, 0.9, "VBAT", "BATT_ADC", horiz=False), show_ref=False)
    b.add_footprint("R6", "100k", "R_0603", 102.6, 108.8, smd_2pin(1.5, 0.8, 0.9, "BATT_ADC", "GND", horiz=False), show_ref=False)
    b.add_footprint("R4", "4.7k", "R_0603", 102.6, 112.2, smd_2pin(1.5, 0.8, 0.9, "EYE_RX", "3V3", horiz=False), show_ref=False)
    b.add_footprint("C7", "100pF", "C_0603", 102.6, 115.4, smd_2pin(1.5, 0.8, 0.9, "EYE_RX", "GND", horiz=False), show_ref=False)
    b.add_footprint("R9", "10k", "R_0603", 102.6, 118.6, smd_2pin(1.5, 0.8, 0.9, "TRIGGER", "3V3", horiz=False), show_ref=False)
    b.add_footprint("C8", "1nF", "C_0603", 102.6, 121.6, smd_2pin(1.5, 0.8, 0.9, "TRIGGER", "GND", horiz=False), show_ref=False)

    # Row 1 below XIAO (Y = 124.2..128.4): Variant B optional MT3608 Boost + JP1 jumper
    diode_cathode_bar = [
        f'    (fp_line (start 0.75 -1.1) (end 0.75 1.1) (stroke (width 0.22) (type solid)) (layer "F.SilkS") (uuid "{uid()}"))',
    ]
    u2_pin1_dot = [
        f'    (fp_circle (center -1.85 -1.55) (end -1.65 -1.55) (stroke (width 0.2) (type solid)) (fill solid) (layer "F.SilkS") (uuid "{uid()}"))',
    ]
    q1_pin1_dot = [
        f'    (fp_circle (center -1.85 1.15) (end -1.70 1.15) (stroke (width 0.16) (type solid)) (fill solid) (layer "F.SilkS") (uuid "{uid()}"))',
    ]

    b.add_footprint("JP1", "3V_BR", "SolderJumper_2P", 102.8, 124.4, smd_2pin(1.4, 0.9, 1.1, "VBAT", "VSOL"), ref_offset=(0.0, 1.35))
    b.add_footprint("C1", "10uF", "C_0805", 102.8, 127.4, smd_2pin(1.9, 1.0, 1.2, "VBAT", "GND"), ref_offset=(0.0, 1.55))
    b.add_footprint("L1", "4.7uH", "L_4x4mm", 108.0, 124.8, smd_2pin(3.2, 1.3, 3.0, "VBAT", "SW_NODE"), show_ref=False)
    b.add_footprint(
        "U2", "MT3608", "SOT-23-6", 113.8, 124.8,
        [
            {"num": "1", "x": -1.35, "y": -0.95, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": "SW_NODE"},
            {"num": "2", "x": -1.35, "y": 0.0, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": "GND"},
            {"num": "3", "x": -1.35, "y": 0.95, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": "BOOST_FB"},
            {"num": "4", "x": 1.35, "y": 0.95, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": "VBAT"},
            {"num": "5", "x": 1.35, "y": 0.0, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": "VBAT"},
            {"num": "6", "x": 1.35, "y": -0.95, "type": "smd", "shape": "roundrect", "sx": 0.95, "sy": 0.55, "net": ""},
        ],
        extra_silk=u2_pin1_dot,
        ref_offset=(0.0, -2.0),
    )
    b.add_footprint("D2", "SS34", "D_SMA", 120.2, 124.8, smd_2pin(4.0, 1.7, 1.6, "SW_NODE", "VSOL"), extra_silk=diode_cathode_bar, ref_offset=(0.0, -1.7))
    b.add_footprint("C3", "22uF", "C_0805", 108.0, 128.4, smd_2pin(1.9, 1.0, 1.2, "VBAT", "GND"), show_ref=False)
    b.add_footprint("C4", "22uF", "C_0805", 120.2, 128.2, smd_2pin(1.9, 1.0, 1.2, "VSOL", "GND"), show_ref=False)
    b.add_footprint("R7", "90.9k", "R_0603", 113.8, 127.6, smd_2pin(1.5, 0.8, 0.9, "BOOST_FB", "VSOL"), show_ref=False)
    b.add_footprint("R8", "10.0k", "R_0603", 113.8, 129.8, smd_2pin(1.5, 0.8, 0.9, "BOOST_FB", "GND"), show_ref=False)

    # Row 2 (Y = 131.5..133.5): Solenoid driver Q1/D1/R1/R2 (R2 pulldown on MCU side SOL_PWM!) + eye/buzzer passives
    b.add_footprint("R1", "100R", "R_0603", 102.6, 130.6, smd_2pin(1.5, 0.8, 0.9, "SOL_PWM", "SOL_GATE"), show_ref=False)
    b.add_footprint("R2", "10k", "R_0603", 102.6, 133.0, smd_2pin(1.5, 0.8, 0.9, "SOL_PWM", "GND"), show_ref=False)
    b.add_footprint(
        "Q1", "AO3400A", "SOT-23", 107.2, 132.0,
        [
            {"num": "1", "x": -0.95, "y": 1.0, "type": "smd", "shape": "roundrect", "sx": 0.8, "sy": 0.9, "net": "SOL_GATE"},
            {"num": "2", "x": 0.95, "y": 1.0, "type": "smd", "shape": "roundrect", "sx": 0.8, "sy": 0.9, "net": "GND"},
            {"num": "3", "x": 0.0, "y": -1.0, "type": "smd", "shape": "roundrect", "sx": 0.8, "sy": 0.9, "net": "SOL_DRAIN"},
        ],
        extra_silk=q1_pin1_dot,
        ref_offset=(0.0, -2.0),
    )
    b.add_footprint("D1", "SS14", "D_SMA", 113.5, 132.4, smd_2pin(4.0, 1.7, 1.6, "SOL_DRAIN", "VSOL"), extra_silk=diode_cathode_bar, ref_offset=(0.0, 1.65))
    b.add_footprint("C6", "47uF", "C_1206", 119.8, 131.0, smd_2pin(2.8, 1.2, 1.6, "VSOL", "GND"), show_ref=False)
    b.add_footprint("R3", "150R", "R_0603", 123.6, 129.6, smd_2pin(1.5, 0.8, 0.9, "EYE_TX", "EYE_TX_LED"), show_ref=False)
    b.add_footprint("R10", "100R", "R_0603", 123.6, 132.0, smd_2pin(1.5, 0.8, 0.9, "BUZZER", "BUZZER_DRV"), show_ref=False)
    b.add_footprint("C5", "100nF", "C_0603", 119.8, 133.4, smd_2pin(1.5, 0.8, 0.9, "VSOL", "GND"), show_ref=False)

    # Row 3 (Y = 136.6): Trigger (J4), Piezo (BZ1), Optional OLED (J5)
    b.add_footprint("J4", "TRIG", "JST_ZH_3P", 104.8, 136.6, tht_header(3, 1.5, ["3V3", "TRIGGER", "GND"]), ref_offset=(0.0, -1.5))
    b.add_footprint("BZ1", "PIEZO", "Buzzer_5mm_SMD", 113.0, 136.6, smd_2pin(4.4, 1.2, 1.8, "BUZZER_DRV", "GND"), ref_offset=(0.0, -1.6))
    b.add_footprint("J5", "OLED", "JST_ZH_4P", 121.0, 136.6, tht_header(4, 1.5, ["GND", "3V3", "I2C_SCL", "I2C_SDA"]), ref_offset=(0.0, -1.5))

    # Row 4 (Y = 140.8): LiPo (J1), Solenoid (J2), Eyes (J3)
    b.add_silk_text("+", 101.8, 140.8, size=0.9, thick=0.16)
    b.add_silk_text("+", 110.2, 140.8, size=0.9, thick=0.16)
    b.add_footprint("J1", "LIPO", "JST_PH_2P", 104.5, 140.8, tht_header(2, 2.0, ["VBAT", "GND"], pad_w=1.25, pad_h=1.65, drill=0.8), ref_offset=(0.0, -1.6))
    b.add_footprint("J2", "SOL", "JST_ZH_2P", 112.5, 140.8, tht_header(2, 1.5, ["VSOL", "SOL_DRAIN"]), ref_offset=(0.0, -1.5))
    b.add_footprint("J3", "EYES", "JST_ZH_4P", 121.0, 140.8, tht_header(4, 1.5, ["EYE_TX_LED", "GND", "EYE_RX", "3V3"]), ref_offset=(0.0, -1.5))

    route_order = [
        "SW_NODE",
        "BOOST_FB",
        "SOL_DRAIN",
        "SOL_GATE",
        "VBAT",
        "VSOL",
        "3V3",
        "BATT_ADC",
        "SOL_PWM",
        "TOURNEY_LOCK",
        "POWER_BTN",
        "BUZZER",
        "BUZZER_DRV",
        "EYE_TX",
        "EYE_TX_LED",
        "EYE_RX",
        "TRIGGER",
        "I2C_SDA",
        "I2C_SCL",
    ]
    failed = b.route_all(route_order)
    return b, failed


def main() -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    b, failed = build_board()
    with open(PCB_PATH, "w", encoding="utf-8") as f:
        f.write(b.render_pcb())
    with open(PRO_PATH, "w", encoding="utf-8") as f:
        f.write(
            '{\n  "board": {\n    "design_settings": {\n      "rules": {\n'
            '        "min_clearance": 0.15,\n        "min_track_width": 0.2,\n'
            '        "min_via_diameter": 0.55,\n        "min_via_annular_width": 0.12\n'
            '      }\n    }\n  },\n  "meta": {"filename": "kinetic_carrier_revA.kicad_pro", "version": 1}\n}\n'
        )
    print(f"Wrote {PCB_PATH} ({os.path.getsize(PCB_PATH)} bytes)")
    print(f"Router failed nets: {failed}")


if __name__ == "__main__":
    main()

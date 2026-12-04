"""decoration_design.json과 맵의 높이맵으로 식생·돌·소품 배치(placements.json)와 미리보기를 만듭니다. 표준 라이브러리만 씁니다.

사용: python make_decoration.py
같은 입력은 항상 같은 결과를 냅니다. placements.json은 직접 고치지 말고 설계 파일이나 이 스크립트를 고칩니다.
"""
import base64
import contextlib
import heapq
import io
import json
import math
import os
import random
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent))
import make_heightmap as terrain          # noqa: E402
import make_landscape_assets as assets    # noqa: E402
import apply_decoration as meshes         # noqa: E402

CONTENT = HERE.parents[2] / "Content"
HEIGHTMAP = CONTENT / "Textures" / "Landscape" / assets.HEIGHT
SPLAT = CONTENT / "Textures" / "Landscape" / assets.SPLAT
LAYOUT = json.loads((HERE.parent / "map_layout.json").read_text(encoding="utf-8"))
SIZE = 253
HALF = 126.0                                # 랜드스케이프 원점은 (-126, -126, 0), 1샘플 = 1m
REACH = 150.0                               # 바깥 장식이 놓일 수 있는 |x|, |y| 최댓값
LEVELS = (3.9, 7.8, 11.8)
WALK_STEP = math.tan(math.radians(40.0))
CAMERA_SLOPE = math.tan(math.radians(55.0))  # 내려보는 각. 카메라는 남쪽(+Y)에서 북쪽(-Y)을 봅니다.
HIDE_ALLOWED = 2.0                          # 장식 뒤로 가려져도 되는 보행 바닥의 깊이(m)
HIDE_ALLOWED_LANDMARK = 5.0
UNIT_MIDDLE = 1.0                           # 가림 판정에 쓰는 유닛 몸통 높이(m)
BASE_TREE_EDGE = 4.5                        # 본진의 큰 나무는 가장자리에서 이 거리 안에만 섭니다.
BASE_TREE_CLEAR = 15.0                      # 본진 중심에서 이 거리 안은 건물 자리로 비워 둡니다.
APPROACH_CLEAR = 24.0                       # 본진 출구를 내려온 앞쪽에서 이 거리까지는 길을 막거나 시야를 가리는 장식을 두지 않습니다.
WALL_SLOT = "CLIFF_WALL"
ROCK_SLOT = "CLIFF_ROCK"                    # Cliff 조각 사이의 빈틈을 메우는 바위
PLUG_WIDTH = 9                              # 이보다 좁은 경사로 옆 골은 바위로 막습니다(m).
PLUG_SPACING = 2.3
PLUG_HEAP = 2.0                             # 골의 낮은 쪽보다 이만큼까지 더 높게 바위를 쌓습니다(m).
TO_CAMERA = (0.0, 0.545, 0.839)            # 게임 카메라 쪽 방향(북쪽을 57도로 내려봄)
WALL_SCALE = (0.65, 1.2)                    # Cliff 조각은 세 축을 같은 배율로만 키웁니다.
WALL_LEVELS = (5.85, 9.8, 1.95)             # 절벽 윤곽을 따라가는 높이(층과 층의 가운데)


def image_to_world(pixel):
    return (pixel[0] / terrain.PIXELS_PER_METER - HALF, (pixel[1] + terrain.PAD) / terrain.PIXELS_PER_METER - HALF)


def pixel_to_world(pixel):
    """설계 파일의 그림 좌표(상하로 늘리기 전)를 월드 좌표로 바꿉니다."""
    return image_to_world(terrain.warp(LAYOUT, pixel))


def read_heights(path):
    data = path.read_bytes()
    if len(data) != 148 + SIZE * SIZE * 4 or data[:4] != b"DDS ":
        raise SystemExit(f"예상한 {SIZE}x{SIZE} R32_FLOAT DDS가 아닙니다: {path}")
    values = struct.unpack_from(f"<{SIZE * SIZE}f", data, 148)
    return [list(values[r * SIZE:(r + 1) * SIZE]) for r in range(SIZE)]


def read_png_rgba(path):
    data = path.read_bytes()
    position, idat, header = 8, b"", None
    while position < len(data):
        length = struct.unpack_from(">I", data, position)[0]
        kind = data[position + 4:position + 8]
        body = data[position + 8:position + 8 + length]
        header = struct.unpack(">IIBBBBB", body) if kind == b"IHDR" else header
        idat += body if kind == b"IDAT" else b""
        position += length + 12
    width, height, depth, color = header[:4]
    if depth != 8 or color != 6:
        raise SystemExit(f"8비트 RGBA PNG가 아닙니다: {path}")
    raw, stride, previous, rows = zlib.decompress(idat), width * 4, bytearray(width * 4), []
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = previous[i]
            c = previous[i - 4] if i >= 4 else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + b) & 255
            elif kind == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        previous = line
        rows.append(line)
    return rows


def distance_to(sources):
    """sources(참인 샘플)까지의 8방향 거리(m)입니다."""
    distance = [[math.inf] * SIZE for _ in range(SIZE)]
    queue = []
    for r in range(SIZE):
        for c in range(SIZE):
            if sources[r][c]:
                distance[r][c] = 0.0
                queue.append((0.0, c, r))
    heapq.heapify(queue)
    while queue:
        d, c, r = heapq.heappop(queue)
        if d > distance[r][c]:
            continue
        for dc, dr, cost in ((1, 0, 1), (-1, 0, 1), (0, 1, 1), (0, -1, 1), (1, 1, 1.414), (1, -1, 1.414), (-1, 1, 1.414), (-1, -1, 1.414)):
            x, y = c + dc, r + dr
            if 0 <= x < SIZE and 0 <= y < SIZE and d + cost < distance[y][x]:
                distance[y][x] = d + cost
                heapq.heappush(queue, (d + cost, x, y))
    return distance


class Land:
    def __init__(self, layout):
        self.h = read_heights(HEIGHTMAP)
        h = self.h
        neighbors = lambda c, r: ((x, y) for x, y in ((c + 1, r), (c - 1, r), (c, r + 1), (c, r - 1)) if 0 <= x < SIZE and 0 <= y < SIZE)
        self.void = [[h[r][c] < 0.5 for c in range(SIZE)] for r in range(SIZE)]
        self.steep = [[not self.void[r][c] and any(abs(h[y][x] - h[r][c]) > WALK_STEP for x, y in neighbors(c, r)) for c in range(SIZE)] for r in range(SIZE)]
        self.base_outlines = [[pixel_to_world(p) for p in base["outline"]] for base in layout["bases"].values()]
        self.base_centers = [pixel_to_world(base["center"]) for base in layout["bases"].values()]
        self.walk = [[False] * SIZE for _ in range(SIZE)]
        pending = [self.cell(*p) for p in self.base_centers]
        for c, r in pending:
            self.walk[r][c] = True
        while pending:
            c, r = pending.pop()
            for x, y in neighbors(c, r):
                if not self.walk[y][x] and not self.void[y][x] and not self.steep[y][x] and abs(h[y][x] - h[r][c]) <= WALK_STEP:
                    self.walk[y][x] = True
                    pending.append((x, y))
        self.ramp = [[self.walk[r][c] and min(abs(h[r][c] - level) for level in LEVELS) > 0.45 for c in range(SIZE)] for r in range(SIZE)]
        self.base = [[self.walk[r][c] and any(terrain.inside((c - HALF, r - HALF), o) for o in self.base_outlines) for c in range(SIZE)] for r in range(SIZE)]
        self.to_edge = distance_to([[not self.walk[r][c] for c in range(SIZE)] for r in range(SIZE)])
        self.to_walk = distance_to(self.walk)
        self.to_land = distance_to([[not v for v in row] for row in self.void])
        self.to_ramp = distance_to(self.ramp)
        self.splat = read_png_rgba(SPLAT) if SPLAT.exists() else None
        with contextlib.redirect_stdout(io.StringIO()):
            grid, ramps = terrain.build(layout, set(layout.get("skippedRamps", [])))
        self.trail = assets.trail_distance(grid)     # 경사로를 잇는 흐린 길까지의 거리
        self.ramp_lines = [(name, image_to_world(a), image_to_world(b)) for name, a, b in ramps]
        widths = {e["name"]: e.get("width", terrain.EXIT_WIDTH) for e in layout["baseExits"]}
        self.approaches = []                    # 본진 출구마다 (내리막 아랫끝, 진행 방향, 반너비)
        for name, a, b in self.ramp_lines:
            if name in widths:
                length = math.dist(a, b)
                self.approaches.append((b, ((b[0] - a[0]) / length, (b[1] - a[1]) / length), widths[name] / 2))

    def in_approach(self, x, y, radius=0.0):
        for (bx, by), (dx, dy), half in self.approaches:
            along, across = (x - bx) * dx + (y - by) * dy, (y - by) * dx - (x - bx) * dy
            if -2.0 <= along <= APPROACH_CLEAR + radius and abs(across) <= half + 2.0 + radius:
                return True
        return False

    def on_trail(self, x, y, reach):
        c, r = self.cell(x, y)
        return self.trail[r * SIZE + c] < reach

    @staticmethod
    def cell(x, y):
        return max(0, min(SIZE - 1, round(x + HALF))), max(0, min(SIZE - 1, round(y + HALF)))

    @staticmethod
    def on_map(x, y):
        return abs(x) <= HALF and abs(y) <= HALF

    def at(self, grid, x, y):
        c, r = self.cell(x, y)
        return grid[r][c]

    def height(self, x, y):
        if not self.on_map(x, y):
            return 0.0
        u, v = x + HALF, y + HALF
        c, r = min(int(u), SIZE - 2), min(int(v), SIZE - 2)
        a, b = u - c, v - r
        top = self.h[r][c] * (1 - a) + self.h[r][c + 1] * a
        bottom = self.h[r + 1][c] * (1 - a) + self.h[r + 1][c + 1] * a
        return top * (1 - b) + bottom * b

    def is_walk(self, x, y):
        return self.on_map(x, y) and self.at(self.walk, x, y)

    def is_void(self, x, y):
        return not self.on_map(x, y) or self.at(self.void, x, y)

    def land_distance(self, x, y):
        """바깥 바닥에서 지형까지의 거리입니다. 랜드스케이프 밖으로 나간 길이를 더합니다."""
        over = math.hypot(max(0.0, abs(x) - HALF), max(0.0, abs(y) - HALF))
        return self.at(self.to_land, x, y) + over

    def around(self, x, y, radius):
        values = [self.height(x + radius * math.cos(a), y + radius * math.sin(a)) for a in (i * math.pi / 4 for i in range(8))]
        return values + [self.height(x, y)]

    def hidden_depth(self, x, y, top, radius):
        """카메라에서 볼 때 이 장식이 가리는 보행 바닥이 장식 북쪽으로 얼마나 깊은지 구합니다."""
        deepest = 0.0
        for k in range(1, 40):
            for dx in (-0.7 * radius, 0.0, 0.7 * radius):
                gx, gy = x + dx, y - k
                if k > radius and self.is_walk(gx, gy) and top - (self.height(gx, gy) + UNIT_MIDDLE) > (k - 0.3 * radius) * CAMERA_SLOPE:
                    deepest = max(deepest, k - radius)
        return deepest


class Scatter:
    def __init__(self, land, design):
        self.land, self.slots = land, design["slots"]
        self.items, self.buckets, self.dropped = [], {}, {}

    def near(self, x, y, reach):
        span = int(reach // 8) + 2
        for i in range(int(x // 8) - span, int(x // 8) + span + 1):
            for j in range(int(y // 8) - span, int(y // 8) + span + 1):
                yield from self.buckets.get((i, j), ())

    def free(self, x, y, spacing, slots=None):
        """같은 종류(slots) 장식과 spacing 이상 떨어졌는지 확인합니다."""
        return all(math.hypot(x - o["x"], y - o["y"]) >= spacing for o in self.near(x, y, spacing) if slots is None or o["slot"] in slots)

    def clear_of(self, x, y, radius, groups):
        """지정한 묶음의 장식 바닥 면적과 겹치지 않는지 확인합니다."""
        return all(math.hypot(x - o["x"], y - o["y"]) >= radius + o["r"] * 0.8 for o in self.near(x, y, radius + 15) if self.slots[o["slot"]]["group"] in groups)

    def add(self, slot, x, y, z, height, radius, rng, zone, block=False, yaw=None, keep=False):
        spec = self.slots[slot]
        if (block or slot == "REED_TALL") and self.land.in_approach(x, y, spec.get("trunk", radius) if block else radius * 0.5):
            self.dropped[slot] = self.dropped.get(slot, 0) + 1
            return None
        if height > 2.5:
            allowed = hide_allowed(spec)
            while self.land.hidden_depth(x, y, z + height, radius) > allowed:
                height -= 0.25
                if height < spec["height"][0] * spec.get("minScale", 0.6) and not keep:
                    self.dropped[slot] = self.dropped.get(slot, 0) + 1
                    return None
                if height <= 1.5:
                    break
            radius = min(radius, max(spec["radius"][0] * 0.6, radius * min(1.0, height / spec["height"][0])))
        item = {"id": f"D{len(self.items) + 1:05d}", "slot": slot, "variant": rng.randrange(spec["variants"]),
                "x": round(x, 2), "y": round(y, 2), "z": round(z, 2), "h": round(height, 2), "r": round(radius, 2),
                "yaw": round(rng.uniform(0, 360) if yaw is None else yaw % 360, 1), "block": block, "zone": zone}
        if block and "trunk" in spec:
            item["trunk"] = spec["trunk"]       # 잎이 아니라 줄기만 길을 막는 나무
        self.items.append(item)
        self.buckets.setdefault((int(x // 8), int(y // 8)), []).append(item)
        return item

    def sized(self, slot, rng, limit_radius=math.inf):
        spec = self.slots[slot]
        t = rng.random()
        height = spec["height"][0] + (spec["height"][1] - spec["height"][0]) * t
        radius = spec["radius"][0] + (spec["radius"][1] - spec["radius"][0]) * max(0.0, min(1.0, t + rng.uniform(-0.2, 0.2)))
        return height, min(radius, limit_radius)


def candidates(rng, accept, reach=HALF, step=1.0):
    """accept(x, y)를 만족하는 지점을 섞어서 돌려줍니다. 격자에 흔들림을 줘서 줄무늬를 없앱니다."""
    count = int(reach * 2 / step)
    points = []
    for j in range(count + 1):
        for i in range(count + 1):
            x = -reach + i * step + rng.uniform(-0.45, 0.45) * step
            y = -reach + j * step + rng.uniform(-0.45, 0.45) * step
            if accept(x, y):
                points.append((x, y))
    rng.shuffle(points)
    return points


def clumps(x, y, seed):
    return assets.patches(x + 300 + seed * 17, y + 300 + seed * 29)


def hide_allowed(spec):
    return spec.get("hideAllowed", HIDE_ALLOWED_LANDMARK if spec["group"] in ("landmark", "obstacle") else HIDE_ALLOWED)


def splat_at(land, x, y, channel):
    """0=풀, 1=흙, 2=바위, 3=모래"""
    if not land.splat:
        return 0.5
    c, r = land.cell(x, y)
    return land.splat[r][c * 4 + channel] / 255


def base_distance(land, x, y):
    return min(math.hypot(x - c[0], y - c[1]) for c in land.base_centers)


def base_tree_spot(land, x, y):
    return land.at(land.to_edge, x, y) <= BASE_TREE_EDGE and base_distance(land, x, y) >= BASE_TREE_CLEAR


def reserved_distance(spots, x, y):
    return min(math.hypot(x - s[0], y - s[1]) for s in spots)


def snap_to_cliff(land, x, y):
    """손으로 찍은 좌표를 가장 가까운 절벽 면으로 옮깁니다."""
    cx, cy = land.cell(x, y)
    found = min((math.hypot(c - cx, r - cy), c, r) for r in range(max(0, cy - 14), min(SIZE, cy + 15)) for c in range(max(0, cx - 14), min(SIZE, cx + 15))
                if land.steep[r][c] and land.to_ramp[r][c] >= 3.0)
    return found[1] - HALF, found[2] - HALF


def place_landmarks(sc, design):
    land, rng = sc.land, random.Random("landmarks")
    for mark in design["landmarks"]:
        x, y = pixel_to_world(mark["pixel"])
        spec = sc.slots[mark["slot"]]
        height, radius = sc.sized(mark["slot"], rng)
        ring = [(x + radius * 0.7 * math.cos(i * math.pi / 6), y + radius * 0.7 * math.sin(i * math.pi / 6)) for i in range(12)]
        block = spec["group"] == "landmark" and sum(land.is_walk(*p) for p in ring + [(x, y)]) / 13 > 0.35
        if mark["slot"] == "RUIN_BACKDROP":
            z = 0.0
        elif mark["slot"] == "CLIFF_SPIRE":
            x, y = snap_to_cliff(land, x, y)
            z = land.height(x, y) - 0.6
        elif land.is_walk(x, y):
            z = land.height(x, y) - 0.15
        else:                                       # 절벽에 걸친 무더기는 아랫단에서 윗단 위까지 올라오게 합니다.
            bottom, top, _ = face(land, x, y)
            z, height = bottom - 0.3, max(height, top - bottom + 1.0)
        sc.add(mark["slot"], x, y, z, height, radius, rng, f"landmark:{mark['id']}", block=block, keep=True)


def place_reeds(sc, design):
    land, rng, reeds = sc.land, random.Random("reeds"), design["reedStrips"]
    width = reeds["width"]
    for strip in reeds["strips"]:
        points = [pixel_to_world(p) for p in strip["pixels"]]
        for a, b in zip(points, points[1:]):
            length = math.dist(a, b)
            along_unit = ((b[0] - a[0]) / length, (b[1] - a[1]) / length)
            normal = (-along_unit[1], along_unit[0])
            at = lambda along, across: (a[0] + along_unit[0] * along + normal[0] * across, a[1] + along_unit[1] * along + normal[1] * across)
            for step in range(int(length / 0.8) + 1):
                for lane in range(5):
                    across = (lane - 2) * width / 5 + rng.uniform(-0.4, 0.4)
                    x, y = at(step * 0.8 + rng.uniform(-0.35, 0.35), across)
                    # 비탈을 지나는 띠는 걸을 수 없는 곳에도 심고, 절벽 면에는 드문드문 끼워 넣습니다.
                    soil = land.on_map(x, y) and not land.at(land.void, x, y) and (not land.at(land.steep, x, y) or rng.random() < 0.45)
                    if soil and sc.free(x, y, 0.8, {"REED_TALL"}):
                        height, radius = sc.sized("REED_TALL", rng)
                        height *= 1.1 - 0.35 * min(1.0, abs(across) / (width / 2))      # 띠 가운데가 높습니다.
                        item = sc.add("REED_TALL", x, y, land.height(x, y) - 0.05, height, radius, rng, f"reed:{strip['id']}", block=reeds["blocking"])
                        if item:
                            green = splat_at(land, x, y, 0) > 0.45
                            item["variant"] = rng.choice((1, 1, 2) if green else (0, 0, 2))
            for step in range(int(length / 0.7) + 1):
                for side in (-1, 1):
                    x, y = at(step * 0.7 + rng.uniform(-0.4, 0.4), side * (width / 2 + rng.uniform(-0.2, 1.4)))
                    slot = "GRASS_TUFT" if splat_at(land, x, y, 0) > 0.35 else "DRY_GRASS"
                    if land.is_walk(x, y) and sc.free(x, y, 0.8, {"REED_TALL", "GRASS_TUFT", "DRY_GRASS"}) and rng.random() < 0.7:
                        height, radius = sc.sized(slot, rng)
                        sc.add(slot, x, y, land.height(x, y) - 0.05, height * 1.25, radius * 1.15, rng, f"reed:{strip['id']}")


def place_obstacles(sc, spots, reserve, count=14):
    land, rng = sc.land, random.Random("obstacles")
    accept = lambda x, y: (land.is_walk(x, y) and not land.on_trail(x, y, 4.5) and not land.at(land.base, x, y) and land.at(land.to_edge, x, y) >= 11.0
                           and land.at(land.to_ramp, x, y) >= 10.0 and reserved_distance(spots, x, y) >= reserve + 4.0)
    placed = 0
    for x, y in candidates(rng, accept, step=2.0):
        height, radius = sc.sized("BOULDER_OBSTACLE", rng)
        if land.at(land.to_edge, x, y) - radius < 10.0 or not sc.free(x, y, 24.0, {"BOULDER_OBSTACLE", "ROCK_PILE", "LANDMARK_TREE"}) or not sc.free(x, y, 6.0, {"REED_TALL"}):
            continue
        if sc.add("BOULDER_OBSTACLE", x, y, land.height(x, y) - 0.2, height, radius, rng, "open-field", block=True):
            placed += 1
        if placed == count:
            break


def face(land, x, y):
    """절벽 면의 아래 높이, 위 높이, 내리막 방향(도)을 구합니다."""
    values = [land.height(x + dx, y + dy) for dx in (-3, -1.5, 0, 1.5, 3) for dy in (-3, -1.5, 0, 1.5, 3)]
    gx = land.height(x + 1.5, y) - land.height(x - 1.5, y)
    gy = land.height(x, y + 1.5) - land.height(x, y - 1.5)
    return min(values), max(values), math.degrees(math.atan2(-gy, -gx))


def contour(land, level):
    """높이가 level을 지나는 격자 변 위의 점들입니다."""
    h = land.h
    for r in range(SIZE):
        for c in range(SIZE):
            for dc, dr in ((1, 0), (0, 1)):
                x, y = c + dc, r + dr
                if x < SIZE and y < SIZE and (h[r][c] - level) * (h[y][x] - level) < 0:
                    t = (level - h[r][c]) / (h[y][x] - h[r][c])
                    yield c + dc * t - HALF, r + dr * t - HALF


def downhill_at(land, x, y):
    gx = sum(land.height(x + 2, y + k) - land.height(x - 2, y + k) for k in (-1, 0, 1))
    gy = sum(land.height(x + k, y + 2) - land.height(x + k, y - 2) for k in (-1, 0, 1))
    size = math.hypot(gx, gy)
    return (-gx / size, -gy / size) if size > 0.5 else None


def wall_profile(land, x, y, down):
    """절벽 위 한 점의 (아랫단 높이, 윗단 높이)입니다."""
    top = max(land.height(x - down[0] * t, y - down[1] * t) for t in (1.2, 1.8, 2.4))
    bottom = min(land.height(x + down[0] * t, y + down[1] * t) for t in (1.2, 1.8, 2.4))
    return bottom, top


def fit_wall(land, x, y, down, length, level):
    """길이 length의 곧은 조각이 절벽을 따라 놓이는지 확인하고 (아랫단, 윗단, 앞이 경사로인지)를 돌려줍니다."""
    bottoms, tops, ramp = [], [], False
    for fraction in (-0.38, -0.2, 0.0, 0.2, 0.38):
        qx, qy = x - down[1] * length * fraction, y + down[0] * length * fraction
        if not (land.height(qx + down[0] * 2.1, qy + down[1] * 2.1) < level < land.height(qx - down[0] * 2.1, qy - down[1] * 2.1)):
            return None
        bottom, top = wall_profile(land, qx, qy, down)
        bottoms.append(bottom)
        tops.append(top)
        fx, fy = qx + down[0] * 1.5, qy + down[1] * 1.5
        ramp = ramp or (land.on_map(fx, fy) and land.at(land.ramp, fx, fy))
    if max(tops) - min(tops) > 1.5 or max(bottoms) - min(bottoms) > 1.5 or min(tops) - max(bottoms) < 1.2:
        return None
    return min(bottoms), min(tops), ramp


def face_reach(land, x, y, down, level):
    """(x, y)에서 내리막 쪽으로 지형 면이 높이 level 아래로 내려가는 지점까지의 거리입니다."""
    return next((k * 0.2 for k in range(-15, 16) if land.height(x + down[0] * k * 0.2, y + down[1] * k * 0.2) < level), 3.0)


def wall_shift(land, x, y, down, length, bottom, top, scale):
    """조각 앞면이 지형 비탈보다 앞에 오도록 내리막 쪽으로 밀 거리입니다.

    규격 메시는 아래가 앞으로, 위가 뒤로 1m 누워 있습니다(균일 배율 scale).
    """
    needed = []
    for along in (-0.3, 0.0, 0.3):
        qx, qy = x - down[1] * length * along, y + down[0] * length * along
        for fraction in (0.25, 0.5, 0.78):
            reach = face_reach(land, qx, qy, down, bottom + (top - bottom) * fraction)
            needed.append(reach - (0.5 - fraction) * scale + 0.28 * scale)
    needed.sort()
    return needed[len(needed) * 2 // 3]


def covering(sc, x, y, down, level, slots=(WALL_SLOT, ROCK_SLOT)):
    """절벽 면의 한 점(x, y, 높이 level)이 이미 놓인 Cliff 조각이나 바위에 가려지는지 확인합니다."""
    for o in sc.near(x, y, 10.0):
        if o["slot"] not in slots or o["dir"][0] * down[0] + o["dir"][1] * down[1] < 0.4:
            continue
        dx, dy = x - o["x"], y - o["y"]
        along, across = dy * o["dir"][0] - dx * o["dir"][1], dx * o["dir"][0] + dy * o["dir"][1]
        rise = (level - o["z"]) / o["tall"]
        wide, front = ((o["r"] * 0.82, o["front"] + (0.5 - rise) * o["scale"][1]) if o["slot"] == WALL_SLOT
                       else (o["r"] * (0.95 - 0.5 * abs(rise - 0.45)), o["front"] * (1 - 1.6 * (rise - 0.45) ** 2)))
        if abs(along) < wide and (0.14 if o["slot"] == WALL_SLOT else 0.06) < rise < 0.95 and -2.6 < across < front:     # Cliff 밑단은 들쭉날쭉합니다.
            return True
    return False


def add_face_item(sc, slot, variant, x, y, z, tall, half, front, down, yaw, scale, zone):
    item = {"id": f"D{len(sc.items) + 1:05d}", "slot": slot, "variant": variant, "x": round(x, 2), "y": round(y, 2), "z": round(z, 2),
            "h": round(tall, 2), "r": round(half, 2), "yaw": round(yaw % 360, 1), "block": False, "zone": zone,
            "dir": [round(down[0], 3), round(down[1], 3)], "tall": round(tall, 2), "front": round(front, 2), "scale": [round(v, 3) for v in scale]}
    sc.items.append(item)
    sc.buckets.setdefault((int(x // 8), int(y // 8)), []).append(item)
    return item


def face_points(land, levels):
    """지형 절벽 면 위의 점 (x, y, 높이, 내리막 방향, 아랫단, 윗단)들입니다."""
    for level in levels:
        for x, y in contour(land, level):
            if not (land.at(land.steep, x, y) or land.at(land.void, x, y)):
                continue
            down = downhill_at(land, x, y)
            if not down:
                continue
            bottom, top = wall_profile(land, x, y, down)
            if top - bottom >= 1.8 and bottom + 0.25 < level < top - 0.25:
                yield x, y, level, down, bottom, top


def place_walls(sc):
    """지형의 절벽 윤곽을 따라 Cliff 조각을 같은 비율로만 키워 박아 넣습니다. 높이가 모자라거나 휜 곳의 빈틈은 바위로 메웁니다."""
    land, rng = sc.land, random.Random("walls")
    points = list(face_points(land, WALL_LEVELS))
    rng.shuffle(points)
    for shrink in (1.0, 0.76):
        for x, y, level, down, bottom, top in points:
            if top - bottom < 2.4 or down[1] < -0.1:        # 북쪽을 보는 면은 한 겹짜리 Cliff의 뒷면이 보여 속이 비어 보이므로 바위로 쌓습니다.
                continue
            scale = max(WALL_SCALE[0], min(WALL_SCALE[1], (top - bottom + 1.0) / 5.0)) * shrink * rng.uniform(0.96, 1.04)
            if scale < WALL_SCALE[0] * 0.95 or abs(level - (bottom + 2.4 * scale)) > 2.3 or covering(sc, x, y, down, level, (WALL_SLOT,)):
                continue
            length = 8.0 * scale
            fitted = fit_wall(land, x, y, down, length, level)
            if not fitted:
                continue
            low, high, ramp = fitted
            z, tall = low - 0.6 * scale, 5.0 * scale
            if any(abs(o["z"] - z) < 2.0 and o["dir"][0] * down[0] + o["dir"][1] * down[1] > 0.5 and math.dist((x, y), (o["x"], o["y"])) < 0.3 * (length + 2 * o["r"])
                   for o in sc.near(x, y, 12.0) if o["slot"] == WALL_SLOT):
                continue
            shift = max(-0.4, min(0.6 if ramp else 1.9, wall_shift(land, x, y, down, length, low, min(high, z + tall), scale))) + rng.uniform(-0.1, 0.1)
            px, py = x + down[0] * shift, y + down[1] * shift
            fronts = ((px - down[1] * length * k + down[0] * 0.9 * scale, py + down[0] * length * k + down[1] * 0.9 * scale) for k in (-0.35, -0.18, 0.0, 0.18, 0.35))
            if any(land.is_walk(*p) and land.at(land.ramp, *p) and land.at(land.to_edge, *p) > 1.0 for p in fronts):
                continue                                          # 경사로 위로 튀어나오는 자리는 바위에게 맡깁니다.
            variant = rng.choice((0, 0, 1, 1, 3, 3, 2))
            yaw = math.degrees(math.atan2(-down[0], down[1])) + rng.uniform(-4, 4)
            add_face_item(sc, WALL_SLOT, variant, px, py, z, tall, length / 2, 0.2 * scale, down, yaw, (scale, scale, scale), "cliff-face")
    place_wall_rocks(sc)


def place_wall_rocks(sc):
    """Cliff 조각이 덮지 못한 절벽 면을 원래 쓰던 바위로 메웁니다. 바위는 거의 같은 비율로만 키웁니다."""
    land, rng = sc.land, random.Random("wall-rocks")
    shapes = []
    for entry in sc.slots[ROCK_SLOT]["meshes"]:
        low, high = meshes.mesh_bounds(entry)
        shapes.append(((high[0] - low[0]) / 2, high[2] - low[2], (high[1] - low[1]) / 2, low[2]))
    faces = list(face_points(land, [0.7 + 0.85 * k for k in range(13)]))
    rng.shuffle(faces)
    faces.sort(key=lambda f: int(f[2] / 1.7))                     # 아래부터 쌓아 올립니다.
    for x, y, level, down, bottom, top in faces:
        if covering(sc, x, y, down, level) or (down[1] < -0.55 and level < top - 3.2):      # 북쪽 면의 아랫부분은 게임 화면에 보이지 않습니다.
            continue
        variant = rng.choice((0, 0, 0, 1, 1, 1, 2, 2, 3, 4) if top - bottom > 3.0 else (1, 2, 2, 3, 4))
        half_x, height, half_y, floor = shapes[variant]
        size, lift = rng.uniform(1.35, 2.15), rng.uniform(1.0, 1.28)
        size = min(size, (top - bottom + 0.9) / (height * lift))
        px, py = x, y
        for _ in range(4):
            tall = height * size * lift
            z = min(max(level - tall * rng.uniform(0.4, 0.55), bottom - 0.45), top + 0.55 - tall)
            reach = max(-1.5, min(2.2, face_reach(land, x, y, down, z + tall * 0.45)))
            px, py = x + down[0] * (reach - 0.45 * half_y * size), y + down[1] * (reach - 0.45 * half_y * size)
            radius = max(half_x, half_y) * size
            room = min(land.at(land.to_walk, px, py) + 1.3, max(land.at(land.to_ramp, px, py) - 0.4, 0.0)) if land.on_map(px, py) else radius
            if radius <= room + 0.15:
                break
            size *= max(0.6, room / radius)
        if size < 0.7 or radius > room + 0.35:
            continue
        yaw = math.degrees(math.atan2(-down[0], down[1])) + rng.uniform(-14, 14) + rng.choice((0, 180))
        scale = (size, size, size * lift)
        item = add_face_item(sc, ROCK_SLOT, variant, px, py, z - floor * size * lift, tall, half_x * size, half_y * size * 0.8, down, yaw, scale, "cliff-fill")
        if not covering(sc, x, y, down, level, (ROCK_SLOT,)) and tall < 1.2:
            sc.items.remove(item)
            sc.buckets[(int(item["x"] // 8), int(item["y"] // 8))].remove(item)
    checks = [f for f in face_points(land, [0.7 + 0.85 * k for k in range(13)]) if not (f[3][1] < -0.55 and f[2] < f[5] - 3.2)]
    walls = sum(covering(sc, x, y, down, level, (WALL_SLOT,)) for x, y, level, down, _, _ in checks)
    both = sum(covering(sc, x, y, down, level) for x, y, level, down, _, _ in checks)
    print(f"절벽 면 점 {len(checks)}개: Cliff 조각이 덮은 비율 {100 * walls / len(checks):.1f}%, 바위까지 {100 * both / len(checks):.1f}%")


def gap_cells(land):
    """틀어막을 틈의 샘플과 그 둘레 높이 {(열, 행): 높이}입니다. 경사로 옆의 좁은 골과, 땅에 갇힌 바깥 구멍을 찾습니다."""
    h = land.h

    def side(c, r, dx, dy):
        for k in range(1, PLUG_WIDTH - 1):
            x, y = round(c + dx * k), round(r + dy * k)
            if 0 <= x < SIZE and 0 <= y < SIZE and h[y][x] > h[r][c] + 1.5:
                return k, max(h[min(SIZE - 1, max(0, round(r + dy * j)))][min(SIZE - 1, max(0, round(c + dx * j)))] for j in (k, k + 1))
        return None

    slits = {}
    for r in range(SIZE):
        for c in range(SIZE):
            if land.walk[r][c] or land.to_ramp[r][c] > 7:
                continue
            found = []
            for a in range(8):
                dx, dy = math.cos(a * math.pi / 8), math.sin(a * math.pi / 8)
                p, q = side(c, r, dx, dy), side(c, r, -dx, -dy)
                if p and q and p[0] + q[0] <= PLUG_WIDTH:
                    found.append((p[0] + q[0], min(max(p[1], q[1]), min(p[1], q[1]) + PLUG_HEAP)))
            if found:
                slits[(c, r)] = min(found)[1]

    def pieces(cells, steps):
        left = set(cells)
        while left:
            group = [left.pop()]
            for c, r in group:
                for dx, dy in steps:
                    if (c + dx, r + dy) in left:
                        left.remove((c + dx, r + dy))
                        group.append((c + dx, r + dy))
            yield group

    around = [(dx, dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy]
    gaps = {cell: slits[cell] for group in pieces(slits, around) if len(group) >= 8 for cell in group}
    for group in pieces([(c, r) for r in range(SIZE) for c in range(SIZE) if land.void[r][c]], ((1, 0), (-1, 0), (0, 1), (0, -1))):
        if len(group) <= 600 and not any(c in (0, SIZE - 1) or r in (0, SIZE - 1) for c, r in group):
            for cell in group:
                gaps[cell] = max(gaps.get(cell, 0.0), LEVELS[0])
    return gaps


class Cover:
    """놓인 Cliff 조각과 바위를 위에서 봤을 때의 높이입니다. 한 겹짜리 Cliff 조각은 카메라 쪽을 향한 면만 칩니다."""
    CELL = 0.35

    def __init__(self, sc):
        self.slots, self.top, self.meshes = sc.slots, {}, {}
        for item in sc.items:
            if "scale" in item:
                self.add(item)

    def mesh(self, slot, variant):
        entry = self.slots[slot]["meshes"][variant]
        if entry not in self.meshes:
            payload = meshes.read_asset(meshes.CONTENT / entry)[3]
            count = struct.unpack_from("<I", payload, 0)[0]
            points = struct.unpack_from(f"<{count * 3}f", payload, 4)
            normals = struct.unpack_from(f"<{count * 3}f", payload, 8 + count * 12)
            self.meshes[entry] = [(points[i * 3:i * 3 + 3], normals[i * 3:i * 3 + 3]) for i in range(count)]
        return self.meshes[entry]

    def add(self, item):
        yaw = math.radians(item["yaw"])
        cos, sin = math.cos(yaw), math.sin(yaw)
        sx, sy, sz = item["scale"]
        shell = item["slot"] == WALL_SLOT
        for (px, py, pz), (nx, ny, nz) in self.mesh(item["slot"], item["variant"]):
            if shell and (nx * sin / sx + ny * cos / sy) * TO_CAMERA[1] + nz / sz * TO_CAMERA[2] <= 0.05:
                continue
            key = (int((item["x"] + px * sx * cos - py * sy * sin) // self.CELL), int((item["y"] + px * sx * sin + py * sy * cos) // self.CELL))
            self.top[key] = max(self.top.get(key, -99.0), item["z"] + pz * sz)

    def height(self, x, y):
        i, j = int(x // self.CELL), int(y // self.CELL)
        return max(self.top.get((i + a, j + b), -99.0) for a in (-1, 0, 1) for b in (-1, 0, 1))


def add_cap_rock(sc, cover, x, y, peak, size, lift, variant, yaw, down, zone, inner, rise, allowed):
    """윗면이 peak에 닿는 바위를 놓습니다. 걷는 바닥 가장자리에서 inner보다 안쪽에 rise 넘게 솟는 면이 많으면 줄입니다."""
    land = sc.land
    cloud = cover.mesh(ROCK_SLOT, variant)
    cloud = cloud[::max(1, len(cloud) // 160)]
    low = min(p[2] for p, _ in cloud)
    unit = max(p[2] for p, _ in cloud) - low
    half = max(p[0] for p, _ in cloud)
    cos, sin = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for _ in range(6):
        z = peak - (unit + low) * size * lift
        over = 0
        for (px, py, pz), _n in cloud:
            wx, wy = x + (px * cos - py * sin) * size, y + (px * sin + py * cos) * size
            over += land.is_walk(wx, wy) and land.at(land.to_edge, wx, wy) > inner and z + pz * size * lift > land.height(wx, wy) + rise
        held = cover.height(x, y) > z + 0.1 or any(z + pz * size * lift < land.height(x + (px * cos - py * sin) * size, y + (px * sin + py * cos) * size) + 0.1
                                                   for (px, py, pz), _n in cloud)
        if over <= allowed * len(cloud) and held:                   # 지형에도 아래 바위에도 닿지 않으면 놓지 않습니다.
            item = add_face_item(sc, ROCK_SLOT, variant, x, y, z, unit * size * lift, half * size, half * size * 0.8, down, yaw, (size, size, size * lift), zone)
            cover.add(item)
            return item
        size *= 0.85
        peak -= 0.25
        if size < 0.7:
            break
    return None


def place_plugs(sc, cover):
    """경사로 옆의 골과 갇힌 구멍을 큰 바위를 쌓아 메웁니다. 먼저 큰 바위를 놓고 낮게 남은 자리를 다시 채웁니다."""
    land, rng = sc.land, random.Random("plugs")
    gaps = gap_cells(land)
    order = sorted(gaps)
    rng.shuffle(order)
    spots, added = [], 0
    for c, r in order:
        x, y = c - HALF + rng.uniform(-0.4, 0.4), r - HALF + rng.uniform(-0.4, 0.4)
        if any(math.hypot(x - a, y - b) < PLUG_SPACING for a, b in spots):
            continue
        floor, top = land.h[r][c], gaps[(c, r)] + rng.uniform(0.2, 0.8)
        depth = top - floor + 0.4
        if depth < 0.9:
            continue
        layers = max(1, math.ceil(depth / 4.6))
        for layer in range(layers):
            variant, lift = rng.choice((0, 0, 1, 1, 2)), rng.uniform(1.0, 1.25)
            unit = 0.86 if variant == 2 else 1.59
            size = max(2.0, min(3.0, depth / layers * (1.0 if layers == 1 else 1.3) / (unit * lift)))
            added += add_cap_rock(sc, cover, x, y, top - (layers - 1 - layer) * depth / layers, size, lift, variant, rng.uniform(0, 360), (0.0, 1.0),
                                  "gap-plug", 2.0, 0.9, 0.07) is not None
        spots.append((x, y))
    for _ in range(2):
        for c, r in order:
            x, y, rim = c - HALF, r - HALF, gaps[(c, r)]
            if rim - land.h[r][c] > 0.8 and cover.height(x, y) < rim - 0.7:
                added += add_cap_rock(sc, cover, x, y, rim + rng.uniform(0.0, 0.5), rng.uniform(1.7, 2.6), rng.uniform(1.0, 1.25), rng.choice((0, 1, 2)),
                                      rng.uniform(0, 360), (0.0, 1.0), "gap-plug", 2.0, 0.9, 0.07) is not None
    low = sum(cover.height(c - HALF, r - HALF) >= rim - 1.0 for (c, r), rim in gaps.items())
    print(f"틈 {len(gaps)}칸을 바위 {added}개로 메움(둘레 높이 1m 안까지 찬 칸 {100 * low / max(1, len(gaps)):.1f}%)")


def rim_points(land):
    """절벽 윗모서리의 점 (x, y, 내리막 방향, 아랫단, 윗단)들입니다."""
    for k in range(25):
        level = 0.6 + 0.45 * k
        for x, y in contour(land, level):
            if not (land.at(land.steep, x, y) or land.at(land.void, x, y)):
                continue
            down = downhill_at(land, x, y)
            if not down:
                continue
            bottom, top = wall_profile(land, x, y, down)
            if top - bottom >= 1.8 and 0.28 < top - level < 0.78:
                yield x, y, down, bottom, top


def place_rim(sc, cover):
    """절벽 윗모서리와 앞에 세운 바위 사이가 위에서 비어 보이지 않게 바위를 걸치고 덤불을 얹습니다."""
    land, rng = sc.land, random.Random("rim")
    points = list(rim_points(land))
    rng.shuffle(points)
    band = (-0.1, 0.4, 0.9)
    bare = lambda: sum(cover.height(x + d[0] * k, y + d[1] * k) < top - 0.8 for x, y, d, _, top in points for k in band) / max(1, 3 * len(points))
    before, added = bare(), 0
    for x, y, down, bottom, top in points:
        gap = next((k for k in band if cover.height(x + down[0] * k, y + down[1] * k) < top - 0.8), None)
        if gap is None:
            continue
        reach = min(0.8, max(0.15, gap)) + rng.uniform(-0.1, 0.25)
        size = min(rng.uniform(1.05, 1.7), (top - bottom + 0.6) / 1.1)
        yaw = math.degrees(math.atan2(-down[0], down[1])) + rng.uniform(-20, 20) + rng.choice((0, 180))
        added += add_cap_rock(sc, cover, x + down[0] * reach, y + down[1] * reach, top + rng.uniform(0.0, 0.4), size, rng.uniform(0.95, 1.2),
                              rng.choice((0, 1, 2, 2, 3)), yaw, down, "rim-cap", 1.0, 0.5, 0.04) is not None
    bushes = 0
    for x, y, down, bottom, top in points:
        px, py = x + down[0] * rng.uniform(0.1, 0.8), y + down[1] * rng.uniform(0.1, 0.8)
        if sc.free(px, py, 3.2, {"BUSH"}) and rng.random() < (0.65 if clumps(px, py, 61) > 0.45 else 0.22):
            height, radius = sc.sized("BUSH", rng)
            bushes += sc.add("BUSH", px, py, top - 0.6, height * 0.9, radius * 0.9, rng, "rim") is not None
    tufts = 0
    for x, y, down, bottom, top in points:                  # 모서리와 바위 사이의 그늘진 줄은 풀로 가립니다.
        px, py = x + down[0] * rng.uniform(-0.1, 0.3), y + down[1] * rng.uniform(-0.1, 0.3)
        if sc.free(px, py, 0.95, {"RIM_GRASS"}) and rng.random() < 0.85:
            height, radius = sc.sized("RIM_GRASS", rng)
            tufts += sc.add("RIM_GRASS", px, py, top - 0.62, height, radius, rng, "rim") is not None
    print(f"절벽 윗모서리 풀 {tufts}포기")
    print(f"절벽 윗틈: 바위 {added}개와 덤불 {bushes}개를 얹음. 윗모서리 앞 0.9m에서 0.8m 넘게 꺼진 비율 {100 * before:.1f}% → {100 * bare():.1f}%")


def place_cliffs(sc):
    land, rng = sc.land, random.Random("cliffs")
    place_walls(sc)
    cover = Cover(sc)
    place_plugs(sc, cover)
    place_rim(sc, cover)

    def at_foot(x, y):
        return (land.is_walk(x, y) and not land.at(land.base, x, y) and land.at(land.to_edge, x, y) <= 1.5 and land.at(land.to_ramp, x, y) > 2.5
                and max(land.around(x, y, 2.5)) > land.height(x, y) + 1.5)

    for x, y in candidates(rng, at_foot):
        if sc.free(x, y, 2.2, {"CLIFF_RUBBLE"}) and rng.random() < 0.85:
            height, radius = sc.sized("CLIFF_RUBBLE", rng)
            sc.add("CLIFF_RUBBLE", x, y, land.height(x, y) - 0.08, height, radius, rng, "cliff-foot")


def edge_spot(land, x, y):
    """나무와 관목을 심을 수 있는 가장자리(절벽 윗단, 지형 가장자리)인지 확인합니다."""
    if not land.on_map(x, y) or land.at(land.base, x, y) or land.at(land.to_ramp, x, y) < 3.5:
        return False
    h = land.height(x, y)
    if land.is_walk(x, y):
        return land.at(land.to_edge, x, y) <= 1.8 and min(land.around(x, y, 3.0)) < h - 1.5
    return land.at(land.steep, x, y) and h > max(land.around(x, y, 2.5)) - 1.2


def place_groves(sc, design):
    land, rng, groves = sc.land, random.Random("groves"), design["groves"]
    for number, pixel in enumerate(groves["pixels"], 1):
        cx, cy = pixel_to_world(pixel)
        zone = f"grove:G{number:02d}"
        for slot, wanted, spacing, radius_limit in (("TREE_CLIFF", groves["trees"], 2.3, groves["treeRadius"]), ("BUSH", groves["bushes"], 1.2, groves["treeRadius"] + 2)):
            placed = 0
            for reach in (radius_limit, radius_limit + 4):
                spots = []
                for _ in range(400):
                    angle, distance = rng.uniform(0, math.tau), reach * math.sqrt(rng.random())
                    spots.append((cx + distance * math.cos(angle), cy + distance * math.sin(angle)))
                for x, y in spots:
                    if placed == wanted:
                        break
                    foot = slot == "BUSH" and land.is_walk(x, y) and not land.at(land.base, x, y) and land.at(land.to_edge, x, y) <= 2.2 and land.at(land.to_ramp, x, y) > 3.0
                    if (edge_spot(land, x, y) or foot) and sc.free(x, y, spacing, {slot}) and sc.clear_of(x, y, 0.4, ("landmark",)) and (slot == "BUSH" or sc.free(x, y, 3.2, {"REED_TALL"})):
                        height, radius = sc.sized(slot, rng)
                        if sc.add(slot, x, y, land.height(x, y) - (0.35 if slot == "TREE_CLIFF" else 0.12), height, radius, rng, zone):
                            placed += 1
                if placed == wanted:
                    break
    for slot, spacing, chance in (("TREE_CLIFF", 7.0, 0.35), ("BUSH", 3.0, 0.68)):
        for x, y in candidates(rng, lambda x, y: edge_spot(land, x, y)):
            if clumps(x, y, 3) > 0.47 and sc.free(x, y, spacing, {slot}) and (slot == "BUSH" or sc.free(x, y, 3.2, {"REED_TALL"})) and rng.random() < chance:
                height, radius = sc.sized(slot, rng)
                sc.add(slot, x, y, land.height(x, y) - (0.35 if slot == "TREE_CLIFF" else 0.12), height, radius, rng, "edge")


def place_backdrop(sc):
    land, rng = sc.land, random.Random("backdrop")
    outside = lambda low, high: (lambda x, y: land.is_void(x, y) and low <= land.land_distance(x, y) <= high)
    for slot, low, high, spacing, margin in (("MOUNTAIN_LARGE", 24.0, 90.0, 16.0, 7.0), ("MOUNTAIN_SMALL", 13.0, 34.0, 9.5, 5.0)):
        for x, y in candidates(rng, outside(low, high), reach=REACH, step=3.0):
            height, radius = sc.sized(slot, rng, limit_radius=land.land_distance(x, y) - margin)
            if radius >= sc.slots[slot]["radius"][0] and sc.free(x, y, spacing, {"MOUNTAIN_LARGE", "MOUNTAIN_SMALL"}) and sc.clear_of(x, y, 1.0, ("prop",)):
                sc.add(slot, x, y, -1.0, height, radius, rng, "outer-mountains")
    for slot, low, high, spacing, thin in (("TREE_VOID_LARGE", 5.0, 18.0, 4.8, 0.40), ("TREE_VOID_SMALL", 2.2, 13.0, 3.3, 0.45)):
        for x, y in candidates(rng, outside(low, high), reach=REACH, step=1.5):
            height, radius = sc.sized(slot, rng, limit_radius=land.land_distance(x, y) * 0.9)
            if clumps(x, y, 1) > thin and radius >= sc.slots[slot]["radius"][0] * 0.8 and sc.free(x, y, spacing, {"TREE_VOID_LARGE", "TREE_VOID_SMALL"}) and sc.clear_of(x, y, 0.5, ("backdrop", "prop")):
                sc.add(slot, x, y, -0.4, height, radius, rng, "outer-forest")
    for x, y in candidates(rng, outside(1.2, 9.0), reach=REACH, step=2.0):
        height, radius = sc.sized("VOID_ROCK", rng, limit_radius=land.land_distance(x, y) + 0.8)
        if sc.free(x, y, 6.5, {"VOID_ROCK"}) and rng.random() < 0.7:
            sc.add("VOID_ROCK", x, y, -0.5, height, radius, rng, "outer-rocks")


def place_props(sc, layout):
    land, rng = sc.land, random.Random("props")
    widths = {e["name"]: e.get("width", terrain.EXIT_WIDTH) for e in layout["baseExits"]}
    for name, a, b in land.ramp_lines:
        length = math.dist(a, b)
        along = ((b[0] - a[0]) / length, (b[1] - a[1]) / length)
        half = widths.get(name, terrain.RAMP_WIDTH) / 2
        for base_point, sign in ((a, -1), (b, 1)):
            for side in (-1, 1):
                for extra in (0.3, 1.2, 2.2, 3.2):
                    x = base_point[0] + sign * along[0] * 0.5 - along[1] * side * (half + extra)
                    y = base_point[1] + sign * along[1] * 0.5 + along[0] * side * (half + extra)
                    if not land.is_void(x, y) and (not land.is_walk(x, y) or land.at(land.to_edge, x, y) <= 2.0) and sc.free(x, y, 4.0, {"RAMP_MARKER"}):
                        height, radius = sc.sized("RAMP_MARKER", rng)
                        sc.add("RAMP_MARKER", x, y, land.height(x, y) - 0.1, height, radius, rng, f"ramp:{name}", yaw=math.degrees(math.atan2(along[1], along[0])))
                        break

    def rim(x, y, low, high):
        return land.is_walk(x, y) and land.at(land.base, x, y) and low <= land.at(land.to_edge, x, y) <= high and land.at(land.to_ramp, x, y) >= 4.5

    for slot, low, high, spacing, chance in (("BASE_LAMP", 1.0, 2.0, 13.0, 1.0), ("BASE_PROP", 1.2, 2.4, 4.0, 0.75)):
        for x, y in candidates(rng, lambda x, y: rim(x, y, low, high)):
            if sc.free(x, y, spacing, {slot}) and sc.free(x, y, 1.6, {"BASE_LAMP", "BASE_PROP"}) and rng.random() < chance:
                height, radius = sc.sized(slot, rng)
                sc.add(slot, x, y, land.height(x, y), height, radius, rng, "base-rim", yaw=rng.choice((0, 90, 180, 270)) + rng.uniform(-8, 8))


def place_lip_rocks(sc):
    """절벽 윗단 끝에 낮은 돌을 얹어 모서리를 울퉁불퉁하게 합니다."""
    land, rng = sc.land, random.Random("lip-rocks")
    accept = lambda x, y: (land.is_walk(x, y) and land.at(land.to_edge, x, y) <= 1.0 and land.at(land.to_ramp, x, y) > 2.8
                           and land.height(x, y) - min(land.around(x, y, 2.0)) > 2.0)
    for x, y in candidates(rng, accept, step=0.9):
        chance = (0.8 if clumps(x, y, 19) > 0.48 else 0.22) * (0.45 if land.at(land.base, x, y) else 1.0)
        if sc.free(x, y, 1.7, {"CLIFF_LIP"}) and sc.clear_of(x, y, 0.2, ("prop", "landmark")) and rng.random() < chance:
            height, radius = sc.sized("CLIFF_LIP", rng)
            sc.add("CLIFF_LIP", x, y, land.height(x, y) - 0.18, height, radius, rng, "cliff-lip")


def place_grass_trees(sc, spots):
    """풀 바닥에 큰 나무를 세웁니다. 본진은 가장자리에만, 건물 자리·경사로·확장 자리는 비워 둡니다."""
    land, rng = sc.land, random.Random("grass-trees")

    def grassy(x, y, low, high, ramp):
        return (land.is_walk(x, y) and splat_at(land, x, y, 0) > 0.47 and not land.on_trail(x, y, 3.5) and low <= land.at(land.to_edge, x, y) <= high
                and land.at(land.to_ramp, x, y) >= ramp and reserved_distance(spots, x, y) >= 14.0)

    def plant(x, y, spacing, zone):
        if not (sc.free(x, y, spacing, {"TREE_GROVE", "LANDMARK_TREE"}) and sc.free(x, y, 2.4, {"BASE_PROP", "BASE_LAMP", "RAMP_MARKER"}) and sc.free(x, y, 6.5, {"REED_TALL"})
                and sc.free(x, y, 4.0, {"BOULDER_OBSTACLE", "ROCK_PILE"})):
            return False
        height, radius = sc.sized("TREE_GROVE", rng)
        return sc.add("TREE_GROVE", x, y, land.height(x, y) - 0.05, height, radius, rng, zone, block=True) is not None

    for number, center in enumerate(land.base_centers):
        mine = lambda x, y: math.hypot(x - center[0], y - center[1]) < 60 and land.on_map(x, y) and land.at(land.base, x, y)
        accept = lambda x, y: mine(x, y) and grassy(x, y, 1.2, BASE_TREE_EDGE, 7.0) and base_tree_spot(land, x, y)
        placed = 0
        for x, y in candidates(rng, accept, step=1.2):
            if placed < 13 and plant(x, y, 6.2, f"base-trees:{number}"):
                placed += 1
    placed = 0
    for x, y in candidates(rng, lambda x, y: grassy(x, y, 0.9, 4.5, 8.0) and not land.at(land.base, x, y), step=1.5):
        if placed < 38 and clumps(x, y, 23) > 0.45 and plant(x, y, 7.2, "meadow-edge"):
            placed += 1
    centers = []
    for x, y in candidates(rng, lambda x, y: grassy(x, y, 9.0, math.inf, 13.0) and not land.at(land.base, x, y), step=3.0):
        if len(centers) == 10 or any(math.dist((x, y), c) < 28.0 for c in centers):
            continue
        if plant(x, y, 12.0, "meadow-clump"):
            centers.append((x, y))
            wanted = rng.randint(1, 2)
            for _ in range(30):
                angle, reach = rng.uniform(0, math.tau), rng.uniform(4.2, 6.5)
                nx, ny = x + math.cos(angle) * reach, y + math.sin(angle) * reach
                if wanted and grassy(nx, ny, 8.0, math.inf, 12.0) and plant(nx, ny, 4.0, "meadow-clump"):
                    wanted -= 1


def place_cacti(sc, spots):
    """선인장은 모래 바닥에만 놓습니다."""
    land, rng = sc.land, random.Random("cacti")

    def sandy(x, y):
        return (land.is_walk(x, y) and not land.at(land.base, x, y) and land.at(land.to_ramp, x, y) >= 3.5 and reserved_distance(spots, x, y) >= 11.0
                and all(splat_at(land, x + dx, y + dy, 3) > 0.55 and splat_at(land, x + dx, y + dy, 0) < 0.2 for dx, dy in ((0, 0), (1.5, 0), (-1.5, 0), (0, 1.5), (0, -1.5))))

    def plant(x, y, block, zone, scale=1.0):
        x, y = round(x, 2), round(y, 2)
        if not (block or land.at(land.to_edge, x, y) <= 2.5):
            return False
        if not (sc.free(x, y, 1.7, {"CACTUS"}) and sc.clear_of(x, y, 0.2, ("obstacle", "landmark", "rock")) and sc.free(x, y, 1.4, {"REED_TALL"})):
            return False
        height, radius = sc.sized("CACTUS", rng)
        return sc.add("CACTUS", x, y, land.height(x, y) - 0.08, height * scale, radius * scale, rng, zone, block=block) is not None

    for x, y in candidates(rng, lambda x, y: sandy(x, y) and land.at(land.to_edge, x, y) <= 2.0, step=1.4):
        if sc.free(x, y, 4.0, {"CACTUS"}) and rng.random() < (0.7 if clumps(x, y, 41) > 0.52 else 0.08):
            if plant(x, y, False, "sand-edge") and rng.random() < 0.55:
                angle = rng.uniform(0, math.tau)
                nx, ny = x + math.cos(angle) * 2.0, y + math.sin(angle) * 2.0
                if sandy(nx, ny) and land.at(land.to_edge, nx, ny) <= 2.0:
                    plant(nx, ny, False, "sand-edge", 0.6)
    centers = []
    accept = lambda x, y: (sandy(x, y) and not land.on_trail(x, y, 2.5) and land.at(land.to_edge, x, y) >= 8.0 and land.at(land.to_ramp, x, y) >= 9.0 and reserved_distance(spots, x, y) >= 24.0
                           and sc.free(x, y, 16.0, {"BOULDER_OBSTACLE", "ROCK_PILE"}))                 # 큰 바위와 함께 통로를 좁히지 않게 띄웁니다.
    for x, y in candidates(rng, accept, step=3.0):
        if len(centers) == 14 or any(math.dist((x, y), c) < 22.0 for c in centers):
            continue
        if plant(x, y, True, "sand-open"):
            centers.append((x, y))
            for _ in range(rng.randint(1, 2)):
                angle, reach = rng.uniform(0, math.tau), rng.uniform(1.8, 2.8)
                nx, ny = x + math.cos(angle) * reach, y + math.sin(angle) * reach
                if accept(nx, ny):
                    plant(nx, ny, True, "sand-open", 0.65)


def place_meadow(sc):
    """평평한 풀 바닥을 풀밭 패치로 덮습니다. 낮은 곳·빈 곳·누런 곳이 섞이게 잡음으로 고릅니다."""
    land, rng = sc.land, random.Random("meadow")

    def fits(x, y):
        if not land.on_map(x, y) or land.at(land.void, x, y) or land.at(land.steep, x, y) or splat_at(land, x, y, 0) < 0.5 or land.on_trail(x, y, 2.8):
            return False
        ring = land.around(x, y, 2.15)
        if max(ring) - min(ring) > 0.22:
            return False
        return sum(splat_at(land, x + 1.7 * math.cos(i * math.pi / 4), y + 1.7 * math.sin(i * math.pi / 4), 0) > 0.42 for i in range(8)) >= 6

    for x, y in candidates(rng, fits, step=1.1):
        if not sc.free(x, y, 2.4, {"GRASS_PATCH"}) or not sc.free(x, y, 2.3, {"BOULDER_OBSTACLE", "ROCK_PILE"}):
            continue
        if clumps(x, y, 29) < 0.34 and rng.random() < 0.6:
            continue
        height, radius = sc.sized("GRASS_PATCH", rng)
        base = land.at(land.base, x, y)
        variant = 3 if clumps(x, y, 31) > 0.68 and not base else 1 if clumps(x, y, 37) > 0.68 else 2 if clumps(x, y, 43) > 0.47 else 0
        height *= 1.15 if variant == 3 else 0.85 if base else 1.0
        item = sc.add("GRASS_PATCH", x, y, land.height(x, y), height, radius, rng, "base-meadow" if base else "meadow")
        item["variant"] = variant


def place_crevices(sc):
    """바위 윗틈·옆틈·밑동과 평지 바위 둘레에 풀과 덩굴을 심습니다."""
    land, rng = sc.land, random.Random("crevices")

    def sprout(x, y, z, sample, scale=1.0):
        if not sc.free(x, y, 0.6, {"ROCK_GRASS"}):
            return
        height, radius = sc.sized("ROCK_GRASS", rng)
        item = sc.add("ROCK_GRASS", x, y, z, height * scale, radius * scale, rng, "crevice")
        green = splat_at(land, *sample, 0) > 0.35
        item["variant"] = rng.choice((0, 0, 0, 1, 1, 3, 4)) if green else 2

    def ring(o, count, low, high, scale=1.0):
        turn = rng.uniform(0, math.tau)
        for k in range(count):
            angle = turn + k * math.tau / count + rng.uniform(-0.35, 0.35)
            reach = o["r"] * rng.uniform(low, high)
            x, y = o["x"] + math.cos(angle) * reach, o["y"] + math.sin(angle) * reach
            if not land.is_void(x, y) and not land.at(land.steep, x, y) and abs(land.height(x, y) - land.height(o["x"], o["y"])) < 1.0:
                sprout(x, y, land.height(x, y) - 0.05, (x, y), scale)

    for o in list(sc.items):
        slot = o["slot"]
        if o["zone"] == "cliff-face":
            down, side = o["dir"], (-o["dir"][1], o["dir"][0])
            lush = 1.0 if clumps(o["x"], o["y"], 47) > 0.46 else 0.4
            at = lambda along, across: (o["x"] + down[0] * along + side[0] * across, o["y"] + down[1] * along + side[1] * across)
            top = o["z"] + o["h"]
            for _ in range(3):                              # 바위 윗단과 지형이 만나는 틈
                if rng.random() < 0.6 * lush:
                    across = rng.uniform(-0.85, 0.85) * o["r"]
                    for k in range(1, 22):
                        x, y = at(-k * 0.2, across)
                        if land.height(x, y) >= top - 0.3:
                            sprout(x, y, land.height(x, y) - 0.15, at(-k * 0.2 - 1.6, across))
                            break
            for _ in range(3):                              # 밑동
                if rng.random() < 0.5 * lush:
                    x, y = at(rng.uniform(1.2, 2.2), rng.uniform(-0.9, 0.9) * o["r"])
                    if not land.is_void(x, y) and not land.at(land.steep, x, y):
                        sprout(x, y, land.height(x, y) - 0.05, (x, y))
        elif o["zone"] == "gap-plug":
            if rng.random() < 0.3:                          # 막은 바위 윗면의 틈에 난 풀
                x, y = o["x"] + rng.uniform(-0.5, 0.5) * o["r"], o["y"] + rng.uniform(-0.5, 0.5) * o["r"]
                sprout(x, y, o["z"] + o["h"] * 0.82, (x, y), 0.8)
        elif o["zone"] == "rim-cap":
            if rng.random() < 0.22:
                x, y = o["x"] - o["dir"][0] * rng.uniform(0.5, 1.0), o["y"] - o["dir"][1] * rng.uniform(0.5, 1.0)
                if not land.is_void(x, y) and not land.at(land.steep, x, y):
                    sprout(x, y, land.height(x, y) - 0.08, (x, y))
        elif o["zone"] == "cliff-fill":
            if rng.random() < 0.18:
                x, y = o["x"] + o["dir"][0] * rng.uniform(1.0, 1.9), o["y"] + o["dir"][1] * rng.uniform(1.0, 1.9)
                if not land.is_void(x, y) and not land.at(land.steep, x, y) and o["z"] < land.height(x, y) + 0.2:
                    sprout(x, y, land.height(x, y) - 0.05, (x, y))
        elif slot in ("BOULDER_OBSTACLE", "ROCK_PILE"):
            ring(o, rng.randint(8, 12), 0.72, 1.0)
        elif slot == "CLIFF_SPIRE":
            ring(o, rng.randint(3, 5), 0.7, 1.1)
        elif slot == "ROCK_SMALL" and rng.random() < 0.65:
            ring(o, rng.randint(1, 3), 0.65, 0.95, 0.75)
        elif slot == "CLIFF_LIP" and rng.random() < 0.55:
            ring(o, rng.randint(1, 2), 0.6, 0.9, 0.75)
        elif slot == "CLIFF_RUBBLE" and rng.random() < 0.45:
            ring(o, 1, 0.5, 0.9, 0.8)


def place_lip_grass(sc):
    """풀 바닥의 절벽 끝에서 아래로 늘어지는 풀을 놓습니다. 모래 쪽 끝에는 마른 풀 한 포기만 드문드문 놓습니다."""
    land, rng = sc.land, random.Random("lips")

    def near_lip(x, y):
        return (land.on_map(x, y) and not land.at(land.void, x, y) and not land.at(land.steep, x, y) and land.at(land.to_ramp, x, y) > 2.8
                and land.height(x, y) - min(land.around(x, y, 2.8)) > 1.6)

    for x, y in candidates(rng, near_lip, step=0.8):
        downhill = math.radians(face(land, x, y)[2])
        top, edge = land.height(x, y), (x, y)
        for k in range(1, 22):
            nx, ny = x + math.cos(downhill) * k * 0.15, y + math.sin(downhill) * k * 0.15
            if top - land.height(nx, ny) > 0.28:
                break
            edge = (nx, ny)
        else:
            continue
        green = splat_at(land, x, y, 0) > 0.35
        want = (0.85 if clumps(x, y, 53) > 0.43 else 0.2) * (1.0 if green else 0.2)
        if rng.random() >= want or not sc.free(*edge, 1.7, {"LIP_GRASS"}):
            continue
        if green:
            height, radius = sc.sized("LIP_GRASS", rng)
            sc.add("LIP_GRASS", edge[0], edge[1], land.height(*edge) + 0.02, height, radius, rng, "cliff-lip", yaw=math.degrees(downhill) + rng.uniform(-12, 12))
        elif sc.free(*edge, 1.2, {"ROCK_GRASS"}):
            height, radius = sc.sized("ROCK_GRASS", rng)
            sc.add("ROCK_GRASS", edge[0], edge[1], land.height(*edge) - 0.05, height, radius, rng, "cliff-lip")["variant"] = 2


def place_ground(sc, spots):
    land, rng = sc.land, random.Random("ground")
    grass_at = lambda x, y, channel: splat_at(land, x, y, channel)

    def open_ground(x, y):
        return land.is_walk(x, y) and not land.at(land.base, x, y) and reserved_distance(spots, x, y) >= 8.0

    def any_ground(x, y):
        return land.on_map(x, y) and not land.at(land.void, x, y) and not land.at(land.steep, x, y)

    def scatter(slot, accept, spacing, limit, weight, ground=open_ground, step=1.3):
        placed = 0
        for x, y in candidates(rng, lambda x, y: ground(x, y) and accept(x, y), step=step):
            if placed == limit:
                break
            if (rng.random() < weight(x, y) and sc.free(x, y, spacing, {slot}) and sc.clear_of(x, y, 0.3, ("obstacle", "rock")) and sc.free(x, y, 0.8, {"REED_TALL"})
                    and sc.free(x, y, 1.0, {"TREE_GROVE", "LANDMARK_TREE", "CACTUS"})):
                height, radius = sc.sized(slot, rng)
                sc.add(slot, x, y, land.height(x, y) - 0.05, height, radius, rng, "ground")
                placed += 1

    clear = lambda x, y: not land.on_trail(x, y, 2.2) and land.at(land.to_edge, x, y) >= 2.0 and land.at(land.to_ramp, x, y) >= 3.0 and reserved_distance(spots, x, y) >= 11.0
    scatter("ROCK_SMALL", clear, 6.5, 230, lambda x, y: 0.9 if clumps(x, y, 5) > 0.56 else 0.08)
    for item in sc.items:
        if item["slot"] == "ROCK_SMALL" and item["variant"] == 2 and grass_at(item["x"], item["y"], 0) > 0.35:
            item["variant"] = rng.randrange(2)
    scatter("DEADWOOD", lambda x, y: 1.0 <= land.at(land.to_edge, x, y) <= 4.0 and land.at(land.to_ramp, x, y) >= 3.0 and reserved_distance(spots, x, y) >= 11.0, 11.0, 60, lambda x, y: 0.5)
    # 풀 포기는 풀밭 패치가 못 덮는 가장자리·비탈을 채우고, 패치 위에는 드문드문 올려 높낮이를 만듭니다.
    scatter("GRASS_TUFT", lambda x, y: grass_at(x, y, 0) > 0.35 and not land.on_trail(x, y, 1.8), 1.05, 1900,
            lambda x, y: 0.9 if sc.free(x, y, 1.9, {"GRASS_PATCH"}) else (0.3 if clumps(x, y, 7) > 0.56 else 0.025), ground=any_ground, step=1.0)
    scatter("FLOWER_PATCH", lambda x, y: grass_at(x, y, 0) > 0.52 and not land.on_trail(x, y, 1.8), 1.4, 170, lambda x, y: 0.8 if clumps(x, y, 11) > 0.58 else 0.02)
    scatter("DRY_GRASS", lambda x, y: grass_at(x, y, 0) <= 0.35 and grass_at(x, y, 3) > 0.5 and not land.on_trail(x, y, 1.8), 1.25, 480,
            lambda x, y: (0.75 if clumps(x, y, 17) > 0.56 else 0.05) + (0.2 if land.at(land.to_edge, x, y) < 5 else 0.0))
    scatter("PEBBLES", lambda x, y: grass_at(x, y, 3) + grass_at(x, y, 1) > 0.5, 2.2, 380,
            lambda x, y: (0.6 if clumps(x, y, 13) > 0.55 else 0.07) + (0.25 if land.at(land.to_edge, x, y) < 4 else 0.0))


def routes(land, items, clearance, targets):
    """폭 2*clearance(m) 이상의 통로만 따라 남쪽 본진에서 갈 수 있는 목표와, 북쪽 본진까지의 거리를 구합니다."""
    allowed = [[land.walk[r][c] and land.to_edge[r][c] >= clearance for c in range(SIZE)] for r in range(SIZE)]
    for o in items:
        if o["block"]:
            reach = o.get("trunk", o["r"]) + clearance
            cx, cy = land.cell(o["x"], o["y"])
            for r in range(max(0, cy - int(reach) - 1), min(SIZE, cy + int(reach) + 2)):
                for c in range(max(0, cx - int(reach) - 1), min(SIZE, cx + int(reach) + 2)):
                    if math.hypot(c - HALF - o["x"], r - HALF - o["y"]) < reach:
                        allowed[r][c] = False

    def nearest(point):
        c, r = land.cell(*point)
        open_cells = ((math.hypot(x - c, y - r), x, y) for y in range(max(0, r - 9), min(SIZE, r + 10)) for x in range(max(0, c - 9), min(SIZE, c + 10)) if allowed[y][x])
        found = min(open_cells, default=None)
        return (found[1], found[2]) if found else None

    start = nearest(land.base_centers[1])
    distance = {start: 0.0}
    queue = [(0.0, start)]
    while queue:
        d, (c, r) = heapq.heappop(queue)
        if d > distance[(c, r)]:
            continue
        for dc, dr in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            x, y = c + dc, r + dr
            if 0 <= x < SIZE and 0 <= y < SIZE and allowed[y][x] and abs(land.h[y][x] - land.h[r][c]) <= WALK_STEP * math.hypot(dc, dr):
                step = d + math.hypot(dc, dr)
                if step < distance.get((x, y), math.inf):
                    distance[(x, y)] = step
                    heapq.heappush(queue, (step, (x, y)))
    reached = {name for name, point in targets.items() if (cell := nearest(point)) and cell in distance}
    north = nearest(land.base_centers[0])
    return reached, distance.get(north)


def open_passages(sc, spots, names):
    """장식 때문에 10m 폭 통로가 끊긴 목표가 있으면, 빼면 다시 이어지는 충돌 장식을 바위부터 치웁니다."""
    land = sc.land
    targets = {"north-base": land.base_centers[0], "south-base": land.base_centers[1], **dict(zip(names, spots))}
    wanted = routes(land, [], 5.0, targets)[0]
    for _ in range(8):
        blockers = [o for o in sc.items if o["block"]]
        lost = wanted - routes(land, blockers, 5.0, targets)[0]
        if not lost:
            return
        for o in sorted(blockers, key=lambda o: o["slot"] != "BOULDER_OBSTACLE"):
            if lost & routes(land, [x for x in blockers if x is not o], 5.0, targets)[0]:
                sc.items.remove(o)
                print("10m 통로를 위해 치움:", o["slot"], o["x"], o["y"], sorted(lost))
                break
        else:
            return


def validate(sc, spots, reserve, names):
    land, problems, report = sc.land, [], {}
    targets = {"north-base": land.base_centers[0], "south-base": land.base_centers[1], **dict(zip(names, spots))}
    for width in (2.0, 6.0, 10.0):
        before, long_before = routes(land, [], width / 2, targets)
        after, long_after = routes(land, sc.items, width / 2, targets)
        report[f"passage{int(width)}m"] = {"reachableBefore": len(before), "reachableAfter": len(after), "baseToBaseBefore": long_before and round(long_before, 1), "baseToBaseAfter": long_after and round(long_after, 1)}
        if before - after:
            problems.append(f"폭 {width}m 통로로 갈 수 없게 된 목표: {sorted(before - after)}")
    for o in sc.items:
        if o["block"]:
            solid = o.get("trunk", o["r"])
            if land.at(land.base, o["x"], o["y"]) and not (o["slot"] == "TREE_GROVE" and base_tree_spot(land, o["x"], o["y"])):
                problems.append(f"{o['id']} {o['slot']}: 본진 건물 자리의 충돌 장식")
            if land.at(land.to_ramp, o["x"], o["y"]) - solid < 4.0:
                problems.append(f"{o['id']} {o['slot']} ({o['zone']}): 경사로 4m 안의 충돌 장식")
            if reserved_distance(spots, o["x"], o["y"]) - solid < reserve - 2.0:
                problems.append(f"{o['id']} {o['slot']} ({o['zone']}): 확장 자리를 침범")
        elif land.is_walk(o["x"], o["y"]) and land.at(land.to_edge, o["x"], o["y"]) > 2.5 and o["slot"] != "REED_TALL" and o["h"] > (1.0 if sc.slots[o["slot"]]["group"] == "ground" else 0.85):
            problems.append(f"{o['id']} {o['slot']} ({o['zone']}): 열린 바닥에 충돌 없는 높은 장식(h={o['h']})")
    hiding = sum(1 for o in sc.items if o["h"] > 2.5 and sc.slots[o["slot"]]["group"] != "wall" and land.hidden_depth(o["x"], o["y"], o["z"] + o["h"], o["r"]) > hide_allowed(sc.slots[o["slot"]]))
    report["tallObjectsHidingTooMuch"] = hiding
    report["blockingObjects"] = sum(o["block"] for o in sc.items)
    report["problems"] = problems
    return report


def write_preview(sc, spots, reserve, names):
    land, scale = sc.land, 5
    side = int(REACH * 2 * scale)
    pixels = bytearray()
    for py in range(side):
        y = py / scale - REACH
        for px in range(side):
            x = px / scale - REACH
            if land.is_void(x, y):
                color = (111, 150, 146)
            elif land.at(land.steep, x, y):
                color = (74, 66, 58)
            elif land.at(land.base, x, y):
                color = (146, 148, 158)
            elif land.at(land.ramp, x, y):
                color = (204, 176, 128)
            else:
                h = land.height(x, y)
                color = (188, 184, 164) if h < 5.8 else (96, 124, 104) if h < 9.8 else (146, 148, 158)
            pixels.extend(color)
    png = HERE / "_terrain.png"
    terrain.write_png(png, side, side, pixels, 3)
    image = base64.b64encode(png.read_bytes()).decode()
    png.unlink()
    to = lambda x, y: ((x + REACH) * scale, (y + REACH) * scale)
    layers, rows = [], []
    order = sorted(sc.slots, key=lambda s: {"backdrop": 0, "vegetation": 1, "rock": 2, "wall": 2, "ground": 3, "prop": 4, "obstacle": 5, "landmark": 6}[sc.slots[s]["group"]])
    order.sort(key=lambda s: 0 if sc.slots[s]["group"] == "backdrop" else 1 if sc.slots[s]["group"] == "ground" else 2)
    for slot in order:
        spec = sc.slots[slot]
        mine = [o for o in sc.items if o["slot"] == slot]
        shapes = []
        for o in mine:
            cx, cy = to(o["x"], o["y"])
            outline = ' stroke="#fff" stroke-width="2"' if o["block"] else ""
            shapes.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{max(1.6, o["r"] * scale):.1f}"{outline}><title>{o["id"]} {slot} x={o["x"]} y={o["y"]} z={o["z"]} h={o["h"]} r={o["r"]} {o["zone"]}</title></circle>')
        opacity = 0.62 if spec["group"] == "backdrop" else 0.92
        layers.append(f'<g id="L_{slot}" fill="{spec["color"]}" fill-opacity="{opacity}">{"".join(shapes)}</g>')
        rows.append(f'<label><input type="checkbox" checked onchange="document.getElementById(\'L_{slot}\').style.display=this.checked?\'\':\'none\'"><i style="background:{spec["color"]}"></i><span><b>{slot}</b> {spec["label"]}</span><em>{len(mine)}</em></label>')
    zones = []
    for name, (x, y) in zip(names, spots):
        cx, cy = to(x, y)
        zones.append(f'<circle cx="{cx:.0f}" cy="{cy:.0f}" r="{reserve * scale}" fill="none" stroke="#fff" stroke-width="1.5" stroke-dasharray="6 5"/><text x="{cx:.0f}" y="{cy + 5:.0f}">{name}</text>')
    rows.append('<label><input type="checkbox" checked onchange="document.getElementById(\'zones\').style.display=this.checked?\'\':\'none\'"><i></i><span>확장 자리(비워 둠)</span><em>' + str(len(spots)) + "</em></label>")
    ppm = terrain.PIXELS_PER_METER
    top = image_to_world((0, terrain.warp(LAYOUT, (0, 0))[1]))[1]
    tall = image_to_world((0, terrain.warp(LAYOUT, (0, 1478))[1]))[1] - top
    reference = (f'<image id="reference" href="../map_reference.webp" x="{(REACH - HALF) * scale:.1f}" y="{(top + REACH) * scale:.1f}" '
                 f'width="{terrain.IMAGE / ppm * scale:.1f}" height="{tall * scale:.1f}" preserveAspectRatio="none" opacity="0.55" style="display:none;pointer-events:none"/>')
    rows.append('<label><input type="checkbox" onchange="document.getElementById(\'reference\').style.display=this.checked?\'\':\'none\'"><i></i><span>원본 그림 겹치기</span></label>')
    html = f"""<!doctype html><meta charset="utf-8"><title>맵 꾸미기 배치 미리보기</title>
<style>body{{margin:0;display:flex;gap:16px;padding:12px;background:#171a1d;color:#e6e6e6;font:13px 'Malgun Gothic',sans-serif}}
svg{{width:min(1500px,calc(100vw - 380px));height:auto;flex:none}}aside{{width:330px}}label{{display:flex;align-items:center;gap:7px;margin:5px 0}}
label i{{width:13px;height:13px;border-radius:50%;border:1px solid #fff8;flex:none}}label span{{flex:1}}em{{font-style:normal;opacity:.7}}
text{{fill:#fff;font:bold 13px Arial;text-anchor:middle;paint-order:stroke;stroke:#000;stroke-width:3px}}p{{opacity:.75;line-height:1.6}}</style>
<svg viewBox="0 0 {side} {side}" width="{side}" height="{side}"><image href="data:image/png;base64,{image}" width="{side}" height="{side}"/>{"".join(layers)}<g id="zones">{"".join(zones)}</g>{reference}</svg>
<aside><h3>배치 {len(sc.items):,}개</h3>{"".join(rows)}<p>흰 테두리는 충돌이 있어 길을 막는 장식입니다. 점에 마우스를 올리면 id와 좌표가 나옵니다. 위가 북쪽(-Y), 오른쪽이 +X입니다. 원의 크기는 바닥 반지름입니다.</p></aside>"""
    page = HERE / "preview_decoration.html"
    page.write_text(html, encoding="utf-8")
    edge = Path(os.environ.get("ProgramFiles(x86)", "")) / "Microsoft" / "Edge" / "Application" / "msedge.exe"
    if edge.is_file():                          # 바로 열어 볼 수 있는 그림도 함께 만듭니다. Edge가 없으면 HTML만 남습니다.
        subprocess.run([str(edge), "--headless=new", "--disable-gpu", "--hide-scrollbars", "--window-size=1880,1520",
                        f"--screenshot={HERE / 'preview_decoration.png'}", page.as_uri()], capture_output=True, timeout=120)


def main():
    design = json.loads((HERE / "decoration_design.json").read_text(encoding="utf-8"))
    layout = LAYOUT
    land = Land(layout)
    sc = Scatter(land, design)
    reserve = design["reservedExpansions"]["radius"]
    spots = [pixel_to_world(s["townhall"]) for s in design["reservedExpansions"]["spots"]]
    names = [s["id"] for s in design["reservedExpansions"]["spots"]]
    resources = [pixel_to_world(s["resource"]) for s in design["reservedExpansions"]["spots"]]

    place_landmarks(sc, design)
    place_reeds(sc, design)
    place_obstacles(sc, spots, reserve)
    place_cliffs(sc)
    place_props(sc, layout)
    place_lip_rocks(sc)
    place_groves(sc, design)
    place_grass_trees(sc, spots)
    place_cacti(sc, spots)
    place_backdrop(sc)
    place_meadow(sc)
    place_ground(sc, spots)
    place_crevices(sc)
    place_lip_grass(sc)

    open_passages(sc, spots, names)
    report = validate(sc, spots, reserve, names)
    counts, tiers = {}, {}
    for o in sc.items:
        counts[o["slot"]] = counts.get(o["slot"], 0) + 1
        tier = sc.slots[o["slot"]]["tier"]
        tiers[tier] = tiers.get(tier, 0) + 1
    head = {
        "version": 1,
        "generatedBy": "make_decoration.py (직접 고치지 말 것)",
        "coordinates": "월드 좌표, 단위 m, Z가 위. x = 높이맵 열 - 126, y = 높이맵 행 - 126. -y가 원본 그림의 위(북쪽)",
        "fields": {"slot": "decoration_design.json의 slots 키", "variant": "meshes 목록에서 쓸 번호(목록 길이로 나머지 연산)", "z": "메시 바닥이 놓일 높이", "h": "목표 높이(m)",
                   "r": "목표 바닥 반지름(m)", "yaw": "도", "block": "true면 충돌을 켜서 길을 막음", "zone": "놓인 이유 또는 구역"},
        "total": len(sc.items),
        "countsBySlot": dict(sorted(counts.items())),
        "countsByTier": {str(k): v for k, v in sorted(tiers.items())},
        "reservedExpansions": [{"id": s["id"], "x": round(p[0], 1), "y": round(p[1], 1), "z": round(land.height(*p), 2), "radius": reserve, "resourceX": round(q[0], 1), "resourceY": round(q[1], 1)}
                               for s, p, q in zip(design["reservedExpansions"]["spots"], spots, resources)],
        "validation": report,
    }
    text = json.dumps(head, ensure_ascii=False, indent=2)[:-2]
    lines = ",\n    ".join(json.dumps(o, ensure_ascii=False) for o in sc.items)
    (HERE / "placements.json").write_text(f'{text},\n  "instances": [\n    {lines}\n  ]\n}}\n', encoding="utf-8")
    write_preview(sc, spots, reserve, names)

    print("total", len(sc.items), "tiers", dict(sorted(tiers.items())))
    for slot, count in sorted(counts.items()):
        print(f"  {slot:18s} {count}")
    print("dropped by camera occlusion:", sc.dropped)
    print(json.dumps(report, ensure_ascii=False, indent=1))
    for s, p in zip(design["reservedExpansions"]["spots"], spots):
        c, r = land.cell(*p)
        print(s["id"], "walk", land.walk[r][c], "h", round(land.h[r][c], 1), "edge", round(land.to_edge[r][c], 1), "ramp", round(land.to_ramp[r][c], 1))
    for o in sc.items:
        if o["zone"].startswith("landmark:") and o["slot"] != "RUIN_BACKDROP":
            c, r = land.cell(o["x"], o["y"])
            print(o["zone"], o["slot"], "walk", land.walk[r][c], "block", o["block"], "h", o["h"], "z", o["z"], "edge", round(land.to_edge[r][c], 1), "ramp", round(land.to_ramp[r][c], 1))


if __name__ == "__main__":
    main()

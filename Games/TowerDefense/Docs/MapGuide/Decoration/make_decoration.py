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

CONTENT = HERE.parents[2] / "Content"
HEIGHTMAP = CONTENT / "Textures" / "Landscape" / "heightmap_253.dds"
SPLAT = CONTENT / "Textures" / "Landscape" / "splat_mix.png"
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


def pixel_to_world(pixel):
    return (pixel[0] / terrain.PIXELS_PER_METER - HALF, (pixel[1] + terrain.PAD) / terrain.PIXELS_PER_METER - HALF)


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
    accept = lambda x, y: (land.is_walk(x, y) and not land.at(land.base, x, y) and land.at(land.to_edge, x, y) >= 11.0
                           and land.at(land.to_ramp, x, y) >= 10.0 and reserved_distance(spots, x, y) >= reserve + 4.0)
    placed = 0
    for x, y in candidates(rng, accept, step=2.0):
        height, radius = sc.sized("BOULDER_OBSTACLE", rng)
        if land.at(land.to_edge, x, y) - radius < 10.0 or not sc.free(x, y, 24.0, {"BOULDER_OBSTACLE", "ROCK_PILE", "LANDMARK_TREE"}) or not sc.free(x, y, 6.0, {"REED_TALL"}):
            continue
        sc.add("BOULDER_OBSTACLE", x, y, land.height(x, y) - 0.2, height, radius, rng, "open-field", block=True)
        placed += 1
        if placed == count:
            break


def face(land, x, y):
    """절벽 면의 아래 높이, 위 높이, 내리막 방향(도)을 구합니다."""
    values = [land.height(x + dx, y + dy) for dx in (-3, -1.5, 0, 1.5, 3) for dy in (-3, -1.5, 0, 1.5, 3)]
    gx = land.height(x + 1.5, y) - land.height(x - 1.5, y)
    gy = land.height(x, y + 1.5) - land.height(x, y - 1.5)
    return min(values), max(values), math.degrees(math.atan2(-gy, -gx))


def place_cliffs(sc):
    land, rng = sc.land, random.Random("cliffs")

    def on_face(x, y):
        if not land.on_map(x, y) or not land.at(land.steep, x, y):
            return False
        bottom, top, _ = face(land, x, y)
        h = land.height(x, y)
        return top - bottom > 1.8 and bottom + 0.15 * (top - bottom) < h < top - 0.15 * (top - bottom)

    points = candidates(rng, on_face, step=0.8)
    for slot, spacing, minimum in (("CLIFF_ROCK_LARGE", 2.7, 3.0), ("CLIFF_ROCK_MEDIUM", 1.7, 1.6)):
        for x, y in points:
            bottom, top, downhill = face(land, x, y)
            drop = top - bottom
            height, radius = sc.sized(slot, rng, limit_radius=land.at(land.to_walk, x, y) + 1.3)
            if drop < minimum or land.at(land.to_ramp, x, y) < radius + 1.2 or not sc.free(x, y, spacing, {"CLIFF_ROCK_LARGE", "CLIFF_ROCK_MEDIUM"}) or not sc.clear_of(x, y, 0.3, ("landmark",)):
                continue
            spec = sc.slots[slot]
            height = max(spec["height"][0] * 0.8, min(spec["height"][1], drop * rng.uniform(0.75, 1.0) + 0.4))
            offset = math.radians(downhill)
            px, py = x + 0.35 * math.cos(offset), y + 0.35 * math.sin(offset)
            sc.add(slot, px, py, bottom - 0.45, height, radius, rng, "cliff-face", yaw=downhill + rng.uniform(-20, 20))
            if slot == "CLIFF_ROCK_LARGE" and drop - height > 2.0:      # 높은 바깥 절벽은 위쪽을 한 번 더 덮습니다.
                upper = min(sc.slots["CLIFF_ROCK_MEDIUM"]["height"][1], drop - height + 1.0)
                sc.add("CLIFF_ROCK_MEDIUM", x, y, top - upper - 0.2, upper, radius * 0.7, rng, "cliff-face", yaw=downhill + rng.uniform(-20, 20))

    for x, y in points:
        room = land.at(land.to_ramp, x, y) - 0.4
        bottom, top, downhill = face(land, x, y)
        if room < 0.6 or land.at(land.to_ramp, x, y) > 3.8 or not sc.free(x, y, 1.5, {"CLIFF_ROCK_LARGE", "CLIFF_ROCK_MEDIUM"}):
            continue
        height, radius = sc.sized("CLIFF_ROCK_MEDIUM", rng, limit_radius=min(room, land.at(land.to_walk, x, y) + 1.1))
        spec = sc.slots["CLIFF_ROCK_MEDIUM"]
        height = max(spec["height"][0] * 0.7, min(spec["height"][1], (top - bottom) * rng.uniform(0.7, 0.95) + 0.3))
        sc.add("CLIFF_ROCK_MEDIUM", x, y, bottom - 0.45, height, radius, rng, "cliff-face", yaw=downhill + rng.uniform(-20, 20))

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
    for slot, spacing, chance in (("TREE_CLIFF", 7.0, 0.35), ("BUSH", 3.4, 0.55)):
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
    with contextlib.redirect_stdout(io.StringIO()):
        _, ramps = terrain.build(layout, set(layout.get("skippedRamps", [])))
    widths = {e["name"]: e.get("width", terrain.EXIT_WIDTH) for e in layout["baseExits"]}
    for name, start, end in ramps:
        a, b = pixel_to_world(start), pixel_to_world(end)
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
        return (land.is_walk(x, y) and splat_at(land, x, y, 0) > 0.5 and low <= land.at(land.to_edge, x, y) <= high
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
    accept = lambda x, y: (sandy(x, y) and land.at(land.to_edge, x, y) >= 8.0 and land.at(land.to_ramp, x, y) >= 9.0 and reserved_distance(spots, x, y) >= 24.0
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
        if not land.on_map(x, y) or land.at(land.void, x, y) or land.at(land.steep, x, y) or splat_at(land, x, y, 0) < 0.55:
            return False
        ring = land.around(x, y, 2.15)
        if max(ring) - min(ring) > 0.22:
            return False
        return sum(splat_at(land, x + 1.7 * math.cos(i * math.pi / 4), y + 1.7 * math.sin(i * math.pi / 4), 0) > 0.45 for i in range(8)) >= 7

    for x, y in candidates(rng, fits, step=1.1):
        if not sc.free(x, y, 2.4, {"GRASS_PATCH"}) or not sc.free(x, y, 2.3, {"BOULDER_OBSTACLE", "ROCK_PILE"}):
            continue
        if clumps(x, y, 29) < 0.34 and rng.random() < 0.6:
            continue
        height, radius = sc.sized("GRASS_PATCH", rng)
        base = land.at(land.base, x, y)
        variant = 3 if clumps(x, y, 31) > 0.62 and not base else 1 if clumps(x, y, 37) > 0.6 else 2 if clumps(x, y, 43) > 0.5 else 0
        height *= 1.3 if variant == 3 else 0.85 if base else 1.0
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
            downhill = math.radians(face(land, o["x"], o["y"])[2])
            down, side = (math.cos(downhill), math.sin(downhill)), (-math.sin(downhill), math.cos(downhill))
            lush = 1.0 if clumps(o["x"], o["y"], 47) > 0.46 else 0.4
            at = lambda along, across: (o["x"] + down[0] * along + side[0] * across, o["y"] + down[1] * along + side[1] * across)
            if rng.random() < 0.75 * lush:                  # 바위 윗면과 절벽이 만나는 틈
                across = rng.uniform(-0.6, 0.6) * o["r"]
                for k in range(1, 22):
                    x, y = at(-k * 0.2, across)
                    if land.height(x, y) >= o["z"] + o["h"] * 0.72:
                        sprout(x, y, land.height(x, y) - 0.15, at(-k * 0.2 - 1.6, across))
                        break
            for sign in (-1, 1):                            # 옆 바위와의 틈
                if rng.random() < 0.4 * lush:
                    x, y = at(rng.uniform(0.0, 0.6), sign * o["r"] * rng.uniform(0.75, 0.95))
                    if not land.is_void(x, y):
                        sprout(x, y, land.height(x, y) - 0.1, at(-2.5, 0.0), 0.85)
            for _ in range(2):                              # 밑동
                if rng.random() < 0.52 * lush:
                    x, y = at(o["r"] * rng.uniform(0.65, 1.0) + 0.2, rng.uniform(-1.0, 1.0) * o["r"])
                    if not land.is_void(x, y) and not land.at(land.steep, x, y):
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

    clear = lambda x, y: land.at(land.to_edge, x, y) >= 2.0 and land.at(land.to_ramp, x, y) >= 3.0 and reserved_distance(spots, x, y) >= 11.0
    scatter("ROCK_SMALL", clear, 6.5, 230, lambda x, y: 0.9 if clumps(x, y, 5) > 0.56 else 0.08)
    for item in sc.items:
        if item["slot"] == "ROCK_SMALL" and item["variant"] == 2 and grass_at(item["x"], item["y"], 0) > 0.35:
            item["variant"] = rng.randrange(2)
    scatter("DEADWOOD", lambda x, y: 1.0 <= land.at(land.to_edge, x, y) <= 4.0 and land.at(land.to_ramp, x, y) >= 3.0 and reserved_distance(spots, x, y) >= 11.0, 11.0, 60, lambda x, y: 0.5)
    # 풀 포기는 풀밭 패치가 못 덮는 가장자리·비탈을 채우고, 패치 위에는 드문드문 올려 높낮이를 만듭니다.
    scatter("GRASS_TUFT", lambda x, y: grass_at(x, y, 0) > 0.35, 1.05, 1900,
            lambda x, y: 0.9 if sc.free(x, y, 1.9, {"GRASS_PATCH"}) else (0.3 if clumps(x, y, 7) > 0.56 else 0.025), ground=any_ground, step=1.0)
    scatter("FLOWER_PATCH", lambda x, y: grass_at(x, y, 0) > 0.55, 1.4, 170, lambda x, y: 0.8 if clumps(x, y, 11) > 0.58 else 0.02)
    scatter("DRY_GRASS", lambda x, y: grass_at(x, y, 0) <= 0.35 and grass_at(x, y, 3) > 0.5, 1.25, 480,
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
        elif land.is_walk(o["x"], o["y"]) and land.at(land.to_edge, o["x"], o["y"]) > 2.5 and o["slot"] != "REED_TALL" and o["h"] > 0.85:
            problems.append(f"{o['id']} {o['slot']} ({o['zone']}): 열린 바닥에 충돌 없는 높은 장식(h={o['h']})")
    hiding = sum(1 for o in sc.items if o["h"] > 2.5 and land.hidden_depth(o["x"], o["y"], o["z"] + o["h"], o["r"]) > hide_allowed(sc.slots[o["slot"]]))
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
    order = sorted(sc.slots, key=lambda s: {"backdrop": 0, "vegetation": 1, "rock": 2, "ground": 3, "prop": 4, "obstacle": 5, "landmark": 6}[sc.slots[s]["group"]])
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
    reference = (f'<image id="reference" href="../map_reference.webp" x="{(REACH - HALF) * scale:.1f}" y="{(terrain.PAD / ppm - HALF + REACH) * scale:.1f}" '
                 f'width="{terrain.IMAGE / ppm * scale:.1f}" height="{1478 / ppm * scale:.1f}" opacity="0.55" style="display:none;pointer-events:none"/>')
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
    layout = json.loads((HERE.parent / "map_layout.json").read_text(encoding="utf-8"))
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

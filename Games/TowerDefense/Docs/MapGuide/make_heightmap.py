"""map_layout.json으로 랜드스케이프용 높이맵과 미리보기를 만듭니다. 표준 라이브러리만 씁니다.

사용: python make_heightmap.py [--skip 3,7]    (--skip은 넣지 않을 경사로 후보 번호이며, 주면 json의 skippedRamps를 대신함)
"""
import json
import math
import struct
import sys
import zlib
from collections import deque
from pathlib import Path

HERE = Path(__file__).parent
SIZE = 253                      # 높이맵 한 변의 샘플 수 (252쿼드 = 252m)
IMAGE = 1536                    # 위아래를 덧대 정사각형으로 만든 원본 픽셀 크기
PAD = 29
PIXELS_PER_METER = IMAGE / 252

# 8비트 빨강 값. 엔진은 0~255를 0~100m로 읽습니다.
OUTSIDE, LOW, HIGH, BASE = 0, 10, 20, 30     # 층 하나는 약 4m (ScalePolicy.md)
METERS = 100 / 255

THIN_RADIUS = 3                 # slivers 둘레에서, 반지름이 이만큼인 원이 들어가지 않는 가느다란 고지대는 저지대로 깎습니다.
THIN_REACH = 12.0               # slivers에 적은 점에서 깎기가 미치는 거리(m)
RAMP_LENGTH = 12.0              # 층 하나(약 4m)
RAMP_WIDTH = 12.0               # 경사로 기본 너비. 본진 출구는 map_layout.json의 width로 따로 정합니다.
EXIT_WIDTH = RAMP_WIDTH
RAMP_LANDING = 3.0              # 경사로 위아래에 같은 너비로 까는 평지(m). 둥글린 층 경계를 덮습니다.
RAMP_EDGE = 1.0                 # 경사로 옆면이 바뀌는 폭(m). 1m 격자에서 직선이 계단으로 보이지 않게 합니다.
FIT_ANGLE = 30                  # 층 경계에 직각이 되도록 돌려 보는 범위(도)
FIT_SHIFT = 5.0                 # 층 경계를 찾아 앞뒤로 옮겨 보는 범위(m)
ROUND_EXTRA = 6.0               # 둥근 입구(map_layout.json의 round)는 경사로를 이만큼 길게 합니다(m).
ROUND_CREST = 3.0               # 둥근 입구의 윗선 가운데가 본진 안으로 들어가는 깊이(m)
ROUND_TOE = 6.0                 # 둥근 입구의 아랫선 가운데가 더 뻗는 길이(m)
ROUND_EASE = 5.0                # 위아래 꺾임을 둥글게 잇는 길이(m)
ROUND_SHOULDER = 2.5            # 걷는 너비 바깥으로 옆면을 둥글게 내리는 폭(m)
EXIT_NOTCH = 1.0                # 본진 출구의 윗선을 본진 가장자리에서 안쪽으로 넣는 거리(m)
WALK_STEP = math.tan(math.radians(40.0))   # 이웃 샘플(1m) 사이에서 걸어갈 수 있는 높이 차


CLIFF_SIGMA = 2.2               # 층 윤곽을 둥글게 만드는 블러(m)
CLIFF_GAIN = 1.5                # 둥글린 윤곽에서 절벽을 다시 세우는 정도. 클수록 가파릅니다.


def rounded_outline(polygon, passes=3):
    """모서리를 깎아 다각형을 곡선에 가깝게 만듭니다(Chaikin)."""
    for _ in range(passes):
        polygon = [[a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]
                   for a, b in zip(polygon, polygon[1:] + polygon[:1]) for t in (0.25, 0.75)]
    return polygon


def blur(grid, sigma):
    reach = int(sigma * 3) + 1
    weights = [math.exp(-i * i / (2 * sigma * sigma)) for i in range(-reach, reach + 1)]
    total = sum(weights)
    for _ in range(2):          # 가로, 세로 순서로 한 번씩(행과 열을 뒤집습니다)
        grid = [[sum(w * row[max(0, min(SIZE - 1, i + k - reach))] for k, w in enumerate(weights)) / total
                 for i in range(SIZE)] for row in grid]
        grid = [list(column) for column in zip(*grid)]
    return grid


def write_dds(path, grid):
    """높이(m)를 R32_FLOAT DDS로 씁니다. 8비트 PNG와 달리 경사로에 계단이 생기지 않습니다."""
    header = struct.pack("<4s7I44x", b"DDS ", 124, 0x100F, SIZE, SIZE, SIZE * 4, 0, 1)
    header += struct.pack("<2I4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
    header += struct.pack("<5I", 0x1000, 0, 0, 0, 0) + struct.pack("<5I", 41, 3, 0, 1, 0)
    path.write_bytes(header + b"".join(struct.pack(f"<{SIZE}f", *(v * METERS for v in row)) for row in grid))


def soften(grid):
    """층 윤곽을 크게 둥글리되 절벽의 가파름은 유지합니다. 경사로는 그 뒤에 따로 찍습니다.

    층마다 '그 층 이상인 곳'을 따로 흐린 뒤 다시 또렷하게 세워서 쌓습니다.
    """
    cliffs = [[0.0] * SIZE for _ in range(SIZE)]
    levels = (OUTSIDE, LOW, HIGH, BASE)
    for below, above in zip(levels, levels[1:]):
        cover = blur([[1.0 if value >= (below + above) / 2 else 0.0 for value in row] for row in grid], CLIFF_SIGMA)
        for row in range(SIZE):
            for column in range(SIZE):
                t = max(0.0, min(1.0, (cover[row][column] - 0.5) * CLIFF_GAIN + 0.5))
                cliffs[row][column] += (above - below) * t * t * (3 - 2 * t)
    return cliffs


def inside(point, polygon):
    x, y = point
    result = False
    for (ax, ay), (bx, by) in zip(polygon, polygon[1:] + polygon[:1]):
        if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay):
            result = not result
    return result


def to_pixel(column, row):
    return column * PIXELS_PER_METER, row * PIXELS_PER_METER - PAD


def nearest_edge(point, polygons):
    best = None
    for polygon in polygons:
        for a, b in zip(polygon, polygon[1:] + polygon[:1]):
            dx, dy = b[0] - a[0], b[1] - a[1]
            t = max(0.0, min(1.0, ((point[0] - a[0]) * dx + (point[1] - a[1]) * dy) / (dx * dx + dy * dy)))
            q = (a[0] + t * dx, a[1] + t * dy)
            distance = math.dist(point, q)
            if best is None or distance < best[0]:
                length = math.hypot(dx, dy)
                normal = (-dy / length, dx / length)
                if inside((q[0] + normal[0] * 3, q[1] + normal[1] * 3), polygon):
                    normal = (-normal[0], -normal[1])
                best = (distance, q, normal)
    return best


def trim_slivers(grid, points):
    """블러에 뭉개져 걸어 오를 수 있는 비탈이 되는, 저지대 사이의 가느다란 고지대 꼬리를 깎습니다.

    좁은 고지대 길목까지 끊으면 안 되므로 map_layout.json의 slivers(픽셀 좌표) 둘레에서만 깎습니다.
    """
    near = [to_meters(p) for p in points]
    disk = [(c, r) for c in range(-THIN_RADIUS, THIN_RADIUS + 1) for r in range(-THIN_RADIUS, THIN_RADIUS + 1) if c * c + r * r <= THIN_RADIUS * THIN_RADIUS]
    around = lambda column, row: ((column + c, row + r) for c, r in disk if 0 <= column + c < SIZE and 0 <= row + r < SIZE)
    solid = {(column, row) for row in range(SIZE) for column in range(SIZE) if all(grid[r][c] != LOW for c, r in around(column, row))}
    thin = [(column, row) for row in range(SIZE) for column in range(SIZE) if grid[row][column] == HIGH
            and any(math.dist((column, row), p) <= THIN_REACH for p in near) and not any(p in solid for p in around(column, row))]
    for column, row in thin:
        grid[row][column] = LOW
    return len(thin)


def clamp(value):
    return max(0.0, min(1.0, value))


def to_meters(pixel):
    """원본 그림의 픽셀 좌표를 높이맵 샘플 좌표(1 = 1m)로 바꿉니다."""
    return pixel[0] / PIXELS_PER_METER, (pixel[1] + PAD) / PIXELS_PER_METER


def to_image(point):
    return point[0] * PIXELS_PER_METER, point[1] * PIXELS_PER_METER - PAD


def fit_ramp(grid, center, uphill, upper):
    """center 둘레의 층 경계에 직각으로 걸치도록 (경계 위의 중심, 오르막 단위 벡터)를 찾습니다.

    폭 RAMP_WIDTH의 띠 안에서 '앞쪽은 위층, 뒤쪽은 아래층'이라는 반듯한 계단과 가장 덜 어긋나는 자세를 고릅니다.
    """
    cx, cy = center
    near = [(column - cx, row - cy, grid[row][column] >= upper)
            for row in range(max(0, int(cy) - 15), min(SIZE, int(cy) + 16))
            for column in range(max(0, int(cx) - 15), min(SIZE, int(cx) + 16))]
    initial = math.atan2(uphill[1], uphill[0])
    best = None
    for turn in range(-FIT_ANGLE, FIT_ANGLE + 1, 3):
        angle = initial + math.radians(turn)
        ux, uy = math.cos(angle), math.sin(angle)
        strip = [(x * ux + y * uy, high) for x, y, high in near if abs(y * ux - x * uy) <= RAMP_WIDTH / 2]
        for step in range(-int(FIT_SHIFT * 2), int(FIT_SHIFT * 2) + 1):
            shift = step / 2
            window = [(along - shift, high) for along, high in strip if abs(along - shift) <= 7.0]
            if not window:
                continue
            miss = sum(high != (along > 0) for along, high in window) / len(window)
            score = miss + 0.0004 * abs(turn) + 0.001 * abs(shift)
            if best is None or score < best[0]:
                best = (score, (cx + ux * shift, cy + uy * shift), (ux, uy))
    return best[1], best[2]


def ramp_ends(ramp, across):
    """중심선에서 across만큼 떨어진 줄의 (경사 시작, 경사 끝) 거리입니다. 둥근 입구는 양 끝이 호 모양입니다."""
    length, width, rounded = ramp[3], ramp[6], ramp[7]
    if not rounded:
        return 0.0, length
    bulge = max(0.0, 1.0 - (across / (width / 2)) ** 2)
    return -ROUND_CREST * bulge, length + ROUND_TOE * bulge


def ramp_descent(ramp, along, across):
    """경사로 위 한 점이 내려온 비율(0~1)입니다. 둥근 입구는 위아래를 곡선으로 잇습니다."""
    start, end = ramp_ends(ramp, across)
    travelled, span = max(0.0, min(end - start, along - start)), end - start
    if not ramp[7]:
        return travelled / span
    ease = ROUND_EASE
    if travelled < ease:
        distance = travelled * travelled / (2 * ease)
    elif travelled > span - ease:
        distance = span - ease - (span - travelled) ** 2 / (2 * ease)
    else:
        distance = travelled - ease / 2
    return distance / (span - ease)


def stamp_ramp(grid, ramp, protected, hard=False):
    """너비가 일정한 직선 경사로를 찍습니다. 위아래에는 같은 너비의 평지를 이어 붙입니다.

    ramp는 (이름, 윗선 중심, 내리막 단위 벡터, 길이, 위 높이, 아래 높이, 너비, 둥근 입구)이며 좌표는 m입니다. 걷는 너비는 처음부터 끝까지 같습니다.
    hard면 옆면을 섞지 않습니다(갈 수 있는지 검사할 때 씁니다).
    """
    _, top, down, length, upper, lower, width, rounded = ramp
    for row in range(SIZE):
        for column in range(SIZE):
            dx, dy = column - top[0], row - top[1]
            along = dx * down[0] + dy * down[1]
            across = dy * down[0] - dx * down[1]
            start, end = ramp_ends(ramp, across)
            if rounded:
                side = clamp((width / 2 + ROUND_SHOULDER - abs(across)) / ROUND_SHOULDER)
                side = side * side * (3 - 2 * side)
            else:
                side = clamp((width / 2 - abs(across)) / RAMP_EDGE + 0.5)
            cover = (side
                     * clamp((along - start + RAMP_LANDING) / RAMP_EDGE + 0.5)
                     * clamp((end + RAMP_LANDING - along) / RAMP_EDGE + 0.5))
            if hard:
                cover = 1.0 if cover >= 0.5 else 0.0
            if cover == 0.0 or any(inside(to_pixel(column, row), polygon) for polygon in protected):
                continue
            target = upper + (lower - upper) * ramp_descent(ramp, along, across)
            grid[row][column] += (target - grid[row][column]) * cover


def sample(grid, x, y):
    column = max(0, min(SIZE - 1, round(x / PIXELS_PER_METER)))
    row = max(0, min(SIZE - 1, round((y + PAD) / PIXELS_PER_METER)))
    return grid[row][column]


RAMPS = []                      # 마지막 build가 만든 경사로들(스플랫에서 씁니다)


def warp(layout, pixel):
    """map_layout.json의 stretchY만큼 그림 좌표를 위아래로 늘립니다. 설계 파일의 좌표는 늘리기 전 값으로 적습니다."""
    stretch = layout.get("stretchY")
    if not stretch:
        return list(pixel)
    return [pixel[0], stretch["center"] + (pixel[1] - stretch["center"]) * stretch["scale"]]


def warped(layout):
    """좌표를 모두 늘린 layout 사본을 돌려줍니다."""
    result = json.loads(json.dumps(layout))
    if not result.pop("stretchY", None):
        return result
    move = lambda points: [warp(layout, p) for p in points]
    result["playArea"] = move(result["playArea"])
    result["grayLowGround"] = {name: move(points) for name, points in result["grayLowGround"].items()}
    result["voids"] = [move(points) for points in result.get("voids", [])]
    result["slivers"] = move(result.get("slivers", []))
    result["rampCandidates"] = move(result["rampCandidates"])
    for base in result["bases"].values():
        base["center"], base["outline"] = warp(layout, base["center"]), move(base["outline"])
    for exit_ in result["baseExits"]:
        exit_["from"], exit_["to"] = warp(layout, exit_["from"]), warp(layout, exit_["to"])
    return result


def build(layout, skipped):
    layout = warped(layout)
    play = rounded_outline(layout["playArea"], 2)
    low = [rounded_outline(polygon) for polygon in layout["grayLowGround"].values()]
    voids = [rounded_outline(polygon, 2) for polygon in layout.get("voids", [])]
    bases = [base["outline"] for base in layout["bases"].values()]
    grid = [[OUTSIDE] * SIZE for _ in range(SIZE)]
    for row in range(SIZE):
        for column in range(SIZE):
            point = to_pixel(column, row)
            if any(inside(point, void) for void in voids):
                continue
            if any(inside(point, base) for base in bases):
                grid[row][column] = BASE
            elif any(inside(point, polygon) for polygon in low):
                grid[row][column] = LOW
            elif inside(point, play):
                grid[row][column] = HIGH

    print("thin high ground trimmed:", trim_slivers(grid, layout.get("slivers", [])))

    ramps = []                  # (stamp_ramp에 넘길 값, 덮어쓰지 않을 다각형들)
    gaps = []                   # 경사로 옆에서 고지대를 물릴 범위 (윗선 중심, 내리막 방향, 길이, 중심선에서의 거리)
    for number, candidate in enumerate(layout["rampCandidates"], 1):
        if number in skipped:
            continue
        _, edge, uphill = nearest_edge(candidate, low)
        center, up = fit_ramp(grid, to_meters(edge), uphill, HIGH)
        top = (center[0] + up[0] * RAMP_LENGTH / 2, center[1] + up[1] * RAMP_LENGTH / 2)
        ramps.append(((str(number), top, (-up[0], -up[1]), RAMP_LENGTH, HIGH, LOW, RAMP_WIDTH, False), bases))

    for exit_ in layout["baseExits"]:
        outline = layout["bases"][exit_["base"]]["outline"]
        origin, target = exit_["from"], exit_["to"]
        total = math.dist(origin, target)
        direction = ((target[0] - origin[0]) / total, (target[1] - origin[1]) / total)
        edge = tuple(origin)
        step = 0.0
        while inside(edge, outline):
            step += 1.0
            edge = (origin[0] + direction[0] * step, origin[1] + direction[1] * step)
        far = (edge[0] + direction[0] * 20 * PIXELS_PER_METER, edge[1] + direction[1] * 20 * PIXELS_PER_METER)
        end_value = LOW if any(inside(far, polygon) for polygon in low) else HIGH
        length = RAMP_LENGTH * (BASE - end_value) / (HIGH - LOW) + 1.0
        center, up = fit_ramp(grid, to_meters(edge), (-direction[0], -direction[1]), BASE)
        top = (center[0] + up[0] * EXIT_NOTCH, center[1] + up[1] * EXIT_NOTCH)
        width = exit_.get("width", EXIT_WIDTH)
        rounded = exit_.get("round", False)
        length += ROUND_EXTRA if rounded else 0.0
        ramps.append(((exit_["name"], top, (-up[0], -up[1]), length, BASE, end_value, width, rounded), []))
        if "sideGap" in exit_:
            gaps.append((top, (-up[0], -up[1]), length + (ROUND_TOE if rounded else 0.0), width / 2 + exit_["sideGap"]))

    # 경사로 중간 높이가 옆의 고지대와 닿아 옆으로 올라타지 못하도록 틈을 냅니다.
    for top, down, length, reach in gaps:
        for row in range(SIZE):
            for column in range(SIZE):
                dx, dy = column - top[0], row - top[1]
                if (grid[row][column] == HIGH and -RAMP_LANDING <= dx * down[0] + dy * down[1] <= length + RAMP_LANDING
                        and abs(dy * down[0] - dx * down[1]) <= reach):
                    grid[row][column] = LOW

    # 두 본진 어디에서도 걸어갈 수 없는 자투리 평지는 바깥(낭떠러지)으로 돌립니다.
    coarse = [list(row) for row in grid]
    for ramp, protected in ramps:
        stamp_ramp(coarse, ramp, protected, hard=True)
    walk = set()
    for base in layout["bases"].values():
        x, y = base["center"]
        walk |= reachable(coarse, (round(x / PIXELS_PER_METER), round((y + PAD) / PIXELS_PER_METER)))
    stranded = {(column, row) for row in range(SIZE) for column in range(SIZE) if coarse[row][column] != OUTSIDE and (column, row) not in walk}
    removed = lowered = 0
    while stranded:
        pocket = [stranded.pop()]
        rim = set()
        for column, row in pocket:                  # 넓이 우선으로 이어진 자투리를 모읍니다.
            for c in range(max(0, column - 1), min(SIZE, column + 2)):
                for r in range(max(0, row - 1), min(SIZE, row + 2)):
                    if (c, r) in stranded:
                        stranded.remove((c, r))
                        pocket.append((c, r))
                    elif (c, r) in walk or coarse[r][c] == OUTSIDE:
                        rim.add(round(coarse[r][c]))
        # 땅에 완전히 둘러싸인 자투리는 구멍이 생기지 않게 아래층에 합칩니다.
        floor = LOW if OUTSIDE not in rim and LOW in rim else OUTSIDE
        for column, row in pocket:
            if grid[row][column] != floor:
                grid[row][column] = floor
                removed += floor == OUTSIDE
                lowered += floor != OUTSIDE
    print("unreachable samples turned into outside:", removed, "lowered to low ground:", lowered)

    RAMPS[:] = [ramp for ramp, _ in ramps]
    heights = soften(grid)
    for ramp, protected in ramps:
        stamp_ramp(heights, ramp, protected)
    lines = [(name, to_image(top), to_image((top[0] + down[0] * length, top[1] + down[1] * length)))
             for (name, top, down, length, *_), _ in ramps]
    return heights, lines


def reachable(grid, origin):
    seen = {origin}
    queue = deque([origin])
    while queue:
        column, row = queue.popleft()
        for c, r in ((column + 1, row), (column - 1, row), (column, row + 1), (column, row - 1)):
            if 0 <= c < SIZE and 0 <= r < SIZE and (c, r) not in seen and grid[r][c] != OUTSIDE:
                if abs(grid[r][c] - grid[row][column]) * METERS <= WALK_STEP:
                    seen.add((c, r))
                    queue.append((c, r))
    return seen


def write_png(path, width, height, pixels, channels):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    stride = width * channels
    raw = b"".join(b"\x00" + bytes(pixels[y * stride:(y + 1) * stride]) for y in range(height))
    header = struct.pack(">IIBBBBB", width, height, 8, 6 if channels == 4 else 2, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    skipped = None
    if "--skip" in sys.argv:
        skipped = {int(value) for value in sys.argv[sys.argv.index("--skip") + 1].split(",")}
    layout = json.loads((HERE / "map_layout.json").read_text(encoding="utf-8"))
    if skipped is None:
        skipped = set(layout.get("skippedRamps", []))
    grid, ramps = build(layout, skipped)

    write_dds(HERE / "heightmap_253.dds", grid)
    smooth, grid = grid, [[round(value) for value in row] for row in grid]
    write_png(HERE / "heightmap_253.png", SIZE, SIZE, [v for row in grid for value in row for v in (value, value, value)], 3)

    # 미리보기: 층별 색, 절벽은 검정, 걸어서 갈 수 없는 평지는 자주색
    layout = warped(layout)
    north = layout["bases"]["north"]["center"]
    south = layout["bases"]["south"]["center"]
    cell = lambda p: (round(p[0] / PIXELS_PER_METER), round((p[1] + PAD) / PIXELS_PER_METER))
    walk = reachable(grid, cell(south))
    colors = []
    cliffs = 0
    for row in range(SIZE):
        for column in range(SIZE):
            value = grid[row][column]
            if value == OUTSIDE:
                colors.extend((0, 0, 0, 0))
                continue
            steep = any(0 <= c < SIZE and 0 <= r < SIZE and abs(grid[r][c] - value) * METERS > WALK_STEP
                        for c, r in ((column + 1, row), (column - 1, row), (column, row + 1), (column, row - 1)))
            if steep:
                cliffs += 1
                colors.extend((0, 0, 0, 255))
            elif (column, row) not in walk:
                colors.extend((0, 0, 0, 120))
            elif abs(value - LOW) <= 1:
                colors.extend((255, 230, 60, 130))
            elif abs(value - HIGH) <= 1:
                colors.extend((40, 200, 90, 130))
            elif abs(value - BASE) <= 1:
                colors.extend((50, 90, 255, 150))
            else:
                colors.extend((255, 120, 0, 190))
    write_png(HERE / "_levels.png", SIZE, SIZE, colors, 4)

    lines = "".join(
        f'<line x1="{a[0]:.0f}" y1="{a[1]:.0f}" x2="{b[0]:.0f}" y2="{b[1]:.0f}" stroke="#fff" stroke-width="2" stroke-dasharray="6 4"/>'
        f'<text x="{(a[0] + b[0]) / 2:.0f}" y="{(a[1] + b[1]) / 2:.0f}" fill="#fff" stroke="#000" stroke-width="4" paint-order="stroke" font="bold 26px Arial" font-size="26" font-family="Arial" text-anchor="middle">{name}</text>'
        for name, a, b in ramps)
    (HERE / "_preview.html").write_text(
        '<body style="margin:0"><svg width="1536" height="1478" xmlns="http://www.w3.org/2000/svg">'
        '<image href="map_reference.webp" width="1536" height="1478"/>'
        f'<image href="_levels.png" x="{-PIXELS_PER_METER / 2:.2f}" y="{-PAD - PIXELS_PER_METER / 2:.2f}" width="{SIZE * PIXELS_PER_METER:.2f}" height="{SIZE * PIXELS_PER_METER:.2f}" style="image-rendering:pixelated"/>'
        f"{lines}</svg>", encoding="utf-8")

    closed = json.loads(json.dumps(layout))
    closed["baseExits"] = []
    sealed = reachable(build(closed, set(range(1, len(layout["rampCandidates"]) + 1)))[0], cell(south))
    print("cliffs still block without ramps:", cell(north) not in sealed)
    walkable = sum(value != OUTSIDE for row in grid for value in row)
    print(f"ramps {len(ramps)}, cliff samples {cliffs}")
    print("north base reachable from south base:", cell(north) in walk)
    print(f"reachable {len(walk)} of {walkable} play samples ({100 * len(walk) / walkable:.1f}%)")
    for name, a, b in ramps:
        middle = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        ends = [round(sample(grid, *p) * METERS, 1) for p in (a, middle, b)]
        used = cell(middle) in walk
        print(f"  ramp {name:5s} heights {ends} middle reachable {used}")


if __name__ == "__main__":
    main()

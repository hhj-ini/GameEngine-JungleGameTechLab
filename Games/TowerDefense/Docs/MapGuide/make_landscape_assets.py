"""랜드스케이프에 쓸 높이맵, 스플랫맵(임포트된 .masset 포함), 4레이어 재질을 Content에 만듭니다.

먼저 resize_mossy.ps1로 풀 텍스처를 만듭니다. 흙·자갈·모래 레이어는 Content/Textures/Ground의 스캔 에셋을 씁니다.
사용: python make_landscape_assets.py
"""
import contextlib
import heapq
import io
import json
import math
import struct
import sys
import uuid

sys.dont_write_bytecode = True
import make_heightmap as m

CONTENT = m.HERE.parent.parent / "Content"
TEXTURES = CONTENT / "Textures" / "Landscape"
MATERIAL = CONTENT / "Materials" / "Landscape_Ground.masset"
HEIGHT = "heightmap_bases.dds"  # 맵이 가리키는 높이맵. 다른 맵이 쓰는 이전 에셋(heightmap_253·wide, splat_mix·wide)은 그대로 둡니다.
MIDDLE_GRASS = 0.52             # 중지대의 바탕 Grass 비율(나머지는 Sand). 옅은 흙 얼룩을 얹으면 평균이 약 0.5입니다.
MIDDLE_SWING = 0.7              # 중지대 풀·모래 비율이 넓은 간격으로 흔들리는 정도(대부분 ±0.15)
RAMP_MIX = (0.0, 0.8, 0.0, 0.2)     # 경사로의 바탕(Grass, Dirt, Rock, Sand)
RAMP_FADE = 11.0                # 경사로 흙이 위아래 평지로 번져 사라지는 길이(m)
TRAIL_MIX = (0.0, 0.85, 0.0, 0.15)  # 경사로를 잇는 흐린 길
TRAIL_GRASS, TRAIL_SAND = 0.46, 0.33    # 길이 가장 또렷할 때 풀 바닥·모래 바닥을 덮는 비율
TRAIL_REACH = 5.0               # 길 가운데에서 흙이 옅어져 사라지는 거리(m)
SOFT = {"base": 0.26, "middle": 0.26, "ramp": 0.26}     # 얼룩 경계가 번지는 폭. 없으면 0.10
BASE_EDGE = 0.35                # 본진 높이에서 이만큼 내려가면 풀을 완전히 끊습니다(m).
SPLAT = "splat_bases.png"       # 맵(Maps/Map.masset)이 가리키는 스플랫맵
LIT_SHADER = "6D414341-5753-4844-8000-000000000001"
LAYERS = (                      # (이름, 색, 노멀, m당 반복). 원본 스캔보다 크게 늘려 반복이 덜 보이게 합니다.
    ("Grass", "Textures/MossyStone/Grass_BaseColor.jpg", "Textures/MossyStone/Normal.jpg", 0.33),
    ("Dirt", "Textures/Ground/T_Soil_D.masset", "Textures/Ground/T_Soil_N.masset", 0.31),
    ("Rock", "Textures/Ground/T_Gravel_D.masset", "Textures/Ground/T_Gravel_N.masset", 0.24),
    ("Sand", "Textures/Ground/T_Sand_D.masset", "Textures/Ground/T_Sand_N.masset", 0.29),
)
GRASS, DIRT, ROCK, SAND = range(4)
# 지면 종류별 얼룩: (덮는 레이어, 덮는 면적 비율, 진하기, 얼룩 크기(m), 난수 씨앗)
BLOTCHES = {
    "base": ((DIRT, 0.13, 0.40, 15.0, 1), (SAND, 0.08, 0.26, 9.0, 2)),
    "middle": ((DIRT, 0.12, 0.36, 11.0, 5),),
    "low": ((DIRT, 0.24, 0.80, 13.0, 8), (ROCK, 0.15, 0.75, 7.5, 9), (GRASS, 0.09, 0.60, 6.0, 10), (SAND, 0.20, 0.90, 5.0, 11)),
    "ramp": ((ROCK, 0.10, 0.30, 7.0, 12), (SAND, 0.22, 0.32, 9.0, 13)),
    "rock": ((DIRT, 0.24, 0.60, 8.0, 14), (SAND, 0.10, 0.45, 6.0, 15)),
}


def clamp(value):
    return max(0.0, min(1.0, value))


def value_noise(x, y):
    """격자 난수를 부드럽게 보간한 0~1 값입니다. 항상 같은 결과를 냅니다."""
    c, r = math.floor(x), math.floor(y)
    ax, ay = x - c, y - r
    ax, ay = ax * ax * (3 - 2 * ax), ay * ay * (3 - 2 * ay)

    def corner(i, j):
        n = (i * 374761393 + j * 668265263) & 0xFFFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
        return (n ^ (n >> 16)) / 0xFFFFFFFF

    upper = corner(c, r) * (1 - ax) + corner(c + 1, r) * ax
    lower = corner(c, r + 1) * (1 - ax) + corner(c + 1, r + 1) * ax
    return upper * (1 - ay) + lower * ay


def patches(x, y):
    """큰 얼룩, 중간 얼룩, 잔무늬를 겹친 노이즈입니다."""
    return 0.55 * value_noise(x / 17, y / 17) + 0.30 * value_noise(x / 7 + 31, y / 7) + 0.15 * value_noise(x / 3, y / 3 + 57)


def blotch_cover():
    """지면 종류별 얼룩이 샘플마다 얼마나 덮이는지(0~1) 미리 구합니다. 경계는 흔들어 둥근 점무늬가 되지 않게 합니다."""
    covers = {}
    for kind, entries in BLOTCHES.items():
        for layer, share, strength, size, seed in entries:
            values = []
            for r in range(m.SIZE):
                for c in range(m.SIZE):
                    x = c + 3.4 * (value_noise(c / 6.5 + seed * 11.3, r / 6.5) - 0.5)
                    y = r + 3.4 * (value_noise(c / 6.5, r / 6.5 + seed * 7.7) - 0.5)
                    values.append(0.62 * value_noise(x / size + seed * 19.1, y / size) + 0.24 * value_noise(x / size * 2.3, y / size * 2.3 + seed * 5.3)
                                  + 0.14 * value_noise(x / 2.1 + seed, y / 2.1))
            edge = sorted(values)[int(len(values) * (1 - share))]
            covers[(kind, seed)] = [clamp((v - edge) / SOFT.get(kind, 0.10) + 0.5) for v in values]
    return covers


def dapple(kind, base, covers, index):
    """바탕 가중치 위에 얼룩을 차례로 얹습니다."""
    weights = list(base)
    for layer, _, strength, _, seed in BLOTCHES[kind]:
        amount = strength * covers[(kind, seed)][index]
        if amount > 0:
            weights = [w * (1 - amount) + (amount if i == layer else 0.0) for i, w in enumerate(weights)]
    return weights


def smooth(t):
    t = clamp(t)
    return t * t * (3 - 2 * t)


def ramp_field(height):
    """샘플마다 경사로 흙을 얼마나 칠할지(0~1)입니다. 경사로 위는 1이고, 위아래 평지로는 부채꼴로 벌어지며 울퉁불퉁하게 옅어집니다."""
    field = [0.0] * (m.SIZE * m.SIZE)
    for ramp in m.RAMPS:
        _, top, down, length, upper, lower, width, _ = ramp
        cx, cy = top[0] + down[0] * length / 2, top[1] + down[1] * length / 2
        reach = int(max(width, length) / 2 + RAMP_FADE + 12)
        for r in range(max(0, int(cy) - reach), min(m.SIZE, int(cy) + reach + 1)):
            for c in range(max(0, int(cx) - reach), min(m.SIZE, int(cx) + reach + 1)):
                dx, dy = c - top[0], r - top[1]
                along, across = dx * down[0] + dy * down[1], dy * down[0] - dx * down[1]
                start, end = m.ramp_ends(ramp, across)
                beyond, level = (start - along, upper) if along < start else (along - end, lower) if along > end else (0.0, None)
                wobble = 5.5 * (value_noise(c / 5.5 + 3, r / 5.5) - 0.5) + 2.4 * (value_noise(c / 2.2, r / 2.2 + 9) - 0.5)
                lateral = abs(across) + wobble * min(1.0, beyond / 4) - (width / 2 + 0.22 * beyond)
                amount = smooth(0.5 - lateral / (1.8 + 0.5 * beyond))
                if beyond:
                    near = clamp((1.2 - abs(height[r][c] - level * m.METERS)) / 0.5)
                    amount *= (1 - smooth((beyond + wobble) / RAMP_FADE)) * near
                field[r * m.SIZE + c] = max(field[r * m.SIZE + c], amount)
    return field


def trail_paths(height):
    """층마다 이어진 평지에서 경사로 입구(본진은 중심도)를 가장 짧게 잇는 길들을 점 목록으로 돌려줍니다."""
    layout = json.loads((m.HERE / "map_layout.json").read_text(encoding="utf-8"))
    size = m.SIZE
    steps = [(dx, dy, math.hypot(dx, dy)) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy]
    paths = []
    for value in (m.LOW, m.HIGH, m.BASE):
        level = value * m.METERS
        flat = {(c, r) for r in range(size) for c in range(size) if abs(height[r][c] - level) < 0.45}
        edge = {cell: 1.0 for cell in flat if any((cell[0] + dx, cell[1] + dy) not in flat for dx, dy, _ in steps)}
        queue = [(1.0, cell) for cell in edge]
        heapq.heapify(queue)
        while queue:
            d, (c, r) = heapq.heappop(queue)
            for dx, dy, cost in steps:
                cell = (c + dx, r + dy)
                if cell in flat and d + cost < edge.get(cell, math.inf) and d < 6:
                    edge[cell] = d + cost
                    heapq.heappush(queue, (d + cost, cell))
        weight = {(c, r): 1 + 3.2 * clamp((5.5 - edge.get((c, r), 6.0)) / 5.5) + 1.8 * value_noise(c / 11 + 40, r / 11) for c, r in flat}

        def snap(x, y, reach=8.0):
            found = min(((math.hypot(c - x, r - y), c, r) for r in range(int(y - reach), int(y + reach) + 1) for c in range(int(x - reach), int(x + reach) + 1)
                         if (c, r) in flat and edge.get((c, r), 6.0) >= 2.0), default=None)
            return (found[1], found[2]) if found else None

        ends = []
        for ramp in m.RAMPS:
            _, top, down, _, upper, lower, _, _ = ramp
            start, end = m.ramp_ends(ramp, 0.0)
            for height_value, along in ((upper, start - 4.5), (lower, end + 4.5)):
                if height_value == value:
                    ends.append(snap(top[0] + down[0] * along, top[1] + down[1] * along))
        if value == m.BASE:
            ends += [snap(*m.to_meters(m.warp(layout, base["center"])), 12.0) for base in layout["bases"].values()]
        ends = sorted({e for e in ends if e})
        searched = {}
        for origin in ends:
            distance, parent = {origin: 0.0}, {}
            queue = [(0.0, origin)]
            while queue:
                d, (c, r) = heapq.heappop(queue)
                if d > distance[(c, r)]:
                    continue
                for dx, dy, cost in steps:
                    cell = (c + dx, r + dy)
                    if cell in flat and d + cost * weight[cell] < distance.get(cell, math.inf):
                        distance[cell] = d + cost * weight[cell]
                        parent[cell] = (c, r)
                        heapq.heappush(queue, (distance[cell], cell))
            searched[origin] = (distance, parent)
        waiting = set(ends)
        while waiting:                                  # 이어진 평지마다 최소 신장 트리를 만듭니다.
            joined = {waiting.pop()}
            while True:
                links = [(searched[a][0][b], a, b) for a in joined for b in waiting if b in searched[a][0]]
                if not links:
                    break
                _, a, b = min(links)
                path = [b]
                while path[-1] != a:
                    path.append(searched[a][1][path[-1]])
                for _ in range(10):                     # 8방향 계단을 부드러운 곡선으로 폅니다.
                    path = [path[0]] + [tuple((path[i - 1][k] + 2 * path[i][k] + path[i + 1][k]) / 4 for k in (0, 1)) for i in range(1, len(path) - 1)] + [path[-1]]
                paths.append(path)
                joined.add(b)
                waiting.remove(b)
    return paths


def trail_distance(grid):
    """샘플마다 가장 가까운 흐린 길까지의 거리(m)입니다. 7m보다 멀면 무한대입니다. grid는 make_heightmap.build의 높이입니다."""
    height = [[v * m.METERS for v in row] for row in grid]
    field = [math.inf] * (m.SIZE * m.SIZE)
    for path in trail_paths(height):
        for (ax, ay), (bx, by) in zip(path, path[1:]):
            dx, dy = bx - ax, by - ay
            length = dx * dx + dy * dy
            for r in range(max(0, int(min(ay, by) - 7)), min(m.SIZE, int(max(ay, by) + 8))):
                for c in range(max(0, int(min(ax, bx) - 7)), min(m.SIZE, int(max(ax, bx) + 8))):
                    t = clamp(((c - ax) * dx + (r - ay) * dy) / length) if length else 0.0
                    d = math.hypot(c - ax - dx * t, r - ay - dy * t)
                    if d < 7.0 and d < field[r * m.SIZE + c]:
                        field[r * m.SIZE + c] = d
    return field


def trail_amount(distance, c, r):
    """길이 이 샘플을 덮는 정도(0~1)입니다. 폭이 흔들리고, 군데군데 거의 사라져 얼핏 보입니다."""
    if distance > 7.0:
        return 0.0
    core = smooth((TRAIL_REACH - distance - 2.2 * (value_noise(c / 3.2 + 70, r / 3.2) - 0.5)) / (TRAIL_REACH - 0.8))
    return core * (0.5 + 0.5 * smooth((value_noise(c / 13 + 11, r / 13 + 5) - 0.28) / 0.42))


def splatmap(grid):
    """채널: R=Grass(본진 윗면, 중지대 대부분), G=Dirt(경사로·비탈), B=Rock(바깥·절벽), A=Sand(저지대, 중지대 일부).

    지면 종류마다 BLOTCHES의 옅은 얼룩을 겹치고, 경사로 입구를 잇는 흐린 길과 경사로 흙의 번짐을 그 위에 칠합니다.
    """
    low, high, base = (v * m.METERS for v in (m.LOW, m.HIGH, m.BASE))
    height = [[v * m.METERS for v in row] for row in grid]
    pixels = bytearray()
    covers = blotch_cover()
    trails, roads = trail_distance(grid), ramp_field(height)
    for r in range(m.SIZE):
        for c in range(m.SIZE):
            h = height[r][c]
            dx = (height[r][min(m.SIZE - 1, c + 1)] - height[r][max(0, c - 1)]) / 2
            dy = (height[min(m.SIZE - 1, r + 1)][c] - height[max(0, r - 1)][c]) / 2
            slope = math.degrees(math.atan(math.hypot(dx, dy)))
            water = clamp((low * 0.4 - h) / 0.8 + 0.5)             # 바깥 바닥과 절벽 밑동
            cliff = clamp((slope - 28) / 14) * (1 - water)
            ramp = clamp((slope - 5) / 7) * (1 - cliff - water)
            flat = 1 - water - cliff - ramp
            top = clamp((h - (base - BASE_EDGE)) / 0.25)           # 본진 윗면이면 1
            platform = clamp((h - (high + base) / 2) / 1.0 + 0.5)
            upper = clamp((h - (low + high) / 2) / 1.5 + 0.5)
            middle = flat * (1 - platform) * upper
            lowland = flat * (1 - platform) * (1 - upper)
            index = r * m.SIZE + c
            swing = 0.65 * value_noise(c / 17 + 5, r / 17 + 61) + 0.35 * value_noise(c / 5.5 + 23, r / 5.5) - 0.5
            grass = clamp(MIDDLE_GRASS + MIDDLE_SWING * swing)
            zones = (
                ("base", flat * platform * top + ramp * top, (1.0, 0.0, 0.0, 0.0)),
                ("ramp", flat * platform * (1 - top) + ramp * (1 - top), RAMP_MIX),
                ("middle", middle, (grass, 0.0, 0.0, 1 - grass)),
                ("low", lowland, (0.0, 0.0, 0.0, 1.0)),
                ("rock", cliff + water, (0.0, 0.0, 1.0, 0.0)),
            )
            weights = [0.0] * 4
            for kind, amount, base_mix in zones:
                if amount > 1e-4:
                    weights = [w + amount * v for w, v in zip(weights, dapple(kind, base_mix, covers, index))]
            path = trail_amount(trails[index], c, r) * (TRAIL_GRASS * (flat * platform * top + middle) + TRAIL_SAND * lowland)
            if path > 0:
                weights = [w + (p - w) * path for w, p in zip(weights, TRAIL_MIX)]
            on = roads[index]
            if on > 0:
                road = dapple("ramp", RAMP_MIX, covers, index)
                target = [v * (1 - cliff - water) + (cliff + water if i == ROCK else 0.0) for i, v in enumerate(road)]
                weights = [w + (p - w) * on for w, p in zip(weights, target)]
            total = sum(weights)
            weights = [w / total for w in weights]
            values = [round(w * 255) for w in weights]
            largest = values.index(max(values))
            values[largest] += 255 - sum(values)
            pixels.extend(values)
    return pixels


def update_texture_asset(path, pixels):
    """임포트된 텍스처 에셋(.masset)의 픽셀만 바꿉니다. GUID와 썸네일, 형식은 그대로 둡니다.

    엔진은 높이맵을 .dds가 아니라 이 에셋에서 읽습니다. pixels는 R32F면 float 바이트, 8비트면 RGBA 바이트입니다.
    """
    if not path.exists():
        return
    data = bytearray(path.read_bytes())
    version, kind, size = struct.unpack_from("<IIQ", data, 8)
    if data[:8] != b"MACAWAST" or version != 3 or kind != 3:
        raise SystemExit(f"예상한 텍스처 에셋이 아닙니다: {path}")
    width, height = struct.unpack_from("<2I", data, 44)
    start = 44 + 18                                             # 에셋 머리말 + 크기·형식·플래그·DDS 길이
    length = struct.unpack_from("<I", data, start - 4)[0]
    mips = struct.unpack_from("<I", data, start + 28)[0]
    dxgi = struct.unpack_from("<I", data, start + 128)[0]
    if (width, height) != (m.SIZE, m.SIZE) or data[start:start + 4] != b"DDS " or dxgi not in (41, 91):
        raise SystemExit(f"예상한 {m.SIZE}x{m.SIZE} DDS가 아닙니다: {path}")
    floats = dxgi == 41
    level = list(struct.unpack(f"<{width * height}f", pixels)) if floats else bytearray(pixels)
    if not floats:
        level[0::4], level[2::4] = level[2::4], level[0::4]     # DXGI 91은 BGRA 순서
    channels = 1 if floats else 4
    chain = bytearray()
    for index in range(mips):                                   # 밉은 2x2 평균으로 만듭니다.
        chain += struct.pack(f"<{len(level)}f", *level) if floats else bytes(level)
        w, h = max(1, width >> index), max(1, height >> index)
        nw, nh = max(1, w >> 1), max(1, h >> 1)
        smaller = []
        for y in range(nh):
            for x in range(nw):
                for k in range(channels):
                    total = sum(level[(min(h - 1, y * 2 + j) * w + min(w - 1, x * 2 + i)) * channels + k] for i in (0, 1) for j in (0, 1))
                    smaller.append(total / 4 if floats else (total + 2) // 4)
        level = smaller
    if len(chain) != length - 148:
        raise SystemExit(f"밉 크기가 다릅니다: {path}")
    data[start + 148:start + length] = chain
    path.write_bytes(bytes(data))


def create_texture_asset(path, template):
    """같은 형식의 기존 텍스처 에셋을 본떠 새 이름의 에셋을 만듭니다. GUID는 이름에서 새로 뽑습니다."""
    if path.exists():
        return
    data = bytearray(template.read_bytes())
    data[24:40] = uuid.uuid5(uuid.NAMESPACE_URL, "macaw/tower-defense/terrain/" + path.name).bytes_le
    path.write_bytes(bytes(data))


def text(value):
    data = value.encode("utf-8")
    return struct.pack("<I", len(data)) + data


def material():
    """FMaterialAssetData 버전 8(지형 레이어 포함, 그래프 없음)을 씁니다."""
    color = lambda *v: struct.pack("<4f", *v)
    payload = struct.pack("<I", 8) + text(MATERIAL.stem) + struct.pack("<?", False)
    payload += text(LIT_SHADER) + color(1, 1, 1, 1) + text("") + text("")
    payload += struct.pack("<3f?", 0.08, 16.0, 1.0, False)
    payload += color(1, 1, 1, 1) + color(1, 1, 1, 1) + color(0, 0, 0, 1) + color(0, 0, 0, 1) + struct.pack("<f", 0.0)
    payload += text("") * 3 + struct.pack("<I", 0)          # 불투명
    payload += struct.pack("<I", 4)
    for layer, color_path, normal_path, tiles in LAYERS:
        payload += text(layer) + text(color_path) + text(normal_path) + struct.pack("<f", tiles)
    return b"MACAWAST" + struct.pack("<IIQ", 1, 4, len(payload)) + payload


def main():
    layout = json.loads((m.HERE / "map_layout.json").read_text(encoding="utf-8"))
    with contextlib.redirect_stdout(io.StringIO()):
        grid, _ = m.build(layout, set(layout.get("skippedRamps", [])))
    TEXTURES.mkdir(parents=True, exist_ok=True)
    m.write_dds(TEXTURES / HEIGHT, grid)
    create_texture_asset(TEXTURES / (HEIGHT + ".masset"), TEXTURES / "heightmap_253.dds.masset")
    update_texture_asset(TEXTURES / (HEIGHT + ".masset"), (TEXTURES / HEIGHT).read_bytes()[148:])
    pixels = splatmap(grid)
    m.write_png(TEXTURES / SPLAT, m.SIZE, m.SIZE, pixels, 4)
    create_texture_asset(TEXTURES / (SPLAT + ".masset"), TEXTURES / "splat_mix.png.masset")
    update_texture_asset(TEXTURES / (SPLAT + ".masset"), bytes(pixels))
    for _, color_path, normal_path, _ in LAYERS:
        for reference in (color_path, normal_path):
            if not (CONTENT / reference).is_file():
                raise SystemExit(f"레이어 텍스처가 없습니다: {reference}")
    if not MATERIAL.exists():          # 에디터에서 바꾼 재질은 덮어쓰지 않습니다.
        MATERIAL.write_bytes(material())
    totals = [sum(pixels[i::4]) / 255 / m.SIZE ** 2 for i in range(4)]
    print("layer share (grass, dirt, rock, sand):", [f"{t:.1%}" for t in totals])


if __name__ == "__main__":
    main()

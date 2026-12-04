"""높이맵과 크기 정책(../ScalePolicy.md)의 건물·캐릭터를 3D로 그려 확인합니다. 엔진 렌더가 아닙니다.

지형 모양만 높이맵의 것이며 색, 그림자, 나무, 바위산은 이 그림에만 있는 장식입니다.
사용: python render_map.py    (표준 라이브러리만 쓰며 몇 분 걸립니다)
"""
import json
import math
import random
import sys

sys.dont_write_bytecode = True
import make_heightmap as m

LIGHT = (-0.55, 0.30, 0.78)
HAZE = (138, 178, 176)
HQ, BARRACKS, TOWER, WALL = (86, 122, 205), (206, 164, 84), (186, 82, 70), (206, 204, 192)
ROOF = (62, 70, 86)
SMALL, MEDIUM, LARGE = (250, 224, 92), (240, 142, 48), (206, 70, 180)
SUPERSAMPLE = 2


def load():
    layout = json.loads((m.HERE / "map_layout.json").read_text(encoding="utf-8"))
    grid, _ = m.build(layout, set(layout.get("skippedRamps", [])))
    return layout, [[value * m.METERS for value in row] for row in grid]


def meters(land, x, y):
    x, y = max(0.0, min(m.SIZE - 1.001, x)), max(0.0, min(m.SIZE - 1.001, y))
    c, r = int(x), int(y)
    ax, ay = x - c, y - r
    upper = land[r][c] * (1 - ax) + land[r][c + 1] * ax
    lower = land[r + 1][c] * (1 - ax) + land[r + 1][c + 1] * ax
    return upper * (1 - ay) + lower * ay


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


class Noise:
    def __init__(self, seed):
        generator = random.Random(seed)
        self.table = [generator.random() for _ in range(4096)]

    def at(self, x, y):
        c, r = math.floor(x), math.floor(y)
        ax, ay = x - c, y - r
        ax, ay = ax * ax * (3 - 2 * ax), ay * ay * (3 - 2 * ay)
        v = lambda i, j: self.table[(i * 71 + j * 263) % 4096]
        return (v(c, r) * (1 - ax) + v(c + 1, r) * ax) * (1 - ay) + (v(c, r + 1) * (1 - ax) + v(c + 1, r + 1) * ax) * ay


def distance_to_land(land):
    """각 샘플에서 땅까지의 거리(m, 8방향 근사)입니다."""
    far = 99.0
    result = [[0.0 if value > 0.3 else far for value in row] for row in land]
    for order, steps in ((range(m.SIZE), ((-1, 0), (0, -1), (-1, -1), (1, -1))),
                         (range(m.SIZE - 1, -1, -1), ((1, 0), (0, 1), (1, 1), (-1, 1)))):
        for r in order:
            for c in order:
                for dx, dy in steps:
                    x, y = c + dx, r + dy
                    if 0 <= x < m.SIZE and 0 <= y < m.SIZE:
                        result[r][c] = min(result[r][c], result[y][x] + math.hypot(dx, dy))
    return result


def shade(color, normal, lit=1.0, occlusion=1.0):
    sun = max(0.0, sum(normal[i] * LIGHT[i] for i in range(3))) * lit
    sky = 0.5 + 0.5 * normal[2]
    return tuple(color[i] * occlusion * (sun * (1.02, 0.96, 0.86)[i] + sky * (0.40, 0.47, 0.54)[i]) for i in range(3))


def refine(land):
    """그림용으로 높이를 0.5m 간격의 곡면(Catmull-Rom)으로 세분합니다."""
    def double(row):
        last = len(row) - 1
        result = []
        for i in range(last):
            a, b, c, d = row[max(0, i - 1)], row[i], row[i + 1], row[min(last, i + 2)]
            result += (b, (-a + 9 * b + 9 * c - d) / 16)
        result.append(row[last])
        return result
    wide = [double(row) for row in land]
    return [list(row) for row in zip(*[double(list(column)) for column in zip(*wide)])]


def terrain(land, away):
    coarse, fine = Noise(1), Noise(2)
    dense = refine(land)
    count = len(dense)
    vertices = []
    for j in range(count):
        row = []
        for i in range(count):
            h = dense[j][i]
            c, r = i / 2, j / 2
            left, right = dense[j][max(0, i - 1)], dense[j][min(count - 1, i + 1)]
            top, bottom = dense[max(0, j - 1)][i], dense[min(count - 1, j + 1)][i]
            n = (left - right, top - bottom, 1.0)
            length = math.hypot(*n)
            n = tuple(k / length for k in n)
            slope = math.degrees(math.acos(n[2]))
            low, high, base = m.LOW * m.METERS, m.HIGH * m.METERS, m.BASE * m.METERS
            broad = coarse.at(c / 11, r / 11) * 0.65 + fine.at(c / 3.1, r / 3.1) * 0.35
            if h <= low:
                color = (152, 154, 142)
            elif h <= high:
                color = mix((152, 154, 142), (70, 96, 90), (h - low) / (high - low))
            else:
                color = mix((70, 96, 90), (122, 120, 126), (h - high) / (base - high))
            if 7 < slope < 32:
                color = mix(color, (162, 140, 112), 0.7)
            elif abs(h - low) < 0.25:
                color = mix(color, (176, 166, 140), (broad - 0.45) * 2.2)
            elif abs(h - high) < 0.25:
                color = mix(color, (50, 76, 74), (broad - 0.45) * 2.5)
                color = mix(color, (96, 118, 92), (coarse.at(c / 6 + 40, r / 6) - 0.62) * 3)
            elif abs(h - base) < 0.25:
                panel = 0.9 if c % 6 < 0.5 or r % 6 < 0.5 else 1.0
                color = tuple(k * panel for k in color)
            grain = 0.90 + 0.20 * broad
            color = tuple(k * grain for k in color)
            rock = mix((124, 106, 96), (98, 86, 84), fine.at(c / 4, r / 4 + h / 2))
            color = mix(color, rock, (slope - 28) / 18)
            # 그림자: 해 쪽으로 나아가며 가리는 지형이 있는지 봅니다.
            lit = 1.0
            flat = math.hypot(LIGHT[0], LIGHT[1])
            for step in range(1, 11):
                x, y = c + LIGHT[0] / flat * step, r + LIGHT[1] / flat * step
                if meters(land, x, y) > h + step * LIGHT[2] / flat * 0.55 + 0.35:
                    lit = 0.25
                    break
            around = sum(meters(land, c + dx, r + dy) for dx, dy in ((4, 0), (-4, 0), (0, 4), (0, -4))) / 4
            occlusion = 1.0 - max(0.0, min(0.35, (around - h) * 0.12))
            color = shade(color, n, lit, occlusion)
            if h < low - 0.2:
                water = mix((104, 160, 160), (66, 112, 122), meters(away, c, r) / 9)
                water = mix(water, HAZE, coarse.at(c / 17, r / 17 + 9) - 0.35)
                color = mix(color, water, 1.0 - h / (low - 0.2))
            row.append(((c, r, h), color))
        vertices.append(row)
    triangles = []
    for r in range(count - 1):
        for c in range(count - 1):
            a, b, d, e = vertices[r][c], vertices[r][c + 1], vertices[r + 1][c + 1], vertices[r + 1][c]
            triangles.append((a, b, d))
            triangles.append((a, d, e))
    return triangles


def face(points, color):
    a, b, c = points
    u = [b[i] - a[i] for i in range(3)]
    v = [c[i] - a[i] for i in range(3)]
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    length = math.hypot(*n) or 1.0
    lit = shade(color, tuple(k / length for k in n))
    return tuple((p, lit) for p in points)


def frustum(x, y, z, bottom, top, height, color, sides=8, turn=0.0):
    """아래 크기 bottom=(폭, 깊이), 위 크기 top인 각기둥입니다."""
    def ring(size, level):
        scale = 1.0 / math.cos(math.pi / sides)
        return [(x + math.cos(turn + 2 * math.pi * (i + 0.5) / sides) * size[0] / 2 * scale,
                 y + math.sin(turn + 2 * math.pi * (i + 0.5) / sides) * size[1] / 2 * scale, level) for i in range(sides)]
    low, up = ring(bottom, z), ring(top, z + height)
    triangles = []
    for i in range(sides):
        j = (i + 1) % sides
        triangles.append(face((low[i], low[j], up[j]), color))
        triangles.append(face((low[i], up[j], up[i]), color))
    for i in range(1, sides - 1):
        triangles.append(face((up[0], up[i], up[i + 1]), color))
    return triangles


def scenery(land, away):
    """땅 바깥에 분홍 나무와 바위산을 흩어 놓습니다."""
    generator = random.Random(7)
    triangles = []
    for gy in range(-18, m.SIZE + 18, 4):
        for gx in range(-18, m.SIZE + 18, 4):
            x, y = gx + generator.uniform(-1.8, 1.8), gy + generator.uniform(-1.8, 1.8)
            inside_map = 0 <= x < m.SIZE and 0 <= y < m.SIZE
            gap = away[int(y)][int(x)] if inside_map else 20.0
            if 3.0 < gap < 13.0 and generator.random() < 0.55:
                size = generator.uniform(2.2, 4.2)
                pink = generator.choice([(214, 136, 142), (196, 108, 124), (226, 164, 160), (168, 96, 112)])
                triangles += frustum(x, y, 0, (0.7, 0.7), (0.5, 0.5), 2.0, (92, 70, 66), 5)
                for _ in range(3):
                    ox, oy, oz = (generator.uniform(-1.2, 1.2) for _ in range(3))
                    triangles += frustum(x + ox, y + oy, 1.6 + oz * 0.5, (size * 0.5,) * 2, (size,) * 2, size * 0.3, pink, 6, generator.random())
                    triangles += frustum(x + ox, y + oy, 1.6 + oz * 0.5 + size * 0.3, (size,) * 2, (size * 0.25,) * 2, size * 0.4, pink, 6, generator.random())
            elif gap >= 15.0 and generator.random() < 0.20:
                width, height = generator.uniform(9, 19), generator.uniform(7, 19)
                grey = generator.choice([(116, 122, 124), (96, 100, 106), (134, 138, 136)])
                turn = generator.random()
                middle = (width * 0.55, width * 0.45)
                triangles += frustum(x, y, -1, (width, width * 0.85), middle, height * 0.55, grey, 7, turn)
                triangles += frustum(x + generator.uniform(-1, 1), y, -1 + height * 0.55, middle, (0.6, 0.6), height * 0.45, mix(grey, (196, 202, 200), 0.35), 7, turn)
    return triangles


class Placer:
    def __init__(self, land):
        self.land, self.used = land, []

    def building(self, name, x, y, width, depth, height, color):
        """원하는 위치에서 가장 가까운, 평평하고 비어 있는 자리에 건물을 놓습니다."""
        offsets = sorted(((i, j) for i in range(-30, 31) for j in range(-30, 31)), key=lambda p: p[0] ** 2 + p[1] ** 2)
        for i, j in offsets:
            cx, cy = x + i, y + j
            values = [meters(self.land, c, r)
                      for c in range(math.floor(cx - width / 2), math.ceil(cx + width / 2) + 1)
                      for r in range(math.floor(cy - depth / 2), math.ceil(cy + depth / 2) + 1)]
            if max(values) - min(values) > 0.15 or min(values) < 1:
                continue
            if any(abs(cx - ox) < (width + ow) / 2 + 2 and abs(cy - oy) < (depth + od) / 2 + 2 for ox, oy, ow, od in self.used):
                continue
            self.used.append((cx, cy, width, depth))
            z = meters(self.land, cx, cy)
            box = lambda w, d, base, h, tint, inset=0.0: frustum(cx, cy, z + base, (w, d), (w - inset, d - inset), h, tint, 4)
            if height < 3:
                return box(width, depth, 0, height * 0.8, color, 0.3) + box(width * 0.9, depth * 1.1, height * 0.8, height * 0.2, ROOF)
            return (box(width, depth, 0, height * 0.12, ROOF, 0.4)
                    + box(width * 0.86, depth * 0.86, height * 0.12, height * 0.5, color)
                    + box(width * 0.98, depth * 0.98, height * 0.62, height * 0.08, ROOF)
                    + box(width * 0.66, depth * 0.66, height * 0.70, height * 0.30, mix(color, (255, 255, 255), 0.18), width * 0.25))
        raise RuntimeError(f"{name}: 놓을 평지를 찾지 못했습니다.")

    def unit(self, x, y, radius, height, color):
        z = meters(self.land, x, y)
        if z < 1:
            return []
        body = height * 0.68
        return (frustum(x, y, z, (radius * 2,) * 2, (radius * 1.4,) * 2, body, color, 7)
                + frustum(x, y, z + body, (radius * 1.1,) * 2, (radius * 0.8,) * 2, height - body, mix(color, (255, 255, 255), 0.3), 7))


def objects(layout, land):
    place = Placer(land)
    triangles = []
    to_map = lambda p: (p[0] / m.PIXELS_PER_METER, (p[1] + m.PAD) / m.PIXELS_PER_METER)
    for base in layout["bases"].values():
        x, y = to_map(base["center"])
        triangles += place.building("본부", x, y, 14, 14, 10, HQ)
        triangles += place.building("생산 건물", x + 18, y + 2, 9, 7, 6, BARRACKS)
        triangles += place.building("생산 건물", x + 4, y - 15, 9, 7, 6, BARRACKS)
    sx, sy = to_map(layout["bases"]["south"]["center"])
    triangles += place.building("대형 타워", sx - 4, sy - 22, 4, 4, 8, TOWER)
    triangles += place.building("대형 타워", sx + 26, sy - 8, 4, 4, 8, TOWER)
    triangles += place.building("소형 타워", sx + 30, sy + 4, 3, 3, 5.5, TOWER)
    for step in range(4):
        triangles += place.building("방벽", sx + 8 + step * 4.6, sy - 17, 4, 1.2, 2.8, WALL)
    ax, ay = to_map([560, 1075])
    for i in range(6):
        for j in range(5):
            triangles += place.unit(ax + i * 1.4 + j * 0.9, ay + i * 1.1 - j * 1.1, 0.4, 1.9, SMALL)
    for i in range(4):
        triangles += place.unit(ax + 11 + i * 2.4, ay - 6 + i * 1.8, 0.8, 2.8, MEDIUM)
    triangles += place.unit(ax + 17, ay - 9, 1.5, 4.5, LARGE)
    return triangles


def render(triangles, target, distance, pitch, fov, width, height, path):
    wide, tall = width * SUPERSAMPLE, height * SUPERSAMPLE
    p, half = math.radians(pitch), math.tan(math.radians(fov) / 2)
    # 지도 좌표는 x가 동쪽, y가 남쪽입니다. 카메라는 남쪽에서 북쪽을 내려다봅니다.
    forward = (0.0, -math.cos(p), -math.sin(p))
    up = (0.0, -math.sin(p), math.cos(p))
    eye = tuple(target[i] - forward[i] * distance for i in range(3))
    focal = tall / 2 / half
    pixels = bytearray(bytes((66, 112, 122)) * (wide * tall))
    depth = [0.0] * (wide * tall)
    for triangle in triangles:
        projected = []
        for v, color in triangle:
            dx, dy, dz = v[0] - eye[0], v[1] - eye[1], v[2] - eye[2]
            z = dy * forward[1] + dz * forward[2]
            if z < 1.0:
                break
            haze = max(0.0, min(0.55, (z - distance * 0.92) / (distance * 0.9)))
            projected.append((wide / 2 + dx / z * focal, tall / 2 - (dy * up[1] + dz * up[2]) / z * focal, 1.0 / z, mix(color, HAZE, haze)))
        if len(projected) < 3:
            continue
        (x0, y0, w0, c0), (x1, y1, w1, c1), (x2, y2, w2, c2) = projected
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            continue
        left, right = max(0, int(min(x0, x1, x2))), min(wide - 1, int(max(x0, x1, x2)) + 1)
        top, bottom = max(0, int(min(y0, y1, y2))), min(tall - 1, int(max(y0, y1, y2)) + 1)
        for py in range(top, bottom + 1):
            for px in range(left, right + 1):
                sx, sy = px + 0.5, py + 0.5
                l0 = ((x1 - sx) * (y2 - sy) - (x2 - sx) * (y1 - sy)) / area
                if l0 < -1e-6:
                    continue
                l1 = ((x2 - sx) * (y0 - sy) - (x0 - sx) * (y2 - sy)) / area
                l2 = 1.0 - l0 - l1
                if l1 < -1e-6 or l2 < -1e-6:
                    continue
                w = l0 * w0 + l1 * w1 + l2 * w2
                index = py * wide + px
                if w > depth[index]:
                    depth[index] = w
                    for i in range(3):
                        value = int(l0 * c0[i] + l1 * c1[i] + l2 * c2[i])
                        pixels[index * 3 + i] = 255 if value > 255 else (value if value > 0 else 0)
    small = bytearray(width * height * 3)
    for y in range(height):
        a, b = y * 2 * wide * 3, (y * 2 + 1) * wide * 3
        for x in range(width):
            s, t = a + x * 6, b + x * 6
            for i in range(3):
                small[(y * width + x) * 3 + i] = (pixels[s + i] + pixels[s + 3 + i] + pixels[t + i] + pixels[t + 3 + i]) >> 2
    m.write_png(path, width, height, small, 3)


def main():
    layout, land = load()
    away = distance_to_land(land)
    scene = terrain(land, away) + scenery(land, away) + objects(layout, land)
    render(scene, (126, 130, 4), 520, 58, 32, 1600, 1300, m.HERE / "render_overview.png")
    center = layout["bases"]["south"]["center"]
    x, y = center[0] / m.PIXELS_PER_METER, (center[1] + m.PAD) / m.PIXELS_PER_METER
    render(scene, (x + 18, y - 12, 8), 135, 48, 40, 1600, 1000, m.HERE / "render_base.png")


if __name__ == "__main__":
    main()

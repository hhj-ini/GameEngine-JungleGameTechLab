"""Maps/Map.masset의 전장 미니맵(UI/Minimaps/Map.png와 임포트된 .masset)을 만듭니다. 표준 라이브러리만 씁니다.

지형 높이맵·스플랫맵과 맵에 놓인 나무·바위를 위에서 그립니다. 방향은 HUD 규칙대로 위가 +X, 오른쪽이 +Y이고,
범위는 Battlefield Ground의 Camera Bounds입니다. 지형이나 장식 배치, 범위를 바꾸면 다시 실행합니다.
사용: python make_minimap.py
"""
import json
import math
import struct
import sys
import uuid
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent / "Decoration"))
from apply_decoration import CONTENT, mesh_bounds, read_asset

SIZE = 253
LONG_SIDE = 256
SAMPLE = 2                                              # 한 픽셀을 SAMPLE x SAMPLE로 그린 뒤 평균합니다.
MAP = CONTENT / "Maps" / "Map.masset"
HEIGHT = CONTENT / "Textures" / "Landscape" / "heightmap_bases.dds"
SPLAT = CONTENT / "Textures" / "Landscape" / "splat_bases.png.masset"
TEMPLATE = CONTENT / "UI" / "Minimaps" / "MapGame.png.masset"
IMAGE = CONTENT / "UI" / "Minimaps" / "Map.png"
LAYERS = ((104, 128, 70), (146, 116, 78), (122, 116, 106), (188, 164, 114))     # Grass, Dirt, Rock, Sand
VOID, CLIFF = (34, 48, 56), (98, 82, 68)
PROPS = (                                               # (메시 이름에 든 말, 색, 진하기, 반지름 배율). 아래 줄일수록 위에 그립니다.
    (("RockLarge", "Boulder", "Spire", "Pile"), (136, 128, 114), 0.75, 0.8),
    (("SM_Cliff",), (108, 94, 80), 0.85, 0.8),
    (("Mountain",), (86, 84, 76), 0.9, 0.8),
    (("ThickBush",), (72, 102, 52), 0.6, 0.8),
    (("Oak", "Poplar"), (50, 80, 44), 0.9, 0.75),
)


def camera_bounds(actors):
    ground = next(a for a in actors if a["Name"] == "Battlefield Ground")
    box = next(c for c in ground["Components"] if c["Name"] == "Camera Bounds")
    at, extent = box["Transform"]["Location"], box["BoxExtent"]
    return at["X"] - extent["X"], at["Y"] - extent["Y"], at["X"] + extent["X"], at["Y"] + extent["Y"]


def terrain():
    heights = struct.unpack_from(f"<{SIZE * SIZE}f", HEIGHT.read_bytes(), 148)
    splat = SPLAT.read_bytes()[44 + 18 + 148:][:SIZE * SIZE * 4]            # 첫 밉, BGRA 순서

    def height(x, y):
        c, r = min(SIZE - 1.001, max(0.0, x + 126)), min(SIZE - 1.001, max(0.0, y + 126))
        c0, r0 = int(c), int(r)
        fx, fy = c - c0, r - r0
        g = lambda i, j: heights[j * SIZE + i]
        return (g(c0, r0) * (1 - fx) + g(c0 + 1, r0) * fx) * (1 - fy) + (g(c0, r0 + 1) * (1 - fx) + g(c0 + 1, r0 + 1) * fx) * fy

    def color(x, y):
        h = height(x, y)
        if h < 0.5:
            return VOID
        up, right = height(x + 0.8, y) - height(x - 0.8, y), height(x, y + 0.8) - height(x, y - 0.8)
        light = 0.64 + 0.036 * h
        if math.hypot(up, right) / 1.6 > 0.8:
            return tuple(v * light for v in CLIFF)
        c, r = min(SIZE - 1, max(0, round(x + 126))), min(SIZE - 1, max(0, round(y + 126)))
        b, g, rr, a = splat[(r * SIZE + c) * 4:(r * SIZE + c) * 4 + 4]
        weights = (rr, g, b, a)
        total = sum(weights) or 1
        light *= 1 + 0.12 * max(-1.0, min(1.0, -up + right))                # 경사로가 보이도록 비스듬히 비춥니다.
        return tuple(sum(w * layer[k] for w, layer in zip(weights, LAYERS)) / total * light for k in range(3))

    return color


def png(width, height, pixels):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = b"".join(b"\0" + bytes(pixels[y * width * 4:(y + 1) * width * 4]) for y in range(height))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


def texture_asset(width, height, pixels):
    """MapGame 미니맵 에셋과 같은 형식(BGRA8, 밉 전체)으로 씁니다."""
    template = TEMPLATE.read_bytes()
    level = bytearray(pixels)
    level[0::4], level[2::4] = level[2::4], level[0::4]
    chain, mips, w, h = bytearray(), 0, width, height
    while True:
        chain += bytes(level)
        mips += 1
        if (w, h) == (1, 1):
            break
        nw, nh = max(1, w >> 1), max(1, h >> 1)
        level = bytearray(
            (sum(level[(min(h - 1, y * 2 + j) * w + min(w - 1, x * 2 + i)) * 4 + k] for i in (0, 1) for j in (0, 1)) + 2) // 4
            for y in range(nh) for x in range(nw) for k in range(4))
        w, h = nw, nh
    dds = bytearray(template[44 + 18:44 + 18 + 148])
    struct.pack_into("<II", dds, 12, height, width)
    struct.pack_into("<I", dds, 20, width * 4)
    struct.pack_into("<I", dds, 28, mips)
    dds += chain
    body = struct.pack("<II", width, height) + template[52:58] + struct.pack("<I", len(dds)) + dds
    identity = uuid.uuid5(uuid.NAMESPACE_URL, "macaw/tower-defense/minimap/Map").bytes_le
    return template[:16] + struct.pack("<Q", len(body)) + identity + template[40:44] + body


def main():
    body = read_asset(MAP)[3]
    if body[:8] == b"MACAWSCN":                         # 에디터에서 NavMesh를 구워 저장한 맵
        body = body[16:16 + struct.unpack_from("<I", body, 12)[0]]
    actors = json.loads(body)["World"]["PersistentLevel"]["Actors"]
    min_x, min_y, max_x, max_y = camera_bounds(actors)
    scale = LONG_SIDE / max(max_x - min_x, max_y - min_y)
    width, height = round((max_y - min_y) * scale), round((max_x - min_x) * scale)
    w, h = width * SAMPLE, height * SAMPLE
    meter_x, meter_y = (max_x - min_x) / h, (max_y - min_y) / w

    color = terrain()
    canvas = [color(max_x - (py + 0.5) * meter_x, min_y + (px + 0.5) * meter_y) for py in range(h) for px in range(w)]

    cache = {}
    for words, tint, alpha, shrink in PROPS:
        for actor in actors:
            if not actor["Name"].startswith("DECO_"):
                continue
            part = actor["Components"][0]
            mesh = part.get("Mesh", "")
            if not any(word in mesh for word in words):
                continue
            if mesh not in cache:
                cache[mesh] = mesh_bounds(mesh)
            low, high = cache[mesh]
            at, size = part["Transform"]["Location"], part["Transform"]["Scale"]
            radius = (high[0] - low[0] + high[1] - low[1]) / 4 * (size["X"] + size["Y"]) / 2 * shrink
            cy, cx = (at["Y"] - min_y) / meter_y, (max_x - at["X"]) / meter_x
            reach = radius / meter_x
            for py in range(max(0, int(cx - reach)), min(h, int(cx + reach) + 1)):
                for px in range(max(0, int(cy - reach)), min(w, int(cy + reach) + 1)):
                    if math.hypot(px + 0.5 - cy, py + 0.5 - cx) <= reach:
                        old = canvas[py * w + px]
                        canvas[py * w + px] = tuple(o + (t - o) * alpha for o, t in zip(old, tint))

    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            block = [canvas[(y * SAMPLE + j) * w + x * SAMPLE + i] for j in range(SAMPLE) for i in range(SAMPLE)]
            pixels.extend(min(255, max(0, round(sum(p[k] for p in block) / len(block)))) for k in range(3))
            pixels.append(255)

    IMAGE.write_bytes(png(width, height, pixels))
    IMAGE.with_name(IMAGE.name + ".masset").write_bytes(texture_asset(width, height, pixels))
    print(f"{width}x{height} -> {IMAGE} (범위 X {min_x:g}~{max_x:g}, Y {min_y:g}~{max_y:g})")


if __name__ == "__main__":
    main()

"""랜드스케이프에 쓸 높이맵, 스플랫맵(임포트된 .masset 포함), 4레이어 재질을 Content에 만듭니다.

먼저 resize_mossy.ps1로 텍스처를 만들고 make_heightmap.py를 실행한 뒤 사용합니다: python make_landscape_assets.py
"""
import contextlib
import io
import json
import math
import shutil
import struct
import sys

sys.dont_write_bytecode = True
import make_heightmap as m

CONTENT = m.HERE.parent.parent / "Content"
TEXTURES = CONTENT / "Textures" / "Landscape"
MATERIAL = CONTENT / "Materials" / "Landscape_MossyStone.masset"
MIDDLE_GRASS = 0.7              # 중지대의 Grass 비율(나머지는 Sand)
BASE_EDGE = 0.35                # 본진 높이에서 이만큼 내려가면 풀을 완전히 끊습니다(m).
SPLAT = "splat_mix.png"         # 맵(Maps/Map.masset)이 가리키는 스플랫맵
LIT_SHADER = "6D414341-5753-4844-8000-000000000001"
TILES_PER_METER = 0.33          # 원본 스캔은 1×1m. 반복이 덜 보이도록 약 3m로 늘립니다.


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


def splatmap(grid):
    """채널: R=Grass(본진 윗면, 중지대 대부분), G=Dirt(경사로·비탈), B=Rock(바깥·절벽), A=Sand(저지대, 중지대 일부).

    본진의 풀은 평평한 윗면에서 끊습니다. 본진에서 내려가는 비탈은 높이와 상관없이 Dirt나 Rock입니다.
    """
    low, high, base = (v * m.METERS for v in (m.LOW, m.HIGH, m.BASE))
    height = [[v * m.METERS for v in row] for row in grid]
    pixels = bytearray()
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
            grass = (flat + ramp) * top + middle * MIDDLE_GRASS
            dirt = ramp * (1 - top) + flat * platform * (1 - top)
            sand = lowland + middle * (1 - MIDDLE_GRASS)
            weights = [grass, dirt, cliff + water, sand]
            for ramp in m.ROUNDED:                                 # 둥근 입구는 호 모양 그대로 Dirt로 칠합니다.
                _, top_line, down, _, _, _, width, _ = ramp
                across = (r - top_line[1]) * down[0] - (c - top_line[0]) * down[1]
                along = (c - top_line[0]) * down[0] + (r - top_line[1]) * down[1]
                start, end = m.ramp_ends(ramp, across)
                on = clamp(width / 2 - abs(across) + 0.5) * clamp(along - start + 0.5) * clamp(end - along + 0.5)
                if on > 0:
                    paint = [0.0, 1.0 - cliff - water, cliff + water, 0.0]
                    weights = [w + (p - w) * on for w, p in zip(weights, paint)]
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
    for layer in ("Grass", "Dirt", "Rock", "Sand"):
        payload += text(layer) + text(f"Textures/MossyStone/{layer}_BaseColor.jpg")
        payload += text("Textures/MossyStone/Normal.jpg") + struct.pack("<f", TILES_PER_METER)
    return b"MACAWAST" + struct.pack("<IIQ", 1, 4, len(payload)) + payload


def main():
    layout = json.loads((m.HERE / "map_layout.json").read_text(encoding="utf-8"))
    with contextlib.redirect_stdout(io.StringIO()):
        grid, _ = m.build(layout, set(layout.get("skippedRamps", [])))
    TEXTURES.mkdir(parents=True, exist_ok=True)
    m.write_dds(TEXTURES / "heightmap_253.dds", grid)
    shutil.copyfile(m.HERE / "heightmap_253.png", TEXTURES / "heightmap_253.png")      # make_heightmap.py를 먼저 실행합니다.
    update_texture_asset(TEXTURES / "heightmap_253.dds.masset", (TEXTURES / "heightmap_253.dds").read_bytes()[148:])
    pixels = splatmap(grid)
    m.write_png(TEXTURES / SPLAT, m.SIZE, m.SIZE, pixels, 4)
    update_texture_asset(TEXTURES / (SPLAT + ".masset"), bytes(pixels))
    if not MATERIAL.exists():          # 에디터에서 바꾼 재질은 덮어쓰지 않습니다.
        MATERIAL.write_bytes(material())
    totals = [sum(pixels[i::4]) / 255 / m.SIZE ** 2 for i in range(4)]
    print("layer share (grass, dirt, rock, sand):", [f"{t:.1%}" for t in totals])


if __name__ == "__main__":
    main()

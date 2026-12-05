"""Maps/Map.masset을 복사해 핏자국 데칼을 뿌린 Maps/Map_Blood.masset을 만듭니다. 원본 맵은 바꾸지 않습니다.

먼저 make_blood_textures.ps1로 텍스처를 만들고 임포트합니다. Map이나 지형이 바뀌면 다시 실행하세요.

사용법: python Games/TowerDefense/Tools/make_blood_map.py
"""

import json
import math
import random
import struct

import generate_anim_benchmark as base

SOURCE = base.CONTENT / "Maps" / "Map.masset"
TARGET = base.CONTENT / "Maps" / "Map_Blood.masset"
# 텍스처 경로와 칠해진 영역의 가로/세로 비율
TEXTURES = [("Textures/Blood/Blood_A.png", 1.146), ("Textures/Blood/Blood_B.png", 1.087), ("Textures/Blood/Blood_C.png", 1.087)]
SEED = 20261204
BATTLES = 45            # 격전지 수
BATTLE_SPACING = 17.0   # 격전지 사이 최소 거리(m)
STRAYS = 600            # 격전지 밖의 낱개 핏자국
DEPTH = 1.0             # 투영 상자의 위아래 반크기(m)


def load_heights():
    """랜드스케이프의 253×253 R32F 높이(m)와 원점을 읽습니다."""
    payload = SOURCE.read_bytes()
    scene = json.loads(payload[44:44 + struct.unpack_from("<Q", payload, 16)[0]])
    landscape = next(a for a in scene["World"]["PersistentLevel"]["Actors"] if a["Class"] == "ALandscape")
    origin = landscape["Components"][0]["Transform"]["Location"]
    dds = base.CONTENT / landscape["HeightmapPath"].removesuffix(".masset")
    values = struct.unpack_from(f"<{253 * 253}f", dds.read_bytes(), 148)
    return scene, origin, values, landscape.get("FlipHeightmapY") in (True, "True")


def main():
    for path, _ in TEXTURES:
        if not (base.CONTENT / (path + ".masset")).is_file():
            raise SystemExit(f"Missing imported texture: {path}.masset")
    scene, origin, values, flipped = load_heights()
    assert not flipped

    def height(x, y):
        column, row = x - origin["X"], y - origin["Y"]
        if not (0 <= column < 252 and 0 <= row < 252):
            return None
        c, r = int(column), int(row)
        ax, ay = column - c, row - r
        top = values[r * 253 + c] * (1 - ax) + values[r * 253 + c + 1] * ax
        bottom = values[(r + 1) * 253 + c] * (1 - ax) + values[(r + 1) * 253 + c + 1] * ax
        return origin["Z"] + top * (1 - ay) + bottom * ay

    def ground(x, y, reach=1.2):
        """걸을 수 있는 바닥(절벽·바깥 제외)이면 높이를 돌려줍니다."""
        h = height(x, y)
        if h is None or h < 3.0:
            return None
        around = [height(x + dx, y + dy) for dx, dy in ((reach, 0), (-reach, 0), (0, reach), (0, -reach))]
        if any(v is None or abs(v - h) > reach * 0.5 for v in around):
            return None
        return h

    rng = random.Random(SEED)
    helper = base.Scene(0)
    helper.namespace = base.uuid.uuid5(base.uuid.NAMESPACE_URL, "macaw/tower-defense/blood")
    actors = scene["World"]["PersistentLevel"]["Actors"]
    spots = []

    def add(x, y, size, opacity):
        h = ground(x, y)
        if h is None:
            return False
        index = len(spots)
        texture, aspect = TEXTURES[rng.randrange(len(TEXTURES))]
        component = helper.component(
            "UDecalComponent", f"blood/{index}/decal", "DecalComponent",
            # 로컬 X가 투영 축이므로 아래를 보게 눕히고 방향만 무작위로 돌립니다.
            Transform=base.transform((x, y, h), (-90.0, rng.uniform(-180.0, 180.0), 0.0)),
            Texture=texture,
            NormalMap="",
            NormalStrength=1.0,
            Extent=base.vector(DEPTH, size * aspect / 2, size / 2),
            Opacity=round(opacity, 3),
            SortOrder=0,
            AttachParent="",
        )
        spots.append(helper.actor("ADecalActor", f"blood/{index}", f"Blood {index:04d}", [component]))
        return True

    def random_point():
        return rng.uniform(-124, 124), rng.uniform(-124, 124)

    # 시작 카메라 앞에 격전지 몇 곳을 먼저 두고, 나머지는 맵 전체에 흩어 놓습니다.
    centers = [(x, y) for x, y in ((-2.0, 2.5), (8.0, -10.0), (6.0, 15.0)) if ground(x, y) is not None]
    for _ in range(20000):
        if len(centers) >= BATTLES:
            break
        x, y = random_point()
        if ground(x, y, 3.0) is not None and all(math.dist((x, y), c) >= BATTLE_SPACING for c in centers):
            centers.append((x, y))
    for x, y in centers:
        for _ in range(rng.randint(4, 7)):          # 큰 웅덩이
            add(x + rng.gauss(0, 1.5), y + rng.gauss(0, 1.5), rng.uniform(4.0, 6.5), 1.0)
        for _ in range(rng.randint(40, 60)):        # 주변에 튄 자국
            add(x + rng.gauss(0, 4.0), y + rng.gauss(0, 4.0), rng.uniform(1.2, 3.4), rng.uniform(0.9, 1.0))
    added = 0
    while added < STRAYS:
        added += add(*random_point(), rng.uniform(0.9, 2.6), rng.uniform(0.85, 1.0))

    actors.extend(spots)
    scene["World"]["Name"] = "Map Blood"
    base.write_scene(TARGET, scene)
    print(f"battles {len(centers)}, decals {len(spots)}, {TARGET.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()

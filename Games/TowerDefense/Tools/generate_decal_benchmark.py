"""데칼 벤치마크 씬(Content/Maps/Benchmark/DecalBench_*.masset)을 생성합니다.

출력은 결정적입니다. 씬 구성을 바꾸면 이전 수치와 비교할 수 없으므로 SCENE_VERSION을 올리세요.

사용법: python Games/TowerDefense/Tools/generate_decal_benchmark.py
"""

import math
import random

import generate_anim_benchmark as base

SCENE_VERSION = 1

TEXTURES = [f"Textures/MossyStone/{name}_BaseColor.jpg" for name in ("Dirt", "Sand", "Rock", "Grass")]
NORMAL = "Textures/MossyStone/Normal.jpg"

# 이름: 개수, 카메라(위치, 피치), 배치 범위(x, y), 한 변 크기(m), 투영 깊이 반크기(m), 노멀 사용, 바닥 크기
SCENES = {
    # 색 데칼이 많이 겹치는 탑뷰
    "Color": dict(count=2000, eye=(-25.8, 0.0, 36.9), pitch=-55.0, x=(-22, 32), y=(-32, 32), size=(2.0, 4.0), depth=0.5, normal=False, floor=(120, 120)),
    # 노멀 데칼이 겹치는 탑뷰
    "Normal": dict(count=600, eye=(-25.8, 0.0, 36.9), pitch=-55.0, x=(-18, 26), y=(-26, 26), size=(2.0, 4.0), depth=0.5, normal=True, floor=(120, 120)),
    # 먼 곳까지 보이는 낮은 시점
    "Far": dict(count=3000, eye=(-10.0, 0.0, 14.0), pitch=-12.0, x=(5, 420), y=(-110, 110), size=(0.6, 1.4), depth=0.5, normal=True, floor=(460, 240)),
    # 데칼 상자가 카메라 근평면에 걸치는 시점
    "Near": dict(count=250, eye=(0.0, 0.0, 2.0), pitch=-20.0, x=(-4, 14), y=(-9, 9), size=(2.0, 4.0), depth=2.5, normal=True, floor=(60, 60)),
}


def decal(scene, index, spec, rng):
    key = f"decal/{index}"
    size = rng.uniform(*spec["size"])
    location = (rng.uniform(*spec["x"]), rng.uniform(*spec["y"]), 0.0)
    component = scene.component(
        "UDecalComponent", key + "/decal", "DecalComponent",
        # 로컬 X가 투영 축이므로 아래를 보게 눕힙니다.
        Transform=base.transform(location, (-90.0, rng.uniform(-180.0, 180.0), 0.0)),
        Texture=TEXTURES[rng.randrange(len(TEXTURES))],
        NormalMap=NORMAL if spec["normal"] else "",
        NormalStrength=1.0,
        Extent=base.vector(spec["depth"], size / 2, size / 2),
        Opacity=0.75,
        SortOrder=0,
        AttachParent="",
    )
    return scene.actor("ADecalActor", key, f"Bench Decal {index:04d}", [component])


def build(name, spec):
    scene = base.Scene(spec["count"])
    scene.namespace = base.uuid.uuid5(base.uuid.NAMESPACE_URL, f"macaw/decal-benchmark/v{SCENE_VERSION}/{name}")
    rng = random.Random(f"{SCENE_VERSION}/{name}")
    camera = scene.component(
        "UCameraComponent", "camera/lens", "Camera",
        Transform=base.transform(spec["eye"], (spec["pitch"], 0.0, 0.0)),
        UseFieldOfView=True,
        FieldOfView=40.0,
    )
    view = scene.actor("ACameraActor", "camera", "Bench Camera", [camera])
    lights = base.lights(scene, 100.0)
    lights[0]["Components"][0]["CastShadows"] = False
    width, depth = spec["floor"]
    middle = (spec["x"][0] + spec["x"][1]) / 2
    floor = base.floor(scene, 1, 1)
    floor["Components"][0]["Transform"] = base.transform((middle, 0.0, -0.25), scale=(width, depth, 0.5))
    actors = [view, *lights, floor]
    actors += [decal(scene, index, spec, rng) for index in range(spec["count"])]
    pitch = math.radians(spec["pitch"])
    assert pitch < 0
    return {
        "Version": 1,
        "World": {
            "Class": "UWorld",
            "Id": scene.guid("world"),
            "Name": f"DecalBench {name}",
            "PersistentLevel": {"Class": "ULevel", "Id": scene.guid("level"), "Name": "PersistentLevel", "Actors": actors},
            "ActiveCamera": camera["Id"],
            "InputTarget": "",
        },
        "PerspectiveCamera": {
            "Location": base.vector(*spec["eye"]),
            "Rotation": {"Pitch": spec["pitch"], "Yaw": 0.0, "Roll": 0.0},
            "FOV": 40.0,
            "NearClip": 0.05,
            "FarClip": 1000.0,
        },
    }


def main():
    for reference in TEXTURES + [NORMAL, base.FLOOR_MATERIAL]:
        if not (base.CONTENT / (reference if reference.endswith(".masset") else reference + ".masset")).is_file():
            raise SystemExit(f"Missing asset: {reference}")
    base.OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, spec in SCENES.items():
        path = base.OUTPUT / f"DecalBench_{name}.masset"
        base.write_scene(path, build(name, spec))
        print(f"{path.relative_to(base.CONTENT)}  {path.stat().st_size / 1024:.0f} KiB")


if __name__ == "__main__":
    main()

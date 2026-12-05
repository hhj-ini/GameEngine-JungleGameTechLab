"""파티클 벤치마크 에셋(Content/Particles/Benchmark)과 씬(Content/Maps/Benchmark/ParticleBench_*.masset)을 생성합니다.

출력은 결정적입니다. 씬 구성을 바꾸면 이전 수치와 비교할 수 없으므로 SCENE_VERSION을 올리세요.

사용법: python Games/TowerDefense/Tools/generate_particle_benchmark.py
"""

import json
import struct
import uuid

import generate_anim_benchmark as base

SCENE_VERSION = 1
PARTICLES = base.CONTENT / "Particles" / "Benchmark"
LIFETIME = 0.75
# 파티클이 퍼지는 바닥 범위(x, y)
AREA_X = (-15.0, 21.0)
AREA_Y = (-22.0, 22.0)
SORT_NONE, SORT_DEPTH = 0, 1

# 이름: (컴포넌트 격자(x, y), 컴포넌트당 파티클 수, 정렬, 파티클 크기 배율, x 이동)
SCENES = {
    "Empty": None,
    "C100x200": ((10, 10), 200, SORT_DEPTH, 1.0, 0.0),
    "C500x40": ((20, 25), 40, SORT_DEPTH, 1.0, 0.0),
    "C1000x20": ((25, 40), 20, SORT_DEPTH, 1.0, 0.0),
    "M4x5000": ((2, 2), 5000, SORT_DEPTH, 1.0, 0.0),
    "C500x40_NoSort": ((20, 25), 40, SORT_NONE, 1.0, 0.0),
    "M4x5000_NoSort": ((2, 2), 5000, SORT_NONE, 1.0, 0.0),
    "M4x5000_Tiny": ((2, 2), 5000, SORT_DEPTH, 0.1, 0.0),
    "M4x5000_Big": ((2, 2), 5000, SORT_DEPTH, 3.0, 0.0),
    "C500x40_Off": ((20, 25), 40, SORT_DEPTH, 1.0, -400.0),
    "C500x200": ((20, 25), 200, SORT_DEPTH, 1.0, 0.0),
    "M5x20000": ((1, 5), 20000, SORT_DEPTH, 1.0, 0.0),
}


def distribution(constant=0.0, low=None, high=None, lock=None):
    """상수(Mode 0) 또는 범위(Mode 1) 분포를 만듭니다. 튜플이면 벡터 분포입니다."""
    vector = isinstance(constant, tuple) or isinstance(low, tuple)
    zero = (0.0, 0.0, 0.0) if vector else 0.0
    pack = (lambda v: base.vector(*v)) if vector else (lambda v: v)
    result = {
        "Mode": 0 if low is None else 1,
        "Constant": pack(constant if low is None else zero),
        "MinValue": pack(zero if low is None else low),
        "MaxValue": pack(zero if high is None else high),
    }
    if vector:
        result.update(LockAxes=bool(lock), CurveKeysX=[], CurveKeysY=[], CurveKeysZ=[])
    else:
        result.update(CurveKeys=[])
    return result


def module(class_name, **data):
    return {"Class": class_name, "Data": {"Name": class_name[len("UParticleModule"):], "Enabled": True, **data}}


def particle_system(name, per_component, sort, size, half_x, half_y):
    identifier = uuid.uuid5(uuid.NAMESPACE_URL, f"macaw/particle-benchmark/v{SCENE_VERSION}/{name}")
    fade = distribution(1.0)
    fade.update(Mode=2, CurveKeys=[
        {"KeyId": -1, "Time": t, "Value": v, "InterpMode": 1, "ArriveTangent": 0.0, "LeaveTangent": 0.0}
        for t, v in ((0.0, 1.0), (0.6, 0.8), (1.0, 0.0))
    ])
    required = {
        "Name": "Required", "Enabled": True, "EmitterDuration": 1.0, "EmitterLoops": 0, "EmitterDelay": 0.0,
        "DelayFirstLoopOnly": False, "UseLocalSpace": False, "MaxActiveParticles": min(int(per_component * 1.3), 65535),
        "Material": "", "SortMode": sort, "InterpolationMethod": 0, "SubImagesHorizontal": 1, "SubImagesVertical": 1,
        "RandomImageTime": 0.0,
    }
    spawn = {"Name": "Spawn", "Enabled": True, "Rate": distribution(per_component / LIFETIME), "RateScale": distribution(1.0), "BurstList": []}
    modules = [
        module("UParticleModuleLifetime", Lifetime=distribution(LIFETIME)),
        module("UParticleModuleLocation", StartLocation=distribution(low=(-half_x, -half_y, 0.3), high=(half_x, half_y, 1.2))),
        module("UParticleModuleVelocity", StartVelocity=distribution(low=(-1.0, -1.0, 0.3), high=(1.0, 1.0, 2.0)), StartVelocityRadial=distribution(0.0)),
        module("UParticleModuleSize", StartSize=distribution(low=(0.2 * size,) * 3, high=(0.4 * size,) * 3, lock=True)),
        module("UParticleModuleColor", StartColor=distribution((0.55, 0.02, 0.02)), StartAlpha=distribution(1.0), ClampAlpha=True),
        module("UParticleModuleColorOverLife", ColorOverLife=distribution((0.55, 0.02, 0.02)), AlphaOverLife=fade, ClampAlpha=True),
    ]
    level = {"Name": "LOD0", "Enabled": True, "RequiredModule": required, "SpawnModule": spawn, "Modules": modules}
    document = {
        "Id": str(identifier).upper(), "Name": name, "LODDistances": [0.0], "LODMethod": 0, "LODDistanceCheckTime": 0.25,
        "ParticleSystemVersion": 1, "Emitters": [{"Name": "Hit", "LODLevels": [level]}],
    }
    payload = json.dumps(document, indent=2).encode("utf-8")
    # FAssetFile 버전 3 헤더이며 종류 11은 파티클 시스템입니다.
    PARTICLES.mkdir(parents=True, exist_ok=True)
    (PARTICLES / f"{name}.masset").write_bytes(struct.pack("<8sIIQ16sI", b"MACAWAST", 3, 11, len(payload), identifier.bytes, 0) + payload)
    return f"Particles/Benchmark/{name}.masset"


def build(name, spec):
    scene = base.Scene(0)
    scene.namespace = uuid.uuid5(uuid.NAMESPACE_URL, f"macaw/particle-benchmark/v{SCENE_VERSION}/scene/{name}")
    eye, pitch = (-25.8, 0.0, 36.9), -55.0
    camera = scene.component(
        "UCameraComponent", "camera/lens", "Camera",
        Transform=base.transform(eye, (pitch, 0.0, 0.0)), UseFieldOfView=True, FieldOfView=40.0,
    )
    lights = base.lights(scene, 100.0)
    lights[0]["Components"][0]["CastShadows"] = False
    floor = base.floor(scene, 1, 1)
    floor["Components"][0]["Transform"] = base.transform((3.0, 0.0, -0.25), scale=(120.0, 120.0, 0.5))
    actors = [scene.actor("ACameraActor", "camera", "Bench Camera", [camera]), *lights, floor]
    if spec is not None:
        (columns, rows), per_component, sort, size, shift = spec
        width, depth = (AREA_X[1] - AREA_X[0]) / columns, (AREA_Y[1] - AREA_Y[0]) / rows
        # 적은 수의 컴포넌트는 담당 구역 전체에, 많은 수의 컴포넌트는 한 지점 둘레에 파티클을 만듭니다.
        merged = columns * rows <= 5
        template = particle_system(f"PB_{name}", per_component, sort, size, width / 2 if merged else 0.3, depth / 2 if merged else 0.3)
        for index in range(columns * rows):
            column, row = divmod(index, rows)
            location = (AREA_X[0] + (column + 0.5) * width + shift, AREA_Y[0] + (row + 0.5) * depth, 0.0)
            component = scene.component(
                "UParticleSystemComponent", f"particle/{index}/system", "ParticleSystemComponent", tickable=True,
                Transform=base.transform(location), **base.primitive_flags(), BodyInstance=base.body_instance(),
                CollisionEnabled=False, Template=template, AutoActivate=True, AttachParent="",
            )
            actors.append(scene.actor("AParticleSystemActor", f"particle/{index}", f"Particle {index:04d}", [component]))
    return {
        "Version": 1,
        "World": {
            "Class": "UWorld", "Id": scene.guid("world"), "Name": f"ParticleBench {name}",
            "PersistentLevel": {"Class": "ULevel", "Id": scene.guid("level"), "Name": "PersistentLevel", "Actors": actors},
            "ActiveCamera": camera["Id"], "InputTarget": "",
        },
        "PerspectiveCamera": {"Location": base.vector(*eye), "Rotation": {"Pitch": pitch, "Yaw": 0.0, "Roll": 0.0}, "FOV": 40.0, "NearClip": 0.05, "FarClip": 1000.0},
    }


def main():
    base.OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, spec in SCENES.items():
        base.write_scene(base.OUTPUT / f"ParticleBench_{name}.masset", build(name, spec))
        print(name)


if __name__ == "__main__":
    main()

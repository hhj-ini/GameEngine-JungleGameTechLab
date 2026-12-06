"""피카츄 백만볼트 파티클(Content/Particles/Thunderbolt.masset)을 다시 만듭니다.

기존 에셋의 Id와 헤더를 그대로 두고 에미터만 교체하므로, 몇 번을 돌려도 같은 결과입니다.
번개 빔은 목표 위 5m에서 목표(0,0,-8)로 내리꽂히고, 맞는 지점(0,0,-8)에 섬광, 충격 고리, 불꽃, 불씨가 터집니다.

사용법: python Games/TowerDefense/Tools/make_pikachu_lightning.py
"""

import json
import struct
from pathlib import Path

ASSET = Path(__file__).resolve().parents[1] / "Content" / "Particles" / "Thunderbolt.masset"
HIT = (0.0, 0.0, -4.0)  # 이펙트는 목표 위 5m에 뜨므로, 번개 끝은 목표 몸 위 1m(머리 높이)입니다.


def vec(x, y=None, z=None):
    return {"X": x, "Y": x if y is None else y, "Z": x if z is None else z}


def dist(constant=0.0, low=None, high=None, lock=False):
    """상수(Mode 0) 또는 범위(Mode 1) 분포입니다. 튜플이면 벡터 분포입니다."""
    vector = isinstance(constant, tuple) or isinstance(low, tuple)
    zero = (0.0, 0.0, 0.0) if vector else 0.0
    pack = (lambda v: vec(*v)) if vector else (lambda v: v)
    result = {
        "Mode": 0 if low is None else 1,
        "Constant": pack(constant if low is None else zero),
        "MinValue": pack(zero if low is None else low),
        "MaxValue": pack(zero if high is None else high),
    }
    if vector:
        result.update(LockAxes=lock, CurveKeysX=[], CurveKeysY=[], CurveKeysZ=[])
    else:
        result.update(CurveKeys=[])
    return result


def keys(points):
    return [{"KeyId": -1, "Time": t, "Value": v, "InterpMode": 1, "ArriveTangent": 0.0, "LeaveTangent": 0.0} for t, v in points]


def curve(points):
    result = dist(1.0)
    result.update(Mode=2, CurveKeys=keys(points))
    return result


def vec_curve(rgb_points):
    """rgb_points: [(시간, (r, g, b)), ...]"""
    result = dist((0.0, 0.0, 0.0))
    result.update(
        Mode=2,
        CurveKeysX=keys([(t, c[0]) for t, c in rgb_points]),
        CurveKeysY=keys([(t, c[1]) for t, c in rgb_points]),
        CurveKeysZ=keys([(t, c[2]) for t, c in rgb_points]),
    )
    return result


def module(name, class_name, **data):
    return {"Class": f"UParticleModule{class_name}", "Data": {"Name": name, "Enabled": True, **data}}


def common(life, size, color, location=(0.0, 0.0, 0.0), spread=(0.0, 0.0, 0.0), velocity=None, size_lock=True):
    low = tuple(c - s for c, s in zip(location, spread))
    high = tuple(c + s for c, s in zip(location, spread))
    return [
        module("Lifetime", "Lifetime", Lifetime=life),
        module("Initial Size", "Size", StartSize=size),
        module("Initial Color", "Color", StartColor=color, StartAlpha=dist(1.0), ClampAlpha=True),
        module("Location", "Location", StartLocation=dist(location) if spread == (0.0, 0.0, 0.0) else dist(low=low, high=high)),
        module("Initial Velocity", "Velocity", StartVelocity=velocity or dist((0.0, 0.0, 0.0)), StartVelocityRadial=dist(0.0)),
    ]


def emitter(name, material, count, modules, rate=0.0, bursts=(), loops=1, max_active=None, type_data=None):
    required = {
        "Name": "Required", "Enabled": True, "EmitterDuration": 1.0, "EmitterLoops": loops, "EmitterDelay": 0.0,
        "DelayFirstLoopOnly": False, "UseLocalSpace": False, "MaxActiveParticles": max_active if max_active is not None else count,
        "Material": material, "SortMode": 0, "InterpolationMethod": 0, "SubImagesHorizontal": 1, "SubImagesVertical": 1,
        "RandomImageTime": 0.0,
    }
    spawn = {
        "Name": "Spawn", "Enabled": True, "Rate": dist(rate), "RateScale": dist(1.0),
        "BurstList": [{"Count": c, "CountLow": -1, "Time": t} for t, c in bursts],
    }
    level = {"Name": "LOD0", "Enabled": True, "RequiredModule": required, "SpawnModule": spawn, "Modules": modules}
    if type_data is not None:
        level["TypeDataModule"] = type_data
    return {"Name": name, "LODLevels": [level]}


def beam(name, count, rate, life, width, hdr, noise_range, frequency, lock_time, sheets=2, tile=1.0, fade=((0.0, 1.0), (0.65, 0.85), (1.0, 0.0))):
    """번개 빔 한 겹입니다. 수명이 짧고 다시 그려져 번쩍이며 재방전하는 것처럼 보입니다."""
    type_data = {"Class": "UParticleModuleTypeDataBeam", "Data": {
        "Name": "Beam Data", "Enabled": True, "BeamMethod": 1, "MaxBeamCount": count, "Sheets": sheets, "Segments": 12,
        "TextureTile": tile, "Distance": 1.0, "TargetPoint": vec(*HIT),
    }}
    modules = [
        module("Lifetime", "Lifetime", Lifetime=dist(low=life[0], high=life[1])),
        module("Initial Size", "Size", StartSize=dist((width,) * 3), ),
        module("Initial Color", "Color", StartColor=dist(hdr), StartAlpha=dist(1.0), ClampAlpha=True),
        module("Initial Velocity", "Velocity", StartVelocity=dist((0.0, 0.0, 0.0)), StartVelocityRadial=dist(0.0)),
        module("Noise", "BeamNoise", Frequency=frequency, NoiseRange=noise_range, NoiseLockTime=lock_time, NoiseSpeed=0.0, Smooth=True, NoiseTessellation=4),
        module("ColorOverLife", "ColorOverLife", ColorOverLife=dist(hdr), AlphaOverLife=curve(fade), ClampAlpha=True),
    ]
    modules[1]["Data"]["StartSize"]["LockAxes"] = True
    return emitter(name, "Materials/Lightning_Additive.masset", count, modules, rate=rate, loops=0, max_active=count, type_data=type_data)


def build():
    emitters = []

    # 번개는 3줄기뿐이고 줄기마다 굵습니다. 후광 하나, 본줄기 둘, 속심 하나가 동시에 보입니다.
    emitters.append(beam("Glow", 1, 7.0, (0.14, 0.2), 4.0, (0.9, 0.55, 0.04), 0.35, 4, 0.06, sheets=1))
    emitters.append(beam("Main", 2, 14.0, (0.12, 0.18), 2.4, (3.2, 2.7, 0.7), 0.3, 5, 0.05, sheets=1))
    emitters.append(beam("Core", 1, 7.0, (0.12, 0.18), 1.0, (5.0, 4.8, 3.6), 0.2, 4, 0.05, sheets=1))

    # 4) 맞는 지점의 섬광: 한 번 크게 번쩍이고 두 번 더 깜빡입니다.
    flash = common(
        dist(low=0.11, high=0.15), dist(low=(3.2, 3.2, 3.2), high=(4.0, 4.0, 4.0), lock=True), dist((6.0, 5.4, 2.0)), location=HIT,
    )
    flash.append(module("SizeMultiplyLife", "SizeMultiplyLife", LifeMultiplier=vec_curve([(0.0, (0.6,) * 3), (1.0, (1.5,) * 3)]), MultiplyX=True, MultiplyY=True, MultiplyZ=True))
    flash.append(module("ColorOverLife", "ColorOverLife", ColorOverLife=dist((6.0, 5.4, 2.0)), AlphaOverLife=curve([(0.0, 1.0), (1.0, 0.0)]), ClampAlpha=True))
    emitters.append(emitter("ImpactFlash", "Materials/Effects/FX_star_06.masset", 3, flash, bursts=[(0.0, 1), (0.10, 1), (0.22, 1)]))

    # 5) 퍼져 나가는 충격 고리.
    ring = common(dist(0.28), dist((0.6, 0.6, 0.6), lock=True), dist((2.4, 1.8, 0.3)), location=(HIT[0], HIT[1], HIT[2] + 0.1))
    ring.append(module("SizeMultiplyLife", "SizeMultiplyLife", LifeMultiplier=vec_curve([(0.0, (0.5,) * 3), (1.0, (6.0,) * 3)]), MultiplyX=True, MultiplyY=True, MultiplyZ=True))
    ring.append(module("ColorOverLife", "ColorOverLife", ColorOverLife=dist((2.4, 1.8, 0.3)), AlphaOverLife=curve([(0.0, 1.0), (1.0, 0.0)]), ClampAlpha=True))
    emitters.append(emitter("Shockwave", "Materials/Effects/FX_circle_02.masset", 2, ring, bursts=[(0.0, 1), (0.12, 1)]))

    # 6) 사방으로 튀는 전기 불꽃.
    sparks = common(
        dist(low=0.22, high=0.42), dist(low=(0.7, 0.7, 0.7), high=(1.4, 1.4, 1.4), lock=True), dist((5.0, 4.2, 0.9)),
        location=HIT, spread=(0.3, 0.3, 0.1), velocity=dist(low=(-6.0, -6.0, 0.5), high=(6.0, 6.0, 6.0)),
    )
    sparks.append(module("Acceleration", "Acceleration", Acceleration=dist((0.0, 0.0, -14.0)), AlwaysInWorldSpace=True))
    sparks.append(module("ColorOverLife", "ColorOverLife", ColorOverLife=dist((5.0, 4.2, 0.9)), AlphaOverLife=curve([(0.0, 1.0), (0.7, 0.8), (1.0, 0.0)]), ClampAlpha=True))
    emitters.append(emitter("Sparks", "Materials/Effects/FX_spark_01.masset", 28, sparks, bursts=[(0.0, 16), (0.1, 12)]))

    # 7) 위로 튀었다 떨어지는 작은 불씨.
    embers = common(
        dist(low=0.3, high=0.6), dist(low=(0.09, 0.09, 0.09), high=(0.18, 0.18, 0.18), lock=True), dist((4.0, 3.0, 0.4)),
        location=HIT, spread=(0.4, 0.4, 0.1), velocity=dist(low=(-3.5, -3.5, 1.5), high=(3.5, 3.5, 6.0)),
    )
    embers.append(module("Acceleration", "Acceleration", Acceleration=dist((0.0, 0.0, -9.8)), AlwaysInWorldSpace=True))
    embers.append(module("ColorOverLife", "ColorOverLife", ColorOverLife=vec_curve([(0.0, (4.0, 3.2, 0.5)), (1.0, (3.0, 0.8, 0.05))]), AlphaOverLife=curve([(0.0, 1.0), (0.8, 0.7), (1.0, 0.0)]), ClampAlpha=True))
    emitters.append(emitter("Embers", "Materials/Effects/FX_circle_05.masset", 40, embers, bursts=[(0.0, 24), (0.12, 16)]))

    # 8) 번개가 시작되는 하늘 쪽 반짝임.
    top = common(dist(low=0.12, high=0.2), dist(low=(1.6, 1.6, 1.6), high=(2.4, 2.4, 2.4), lock=True), dist((3.5, 3.0, 1.0)), location=(0.0, 0.0, 0.0))
    top.append(module("ColorOverLife", "ColorOverLife", ColorOverLife=dist((3.5, 3.0, 1.0)), AlphaOverLife=curve([(0.0, 1.0), (1.0, 0.0)]), ClampAlpha=True))
    emitters.append(emitter("SkyFlash", "Materials/Effects/FX_star_06.masset", 2, top, bursts=[(0.0, 1), (0.1, 1)]))
    return emitters


def main():
    raw = ASSET.read_bytes()
    thumbnail = struct.unpack_from("<I", raw, 40)[0]
    header = bytearray(raw[:44 + thumbnail])
    document = json.loads(raw[44 + thumbnail:])
    document["Emitters"] = build()
    payload = json.dumps(document, indent=2).encode("utf-8")
    struct.pack_into("<Q", header, 16, len(payload) + thumbnail)
    ASSET.write_bytes(bytes(header) + payload)
    print(f"{ASSET.name}: {len(document['Emitters'])} emitters, {len(payload)} bytes")


if __name__ == "__main__":
    main()

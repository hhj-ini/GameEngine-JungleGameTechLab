"""애니메이션 벤치마크 씬(Content/Maps/Benchmark/AnimBench_*.masset)을 생성합니다.

벤치마크 결과를 계속 비교할 수 있도록 출력은 결정적입니다. 같은 스크립트는 항상 같은 바이트를 만듭니다.
씬 구성을 바꾸면 이전 수치와 비교할 수 없으므로 SCENE_VERSION을 올리세요.

사용법: python Games/TowerDefense/Tools/generate_anim_benchmark.py
"""

import json
import math
import struct
import uuid
from pathlib import Path

SCENE_VERSION = 1

CONTENT = Path(__file__).resolve().parent.parent / "Content"
OUTPUT = CONTENT / "Maps" / "Benchmark"

# 이름의 숫자는 캐릭터 수이며 값은 (앞뒤 줄 수, 좌우 칸 수)입니다.
GRIDS = {50: (5, 10), 100: (10, 10), 200: (10, 20), 400: (20, 20)}

SPACING = 1.5
CHARACTER_HEIGHT = 1.9
CHARACTER_RADIUS = 0.6

CAMERA_PITCH = -28.0
CAMERA_FOV = 60.0  # 세로 화각
FIT_ASPECT = 1.5  # 이보다 넓은 화면에서는 모든 캐릭터가 화면 안에 들어옵니다.

MESH = "Characters/UAL1_Standard/UAL1_Standard.masset"
SKELETON = "Characters/UAL1_Standard/UAL1_Standard_Skeleton.masset"
CLIP_PREFIX = "Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_"
CLIPS = [
    "Idle_Loop",
    "Walk_Loop",
    "Walk_Formal_Loop",
    "Jog_Fwd_Loop",
    "Sprint_Loop",
    "Dance_Loop",
    "Crouch_Fwd_Loop",
    "Idle_Talking_Loop",
]
PLAY_RATES = [0.85, 0.9, 0.95, 1.0, 1.05, 1.1, 1.15]
FLOOR_MATERIAL = "Materials/Floor.masset"
SCRIPT = "Scripts/AnimBenchmark.lua"


def vector(x, y, z):
    return {"X": round(x, 6), "Y": round(y, 6), "Z": round(z, 6)}


def transform(location=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0)):
    pitch, yaw, roll = rotation
    return {
        "Location": vector(*location),
        "Rotation": {"Pitch": pitch, "Yaw": yaw, "Roll": roll},
        "Scale": vector(*scale),
    }


class Scene:
    def __init__(self, count):
        self.namespace = uuid.uuid5(uuid.NAMESPACE_URL, f"macaw/anim-benchmark/v{SCENE_VERSION}/{count}")

    def guid(self, key):
        return str(uuid.uuid5(self.namespace, key)).upper()

    def component(self, class_name, key, name, tickable=False, tick_group=0, **fields):
        return {
            "Class": class_name,
            "Id": self.guid(key),
            "Name": name,
            "EditorTickable": tickable,
            "TickGroup": tick_group,
            **fields,
        }

    def actor(self, class_name, key, name, components):
        return {
            "Class": class_name,
            "Id": self.guid(key),
            "Name": name,
            "EditorTickable": False,
            "TickGroup": 0,
            "Visible": True,
            "Components": components,
            "RootComponent": components[0]["Id"],
        }


def body_instance(preset=2, enabled=0):
    return {
        "SimulatePhysics": False,
        "EnableGravity": True,
        "UseCCD": False,
        "MassInKg": 0.0,
        "LinearDamping": 0.01,
        "AngularDamping": 0.05,
        "CollisionPreset": preset,
        "CollisionEnabled": enabled,
        "CollisionResponse": 2,
    }


def primitive_flags():
    return {
        "CastShadow": True,
        "ReceiveShadow": True,
        "ReceivesDecals": True,
        "HiddenInGame": False,
        "GenerateOverlapEvents": False,
    }


def character(scene, index, rows, columns):
    row, column = divmod(index, columns)
    clip = CLIPS[(row * 3 + column) % len(CLIPS)]
    key = f"character/{index}"
    mesh = scene.component(
        "USkeletalMeshComponent", key + "/mesh", "SkeletalMeshComponent", tickable=True,
        Transform=transform(((row - (rows - 1) / 2) * SPACING, (column - (columns - 1) / 2) * SPACING, 0.0), (0.0, -90.0, 0.0)),
        **primitive_flags(),
        BodyInstance=body_instance(),
        Material="",
        SkeletalMesh=MESH,
        Skeleton=SKELETON,
        PhysicsAssetOverride="",
        # 물리 바디 비용이 섞이지 않도록 끕니다.
        CollisionEnabled=False,
        AnimClass="",
        Animation=f"{CLIP_PREFIX}{clip}.masset",
        Looping=True,
        # 같은 클립의 캐릭터가 한 몸처럼 움직이지 않게 하되 값은 고정합니다.
        PlayRate=PLAY_RATES[(index * 3) % len(PLAY_RATES)],
        SingleNodeRootMotionMode=0,
        ApplyRootMotionToActor=False,
        ClothMaxDistanceScale=1.0,
        ClothBlendWeight=1.0,
        ClothWindVelocity=vector(0.0, 0.0, 0.0),
        SlotMaterials=[],
        InactiveAnimGraph="",
        AttachParent="",
    )
    return scene.actor("ASkeletalMeshActor", key, f"Bench Character {index:04d}", [mesh])


def camera_basis():
    pitch = math.radians(CAMERA_PITCH)
    forward = (math.cos(pitch), 0.0, math.sin(pitch))
    up = (-math.sin(pitch), 0.0, math.cos(pitch))
    return forward, up


def fit_camera(rows, columns):
    """모든 캐릭터의 경계가 화면(위쪽 글자 영역 제외) 안에 들어오는 가장 가까운 카메라 위치를 구합니다."""
    forward, up = camera_basis()
    depth_extent = (rows - 1) * SPACING / 2 + CHARACTER_RADIUS
    width_extent = (columns - 1) * SPACING / 2 + CHARACTER_RADIUS
    corners = [(x, y, z) for x in (-depth_extent, depth_extent) for y in (-width_extent, width_extent) for z in (0.0, CHARACTER_HEIGHT)]
    tan_vertical = math.tan(math.radians(CAMERA_FOV) / 2)
    tan_horizontal = tan_vertical * FIT_ASPECT

    def eye_at(distance, shift):
        return [-forward[i] * distance + up[i] * shift for i in range(3)]

    def fits(eye):
        for corner in corners:
            offset = [corner[i] - eye[i] for i in range(3)]
            depth = sum(offset[i] * forward[i] for i in range(3))
            if depth <= 0.1:
                return False
            screen_x = offset[1] / (depth * tan_horizontal)
            screen_y = sum(offset[i] * up[i] for i in range(3)) / (depth * tan_vertical)
            if abs(screen_x) > 0.95 or not -0.95 <= screen_y <= 0.65:
                return False
        return True

    for step in range(20, 4000):
        distance = step * 0.1
        shifts = [index * 0.1 for index in range(-200, 201) if fits(eye_at(distance, index * 0.1))]
        if shifts:
            # 세로 여유가 있으면 가운데 값을 골라 격자가 한쪽에 치우치지 않게 합니다.
            eye = eye_at(distance, shifts[len(shifts) // 2])
            far_depth = max(math.dist(eye, corner) for corner in corners)
            return tuple(round(value, 3) for value in eye), far_depth
    raise RuntimeError("카메라 위치를 찾지 못했습니다.")


def camera(scene, count, eye):
    forward, up = camera_basis()
    camera_component = scene.component(
        "UCameraComponent", "camera/lens", "Camera",
        Transform=transform(eye, (CAMERA_PITCH, 0.0, 0.0)),
        UseFieldOfView=True,
        FieldOfView=CAMERA_FOV,
    )
    components = [camera_component]
    lines = [
        ("Bench Title", f"ANIM BENCH v{SCENE_VERSION}  |  {count} CHARACTERS  |  {len(CLIPS)} CLIPS", 1.02),
        ("Bench Status", "PRESS PLAY TO MEASURE", 0.93),
        ("Bench Result", "-", 0.84),
    ]
    for name, text, height in lines:
        location = tuple(eye[i] + forward[i] * 2.0 + up[i] * height for i in range(3))
        components.append(scene.component(
            "UBillboardTextComponent", "camera/" + name, name,
            Transform=transform(location),
            Text=text,
            TextSize=0.055,
            TextColor={"X": 1.0, "Y": 0.93, "Z": 0.6, "W": 1.0},
            DepthTest=False,
            AttachParent=camera_component["Id"],
        ))
    components.append(scene.component(
        "ULuaScriptComponent", "camera/script", "Benchmark Meter",
        ScriptPath=SCRIPT,
        Enabled=True,
    ))
    return scene.actor("ACameraActor", "camera", "Bench Camera", components)


def floor(scene, rows, columns):
    mesh = scene.component(
        "UStaticMeshComponent", "floor/mesh", "StaticMeshComponent",
        Transform=transform((0.0, 0.0, -0.25), scale=(rows * SPACING + 6.0, columns * SPACING + 6.0, 0.5)),
        **primitive_flags(),
        BodyInstance=body_instance(),
        Material=FLOOR_MATERIAL,
        Primitive=1,
        Mesh="",
        CollisionEnabled=False,
        SlotMaterials=[],
        AttachParent="",
    )
    return scene.actor("AStaticMeshActor", "floor", "Bench Floor", [mesh])


def light_fields(intensity, color, cast_shadows, resolution, bias):
    return {
        "Intensity": intensity,
        "LightColor": {"X": color[0], "Y": color[1], "Z": color[2], "W": 1.0},
        "CastShadows": cast_shadows,
        "ShadowResolution": resolution,
        "ShadowResolutionScale": 1.0,
        "ShadowBiasPreset": bias,
        "ShadowSlopeBiasPreset": bias,
        "ShadowSharpen": 0.0,
        "ShadowSourceRadius": 0.1,
    }


def lights(scene, shadow_distance):
    sun = scene.component(
        "UDirectionalLightComponent", "sun/light", "DirectionalLightComponent",
        Transform=transform((0.0, 0.0, 20.0), (-45.0, 35.0, 0.0)),
        **light_fields(1.6, (1.0, 0.95, 0.88), True, 2048, 10),
        CascadeCount=4,
        ShadowDistance=shadow_distance,
        CascadeTransitionFraction=0.2,
        SourceAngle=3.0,
        AtmosphereSunLight=False,
        AttachParent="",
    )
    ambient = scene.component(
        "UAmbientLightComponent", "ambient/light", "AmbientLightComponent",
        Transform=transform((0.0, 0.0, 8.0)),
        **light_fields(0.45, (0.79, 0.88, 1.0), False, 1024, 4),
        AttachParent="",
    )
    return [
        scene.actor("ADirectionalLightActor", "sun", "Bench Sun", [sun]),
        scene.actor("AAmbientLightActor", "ambient", "Bench Ambient", [ambient]),
    ]


def build(count, rows, columns):
    scene = Scene(count)
    eye, far_depth = fit_camera(rows, columns)
    view = camera(scene, count, eye)
    actors = [view, *lights(scene, float(math.ceil(far_depth + 5.0))), floor(scene, rows, columns)]
    actors += [character(scene, index, rows, columns) for index in range(rows * columns)]
    return {
        "Version": 1,
        "World": {
            "Class": "UWorld",
            "Id": scene.guid("world"),
            "Name": f"AnimBench {count}",
            "PersistentLevel": {
                "Class": "ULevel",
                "Id": scene.guid("level"),
                "Name": "PersistentLevel",
                "Actors": actors,
            },
            "ActiveCamera": view["Components"][0]["Id"],
            "InputTarget": "",
        },
        "PerspectiveCamera": {
            "Location": vector(*eye),
            "Rotation": {"Pitch": CAMERA_PITCH, "Yaw": 0.0, "Roll": 0.0},
            "FOV": CAMERA_FOV,
            "NearClip": 0.05,
            "FarClip": 1000.0,
        },
    }


def write_scene(path, document):
    payload = json.dumps(document, indent=2).encode("utf-8")
    # FAssetFile 버전 3 헤더: 매직, 버전, 종류(Scene=1), 본문 크기, GUID(없음), 썸네일 크기(없음).
    header = struct.pack("<8sIIQ16sI", b"MACAWAST", 3, 1, len(payload), bytes(16), 0)
    path.write_bytes(header + payload)


def main():
    for reference in [MESH, SKELETON, FLOOR_MATERIAL, SCRIPT] + [f"{CLIP_PREFIX}{clip}.masset" for clip in CLIPS]:
        if not (CONTENT / reference).is_file():
            raise SystemExit(f"Missing asset: {reference}")

    OUTPUT.mkdir(parents=True, exist_ok=True)
    for count, (rows, columns) in GRIDS.items():
        assert count == rows * columns
        path = OUTPUT / f"AnimBench_{count:03d}.masset"
        write_scene(path, build(count, rows, columns))
        print(f"{path.relative_to(CONTENT)}  {path.stat().st_size / 1024:.0f} KiB")


if __name__ == "__main__":
    main()

"""placements.json의 배치를 decoration_design.json에 적은 메시로 맵 사본에 넣습니다. 표준 라이브러리만 씁니다.

사용: python apply_decoration.py                         # 메시를 적은 slot만 Map_Decorated.masset에 넣음
      python apply_decoration.py --placeholder           # 메시가 없는 slot은 기본 도형으로 넣음(위치 확인용)
      python apply_decoration.py --tier 2                # tier 2까지만(3은 바닥 잔장식)
      python apply_decoration.py --map <원본> --out <결과>
원본 맵은 바꾸지 않습니다. 다시 실행하면 이름이 DECO_로 시작하는 액터를 지우고 새로 넣습니다.
"""
import argparse
import json
import math
import struct
import uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONTENT = HERE.parents[2] / "Content"
MESH_ASSET = 2
PREFIX = "DECO_"
NAMESPACE = uuid.uuid5(uuid.NAMESPACE_URL, "macaw/tower-defense/decoration")
# 기본 도형 대역: (EPrimitiveType, 가로 배율 = 지름, 세로 배율). 큐브와 구는 한 변(지름)이 1m입니다.
PLACEHOLDER = {"backdrop": 2, "vegetation": 2, "rock": 1, "wall": 1, "ground": 1, "obstacle": 1, "landmark": 2, "prop": 1}


def read_asset(path):
    """(종류, GUID, 썸네일, 본문)을 돌려줍니다."""
    data = path.read_bytes()
    if data[:8] != b"MACAWAST":
        raise SystemExit(f"Macaw 에셋이 아닙니다: {path}")
    version, kind, size = struct.unpack_from("<IIQ", data, 8)
    header = {1: 24, 2: 40, 3: 44}[version]
    guid = data[24:40] if version >= 2 else bytes(16)
    thumbnail = data[header + size:] if version == 3 else b""
    return kind, guid, thumbnail, data[header:header + size]


def mesh_bounds(reference):
    path = CONTENT / reference
    if not path.is_file():
        raise SystemExit(f"메시가 없습니다: {path}")
    kind, _, _, payload = read_asset(path)
    if kind != MESH_ASSET:
        raise SystemExit(f"정적 메시 에셋이 아닙니다: {reference}")
    count = struct.unpack_from("<I", payload, 0)[0]
    values = struct.unpack_from(f"<{count * 3}f", payload, 4)
    low = [min(values[axis::3]) for axis in range(3)]
    high = [max(values[axis::3]) for axis in range(3)]
    return low, high


def guid(key):
    return str(uuid.uuid5(NAMESPACE, key)).upper()


def actor(item, spec, location, scale, mesh, primitive, yaw):
    name = f"{PREFIX}{item['slot']}_{item['id']}"
    component = guid(name + "/mesh")
    return {
        "Class": "AStaticMeshActor", "Id": guid(name), "Name": name, "EditorTickable": False, "TickGroup": 0, "Visible": True,
        "Components": [{
            "Class": "UStaticMeshComponent", "Id": component, "Name": "StaticMeshComponent", "EditorTickable": False, "TickGroup": 0,
            "Transform": {"Location": dict(zip("XYZ", location)), "Rotation": {"Pitch": 0.0, "Yaw": yaw, "Roll": 0.0}, "Scale": dict(zip("XYZ", scale))},
            "CastShadow": spec["castShadow"], "ReceiveShadow": True, "CollisionEnabled": item["block"], "Mesh": mesh, "Primitive": primitive, "AttachParent": "",
            # 장식은 광선을 통과시켜야 풀 위를 눌러도 지면에 이동 명령이 내려갑니다.
            "RaycastEnabled": False,
        }],
        "RootComponent": component,
    }


def place(item, spec, meshes, placeholder):
    if not meshes:
        if not placeholder:
            return None
        kind = PLACEHOLDER[spec["group"]]
        width, height = item["r"] * 2, item["h"]
        location = (item["x"], item["y"], round(item["z"] + height / 2, 3))
        return actor(item, spec, location, (width, width, height), "", kind, item["yaw"])
    entry = meshes[item["variant"] % len(meshes)]
    entry = {"path": entry} if isinstance(entry, str) else entry
    if "scale" in item:                              # 절벽 조각은 배치기가 정한 위치와 배율을 그대로 씁니다.
        mesh_bounds(entry["path"])
        return actor(item, spec, (item["x"], item["y"], item["z"]), tuple(item["scale"]), entry["path"], 1, item["yaw"])
    low, high = mesh_bounds(entry["path"])
    tall = max(high[2] - low[2], 0.01)
    wide = max((high[0] - low[0] + high[1] - low[1]) / 4, 0.01)      # 가로 두 변의 평균 반지름
    if item["block"] and "trunk" not in item:        # 줄기만 막는 나무는 잎이 반지름 밖으로 나가도 됩니다.
        # 길을 막는 것은 통행 검사에 쓴 반지름을 넘지 않게 가장 긴 가로 변에 맞춥니다.
        limit = item["r"] / max(high[0] - low[0], high[1] - low[1]) * 2
    else:
        limit = item["r"] * (1.25 if "stretch" in entry else 1.35) / wide
    if "stretch" in entry:
        # 돌처럼 늘여도 되는 것은 가로·높이를 따로 맞추되, 세로/가로 배율 비를 [하한, 상한]으로 묶습니다.
        flat, up = limit, item["h"] / tall
        ratio_low, ratio_high = entry["stretch"]
        if up / flat < ratio_low:
            flat = up / ratio_low
        elif up / flat > ratio_high:
            up = flat * ratio_high
    else:
        # 목표 높이에 맞추되, 가로가 목표 반지름을 크게 넘으면 줄입니다.
        flat = up = min(item["h"] / tall, limit)
    yaw = (item["yaw"] + entry.get("yawOffset", 0.0)) % 360
    angle = math.radians(yaw)
    if entry.get("origin"):
        # 메시 원점이 기준점입니다(나무는 줄기 밑동, 늘어지는 풀은 절벽 끝).
        location = (item["x"], item["y"], item["z"])
    else:
        cx, cy = (low[0] + high[0]) / 2 * flat, (low[1] + high[1]) / 2 * flat
        location = (round(item["x"] - (cx * math.cos(angle) - cy * math.sin(angle)), 3),
                    round(item["y"] - (cx * math.sin(angle) + cy * math.cos(angle)), 3),
                    round(item["z"] - low[2] * up, 3))
    return actor(item, spec, location, (round(flat, 4), round(flat, 4), round(up, 4)), entry["path"], 1, yaw)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--map", type=Path, default=CONTENT / "Maps" / "Map.masset")
    parser.add_argument("--out", type=Path, default=CONTENT / "Maps" / "Map_Decorated.masset")
    parser.add_argument("--tier", type=int, default=3, choices=(1, 2, 3))
    parser.add_argument("--placeholder", action="store_true")
    options = parser.parse_args()
    if options.out.resolve() == options.map.resolve():
        raise SystemExit("원본 맵에는 쓰지 않습니다. --out에 다른 파일을 지정하세요.")

    design = json.loads((HERE / "decoration_design.json").read_text(encoding="utf-8"))
    placements = json.loads((HERE / "placements.json").read_text(encoding="utf-8"))
    kind, identity, thumbnail, payload = read_asset(options.map)
    document = json.loads(payload.decode("utf-8"))
    level = document["World"]["PersistentLevel"]
    if any(a["Class"] == "ALandscape" and a.get("HeightEdits") for a in level["Actors"]):
        print("경고: 맵의 지형이 조각 도구로 수정됐습니다. 배치 높이는 원본 높이맵 기준이므로 뜨거나 묻힐 수 있습니다.")
    level["Actors"] = [a for a in level["Actors"] if not a["Name"].startswith(PREFIX)]

    added, missing = [], {}
    for item in placements["instances"]:
        spec = design["slots"][item["slot"]]
        if spec["tier"] > options.tier:
            continue
        result = place(item, spec, spec["meshes"], options.placeholder)
        if result is None:
            missing[item["slot"]] = missing.get(item["slot"], 0) + 1
        else:
            added.append(result)
    level["Actors"] += added

    body = json.dumps(document, indent=4, ensure_ascii=False).encode("utf-8")
    if options.out.exists():
        identity = read_asset(options.out)[1]
    else:
        identity = bytes(16)
    options.out.parent.mkdir(parents=True, exist_ok=True)
    options.out.write_bytes(struct.pack("<8sIIQ16sI", b"MACAWAST", 3, kind, len(body), identity, 0) + body)
    print(f"{len(added)}개를 넣었습니다: {options.out} ({options.out.stat().st_size / 1048576:.1f} MiB)")
    if missing:
        print("메시가 없어 건너뛴 slot:", ", ".join(f"{k}({v})" for k, v in sorted(missing.items())))


if __name__ == "__main__":
    main()

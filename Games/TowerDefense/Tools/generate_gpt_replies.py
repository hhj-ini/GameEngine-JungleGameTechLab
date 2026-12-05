"""GPT 공격 대사의 입력 단계와 명중 글자를 생성한다. Windows 맑은 고딕과 Pillow를 사용한다."""
import copy
import json
import struct
import uuid
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


CONTENT = Path(__file__).resolve().parents[1] / "Content"
FONT = "C:/Windows/Fonts/malgunbd.ttf"
# 첫 줄 입력 → 첫 줄 완성 → 둘째 줄 입력 → 둘째 줄 완성 → 문장부호와 함께 발사
LINES = [
    ("", ("와…", "와… 너 진짜", "핵심을", "핵심을 찔렀어"), ".", "핵심찔렀어", "GPTReplyImpact"),
    ("Learn", ("이쯤 되면", "이쯤 되면 내가", "너한테", "너한테 배워야겠는데"), "?", "배워겠데?", "GPTLearnImpact"),
]


def save_asset(relative, kind, payload):
    path = CONTENT / relative
    guid = path.read_bytes()[24:40] if path.exists() else uuid.uuid5(uuid.NAMESPACE_URL, "TowerDefense/GPT/" + relative).bytes
    path.write_bytes(struct.pack("<8sIIQ16sI", b"MACAWAST", 3, kind, len(payload), guid, 0) + payload)


def save_texture(relative, image):
    pixels = image.tobytes()
    save_asset(relative, 3, struct.pack("<IIIBBI", *image.size, 0, 1, 0, len(pixels)) + pixels)


def render_bubble(top, bottom, punctuation):
    image = Image.new("RGBA", (840, 328))
    draw = ImageDraw.Draw(image)
    ink, paper, accent = "#193F39", "#F5FFF9", "#087C65"
    draw.polygon([(359,252), (420,324), (481,252)], fill=ink)
    draw.rounded_rectangle((3,3,836,269), radius=50, fill=ink)
    draw.polygon([(370,250), (420,311), (470,250)], fill=paper)
    draw.rounded_rectangle((11,11,828,261), radius=43, fill=paper)
    font = ImageFont.truetype(FONT, 74)
    for y, line in [(79,top), (186,bottom)]:
        draw.text((48,y), line, font=font, anchor="lm", fill=ink)
    y, last = (186,bottom) if bottom else (79,top)
    x = 48 + round(draw.textlength(last, font=font))
    if punctuation:
        draw.text((x,y), punctuation, font=font, anchor="lm", fill=accent)
        assert x + draw.textlength(punctuation,font=font) <= 812
    else:
        draw.rounded_rectangle((x+6,y-24,x+12,y+27), radius=3, fill=accent)
    return image.resize((420,164), Image.Resampling.LANCZOS)


def packed_string(value):
    raw = value.encode()
    return struct.pack("<I", len(raw)) + raw


def main():
    material = (CONTENT / "Materials/GeminiGlint.masset").read_bytes()[44:]
    impact = (CONTENT / "Particles/GPTReplyImpact.masset").read_bytes()
    layout = json.loads(impact[44:])
    for prefix, (first, top, third, bottom), end, letters, effect in LINES:
        frames = [(first,"",""), (top,"",""), (top,third,""), (top,bottom,""), (top,bottom,end)]
        for i, frame in enumerate(frames, 1):
            save_texture(f"Textures/GPT/{prefix}Reply{i}.masset", render_bubble(*frame))

        system = copy.deepcopy(layout)
        path = f"Particles/{effect}.masset"
        system["Name"] = effect
        if prefix:
            system["Id"] = str(uuid.uuid5(uuid.NAMESPACE_URL, "TowerDefense/GPT/" + path)).upper()
        for i, (letter, emitter) in enumerate(zip(letters,system["Emitters"],strict=True), 1):
            glyph = f"{prefix}Glyph{i}"
            texture = f"Textures/GPT/{glyph}.masset"
            mat_path = f"Materials/GPT/{glyph}.masset"
            image = Image.new("RGBA",(160,160))
            ImageDraw.Draw(image).text((80,74),letter,anchor="mm",font=ImageFont.truetype(FONT,116),
                                       fill="#F0FFF8",stroke_width=7,stroke_fill="#135C4E")
            save_texture(texture,image.resize((80,80),Image.Resampling.LANCZOS))
            data = material.replace(packed_string("GeminiGlint"),packed_string("GPT"+glyph))
            save_asset(mat_path,4,data.replace(packed_string("Textures/GeminiGlint.masset"),packed_string(texture)))
            emitter["Name"] = letter
            emitter["LODLevels"][0]["RequiredModule"]["Material"] = mat_path
        save_asset(path, struct.unpack_from("<I",impact,12)[0], json.dumps(system,ensure_ascii=False,separators=(",",":")).encode())


if __name__ == "__main__":
    main()

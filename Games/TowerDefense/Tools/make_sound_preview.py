"""올스타 유닛 사운드 미리듣기 페이지를 만든다.

현재 게임 소리(Content/Audio), 변환된 후보(Candidates/_Converted), 아직 변환 전인 ogg 원본을 이벤트별로 모아 SourceAssets/AllStar/Audio/SoundPreview.html에 쓴다.
파일 목록과 소리 자체를 페이지 안에 넣어 두므로 어디서 열어도 재생된다. 후보를 바꾸면 다시 실행한다.

사용: python -I Games/TowerDefense/Tools/make_sound_preview.py
"""
import base64
import json
import os
from pathlib import Path
import re
import wave

GAME = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
AUDIO = os.path.join(GAME, "SourceAssets", "AllStar", "Audio")
CONTENT = os.path.join(GAME, "Content", "Audio")
CANDIDATES = os.path.join(AUDIO, "Candidates")
CONVERTED = os.path.join(CANDIDATES, "_Converted")
PAGE = os.path.join(AUDIO, "SoundPreview.html")

# 변환 스크립트의 테이크 최대 길이. 이 길이에 닿은 테이크는 잘린 것이다.
CAPS = {
    "Trainee_KeyHit": 0.35, "Trainee_KeycapRattle": 0.5, "LunchBell": 3.0, "Coach_QuestionLaunch": 0.6,
    "Coach_QuestionHit": 0.8, "Coach_CancelFizzle": 1.0, "Coach_AuraUp": 0.5, "GPT_Letter": 0.12, "GPT_Pop": 0.4,
    "GPT_Hit": 0.6, "Gemini_Bell": 1.2, "Gemini_Hit": 0.6, "Claude_Charge": 1.2, "Claude_Stroke": 0.5,
    "Claude_Hit": 0.5, "Santa_Bonus": 4.0, "Dino_Warning": 1.0, "Dino_Jump": 0.4, "Dino_Hit": 0.5,
    "Coach_Death": 1.5, "GPT_Death": 1.5, "Gemini_Death": 1.5, "Claude_Death": 1.5, "Dino_Death": 1.5,
    "Confirm": 0.3, "Denied": 0.5, "Deploy": 0.6, "Wave": 1.5, "MenuHover": 0.15, "MenuBack": 0.4, "Victory": 6.0, "Defeat": 6.0,
}

# (묶음, 이벤트, 제목, 종류, 언제 나는지, 시연, 메모)
EVENTS = [
    ("정글러", "Trainee_KeyHit", "키보드 명중", "combat", "AttackHit 순간. 세 랩 공통", "burst", "실제 기계식 키보드 녹음이 가장 좋다"),
    ("정글러", "Trainee_KeycapRattle", "키캡이 튀는 꼬리음", "combat", "명중음 바로 뒤, 키캡 파티클과 함께", "burst", ""),
    ("정글러", "GameLab_Tap", "게임랩 “타닥” ×2", "combat", "공격 전 두 번 두드림. 마지막 “탁”은 명중음", "", "키보드 명중 후보를 작게 재사용하거나 녹음"),
    ("정글러", "GameLab_Select", "게임랩 선택", "voice", "유닛 또는 병력판 카드 클릭", "", "게임? / 게임 하러 오세요 / 게임 최고"),
    ("정글러", "SWAI_Select", "SW-AI랩 선택", "voice", "유닛 또는 병력판 카드 클릭", "", "밥? / 밥 먹으러 가자 / 밥 먹을 시간이다 / 밥 먹자"),
    ("정글러", "GameTechLab_Select", "게임테크랩 선택", "voice", "유닛 또는 병력판 카드 클릭", "", "잠깐만 / 티원 / 가면감 / GMG / 한판고 / 야르"),
    ("정글러", "GameTechLab_Death", "게임테크랩 사망", "voice", "정글러 사망", "", "이럴 수가"),
    ("정글러", "GameLab_Death", "게임랩 사망", "voice", "정글러 사망", "", "제제이야"),
    ("정글러", "SWAI_Death", "SW-AI랩 사망", "voice", "정글러 사망", "", "쥐쥐"),
    ("정글러", "LunchBell", "점심 종", "event", "점심 이벤트 때 한 번", "", ""),
    ("코치", "Coach_QuestionLaunch", "질문 스턴 발사", "combat", "손에서 물음표나 느낌표가 떠나는 순간", "", ""),
    ("코치", "Coach_QuestionHit", "질문 스턴 명중 “띠용”", "combat", "적이 멈출 때", "", ""),
    ("코치", "Coach_CancelFizzle", "공룡 돌진 취소", "warning", "예고 중이던 공룡이 질문 스턴에 맞을 때", "", ""),
    ("코치", "Coach_AuraUp", "오라 ↑", "combat", "아군이 코치 범위에 들어올 때", "", "아주 작게"),
    ("GPT", "GPT_Letter", "글자 찍힘", "combat", "칭찬 대사 입력 단계마다", "letters", "네 구절을 입력하며 음높이가 올라간다"),
    ("GPT", "GPT_Pop", "발사 “톡”", "combat", "마지막 문장부호가 찍히는 순간", "", ""),
    ("GPT", "GPT_Hit", "명중 · 글자 조각", "combat", "말풍선이 글자 조각으로 흩어질 때", "", ""),
    ("Gemini", "Gemini_Bell", "“딩” / “링”", "combat", "첫 별 / 두 번째 별", "interval", "두 번째는 5도 위"),
    ("Gemini", "Gemini_Hit", "별 명중", "combat", "별마다", "burst", ""),
    ("Claude", "Claude_Charge", "발사 직전 가속", "combat", "반 바퀴 가속", "", ""),
    ("Claude", "Claude_Stroke", "획 분리 “슥”", "combat", "주황 획이 로고에서 빠져나갈 때", "", ""),
    ("Claude", "Claude_Hit", "획 명중", "combat", "획이 표적에 닿을 때", "", ""),
    ("크롬 공룡", "Dino_Warning", "돌진 예고", "warning", "몸을 낮추는 순간", "", "원작의 100점 도달 소리"),
    ("크롬 공룡", "Dino_Jump", "도약", "combat", "낮게 뛰어오를 때", "", "원작 점프 소리"),
    ("크롬 공룡", "Dino_Hit", "충돌", "combat", "정글러를 밀칠 때", "", "원작 충돌 소리"),
    ("사망", "Coach_Death", "코치 쓰러짐", "event", "코치가 죽을 때", "", "만화식 낙하 휘파람, 털썩"),
    ("사망", "GPT_Death", "GPT 오류", "event", "GPT 로고가 죽을 때", "", "응답 생성 오류처럼 글리치·에러음"),
    ("사망", "Gemini_Death", "Gemini 별 깨짐", "event", "Gemini 별이 죽을 때", "", "유리 깨짐, 내려가는 음"),
    ("사망", "Claude_Death", "Claude 꺼짐", "event", "Claude 로고가 죽을 때", "", "안으로 꺼지는 소리, 전기 글리치"),
    ("사망", "Dino_Death", "공룡 게임 오버", "event", "크롬 공룡이 죽을 때", "", "원작은 게임 오버 때 충돌음(hit)을 낸다"),
    ("UI", "Confirm", "명령 확인", "event", "우클릭 이동·공격 명령, 건물 액션, 설정 메뉴 선택", "burst", "연타해도 거슬리지 않게 짧고 작게"),
    ("UI", "Denied", "거절", "event", "배치 불가, 비활성 버튼, 훈련 실패", "", ""),
    ("UI", "Deploy", "배치", "event", "타워·병력 배치 성공", "", ""),
    ("UI", "Wave", "웨이브 시작", "event", "웨이브가 시작될 때", "", "음악 위에서도 들리게"),
    ("UI", "MenuHover", "메뉴 커서", "event", "메뉴 버튼에 마우스를 올릴 때", "burst", "아주 작게"),
    ("UI", "MenuBack", "뒤로·닫기", "event", "메뉴 BACK, 창 닫기", "", ""),
    ("UI", "Victory", "승리", "event", "결과 화면 승리", "", "짧은 음악 또는 음성"),
    ("UI", "Defeat", "패배", "event", "결과 화면 패배", "", "짧은 음악 또는 음성"),
    ("참고", "Santa_Bonus", "산타 (담당 밖)", "event", "산타 폭격 연출 참고용", "", ""),
]

PACKS = [
    # Helton Yan의 "EXPLDsgn_Anime …"이 Shapeforms의 "EXPLDsgn_…"보다 먼저 걸려야 한다.
    (r"^(ELECSprk|FGHT|MAGSpel|SWSH|TOONWhis|FRWKMisc|EXPLDsgn_Anime)", "Helton Yan 소년만화", "CC BY 4.0"),
    (r"^(BUTTON|CASSETTE|HIT_|WHOOSH|Glyph|EXPLDsgn|Future Hologram|Static Glitch|Electric Glitch|UIGlitch)", "Shapeforms", "재배포 불가"),
    (r"^(COMType|PAPR|MAGMisc|OBJMisc)", "Sonniss GDC", "재배포 불가"),
    (r"^(Retro |Game Over|Malfunction)", "FreeSFX", "라이선스 확인"),
    (r"^JDSherbert", "JDSherbert 픽셀 UI", "라이선스 확인"),
    (r"^(click|impact|question|mouseclick|error_|glitch_|game_over|select_|drop_|maximize_|minimize_|bong_|tick_|scroll_|rollover|back_|close_|you_|mission_|round\.)", "Kenney", "CC0"),
    (r"^(bell_deng|train_crossing|Plonk)", "출처 미상", "출처 확인"),
    (r"^(score-reached|button-press|hit)\.ogg$", "Chromium 원작", "BSD"),
]


def pack_of(name):
    for pattern, pack, license in PACKS:
        if re.search(pattern, name):
            return pack, license
    return "임시 파일", "출처 기록 없음"


def short_name(stem):
    stem = re.sub(r"_344 Audio.*$", "", stem)
    stem = re.sub(r"^(JDSherbert - Pixel UI SFX Pack - )", "", stem)
    stem = re.sub(r"[^0-9A-Za-z]+", "", stem.title())
    return stem[:28] or "Clip"


def seconds(path):
    try:
        with wave.open(path) as w:
            return round(w.getnframes() / w.getframerate(), 3)
    except Exception:
        return None


def rel(path):
    return os.path.relpath(path, AUDIO).replace(os.sep, "/")


def originals(event):
    """후보 원본. ogg를 디코딩한 같은 이름의 .wav는 빼고 ogg 이름으로 남긴다."""
    folder = os.path.join(CANDIDATES, event)
    names = sorted(os.listdir(folder)) if os.path.isdir(folder) else []
    stems = {os.path.splitext(n)[0] for n in names if n.lower().endswith(".ogg")}
    return [n for n in names if not (n.lower().endswith(".wav") and os.path.splitext(n)[0] in stems)]


def decoded(event, name):
    return os.path.isfile(os.path.join(CANDIDATES, event, os.path.splitext(name)[0] + ".wav"))


# TDSoundBank와 같이 파일명 끝의 두 자리 변형 번호를 떼어 이벤트별로 묶는다.
current_files = {}
for path in sorted(Path(CONTENT).rglob("*.wav")):
    event = re.sub(r"_[0-9]{2}$", "", path.stem)
    current_files.setdefault(event, []).append(path)

groups = []
for group, event, title, kind, trigger, demo, note in EVENTS:
    entry = {"id": event, "title": title, "kind": kind, "trigger": trigger, "demo": demo, "note": note,
             "current": [], "candidates": []}
    for path in current_files.get(event, []):
        name = path.relative_to(CONTENT).as_posix()
        entry["current"].append({"src": rel(path), "name": name, "seconds": seconds(str(path))})

    sources = {short_name(os.path.splitext(n)[0]): n for n in originals(event)}
    converted = os.path.join(CONVERTED, event)
    if os.path.isdir(converted):
        for name in sorted(os.listdir(converted)):
            if not name.endswith(".wav"):
                continue
            path = os.path.join(converted, name)
            match = re.match(rf"{re.escape(event)}__(.+)_t(\d+)\.wav$", name)
            source = sources.get(match.group(1), name) if match else name
            pack, license = pack_of(source)
            length = seconds(path)
            entry["candidates"].append({
                "src": rel(path), "name": name, "source": source, "take": int(match.group(2)) if match else 1,
                "seconds": length, "cut": bool(length and event in CAPS and length >= CAPS[event] - 0.005),
                "pack": pack, "license": license, "raw": False})
    for name in originals(event):
        if name.lower().endswith(".ogg") and not decoded(event, name):
            pack, license = pack_of(name)
            entry["candidates"].append({"src": rel(os.path.join(CANDIDATES, event, name)), "name": name, "source": name,
                                        "take": 1, "seconds": None, "cut": False, "pack": pack, "license": license, "raw": True})
    if not groups or groups[-1]["name"] != group:
        groups.append({"name": group, "events": []})
    groups[-1]["events"].append(entry)

# 소리를 페이지 안에 넣는다. 상대 경로로 두면 앱 미리보기나 복사본처럼 원래 폴더 밖에서 열 때 전부 재생에 실패한다.
MIME = {".wav": "audio/wav", ".ogg": "audio/ogg"}
audio = {}
for g in groups:
    for e in g["events"]:
        for item in e["current"] + e["candidates"]:
            if item["src"] in audio:
                continue
            with open(os.path.join(AUDIO, item["src"]), "rb") as f:
                body = base64.b64encode(f.read()).decode("ascii")
            audio[item["src"]] = f"data:{MIME[os.path.splitext(item['src'])[1].lower()]};base64,{body}"

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "sound_preview_template.html"), encoding="utf-8") as f:
    template = f.read()
page = template.replace("/*__DATA__*/null", json.dumps(groups, ensure_ascii=False))
page = page.replace("/*__AUDIO__*/{}", json.dumps(audio))
with open(PAGE, "w", encoding="utf-8") as f:
    f.write(page)

total = sum(len(e["candidates"]) for g in groups for e in g["events"])
print(f"{PAGE} · 이벤트 {sum(len(g['events']) for g in groups)}개 · 후보 {total}개 · 소리 {len(audio)}개 · {len(page.encode()) / 1e6:.1f}MB")

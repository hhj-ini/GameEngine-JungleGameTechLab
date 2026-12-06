"""Candidates의 WAV 후보를 게임 규격(16비트 PCM, 모노, 44.1kHz)으로 바꾼다.

여러 테이크가 이어진 파일은 무음 구간으로 잘라 테이크마다 하나씩 만든다.
앞쪽 무음은 자르고, 끝에 페이드를 넣고, 이벤트별 목표 피크로 맞춘다.
결과는 Candidates/_Converted/<이벤트>/ 에 두고 같은 폴더에 들어 보기용 index.html을 만든다.

사용: python -I convert_sound_candidates.py <Candidates 경로>
numpy·audioop 없이 표준 라이브러리만 쓴다.
"""
import array
import html
import math
import os
import re
import sys
import wave

ROOT = sys.argv[1]
OUT = os.path.join(ROOT, "_Converted")
RATE = 44100

# 이벤트: (목표 피크 dBFS, 테이크 최대 길이 초, 테이크로 자를지)
EVENTS = {
    "Trainee_KeyHit": (-7, 0.35, True),
    "Trainee_KeycapRattle": (-9, 0.5, True),
    "LunchBell": (-1, 3.0, False),
    "Coach_QuestionLaunch": (-4, 0.6, True),
    "Coach_QuestionHit": (-3, 0.8, True),
    "Coach_CancelFizzle": (-3, 1.0, True),
    "Coach_AuraUp": (-8, 0.5, True),
    "GPT_Letter": (-10, 0.12, True),
    "GPT_Pop": (-5, 0.4, True),
    "GPT_Hit": (-7, 0.6, True),
    "Gemini_Bell": (-4, 1.2, False),
    "Gemini_Hit": (-8, 0.6, True),
    "Claude_Charge": (-5, 1.2, True),
    "Claude_Stroke": (-4, 0.5, True),
    "Claude_Hit": (-6, 0.5, True),
    "Santa_Bonus": (-2, 4.0, False),
    "Dino_Warning": (-2, 1.0, False),
    "Dino_Jump": (-6, 0.4, False),
    "Dino_Hit": (-4, 0.5, False),
    # 사망음: 한 번만 나므로 크게, 길이는 1.5초까지. 음성("Game Over", "Malfunction")이 있는 쪽은 자르지 않는다.
    "Coach_Death": (-3, 1.5, True),
    "GPT_Death": (-3, 1.5, False),
    "Gemini_Death": (-3, 1.5, True),
    "Claude_Death": (-3, 1.5, True),
    "Dino_Death": (-3, 1.5, False),
    # UI: 자주 나는 명령·메뉴 소리는 작고 짧게, 결과 음악은 길고 크게.
    "Confirm": (-8, 0.3, True),
    "Denied": (-6, 0.5, True),
    "Deploy": (-5, 0.6, True),
    "Wave": (-3, 1.5, False),
    "MenuHover": (-14, 0.15, True),
    "MenuBack": (-9, 0.4, True),
    "Victory": (-2, 6.0, False),
    "Defeat": (-2, 6.0, False),
}
MAX_TAKES = 4
WINDOW = int(RATE * 0.01)       # 엔벌로프 창 10ms
ACTIVE_DB = -36                 # 피크 창 대비 이 밑은 쉼으로 본다
TAIL_DB = -50                   # 꼬리는 여기까지 살린다
MERGE_GAP = 0.12                # 이보다 짧은 쉼은 한 테이크로 묶는다
MIN_TAKE = 0.03


def read(path):
    with wave.open(path) as w:
        channels, width, rate, frames = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        data = w.readframes(frames)
    if width == 2:
        values = array.array("h")
        values.frombytes(data)
        scale = 32768.0
    elif width == 3:
        values = [int.from_bytes(data[i:i + 3], "little", signed=True) for i in range(0, len(data), 3)]
        scale = 8388608.0
    elif width == 4:
        values = array.array("i")
        values.frombytes(data)
        scale = 2147483648.0
    else:
        raise ValueError(f"{width * 8}비트는 지원하지 않는다")
    mono = [sum(values[i:i + channels]) / (channels * scale) for i in range(0, len(values), channels)]
    return mono, rate


def resample(samples, rate):
    if rate == RATE:
        return samples
    if rate > RATE:
        # 내리기 전에 상자 필터로 고음을 깎아 앨리어싱을 줄인다.
        width = max(1, round(rate / RATE))
        if width > 1:
            acc, out = 0.0, []
            for i, v in enumerate(samples):
                acc += v
                if i >= width:
                    acc -= samples[i - width]
                out.append(acc / min(i + 1, width))
            samples = out
    step = rate / RATE
    count = int(len(samples) / step)
    last = len(samples) - 1
    out = []
    for i in range(count):
        pos = i * step
        j = int(pos)
        frac = pos - j
        a = samples[j]
        b = samples[j + 1] if j < last else a
        out.append(a + (b - a) * frac)
    return out


def envelope(samples):
    return [math.sqrt(sum(v * v for v in samples[i:i + WINDOW]) / max(1, len(samples[i:i + WINDOW])))
            for i in range(0, len(samples), WINDOW)]


def takes(samples, split, cap):
    env = envelope(samples)
    top = max(env) if env else 0
    if top <= 0:
        return []
    active = top * 10 ** (ACTIVE_DB / 20)
    tail = top * 10 ** (TAIL_DB / 20)
    runs, start, quiet = [], None, 0
    gap_windows = int(MERGE_GAP / 0.01)
    for i, level in enumerate(env):
        if level >= active:
            if start is None:
                start = i
            quiet = 0
            end = i
        elif start is not None:
            quiet += 1
            if quiet > gap_windows:
                runs.append((start, end))
                start, quiet = None, 0
    if start is not None:
        runs.append((start, end))
    if not split and runs:
        runs = [(runs[0][0], runs[-1][1])]

    peak_sample = max(abs(v) for v in samples)
    result = []
    for index, (first, last) in enumerate(runs):
        # 짧은 조각은 잡음으로 본다. 다만 파일 전체가 짧은 클릭 하나(Kenney click 9ms 등)면 그대로 쓴다.
        if (last - first + 1) * 0.01 < MIN_TAKE and len(runs) > 1:
            continue
        # 공격음이 잘리지 않게 창 안에서 실제로 소리가 시작하는 샘플을 찾는다.
        begin = max(0, first * WINDOW - WINDOW)
        while begin < len(samples) and abs(samples[begin]) < peak_sample * 0.02:
            begin += 1
        begin = max(0, begin - int(RATE * 0.002))
        limit = runs[index + 1][0] * WINDOW if index + 1 < len(runs) else len(samples)
        stop_window = last
        while stop_window + 1 < len(env) and (stop_window + 1) * WINDOW < limit and env[stop_window + 1] >= tail:
            stop_window += 1
        stop = min(limit, (stop_window + 1) * WINDOW, begin + int(cap * RATE))
        result.append((samples[begin:stop], stop == begin + int(cap * RATE)))
        if len(result) == MAX_TAKES:
            break
    return result


def finish(take, cut, target_db):
    take = list(take)
    fade_in = min(len(take), int(RATE * 0.001))
    for i in range(fade_in):
        take[i] *= i / fade_in
    fade_out = min(len(take), int(RATE * (0.03 if cut else 0.005)))
    for i in range(fade_out):
        take[-1 - i] *= i / fade_out
    peak = max((abs(v) for v in take), default=0)
    if peak > 0:
        gain = 10 ** (target_db / 20) / peak
        take = [v * gain for v in take]
    return take


def write(path, samples):
    data = array.array("h", (max(-32768, min(32767, round(v * 32767))) for v in samples))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data.tobytes())


def short_name(stem):
    stem = re.sub(r"_344 Audio.*$", "", stem)
    stem = re.sub(r"^(JDSherbert - Pixel UI SFX Pack - )", "", stem)
    stem = re.sub(r"[^0-9A-Za-z]+", "", stem.title())
    return stem[:28] or "Clip"


os.makedirs(OUT, exist_ok=True)
report, skipped = {}, []
for event, (target, cap, split) in EVENTS.items():
    source_dir = os.path.join(ROOT, event)
    if not os.path.isdir(source_dir):
        continue
    out_dir = os.path.join(OUT, event)
    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        os.remove(os.path.join(out_dir, old))
    for name in sorted(os.listdir(source_dir)):
        source = os.path.join(source_dir, name)
        if not name.lower().endswith(".wav"):
            # ogg는 브라우저로 디코딩한 같은 이름의 .wav가 옆에 있으면 그것으로 처리된다.
            if not os.path.isfile(os.path.join(source_dir, os.path.splitext(name)[0] + ".wav")):
                skipped.append(f"{event}/{name} (WAV 아님)")
            continue
        try:
            samples, rate = read(source)
        except Exception as error:
            skipped.append(f"{event}/{name} ({error})")
            continue
        samples = resample(samples, rate)
        found = takes(samples, split, cap)
        for number, (take, cut) in enumerate(found, 1):
            file = f"{event}__{short_name(os.path.splitext(name)[0])}_t{number}.wav"
            write(os.path.join(out_dir, file), finish(take, cut, target))
            report.setdefault(event, []).append((file, len(take) / RATE, name, cut))
        print(f"{event}: {name} → 테이크 {len(found)}개", flush=True)

page = ["<!doctype html><meta charset=utf-8><title>사운드 후보</title>",
        "<style>body{font:14px sans-serif;margin:24px;background:#1b1e24;color:#f4f5f7}h2{margin-top:28px;color:#05d182}"
        "td{padding:2px 10px;vertical-align:middle}audio{height:28px}.s{color:#a3abb7}</style>",
        "<h1>올스타 사운드 후보 (16비트 · 모노 · 44.1kHz)</h1>"]
for event, items in report.items():
    target, cap, _ = EVENTS[event]
    page.append(f"<h2>{html.escape(event)}</h2><p class=s>목표 피크 {target}dBFS · 최대 {cap}초</p><table>")
    for file, seconds, source, cut in items:
        rel = f"{event}/{file}"
        page.append(f"<tr><td><audio controls preload=none src=\"{html.escape(rel)}\"></audio></td>"
                    f"<td>{html.escape(file)}</td><td class=s>{seconds:.2f}초{' · 잘림' if cut else ''}</td>"
                    f"<td class=s>{html.escape(source)}</td></tr>")
    page.append("</table>")
if skipped:
    page.append("<h2>변환하지 않은 파일</h2><ul>" + "".join(f"<li>{html.escape(s)}</li>" for s in skipped) + "</ul>")
with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as f:
    f.write("\n".join(page))

print("총", sum(len(v) for v in report.values()), "개 생성")
print("건너뜀:", *skipped, sep="\n  ")

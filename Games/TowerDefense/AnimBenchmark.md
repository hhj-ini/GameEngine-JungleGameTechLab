# 애니메이션 벤치마크

스켈레탈 애니메이션 성능을 계속 비교하기 위한 고정 씬입니다.

## 씬 구성 (v1)

| 맵 (`Content/Maps/Benchmark/`) | 캐릭터 | 배치 (앞뒤 × 좌우) |
|---|---|---|
| `AnimBench_050.masset` | 50 | 5 × 10 |
| `AnimBench_100.masset` | 100 | 10 × 10 |
| `AnimBench_200.masset` | 200 | 10 × 20 |
| `AnimBench_400.masset` | 400 | 20 × 20 |

- 캐릭터는 `UAL1_Standard`이며, 반복 클립 8종과 재생 속도 7단계(0.85~1.15)를 고정된 규칙으로 배정합니다.
- 캐릭터마다 단일 노드 애니메이션 인스턴스가 포즈를 따로 계산합니다.
- 물리 바디, Lua 컨트롤러, 애니메이션 그래프, 블렌딩, 클로스, 파티클은 없습니다. 이 항목들의 비용은 이 씬으로 잴 수 없습니다.
- 그림자를 내는 방향광 하나, 환경광 하나, 바닥, 고정 카메라가 있습니다. 화면비 1.5 이상이면 모든 캐릭터가 화면에 들어옵니다.

## 실행

### 게임 런타임

```powershell
.\Games\TowerDefense\Tools\run_anim_benchmark.ps1 -Count 100
```

스크립트 실행이 막혀 있으면 `powershell -ExecutionPolicy Bypass -File .\Games\TowerDefense\Tools\run_anim_benchmark.ps1 -Count 100`을 사용합니다.

창은 1280×720이고 **VSync가 항상 켜져 있습니다.** 모니터 주사율보다 빠른 구성은 상한에 붙어서 차이가 보이지 않습니다.

스크립트는 `TowerDefense.mproject`의 렌더링 설정(예: `ForwardShading`)을 그대로 쓰고 `DefaultGameMode`만 뺍니다.

### 에디터

1. `TowerDefense.mproject`를 열고 `File → Open Level...`에서 벤치마크 맵을 엽니다.
2. 콘솔에 `Allow Tearing on`(VSync 끄기)과 `stat unit`을 입력합니다. CPU 구간을 더 보려면 `stat world`, `stat render`, `stat shadow`를 씁니다.
3. Play를 누릅니다. 에디터 월드에서는 애니메이션이 움직이지 않습니다.

## 결과 읽기

화면 위쪽에 측정값이 나옵니다. 5초 준비 후 20초 구간을 반복해서 측정하고, 직전 구간의 결과를 보여 줍니다.

`AVG` 평균, `P50`/`P95`/`P99` 백분위, `MAX` 최댓값(모두 ms), `N` 프레임 수입니다.

`CLAMPED`가 보이면 그 결과는 쓰지 마세요. 엔진이 프레임 시간을 0.1초로 제한해서, 10 FPS 이하에서는 실제보다 좋게 나옵니다. 더 적은 캐릭터 맵을 쓰거나 에디터의 `stat unit`을 봅니다.

## 비교할 때 고정할 것

- Release 빌드, 같은 PC, 같은 전원 설정
- 같은 실행 방식(게임 런타임끼리, 에디터끼리). 에디터는 뷰포트 크기와 패널 구성도 같게 둡니다.
- 같은 VSync 설정과 그림자 설정
- 같은 `ForwardShading` 설정. 바꾸면 이전 수치와 비교할 수 없습니다.
- 브랜치를 바꾸면 **다시 빌드한 뒤** 측정합니다.
- 두 번 이상 실행해서 편차를 확인합니다.

## 참고 측정값

2026-12-03, 작업 PC, `master`(`76db5b35`) 상태에서 22:37에 빌드한 게임 런타임, TowerDefense 설정(`ForwardShading` 꺼짐), 구성별 1회 측정입니다. 에디터를 함께 켜 둔 상태였으므로 **정식 기준값은 다른 프로그램을 끄고 다시 재세요.**

| 캐릭터 | AVG (ms) | P95 (ms) | 작업 집합 메모리 (MB) |
|---|---|---|---|
| 50 | 39.35 | 42.01 | 300 |
| 100 | 79.73 (`CLAMPED` 2프레임) | 83.52 | 503 |
| 200 | 측정 불가 (0.1초 제한) | - | 901 |
| 400 | 측정 불가 (0.1초 제한) | - | 1696 |

같은 빌드에서 `ForwardShading`을 켜고 끄며 잰 50캐릭터 평균은 38.57ms와 38.09ms로 차이가 작았습니다.

## 씬 다시 만들기

맵은 `Tools/generate_anim_benchmark.py`가 만듭니다. 에디터에서 맵을 저장하지 마세요. 실수로 저장했으면 다시 생성합니다.

```powershell
python .\Games\TowerDefense\Tools\generate_anim_benchmark.py
```

같은 스크립트는 항상 같은 파일을 만듭니다. 씬 구성을 바꾸면 이전 수치와 비교할 수 없으므로 `SCENE_VERSION`을 올리고 이 문서를 갱신합니다.

측정기는 `Content/Scripts/AnimBenchmark.lua`입니다.

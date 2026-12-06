# TowerDefense HUD 테마 교체 지시서 — 중립 차콜 + 민트 포인트

이 문서는 UI를 수정하는 작업자(사람 또는 AI)에게 그대로 넘기는 지시서다. 이번 작업 범위는 **색 교체**뿐이다. 배치·크기·앵커·입력·문구·아이콘은 바꾸지 않는다. 배치 규칙은 [UISystem.md](UISystem.md)를 따른다.

**목표.** 포인트 색은 로고와 나침반 아이콘의 민트 `#05D182` 하나로 유지한다. 지금 HUD가 전부 초록으로 보이는 이유는 프레임 `#25312C`, 빈 홈 `#38453E`, 보조 글자 `#BDCCC3`, 먹색 `#17211D`에 모두 초록 기가 섞여 있기 때문이다. 이 바탕색들을 초록 기 없는 중립 차콜과 흰색으로 바꾼다. 화면 면적 비율은 차콜 프레임 약 60%, 흰 키캡·회색 글자 30%, 민트 10% 이하로 맞춘다. 깔끔한 격투 게임 메뉴처럼 검정·흰색의 강한 대비 위에 신호색 하나만 얹는 방향이다. 전장이 모래와 수풀의 따뜻한 색이므로, 프레임에 살짝 차가운 무채색을 써서 전장과 분리한다. 다른 게임의 엠블럼, 플레이어 색 슬롯, 장식 모티프는 가져오지 않는다.

**토큰.** 아래 표의 이름을 코드 상수명으로 쓴다. 실수 값은 `FVector4{R, G, B, A}`에 그대로 넣을 수 있게 소수 셋째 자리까지 적었다.

| 토큰 | Hex | FVector4 | 쓰는 곳 |
|---|---|---|---|
| `Frame` | `#1B1E24` | `{0.106f, 0.118f, 0.141f, 0.98f}` | 모든 도킹 프레임과 메뉴 패널의 바탕, PanelFrame.png 노드의 틴트 |
| `FrameDeep` | `#0F1115` | `{0.059f, 0.067f, 0.082f, 1}` | 미니맵 바탕, 프레임 안에 한 단계 더 깊은 영역 |
| `Slot` | `#30353E` | `{0.188f, 0.208f, 0.243f, 1}` | 빈 명령 홈, 게이지 트랙, 비활성 버튼 면, 미리보기 바탕 |
| `Line` | `#3A404A` | `{0.227f, 0.251f, 0.290f, 1}` | 구분선, 한 단계 밝은 패널 면 |
| `Key` | `#F4F5F7` | `{0.957f, 0.961f, 0.969f, 1}` | 누를 수 있는 키캡 면, 프레임 위 본문 글자 |
| `KeyHover` | `#DCE9E3` | `{0.863f, 0.914f, 0.890f, 1}` | 키캡 호버 면. 테두리를 상태별로 그릴 수 있으면 `Key` 면에 2px `Mint` 테두리를 우선 쓴다 |
| `Ink` | `#121418` | `{0.071f, 0.078f, 0.094f, 1}` | 키캡·민트 위 글자와 아이콘, 메뉴 뒤 어둡게 덮는 막(`A 0.58`) |
| `Sub` | `#A3ABB7` | `{0.639f, 0.671f, 0.718f, 1}` | 프레임 위 보조 글자, 단축키 표기, 비활성 라벨 |
| `Mint` | `#05D182` | `{0.020f, 0.820f, 0.510f, 1}` | 선택, 현재 고른 명령, 누름 확정, 아군, 생산·체력 진행, 유효 배치 |
| `MintHover` | `#3FE3A0` | `{0.247f, 0.890f, 0.627f, 1}` | 이미 민트인 버튼의 호버 |
| `MintDeep` | `#00895A` | `{0.000f, 0.537f, 0.353f, 1}` | 흰 키캡 위에 민트를 선·글자로 그려야 할 때만 |
| `Gold` | `#FFC23D` | `{1.000f, 0.761f, 0.239f, 1}` | 골드 아이콘, 가격, 처치 보상. 예외는 보상의 순간 두 곳뿐이다: 새로 출격한 병력 카드의 2초 테두리, 결과 화면의 MVP. 카운트다운·사거리·잠김 조건에는 쓰지 않는다 |
| `Alert` | `#FF5C6C` | `{1.000f, 0.361f, 0.424f, 1}` | 골드 부족, 배치 거절, 체력 위험. 항상 글자·×·빗금과 함께 쓴다 |
| `Enemy` | `#F7FAFF` | `{0.970f, 0.980f, 1.000f, 1}` | 적 표식. 흰색에 마름모·빗금 모양으로 구분한다 |

**색 사용 규칙.**
- 민트는 상태 신호로만 쓴다. 패널 바탕, 장식선, 제목, 아이콘 색칠에는 쓰지 않는다.
- 흰 키캡 위에 `Mint`를 선이나 글자로 쓰지 않는다. 대비가 1.84:1밖에 안 된다. 필요하면 `MintDeep`(4.07:1)을 쓴다.
- 민트 면 위에는 흰 글자를 올리지 않는다(2.0:1). 항상 `Ink`(9.2:1)를 쓴다.
- 차콜 위 글자는 `Key`(15.3:1)나 `Sub`(7.2:1)만 쓴다. 민트 글자는 8.3:1, 골드는 10.4:1, 경고는 5.6:1이다.
- 아군과 적, 유효와 거절을 색만으로 구분하지 않는다. 아군은 사각, 적은 마름모와 빗금, 유효는 체크나 출격 방향, 거절은 ×나 빗금을 함께 그린다. 빨강·초록 색각이상 대응이다.
- 버튼 상태는 다음과 같이 그린다.

  | 상태 | 표현 |
  |---|---|
  | 기본 | `Key` 면, `Ink` 글자 |
  | 호버·포커스 | `KeyHover`, 또는 `Key` 면에 2px `Mint` 테두리 |
  | 누름 | `Mint` 면 |
  | 선택·현재 명령 | `Mint` 면, `Ink` 글자 |
  | 비활성 | `Slot` 면, `Sub` 아이콘, 부족한 값은 `Alert` 글자(예: `NEED 50`) |
  | 빈 홈 | `Slot` |

**바꿀 위치.** 현재 색은 C++ 세 파일과 masset 네 개에 흩어져 하드코딩돼 있다. 파일마다 `Ink`, `Paper`, `JungleGreen`을 따로 선언하고 있으니, 먼저 `Source/TowerDefense/Public/TowerDefense/Input/TDHUDPalette.h` 같은 공용 헤더를 만든다. 위 토큰을 `inline constexpr`로 한 번만 정의하고, 세 파일이 이 헤더를 참조하게 바꾸기를 권한다. 줄 번호는 이 문서를 쓴 시점의 작업 트리 기준이다.

| 위치 | 현재 | 교체 |
|---|---|---|
| `Source/TowerDefense/Private/Input/ATDBattlefieldHUD.cpp:45-47` | `Ink` `{0.090,0.129,0.114}`, `JungleGreen`, `Paper` `{0.961,0.945,0.906}` | `Ink`, `Mint`, `Key` |
| 같은 파일 `:101`, `:115` | 선택 테두리·아군 칠 `JungleGreen` | `Mint` 유지 |
| 같은 파일 `:116`, `:967` | 적 칠 `{0.97,0.98,1}`, 미니맵 적 `Paper` | `Enemy` |
| 같은 파일 `:121` | 미니맵 바탕 `{0.075,0.10,0.13}` | `FrameDeep` |
| 같은 파일 `:249` | 배치 강조 `Blocked ? Paper : JungleGreen` | `Blocked ? Alert : Mint`. ×·빗금 모양은 유지 |
| 같은 파일 `:324-327` | 호버 `{0.77,0.96,0.84}`, 누름 `JungleGreen`, 라벨 `Ink` | 호버 `KeyHover`, 누름 `Mint`, 라벨 `Ink` |
| 같은 파일 `:726-739` | 다중 선택 `Empty {.22,.27,.24}`, `Active {.76,.94,.82}`, 기본 `Paper` | `Empty`→`Slot`, `Active`→`Mint`, 기본 `Key` |
| 같은 파일 `:1050` | 외곽선 `Paper` | `Key` |
| 같은 파일 `:1182` | 상세 글자 `{0.87,0.89,0.91}` | `Sub`. 주요 수치는 `Key` |
| `Source/TowerDefense/Private/Input/TDCommandMenu.cpp:34` | `Ink`, `Face`, `JungleGreen` | `Ink`, `Key`, `Mint` |
| 같은 파일 `:289` | 미리보기 바탕 `{.19,.25,.22}` | `Slot` |
| 같은 파일 `:316-320` | 채움 호버 `{.27,.91,.64}`, 빈 버튼 호버 `{.77,.96,.84}`, 누름 `{.70,.90,.77}` | 채움 호버 `MintHover`, 빈 버튼 호버 `KeyHover`, 누름 `Mint` |
| `Source/TowerDefense/Private/Input/TDDeploymentControls.cpp:31`, `:49` | 배치 테두리 민트 `A 0.95`, 격자 `{0.51,0.98,0.71,0.50}` | 테두리 `Mint` `A 0.95`, 격자 `Mint` `A 0.50` |
| 같은 파일 `:55`, `:191` | `Ink`, 선택 `JungleGreen` / 기본 `{.961,.945,.906}` | `Ink`, `Mint` / `Key` |
| `Games/TowerDefense/Content/UI/BattlefieldHUD.masset` | 노드 `Color`: `#F5F1E7`×34, `#17211D`×30, `#38453E`×15, `#25312C a0.98`×8, `#0E1314 a0.92`×1, `#BDCCC3`×1 | `Key`, `Ink`, `Slot`, `Frame`, `FrameDeep a0.92`, `Sub`. `#05D182`와 `#FFFFFF`는 유지 |
| 같은 파일, 61개 노드 기본값 | `BackgroundColor #1C2430`, `FillColor #33B8F2`, `BorderColor #577599` (파란 계열) | `Frame`, `Mint`, `Line`. 렌더에 안 쓰이는 값이어도 맞춰 둔다 |
| `CommandMenu.masset`, `MatchResult.masset` | `#F5F1E7`, `#17211D`(`a0.58` 포함), `#25312C`, `#BDCCC3`, `#38453E`, `#42534B` | `Key`, `Ink`(알파 유지), `Frame`, `Sub`, `Slot`, `Line` |
| `FieldGuide.masset` | 옅은 초록 카드 `#D1DFCF` `#D9EFDF` `#DCE7D9`, 어두운 초록 `#384A3F` `#45554B` `#304138` `#163F31`, `#F5F1E7` | 옅은 카드는 `Key` 또는 `#E4E7EB`, 어두운 초록은 같은 명도의 `Slot`·`Line`·`Frame`, `#F5F1E7`은 `Key`. 초록 기가 남는 면이 없어야 한다 |
| `Games/TowerDefense/Content/UI/PanelFrame.png` | 흰 9슬라이스. 색은 노드 `Color` 틴트로 들어간다 | 이미지는 그대로 두고 노드 틴트만 `Frame`으로 바꾼다 |

`Source/TowerDefense/Private/Units/ATDUnit.cpp:116`의 유닛 상태 텍스트 색은 디버그 표시이므로 범위 밖이다.

**masset 편집 주의.** `.masset`은 바이너리 헤더 뒤에 JSON 본문이 붙은 형식이다. 헤더 16~23바이트에 본문 길이가 `Uint64`로 들어 있다. `FAssetFile.cpp`는 파일 크기가 `헤더 + 본문 길이 + 썸네일 길이`와 정확히 같지 않으면 로드를 거부한다. 따라서 둘 중 하나로 편집한다.
- 에디터의 위젯 편집기에서 바꾸고 저장한다.
- 스크립트로 본문을 바꾸고 길이 필드를 다시 쓴다.

텍스트 에디터로 숫자 자릿수가 달라지게 고치면 에셋이 깨진다. BattlefieldHUD.masset은 한 줄 JSON이고, 나머지 셋은 들여쓰기된 JSON이다.

**문서 갱신.** 색 교체 후 [UISystem.md](UISystem.md) §2의 제목과 색 표를 이 토큰으로 바꾼다. 제목은 "흑연색 프레임과 정글 그린"에서 "중립 차콜과 민트 포인트"로 바꾸고, "아군은 로고의 녹색" 같은 문장은 그대로 둔다. `UITheme.png`는 실제 실행 화면을 1280×720으로 다시 찍어 교체한다.

**완료 확인.**
1. 빌드한다. MapGame을 Editor PIE와 Standalone에서 각각 실행해 타이틀 메뉴, 조작 안내(FieldGuide), 전투 HUD, 일시정지, 결과(MatchResult)를 모두 열어 본다.
2. 전투 HUD에서 명령판의 기본·호버·누름·선택·비활성(골드 부족)·빈 홈 상태가 위 표대로 보이는지 확인한다. 다중 선택 카드, 배치 격자의 유효·거절, 미니맵의 아군·적 표식, 생산 대기열 진행률도 확인한다.
3. 아래 검색 결과가 0이어야 한다(공용 팔레트 헤더 정의 제외).
   ```
   rg -n "0\.090f, 0\.129f|\.961f, \.945f|0\.77f, 0\.96f|\.77f, \.96f|\.70f, \.90f|\.22f, \.27f|\.19f, \.25f|JungleGreen|Paper\b|Face\b" Source/TowerDefense
   ```
   masset은 Python으로 `Color`, `BackgroundColor`, `FillColor`, `BorderColor`를 모아, 위 토큰 밖의 색이 남지 않았는지 확인한다.
4. 스크린숏을 흑백으로 바꿔 봐도 키캡과 빈 홈, 선택과 비선택이 구분되는지 본다. 색각이상 시뮬레이터(Color Oracle 등)로 아군과 적, 유효와 거절이 모양으로 구분되는지도 본다.
5. 실행해 보지 못한 화면이나 상태가 있으면 "미확인"으로 보고한다. 통과로 적지 않는다.

**참고.** [Xbox Accessibility Guideline 102: Contrast](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102) · [Game Accessibility Guidelines — 색만으로 필수 정보를 전달하지 않기](https://gameaccessibilityguidelines.com/ensure-no-essential-information-is-conveyed-by-a-fixed-colour-alone/) · [Unity — 접근성 기초(텍스트 대비 4.5:1)](https://unity.com/blog/video-game-accessibility-basics)

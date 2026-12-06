# 올스타 유닛 사운드 원본

담당 범위(정글러 3종, 코치, AI 로고 3종, 크롬 공룡)의 소리 원본과 후보를 모아 둔 곳이다. 게임이 읽는 파일은 여기서 골라 다듬은 뒤 `Content/Audio/Units/<유닛>/`에 넣는다. UI 효과음은 `Content/Audio/UI/`에 둔다.

## 게임에 넣는 파일 규격

엔진은 **16비트 PCM WAV**만 읽는다.

- 모노, 44.1kHz 권장
- 앞쪽 무음 없이 시작하고 끝에 5ms 페이드
- 피크 -1dBFS. 예고음 > 음성 > 자주 반복되는 타격음(약 -6dB) 순으로 크기를 둔다
- 이름은 `<유닛>_<이벤트>_<번호>.wav`. 같은 이벤트에 `_01`~`_04` 변형을 두면 재생할 때 하나를 골라 피치를 살짝 흔든다

## 크롬 공룡 원작 소리 (`ChromeDino/Original`)

Chromium `components/neterror/resources/sounds`에서 받았다. 원본 이름은 `.mp3`지만 실제로는 Ogg Vorbis라 확장자를 고쳤다. BSD 3조항 라이선스다. [원본 폴더](https://github.com/chromium/chromium/tree/main/components/neterror/resources/sounds) · [라이선스](ChromeDino/Original/LICENSE-Chromium.txt)

| 파일 | 원작에서 | 이 게임에서 |
|---|---|---|
| `button-press.ogg` | 점프 | 돌진 도약 |
| `hit.ogg` | 충돌 | 정글러를 밀칠 때 |
| `score-reached.ogg` | 100점 도달 | 돌진 예고 |

## 후보 (`Candidates`)

다운로드 폴더의 팩에서 이벤트별로 골라 복사했다. 재배포가 안 되는 팩이 섞여 있어 이 폴더는 git에 올리지 않는다(`Candidates/.gitignore`). 다시 모으려면 같은 팩을 내려받아 각 폴더에 넣으면 된다.

24비트·96kHz 파일과 여러 테이크가 한 파일에 이어진 파일(소년만화 팩은 7~15초)이 많다. [변환 스크립트](../../../Tools/convert_sound_candidates.py)가 WAV 후보를 테이크마다 잘라 게임 규격으로 바꿔 `Candidates/_Converted/<이벤트>/`에 넣는다.

ogg 후보(Kenney, 공룡 원작)는 파이썬 표준 라이브러리로 디코딩할 수 없어서 브라우저(`OfflineAudioContext.decodeAudioData`)로 44.1kHz 모노 16비트 WAV로 풀어 같은 폴더에 같은 이름의 `.wav`로 두었다. 변환 스크립트는 이 `.wav`를 다른 후보와 똑같이 처리한다. 공룡 원작은 `Candidates/Dino_*`에 복사해 두었다.

```powershell
python -I Games/TowerDefense/Tools/convert_sound_candidates.py Games/TowerDefense/SourceAssets/AllStar/Audio/Candidates
```

## 미리듣기 (`SoundPreview.html`)

이 폴더의 `SoundPreview.html`을 Chrome이나 Edge로 열면 이벤트마다 지금 게임 소리와 후보(변환본, ogg 원본, 공룡 원작)를 나란히 들어 볼 수 있다. 연타·글자·딩→링 시연 버튼으로 게임에서처럼 이어 들을 수 있고, 마음에 드는 후보를 "고르기"로 표시한 뒤 "고른 목록 복사"를 누르면 `<이벤트>_01.wav ← 원본` 목록이 나온다. 소리가 페이지 안에 들어 있어 어디로 옮겨 열어도 재생된다. 재배포가 안 되는 후보도 들어 있으므로 git에는 올리지 않는다(`.gitignore`). 후보를 바꾸거나 처음 받았을 때 페이지를 다시 만든다.

```powershell
python -I Games/TowerDefense/Tools/make_sound_preview.py
```

고른 파일은 `<이벤트>_01.wav`처럼 이름을 바꿔 `Content/Audio/Units/<유닛>/`에 넣는다.

## 게임에 넣은 소리

`Content/Audio/Units/` 아래 전투 효과음은 `Candidates/_Converted`의 변환본을 이름만 바꿔 복사한 것이다.

| 게임 파일 | 원본 | 출처 | 재생 위치 |
|---|---|---|---|
| `Trainee/Trainee_KeyHit_01.wav` | `click_002.ogg` | Kenney (CC0) | `ATDTrainee::OnKeyboardHit` |
| `Trainee/Trainee_KeycapRattle_01.wav` | `CASSETTE_RATTLE_12.wav` | Shapeforms | `ATDTrainee::OnKeyboardHit` |
| `Coach/Coach_QuestionLaunch_01.wav` | `question_002.ogg` | Kenney (CC0) | `ATDCoach::Tick` 질문 스턴 발사 |
| `Coach/Coach_QuestionHit_01.wav` | `Plonk.wav` | 출처 미상 | `ATDCoachQuestion::Tick` 명중 |
| `Coach/Coach_AuraUp_01.wav` | `JDSherbert … Select 1 (Sine)` | JDSherbert | `ATDUnit::UpdateCoachAura` 진입, 0.4초 쿨다운 |
| `GPT/GPT_Letter_01.wav` | `JDSherbert … Cursor 3 (Sine)` | JDSherbert | 네 구절 입력, 순서대로 음높이 상승 |
| `GPT/GPT_Pop_01.wav` | `Retro Blop 18.wav` | FreeSFX | 문장부호가 붙고 말풍선이 발사될 때 |
| `GPT/GPT_Hit_01.wav` | `impactGlass_light_002.ogg` | Kenney (CC0) | 말풍선이 표적에 명중할 때 |
| `ChromeDino/Dino_Warning_01.wav` | `score-reached.ogg` | Chromium (BSD) | 돌진 방향을 고정하고 몸을 낮출 때 |
| `ChromeDino/Dino_Jump_01.wav` | `button-press.ogg` | Chromium (BSD) | 예고가 끝나고 도약할 때 |
| `ChromeDino/Dino_Hit_01.wav` | `hit.ogg` | Chromium (BSD) | 돌진이 아군에게 적중할 때 |
| `Coach/Coach_CancelFizzle_01.wav` | `Retro Turn Off 12.wav` | FreeSFX | `ATDChromeDino::OnQuestionStun` 예고·돌진 중일 때 |
| `Gemini/Gemini_Bell_01.wav` | `Retro Instrument - crystal - C00.wav` | FreeSFX | `ATDGemini::HandleAnimNotify` 첫 별 "딩", 두 번째 별은 ×1.498(5도 위) "링" |
| `Gemini/Gemini_Hit_01.wav` | `ELECSprk_Anime Spark 1.wav` 테이크 2 | Helton Yan (CC BY 4.0) | `ATDGeminiStar::FinishImpact` 명중 |
| `Claude/Claude_Charge_01.wav` | `MAGSpel_Anime Ability Charge 5.wav` 테이크 4 | Helton Yan (CC BY 4.0) | `ATDClaude::PlayAttackMotion` 가속 시작 |
| `Claude/Claude_Stroke_01.wav` | `SWSH_Anime Fly 2.wav` 테이크 3 | Helton Yan (CC BY 4.0) | `ATDClaude::Tick` 획 발사 |
| `Claude/Claude_Hit_01.wav` | `FGHTImpt_Anime Melee 2.wav` 테이크 3 | Helton Yan (CC BY 4.0) | `ATDClaudeStroke::FinishImpact` 명중 |
| `Coach/Coach_Death_01.wav` | `Retro Descending Short 20.wav` | FreeSFX | `ATDCoach::HandleDeath` |
| `GPT/GPT_Death_01.wav` | `error_004.ogg` | Kenney (CC0) | `ATDGPT::HandleDeath` |
| `Gemini/Gemini_Death_01.wav` | `Future Hologram Turn Off_02.wav` | Shapeforms | `ATDGemini::HandleDeath` |
| `Claude/Claude_Death_01.wav` | `EXPLDsgn_Anime Explosion 1.wav` 테이크 3 | Helton Yan (CC BY 4.0) | `ATDClaude::HandleDeath` |
| `ChromeDino/Dino_Death_01.wav` | `hit.ogg` | Chromium (BSD) | `ATDChromeDino::HandleDeath`. 원작도 게임 오버 때 충돌음을 낸다 |
| `Santa/Santa_Bonus_01.wav` | `MAGMisc_Magic Christmas Bells 2` | Sonniss GDC | 산타 연출용. 아직 재생하는 코드 없음 |

UI 소리는 `Content/Audio/UI/`에 둔다. 예전 임시 `Confirm.wav`, `Denied.wav`, `Wave.wav`는 같은 이벤트의 변형으로 섞이지 않도록 지웠다. `Deploy.wav`는 그대로 쓴다.

| 게임 파일 | 원본 | 출처 | 재생 위치 |
|---|---|---|---|
| `UI/Confirm_01.wav` | `JDSherbert … Select 2 (Sine)` | JDSherbert | 명령 확인, 건물 액션, 메뉴 선택 |
| `UI/Denied_01.wav` | `JDSherbert … Error 2 (Sine)` | JDSherbert | 배치 불가, 훈련 실패 |
| `UI/Wave_01.wav` | `Retro Event StereoUP 02.wav` | FreeSFX | 웨이브 시작 |
| `UI/MenuHover_01.wav` | `JDSherbert … Cursor 1 (Sine)` | JDSherbert | `HandleMenuKeys` 메뉴 줄 커서 이동 |
| `UI/MenuBack_01.wav` | `JDSherbert … Popup Close 1 (Sine)` | JDSherbert | BACK 줄, Esc로 뒤로 |
| `UI/Victory_01.wav` | `Retro Success Melody 01 - sawtooth lead 1.wav` | FreeSFX | `OnMatchEnded` 승리 |
| `UI/Defeat_01.wav` | `Retro Negative Long 12.wav` | FreeSFX | `OnMatchEnded` 패배 |

피치를 직접 준 소리(GPT 글자 음계, Gemini 딩·링)는 타격음의 ±5% 피치 흔들기를 하지 않는다. Gemini는 공격마다 기준음만 ±3% 바꾸고 두 음의 5도 간격은 유지한다. Helton Yan 소리는 CC BY 4.0이라 크레딧에 표기해야 한다.

| 폴더 | 이벤트 | 후보 |
|---|---|---|
| `Trainee_KeyHit` | 정글러 키보드 명중 | 카세트 버튼 3종, 타자기 스페이스, Kenney 클릭 3종 |
| `Trainee_KeycapRattle` | 키캡이 튀는 꼬리음 | 카세트 덜컹임, Kenney 플라스틱·가벼운 충돌 |
| `LunchBell` | 점심 종 | 딩동댕 종 2종(출처 미상), 레트로 벨 |
| `Coach_QuestionLaunch` | 질문 스턴 발사 | Kenney `question` 3종 |
| `Coach_QuestionHit` | 질문 스턴 명중 "띠용" | Plonk(출처 미상), 레트로 점프 2종 |
| `Coach_CancelFizzle` | 공룡 돌진 취소 | 레트로 충전 꺼짐·전원 꺼짐·하강음 |
| `Coach_AuraUp` | 오라 ↑ | 레트로 상승음, 픽셀 UI 커서·선택 |
| `GPT_Letter` | 글자 찍힘 | 픽셀 UI 커서 2종, Kenney 클릭 |
| `GPT_Pop` | 발사 "톡" | 레트로 블롭 3종 |
| `GPT_Hit` | 글자 조각 흩어짐 | 책장 넘김, 포장지, Kenney 유리 가벼운 충돌 |
| `Gemini_Bell` | "딩" / "링" | 크리스탈 음 C00·C05·C07·C12 (C05 → C12가 5도 위) |
| `Gemini_Hit` | 별 명중 | 애니메 스파크, 문양 활성화, 레트로 픽업 |
| `Claude_Charge` | 발사 직전 가속 | 애니메 능력 충전 3종, 레트로 충전 2종 |
| `Claude_Stroke` | 획 분리 "슥" | 애니메 비행·휘두름, 바람 휘날림, 헤어브러시 |
| `Claude_Hit` | 획 명중 | 애니메 근접 타격 3종, 짧은 타격 |
| `Coach_Death` | 코치 쓰러짐 | 애니메 낙하 휘파람 3종, 레트로 하강음, Kenney 털썩 |
| `GPT_Death` | GPT 오류 | Shapeforms 글리치·에러음, FreeSFX "Malfunction" 음성, 픽셀 UI 에러, Kenney 에러 |
| `Gemini_Death` | Gemini 별 깨짐 | Kenney 유리 깨짐 2종, 홀로그램 꺼짐, 레트로 하강음·부정 멜로디 |
| `Claude_Death` | Claude 꺼짐 | 내파음, 전기 글리치, 레트로 부정음, 애니메 폭발 |
| `Confirm` | UI 명령 확인 | Kenney select·click 4종, 픽셀 UI 선택, 레트로 UI |
| `Denied` | UI 거절 | Kenney error 2종, 픽셀 UI 에러·취소, 레트로 오답 |
| `Deploy` | UI 배치 | Kenney drop 2종·maximize, Kenney 나무 털썩, 레트로 UI |
| `Wave` | 웨이브 시작 | Kenney bong, Kenney "Round" 음성, 레트로 이벤트 2종, 레트로 시네마틱 |
| `MenuHover` | 메뉴 커서 | Kenney rollover 2종·tick·scroll, 픽셀 UI 커서 |
| `MenuBack` | 뒤로·닫기 | Kenney back·close·minimize, 픽셀 UI 취소·팝업 닫기 |
| `Victory` | 승리 | 레트로 성공 멜로디 3종, Kenney "You win"·"Mission completed" 음성 |
| `Defeat` | 패배 | 레트로 부정 멜로디·긴 부정음, Kenney "You lose"·"Mission failed" 음성 |
| `Dino_Death` | 공룡 게임 오버 | 원작 충돌음(원작도 게임 오버 때 이 소리), "Game Over" 음성 2종(FreeSFX·Kenney), 레트로 폭발·부정음 |
| `Santa_Bonus` | 담당 밖 참고용 | 크리스마스 방울, 썰매 |

예전 임시 소리 `Content/Audio/KeyboardHit.wav`(Kenney `impactWood_light_000`과 `click_002`를 섞은 0.17초 샘플), `CoachQuestionPop.wav`, `GeminiDing.wav`·`GeminiRing.wav`(330Hz·494Hz 사인파), `ClaudeStroke.wav`는 위 표의 소리로 바뀌어 더 이상 재생하지 않는다. 코치는 질문 스턴을 쓸 때 물음표와 느낌표를 번갈아 날리고, 발사 순간에 `Coach_QuestionLaunch`를 낸다.

정글러는 전장 유닛이나 병력판 카드를 직접 클릭하면 자기 랩의 녹음 파일 중 하나를 재생한다. 번호 순으로 대응하는 대사는 다음과 같다.

| 정글러 음성 이벤트 | 대사 |
|---|---|
| `GameLab_Select_01~03` | 게임? / 게임 하러 오세요 / 게임 최고 |
| `SWAI_Select_01~04` | 밥? / 밥 먹으러 가자 / 밥 먹을 시간이다 / 밥 먹자 |
| `GameTechLab_Select_01~06` | 잠깐만 / 티원 / 가면감 / GMG / 한판고 / 야르 |
| `GameTechLab_Death_01` | 이럴 수가 |
| `GameLab_Death_01` | 제제이야 |
| `SWAI_Death_01` | 쥐쥐 |

음성은 제공받은 원본을 사용했다. “이럴 수가”는 MP3에서 16비트 PCM WAV로 변환했다.

## 출처와 라이선스

| 팩 | 라이선스 | 비고 |
|---|---|---|
| Kenney (impact, interface, ui-audio) | CC0 | 표기 불필요 |
| Helton Yan's Old-School Shonen SFX | CC BY 4.0 | 크레딧에 표기 |
| Sonniss GDC 2026 Game Audio Bundle | 로열티 프리 | 게임 사용 가능, 원본 재배포 불가 |
| Shapeforms Audio Free Sound Effects | 동봉 라이선스 PDF | 게임 사용 가능, 원본 재배포 불가 |
| FreeSFX, JDSherbert Pixel UI SFX Pack | 라이선스 파일 없음 | 원 배포처 조건 확인 필요 |
| `bell_deng_ge_deng_v2.wav`, `train_crossing_deng_ge_deng.wav`, `Plonk.wav` | 출처 미상 | 최종 사용 전 출처 확인 |
| Chromium 공룡 소리 | BSD 3조항 | 라이선스 파일 동봉 |

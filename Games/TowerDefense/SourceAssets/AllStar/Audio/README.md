# 올스타 유닛 사운드 원본

## 게임에 넣은 소리

`Content/Audio/Units/` 아래 전투 효과음은 `Candidates/_Converted`의 변환본을 이름만 바꿔 복사한 것이다.

| 게임 파일 | 원본 | 출처 | 재생 위치 |
|---|---|---|---|
| `Trainee/Trainee_KeyHit_01.wav` | `click_002.ogg` | Kenney (CC0) | `ATDTrainee::OnKeyboardHit` |
| `Trainee/Trainee_KeycapRattle_01.wav` | `CASSETTE_RATTLE_12.wav` | Shapeforms | `ATDTrainee::OnKeyboardHit` |
| `Coach/Coach_QuestionLaunch_01.wav` | `question_002.ogg` | Kenney (CC0) | `ATDCoach::Tick` 물음표 발사 |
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

교육생은 전장 유닛이나 병력판 카드를 직접 클릭하면 자기 랩의 녹음 파일 중 하나를 재생한다. 번호 순으로 대응하는 대사는 다음과 같다.

| 교육생 음성 이벤트 | 대사 |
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

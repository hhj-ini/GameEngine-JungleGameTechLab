# 올스타 유닛 사운드 원본

## 게임에 넣은 소리

`Content/Audio/Units/` 아래 전투 효과음은 `Candidates/_Converted`의 변환본을 이름만 바꿔 복사한 것이다.

| 게임 파일 | 원본 | 출처 | 재생 위치 |
|---|---|---|---|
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

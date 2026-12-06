# 유닛 스펙표

> 자동 생성 파일입니다. 고칠 때는 `Games/TowerDefense/Docs/UnitSpecs/index.html`에서 고치고 저장하세요.
> 마지막 저장: 2026-12-06T07:29:45.460Z

**AI에게:** 값의 원본은 `unit_specs.json`입니다. 이 표는 기획 값이고, 게임에 실제 반영된 값은 `Games/TowerDefense/Content/Maps/Map.masset`의 유닛 컴포넌트에 있습니다. 사용자가 시키기 전에는 게임 파일을 바꾸지 말고, 시키면 아래 "게임 속성 대응"과 "이번 저장에서 바뀐 것"을 보고 반영하세요.

'양쪽'은 아군/적군이 같은 수치입니다. 이 표는 기획 값이고, 게임에 실제 반영된 값은 맵 파일의 유닛 컴포넌트에 있습니다. Opus·Astra·Neon·Argon·Sol·Sonnet·Macaw는 Games/TowerDefense/Content/Maps/Map.masset, 그 아래 팀원 유닛(Pikachu~Chrome Dino)은 Games/TowerDefense/Content/Maps/MapGame.masset의 템플릿 값입니다. 2026-12-06 기준.

## 이번 저장에서 바뀐 것

- 열 추가: 팀
- 유닛 추가: Pikachu
- 유닛 추가: Pepe
- 유닛 추가: Chiikawa
- 유닛 추가: Grape
- 유닛 추가: Oiia Cat
- 유닛 추가: Hitori
- 유닛 추가: Trainee
- 유닛 추가: Coach
- 유닛 추가: Claude
- 유닛 추가: Gemini
- 유닛 추가: GPT
- 유닛 추가: Chrome Dino
- 전체 메모 수정

## 스펙 표

| 이름 | 팀 | 역할 | 체력 | 이동속도(m/s) | 사거리(m) | 공격 방식 | 범위 종류 | 반경/폭(m) | 데미지 | 쿨다운(초) | 오라 반경(m) | 오라 피해 배율(배) | DPS(단일) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Opus | 양쪽 | 근접 광역 | 400 | 5 | 5 | 칼 휘두르기 | 반경 | 5 | 25 | 1.5 |  |  | 16.7 |
| Astra | 양쪽 | 원거리 빔 | 200 | 4 | 10 | 충전 뒤 빔(일직선 관통) | 폭 | 1.4 | 60 | 4 |  |  | 15.0 |
| Neon | 양쪽 | 근접 광역 | 300 | 7 | 4.5 | 킥 폭발 | 반경 | 4.5 | 20 | 1.2 |  |  | 16.7 |
| Argon | 양쪽 | 근접 광역 | 350 | 2.85 | 5.8 | 앞쪽 폭발 | 반경 | 3.9 | 22 | 1.7 |  |  | 12.9 |
| Sol | 양쪽 | 지원 | 250 | 4 | 5.5 | 약한 단일 공격 + 주변 강화 오라 | 없음(단일) |  | 6 | 1.6 | 8 | 1.5 | 3.8 |
| Sonnet | 양쪽 | 원거리 단일 | 160 | 4 | 8 | 자동포 단일 사격 | 없음(단일) |  | 14 | 1 |  |  | 14.0 |
| Macaw | 양쪽 | 원거리 단일 | 180 | 3.6 | 6 | 원형 비행 하강 공격 | 없음(단일) |  | 20 | 7.8 |  |  | 2.6 |
| Pikachu | 아군 | 근접 단일 | 100 | 6 | 1.5 | 전기 공격 | 없음(단일) |  | 10 | 1 |  |  | 10.0 |
| Pepe | 아군 | 근접 단일 | 200 | 5 | 1.6 | 일반 공격 | 없음(단일) |  | 18 | 1.2 |  |  | 15.0 |
| Chiikawa | 아군 | 근접 단일 | 120 | 5.5 | 1.3 | 일반 공격 | 없음(단일) |  | 10 | 1 |  |  | 10.0 |
| Grape | 아군 | 근접 광역 | 260 | 4.5 | 1.8 | 즙 공격(주변 피해) | 반경 | 1.5 | 14 | 1.3 |  |  | 10.8 |
| Oiia Cat | 아군 | 근접 단일 | 180 | 6 | 1.8 | 일반 공격 | 없음(단일) |  | 16 | 1 |  |  | 16.0 |
| Hitori | 아군 | 근접 단일 | 450 | 4.5 | 1.8 | 일반 공격(강타) | 없음(단일) |  | 35 | 1.4 |  |  | 25.0 |
| Trainee | 아군 | 근접 단일 | 100 | 6 | 0.85 | 키보드로 때리기 | 없음(단일) |  | 10 | 1 |  |  | 10.0 |
| Coach | 아군 | 지원 | 300 | 6 | 1.5 | 질문(적 1초 스턴) | 없음(단일) |  | 25 | 1.2 |  |  | 20.8 |
| Claude | 적군 | 원거리 단일 | 100 | 6 | 4 | 붓 획 투사체 | 없음(단일) |  | 8 | 1.15 |  |  | 7.0 |
| Gemini | 적군 | 원거리 단일 | 100 | 6 | 4 | 별 투사체 | 없음(단일) |  | 4 | 1.15 |  |  | 3.5 |
| GPT | 적군 | 원거리 단일 | 100 | 6 | 4 | 답장 투사체 | 없음(단일) |  | 8 | 1.15 |  |  | 7.0 |
| Chrome Dino | 적군 | 돌진 | 100 | 6 | 4 | 돌진(경로 위 피해) | 없음(단일) |  | 8 | 3.2 |  |  | 2.5 |

## 유닛별 메모

- **Opus**: 폭발 중심은 본인 위치. 아군/적군 같은 수치.
- **Astra**: 빔은 앞 0.9m에서 시작해 사거리만큼 뻗고, 띠 안의 적 전원이 같은 피해를 받음. 공격 애니가 약 5.6초라 실제 간격은 쿨다운보다 길 수 있음(추정).
- **Neon**: 폭발 중심은 본인 위치.
- **Argon**: 폭발 중심은 앞 2.85m, 높이 0.2m. 이펙트에 맞춘 값이라 사거리와 반경을 같이 봐야 함.
- **Sol**: 오라: 반경 안 아군 유닛의 피해 x1.5(자기 자신 제외). 발밑에 주황 장판 표시.
- **Macaw**: 아직 이번 정리에서 수치를 새로 정하지 않음. Map.masset의 기존 값 그대로. 판정은 현재 단일.
- **Pikachu**: MapGame.masset 템플릿 값. 스킬(번개, 자동 시전): 쿨다운 8초, 사거리 6m, 반경 2.5m, 피해 25. 스킬 애니가 있는 캐릭터는 Pikachu뿐이라 다른 캐릭터는 스킬 값이 있어도 발동하지 않음.
- **Pepe**: MapGame.masset 템플릿 값. 
- **Chiikawa**: MapGame.masset 템플릿 값. 
- **Grape**: MapGame.masset 템플릿 값. 
- **Oiia Cat**: MapGame.masset 템플릿 값. 
- **Hitori**: MapGame.masset 템플릿 값. 가장 단단하고 강한 근접 유닛.
- **Trainee**: MapGame.masset 템플릿 값. SW-AI랩·게임랩·게임테크랩 교육생 3종이 같은 수치.
- **Coach**: MapGame.masset 템플릿 값. 기본 공격을 쓰지 않음(UsesBasicAttack=false)이라 사거리·데미지·쿨다운 값은 실제로 쓰이지 않음. 질문 스킬: 7m 안 적에게 쓰고 쿨다운 4초, 스턴 1초(코드 값, ATDAllStarUnits.cpp).
- **Claude**: MapGame.masset 템플릿 값. 처치 보상 10.
- **Gemini**: MapGame.masset 템플릿 값. 처치 보상 10.
- **GPT**: MapGame.masset 템플릿 값. 처치 보상 10.
- **Chrome Dino**: MapGame.masset 템플릿 값. 처치 보상 10. 윈드업 뒤 경로를 따라 돌진하며 지나가는 곳을 때림(코드 확인, 수치 미확인). 실제 피해 범위는 돌진 반경 0.48m.

## 게임 속성 대응

| 열 | 게임 속성 |
| --- | --- |
| 팀 | UHealthComponent.Team |
| 체력 | UHealthComponent.MaxHP |
| 이동속도 | UCharacterMovementComponent.MaxWalkSpeed |
| 사거리 | UAttackComponent.Range |
| 범위 종류 | 반경이면 UAttackComponent.SplashRadius, 폭이면 UAttackComponent.BeamWidth |
| 반경/폭 | 범위 종류에 따라 SplashRadius 또는 BeamWidth |
| 데미지 | UAttackComponent.Damage |
| 쿨다운 | UAttackComponent.Cooldown |
| 오라 반경 | UAttackComponent.AuraRadius |
| 오라 피해 배율 | UAttackComponent.AuraDamageMultiplier |

게임 속성이 비어 있는 열은 게임에 직접 대응하는 값이 없는 설명용 열입니다.

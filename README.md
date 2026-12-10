# 게임테크랩 6주차 — PIE, 다중 월드, 무브먼트 컴포넌트

> 크래프톤 정글 게임테크랩 4기 · 6주차 (2026-10-01 ~ 2026-10-08)

## 황혜진 담당 작업

에디터 안에서 바로 게임을 실행하는 PIE(Play In Editor)와 무브먼트 컴포넌트를 맡았습니다.

1. **다중 월드** — 엔진이 에디터 월드와 게임 월드를 함께 들고 각각 갱신
2. **PIE** — 에디터 월드를 복제해 게임을 실행하고, 끝나면 복제본을 정리
3. **멀티 뷰포트 PIE** — 4분할 중 하나의 뷰포트에서만 PIE 실행
4. **무브먼트 컴포넌트** — Rotating, Projectile Movement Component

### 1. 다중 월드 (10.06)

- 엔진이 `FWorldContext` 목록을 들고, 월드마다 종류(`Editor`, `PIE`)를 기억하게 했습니다. 에디터 초기화 때 에디터 월드 컨텍스트를 만듭니다.
- 메인 루프가 월드 목록을 돌며 각 월드를 `Tick`하고, 기즈모와 피킹은 에디터 월드에서만 갱신합니다.
- `CreateNewWorldContext`가 이미 만든 월드를 받을 수 있게 바꿔, 복제한 월드를 그대로 컨텍스트로 등록할 수 있게 했습니다.

### 2. PIE (10.06 – 10.07)

#### PIE 흐름

```
StartPIE
 ├─ 이미 실행 중이면 무시
 ├─ 에디터 월드를 복제 (FObjectDuplicator::DuplicateWorld) → 실패하면 중단
 ├─ 복제본으로 PIE 월드 컨텍스트 생성
 ├─ 현재 선택한 뷰포트가 PIE 월드를 보도록 전환
 └─ PIE 월드 BeginPlay

EndPIE
 ├─ 실행 중이 아니면 무시
 ├─ 그 뷰포트를 다시 에디터 월드로 되돌림
 └─ PIE 월드를 비우고 컨텍스트 삭제
```

- **월드 복제 연동**: 팀원이 만든 오브젝트 복제 기능으로 에디터 월드를 통째로 복제해, PIE에서 무엇을 바꿔도 에디터 월드에는 남지 않게 했습니다.
- **PIE 버튼**: 에디터 UI에 PIE 시작·종료 버튼을 만들고 콜백으로 엔진의 `StartPIE` / `EndPIE`에 연결했습니다.
- **중복 실행 방지**: 실행 중에 다시 누르면 월드가 하나 더 복제되던 문제를 `bIsPlaying`으로 막았습니다.
- **방어 코드와 메모리 누수**: 복제에 실패하면 로그를 남기고 중단하게 했습니다. 월드 컨텍스트를 지울 때 그 안의 월드 객체는 지우지 않아, PIE를 끌 때마다 복제한 월드가 남던 누수를 고쳤습니다.

### 3. 멀티 뷰포트 PIE (10.07)

- 처음에는 어댑터가 "현재 월드" 하나만 들고 있어서, PIE를 켜면 4개 뷰포트가 모두 게임 월드로 바뀌었습니다.
- 뷰포트마다 자기가 보는 월드를 들게 바꾸고, PIE를 시작한 뷰포트 번호(`PIEIndex`)만 PIE 월드를 보게 했습니다. 렌더링도 뷰포트의 월드를 받아 그 월드의 액터와 안개를 그립니다.
- 나머지 뷰포트는 계속 에디터 월드를 보여 주므로, 게임을 실행하면서 다른 뷰포트에서 씬을 볼 수 있습니다.

### 4. 무브먼트 컴포넌트 (10.08)

- **`UMovementComponent`**: 움직일 대상 컴포넌트(`UpdatedComponent`)를 찾고, 이동량과 회전을 적용하는 공통 기반입니다.
- **`URotatingMovementComponent`**: 초당 회전량(`RotationRate`)만큼 매 틱 회전합니다. 로컬·월드 기준 회전을 고를 수 있고, 피벗을 주면 그 점을 중심으로 돌도록 위치도 함께 보정합니다.
- **`UProjectileMovementComponent`**: 처음 틱에 앞 방향으로 초기 속도를 주고, 속도만큼 이동하며 진행 방향을 바라보게 회전합니다. 초기 속도와 최대 속도는 에디터에서 바꿀 수 있게 리플렉션에 등록했습니다.

### 그 밖의 작업

- 메인 툴바 버튼을 텍스트 대신 이미지로 표시했습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `Source/Runtime/Engine/Engine.h`, `Engine.cpp` | 월드 컨텍스트 목록, 복제한 월드로 컨텍스트 생성 |
| `Source/Editor/HitoriEd/EditorEngine.cpp`, `.h` | 다중 월드 Tick, `StartPIE` / `EndPIE`, 뷰포트별 월드 렌더링 |
| `Source/Editor/LevelEditor/MultipleViewports/Adapter/MultipleViewportsAdapter.h`, `.cpp` | 뷰포트마다 월드 지정 |
| `Source/Editor/EditorUI/EditorUI.h`, `EditorUI.cpp` | PIE 버튼, 이미지 툴바 |
| `Source/Runtime/Engine/World.h`, `World.cpp` | 월드 종류, 월드 비우기 |
| `Source/Runtime/Component/MovementComponent.h`, `.cpp` | 무브먼트 기반 클래스 |
| `Source/Runtime/Component/RotatingMovementComponent.h`, `.cpp` | 회전 무브먼트 |
| `Source/Runtime/Component/ProjectileMovementComponent.h`, `.cpp` | 발사체 무브먼트 |

### 작업 순서 (10.06 – 10.08)

| 날짜 | 작업 |
| --- | --- |
| 10.06 | 다중 월드 기반, `StartPIE` / `EndPIE` 파이프라인, 월드 복제 연동, 방어 코드와 메모리 누수 제거 |
| 10.07 | PIE 버튼, 중복 실행 방지, 멀티 뷰포트에서 PIE 단독 실행, 이미지 툴바 |
| 10.08 | Rotating·Projectile Movement Component |

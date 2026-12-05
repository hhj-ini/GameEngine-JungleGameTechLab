# TowerDefense 공용 프레임워크 설계 (A·B·C·D 업무 시작용)

> 목표: 트랙 사이 **경계면(계약)** 만 먼저 고정하고, 각 트랙은 그 안쪽을 자유롭게 구현한다.
> 계약 헤더는 Day 0에 "빈 구현 + 시그니처"로 먼저 올리고, 바꿀 때는 전원에게 알린다.

---

## 0. 엔진에서 확인한 제약 (설계가 이렇게 된 이유)

| 엔진 사실 | 위치 | 설계에 준 영향 |
|---|---|---|
| 충돌 **채널**이 없다. `ECollisionPreset`은 Custom/NoCollision/BlockAll/OverlapAll뿐 | `PhysicsRuntime/CollisionTypes.h` | 아군/적 구분을 충돌로 하지 않고 **컴포넌트의 Team 값**으로 한다 |
| 범위 Overlap 조회가 없다. `FPhysicsScene::SweepSphere`만 있음 | `PhysicsRuntime/FPhysicsScene.h:139` | 타겟 탐색은 **GameMode가 가진 전투 대상 목록**을 거리로 훑는다 (D의 최적화 포인트) |
| `UWorld::Raycast(FRay, FWorldHit&)`는 맞은 **액터**를 준다 | `Engine/UWorld.h:448` | A의 마우스 피킹은 이걸 쓰고, 맞은 액터의 컴포넌트로 종류를 판별 |
| 경로 이동 `UPathFollowingComponent::RequestMove`는 **ACharacter**만 받는다 | `Component/UPathFollowingComponent.h:28` | 아군·적 유닛 베이스는 `ACharacter` 파생 |
| `AActor::GetOnAnimNotify()`가 노티파이 이름(문자열)을 브로드캐스트 | `Engine/AActor.h:97` | "AttackHit" 노티파이 시점에 데미지 적용 |
| `AHUD::HandlePointerDown`이 bool(소비 여부)을 돌려준다 | `Engine/AHUD.h:52` | 클릭은 **UI 먼저**, 소비 안 됐을 때만 월드로 |
| `TDelegate<Args...>`: `Add / AddDynamic / Broadcast / RemoveAll` | `CoreUObject/TDelegate.h` | 트랙 간 이벤트는 전부 TDelegate |
| Lua 바인딩이 `Engine/Private/FLuaBindings.cpp`에 **하드코딩**, 외부 모듈 확장 지점 없음 | `FLuaBindings.cpp:226,543,646~` | TowerDefense 모듈 타입을 Lua에서 쓰려면 **엔진에 확장 훅 1개** 필요 (B, 1순위) |

---

## 1. 폴더와 소유자

```
Source/TowerDefense/Public/TowerDefense/
├─ Core/       공용 계약 (전원 합의, 변경 시 공지)   ← Day 0에 전원이 같이
├─ Input/      A  플레이어 컨트롤러, 카메라, 선택, 설치 미리보기
├─ Units/      B  유닛 베이스, 상태 머신, 이동 제공자
├─ Waves/      B  스포너, 웨이브 러너
├─ Combat/     C  Health, Attack, 발사체, 데미지 함수, 타워
├─ Economy/    C  GameMode(골드·본진 승패·전투 대상 목록), 유닛 생산 대기열
└─ Rendering/  D  이펙트 구독자, 선택/사거리 데칼, 인스턴싱, 측정
Private/ 도 같은 구조.  Games/TowerDefense/Content/Maps/ 에 Test_A ~ Test_D, Main.
```

- 네임스페이스는 `TowerDefense` 하나. 엔진처럼 `TowerDefense::UHealthComponent` 식으로 쓴다. 엔진 클래스와 이름이 겹치는 것(GameMode, Unit)만 `TD` 접두사를 붙인다.
- 각 트랙은 **자기 폴더만** 수정한다. 다른 트랙 기능이 필요하면 Core 계약을 통해서만 쓴다.

---

## 2. 의존 방향

```
             Core (ETeam, FDamageInfo, FUnitCommand, 이벤트)
           ▲      ▲        ▲         ▲
           │      │        │         │
   Input(A) ─▶ Units(B) ─▶ Combat(C) ◀─ Rendering(D, 구독만)
       │          │          │
       └──────────┴────▶ Economy(C: GameMode)
```

- A는 유닛 내부를 모른다 → `UCommandableComponent`에 명령만 보낸다.
- B는 마우스를 모른다 → 명령을 받아 이동/추적/공격을 한다.
- C는 누가 쐈는지 모른다 → `FDamageInfo`만 받는다.
- D는 아무것도 호출하지 않는다 → 이벤트를 **구독만** 한다.

---

## 3. Core 계약 (Day 0, 전원)

```cpp
namespace TowerDefense {
    enum class ETeam : Uint8 { Neutral, Ally, Enemy };

    struct FDamageInfo {
        float Amount;
        CoreUObject::TObjectRef<Engine::AActor> Instigator;   // 공격한 액터 (보상·통계)
        FVector HitLocation;                                   // 이펙트 위치 (D)
    };

    enum class ECommandType : Uint8 { Move, Attack, Stop };
    struct FUnitCommand {
        ECommandType Type;
        FVector Location;                                      // Move
        CoreUObject::TObjectRef<Engine::AActor> Target;        // Attack
    };
}
```

**판별 규칙 하나만 기억**: "전투 대상 = `UHealthComponent`가 붙은 액터", "명령 대상 = `UCommandableComponent`가 붙은 액터".

---

## 4. 트랙별 계약

### C — 전투 (가장 먼저, 다들 이걸 씀)

```cpp
class UHealthComponent : public Engine::UActorComponent {        // 아군·적·타워·본진 모두
    ETeam Team; float MaxHP; float HP;                            // UPROPERTY(Edit, Serialize)
    CoreUObject::TDelegate<const FDamageInfo&> OnDamaged;         // D: 피격 이펙트, B: Hit 애니
    CoreUObject::TDelegate<Engine::AActor* /*Killer*/> OnDeath;   // C: 보상, B: 죽음/래그돌, D: 이펙트
    bool IsDead() const;
    // BeginPlay에서 GameMode 전투 대상 목록에 등록, EndPlay에서 해제
};

class UAttackComponent : public Engine::UActorComponent {         // 유닛과 타워가 같이 씀
    float Range, Damage, Cooldown, SplashRadius;                  // SplashRadius 0 = 단일
    CoreUObject::TObjectRef<CoreUObject::UClass> ProjectileClass; // 없으면 즉시 판정
    CoreUObject::TDelegate<Engine::AActor* /*Target*/> OnAttackFired;  // D: 발사 이펙트·사운드
    bool IsInRange(Engine::AActor* Target) const;
    bool CanAttack() const;                    // 쿨다운
    void BeginAttack(Engine::AActor* Target);  // 유닛: 애니 시작 → "AttackHit" 노티파이에서 Fire
    void Fire();                               // 타워: 쿨다운마다 바로 Fire
};

namespace Combat {
    void ApplyDamage(Engine::AActor* Target, const FDamageInfo& Info);
    void ApplyRadialDamage(const Engine::AActor* WorldContext, const FVector& Center, float Radius, ETeam HitTeam, const FDamageInfo& Info);
    Core::TArray<Engine::AActor*> FindTargets(const Engine::AActor* WorldContext, const FVector& Center, float Radius, ETeam HitTeam);
    Engine::AActor* FindClosestTarget(const Engine::AActor* WorldContext, const FVector& Center, float Radius, ETeam HitTeam);
}
```

- 범위 조회가 엔진에 없으므로 `FindTargets`는 GameMode의 등록 목록을 거리 비교로 훑는다. 처음엔 단순 반복, 느려지면 D와 격자 분할로 바꾼다 (내부만 바뀌고 시그니처는 그대로).
- 예측 조준(발표 포인트)은 발사체 쪽 내부 구현이라 계약에 영향 없음.

### C — 경제·게임 흐름

```cpp
class ATDGameMode : public Engine::AGameMode {
    int Gold;
    bool TrySpendGold(int Cost);  void AddGold(int Amount);
    CoreUObject::TDelegate<int>  OnGoldChanged;            // A: UI
    CoreUObject::TDelegate<int>  OnWaveStarted, OnWaveEnded; // A: UI, B: 다음 웨이브
    CoreUObject::TDelegate<bool> OnGameOver;               // true = 승리
    void RegisterCombatant(UHealthComponent*);  void UnregisterCombatant(UHealthComponent*);
    void RegisterBase(UHealthComponent* Base);             // 본진 액터가 BeginPlay에서 호출. Team으로 아군/적 본진 구분
    UHealthComponent* GetBase(ETeam Team) const;           // B: 적 유닛의 진격 목표
    Engine::AActor* TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location); // 비용 검사 + 스폰
};

class UProductionComponent : public Engine::UActorComponent {  // 아군 본진에 붙음
    bool TryQueueUnit(const CoreUObject::UClass* UnitClass, Int32 Cost, float BuildTime); // A: 생산 버튼
    bool CancelOrder(Int32 Index);                              // 비용 환불
    const Core::TArray<FProductionOrder>& GetQueue() const;     // A: 대기열 UI
    CoreUObject::TDelegate<> OnQueueChanged;                    // A: UI 갱신
    CoreUObject::TDelegate<Engine::AActor*> OnUnitProduced;     // B: 생산된 유닛 넘겨받기, D: 등장 이펙트
};
```

- **게임 구조 (확정)**: 아군 본진 vs 적 본진. 아군 유닛은 골드로 생산하고, 적은 적 본진에서 웨이브로 나온다.
- 처치 보상: 적 `UHealthComponent`에 `Bounty`를 두고 `OnDeath`에서 `AddGold`.
- 승패: **적 본진 파괴 = 승리, 아군 본진 파괴 = 패배.** 본진은 Health(Team Ally/Enemy)를 가진 액터이고, `RegisterBase`로 등록하면 GameMode가 `OnDeath`를 구독해 `EndGame`을 부른다. 웨이브 종료는 승패와 무관하다.
- 상위 병종: 시대 업그레이드·경험치 대신 **더 비싼 유닛**으로 표현한다(잠정). 유닛별 비용·생산 시간은 C가 Economy 안에 수치표로 둔다.

### A — 입력 → 명령

```cpp
class UCommandableComponent : public Engine::UActorComponent {
    bool bSelected; float SelectRadius;                    // D가 bSelected 보고 선택 데칼
    CoreUObject::TDelegate<const FUnitCommand&> OnCommand; // B가 구독
    void IssueCommand(const FUnitCommand& Command);        // A가 호출
};
```

클릭 판별 순서 (A의 발표 포인트, 이 순서를 계약으로 고정):

```
마우스 클릭
 └─ 1. HUD::HandlePointerDown → true면 끝 (UI가 먹음)
 └─ 2. 입력 상태가 Placing?
 │     ├─ 좌클릭: GameMode::TryPlaceTower
 │     └─ 우클릭: 설치 취소
 └─ 3. UWorld::Raycast → 맞은 액터 판별
       ├─ Health.Team == Enemy   → 우클릭: Attack 명령
       ├─ Commandable (Ally)     → 좌클릭/드래그: 선택
       ├─ Tower                  → 좌클릭: 타워 선택 UI
       └─ 그 외 (지면)           → 우클릭: Move 명령
```

### B — 유닛

```cpp
enum class EUnitState : Uint8 { Idle, Move, Chase, Attack, Dead };

class ATDUnit : public Engine::ACharacter {     // 아군·적 공용. Team으로 갈림
    // 붙는 컴포넌트: Health(C) + Attack(C) + Commandable(A, 아군만) + PathFollowing(엔진)
    EUnitState State;
    // Idle   : 사거리 안 적 자동 탐색 (FindClosestTarget)
    // Move   : 명령 지점까지 이동, 이동 중엔 반격 안 함
    // Chase  : 목표가 사거리 밖 → 목표 위치로 이동
    // Attack : 사거리 안 → UAttackComponent::BeginAttack
    // 목표 사망 → Idle로 돌아가 재탐색
};

class IMovementProvider {          // 플로우 필드 교체 지점
    virtual bool RequestMove(ATDUnit&, const FVector& Goal) = 0;
    virtual EPathFollowingStatus Advance(ATDUnit&, float DeltaTime) = 0;
};
// 첫 통합: NavMesh(UPathFollowingComponent) 구현 / 발표: 적 웨이브용 FlowField 구현
```

- 적은 같은 클래스에 Team = Enemy, 기본 행동만 "아군 본진(`GetBase(ETeam::Ally)`)으로 이동 + 도중 교전".
- 아군은 맵에 직접 배치하지 않고 `UProductionComponent::OnUnitProduced`로 받는다.
- 새 병종: `ATDUnit` 파생이나 수치만 바꾼 배치로 만든다. 제안한 사람이 메시·수치·고유 행동을 맡는다.

### B — 웨이브

- 웨이브는 적 본진에서 적을 내보내는 역할이다. 마지막 웨이브가 끝나도 승리가 아니다(승리는 적 본진 파괴).
- 첫 통합: `AWaveSpawner`(적 본진 근처에 배치, 스폰 지점) + C++에 하드코딩한 웨이브 1개.
- Lua 웨이브: **엔진에 확장 훅이 먼저 필요**하다. `FLuaBindings`에 "외부 모듈이 바인딩을 추가하는 콜백 등록" 함수 하나를 넣고, TowerDefense가 `SpawnUnit` 같은 바인딩을 등록한다. 이 엔진 수정은 게임 코드와 **별도 PR**로 올린다.

```lua
-- Waves/Wave01.lua (포맷 합의안)
return { Delay = 3, Spawns = { { Unit = "Grunt", Count = 10, Interval = 0.5, Spawner = "Gate1" } } }
```

### D — 렌더링 (구독만)

| 구독 이벤트 | 붙일 것 |
|---|---|
| `UAttackComponent::OnAttackFired` | 발사 이펙트·사운드 |
| `UHealthComponent::OnDamaged` | 피격 이펙트 |
| `UHealthComponent::OnDeath` | 죽음 이펙트 |
| `UProductionComponent::OnUnitProduced` | 유닛 등장 이펙트 |
| `UCommandableComponent::bSelected` | 선택 데칼 |
| `UAttackComponent::Range` | 타워 선택·설치 미리보기 시 사거리 데칼 (A와 표시 시점 합의) |

측정 포맷: (병종 수 × 화면 유닛 수) 표, 각 칸에 프레임 시간 ms. 최적화 전후를 같은 장면으로 잰다.

---

## 5. 애니메이션 규약 (B ↔ C ↔ 병종 제작자)

- 공용 상태 이름: `Idle`, `Move`, `Attack`, `Hit`, `Death`
- 공격 애니에 노티파이 **`AttackHit`** 하나. 유닛은 `GetOnAnimNotify()`에서 이 이름을 받으면 `UAttackComponent::Fire()`.
- 노티파이가 없는 병종(타워 등)은 쿨다운마다 바로 `Fire()`.

---

## 6. 아직 정하지 않은 것 (Day 0 회의 안건)

- [x] 거리 단위: **1 = 1m**. 엔진 리터럴이 미터 기준이다 (`5_m.GetBase()` = 5, 캐릭터 캡슐 반지름 0.3·반높이 0.9, 걷기 속도 6). 기본값: 사거리 1.5, 선택 반경 0.5
- [ ] 메시 스케일·피벗, 스켈레톤 공유 여부, 에셋 이름 접두사
- [ ] 리플렉션이 `TArray<구조체>` UPROPERTY 편집을 지원하는지 (지원하면 웨이브를 디테일 패널에서 편집 가능): **미확인**
- [ ] Git LFS 도입 여부 (하이폴리 에셋 들어오기 전)
- [ ] 골드 수입원: 처치 보상만인가, 시간당 기본 수입도 주는가 (유닛 생산 게임이라 초반 자금 고갈 우려)
- [ ] 시대 업그레이드·경험치 도입 여부: 보류. 당분간 "더 비싼 상위 유닛"으로 대체

---

## 7. 스텁 위치 (Day 0 완료분)

`Source/TowerDefense/Public/TowerDefense/` 아래: `Core/TowerDefenseTypes.h`, `Combat/{UHealthComponent,UAttackComponent,CombatLibrary}.h`, `Economy/{ATDGameMode,UProductionComponent}.h`, `Input/{UCommandableComponent,ATDPlayerController}.h`, `Units/{ATDUnit,IMovementProvider}.h`. 채울 곳은 cpp의 `TODO(A|B|C)` 주석.

## 8. 시작 순서

| 시점 | 할 일 | 누가 |
|---|---|---|
| Day 0 | Core + 각 계약 헤더를 **빈 구현**으로 커밋 (시그니처만) | 전원 |
| Day 1~ | 각자 테스트 맵에서 가짜 상대로 개발: B는 가짜 ApplyDamage, A는 가짜 유닛, D는 더미 이벤트 | 각자 |
| | Lua 확장 훅 엔진 PR | B |
| 첫 통합 | 본진 2 + 아군 1 + 적 1 + 타워 1 + 웨이브 1: 골드로 아군 생산 → 드래그 선택 → 우클릭 공격 → 타워도 공격 → 보상 → 적 본진 파괴로 승리 | B가 연결 |

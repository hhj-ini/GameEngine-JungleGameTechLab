# 게임테크랩 9주차 — 델리게이트, 로컬 멀티 화면 분할, 스프링 암, 카메라 연출

> 크래프톤 정글 게임테크랩 4기 · 9주차 (2026-10-22 ~ 2026-10-29)

## 황혜진 담당 작업

델리게이트 시스템, 로컬 멀티플레이 화면 분할, 스프링 암 카메라와 카메라 연출을 맡았습니다.

1. **델리게이트** — 람다·멤버 함수를 담는 `TDelegate`, 여러 리스너를 부르는 `TMulticastDelegate`, 선언 매크로
2. **입력** — 왼쪽·오른쪽 Ctrl, Shift 구분과 한자 키 대응
3. **로컬 멀티플레이 화면 분할** — 플레이어 수만큼 화면을 나눠 플레이어마다 렌더링
4. **스프링 암** — 위치·회전 지연과 충돌 검사로 3인칭 카메라 배치
5. **카메라 연출과 후처리** — 카메라 셰이크, 페이드, 레터박스, 비네팅, 감마 보정

### 1. 델리게이트 (10.24)

#### 구조

```
IBaseDelegateInstance<Ret, Args...>        Execute만 가진 추상 클래스
 ├─ TLambdaDelegateInstance                람다·전역 함수를 값으로 보관
 └─ TRawMethodDelegateInstance             객체 포인터 + 멤버 함수 포인터

TDelegate<Ret(Args...)>                    인스턴스 하나를 소유 (BindLambda, BindRaw, Execute)
TMulticastDelegate<void(Args...)>          (핸들 ID, TDelegate) 목록을 들고 Broadcast
```

#### 구현 내용

- **`TDelegate`**: 함수 시그니처를 템플릿 인자로 받아, 람다는 `std::decay_t`로 값 타입을 만들어 보관하고, 멤버 함수는 객체와 멤버 함수 포인터를 함께 보관합니다. 어떤 방식으로 바인딩해도 같은 `Execute`로 부를 수 있습니다.
- **`TMulticastDelegate`**: 팀이 쓰던 멀티캐스트 델리게이트를 위의 인스턴스 방식으로 다시 구현했습니다. `Add` / `AddRaw`는 `FDelegateHandle`(고유 ID)을 돌려주고, `Remove`는 그 핸들로 해당 리스너만 지웁니다.
- **순회 중 변경에 안전한 `Broadcast`**: 리스너 목록의 복사본을 돌며 호출해서, 호출받은 쪽이 리스너를 추가하거나 지워도 순회가 깨지지 않게 했습니다.
- **선언 매크로**: `DECLARE_DELEGATE`류 매크로로 델리게이트 타입을 선언하게 하고, 액터 컴포넌트의 델리게이트 정의를 매크로로 바꿨습니다.

### 2. 입력 (10.26)

- Windows 메시지의 확장 키 플래그로 왼쪽·오른쪽 Ctrl과 Shift를 구분하고, 둘 중 하나만 눌려도 공용 `Ctrl` / `Shift`가 눌린 것으로 계산합니다. Lua 스크립트에서도 좌우 키를 쓸 수 있게 연결했습니다.
- 한자 키가 오른쪽 Ctrl로 들어오는 키보드가 있어서, `VK_HANJA`를 오른쪽 Ctrl로 바꿔 처리했습니다.
- 창 포커스를 잃는 등으로 키를 뗀 메시지를 놓치면 키가 눌린 채로 남아서, 실제 키 상태와 다시 맞추는 처리를 넣었습니다.

### 3. 로컬 멀티플레이 화면 분할 (10.26 – 10.27)

- 월드가 PlayerController를 2개 이상 가질 수 있게 하고, 월드가 Pawn을 직접 소유하지 않고 컨트롤러가 빙의하게 바꿨습니다.
- 게임 뷰포트가 플레이어 수만큼 분할 클라이언트를 만들고, 화면 영역을 나눠(`GetSplitRect`) 플레이어마다 씬 뷰를 만들어 따로 렌더링합니다.
- Lua 스크립트에서 액터를 플레이어로 등록(`AddAsPlayer`)하고, 화면 분할을 켜고 끌 수 있게 했습니다. 등록 순서대로 플레이어 번호를 주고, 차량 Pawn은 그 번호에 맞는 키 매핑을 씁니다.
- 화면 분할은 게임 중에만 쓰고, 에디터에서는 뷰포트 하나로 보이게 했습니다.

### 4. 스프링 암 (10.28)

#### 카메라 위치 계산 (`UpdateDesiredArmLocation`)

```
목표 회전 = 컨트롤러 회전(설정에 따라 Pitch·Yaw·Roll 상속)
 ├─ 회전 지연: 이전 회전 → 목표 회전을 쿼터니언 보간
 ├─ 위치 지연: 이전 위치 → 목표 위치를 벡터 보간
 ├─ 암 길이만큼 뒤로 빼고 소켓 오프셋을 더해 카메라 위치 결정
 ├─ 충돌 검사: 암 시작점 → 카메라 위치로 구 스윕, 막히면 맞은 지점까지 당김
 └─ 결과를 자식(카메라) 컴포넌트의 상대 위치·회전으로 적용
```

- **수학**: 쿼터니언 slerp, FMath의 벡터·쿼터니언 보간 함수, FMatrix 회전 행렬 함수를 추가했습니다.
- `DefaultPawn`과 `VehiclePawn`에 스프링 암을 붙였습니다.
- **버그 수정**: 처음 프레임에 이전 위치가 원점이라 카메라가 원점에서 날아오는 문제가 있었습니다. 첫 프레임에는 이전 위치·회전을 현재 값으로 초기화하게 고쳤습니다.

### 5. 카메라 연출과 후처리 (10.28 – 10.29)

- **카메라 셰이크**: 사인파와 1D 펄린 노이즈 두 방식을 만들었습니다. 축마다 랜덤 위상을 더해 Pitch·Yaw·Roll이 같은 박자로 흔들리지 않게 했고, 이징 곡선으로 시간이 지나며 잦아들게 했습니다. 카메라 모디파이어로 플레이어 카메라 매니저에 연결했습니다.
- **카메라 페이드**: 지정한 색으로 화면을 덮었다 걷어 내는 모디파이어입니다.
- **화면 오버레이 셰이더**: 레터박스, 비네팅, 페이드를 전체 화면 삼각형 한 번으로 그립니다.
  - 레터박스 띠 안쪽의 실제 화면 영역 기준으로 비네팅을 계산합니다.
  - 화면 비율을 반영해 비네팅을 타원이 아닌 원형으로 만들고, `smoothstep`으로 부드럽게 어두워지게 했습니다.
  - 페이드를 비네팅 위에 알파 합성합니다.
- **감마 보정**: `pow(1/2.2)` 근사 대신, 어두운 구간은 직선인 정확한 sRGB 곡선으로 바꿨습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `Source/Runtime/Core/Delegate.h`, `DelegateCombinations.h` | 델리게이트, 멀티캐스트 델리게이트, 선언 매크로 |
| `Source/Runtime/Input/InputSystem.cpp` | 좌우 Ctrl·Shift 구분, 한자 키 처리 |
| `Source/Runtime/Engine/World.cpp`, `GameViewportClient.cpp` | 여러 플레이어 등록, 화면 분할 |
| `Source/Editor/HitoriEd/EditorEngine.cpp` | 분할된 화면마다 렌더링 |
| `Source/Runtime/Component/SpringArmComponent.h`, `.cpp` | 스프링 암 |
| `Source/Runtime/Math/Quat.cpp` | 쿼터니언 slerp |
| `Source/Runtime/Camera/PlayerCameraManager.cpp` | 카메라 모디파이어와 화면 효과 연결 |
| `Source/Runtime/Camera/CameraShakeBase.cpp`, `CameraModifier_CameraShake.cpp`, `CameraModifier_CameraFade.cpp` | 카메라 셰이크, 페이드 |
| `Resources/Shader/ScreenOverlayShader.hlsl` | 레터박스, 비네팅, 페이드 |
| `Resources/Shader/GammaCorrectionShader.hlsl` | sRGB 감마 보정 |
| `Source/Runtime/Render/Renderer.cpp` | 후처리 패스 연결 |

### 작업 순서 (10.24 – 10.29)

| 날짜 | 작업 |
| --- | --- |
| 10.24 | `DelegateInstance`, `TDelegate`, `TMulticastDelegate` 재구현, 델리게이트 매크로 |
| 10.26 | 좌우 Ctrl·Shift 구분과 스크립트 연동, 한자 키 처리, 여러 PlayerController, 플레이어 수만큼 화면 분할, Lua 플레이어 추가 |
| 10.27 | 화면 분할 스위치와 Lua 함수, 게임 중에만 화면 분할 |
| 10.28 | 쿼터니언·벡터 slerp, 회전 행렬 함수, 스프링 암과 지연 버그 수정, Pawn에 스프링 암 부착, 카메라 셰이크 |
| 10.29 | 카메라 셰이크 연동, 카메라 페이드, 레터박스, 감마 보정, 비네팅 |

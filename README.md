# Techlab4_Week02_Team10 — 엔진 기초 구조와 에디터 (DirectX 11)

> 크래프톤 정글 게임테크랩 4기 · 2주차 (2026-09-03 ~ 2026-09-10) · 10팀

## 개요

언리얼 엔진의 이름과 구조(`UObject` → `AActor` → `UActorComponent`)를 따라 작은 3D 엔진과 에디터를 처음부터 만들었습니다.
이번 주의 핵심은 RTTI와 오브젝트 팩토리, 월드·액터·컴포넌트 계층, ImGui 에디터, 기즈모와 피킹입니다.

## 팀

박석원, 권성욱, 황혜진

## 주요 기능

- 직접 만든 RTTI(`UClass`, `IsChildOf`, `Cast`)와 `ObjectFactory`
- `UWorld` / `AActor` / `USceneComponent` 계층과 `BeginPlay`
- 큐브·구·평면 프리미티브, 카메라, 그리드
- ImGui 에디터: 콘솔, 컨트롤 패널, 프로퍼티 패널
- 레이 피킹, World/Local 기즈모, 선택 외곽선(Outline) 셰이더
- JSON 씬 저장, 엔진 타이머, 콘솔 로그 매크로

## 황혜진 담당 작업

화면에 물체를 그리고, 마우스로 골라서, 고른 물체를 강조해 보여 주는 흐름을 맡았습니다.

1. **D3D11 렌더러** — 장치 초기화부터 셰이더·메시 생성, 렌더 큐, MVP 변환까지
2. **3D 오브젝트 피킹** — AABB 검사와 묄러–트럼보어 삼각형 교차로 클릭한 물체 찾기
3. **선택 아웃라인** — 고른 물체를 노란 외곽선으로 강조하고, 거리와 상관없이 두께 유지
4. **리소스 매니저** — 메시와 셰이더를 한 번만 만들어 공유

### 1. D3D11 렌더러 (09.04 – 09.07)

DirectX 11 렌더러를 처음부터 만들었습니다. 장치 초기화부터 셰이더·메시 생성, 월드의 물체를 모아 그리는 렌더 큐, MVP 변환까지 화면에 물체가 그려지는 흐름 전체를 맡았습니다.

> 아래 함수 이름은 제가 작성했을 때 기준입니다. 지금 코드에서는 박석원 팀원의 확장으로 `Create`가 `Init`, `BindBuffer`가 `BindMesh`로 바뀌었고, 버퍼는 `FVertexBuffer`·`FIndexBuffer` 클래스로 감싸져 있습니다.

#### 한 프레임이 그려지는 흐름

```
FEngine (메인 루프)
 ├─ UWorld::GatherRenderPackets(RenderQueue)
 │    └─ 각 UPrimitiveComponent::SubmitToRenderQueue → FRenderPacket { model, mesh, shader } push
 ├─ FRenderer::BeginFrame()      렌더 타깃 클리어, RTV·뷰포트 바인딩
 ├─ (ImGui 에디터 UI)
 ├─ FRenderer::RenderAll(RenderQueue, VP)
 │    └─ 패킷마다: BindShader → BindBuffer → UpdateConstantBuffer(MVP) → Draw
 └─ FRenderer::EndFrame()        SwapChain->Present
```

월드는 무엇을 그릴지 패킷으로만 넘기고, D3D11 호출은 렌더러 안에서만 일어나게 나눴습니다.

#### 구현 내용

**1. 렌더러 초기화 (`FRenderer::Create`)**
- `CreateDeviceAndSwapChain`: `D3D11CreateDeviceAndSwapChain`으로 Device, DeviceContext, SwapChain을 한 번에 만듭니다. 더블 버퍼(`BufferCount = 2`)와 `FLIP_DISCARD` 스왑 방식을 쓰고, 만든 스왑 체인 크기로 뷰포트를 정합니다.
- `CreateFrameBuffer`: 스왑 체인의 백 버퍼를 가져와 렌더 타깃 뷰(RTV)를 만듭니다.
- `CreateRasterizerState`: 면을 채워 그리고(`FILL_SOLID`) 뒷면은 그리지 않습니다(`CULL_BACK`).
- `CreateDepthStencilBufferAndState`: 24비트 깊이와 8비트 스텐실(`D24_UNORM_S8_UINT`) 버퍼, 그리고 깊이 테스트(`LESS`)와 스텐실 설정을 담은 상태를 만듭니다.
- `CreateConstantBuffer`: MVP 행렬을 담을 상수 버퍼를 만듭니다. 매 프레임 CPU에서 고치므로 `DYNAMIC` + `CPU_ACCESS_WRITE`로 만들고, 크기는 16바이트 배수로 맞춥니다.
- D3D11 객체는 모두 `ComPtr`로 들고 있어 따로 `Release`하지 않아도 됩니다.

**2. 셰이더 (`FShader`, `CreateShader`)**
- 버텍스 셰이더, 픽셀 셰이더, 입력 레이아웃을 하나의 `FShader`로 묶어 쌍으로 관리합니다.
- `CreateShader`는 HLSL 파일 하나에서 `mainVS`(vs_5_0)와 `mainPS`(ps_5_0)를 컴파일하고, 넘겨받은 입력 레이아웃 정의로 Input Layout까지 만들어 돌려줍니다.
- 기본 셰이더 `Shader/DefaultShader.hlsl`을 작성했습니다. 위치·색 정점을 받아 상수 버퍼(`b0`)의 MVP 행렬을 곱해 화면 좌표로 바꾸고, 정점 색을 그대로 출력합니다.

**3. 메시와 버퍼 (`FMesh`, `CreateMesh`)**
- `FMesh`는 버텍스 버퍼, 인덱스 버퍼, 정점 stride, 정점 수를 담습니다.
- `CreateVertexBuffer`(`IMMUTABLE`)와 `CreateIndexBuffer`로 GPU 버퍼를 만들고, `CreateMesh`가 둘을 묶어 메시를 만듭니다. 인덱스 없이 정점만 있는 메시도 만들 수 있습니다.
- 셰이더와 메시는 직접 `new`하지 않고 렌더러의 생성 함수로만 만들게 해서, Device를 쓰는 곳을 렌더러 한 곳으로 모았습니다.

**4. 그리기 (`Prepare`, `BindShader`, `BindBuffer`, `Draw`)**
- `Prepare`: 프리미티브 토폴로지(삼각형 리스트), 렌더 타깃, 뷰포트, 래스터라이저·블렌드·깊이 스텐실 상태를 파이프라인에 바인딩합니다.
- `BindShader` / `BindBuffer`: 패킷의 셰이더와 메시 버퍼를 Input Assembler와 셰이더 단계에 묶습니다. 인덱스 버퍼가 있을 때만 바인딩합니다.
- 처음에는 하드코딩한 삼각형으로 파이프라인이 동작하는지 확인했고, 이후 프리미티브 컴포넌트가 메시와 셰이더를 들고 그려지게 바꿨습니다.

**5. 렌더 큐 (`FRenderPacket`, `RenderAll`)**
- `FRenderPacket`은 그릴 물체 하나의 모델 행렬(M), 메시, 셰이더를 담습니다.
- `UWorld`가 프리미티브 목록을 관리하며 패킷을 렌더 큐에 넣고, 엔진 루프가 그 큐를 렌더러의 `RenderAll`에 넘깁니다.
- `RenderAll`은 큐가 빌 때까지 패킷을 하나씩 꺼내 셰이더·버퍼를 바인딩하고, MVP를 갱신한 뒤 그립니다.

**6. MVP 변환 (`UpdateConstantBuffer`)**
- 엔진이 카메라의 VP 행렬을 `RenderAll`에 넘기고, 렌더러가 패킷마다 모델 행렬 M과 곱해 MVP를 만듭니다.
- `UpdateConstantBuffer`는 `Map(WRITE_DISCARD)`로 상수 버퍼를 열어 MVP를 씁니다. 엔진은 행 우선 행렬을 쓰고 HLSL은 기본이 열 우선이라 전치(`GetTransposed`)해서 넘깁니다.

#### 구조를 바꾼 부분

- **싱글톤 → 엔진 소유**: 처음에는 렌더러를 `GetInstance()`로 어디서나 부르는 싱글톤으로 만들었습니다. 이후 `FEngine`이 `TUniquePtr<FRenderer>`로 렌더러를 하나 소유하도록 바꿔, 생성과 종료 시점이 엔진 수명에 맞게 정해지도록 했습니다.
- **프레임 시작·끝 분리**: 프레임 준비와 화면 출력을 `BeginFrame` / `EndFrame`으로 나눠, 그 사이에 ImGui 에디터 UI와 월드 렌더링이 들어갈 수 있게 했습니다.
- **셰이더·메시를 구조체로**: 처음에는 생성·초기화 함수를 가진 클래스였는데, 데이터만 담는 `struct`로 바꾸고 생성은 렌더러가 맡게 했습니다.

### 2. 3D 오브젝트 피킹 (09.07 – 09.09)

에디터에서 물체를 클릭하면 그 물체를 선택하는 기능입니다. 물체의 속성을 바꾸려면 먼저 물체를 고를 수 있어야 해서 맡았습니다(이슈 #30).

#### 피킹 흐름 (`UWorld::GetPickingPrimitive`)

```
마우스 좌표 → 카메라 역투영으로 월드 공간 레이 생성
 └─ 모든 프리미티브에 대해
     ├─ 레이를 그 물체의 로컬 공간으로 변환 (월드 행렬의 역행렬)
     ├─ Broad Phase: 로컬 AABB와 레이 교차 검사 → 안 맞거나 이미 찾은 것보다 멀면 건너뜀
     └─ Narrow Phase: 메시의 삼각형마다 레이–삼각형 교차 검사 → 가장 가까운 t 갱신
 → 가장 가까이 맞은 프리미티브를 돌려줌
```

화면 좌표를 월드 레이로 바꾸는 역투영(`DeProjection`)은 권성욱 팀원이 만들었고, 저는 그 레이로 물체를 찾는 부분을 맡았습니다.

#### 구현 내용

- **레이–AABB 교차 (`RayIntersectsAABB`)**: 슬랩(slab) 방식입니다. X·Y·Z 축마다 레이가 박스의 두 면을 지나는 t를 구해, 들어가는 t 중 가장 큰 값과 나오는 t 중 가장 작은 값을 비교합니다. 박스가 레이 뒤에 있으면 버리고, 레이가 박스 안에서 시작하면 t를 0으로 둡니다.
- **나눗셈 최적화**: 모든 프리미티브에 대해 매번 검사하는 함수라, 축마다 두 번 하던 나눗셈을 방향의 역수를 한 번 구해 곱하는 방식으로 바꿨습니다(이슈 #49).
- **레이–삼각형 교차 (`RayIntersectsTriangle`)**: 묄러–트럼보어(Möller–Trumbore) 알고리즘을 구현했습니다. 법선과 레이 방향의 내적으로 뒷면을 먼저 걸러 내고, 행렬식이 0에 가까우면 평행으로 보고 버립니다. 무게중심 좌표 u, v가 삼각형 안에 있고 t가 양수일 때만 맞은 것으로 봅니다. 경계에서 놓치지 않도록 epsilon(1e-5)을 둡니다.
- **메시 AABB (`FMeshData::GetAABB`, `GetWorldAABB`)**: 정점들의 최솟값·최댓값으로 로컬 AABB를 구합니다. 월드 AABB는 로컬 박스의 꼭짓점 8개를 월드 행렬로 옮긴 뒤 다시 최솟값·최댓값을 구해 만듭니다.
- **로컬 공간에서 검사**: 처음에는 메시는 로컬 좌표 그대로 두고 레이는 월드 좌표로 검사하는 오류가 있었습니다. 메시와 AABB를 매번 월드로 옮기는 대신, 레이 하나를 물체의 로컬 공간으로 옮겨 검사하도록 고쳤습니다. 레이 방향을 정규화하지 않고 옮기기 때문에 로컬에서 구한 t를 그대로 다른 물체의 t와 비교할 수 있습니다.
- **스피어 피킹 버그 수정**: 구가 제대로 선택되지 않던 문제는 그려지는 메시와 피킹에 쓰는 메시 데이터가 서로 달라서 생겼습니다. 프리미티브를 만들 때 메시와 메시 데이터를 함께 설정하도록 고쳤습니다(이슈 #71).

### 3. 선택 아웃라인 (09.08 – 09.09)

피킹한 물체에 노란 외곽선을 그려, 무엇이 선택됐는지 바로 보이게 했습니다(이슈 #53).

- **구조**: `FOutline`이 선택된 프리미티브를 들고 있고, `FOutlineRenderer`가 그 물체의 메시를 한 번 더 그려 외곽선을 만듭니다.
- **뒤집은 껍데기(inverted hull) 방식**: 래스터라이저를 앞면 컬링(`CULL_FRONT`)으로 바꾸고, 정점을 바깥쪽으로 조금 밀어낸 메시를 그립니다. 원래 물체에 가려지지 않는 뒷면만 테두리처럼 보입니다.
- **스케일 보정**: 정점을 같은 거리만큼 밀어도 물체의 스케일이 크면 외곽선이 두꺼워집니다. 상수 버퍼로 물체의 스케일을 넘겨, 미는 거리를 스케일로 나눠 어떤 크기에서도 두께가 같게 했습니다.
- **거리 보정**: 멀리 있는 물체일수록 외곽선이 얇아 보이는 문제가 있었습니다(이슈 #80). 셰이더에서 카메라와 정점 사이의 거리를 구해, 멀수록 두께를 키워 화면에서는 일정한 두께로 보이게 했습니다.
- 상수 버퍼(`FOutlineData`)에는 월드 행렬, 뷰·투영 행렬, 카메라 위치, 스케일을 담습니다.

### 4. 리소스 매니저 (09.08)

셰이더와 메시를 물체마다 만들지 않고, 한 번만 만들어 포인터로 공유하도록 했습니다(이슈 #57).

- `FResourceManager`는 마이어스 싱글톤(함수 안의 `static` 지역 변수)입니다. 엔진 초기화 때 렌더러를 넘겨받아 `Init`합니다.
- `Init`에서 큐브, 원뿔, 구, 평면 메시를 미리 만들어 이름으로 저장합니다.
- `GetMesh`, `GetShader`는 이름으로 찾아 보고, 없으면 그때 만들어 맵에 넣은 뒤 돌려줍니다.
- 컴포넌트는 `BeginPlay`에서 리소스 매니저로부터 메시와 메시 데이터를 받아 씁니다.

### 그 밖의 작업

- DirectX 타입의 전방 선언이 `class`로 되어 있어 실제 정의(`struct`)와 맞지 않던 문제를 고쳤습니다(이슈 #43).
- 프로젝트 폴더를 렌더, 수학, 카메라, 충돌, 에디터 등 종류별로 정리했습니다(이슈 #74).
- E 키 카메라 이동을 언리얼과 같은 방식으로 바꿨습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `EngineProject/Render/Renderer.h`, `Renderer.cpp` | 렌더러 기본 구조 (이후 박석원 팀원이 버퍼 클래스·리사이즈 등을 확장) |
| `EngineProject/Render/Shader.h` | `FShader` 구조체 |
| `EngineProject/Render/Mesh.h` | `FMesh` 구조체 |
| `EngineProject/Render/RenderPacket.h` | `FRenderPacket` 구조체 |
| `EngineProject/Shader/DefaultShader.hlsl` | 기본 셰이더(MVP 상수 버퍼) |
| `EngineProject/Engine/Engine.cpp`, `Engine.h` | 렌더러 생성, 메인 루프의 렌더 호출 |
| `EngineProject/Engine/World.cpp`, `World.h` | 렌더 패킷 수집, `GetPickingPrimitive` 피킹 로직 |
| `EngineProject/Component/PrimitiveComponent.cpp`, `.h` | 프리미티브가 메시·셰이더를 갖고 패킷 제출 |
| `EngineProject/Collision/Ray.h`, `Ray.cpp` | 레이–AABB, 레이–삼각형 교차 검사 |
| `EngineProject/Render/GeometryGenerator.h` | 메시 로컬·월드 AABB |
| `EngineProject/Editor/Outline.h`, `OutLineRenderer.h`, `OutLineRenderer.cpp` | 선택 아웃라인 |
| `EngineProject/Shader/OutlineShader.hlsl` | 아웃라인 셰이더(스케일·거리 보정) |
| `EngineProject/Engine/ResourceManager.h`, `ResourceManager.cpp` | 리소스 매니저 |

### 작업 순서 (09.04 – 09.09)

| 날짜 | 작업 |
| --- | --- |
| 09.04 | 렌더러 기초 구조와 Device·SwapChain 생성, 셰이더 구조와 컴파일, 기본 셰이더와 렌더 준비 함수, 엔진 메인 루프에 연동 |
| 09.05 | 깊이 스텐실 버퍼·상태, 프리미티브 렌더 함수, 버텍스 버퍼 생성(삼각형 출력 확인), `FMesh`와 인덱스 버퍼 |
| 09.06 | 프리미티브가 셰이더·메시를 갖도록 변경, 렌더러를 엔진 소유로 리팩토링하고 `BeginFrame`/`EndFrame` 도입, 렌더 큐 구조 |
| 09.07 | MVP 상수 버퍼 생성·업데이트, 셰이더에 MVP 곱 추가, `RenderAll`에 VP 행렬 전달, 렌더 패킷에 M 행렬 추가 / 레이–AABB 교차, 묄러–트럼보어 알고리즘, 메시 로컬·월드 AABB, DirectX 전방 선언 수정 |
| 09.08 | 월드 피킹 로직, AABB 검사 나눗셈 최적화, 레이를 로컬 공간으로 옮겨 검사하도록 수정, 리소스 매니저, 아웃라인 첫 구현 |
| 09.09 | 아웃라인 스케일 보정, 스피어 피킹 버그 수정, 폴더 정리, 아웃라인 거리 보정 |


## 구조

```mermaid
classDiagram
    UObject <|-- AActor
    UObject <|-- UActorComponent
    UActorComponent <|-- USceneComponent
    USceneComponent <|-- UPrimitiveComponent
    UPrimitiveComponent <|-- UCubeComponent
    UPrimitiveComponent <|-- USphereComponent
    USceneComponent <|-- UCameraComponent
    AActor <|-- ACameraActor
    UWorld o-- AActor
    AActor o-- UActorComponent
```

```mermaid
flowchart LR
    Win["Window / WinMain"] --> Eng[Engine]
    Eng --> World[UWorld]
    Eng --> Rend["Renderer<br/>RenderPacket · Shader · Buffer"]
    Eng --> Ed["EditorUI<br/>Console · Control · Property"]
    Ed --> Gz["Gizmo · Outline"]
    Eng --> In[InputSystem]
```

## 빌드 및 실행

1. 서브모듈을 받습니다: `git submodule update --init --recursive`
2. Visual Studio 2022에서 `EngineProject.slnx`를 열고 `x64`로 빌드합니다.

## 저장소 이력

이전: [Week01](https://github.com/Seokwon-Park/Techlab4_Week01_Team3) · 다음: [Week03](https://github.com/Seokwon-Park/Techlab4_Week03_Team3)

---

## 협업 규칙 (당시 팀 규약)


### 팀원
박석원 권성욱 황혜진

### 코딩 규약 (Coding Convention)

### Upper Camel Case
- Camel Case : 낙타 모양에서 따온 방법으로 첫 글자는 소문자로 시작, 두 번째 단어부터는 대문자로 표현하는 방식으로 많이 사용합니다.
- Upper Camel Case or Pascal Case : 첫 글자를 대문자로 시작하는 Camel Case
  
### 기타 클래스 명명법
파일 이름에는 접두사 X
예시) 
Object.h
class UObject (O)

UObject.h
class UObject (X)

- Generic Class 의 접두사 T
- Structure의 접두사 F
- Non-Skeleton Mesh - Static Mesh
- Skeleton Mesh - Skeletal Mesh
- Effect - Particle
- 3D Vector - FVector
- 4D Vector - FVector4
- 4x4 Matrix - FMatrix

### Object와 Class의 이름은 UE를 따른다.
- Unreal Engine - Actor, UObject
- Unity Engine - GameObject, MonoBehaviour
- CryEngine - Entity

### 1. 브랜치 구조 및 역할

### main
- 실제 최종 빌드 및 배포가 이루어지는 프로덕션 브랜치입니다.
- 직접적인 커밋은 금지하며, development 브랜치에서 충분한 검증을 마친 후 병합(Merge)합니다.
- 항상 즉시 빌드 및 실행이 가능한 안정적인 상태를 유지합니다.

### development
- 모든 개발 및 수정 사항이 통합되는 중심 브랜치입니다.
- 작업 브랜치(feat, fix 등)는 이 브랜치에서 분기하고, 작업 완료 후 PR을 통해 이 브랜치로 병합합니다.
### 작업 브랜치 (feat, fix, refactor, chore)
- 단위 작업(기능 추가, 버그 수정 등)을 위해 일시적으로 생성하는 브랜치입니다.
- development 브랜치로부터 생성되며, 작업 완료 및 PR 병합 후 삭제합니다.

### 2. 브랜치 명명 규칙 (Branch Naming Convention)
- 작업 브랜치는 생성 전 반드시 GitHub 이슈를 먼저 등록한 뒤, 해당 이슈 번호를 포함하여 명명합니다.
- 네이밍 형식: <타입>/#<이슈번호>-<간략한작업내용>
- 브랜치 예시:
  - 기능 개발: feat/#12-login-ui
  - 버그 수정: fix/#23-network-disconnect
  - 코드 개선: refactor/#30-player-controller
  - 환경 설정: chore/#5-project-setup
### 3. Git 커밋 컨벤션 (Conventional Commits 기반)
- 커밋 메시지는 제목, 본문, 바닥글 (Footer) 형태로 작성하며, 본문과 바닥글은 선택 사항입니다.
```
<타입>:<제목>

[본문(선택)]

[바닥글(선택)]
```
- Feat: 새로운 기능 추가
- Fix: 버그 수정
- Refactor: 프로덕션 코드 리팩터링 (기능 변화 없음)
- Style: 코드 포맷팅, 세미콜론 누락 등 (비즈니스 로직 변화 없음)
- Docs: 문서 수정 (README, 주석 등)
- Test: 테스트 코드 추가 또는 수정
- Chore: 빌드 설정, 패키지 매니저 관리 등 기타 변경사항

### 작성 규칙
- 제목은 50자 이내의 명령조(동사 원형)로 작성합니다.
- 제목 끝에 마침표(.)를 찍지 않습니다.
- 본문에는 '무엇을', '왜' 변경했는지를 상세히 작성합니다.

### 4. 풀 리퀘스트(Pull Request) 템플릿

```
### 📌 개요
- 작업 목적 및 변경 사항을 간략히 요약합니다.

### 🔗 관련 이슈
- Closes #이슈번호

### 🛠 주요 변경 사항
- 주요 로직 변경점 1
- 주요 로직 변경점 2

### 📸 스크린샷 / 실행 결과 (선택)
- UI 변경 또는 기능 동작을 확인할 수 있는 이미지/GIF

### 🧪 테스트 방법
- [ ] 테스트 케이스 1 통과 여부
- [ ] 테스트 케이스 2 통과 여부

### 💬 리뷰어에게
- 특별히 확인을 요청하는 부분이나 고려해야 할 사항을 기재합니다.
```
### 5. 이슈(Issue) 템플릿
1. 기능 제안 (.github/ISSUE_TEMPLATE/feature_request.md)
```
### 🚀 기능 설명
- 제안하려는 기능에 대해 명확하고 간결하게 설명합니다.

### 🎯 목표 및 필요성
- 이 기능이 왜 필요한지와 기대 효과를 작성합니다.

### 📋 세부 작업 항목 (To-Do)
- [ ] 구현 작업 1
- [ ] 구현 작업 2
- [ ] 테스트 작성

### 💡 대안 및 기타 고려사항
- 고려했던 다른 대안이나 추가 참고 자료를 작성합니다.
```
2. 버그 리포트 (.github/ISSUE_TEMPLATE/bug_report.md)

```
---
name: Bug Report
about: 버그 제보
title: '[FIX] '
labels: bug
---

### 🐛 버그 설명
- 발생한 버그에 대해 간략히 설명합니다.

### 🔁 재현 단계
1. '...' 페이지로 이동
2. '....' 버튼 클릭
3. '....' 에러 발생 확인

### 🖥 예상 동작 vs 실제 동작
- **예상 동작**: 정상 동작 설명
- **실제 동작**: 실제 발생한 오류 상태 설명

### 📋 환경 정보
- OS: 
- 브라우저/플랫폼 버전: 
- 관련 로그/스크린샷:
```

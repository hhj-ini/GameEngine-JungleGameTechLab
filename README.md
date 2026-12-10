# 게임테크랩 13주차 — 피직스 에셋, 랙돌

> 크래프톤 정글 게임테크랩 4기 · 13주차 (2026-11-19 ~ 2026-11-26)

**크리스 1.0**은 C++20과 DirectX 11 기반의 자체 3D 게임 엔진 및 에디터입니다.

---

## 황혜진 담당 작업

스켈레탈 메시에서 피직스 에셋을 자동으로 만들고, 캐릭터를 랙돌로 시뮬레이션하는 부분을 맡았습니다.

1. **피직스 에셋** — 바디·조인트 데이터 구조, `.phys` 파일 저장·로드, 에셋 매니저 캐시
2. **자동 생성** — 정점을 본에 배정하고 본마다 캡슐을 맞춘 뒤 조인트와 충돌 비활성화 테이블 만들기
3. **랙돌** — 컴포넌트에서 PhysX 바디·조인트 생성, 애니메이션과 시뮬레이션 사이의 포즈 동기화
4. **디버그와 시연** — 바디·조인트 디버그 렌더링, 물리 통계, 발표 씬

### 1. 피직스 에셋 (11.24)

- **데이터 구조**: 언리얼과 같은 구조로 `UPhysicsAsset`이 본마다 `UBodySetup`(캡슐 등 충돌 형태)과 조인트 템플릿(`FConstraintInstance`) 목록, 충돌 비활성화 테이블을 들고 있습니다.
- **직렬화**: 바디, 조인트, 충돌 비활성화 테이블을 `.phys` 파일로 저장하고 불러옵니다. 에셋 매니저가 로드한 피직스 에셋을 캐시하고, `USkeletalMesh`에 연결합니다.
- **에디터**: 스켈레탈 메시 에디터에서 피직스 바디를 볼 수 있게 하고, `.phys` 파일이 이미 있으면 다시 생성했다는 표시를 띄웁니다. 에디터에서 새로 만든 에셋은 바로 메시에 반영됩니다.

### 2. 자동 생성 (`FPhysicsAssetUtils::CreateFromSkeletalMesh`, 11.24 – 11.25)

#### 생성 단계

```
1. 정점 배정      정점마다 가중치가 가장 큰 본에 배정 (또는 가중치가 있는 모든 본)
2. 작은 본 병합   메시 크기에 비해 너무 작은 본의 정점은 부모 본에 합침 (자식부터)
3. 캡슐 맞추기    본 공간으로 옮긴 정점들의 AABB에서 가장 긴 축을 캡슐 방향으로
4. 작은 바디 병합 부피가 중앙값보다 훨씬 작은 바디는 부모에 합치고 다시 맞춤
5. 조인트 생성    자식 본 원점에 조인트, 부모 바디를 골라 두 바디의 프레임을 맞춤
6. 충돌 비활성화  붙어 있는 바디, 가까운 이웃, 바인드 포즈에서 이미 겹치는 쌍
```

#### 구현 내용

- **캡슐 맞추기**: 본 공간 AABB의 가장 긴 축을 캡슐이 뻗는 방향으로 정하고, 나머지 두 축으로 반지름을 정합니다. 정점이 너무 적은 본은 바디를 만들지 않습니다.
- **작은 바디 병합**: 길이로 거르는 단계는 가늘고 긴 손가락·보조 본을 남깁니다. 이런 바디는 질량이 몸통의 1/100도 안 되어 조인트 솔버가 떨기 때문에, 부피 기준으로 한 번 더 부모에 합칩니다.
- **조인트 부모 고르기**
  - 기본은 바디가 있는 가장 가까운 조상입니다. 루트나 IK 본처럼 바디가 없는 본은 건너뜁니다.
  - 주 사슬 본에 바디가 없고 원점이 같은 보조 본에만 바디가 있는 리그는, 그냥 건너뛰면 무릎·발목·발이 모두 골반에 묶인 별 모양이 됩니다. 이때는 보조 본의 바디를 대신 씁니다.
  - 계층상 부모 바디가 조인트 위치에서 멀면(예: 루트 아래 모자 본) 긴 레버 때문에 떨려서, 조인트 위치를 품은 가장 가까운 바디로 바꿉니다. 이 때문에 고리가 생기면 계층상 부모로 되돌립니다.
- **조인트 프레임**: 자식 쪽 프레임은 자식 본 원점에 두고 Twist 축을 캡슐의 긴 축에 맞춥니다. 부모 쪽 프레임은 같은 점·같은 축을 부모 본 공간에서 본 값이라, 바인드 포즈에서 두 프레임이 정확히 겹쳐 시뮬레이션 시작 때 튀지 않습니다.
- **조인트 생성 (`FConstraintInstance`)**: PhysX D6 조인트로 이동 3축은 잠그고, Twist·Swing 두 축은 자유·제한·잠금을 고릅니다. 제한인데 각도가 0이면 PhysX가 거부하므로 잠금으로 바꿉니다.
- **충돌 비활성화 테이블**: 조인트로 이어진 쌍, 두 단계 안의 이웃 중 바인드 포즈에서 거의 닿는 쌍, 이미 겹치는 쌍(양쪽 허벅지, 쇄골과 가슴 등)을 테이블에 넣어, 첫 스텝부터 서로 밀어내 떨지 않게 했습니다.

### 3. 랙돌 (11.24 – 11.25)

- **바디·조인트 생성**: `SkeletalMeshComponent`가 피직스 에셋을 읽어 본마다 `FBodyInstance`를 만들고, 바디 설정을 복사하고 본 번호를 기억합니다. 조인트도 만들어 연결합니다.
- **충돌 필터**: 같은 랙돌 안의 바디끼리는 충돌 비활성화 테이블로 걸러 냅니다.
- **애니메이션 → 물리**: 애니메이션 중에는 키네마틱 바디가 매 프레임 애니메이션 포즈를 따라가게 했습니다.
- **물리 → 애니메이션**: 랙돌 시뮬레이션 중에는 바디의 결과를 본 포즈로 바꿔 스키닝에 씁니다.

### 4. 디버그와 시연 (11.25 – 11.26)

- 피직스 에셋 디버그 와이어 그리기를 공용 함수로 분리하고, 랙돌 바디와 조인트를 뷰포트에 그리는 쇼플래그를 만들었습니다. 물리·랙돌 통계도 추가했습니다.
- 발표용 장난감 방 씬을 만들었습니다. 장난감 캐릭터들이 방을 돌아다니다가 사람이 들어오면 그 자리에서 랙돌로 쓰러집니다. 애니메이션 클립이 없는 캐릭터는 스켈레톤으로 걷기·대기 클립을 코드로 만들어(`ProceduralWalkAnim`) 파일로 저장해 썼습니다.

### 고친 문제

- **랙돌이 켜지는 순간 몸이 튕겨 나감**: 랙돌 바디가 캐릭터 이동용 캡슐과 겹쳐 서로 밀어냈고, PhysX에서 겹친 바디를 밀어내는 최대 속도의 기본값이 사실상 무한대라 폭발하듯 튕겼습니다. 랙돌 바디의 충돌 대상에서 Pawn을 빼고, 밀어내는 최대 속도를 1 m/s로 제한했습니다. 조인트 사슬이 늘어났다 튕기지 않도록 솔버 반복 횟수도 늘렸습니다(4, 1 → 8, 2). 본 월드 행렬을 바디 번호로 찾던 오류도 본 번호로 고쳤습니다.
- **랙돌 시뮬레이션이 캐릭터 전체를 끌고 감**: 물리 결과를 컴포넌트 위치에 반영하는 단계에서 본에 붙은 랙돌 바디까지 컴포넌트를 옮기고 있었습니다. 본 바디는 이 동기화에서 빼고 본 포즈에만 반영했습니다.
- **작은 캐릭터는 바디가 하나만 생김**: 임포트한 스켈레톤 스케일이 정규화되지 않아 본이 너무 작게 잡혔습니다. 임포터가 스켈레톤 스케일을 정규화하게 했습니다. 임포터의 알파 오류도 함께 고쳤습니다.
- **AnyWeight 모드에서 정점이 배정되지 않음**: 가중치가 있는 모든 본에 정점을 배정하는 모드에서 정점이 빠지던 문제를 고쳤습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `Source/Runtime/Physics/PhysicsAsset.h`, `.cpp` | 피직스 에셋, 충돌 비활성화 테이블 |
| `Source/Runtime/Physics/BodySetup.cpp` | 바디 설정 직렬화 |
| `Source/Runtime/Physics/PhysicsAssetFile.cpp` | `.phys` 파일 입출력 |
| `Source/Runtime/Physics/PhysicsAssetUtils.h`, `.cpp` | 피직스 에셋 자동 생성 |
| `Source/Runtime/Physics/ConstraintInstance.h`, `.cpp` | D6 조인트 생성·해제 |
| `Source/Runtime/Physics/PhysScene.cpp` | 같은 랙돌 바디끼리 충돌 필터 |
| `Source/Runtime/Physics/PhysicsDebugDraw.cpp` | 바디·조인트 디버그 렌더링 |
| `Source/Runtime/Components/SkeletalMeshComponent.h`, `.cpp` | 랙돌 바디·조인트 생성, 포즈 동기화 |
| `Source/Runtime/Asset/AssetManager.cpp`, `Source/Runtime/Render/SkeletalMesh.cpp` | 피직스 에셋 로드·캐시, 메시 연결 |
| `Source/Editor/SkeletalMeshEditor/SkeletalMeshEditor.cpp` | 피직스 바디 표시, 에셋 생성 |
| `Source/Editor/Asset/FbxImporter/FbxImporter.cpp` | 스켈레톤 스케일 정규화 |
| `Source/Runtime/GameFramework/Actor/ToyRoomActors.h`, `.cpp`, `Source/Runtime/Animation/ProceduralWalkAnim.h`, `.cpp` | 발표 씬 |

### 작업 순서 (11.24 – 11.26)

| 날짜 | 작업 |
| --- | --- |
| 11.24 | 피직스 에셋·바디 설정 구조와 직렬화, `.phys` 입출력, 에셋 매니저 캐시, 자동 생성(정점 배정·캡슐), 에디터 표시, 조인트 구조와 생성, 메시 연결, 컴포넌트 바디·조인트 생성, AnyWeight 수정, 충돌 비활성화 테이블 |
| 11.25 | 인접 바디 충돌 비활성화, 같은 랙돌 충돌 필터, 물리 동기화 수정, 키네마틱 바디 포즈 추적, 랙돌 결과 반영, 튕김 수정, 디버그 렌더링과 통계, 스켈레톤 스케일 정규화, 발표 씬 |
| 11.26 | 발표 씬에 다른 캐릭터 추가 |

---

## 주요 구성

| 경로 | 설명 |
| --- | --- |
| `Source/Runtime` | 엔진 코어, UObject/리플렉션, 렌더러, 씬/월드, 애니메이션, 오디오, 물리, Lua 스크립트(sol2) |
| `Source/Editor` | 크리스 1.0 에디터 (`KurisuEditor`) — 프로젝트 브라우저, 다중 뷰포트, 아웃라이너, 디테일, 스켈레탈/애니메이션/애님 블루프린트/UI 에디터 |
| `Source/Game` | 독립 실행형 게임 런타임 엔트리 (`KurisuGame`) |
| `Source/Programs/KurisuHeaderTool` | UCLASS/리플렉션 헤더 코드 생성기 (`KurisuHeaderTool`) |
| `EngineResources` | 엔진 아이콘(`KurisuLogo.ico`, `KurisuLogo.png`), 스플래시(`KurisuSplash.png`), HLSL 셰이더, 폰트 |
| `DefaultProject` | 기본 샘플 프로젝트 (`DefaultProject.kproject`) |
| `Setup` | Premake5 솔루션 생성 스크립트 및 게임 패키징 스크립트 |

> 참고: 솔루션 및 Visual Studio 프로젝트 명칭은 `Kurisu.slnx` / `KurisuEditor` / `KurisuEngine` / `KurisuGame` / `KurisuHeaderTool`이며, 내부 소스 디렉터리명(`Source/Editor/KurisuEd`, `Source/Programs/KurisuHeaderTool`)과 프로젝트 파일 확장자(`.kproject`)를 사용합니다.

---

## 빌드 및 실행 (Windows x64)

Visual Studio 2026의 C++ 데스크톱 개발 워크로드와 Windows SDK가 필요합니다. 솔루션 생성기는 Premake의 `vs2026` 타깃을 사용하며, Premake 실행 파일과 ImGui·FBX SDK 등 외부 라이브러리는 `Setup/Build` 및 `Source/ThirdParty`에 포함되어 있습니다.

1. **솔루션 및 프로젝트 생성**
   - 저장소 루트에서 `SlnGenerator.bat`을 실행하면 `Setup/Build/GenerateProjects.ps1`과 `premake5.exe`를 통해 루트 `Kurisu.slnx`와 `Build/Projects/*.vcxproj`가 생성됩니다.
2. **빌드**
   - `Kurisu.slnx`를 Visual Studio에서 열거나 MSBuild로 빌드합니다.
   - 지원 구성: `Debug`, `Release`, `Shipping` (`x64`, C++20)
   - 주요 타깃: `KurisuEditor` (에디터), `KurisuGame` (게임)
   - 에디터·엔진 빌드 결과물: `<EngineRoot>/Build/Bin/<Configuration>-windows-x86_64/`
   - 게임 실행 파일: 엔진 `Build/Bin/<Configuration>-windows-x86_64/KurisuGame.exe` (엔진 소스만으로 만들어지므로 모든 프로젝트가 공유)
3. **패키징**
   - `Setup/Packaging/Package.bat [Release|Shipping] [프로젝트.kproject 경로]` 또는 `Setup/Packaging/Package.ps1`을 실행하면 `<ProjectRoot>/Build/Package/<ProjectName>/`에 실행 파일, `EngineResources`, 프로젝트 `Content`/`Config`가 패키징됩니다.

저장소 루트에서 실행하는 PowerShell 예시입니다. `MSBuild.exe` 명령은 Visual Studio 개발자 PowerShell에서 사용할 수 있습니다.

```powershell
.\SlnGenerator.bat --no-pause
MSBuild.exe .\Kurisu.slnx -t:KurisuEditor -p:Configuration=Release -p:Platform=x64 -m
.\Build\Bin\Release-windows-x86_64\KurisuEditor.exe
```

에디터 디버깅 작업 디렉터리는 저장소 루트로 설정되어 있습니다. 독립 실행형 게임은 에디터의 패키징 기능이나 `Package.bat`으로 선택한 프로젝트에 빌드합니다. 다음은 기본 프로젝트를 패키징하고 실행하는 예시입니다.

```powershell
.\Setup\Packaging\Package.bat Release ".\DefaultProject\DefaultProject.kproject"
.\DefaultProject\Build\Package\DefaultProject\KurisuGame.exe
```

### 에디터 배포본

`SlnGenerator.bat`으로 솔루션을 갱신하고 `KurisuEditor`를 **Release / x64**로 빌드하면 `KurisuGame`도 먼저 빌드한 뒤 `Build/Distributions/KurisuEditor/` 배포 폴더를 자동 생성합니다. 폴더 전체를 옮겨 `KurisuEditor.exe`로 실행하면 됩니다. 에디터는 모든 구성에서 `KurisuGame` 다음에 빌드되며, 배포 폴더는 Release에서만 생성됩니다.

배포본에는 에디터 실행 파일, FBX DLL, 해당 도구 버전의 x64 C++ 런타임 DLL, `EngineResources` 및 게임 패키징 스크립트(`Setup/Packaging/Package.ps1`)가 포함됩니다. `EngineResources/Runtime/Windows-x86_64/KurisuGame.exe`는 기존 `KurisuGame`의 Release 빌드 결과이며, 사용자가 만든 콘텐츠와 함께 복사해 게임을 패키징합니다. 소스, 기본 프로젝트 콘텐츠, PDB, 정적 라이브러리, 중간 빌드 파일과 개인 설정은 포함하지 않습니다. 프로젝트는 새로 생성하거나 별도로 보관한 `.kproject`를 열면 됩니다.

원본 프로젝트에서 게임 패키징을 실행하면 `KurisuGame`을 엔진 `Build/Bin`에 증분 빌드한 뒤 그 실행 파일을 사용합니다. 실행 파일은 엔진 소스만으로 만들어지므로 모든 프로젝트가 같은 빌드를 공유합니다. 소스 없는 배포 에디터는 같은 `Package.ps1`을 빌드 없이 실행해 함께 제공되는 실행 템플릿으로 `<ProjectRoot>/Build/Package/<ProjectName>/KurisuGame.exe`와 콘텐츠를 생성하므로 Visual Studio나 엔진 소스가 필요하지 않습니다. 두 경우 모두 같은 스크립트가 복사하므로 패키지 구성은 같습니다.

### 게임 패키징 옵션

독립 실행형 게임은 커서를 자동으로 숨기거나 `Esc` 키로 종료하지 않습니다. 입력에 따른 게임 동작은 게임 로직에서 정합니다. 에디터의 PIE는 기존처럼 `Esc`로 재생을 중지합니다.

```powershell
.\Setup\Packaging\Package.bat Shipping ".\DefaultProject\DefaultProject.kproject"
# 이미 빌드된 실행 파일로 패키징할 때
.\Setup\Packaging\Package.ps1 -Configuration Release -Project ".\DefaultProject\DefaultProject.kproject" -SkipBuild
```

- 기본 구성은 `Release`이며, 프로젝트 경로를 생략하면 저장소 루트의 `.kproject`를 찾고, 없으면 `DefaultProject/DefaultProject.kproject`를 사용합니다.
- 기본 동작은 엔진 `Build/Bin/<Configuration>-windows-x86_64/`에 `KurisuGame`을 증분 빌드한 뒤 패키징입니다. 게임 프로젝트 폴더에는 패키지 출력(`Build/Package`) 외의 빌드 파일을 만들지 않습니다. `-SkipBuild`는 엔진 폴더에 해당 구성의 실행 파일이 이미 있을 때 사용합니다.
- 패키지에는 실행에 필요한 x64 C++ 런타임 DLL이 함께 들어가므로 Visual C++ 재배포 패키지가 없는 PC에서도 실행됩니다.
- 패키지에는 `.kproject`도 포함됩니다. `Config/editor.ini`, `Config/imgui.ini` 및 재생성 가능한 `*.obj.bin`은 제외하고, FBX·애니메이션의 `.bin` 에셋은 포함합니다.
- 같은 프로젝트의 기존 패키지 출력 폴더는 패키징할 때 교체됩니다.

---

## 프로젝트 썸네일

에디터를 실행하면 현재 Windows 사용자의 `.kproject` 탐색기 아이콘을 `KurisuBackground`로 자동 등록합니다. 새로 만든 프로젝트와 기존 프로젝트 모두에 적용되며, 아이콘은 에디터 실행 파일에 포함되어 배포본에서도 동작합니다. 연결 프로그램은 변경하지 않습니다.

- 새 프로젝트의 `Config`에는 `DefaultGame.ini`와 `EngineResources/Config`에서 복사한 기본 `editor.ini`, `imgui.ini`가 생성됩니다. 새 프로젝트의 렌더 설정과 창 배치는 이 템플릿에서 관리합니다.
- 대표 씬은 `Config/DefaultGame.ini`의 `[Game] GameDefaultMap`으로 지정합니다. 기본값은 `Content/Scenes/Main.scene`입니다.
- 프로젝트를 열면 대표 씬을 불러옵니다. 썸네일이 없으면 최초 화면에서 자동 생성하므로, 새 프로젝트에서 저장을 누르지 않고 종료해도 기본 씬의 썸네일이 남습니다.
- 대표 씬을 저장하면 현재 활성 뷰포트의 시점으로 `Saved/ProjectThumbnail.png`를 자동 갱신합니다. 기즈모, 그리드, 선택 외곽선은 제외합니다.
- 다른 씬을 저장하거나 PIE 중일 때는 갱신하지 않습니다. 다음에 프로젝트 선택 창을 열면 저장된 썸네일이 표시되며, 이미지가 없거나 읽을 수 없으면 엔진 로고를 표시합니다.

## 콘텐츠 드로어

- 하단 바의 `Content Drawer` 버튼 또는 `Ctrl + Space`로 열고 닫습니다. 별도 패널로 열려 있으면 단축키로 해당 패널에 포커스를 이동합니다.
- 폴더 트리와 경로 탐색, 뒤로/앞으로 이동으로 프로젝트 콘텐츠를 탐색합니다. 상단 `Import` 메뉴에서 정적 메시 또는 스켈레탈 메시 FBX를 임포트할 수 있습니다.
- 드로어 상단 경계를 드래그해 높이를 조절합니다. 하단 바에서 `Output Log`도 열 수 있습니다.
- 파일·폴더 삭제는 확인 창에서 확정합니다. 폴더 삭제 시 내부 콘텐츠도 디스크에서 삭제되며, 이 작업은 실행 취소할 수 없습니다.

---

## 에디터 주요 단축키

### 파일 및 플레이

- `Ctrl + N`: 새 씬
- `Ctrl + O`: 씬 열기
- `Ctrl + S` / `Ctrl + Alt + S`: 현재 씬 저장 / 다른 이름으로 저장
- `Alt + P`: Play (PIE)
- `Alt + S`: Simulate (SIE)
- `F8`: Eject / Possess 전환
- `Pause`: 일시정지 / 재개
- `Esc`: 플레이 중지

### 선택 및 편집

- **뷰포트 선택**: 좌클릭 단일 선택 / `Ctrl + 클릭` 다중 선택 토글
- **아웃라이너 선택**: 클릭 단일 선택 / `Ctrl + 클릭` 개별 토글 / `Shift + 클릭` 범위 선택
- `Ctrl + C` / `Ctrl + V`: 단일 및 다중 선택 액터 복사·붙여넣기 (선택 내부 부모-자식 계층 유지)
- `Ctrl + D`: 선택 액터 복제
- `Delete`: 선택 액터 삭제
- `F2`: 이름 변경
- `Ctrl + Z` / `Ctrl + Y`: 실행 취소 / 다시 실행 (레벨 에디터, 스켈레탈 메시 뷰어, 애니메이션 시퀀스 뷰어)

### 뷰포트 및 기즈모

- **우클릭 + `W A S D` / `Q E`**: 뷰포트 카메라 이동
- `F`: 선택한 액터(단일/다중)에 카메라 포커스
- `Space`: 기즈모 모드 전환 (이동 / 회전 / 크기)
- **`G`**: 기즈모 스냅 이동 켜기/끄기 토글 (상단 툴바 `Snap` 버튼 및 `Grid` 메뉴에서 스냅 크기/활성화 설정 가능, `editor.ini` 저장)

### 패널

- `Ctrl + Space`: 콘텐츠 드로어 열기/닫기 또는 열린 콘텐츠 패널에 포커스 (레벨 에디터 활성 상태, 텍스트 입력 중에는 동작하지 않음)

---

## 최근 주요 변경사항 (이식 참고용)

- **머티리얼 에셋 시스템 (`.mat`)**: JSON `.mat` 에셋 생성/자동 추출(OBJ·FBX), 머티리얼별 `Lit/Unlit`·`BlendMode`·`TwoSided` 렌더러 연동, Material Editor 탭, 콘텐츠 드로어 3D 구 썸네일 (`6968344`)
- **기즈모 스냅 이동**: `G` 키 토글 및 툴바/`Grid` 메뉴 스냅 크기 설정, `editor.ini` 저장 (`b6d1b7c`)
- **PhysX SDK 연동**: PhysX SDK 빌드 및 프로젝트 링크 추가 (`3507c72`)
- **포스트 프로세싱 / 톤매핑**: 포스트 프로세싱 설정 분리, Exposure 슬라이더 추가, ToneMap 셰이더 ACES 적용 (`f6a15c3`, `e26f0da`, `4d88988`)
- **렌더 설정 & ShowFlags 분리**: 렌더 설정값과 ShowFlags 구조 분리 (`620ee3d`)
- **에디터 UX 개선**: 액터 선택 일원화 (`6b642fa`), 에디터 테마 추가 (`f514883`), 프리뷰 월드 바운딩 박스 격리 수정 (`12d1e67`)
- **빌드/솔루션 수정**: Premake 오류 및 프로젝트 필터 깨짐 수정 (`4befa7e`, `6429160`)

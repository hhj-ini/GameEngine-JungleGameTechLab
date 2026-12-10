# 게임테크랩 14주차 — 지형 피킹, 레벨 전환, 리소스 누수 점검

> 크래프톤 정글 게임테크랩 4기 · 14주차 (2026-11-26 ~ 2026-12-03)

**크리스 1.0**은 C++20과 DirectX 11 기반의 자체 3D 게임 엔진 및 에디터입니다.

---

## 황혜진 담당 작업

팀 저장소를 만들어 프로젝트를 올리고, 지형 피킹과 클릭 이동, 레벨 전환과 리소스 누수 점검을 맡았습니다.

1. **지형 피킹** — 높이맵 지형과 레이의 교차점 찾기, 에디터·PIE 피킹
2. **클릭 이동** — 커서 모드에서 클릭한 지형·메시를 내비메시 목적지로
3. **레벨 전환** — 수명 주기 이벤트, 레벨 리소스 핸들러, PlayerStart, 전환 트리거
4. **리소스 누수 점검** — 생존 카운터, 상태 덤프, 통계 창으로 누수 찾기

### 1. 지형 피킹 (12.01)

#### 레이–지형 교차 (`RayIntersectsTerrain`)

```
레이 방향 정규화 (t = 월드 거리)
 ├─ 지형 전체 박스와 슬랩 검사로 탐색 구간 [시작, 끝]을 줄임
 ├─ 반 칸 간격으로 전진하며 "지형 위 → 지형 아래"로 바뀌는 구간을 찾음
 ├─ 그 구간을 이진 탐색 16번으로 좁힘
 └─ 찾은 점의 높이를 지형 표면 높이로 맞춤
```

- 높이맵은 칸마다 높이만 있어서 삼각형을 전부 검사하지 않고, 레이를 따라가며 표면보다 위인지 아래인지만 확인합니다. 칸의 절반 간격으로 걸어서 얇은 봉우리도 놓치지 않게 했습니다.
- **에디터와 PIE**: 마우스 커서 아래 지형을 찾는 헬퍼를 만들고, 에디터와 PIE 모두에서 피킹하게 했습니다. 액터 피킹과 지형 피킹은 거리를 비교해 더 가까운 쪽을 고릅니다.
- **표시**: 피킹한 지형에 외곽선과 디버그 선을 그리고, 에디터에서 더블클릭하면 그 위치로 카메라가 이동합니다.
- 피킹 기준 좌표를 창 좌표가 아닌 뷰포트의 렌더 픽셀 좌표로 바꿔, 뷰포트 크기와 렌더 해상도가 달라도 맞게 했습니다.

### 2. 클릭 이동 (12.01)

- `APlayerController`에 커서 표시 옵션을 만들고, PIE에서 컨트롤러가 커서 모드면 클릭을 에디터가 아닌 게임에 넘기게 했습니다. Tab 키로 클릭 이동을 켜고 끕니다.
- 지형 피킹 결과를 델리게이트로 알리고, 지형과 스태틱 메시를 함께 피킹하는 `PickGround`로 내비메시 목적지를 정하게 했습니다. 바닥이 지형이 아니어도 클릭한 곳으로 이동합니다.

### 3. 레벨 전환 (11.27 – 12.02)

- **수명 주기 이벤트**: 레벨 수명 주기 공용 인터페이스를 만들고, 월드의 `BeginPlay` / `EndPlay`에서 등록된 쪽에 알립니다.
- **레벨 리소스 핸들러**: 지형과 내비메시처럼 레벨마다 만들고 지워야 하는 리소스를 핸들러로 등록해, 레벨이 바뀔 때 정리와 생성을 맡겼습니다.
- **`LoadMap` 순서**: 새 월드를 만들기 전에 이전 월드를 먼저 정리하도록 바꿔, 두 레벨의 리소스가 동시에 메모리에 있지 않게 했습니다.
- **PlayerStart와 전환 트리거**: 캡슐을 가진 PlayerStart 액터를 만들고, `BeginPlay`에서 플레이어를 그 위치에 놓습니다. 레벨 전환 트리거 볼륨이 다음 레벨과 PlayerStart 태그를 넘겨, 도착한 레벨의 원하는 위치에서 시작합니다.

### 4. 리소스 누수 점검 (12.02)

- 지형 GPU 리소스와 내비메시에 생존 개수 카운터를 넣고, 레벨 리소스 상태를 덤프하는 함수와 스냅샷 구조체를 만들었습니다.
- 레벨을 전환할 때 카운터가 다시 0으로 돌아오는지 보는 통계 창과 내비메시 통계를 만들었습니다.
- 디버그용 레벨 전환 기능으로 여러 번 오가며 누수를 확인했습니다.

### 고친 문제

- **레벨을 전환할 때마다 머티리얼 인스턴스가 쌓임**: 메시·빌보드 컴포넌트가 직접 만든 머티리얼 인스턴스(덮어쓰기 머티리얼, 아이콘 인스턴스)를 다른 머티리얼로 바꾸거나 씬을 불러올 때 포인터만 덮어써서, 원래 인스턴스를 잃고 지우지 못했습니다. 컴포넌트가 만든 인스턴스는 바꾸거나 소멸할 때 지우도록 고쳤습니다.
- **지형 런타임 컴포넌트가 씬 파일에 저장됨**: 실행 중에만 만드는 컴포넌트라 직렬화에서 뺐습니다.
- **이벤트를 보내는 도중 목록이 바뀜**: 이벤트를 받는 쪽이 처리 중에 자신을 등록하거나 해제할 수 있어서, 목록의 복사본을 순회하며 보내게 했습니다.
- 커서 모드 입력을 막는 위치, 레벨 전환 트리거의 `Super` 호출, 기즈모 오류를 고쳤습니다.

### 그 밖의 작업

- 팀 저장소를 만들어 프로젝트를 올리고, FBX SDK가 `.gitignore`에 걸려 솔루션 생성기가 실패하던 문제를 고쳤습니다.
- 시연용 데모 씬을 만들고 캐릭터 이동을 다듬었습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `Source/Runtime/Terrain/TerrainPicking.h`, `.cpp` | 레이–지형 교차, 커서 아래 지형 피킹 |
| `Source/Runtime/Terrain/TerrainData.h`, `.cpp` | 지형 데이터와 높이 조회 |
| `Source/Runtime/Landscape/LandscapePicking.h`, `.cpp` | 지형 액터 피킹 |
| `Source/Editor/Viewports/EditorViewportClient.h`, `.cpp`, `LevelEditorViewport.cpp` | 에디터 지형 피킹, 외곽선, 더블클릭 이동 |
| `Source/Editor/KurisuEd/PlayLevel.cpp`, `Source/Runtime/Engine/GameViewportClient.cpp` | PIE 피킹, 커서 모드 클릭 전달 |
| `Source/Runtime/GameFramework/MyPlayerController.h`, `.cpp` | 커서 표시, 클릭 이동, Tab 토글 |
| `Source/Runtime/Collision/GroundPicking.h`, `.cpp` | 지형·스태틱 메시 공용 `PickGround` |
| `Source/Runtime/Engine/LevelLifecycle.h`, `.cpp` | 수명 주기 인터페이스 |
| `Source/Runtime/Engine/LevelResourceHandlers.cpp` | 지형·내비메시 레벨 핸들러 |
| `Source/Runtime/Engine/Engine.cpp`, `World.h`, `World.cpp` | `LoadMap`에서 이전 월드 먼저 정리, 수명 주기 알림 |
| `Source/Runtime/GameFramework/PlayerStart.h`, `.cpp`, `LevelTransitionVolume.h`, `.cpp` | PlayerStart, 레벨 전환 트리거 |
| `Source/Runtime/Engine/LevelResourceStats.h`, `.cpp`, `Source/Runtime/NavigationSystem/NavMeshDebugStats.h` | 레벨 리소스·내비메시 통계 |
| `Source/Runtime/NavigationSystem/RecastDebugRenderer.h`, `.cpp` | 내비메시 디버그 렌더링과 통계 |
| `Source/Runtime/Landscape/LandscapeRender.h`, `.cpp`, `LandscapeSharedBuffers.h`, `.cpp` | 지형 GPU 리소스 생존 카운터 |
| `Source/Runtime/Components/MeshComponent.h`, `.cpp`, `BillboardComponent.h`, `.cpp` | 머티리얼 인스턴스 누수 수정 |

### 작업 순서 (11.26 – 12.02)

| 날짜 | 작업 |
| --- | --- |
| 11.26 | 팀 저장소 생성과 프로젝트 업로드, FBX SDK 솔루션 생성기 오류 수정 |
| 11.27 | 수명 주기 공용 인터페이스 |
| 11.30 | 순회 복사본으로 Broadcast, 월드 BeginPlay·EndPlay 수명 주기 알림 |
| 12.01 | 레이–지형 교차, 커서 아래 지형 피킹, 에디터·PIE 피킹, 외곽선과 디버그 선, 더블클릭 이동, 렌더 픽셀 좌표 기준 피킹, 커서 모드와 클릭 이동, `PickGround` |
| 12.02 | 생존 카운터와 상태 덤프, 디버그용 레벨 전환, 레벨 리소스 핸들러, `LoadMap` 정리 순서, PlayerStart와 전환 트리거, 누수 통계 창과 누수 수정, 데모 씬 |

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

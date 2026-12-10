# 게임테크랩 3주차 — MSDF 한글 텍스트 렌더링, DDS 텍스처

> 크래프톤 정글 게임테크랩 4기 · 3주차 (2026-09-10 ~ 2026-09-17)

원본 저장소: [Kimyoungkyun-jg/week3_team9](https://github.com/Kimyoungkyun-jg/week3_team9) · `main`

## 황혜진 담당 작업

월드에 한글 텍스트를 띄우는 텍스트 렌더링과 DDS 텍스처 로드를 맡았습니다.

1. **텍스트 렌더링 구조** — 폰트, 텍스트 컴포넌트, 텍스트 액터와 텍스트 전용 파이프라인
2. **MSDF 한글 폰트** — JSON 글리프 정보를 읽어 한글 메시를 만들고, MSDF 셰이더로 선명하게 그리기
3. **DDS 텍스처** — DirectXTK로 DDS를 읽고, 빌드 전에 PNG를 DDS로 자동 변환

### 1. 텍스트 렌더링 구조 (09.11 – 09.12)

텍스트 한 줄을 글자마다 사각형(쿼드) 두 개의 삼각형으로 만들어 그리는 구조를 만들었습니다.

#### 텍스트가 그려지는 흐름

```
ATextRenderActor
 └─ UTextComponent (빌보드 컴포넌트를 상속)
     ├─ Register: 폰트(JSON) 로드, 텍스트 머티리얼 지정
     └─ RebuildTextMesh
         ├─ 글자마다 FFont::GetCharInfo → 아틀라스 UV, 글리프 크기, 다음 글자까지 거리(advance)
         ├─ 쿼드 정점 4개 + 인덱스 6개를 쌓음 (공백은 위치만 앞으로 이동)
         └─ 처음이면 동적 메시 생성, 이후에는 기존 버퍼만 갱신
```

#### 구현 내용

- **`FFont`**: 글자 코드(`char32_t`)를 키로 글리프 정보(`FCharacterInfo`)를 들고 있습니다. 처음에는 16×16 격자의 ASCII 비트맵 폰트용으로 UV를 계산했고, 이후 MSDF 폰트 JSON을 읽도록 확장했습니다. 없는 글자는 `?` 글리프로 대신합니다.
- **`UTextComponent`**: 빌보드 컴포넌트를 상속해 항상 카메라를 보게 했습니다. `SetText`로 글자가 바뀌면 메시를 다시 만들고, 텍스트는 씬 파일에 직렬화합니다.
- **`ATextRenderActor`**: 텍스트 컴포넌트를 루트로 가진 액터로, 에디터에서 바로 배치할 수 있습니다.
- **텍스트 머티리얼과 파이프라인**: 텍스트 전용 머티리얼 생성 함수와 텍스트용 픽셀 셰이더(`TextPS.hlsl`)를 추가했습니다.
- **동적 버텍스 버퍼 (`CreateDynamicMesh`)**: 글자가 바뀔 때마다 버퍼를 새로 만들지 않도록, 버텍스 버퍼를 `DYNAMIC` + `CPU_ACCESS_WRITE`로 만들어 내용만 덮어쓰게 했습니다.
- **`RenderResourceLibrary` 정리**: 메시와 머티리얼을 이름으로 등록하고 찾는 테이블 구조로 리팩토링했습니다.

### 2. MSDF 한글 폰트 (09.13 – 09.14)

한글은 글자 수가 많아 고정 격자 비트맵으로는 다루기 어려워서, msdf-atlas-gen으로 만든 MSDF 아틀라스와 글리프 정보 JSON을 쓰는 방식으로 바꿨습니다.

- **JSON 역직렬화 (`FFont::Deserialize`)**: 아틀라스 크기와 글리프마다의 `unicode`, `advance`, `planeBounds`(글자 사각형), `atlasBounds`(아틀라스 안 위치)를 읽습니다. 아틀라스 픽셀 좌표는 아틀라스 크기로 나눠 0~1 UV로 바꿔 둡니다.
- **한글 메시 생성**: 글자마다 `planeBounds`로 쿼드 크기와 위치를 정하고, 앞 글자들의 `advance`를 더해 가로로 이어 붙입니다. 글자마다 폭이 다른 가변폭 폰트도 그대로 맞습니다.
- **MSDF 셰이더 (`MsdfTextPS.hlsl`)**
  - 텍스처의 RGB 세 채널 중앙값(median)으로 글자 경계까지의 거리를 복원합니다.
  - `fwidth`로 거리를 화면 픽셀 단위로 바꿔, 확대하거나 축소해도 경계가 1픽셀 폭으로 부드럽게 보이게 했습니다.
  - 경계 밖은 `clip`으로 버립니다.
- **버그 수정과 편의**
  - 공백 글자에도 쿼드를 만들면서 인덱스가 어긋나던 띄어쓰기 오류를 고쳤습니다. 공백은 위치만 앞으로 옮기고, 인덱스 오프셋에서 공백 수를 뺍니다.
  - ImGui 속성 창에서 텍스트를 한글로 바꿀 수 있게 했습니다.

### 3. DDS 텍스처 (09.11, 09.15)

- DirectXTK를 서브모듈로 추가하고, `CreateDDSTextureFromFile`로 DDS 텍스처와 SRV를 만드는 `FRenderer::CreateTexture`를 추가했습니다.
- 빌드 전 이벤트로 `ConvertTextures.bat`를 실행해, `Resources/Textures`와 `Resources/Edit`의 PNG를 `texconv`로 BC1 압축 DDS(밉맵 포함)로 바꾸게 했습니다. 배치 파일 경로 오류를 고치고 빌드 후 이벤트 경로도 추가했습니다.

### 작업한 파일

| 파일 | 내용 |
| --- | --- |
| `Source/Runtime/Rendering/FFont.h`, `FFont.cpp` | 폰트 글리프 정보, MSDF JSON 역직렬화 |
| `Source/Runtime/CoreUObject/UTextComponent.h`, `.cpp` | 텍스트 컴포넌트, 텍스트 메시 생성 |
| `Source/Runtime/Actors/ATextRenderActor.h`, `.cpp` | 텍스트 액터 |
| `Source/Runtime/Rendering/FRenderResourceLibrary.h`, `.cpp` | 리소스 테이블 리팩토링, 텍스트 메시·머티리얼 등록, DDS 텍스처 로드 |
| `Source/Runtime/Rendering/FRenderer.h`, `.cpp` | 동적 메시 생성, DDS 텍스처 생성 |
| `Shader/TextPS.hlsl`, `Shader/MsdfTextPS.hlsl` | 텍스트·MSDF 픽셀 셰이더 |
| `Source/Editor/UI/Imgui/FImguiPropertyWindow.cpp` | 한글 텍스트 편집 |
| `ConvertTextures.bat` | PNG → DDS 변환 배치 파일 |

### 작업 순서 (09.11 – 09.15)

| 날짜 | 작업 |
| --- | --- |
| 09.11 | DirectXTK 서브모듈 추가, `RenderResourceLibrary` 리팩토링, `FFont` 구조 |
| 09.12 | `TextComponent`, 텍스트 메시와 머티리얼 생성, 텍스트 전용 파이프라인과 픽셀 셰이더, 동적 버텍스 버퍼 |
| 09.13 | JSON 한글 역직렬화, 한글 메시 생성, MSDF 폰트 셰이더 |
| 09.14 | 띄어쓰기 오류 수정, `ATextRenderActor`, ImGui 한글 편집 |
| 09.15 | PNG → DDS 빌드 전 이벤트, DDS 텍스처 로드, 배치 파일 경로 수정 |

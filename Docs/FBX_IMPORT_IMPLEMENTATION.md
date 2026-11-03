# FBX 임포터 사용과 연결

## 빌드

원본 FBX 해석에는 Autodesk FBX SDK가 필요하다. 저장소 루트의 **SlnGenerator.bat만 실행하면 된다.**
SDK가 없으면 Autodesk 공식 서버에서 2020.2 VS2017 배포 파일을 다운로드하고,
SHA256을 검증한 뒤 설치 창 없이 필요한 헤더·Windows x64 MD 라이브러리를 준비한다.
이후 기존 vcpkg 의존성 설치와 Visual Studio 프로젝트 생성이 진행된다.

- SDK 위치: `Source/ThirdParty/FBX/2020.2/`
- 다운로드 캐시: `Intermediate/Dependencies/`
- SDK와 캐시는 Git에서 제외한다. 환경 변수나 별도 언리얼 설치가 필요하지 않다.
- 정상 SDK가 이미 있으면 다운로드/설치를 생략한다.
- 다운로드·검증·설치가 실패하면 프로젝트 생성을 중단하고 오류를 표시한다.
- 잘못된 기존 SDK 폴더는 자동 삭제하지 않는다. 안내된 폴더를 확인 후 옮기고 다시 실행한다.

준비 스크립트는 `Setup/SetupFbxSdk.ps1`이며 배포 주소·버전·검증용 해시를 고정한다.
CI에서는 `CI=1`을 지정하면 bat 마지막의 키 입력 대기를 생략한다.

자동 준비 경로도 검증했다. SDK가 없는 상태에서 bat만 실행하여 공식 배포 파일 다운로드·검증·배치를 완료했고,
재실행 시 다운로드 생략과 잘못된 외부 SDK 경로에서의 생성 중단을 확인했다.
프로젝트 내부에 받은 SDK로 Debug 에디터 빌드와 FBX 통합 테스트도 통과했다.

외부 SDK를 직접 지정하려는 경우 기존 방식도 사용할 수 있다.

```powershell
$env:FBX_SDK_ROOT = 'SDK가 있는 폴더'
./Setup/premake5.exe --file=Setup/premake5.lua vs2026
```

위 폴더에는 `include/fbxsdk.h`와 `lib/vs2017/x64/{debug,release}`의
`libfbxsdk-md.lib`, `libxml2-md.lib`, `zlib-md.lib`가 있어야 한다.
SDK 없이 솔루션을 생성해도 바이너리 애셋 로더를 빌드할 수 있다.
Executable 구성에서는 SDK를 연결하지 않는다.

## 사용

1. 소스 FBX와 외부 텍스처를 `Assets` 안에 둔다. 다른 `Assets` 하위 폴더의 텍스처 참조도 허용한다.
2. 상단 `File > Import FBX...`를 열고 팝업의 `Browse...`에서 FBX를 선택한 뒤 Bake/Combine을 정한다.
3. `Import`를 누른다. 성공하면 팝업이 닫히고 출력은 소스 FBX 옆에 생성된다. 실패하면 팝업에서 오류를 확인하고 다시 시도할 수 있다.
   임포트 전에는 우상단 X 또는 `Cancel`로 팝업을 닫을 수 있다. 경고는 Output Log에 기록한다.
4. 스태틱 메시 출력은 기존 메시 선택 목록에서 선택한다. 스켈레탈 출력은 런타임 담당의 컴포넌트에 연결한다.

시작 시 FBX를 파싱하지 않는다. `.fbxbin`을 읽고 참조 파일을 재귀적으로 로딩한다.
한 파일은 한 애셋이며 파일 경로가 기존 AssetManager의 검색 키다.

| 접두사 | 애셋 | 저장 내용 |
| --- | --- | --- |
| SM | UStaticMesh | LOD 기하, 섹션, 머티리얼 참조, 스태틱 LOD 생성용 원본 이음매 정보 |
| SK | USkeletalMesh | LOD 기하·별도 본 영향 배열, 머티리얼·Skeleton 참조, 메시 RefSkeleton |
| SKEL | USkeleton | 공유 기준 본 계층·로컬 자세 |
| M | UMaterial | 셰이딩 모델·색상·광택 값, 텍스처 참조 |
| T | UTexture2D | 이미지 속성·최상위 밉 픽셀/압축 블록 |

출력 이름은 `접두사_소스파일명_출력이름.fbxbin`이며 이름 충돌에는 출처 기반 해시를 붙인다.
재임포트 시 출처가 같은 파일은 같은 키로 교체한다. 이전 출력 중 더는 생성되지 않는 파일은 남긴다.

## 코드 역할

- `Source/Runtime/Asset/FbxImporter/FbxImporter.*`: SDK Parse와 Cook. 분류·그룹·좌표·Combine·본 영향 정리.
- `FbxAssetBake.*`: 타입·버전 헤더와 CPU 데이터 직렬화. 현재 페이로드 버전은 1이다.
- `FbxAssetLoader.*`: 바이너리 참조 해석, 런타임 객체·GPU 리소스 생성, 파일 교체와 검색표 공개.
- `FbxPath.*`: UTF-8 경로, Assets 경계 검사, 파일명 생성 보조.
- `Source/Runtime/Animation/ReferenceSkeleton.*`, `Skeleton.h`: 부모 우선 본 정보·로컬 기준 자세와 공유 Skeleton.
- `Source/Runtime/Render/SkeletalMesh.*`: 기준 메시·본 영향·Skeleton 연결·inverse bind 캐시.
- `Source/Editor/EditorUI/EditorUI.*`: File 메뉴와 명시적 임포트 옵션 팝업.

OBJ 임포터/OBJ Bake에는 의존하지 않는다. 기존 엔진 자료형과 리소스 생성 API를 사용한다.
스태틱 메시 빌드는 기존과 같은 탄젠트 계산 → 섹션 내 삼각형 정렬 → 버퍼/BVH → 렌더 상태 구성을 따른다.
스켈레탈 메시도 각 LOD의 삼각형 정렬 후 기존 BuildTriangleBVH를 호출해 기준 기하의 BVH를 만든다.
기준 기하 수정 시 재생성해야 하며, 컴포넌트별 스키닝으로 변형된 형상의 검사는 별도 런타임 처리 대상이다.
현재 정점 버퍼 형식은 바뀌지 않는다.

## 런타임 담당 연결점

`USkeletalMesh::MeshData`, `SkinWeights`가 LOD0이고 `AdditionalLODs`가 이후 단계다.
`GetMeshData(LOD)`, `GetSkinWeights(LOD)`로 같은 LOD를 조회한다.
정점 i의 본 인덱스/가중치는 `InfluenceBones[i]` / `InfluenceWeights[i]`다.
본 번호는 메시 자신의 RefSkeleton 인덱스이며 섹션 BoneMap은 없다.
인덱스는 uint16 4개(8바이트), 가중치는 별도의 float 4개다.

`RefSkeleton.RefBonePose`는 부모 상대 로컬 변환이다. `GetModelSpaceMatrices`는 로컬 × 부모 누적 순서로
모델 기준 행렬을 만든다. `RefBasesInvMatrix`는 그 역행렬이며 로딩 시 재생성한다.
현재 포즈의 모델 행렬과 곱해 CPU 스키닝에 사용한다.
포즈 평가·프레임별 변형·스켈레탈 GPU 버퍼/프록시/ShowFlag는 이 변경에 포함하지 않는다.
자동 스켈레탈 LOD 생성기도 추가하지 않는다.

애니메이션 확장은 SDK 장면을 읽은 직후의 주석 위치와 Skeleton 애셋을 기준으로 연결할 수 있다.

## 교체와 오류

Cook → 임시 바이너리 쓰기/재검사 → 새 객체/리소스 생성 → 검색표 준비 → 파일 교체 → 검색표 교체 순서다.
파일 교체 도중 실패하면 이전 파일을 복원한다. 복원 자체를 OS가 거부하면 복구용 백업 폴더를 남기고 경로를 오류에 표시한다.
백업 폴더는 `.fbx-import-*` 이름이며 정상 종료/일반 실패 시 제거된다.
전원 종료까지 포함한 파일 시스템 트랜잭션은 아니다.

새 객체 등록 후 이전 객체는 retired 상태로 남는다. 기존 컴포넌트의 직접 참조와 이전 의존 객체는 유지하고,
새 검색과 에디터 선택 목록에서는 신버전을 사용한다. 이 메모리는 엔진 종료까지 유지된다.
컴포넌트의 머티리얼 편집은 기존처럼 메모리 복제본과 씬 인라인 저장을 사용한다.

헤더 버전 불일치는 로딩 오류다. 원본 FBX를 자동 파싱하지 않으며 에디터에서 다시 임포트한다.
공통 출처 필드(SourcePath/SourceObject)는 페이로드 버전과 별도로 같은 위치를 유지해야 한다.
FVertex 레이아웃이나 직렬화 필드를 바꾸면 페이로드 버전을 올린다.

## 현재 표현 범위

기존 정책 문서 `FBX_IMPORT_POLICY.md`를 따른다. 다음은 구현에서 사용하는 보완/제한이다.

- DQ/Blend는 경고하고 Linear 본·가중치로 읽는다. Additive도 현재 정규화 Linear로 근사하고 경고한다.
- FBX의 평가 행렬을 엔진 FTransform의 TRS로 표현하면서 차이가 생기면 경고한다. 별도의 shear 표현을 추가하지 않았다.
- 유효 BindPose 항목을 노드별로 찾아 우선하고 Cluster, 평가된 0시점 변환으로 보완한다.
  서로 다른 바인드 행렬은 경고한다. 임의의 DCC 리그를 동일하게 재현하는 변환기는 아니다.
- 소스 LOD0~3을 유지한다. Combine 시 없는 단계의 조각을 반복하지 않는다.
- 거리 LOD는 60도 기준의 화면 크기 휴리스틱으로 바꾼다. 카메라가 달라지면 소스 DCC의 전환과 정확히 일치하지 않는다.
- UV0만 사용한다. 텍스처의 다른 UV Set과 UV 변환은 경고하며 변환 없이 가져온다.
- 이미지 디코딩은 기존 ImageLoader 범위다. DDS는 기존 로더처럼 최상위 밉만 보존한다.
- 숨김/충돌 메시를 제외한다. 특수 애니메이션·모프·레이어드 머티리얼·물리 애셋은 변환하지 않는다.

## 자동 검증

```powershell
./Setup/premake5.exe --file=Setup/premake5.lua --fbx-tests vs2026
# 생성된 FbxImporterTests 프로젝트를 Debug 구성으로 빌드
./Build/Bin/Debug-windows-x86_64/FbxImporterTests.exe
```

저장소 루트에서 실행한다. SDK로 작은 FBX 장면을 생성하므로 외부 모델 다운로드가 필요 없다.
테스트는 `Assets/.fbx-test-fixtures`를 새로 만들며 이미 존재하면 덮어쓰지 않는다.
실패 시 내용을 조사할 수 있게 남긴다. 정상 종료 시 이번 테스트 폴더만 정리한다.
GPU 객체 검증에는 기존 D3D11 렌더 장치를 사용한다.

2026-11-03 검증: Debug 에디터/통합 테스트 빌드와 SDK 없는 Executable 빌드 통과.
합성 FBX의 Bake/Combine, 계층·본 영향, LOD, 외부/내장/한글 경로 텍스처,
바이너리 버전·잘림, 재임포트 retired 처리, 파일 잠금 중 교체 롤백, 바이너리 의존 로딩 검증 통과.
에디터에서 실제 모델을 배치해 보는 시각 검증은 수행하지 않았다.

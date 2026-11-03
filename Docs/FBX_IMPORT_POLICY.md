# FBX 임포트 정책

갱신일: 2026-11-02.

이 문서는 구현할 동작과 책임을 설명한다. 기능 구현 완료를 뜻하지 않는다.
사용자 선택, 기존 엔진에서 유지할 구조, 언리얼을 따라 해석할 범위, 구현 시 정할 세부사항을 구분한다.

## 1. 설계의 기준

### 기존과 같은 형태로 이해할 수 있게 만든다

기존 정책과 구조를 활용하는 목적은 기존 OBJ 코드를 읽은 사람이 FBX 코드의 동작도 같은 방식으로 이해할 수 있게 하는 것이다.

- 책임의 위치, 처리 단계, 데이터의 의미, 함수·멤버의 명명 관례를 기존과 맞춘다.
- 같은 역할의 코드가 FBX 쪽에 중복되어도 괜찮다. 코드 공유율을 높이는 것이 목표가 아니다.
- FBX 파싱·Cook·바이너리 입출력·애셋 생성은 FBX 전용 코드에 둔다.
- FObjImporter, FStaticMeshBake, LoadObjStaticMesh 또는 OBJ용 애셋 생성 경로를 호출하여 구현하지 않는다.
- 두 로더를 묶기 위해 새 공용 로더·팩토리를 만들거나 기존 OBJ 경로를 리팩터링하지 않는다.
- FVertex, FStaticMeshData, UMaterial, UTexture2D, 수학·렌더링·직렬화 등의 기존 엔진 자료형과 기본 API는 기존 용법대로 사용한다.
- AssetManager와 에디터에는 FBX 경로를 연결하고 명시한 기능을 제공하는 데 필요한 변경을 한다.

### 원본 해석은 언리얼을 기준으로 한다

FBX를 엔진 데이터로 해석하는 알고리즘은 로컬 UnrealEngineForked의 Interchange/FBX 구현을 확인하여 따른다.

대상에는 노드·어트리뷰트 분류, 본과 리그 루트 판정, 스켈레탈 계층의 메시 처리, 바인드 정보 선택, LODGroup 해석, 출력 메시 묶음과 본 대응 등이 포함된다.

- 실제 코드의 처리 흐름과 예외를 구현 시 추적한다.
- 대화 중 이해를 위해 설명한 개별 동작을 독립적인 우리 엔진 규칙으로 고정하지 않는다.
- 이 문서의 요약으로 언리얼 코드 확인을 대신하지 않는다.
- 우리 엔진의 데이터 표현과 사용자가 정한 차이는 별도로 적용한다.
- 언리얼과 다르게 처리해야 한다면 이유와 범위를 구현 근거로 남긴다.

## 2. 구현 범위와 책임

### 지원 범위

- StaticMesh와 SkeletalMesh.
- 소스 LOD, 섹션과 머티리얼 슬롯.
- USkeleton, 머티리얼 프로퍼티, BaseColor/Diffuse·Normal 텍스처.
- 엔진용 바이너리 저장과 로딩.
- 에디터에서 실행하는 FBX 임포트.

현재 범위 밖:

- 애니메이션 임포트. 후속 구현 경로만 주석으로 준비한다.
- 스켈레탈 LOD 자동 생성.
- 리타기팅, VirtualBone, Curve 메타데이터, LinkupCache 전체.
- 충돌 형상·PhysicsAsset·모프 타깃·카메라·라이트·씬 배치 복원.

### 처리 단계

| 단계 | 책임 |
| --- | --- |
| Parse | SDK로 FBX 장면과 필요한 연결·데이터를 읽음 |
| Cook | 메시 분류·출력 묶음·좌표 변환·Combine을 수행하고 엔진 데이터 구성 |
| Bake / ReadBaked | FBX 전용 코드에서 타입별 바이너리 읽기·쓰기 |
| 애셋 생성 | FBX 애셋 로더에서 기준 데이터로 엔진 객체를 구성하고 기존 리소스 생성 절차에 연결 |
| 등록·조회 | 기존 AssetManager의 경로 키와 객체 포인터 사용 |
| 스켈레탈 렌더 구현 | 런타임 담당에서 렌더 데이터·프록시·스키닝 결과의 렌더 연결 구현 |
| 프레임 처리 | 런타임에서 포즈 평가·CPU 스키닝·가시성·렌더링 수행 |

Combine은 FBX 로더 내부의 Cook 책임이다.
정점·인덱스 결합, 섹션·슬롯 재매핑, 골격·영향 데이터 대응을 여기서 처리한다.
런타임 메시 애셋이나 다른 로더로 임포트 Combine의 책임을 옮기지 않는다.

스켈레탈 렌더 데이터와 렌더 연결 구현, CPU 스키닝 실행, SkeletalMesh ShowFlag,
컴포넌트 가시성은 런타임 담당이다. 이 문서가 렌더 구현을 임포터 담당에게 부과하지 않는다.
임포터 담당은 필요한 애셋과 기준 데이터를 구성하며 USkeletalMesh·USkeleton의 뼈대를 구체화한다.
세부 멤버·함수의 선행 합의가 완성되어야 코딩할 수 있다는 전제를 두지 않는다.
기존과 같은 형태로 구현을 진행하고, 실제 사용·연결 지점에서 런타임 쪽과 구조를 맞추어 통합한다.

## 3. 임포트와 자동 로딩

### 에디터 임포트

```text
에디터 설정에서 FBX와 옵션 선택
→ Parse / Cook
→ 새 출력 데이터·임시 바이너리·객체 준비 및 검증
→ 전체 성공 시 출력 파일 반영
→ 새 애셋 활성 등록과 대체된 구버전 retire
```

- 명시적으로 실행할 때마다 원본을 다시 읽어 새 결과를 만든다.
- 사용한 옵션과 소스 식별 정보는 간단한 파일 정보나 최소 메타데이터로 보존한다.
- 자동 변경 감지·증분 Cook·전역 임포트 DB는 만들지 않는다.

### 엔진 시작

```text
Assets 스캔
→ FBX 원본은 건너뜀
→ .fbxbin 읽기
→ 필요한 참조 애셋과 런타임 리소스 생성
→ 등록
```

- 바이너리 로딩은 FBX 원본에 의존하지 않는다.
- 바이너리가 없거나 형식·버전이 맞지 않아도 FBX를 자동 임포트하지 않는다.
- 파일 스캔 순서와 무관하게 참조가 연결되어야 한다.
- 기존의 조회 후 없으면 로딩하는 방식이나 단순 타입별 로딩 순서로 처리한다.
- 동일 키를 중복 생성하지 않는다.
- 참조 누락·타입 불일치·순환은 진단한다. 선택 데이터가 원래 없는 경우와 로딩 실패를 구별한다.
- 별도 범용 의존성 그래프·패키지 관리 계층을 전제로 하지 않는다.
- 기존 OBJ의 자동 로딩·Cook 경로는 유지한다.

### 경로 제한

- FBX는 현재 자동 로더가 스캔하는 범위 안에 있어야 한다. 현재는 Assets와 그 하위 폴더다.
- 범위 밖이면 임포트를 거부한다.
- 외부 파일을 자동 복사하거나 별도 출력 위치로 우회하지 않는다.
- 바이너리는 기본적으로 FBX와 같은 폴더에 저장한다.
- 정규화한 실제 경로와 디렉터리 경계로 판정한다.
- AssetsOther 같은 단순 접두사 일치나 정션·심볼릭 링크를 통한 범위 이탈을 허용하지 않는다.

## 4. 바이너리와 식별

### 파일 단위와 버전

- 확장자는 .fbxbin이다.
- 파일 하나는 애셋 하나다. 한 FBX에서 여러 파일이 생성될 수 있다.
- 기존 .bin과 비슷하게 명시적인 헤더와 타입별 데이터로 구성한다.
- 헤더에 Magic, Version, AssetType을 둔다.
- 직렬화 형식 변경 시 버전을 수동으로 올린다.
- 현재 형식·버전과 일치하지 않으면 로딩하지 않는다.
- 구버전 마이그레이션과 자동 FBX 재임포트는 하지 않는다.
- UObject 포인터·GPU 버퍼·SRV는 저장하지 않고 데이터에서 재생성한다.

| 애셋 | 파일에 저장할 자체 데이터 | 참조 |
| --- | --- | --- |
| StaticMesh | LOD별 기하, 섹션·슬롯, 바운드, 전환 기준 | 슬롯별 Material |
| SkeletalMesh | 메시 데이터, 자신의 RefSkeleton, 별도 본 인덱스·웨이트 배열 | USkeleton, 슬롯별 Material |
| Skeleton | 공유 본 이름·부모 계층·기준 로컬 포즈 | 현재 필수 참조 없음 |
| Material | ShadingModel·색상·수치 등의 프로퍼티 | Texture2D |
| Texture2D | 크기·포맷·밉 정보와 이미지 바이너리 | 현재 필수 참조 없음 |

- 메시에는 슬롯 이름과 섹션의 슬롯 인덱스를 저장한다.
- 머티리얼 프로퍼티 본체는 Material 파일에 둔다.
- Material 파일에 새로운 부모 Material 참조 체계를 추가하지 않는다.
- 텍스처 바이너리는 기존 로더 범위의 픽셀·압축 데이터와 필요한 레이아웃 정보다.
  밉 저장 범위와 런타임 밉 생성은 기존 텍스처 정책을 따른다.
- inverse bind의 중복 직렬화 여부는 구현 선택이다.

### 애셋 키

- 기존 AssetMap과 씬 참조의 문자열 키 방식을 사용한다.
- 새 .fbxbin 키는 Assets 기준 바이너리 상대 경로다.
- 파일 내부 독립 애셋을 가리키는 #종류/이름 주소 체계는 만들지 않는다.
- 애셋 키와 렌더링 정렬키는 별개다.
- 기존 OBJ·텍스처 키와 저장된 씬 참조를 일괄 변경하지 않는다.
  기존 텍스처 키에 전달 경로를 그대로 사용하는 경우도 이번 작업에서 일괄 교정하지 않는다.

### 파일명

```text
[종류접두사]_[FBX파일명]_[출력원본이름].fbxbin
```

| 종류 | 접두사 |
| --- | --- |
| StaticMesh | SM_ |
| SkeletalMesh | SK_ |
| Skeleton | SKEL_ |
| Material | M_ |
| Texture | T_ |

- 원본 노드·LODGroup·리그 루트·머티리얼·텍스처 이름 등을 출력 이름에 사용한다.
- Static 전체 Combine 출력은 Combined 같은 고정 이름을 사용한다.
- 금지 문자를 치환하고 충돌은 소스 식별자 기반의 안정적인 구분값으로 해결한다.
- 같은 소스·출력의 재임포트는 같은 파일명을 생성한다.
- 기존 파일이 있다는 이유로 매번 새 번호를 붙이지 않는다.
- 다른 소스의 결과를 이름이 같다는 이유로 덮어쓰지 않는다.

## 5. 출력 묶음과 옵션

다음은 사용자가 정한 출력 정책이다.
리그 루트와 스켈레탈 계층을 판정하는 구체적인 FBX 알고리즘은 언리얼을 따른다.

- Static/Skeletal 각각 Bake Meshes와 Combine을 제공한다.
- Static Combine 켜짐: 최종 Static 메시 인스턴스를 모두 하나의 메시 애셋으로 합친다.
- Skeletal Combine 켜짐: 같은 소스 리그 루트에 연결된 메시들을 하나의 SkeletalMesh로 합친다.
- Skeletal Combine 꺼짐: 출력 메시를 분리하되 같은 리그 루트의 USkeleton은 공유한다.
- 스켈레탈 계층 안의 스킨 없는 메시도 Skeletal로 처리한다.
  엔진 데이터로 바꿀 때 적절한 본에 가중치 1로 부착한다.
- 한 FBX 안에서 소스 리그 루트가 다르면 USkeleton도 별도로 만든다.
- 본 이름·구조만으로 다른 리그를 통합하거나 기존 USkeleton을 자동 검색·재사용하지 않는다.
- 숨겨진 메시를 제외한다. 가시성 상속과 실제 해석은 소스 알고리즘에 맞춘다.
- 충돌 전용 메시를 무시하고 해당 코드에 후속 구현용 한글 주석을 남긴다.

기본값은 언리얼 Interchange를 따른다.

| 옵션 | Static | Skeletal |
| --- | --- | --- |
| Bake Meshes | 켜짐 | 켜짐 |
| Combine | 꺼짐 | 켜짐: 리그 루트 기준 |

## 6. 좌표계와 Bake Meshes

- 엔진의 1.0은 1미터다.
- FBX GlobalSettings의 축·단위를 엔진 규약으로 변환한다.
- 노드 변환은 SDK 평가 API로 얻는다. Euler·피벗·상속 규칙을 직접 재구현하지 않는다.
- GeometricTransform은 계층 변환과 구분하여 처리한다.
- 정점과 일관되게 노멀·탄젠트·반전 변환의 면 방향을 처리한다.
- 글로벌 행렬에 부모 변환을 다시 누적하지 않는다.
- 엔진에 필요하지 않은 본 방향 보정을 추가하지 않는다.

| 대상 | Bake 켜짐 | Bake 꺼짐 |
| --- | --- | --- |
| Static | 메시 노드 자신과 부모 계층 전체의 변환을 기하에 적용 | 메시 노드 자신의 변환도 제외. Combine 자체가 상대 배치를 자동 보존하지 않음 |
| Skeletal | 외부 배치를 포함해 메시와 본 기준 자세를 함께 변환 | 루트 본 부모의 바인드 글로벌 변환을 제거하고 루트 본 자신의 로컬 변환은 유지 |

행 벡터 표기이며 축·단위 체계가 같다는 전제다.

```text
C = 루트 본 부모의 바인드 글로벌 변환
G = 메시 GeometricTransform
M = 선택된 메시 노드의 바인드 글로벌 변환
B = 선택된 본의 바인드 글로벌 변환

Skeletal Bake 켜짐:
    pModel    = pLocal * G * M
    bindModel = B

Skeletal Bake 꺼짐:
    pModel    = pLocal * G * M * inverse(C)
    bindModel = B * inverse(C)

inverseBind = inverse(bindModel)
```

- Cluster·FbxPose·노드 평가값에서 기준 자세를 얻는 선택·보완 절차는 언리얼 코드를 따른다.
- 바인드 정보 충돌은 경고하고 언리얼의 선택 경로로 계속한다.
- 유효한 변환을 TRS로 근사할 때의 오차는 경고 후 언리얼의 분해 결과로 진행한다.
- NaN·Inf 또는 필요한 역행렬을 구할 수 없는 변환은 오류다.
- Linear 전용이라는 선택이 TRS 분해 문제까지 해결하는 것은 아니다.

## 7. SkeletalMesh와 기준 데이터

### 저장할 기준 데이터

- USkeletalMesh는 기존 UStaticMesh의 구조와 역할을 기준으로 만든다.
- USkeleton 참조 하나와 메시 자신의 FReferenceSkeleton을 소유한다.
- USkeleton은 공유 골격 정의인 FReferenceSkeleton을 소유한다.
- FReferenceSkeleton은 본 이름·부모 인덱스·부모 상대 로컬 Reference Pose를 담는다.
- 본별 inverse bind는 메시 RefSkeleton을 모델 공간으로 누적하여 계산한다.
- 결과는 USkeletalMesh::RefBasesInvMatrix에 두고 생성·로딩 시 한 번 계산한다.

위 내용은 애셋이 표현해야 하는 기준 데이터의 의미다.
구체적인 멤버 선언과 함수는 기존 구조에 대응하는 형태로 코딩하면서 정한다.
런타임 담당과 아직 합의하지 않은 세부사항을 모두 미결정 정책으로 나열하거나 구현을 멈추는 조건으로 삼지 않는다.

### 정점과 본 영향

- 기존 FVertex를 사용한다. 본 정보를 포함한 새 정점 포맷은 정의하지 않는다.
- 본 컨트리뷰션은 정점별 별도 자료구조·배열에 저장한다.
- 본 인덱스는 uint16 네 개, 정점당 8바이트다.
- 웨이트는 별도이며 위 8바이트에 포함하지 않는다. 표현은 팀원의 런타임 구조와 맞춘다.
- 명칭은 InfluenceBones·InfluenceWeights를 참고한다.
- 최대 영향 본은 4개다. 초과 시 작은 가중치를 버리고 유지분을 정규화한다.
- 중복 영향과 누락 영향의 보완 절차는 언리얼 해석 경로를 확인한다.
  무가중치 정점의 루트 본 가중치 1 보완은 그 경로를 참고하는 구현 기본 처리다.
- 최종 정점과 영향 배열의 대응을 유지한다. 정점 분리·복제·재배열 시 함께 대응시킨다.
- 섹션 BoneMap은 사용하지 않는다.
- 해당 메시 RefSkeleton의 전역 본 인덱스를 사용한다.
- GPU 팔레트 제한 때문에 섹션을 분할하지 않는다.

### 지원하는 스키닝

- 런타임은 Linear Blend Skinning만 구현한다.
- DQ·Blend 입력도 본·웨이트를 읽어 Linear로 임포트하고 결과 차이를 경고한다.
- DQ 계산·Blend 전용 값·스키닝 방식별 섹션 분할은 추가하지 않는다.
- 그 밖의 입력 Link Mode와 영향 해석은 해당 언리얼 경로를 확인한다.
  Additive라는 이유만으로 무조건 거부한다는 별도 사용자 정책은 확정하지 않았다.
  앞서 문서 작성 중 추가했던 일괄 오류 조건을 독립 정책으로 적용하지 않는다.

## 8. 머티리얼과 텍스처

### Material 파일의 의미

기존 OBJ는 MTL에서 읽은 지원 값과 텍스처 경로를 메시 .bin에 넣는다.
FBX에서는 머티리얼 정보의 저장 위치를 독립 Material .fbxbin으로 분리한다.

- 메시 .fbxbin은 Material 파일을 참조한다.
- Material .fbxbin은 프로퍼티와 텍스처 참조를 저장한다.
- 로딩 시 기존처럼 CreateInstance(DefaultMaterial)을 호출하고 저장된 값을 채운다.
- DefaultMaterial은 엔진이 기본 셰이더·파라미터 배치·버퍼 등을 준비하는 기존 객체다.
- 파일에 별도 부모 Material 경로를 요구하거나 새 상속 구조를 도입하지 않는다.
- 생성한 Material은 자신의 파일 경로로 등록하고 메시의 Materials에서 참조한다.
- 현재 ShadingModel과 에디터 선택 UI를 사용한다.
- 모델별 프로퍼티 숨김 조건이나 새로운 UMaterialInstance 클래스는 추가하지 않는다.

### 컴포넌트 편집과 씬 저장

- 수정 전에는 같은 Material을 참조하는 컴포넌트들이 공유한다.
- 편집 시 기존 EnsureMaterialOverride/CreateInstance 방식으로 메모리상의 UMaterial을 복제한다.
- 그 복제본을 해당 컴포넌트의 OverrideMaterials에 둔다.
- 이는 파일 복사가 아니다. .fbxbin이나 이미지 파일을 복제하지 않는다.
- 편집용 인스턴스는 경로 없이 두고 별도 .fbxbin을 만들지 않는다.
- 씬에는 기존처럼 복제 원본인 등록 Material 경로와 수정 프로퍼티·텍스처 참조를 저장한다.
- 등록된 Material 자체를 참조하는 경우에는 경로만 저장한다.
- bIsInstance는 복제 여부이지 컴포넌트 전용 여부가 아니다.
  등록된 공유 Material을 Override로 지정한 경우에도 편집 전에 전용 복제본을 만들도록 판정을 보완한다.

### 해석과 텍스처

- BaseColor/Diffuse와 Normal 텍스처가 있으면 연결한다.
- 복잡한 DCC 셰이더 그래프 변환은 하지 않는다.
- 셰이딩 매핑의 구현 기본값은 Lambert → Lambert, Phong → BlinnPhong 근사다.
  그 밖의 모델은 경고 후 기존 기본 모델로 처리한다.
- 지원 이미지 형식은 기존 실제 로더 범위로 제한한다.
- 외부 텍스처의 실제 경로가 로더 허용 범위 밖이면 오류다.
  Assets 내부의 다른 폴더는 허용한다.
- 내장 텍스처는 SDK로 임시 추출하여 기존 이미지 로더로 읽고 Texture2D 바이너리에 저장한다.
- 원래 제작 PC 경로가 아니라 실제 추출 경로로 검사한다.
- 저장 결과는 임시 추출 파일에 의존하지 않는다.
- 첫 번째 UV Set 하나만 사용한다.
- 텍스처가 다른 UV Set을 요구하면 UV0 기준 재제작을 경고하고 임포트를 계속한다.
- 텍스처 UV 이동·회전·스케일은 무시한다.
  비기본값이면 경고하고 원래 UV0로 임포트한다.

## 9. LOD

### 해석 기준

LODGroup의 출력 단위, 단계별 메시 묶음, 그룹 밖 메시의 취급, 본 대응 등은 언리얼 Interchange 알고리즘을 확인하여 따른다.
대화 중 설명했던 개별 동작을 별도의 자체 규칙으로 고정하지 않는다.

임포트 결과는 메시 RefSkeleton과 LOD별 기하·영향 배열 등 앞서 정의한 기준 데이터로 표현한다.

### 사용자가 정한 범위와 예외

- 소스 LOD를 임포트한다. 스켈레탈 자동 생성기는 만들지 않는다.
- 소스 LOD가 없으면 LOD0만 만든다.
- 기존 스태틱 LOD 생성 기능은 별도 경로로 유지한다.
- 임포트한 소스 LOD를 자동 생성 결과로 덮어쓰지 않는다.
- LOD0~3만 유지하고 LOD4 이상 기하는 버린다.
- LOD3 진입 이후의 전환 범위는 LOD3으로 흡수한다. 다른 단계의 기하를 합치는 것은 아니다.
- Combine 대상 그룹의 단계 수가 다르면 없는 단계에 해당 그룹의 기하를 넣지 않는다.
  마지막 단계를 복제하거나 중간 단계를 당기지 않는다.
- 숨김 메시 제외와 현재 LOD 선택 때문에 표시되지 않는 상태는 구별한다.

### 엔진 전환 기준으로 연결

- 현재 엔진의 화면 크기 기준으로 변환한다.
- 소스 거리 기준은 단위·거리 공간·최종 애셋 바운드를 반영한 휴리스틱을 사용한다.
- 기본 대응식은 아래와 같다.

```text
화면 크기 임계값 = 최종 바운딩 구 반지름 × 기준 투영 배율 / 전환 거리
```

다음 값들은 이 연결을 위한 구현 기본값이다. 새로운 FBX 정의로 취급하지 않는다.

- 기준 카메라: 수직 FOV 60도, 종횡비 16:9.
- 백분율: 원본의 의미에 맞게 변환. 불명확하면 경고 후 엔진 기본값 사용.
- 그룹별 기준 충돌: 세밀한 단계를 더 오래 유지하는 임계값 사용.
- 기준 없음/유효하지 않음: 기존 0.30 / 0.10 / 0.03 사용.
- 소스 Min/MaxDistance 가시성 컷과 카메라 종속 표시 제어는 현재 연결하지 않는다.
  결과 차이가 있으면 경고하고 엔진의 가시성 정책을 사용한다.

## 10. 교체·실패·Retired

### 파일 반영

- FBX 한 파일의 임포트는 전체 성공 또는 전체 실패다.
- 새 데이터·파일·객체를 준비하고 검증한 뒤 반영한다.
- 파일 교체 중 실패한 경우도 기존 정상 결과를 복구하도록 임시 백업·롤백을 사용한다.
- 새 파일 반영 성공 후 활성 객체를 교체한다.
- 같은 경로의 새 출력만 교체한다.
- 이번에 생성되지 않은 이전 출력 파일은 남긴다. 다음 시작에도 로딩 대상이다.
- 이전 수동 수정과 새 임포트 결과를 자동 병합하지 않는다.

### 메모리 객체와 조회

- 새 결과는 새 객체로 만든다.
- 동일 키의 구버전에 retired를 표시하고 AssetMap은 신버전을 가리키게 한다.
- 기존 컴포넌트·렌더 프록시는 기존 포인터를 계속 사용한다.
- 새 검색·선택은 활성 버전을 반환한다.
- 새 출력으로 대체되지 않은 다른 키의 객체까지 자동 retire하지 않는다.
- 변경된 골격·머티리얼·텍스처도 구버전을 유지한다.
  새 임포트가 공유 객체를 제자리 수정하여 이전 결과를 바꾸지 않는다.
- 기본 머티리얼·텍스처 등 공용 객체까지 무조건 retire하지 않는다.

### 수명과 저장

- 공통 애셋에 bRetired와 조회 함수를 둔다. Skeleton에도 같은 규칙을 적용한다.
- retired는 세션 상태이며 바이너리에 저장하지 않는다.
- TObjectIterator 기반 선택 UI에도 retired 제외를 적용한다.
- 기존 포인터를 이용한 렌더링은 차단하지 않는다.
- 현재 UObject 전역 등록과 종료 시 일괄 파괴를 이용한다.
  별도 보관 컨테이너나 새 GC·참조 계수 시스템은 필수가 아니다.
- 구버전은 명시적으로 삭제하지 않고 종료까지 유지한다. RAM·VRAM 누적은 허용한다.
- retired 객체도 기존 경로를 유지한다.
- 씬을 다시 열면 같은 키의 활성 버전을 얻는다.
  경로로 참조를 복원하는 다른 동작도 활성 버전을 얻을 수 있다.
- 구버전의 화면 결과를 영구 저장하는 기능은 만들지 않는다.

## 11. 문서화와 구현 판단

- Bake 동작은 소스의 한글 주석과 에디터의 영어 hover tooltip으로 설명한다.
- 충돌용 메시 제외 등 후속 구현 지점은 코드에 주석을 남긴다.
- 모든 정책을 긴 UI 설명으로 넣지 않는다.
- 바이너리 세부 배치, 최소 메타데이터 표현, UI 위치, 충돌 구분값, 수치 허용 오차는 구현 시 정한다.
- 애셋 자료구조는 구현하면서 구체화하고, 런타임과 의미적으로 연결되는 지점에서 필요한 조율과 통합을 한다.
- 사용자가 빠르게 수행할 수 있는 에디터·시각 검증을 불필요하게 오래 대신하지 않는다.
- 새 예외를 도입할 때 사용자 선택인지, 기존 엔진 제약인지, 언리얼 알고리즘에서 온 동작인지 구분한다.

## 부록: 구현 근거를 확인할 코드

### 기존 엔진

- Source/Runtime/Asset/ObjImporter/ObjImporter.cpp: Parse/Cook과 기존 캐시 로딩.
- Source/Runtime/Asset/ObjImporter/StaticMeshBake.cpp: 바이너리 형식과 버전 검사.
- Source/Runtime/Asset/AssetManager.cpp: 애셋 생성·등록·조회.
- Source/Runtime/Render/StaticMeshData.h: 메시·섹션·슬롯 데이터.
- Source/Runtime/Render/Mesh.h, MeshRenderData.h: 스태틱 LOD 리소스·렌더 상태·조회 구조.
- Source/Runtime/Render/Material.cpp: CreateInstance와 프로퍼티·참조 직렬화.
- Source/Editor/Details/DetailsPanel.cpp: 컴포넌트 머티리얼 편집과 애셋 선택.
- Source/Runtime/Asset/LOD/StaticMeshLODSelector.h: 화면 크기 기반 LOD 선택.
- Source/Runtime/Asset/LOD/StaticMeshLODGenerator.h: 현재 스태틱 생성기.
- Source/Runtime/UObject/Object.cpp, Source/Runtime/Launch/LaunchEngineLoop.cpp: 등록과 종료 시 객체 파괴.

### UnrealEngineForked

- Engine/Source/Runtime/Engine/Public/ReferenceSkeleton.h.
- Engine/Source/Runtime/Engine/Private/SkeletalMesh.cpp: CalculateInvRefMatrices.
- Engine/Plugins/Interchange/Runtime/Source/Parsers/Fbx/Private/FbxScene.cpp: 장면·계층 해석.
- Engine/Plugins/Interchange/Runtime/Source/Parsers/Fbx/Private/FbxMesh.cpp: 기하·영향·바인드 정보.
- Engine/Plugins/Interchange/Runtime/Source/Pipelines/Private/InterchangePipelineMeshesUtilities.cpp: 분류·루트·메시 묶음.
- Engine/Plugins/Interchange/Runtime/Source/Pipelines/Private/InterchangeLODDataParser.cpp: LOD 구성.
- Engine/Plugins/Interchange/Runtime/Source/Pipelines/Public/InterchangeGenericAssetsPipelineSharedSettings.h.
- Engine/Plugins/Interchange/Runtime/Source/Pipelines/Public/InterchangeGenericMeshPipeline.h.


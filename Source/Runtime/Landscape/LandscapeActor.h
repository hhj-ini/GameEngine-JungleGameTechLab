#pragma once

#include "GameFramework/Actor.h"
#include "Terrain/TerrainData.h"
#include "Render/Material.h" 
#include "LandscapeActor.generated.h"

class ULandscapeComponent;
class ULandscapeCollisionComponent;
class FLandscapeSharedBuffers;
class FLandscapeHeightmapAtlas;
class FLandscapeRenderSystem;

// 노말맵을 CPU에서 읽어 둔 것. 굽기에 필요한 X·Y 두 채널만 둔다 (8192²이면 128 MiB)
struct FLandscapeNormalMapPixels
{
	int32 Width = 0;
	int32 Height = 0;
	TArray<uint8> XY;   // 픽셀마다 X, Y 한 바이트씩 (0~255 → -1~1)
};

// 씬에 놓는 지형 전체. UE ALandscape 대응.
// HeightmapTexture에 놓인 하이트맵 PNG를 읽어 63x63칸 ULandscapeComponent들로 나눠 깐다 (UE 규격, 1009 = 16x63+1).
// 액터는 위치만 쓴다 (회전·스케일은 1로 둔다. 크기는 CellSize·HeightScale로 정한다).
UCLASS()
class ALandscapeActor : public AActor
{
	GENERATED_BODY()
public:
	ALandscapeActor() = default;

	// B/C/D용 높이 데이터. Origin은 액터 위치를 따라간다
	const FTerrainData& GetTerrainData() const;
	const TSharedPtr<FLandscapeRenderSystem>& GetRenderSystem() const { return RenderSystem; }
	const TSharedPtr<FLandscapeSharedBuffers>& GetSharedBuffers() const { return SharedBuffers; }
	const TSharedPtr<FLandscapeHeightmapAtlas>& GetHeightmapAtlas() const { return HeightmapAtlas; }
	const TArray<ULandscapeComponent*>& GetLandscapeComponents() const { return LandscapeComponents; }
	ULandscapeCollisionComponent* GetCollisionComponent() const { return CollisionComponent; }

	// 하이트맵을 읽고 컴포넌트를 깐다.
	// 이미 깔려 있고 조각 수가 같으면 컴포넌트를 지우지 않고 재사용한다 (에디터가 쥔 포인터 보호)
	void BuildLandscape();
	// 컴포넌트와 공유 버퍼를 모두 지운다
	void ReleaseLandscape();

	using Super::Serialize;
	void Serialize(FStructuredArchive::FRecord Record) override;
	void PostEditChangeProperty(const FProperty& Property) override;
	void RegisterAllComponents() override;

	// 노말맵의 법선 X·Y (-1~1)를 맵 전체 UV (0~1)에서 쌍선형으로 읽는다. 노말맵이 없으면 false
	bool SampleNormalMap(float U, float V, float& OutX, float& OutY) const;
	// 노말맵 내용이나 bFlipNormalMapY가 바뀔 때마다 오른다. 프록시가 이 값으로 다시 구울지 정한다
	uint32 GetNormalMapRevision() const { return NormalMapRevision; }

	// 하이트맵. 콘텐츠 드로어에서 16비트 PNG를 끌어다 놓는다. 비우면(None) 지형도 지운다.
	// 이 텍스처는 8비트라 높이로 쓰지 않고, 같은 PNG 파일을 16비트로 다시 읽어 높이로 쓴다
	UPROPERTY(EditAnywhere)
	UTexture2D* HeightmapTexture = nullptr;
	// 노말맵 (R = 법선 X, G = 법선 Y. 회색+알파 PNG면 회색 = X, 알파 = Y).
	// 넣으면 높이로 계산한 법선 대신 이 값을 굽고, 비우면 다시 높이로 계산한다. 하이트맵과 크기가 달라도 UV로 맞춰 읽는다
	UPROPERTY(EditAnywhere)
	UTexture2D* NormalMap = nullptr;
	// 노말맵 Y가 이미지 위쪽(-Y) 기준이면 켠다. 빛이 남북으로만 뒤집혀 보일 때 쓴다
	UPROPERTY(EditAnywhere)
	bool bFlipNormalMapY = false;
	// 정점 사이 거리 (cm)
	UPROPERTY(EditAnywhere)
	float CellSize = 1.0f;
	// 하이트맵 값 65535일 때의 높이 (cm)
	UPROPERTY(EditAnywhere)
	float HeightScale = 2560.0f;
	// LOD 거리 배율 (UE LODDistributionSetting 대응). LOD 0 거리 = 컴포넌트 한 변(63 × CellSize) × 이 값.
	// 거리가 그 두 배가 될 때마다 LOD가 1씩 오른다. 키우면 고해상도가 더 멀리까지, 줄이면 가까이서부터 거칠어진다
	UPROPERTY(EditAnywhere)
	float LODDistanceScale = 1.0f;
	UPROPERTY(EditAnywhere)
	UMaterial* LandscapeMaterial = nullptr;
	UPROPERTY(EditAnywhere)
	UTexture2D* SplatMap  = nullptr;
	UPROPERTY(EditAnywhere)
	UTexture2D* SplatMap2 = nullptr;

private:
	// CellSize·HeightScale만 바뀌었을 때: 컴포넌트 트랜스폼만 다시 계산한다
	void ApplyComponentTransforms();
	// LOD 0이 끝나는 거리 D0 (월드 단위) = 63 × CellSize × LODDistanceScale
	float GetLODDistance0() const;
	// 기존 조각을 그대로 쓸 수 있는지 (개수가 같고, 누가 지우지 않았는지)
	bool CanReuseComponents(int32 NumComponents) const;
	// 지형 충돌을 현재 TerrainData로 맞춘다. 없으면 만들고, 있으면 하이트필드를 다시 만든다
	void UpdateCollision();
	// NormalMap 픽셀을 CPU로 읽어 둔다 (GPU 텍스처에서는 바로 못 읽는다). 경로가 같으면 아무것도 안 한다
	void UpdateNormalMapData();

	mutable FTerrainData TerrainData;                  // 이 액터의 지형 (에셋 데이터 복사본)
	TSharedPtr<FLandscapeRenderSystem> RenderSystem;
	TSharedPtr<FLandscapeSharedBuffers> SharedBuffers;
	TSharedPtr<FLandscapeHeightmapAtlas> HeightmapAtlas;   // 조각 하이트맵 아틀라스 (512x512에 8x8조각)
	TArray<ULandscapeComponent*> LandscapeComponents;
	mutable bool bWarnedTransform = false;             // 회전·스케일 경고를 한 번만 내려고 둔다
	TSharedPtr<FLandscapeNormalMapPixels> NormalMapPixels;   // 같은 경로면 PIE 복제본과 공유한다
	FString LoadedNormalMapPath;                       // NormalMapPixels를 읽은 경로 (비었으면 노말맵 없음)
	uint32 NormalMapRevision = 0;
	ULandscapeCollisionComponent* CollisionComponent = nullptr;   // 지형 전체 충돌 하나. 렌더 조각처럼 BuildLandscape가 만들고 저장하지 않는다
	bool bLandscapeBuilt = false;                      // 저장하지 않는다. 복제본은 false로 시작해 다시 만든다
	float AppliedCellSize = 100.0f;                    // 마지막으로 적용한 유효값 (0 이하 입력을 되돌릴 때 쓴다)
	float AppliedHeightScale = 2560.0f;
};

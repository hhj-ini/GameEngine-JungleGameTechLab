#include "EnginePCH.h"
#include "Landscape/LandscapeRenderSystem.h"
#include "Render/RenderCommand.h"
#include "Render/RenderPacket.h"                // FViewContext
#include "Render/Buffer.h"
#include <algorithm>
#include <cmath>
#include <cstring>

FLandscapeRenderSystem::FLandscapeRenderSystem(int32 InNumComponentsX, int32 InNumComponentsY, float InLODDistance0, int32 InNumLODs)
	: NumComponentsX(InNumComponentsX)
	, NumComponentsY(InNumComponentsY)
	, NumLODs(InNumLODs)
	, LODDistance0(InLODDistance0)
{
	const int32 Num = NumComponentsX * NumComponentsY;   // 16 x 16 = 256
	ComponentCenters.SetNum(Num);
	LODValues.SetNum(Num);                                // 처음엔 전부 LOD 0
	for (int32 i = 0; i < Num; ++i)
		LODValues[i] = 0.0f;

	LODBuffer = RenderCommand::CreateDynamicStructuredBuffer(static_cast<uint32>(Num), sizeof(float));
	if (!LODBuffer)
		KRS_LOG(Warning, "Landscape: failed to create LOD buffer ({} components)", Num);   // IsValid() == false → 액터가 정리한다
}

FLandscapeRenderSystem::~FLandscapeRenderSystem() = default;

void FLandscapeRenderSystem::SetComponentCenter(int32 CX, int32 CY, const FVector& WorldCenter)
{
	if (CX < 0 || CY < 0 || CX >= NumComponentsX || CY >= NumComponentsY)
		return;
	ComponentCenters[CY * NumComponentsX + CX] = WorldCenter;
	bHasComputed = false;   // 기준점이 바뀌었으니 다음 뷰에서 다시 계산
}

float FLandscapeRenderSystem::ComputeLOD(float Distance) const
{
	// D0 안쪽은 전부 LOD 0. 거리가 두 배가 될 때마다 1씩 올라간다 (UE는 화면 크기 기준, 우리는 거리 기준)
	// 400m → log2(400 / 63) = 2.67
	const float D0 = (std::max)(LODDistance0, 1.0f);
	const float L = std::log2((std::max)(Distance, D0) / D0);
	// UE: min(..., LastLOD). Max LOD Level이 있으면 그 값에서 멈춘다 (소수부 0이라 모핑도 멈춤)
	const int32 LastLOD = (MaxLOD >= 0) ? (std::min)(MaxLOD, NumLODs - 1) : NumLODs - 1;
	return std::clamp(L, 0.0f, static_cast<float>(LastLOD));
}

void FLandscapeRenderSystem::UpdateForView(const FViewContext& View)
{
	if (!IsValid())
		return;

	// 같은 프레임의 두 번째 프록시부터는 카메라가 같으므로 다시 하지 않는다
	if (bHasComputed && FVector::Distance(View.CameraPosition, LastCameraPosition) < 1.0f)
		return;

	// 화면 밖 컴포넌트도 계산한다: 보이는 컴포넌트의 경계 정점이 이웃 LOD를 읽기 때문 (UE도 SectionInfos 전부)
	const int32 Num = NumComponentsX * NumComponentsY;
	for (int32 i = 0; i < Num; ++i)
		LODValues[i] = ComputeLOD(FVector::Distance(ComponentCenters[i], View.CameraPosition));

	// GPU 버퍼 통째로 덮어쓰기 (256 x 4바이트 = 1KB)
	if (void* Dest = RenderCommand::MapWriteDiscard(LODBuffer.get()))
	{
		std::memcpy(Dest, LODValues.GetData(), sizeof(float) * Num);
		RenderCommand::Unmap(LODBuffer.get());
	}

	LastCameraPosition = View.CameraPosition;
	bHasComputed = true;
}

float FLandscapeRenderSystem::GetLOD(int32 CX, int32 CY) const
{
	// 맵 밖은 가장자리 값으로 (셰이더의 이웃 clamp와 같은 규칙)
	CX = std::clamp(CX, 0, NumComponentsX - 1);
	CY = std::clamp(CY, 0, NumComponentsY - 1);
	return LODValues[CY * NumComponentsX + CX];
}

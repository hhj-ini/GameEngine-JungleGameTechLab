#pragma once

#include "Core/Types.h"

// 네비메시 디버그 드로우 통계 ("stat navmesh").
// FRecastDebugRenderer가 디버그 지오메트리를 Detour 타일(청크) 단위로 나눠 두고
// 뷰 프러스텀 밖 청크를 건너뛴다. 여기서는 그 결과를 숫자로 보여 컬링이 실제로 도는지 확인한다.
// 뷰포트가 여러 개면 한 프레임에 Render가 뷰마다 불리므로 뷰 수도 같이 센다.

struct FNavMeshDebugFrameStats
{
	uint32 Views = 0;           // 이번 프레임에 네비메시를 그린 뷰 수
	uint32 TotalChunks = 0;     // 뷰마다 컬링 검사한 청크 수의 합 (= 청크 수 × 뷰 수)
	uint32 DrawnChunks = 0;     // 프러스텀을 통과해 그린 청크 수의 합
	uint32 DrawCalls = 0;       // 실제로 낸 Draw 호출 수 (청크마다 불투명·반투명·선 최대 3개)
	uint64 Vertices = 0;        // 그린 정점 수
};

class FNavMeshDebugStats
{
public:
	static void AddView(uint32 InTotalChunks, uint32 InDrawnChunks, uint32 InDrawCalls, uint64 InVertices)
	{
		++Current.Views;
		Current.TotalChunks += InTotalChunks;
		Current.DrawnChunks += InDrawnChunks;
		Current.DrawCalls += InDrawCalls;
		Current.Vertices += InVertices;
	}

	// 디버그 지오메트리를 다시 만들 때 부른다. 씬에 있는 청크 전체 수 (뷰와 무관)
	static void SetNumChunks(uint32 InNumChunks) { NumChunks = InNumChunks; }

	// 프레임이 끝날 때 한 번 (FLandscapeStats::EndFrame 옆). 이번 프레임 값을 표시용으로 넘기고 비운다
	static void EndFrame()
	{
		Last = Current;
		Current = FNavMeshDebugFrameStats{};
	}

	static const FNavMeshDebugFrameStats& GetLastFrame() { return Last; }
	static uint32 GetNumChunks() { return NumChunks; }

private:
	inline static uint32 NumChunks = 0;
	inline static FNavMeshDebugFrameStats Current;
	inline static FNavMeshDebugFrameStats Last;
};

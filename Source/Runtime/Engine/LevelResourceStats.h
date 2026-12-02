#pragma once

class UWorld;

struct FLevelResourceSnapshot
{
	int32 SharedBuffers = 0;      // 지형 GPU 버퍼
	int32 LandscapeProxies = 0;   // 지형 렌더 프록시
	int32 PxHeightFields = 0;     // 지형 PhysX 하이트필드
	int32 PxTriangleMeshes = 0;   // 스태틱 메시 콜리전
	int32 PxScenes = 0;           // 월드마다 하나
	int32 DetourNavMeshes = 0;    // NavMesh
	int32 LiveObjects = 0;        // GUObjectArray 전체

	bool operator==(const FLevelResourceSnapshot&) const = default;
};

namespace LevelResourceStats
{
	FLevelResourceSnapshot Gather();
	void LogSnapshot(const FString& Tag, const FLevelResourceSnapshot& Snap);
	
	void LogDiff(const FString& Tag, const FLevelResourceSnapshot& Expected, const FLevelResourceSnapshot& Actual);

	void Dump(UWorld* World, const char* Tag);
	// Owner가 이미 삭제된 컴포넌트를 찾아 로그를 남긴다. 찾은 개수를 반환
	int32 CheckOrphanComponents(const char* Tag);
}
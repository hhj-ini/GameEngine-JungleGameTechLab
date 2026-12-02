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

// 항목을 순회해 비교·출력할 때 쓴다
struct FLevelResourceField { const char* Name; int32 FLevelResourceSnapshot::* Member; };
inline constexpr FLevelResourceField LevelResourceFields[] = {
	{ "SharedBuffers",    &FLevelResourceSnapshot::SharedBuffers },
	{ "LandscapeProxies", &FLevelResourceSnapshot::LandscapeProxies },
	{ "PxHeightFields",   &FLevelResourceSnapshot::PxHeightFields },
	{ "PxTriangleMeshes", &FLevelResourceSnapshot::PxTriangleMeshes },
	{ "PxScenes",         &FLevelResourceSnapshot::PxScenes },
	{ "DetourNavMeshes",  &FLevelResourceSnapshot::DetourNavMeshes },
	{ "UObjects",         &FLevelResourceSnapshot::LiveObjects },
};

// 한 월드 안의 내용
struct FWorldResourceSnapshot
{
	int32 LandscapeActors = 0;
	int32 LandscapeWithBuffers = 0;
	int32 PxActors = 0;
	bool bHasNavSys = false;
	int32 NavDataCount = 0;
	int32 NavTiles = 0;
	int32 NavPolys = 0;
};

// LoadMap 한 번의 기록. stat level이 읽는다
struct FLevelVisitInfo
{
	FString Level;                          // 씬 파일 이름 (확장자 없음)
	int32 VisitCount = 0;                   // 이 레벨 몇 번째 방문인지 (1부터)
	int32 TotalLoads = 0;                   // 지금까지 LoadMap 성공 횟수
	FLevelResourceSnapshot Snapshot;
	FLevelResourceSnapshot DeltaFromPrev;   // 같은 레벨 직전 방문 대비. 첫 방문은 0
};

namespace LevelResourceStats
{
	FLevelResourceSnapshot Gather();
	FWorldResourceSnapshot GatherWorld(UWorld* World);

	// LoadMap이 성공한 직후 부른다
	void RecordVisit(const FString& MapPath);
	const FLevelVisitInfo& GetLastVisit();
	void ResetVisits();
	void LogSnapshot(const FString& Tag, const FLevelResourceSnapshot& Snap);
	
	void LogDiff(const FString& Tag, const FLevelResourceSnapshot& Expected, const FLevelResourceSnapshot& Actual);

	void Dump(UWorld* World, const char* Tag);
	// Owner가 이미 삭제된 컴포넌트를 찾아 로그를 남긴다. 찾은 개수를 반환
	int32 CheckOrphanComponents(const char* Tag);
}
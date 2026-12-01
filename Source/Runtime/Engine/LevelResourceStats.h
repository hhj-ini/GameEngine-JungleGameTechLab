#pragma once

class UWorld;

namespace LevelResourceStats
{
	void Dump(UWorld* World, const char* Tag);
	// Owner가 이미 삭제된 컴포넌트를 찾아 로그를 남긴다. 찾은 개수를 반환
	int32 CheckOrphanComponents(const char* Tag);
}
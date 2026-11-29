#pragma once

#include "NavigationData.h"

#define RECAST_STRAIGHTPATH_OFFMESH_CONNECTION 0x04

struct FNavMeshNodeFlags
{
	uint8 PathFlags;
	uint8 Area;
	uint16 AreaFlags;

	FNavMeshNodeFlags() : PathFlags(0), Area(0), AreaFlags(0) {}
	FNavMeshNodeFlags(const uint32 Flags) : PathFlags((uint8)Flags), Area((uint8)(Flags >> 8)), AreaFlags((uint16)(Flags >> 16)) {}
	uint32 Pack() const { return PathFlags | ((uint32)Area << 8) | ((uint32)AreaFlags << 16); }
	bool IsNavLink() const { return (PathFlags & RECAST_STRAIGHTPATH_OFFMESH_CONNECTION) != 0; }

	FNavMeshNodeFlags& AddAreaFlags(const uint16 InAreaFlags)
	{
		AreaFlags = (AreaFlags | InAreaFlags);
		return *this;
	}
};

struct FNavMeshPath : public FNavigationPath
{
	typedef FNavigationPath Super;

	inline bool IsStringPulled() const { return bStringPulled; }
	inline void SetIsStringPulled(bool bInStringPulled) { bStringPulled = bInStringPulled; }

	inline bool WantsStringPulling() const { return bWantsStringPulling; }
	inline void SetWantsStringPulling(bool bNewWantsStringPulling) { bWantsStringPulling = bNewWantsStringPulling; }

	inline bool WantsPathCorridor() const { return bWantsPathCorridor; }
	inline void SetWantsPathCorridor(bool bNewWantsPathCorridor) { bWantsPathCorridor = bNewWantsPathCorridor; }

	virtual void ResetForRepath() override;

	virtual bool ContainsNode(NavNodeRef NodeRef) const override { return PathCorridor.Contains(NodeRef); }
	inline int32 GetNodeRefIndex(const NavNodeRef NodeRef) const { return PathCorridor.Find(NodeRef); }

public:
	TArray<NavNodeRef> PathCorridor;
	TArray<float> PathCorridorCost;

protected:
	bool bStringPulled = false;
	bool bWantsStringPulling = true;
	bool bWantsPathCorridor = false;
};
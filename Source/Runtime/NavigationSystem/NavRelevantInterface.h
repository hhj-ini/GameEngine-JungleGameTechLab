#pragma once

#include "Math/Box.h"

struct FNavigableGeometryExport;

class INavRelevantInterface
{
public:
	virtual ~INavRelevantInterface() = default;

	virtual FBox GetNavigationBounds() const { return FBox{ FVector::ZeroVector, FVector::ZeroVector }; }

	virtual bool SupportsGatheringGeometrySlices() const { return false; }

	virtual bool IsNavigationRelevant() const { return true; }

	virtual bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const { return true; }

	virtual void GatherGeometrySlice(FNavigableGeometryExport& GeomExport, const FBox& SliceBox) const {}
};
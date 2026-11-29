#pragma once

#include <cfloat>
#include <cmath>
#include "UObject/ObjectMacros.h"
#include "Containers/Array.h"
#include "Containers/Set.h"
#include "Containers/StringView.h"
#include "Math/Vector.h"
#include "Math/EngineMath.h"
#include "Core/NameTypes.h"
#include "NavigationTypes.generated.h"

#define INVALID_NAVEXTENT (FVector::ZeroVector)
#define INVALID_LOCATION (FVector(FLT_MAX))

typedef uint64 NavNodeRef;
#define INVALID_NAVNODEREF NavNodeRef(0)

namespace ENavigationQueryResult
{
	enum Type : int
	{
		Invalid,
		Error,
		Fail,
		Success
	};
}

struct FNavLocation
{
	FVector Location;

	NavNodeRef NodeRef;

	FNavLocation() : Location(FVector::ZeroVector), NodeRef(INVALID_NAVNODEREF) {}
	explicit FNavLocation(const FVector& InLocation, NavNodeRef InNodeRef = INVALID_NAVNODEREF)
		: Location(InLocation), NodeRef(InNodeRef) {
	}

	inline bool HasNodeRef() const { return NodeRef != INVALID_NAVNODEREF; }

	inline operator FVector() const { return Location; }

	bool operator==(const FNavLocation& Other) const
	{
		return Location == Other.Location && NodeRef == Other.NodeRef;
	}
};

struct FNavPathPoint : public FNavLocation
{
	uint32 Flags;

	uint32 CustomNavLinkId;

	FNavPathPoint() : Flags(0)
	{
		CustomNavLinkId = 0;
	}

	FNavPathPoint(const FVector& InLocation, NavNodeRef InNodeRef = INVALID_NAVNODEREF, uint32 InFlags = 0)
		: FNavLocation(InLocation, InNodeRef), Flags(InFlags)
	{
		CustomNavLinkId = 0;
	}

	FNavPathPoint(const FNavPathPoint&) = default; 
	FNavPathPoint(FNavPathPoint&& Other) = default;
	FNavPathPoint& operator=(const FNavPathPoint& Other) = default;
	FNavPathPoint& operator=(FNavPathPoint&& Other) = default;

	bool operator==(const FNavPathPoint& Other) const
	{
		return Flags == Other.Flags && CustomNavLinkId == Other.CustomNavLinkId && FNavLocation::operator==(Other);
	}
};

USTRUCT()
struct FMovementProperties
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	bool bCanCrouch;

	UPROPERTY(EditAnywhere)
	bool bCanJump;

	UPROPERTY(EditAnywhere)
	bool bCanWalk;

	UPROPERTY(EditAnywhere)
	bool bCanSwim;

	UPROPERTY(EditAnywhere)
	bool bCanFly;

	FMovementProperties()
		: bCanCrouch(false)
		, bCanJump(false)
		, bCanWalk(false)
		, bCanSwim(false)
		, bCanFly(false)
	{
	}
};

USTRUCT()
struct FNavMovementProperties
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	float FixedPathBrakingDistance = 0.0f;

	UPROPERTY(EditAnywhere)
	bool bUpdateNavAgentWithOwnersCollision = true;

	UPROPERTY(EditAnywhere)
	bool bUseAccelerationForPaths = false;

	UPROPERTY(EditAnywhere)
	bool bUseFixedBrakingDistanceForPaths = false;

	UPROPERTY(EditAnywhere)
	bool bStopMovementAbortPaths = true;
};

USTRUCT()
struct FNavAgentProperties : public FMovementProperties
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	float AgentRadius;

	UPROPERTY(EditAnywhere)
	float AgentHeight;

	UPROPERTY(EditAnywhere)
	float AgentStepHeight;

	UPROPERTY(EditAnywhere)
	float NavWalkingSearchHeightScale;

	FNavAgentProperties(float Radius = -1.f, float Height = -1.f)
		: AgentRadius(Radius), AgentHeight(Height), AgentStepHeight(-1), NavWalkingSearchHeightScale(0.5f)
	{
	}

	FNavAgentProperties(const FNavAgentProperties& Other) = default;
	FNavAgentProperties& operator=(const FNavAgentProperties& Other) = default;

	void UpdateWithCollisionComponent(class UShapeComponent* CollisionComponent);

	inline bool IsValid() const { return AgentRadius >= 0.f && AgentHeight >= 0.f; }
	inline bool HasStepHeightOverride() const { return AgentStepHeight >= 0.0f; }

	inline bool IsEquivalent(const FNavAgentProperties& Other, float Precision = 0.05f) const
	{
		return std::abs(AgentRadius - Other.AgentRadius) < Precision
			&& std::abs(AgentHeight - Other.AgentHeight) < Precision
			&& ((HasStepHeightOverride() == false)
				|| (Other.HasStepHeightOverride() == false)
				|| std::abs(AgentStepHeight - Other.AgentStepHeight) < Precision);
	}

	bool operator==(const FNavAgentProperties& Other) const
	{
		return IsEquivalent(Other);
	}

	FVector GetExtent() const
	{
		return IsValid()
			? FVector(AgentRadius, AgentRadius, AgentHeight / 2)
			: FVector::ZeroVector;
	}
};

USTRUCT()
struct FNavDataConfig : public FNavAgentProperties
{
	GENERATED_BODY()

	// FName은 현재 UPROPERTY(TPropertyTypeFor) 미지원 타입
	FName Name;

	UPROPERTY(EditAnywhere)
	FColor Color;

	UPROPERTY(EditAnywhere)
	FVector DefaultQueryExtent;

	FNavDataConfig(float Radius = -1.f, float Height = -1.f)
		: FNavAgentProperties(Radius, Height)
		, Color(140, 255, 140, 164)
		, DefaultQueryExtent(FVector::ZeroVector)
	{
	}
	FNavDataConfig(const FNavDataConfig& Other) = default;
	FNavDataConfig& operator=(const FNavDataConfig& Other) = default;

	bool IsValid() const
	{
		return FNavAgentProperties::IsValid();
	}
};
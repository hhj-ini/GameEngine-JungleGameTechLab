#pragma once

#include "NavigationTypes.h"

class AActor;

struct FAIRequestID
{
private:
	static constexpr uint32 AnyRequestID = 0;
	static constexpr uint32 InvalidRequestID = uint32(-1);

	uint32 RequestID;

public:
	FAIRequestID(uint32 InRequestID = InvalidRequestID) : RequestID(InRequestID)
	{
	}

	inline bool IsEquivalent(uint32 OtherID) const
	{
		return OtherID != InvalidRequestID && this->IsValid() && (RequestID == OtherID || RequestID == AnyRequestID || OtherID == AnyRequestID);
	}

	inline bool IsEquivalent(FAIRequestID Other) const
	{
		return IsEquivalent(Other.RequestID);
	}

	inline bool IsValid() const
	{
		return RequestID != InvalidRequestID;
	}

	inline uint32 GetID() const { return RequestID; }

	void operator=(uint32 OtherID)
	{
		RequestID = OtherID;
	}

	operator uint32() const
	{
		return RequestID;
	}

	static const FAIRequestID AnyRequest;
	static const FAIRequestID CurrentRequest;
	static const FAIRequestID InvalidRequest;
};

inline const FAIRequestID FAIRequestID::AnyRequest(FAIRequestID::AnyRequestID);
inline const FAIRequestID FAIRequestID::CurrentRequest(FAIRequestID::AnyRequestID);
inline const FAIRequestID FAIRequestID::InvalidRequest(FAIRequestID::InvalidRequestID);

struct FAIMoveRequest
{
	FAIMoveRequest()
		: GoalActor(nullptr)
		, GoalLocation(INVALID_LOCATION)
		, bInitialized(false)
		, bMoveToActor(false)
		, bUsePathfinding(true)
		, bAllowPartialPath(true)
		, bRequireNavigableEndLocation(true)
		, bApplyCostLimitFromHeuristic(false)
		, bProjectGoalOnNavigation(true)
		, bStartFromPreviousPath(false)
		, bReachTestIncludesAgentRadius(true)
		, bReachTestIncludesGoalRadius(true)
		, bCanStrafe(false)
		, AcceptanceRadius(0.05f)
		, CostLimitFactor(FLT_MAX)
		, MinimumCostLimit(0.0f)
	{
	}

	FAIMoveRequest(const AActor* InGoalActor)
		: FAIMoveRequest()
	{
		SetGoalActor(InGoalActor);
	}

	FAIMoveRequest(const FVector& InGoalLocation)
		: FAIMoveRequest()
	{
		SetGoalLocation(InGoalLocation);
	}

	AActor* GetGoalActor() const { return bMoveToActor ? GoalActor : nullptr; }
	void SetGoalActor(const AActor* InGoalActor)
	{
		GoalActor = const_cast<AActor*>(InGoalActor);
		bMoveToActor = (InGoalActor != nullptr);
		bInitialized = (InGoalActor != nullptr);
	}

	FVector GetGoalLocation() const { return GoalLocation; }
	void SetGoalLocation(const FVector& InGoalLocation)
	{
		GoalLocation = InGoalLocation;
		GoalActor = nullptr;
		bMoveToActor = false;
		bInitialized = (InGoalLocation != INVALID_LOCATION);
	}

	bool IsValid() const { return bInitialized; }
	bool IsMoveToActorRequest() const { return bMoveToActor; }

	FAIMoveRequest& SetUsePathfinding(bool bInUsePathfinding) { bUsePathfinding = bInUsePathfinding; return *this; }
	bool IsUsingPathfinding() const { return bUsePathfinding; }

	FAIMoveRequest& SetAllowPartialPath(bool bInAllowPartial) { bAllowPartialPath = bInAllowPartial; return *this; }
	bool IsPathfindingAllowingPartial() const { return bAllowPartialPath; }

	FAIMoveRequest& SetRequireNavigableEndLocation(bool bInRequire) { bRequireNavigableEndLocation = bInRequire; return *this; }
	bool IsRequiringNavigableEndLocation() const { return bRequireNavigableEndLocation; }

	FAIMoveRequest& SetProjectGoalLocation(bool bInProject) { bProjectGoalOnNavigation = bInProject; return *this; }
	bool IsProjectingGoal() const { return bProjectGoalOnNavigation; }

	FAIMoveRequest& SetReachTestIncludesAgentRadius(bool bInInclude) { bReachTestIncludesAgentRadius = bInInclude; return *this; }
	bool IsReachTestIncludingAgentRadius() const { return bReachTestIncludesAgentRadius; }

	FAIMoveRequest& SetReachTestIncludesGoalRadius(bool bInInclude) { bReachTestIncludesGoalRadius = bInInclude; return *this; }
	bool IsReachTestIncludingGoalRadius() const { return bReachTestIncludesGoalRadius; }

	FAIMoveRequest& SetCanStrafe(bool bInCanStrafe) { bCanStrafe = bInCanStrafe; return *this; }
	bool CanStrafe() const { return bCanStrafe; }

	FAIMoveRequest& SetAcceptanceRadius(float Radius) { AcceptanceRadius = Radius; return *this; }
	float GetAcceptanceRadius() const { return AcceptanceRadius; }

	FAIMoveRequest& SetCostLimitFactor(float Factor) { CostLimitFactor = Factor; return *this; }
	float GetCostLimitFactor() const { return CostLimitFactor; }

	FAIMoveRequest& SetMinimumCostLimit(float Limit) { MinimumCostLimit = Limit; return *this; }
	float GetMinimumCostLimit() const { return MinimumCostLimit; }

	FAIMoveRequest& SetApplyCostLimitFromHeuristic(bool bInApply) { bApplyCostLimitFromHeuristic = bInApply; return *this; }
	bool IsApplyingCostLimitFromHeuristic() const { return bApplyCostLimitFromHeuristic; }

	FAIMoveRequest& SetStartFromPreviousPath(bool bInStart) { bStartFromPreviousPath = bInStart; return *this; }
	bool ShouldStartFromPreviousPath() const { return bStartFromPreviousPath; }

protected:
	AActor* GoalActor = nullptr;
	FVector GoalLocation;

	bool bInitialized;
	bool bMoveToActor;
	bool bUsePathfinding;
	bool bAllowPartialPath;
	bool bRequireNavigableEndLocation;
	bool bApplyCostLimitFromHeuristic;
	bool bProjectGoalOnNavigation;
	bool bStartFromPreviousPath;
	bool bReachTestIncludesAgentRadius;
	bool bReachTestIncludesGoalRadius;
	bool bCanStrafe;

	float AcceptanceRadius;
	float CostLimitFactor;
	float MinimumCostLimit;
};
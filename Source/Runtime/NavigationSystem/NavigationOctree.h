#pragma once

#include <functional>
#include <memory>
#include "Core/Types.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Math/EngineMath.h"
#include "Math/Box.h"

class INavRelevantInterface;

struct FNavigationOctreeElement
{
	INavRelevantInterface* SourceObject = nullptr;
	FBox Bounds{ FVector::ZeroVector, FVector::ZeroVector };

	FNavigationOctreeElement() = default;
	FNavigationOctreeElement(INavRelevantInterface* InSourceObject, const FBox& InBounds)
		: SourceObject(InSourceObject)
		, Bounds(InBounds)
	{
	}
};

class FNavigationOctree
{
public:
	static constexpr int32 MaxElementsPerLeaf = 16;
	static constexpr int32 MaxNodeDepth = 10;

	explicit FNavigationOctree(const FVector& Origin = FVector::ZeroVector, float Extent = 10000.0f);
	~FNavigationOctree() = default;

	FNavigationOctree(const FNavigationOctree&) = delete;
	FNavigationOctree& operator=(const FNavigationOctree&) = delete;
	FNavigationOctree(FNavigationOctree&&) = default;
	FNavigationOctree& operator=(FNavigationOctree&&) = default;

	void AddNode(INavRelevantInterface* Element);
	void RemoveNode(const INavRelevantInterface* Element);
	void UpdateNode(INavRelevantInterface* Element);

	bool ContainsNode(const INavRelevantInterface* Element) const;
	uint32 GetNumElements() const { return ObjectToNode.Num(); }
	const FBox& GetRootBounds() const { return Root->Bounds; }

	void FindElementsWithBoundsTest(
		const FBox& QueryBox,
		const std::function<void(const FNavigationOctreeElement&)>& Func) const;

	void FindElementsWithBoundsTest(
		const FBox& QueryBox,
		TArray<INavRelevantInterface*>& OutElements) const;

	void Reset();

private:
	struct FNode
	{
		FBox Bounds{ FVector::ZeroVector, FVector::ZeroVector };
		TArray<FNavigationOctreeElement> Elements;
		std::unique_ptr<FNode> Children[8];
		int32 Depth = 0;

		FNode() = default;
		FNode(const FBox& InBounds, int32 InDepth)
			: Bounds(InBounds)
			, Depth(InDepth)
		{
		}

		bool IsLeaf() const { return Children[0] == nullptr; }
	};

	void InsertIntoNode(FNode& Node, const FNavigationOctreeElement& Element);
	void Subdivide(FNode& Node);
	void QueryNode(
		const FNode& Node,
		const FBox& QueryBox,
		const std::function<void(const FNavigationOctreeElement&)>& Func,
		bool bIsRoot) const;

private:
	FVector RootOrigin = FVector::ZeroVector;
	float RootExtent = 10000.0f;
	std::unique_ptr<FNode> Root;
	TMap<const INavRelevantInterface*, FNode*> ObjectToNode;
};

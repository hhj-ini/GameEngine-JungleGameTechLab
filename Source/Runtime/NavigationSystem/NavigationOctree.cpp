#include "EnginePCH.h"
#include "NavigationOctree.h"
#include "NavRelevantInterface.h"

namespace
{
	bool IsValidBox(const FBox& Box)
	{
		return Box.Min.X <= Box.Max.X
			&& Box.Min.Y <= Box.Max.Y
			&& Box.Min.Z <= Box.Max.Z;
	}

	bool BoxesIntersect(const FBox& A, const FBox& B)
	{
		return A.Min.X <= B.Max.X && A.Max.X >= B.Min.X
			&& A.Min.Y <= B.Max.Y && A.Max.Y >= B.Min.Y
			&& A.Min.Z <= B.Max.Z && A.Max.Z >= B.Min.Z;
	}

	bool BoxContains(const FBox& Outer, const FBox& Inner)
	{
		return Outer.Min.X <= Inner.Min.X && Outer.Max.X >= Inner.Max.X
			&& Outer.Min.Y <= Inner.Min.Y && Outer.Max.Y >= Inner.Max.Y
			&& Outer.Min.Z <= Inner.Min.Z && Outer.Max.Z >= Inner.Max.Z;
	}

	FBox ComputeChildBounds(const FBox& ParentBounds, int32 OctantIndex)
	{
		const FVector Center = (ParentBounds.Min + ParentBounds.Max) * 0.5f;

		FBox ChildBounds;
		ChildBounds.Min.X = (OctantIndex & 1) ? Center.X : ParentBounds.Min.X;
		ChildBounds.Max.X = (OctantIndex & 1) ? ParentBounds.Max.X : Center.X;

		ChildBounds.Min.Y = (OctantIndex & 2) ? Center.Y : ParentBounds.Min.Y;
		ChildBounds.Max.Y = (OctantIndex & 2) ? ParentBounds.Max.Y : Center.Y;

		ChildBounds.Min.Z = (OctantIndex & 4) ? Center.Z : ParentBounds.Min.Z;
		ChildBounds.Max.Z = (OctantIndex & 4) ? ParentBounds.Max.Z : Center.Z;

		return ChildBounds;
	}

	FBox MakeRootBox(const FVector& Origin, float Extent)
	{
		const FVector HalfExtent(Extent, Extent, Extent);
		return FBox{ Origin - HalfExtent, Origin + HalfExtent };
	}
}

FNavigationOctree::FNavigationOctree(const FVector& Origin, float Extent)
	: RootOrigin(Origin)
	, RootExtent(Extent)
	, Root(std::make_unique<FNode>(MakeRootBox(Origin, Extent), 0))
{
}

void FNavigationOctree::AddNode(INavRelevantInterface* Element)
{
	if (!Element || !Element->IsNavigationRelevant())
	{
		return;
	}

	if (ObjectToNode.Contains(Element))
	{
		RemoveNode(Element);
	}

	const FBox Bounds = Element->GetNavigationBounds();
	if (!IsValidBox(Bounds))
	{
		return;
	}

	InsertIntoNode(*Root, FNavigationOctreeElement(Element, Bounds));
}

void FNavigationOctree::RemoveNode(const INavRelevantInterface* Element)
{
	if (!Element)
	{
		return;
	}

	FNode** FoundNodePtr = ObjectToNode.Find(Element);
	if (!FoundNodePtr || !(*FoundNodePtr))
	{
		return;
	}

	FNode* Node = *FoundNodePtr;
	TArray<FNavigationOctreeElement>& Elements = Node->Elements;
	for (int32 i = 0; i < Elements.Num(); ++i)
	{
		if (Elements[i].SourceObject == Element)
		{
			const int32 LastIndex = Elements.Num() - 1;
			if (i != LastIndex)
			{
				Elements[i] = Elements[LastIndex];
			}
			Elements.Pop();
			break;
		}
	}

	ObjectToNode.Remove(Element);
}

void FNavigationOctree::UpdateNode(INavRelevantInterface* Element)
{
	if (!Element)
	{
		return;
	}

	RemoveNode(Element);

	if (Element->IsNavigationRelevant())
	{
		AddNode(Element);
	}
}

bool FNavigationOctree::ContainsNode(const INavRelevantInterface* Element) const
{
	return Element != nullptr && ObjectToNode.Contains(Element);
}

void FNavigationOctree::FindElementsWithBoundsTest(
	const FBox& QueryBox,
	const std::function<void(const FNavigationOctreeElement&)>& Func) const
{
	if (!Root || !Func || !IsValidBox(QueryBox))
	{
		return;
	}

	QueryNode(*Root, QueryBox, Func, true);
}

void FNavigationOctree::FindElementsWithBoundsTest(
	const FBox& QueryBox,
	TArray<INavRelevantInterface*>& OutElements) const
{
	FindElementsWithBoundsTest(QueryBox, [&OutElements](const FNavigationOctreeElement& Elem)
	{
		if (Elem.SourceObject)
		{
			OutElements.Add(Elem.SourceObject);
		}
	});
}

void FNavigationOctree::Reset()
{
	ObjectToNode.Reset();
	Root = std::make_unique<FNode>(MakeRootBox(RootOrigin, RootExtent), 0);
}

void FNavigationOctree::InsertIntoNode(FNode& Node, const FNavigationOctreeElement& Element)
{
	if (!Node.IsLeaf())
	{
		for (int32 i = 0; i < 8; ++i)
		{
			if (BoxContains(Node.Children[i]->Bounds, Element.Bounds))
			{
				InsertIntoNode(*Node.Children[i], Element);
				return;
			}
		}

		Node.Elements.Add(Element);
		ObjectToNode.Add(Element.SourceObject, &Node);
		return;
	}

	Node.Elements.Add(Element);
	ObjectToNode.Add(Element.SourceObject, &Node);

	if (Node.Elements.Num() > MaxElementsPerLeaf && Node.Depth < MaxNodeDepth)
	{
		Subdivide(Node);
	}
}

void FNavigationOctree::Subdivide(FNode& Node)
{
	for (int32 i = 0; i < 8; ++i)
	{
		Node.Children[i] = std::make_unique<FNode>(ComputeChildBounds(Node.Bounds, i), Node.Depth + 1);
	}

	TArray<FNavigationOctreeElement> ExistingElements = std::move(Node.Elements);
	Node.Elements.Reset();

	for (const FNavigationOctreeElement& Elem : ExistingElements)
	{
		bool bMovedToChild = false;
		for (int32 i = 0; i < 8; ++i)
		{
			if (BoxContains(Node.Children[i]->Bounds, Elem.Bounds))
			{
				InsertIntoNode(*Node.Children[i], Elem);
				bMovedToChild = true;
				break;
			}
		}

		if (!bMovedToChild)
		{
			Node.Elements.Add(Elem);
			ObjectToNode.Add(Elem.SourceObject, &Node);
		}
	}
}

void FNavigationOctree::QueryNode(
	const FNode& Node,
	const FBox& QueryBox,
	const std::function<void(const FNavigationOctreeElement&)>& Func,
	bool bIsRoot) const
{
	if (!bIsRoot && !BoxesIntersect(Node.Bounds, QueryBox))
	{
		return;
	}

	for (const FNavigationOctreeElement& Elem : Node.Elements)
	{
		if (BoxesIntersect(Elem.Bounds, QueryBox))
		{
			Func(Elem);
		}
	}

	if (!Node.IsLeaf())
	{
		for (int32 i = 0; i < 8; ++i)
		{
			QueryNode(*Node.Children[i], QueryBox, Func, false);
		}
	}
}

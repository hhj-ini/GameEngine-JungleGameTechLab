#include "EnginePCH.h"
#include "FbxImporter.h"
#include "FbxAssetBake.h"
#include "FbxPath.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#ifndef WITH_FBX_SDK
#define WITH_FBX_SDK 0
#endif

#if WITH_FBX_SDK
#include <fbxsdk.h>

namespace
{
FString Lower(FString S) { for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return S; }

FString NodePath(FbxNode* Node)
{
	if (!Node || !Node->GetParent()) return "/";
	FString Name = Node->GetName();
	int Occurrence = 0;
	for (int I = 0; I < Node->GetParent()->GetChildCount(); ++I)
	{
		FbxNode* Sibling = Node->GetParent()->GetChild(I);
		if (Sibling == Node) break;
		if (Name == Sibling->GetName()) ++Occurrence;
	}
	return NodePath(Node->GetParent()) + Name + "[" + std::to_string(Occurrence) + "]/";
}

bool HasAttribute(FbxNode* Node, FbxNodeAttribute::EType Type)
{
	for (int I = 0; Node && I < Node->GetNodeAttributeCount(); ++I)
		if (Node->GetNodeAttributeByIndex(I)->GetAttributeType() == Type) return true;
	return false;
}

bool IsCompensation(FbxCluster* Cluster)
{
	return Cluster && !std::strcmp(Cluster->GetUserDataID(), "Maya_ClusterHint") &&
		!std::strcmp(Cluster->GetUserData(), "CompensationCluster");
}

// UE FFbxScene::Internal_GetRootSkeleton의 상향 경계와 Blender Armature 예외를 따른다.
FbxNode* FindRoot(FbxScene* Scene, FbxNode* Link, bool bBlender)
{
	FbxNode* Root = Link;
	while (Root && Root->GetParent() && Root->GetParent() != Scene->GetRootNode())
	{
		FbxNode* Parent = Root->GetParent();
		FbxNodeAttribute* Attribute = Parent->GetNodeAttribute();
		if (!Attribute) break;
		const auto Type = Attribute->GetAttributeType();
		const bool bArmature = bBlender && Lower(Parent->GetName()) == "armature" &&
			(!Parent->GetParent() || Parent->GetParent() == Scene->GetRootNode());
		if (Type != FbxNodeAttribute::eSkeleton && Type != FbxNodeAttribute::eMesh &&
			(Type != FbxNodeAttribute::eNull || bArmature)) break;
		if (Type == FbxNodeAttribute::eMesh && static_cast<FbxMesh*>(Attribute)->GetDeformerCount(FbxDeformer::eSkin)) break;
		Root = Parent;
	}
	return Root;
}

bool DescendsFrom(FbxNode* Node, FbxNode* Root)
{
	for (; Node; Node = Node->GetParent()) if (Node == Root) return true;
	return false;
}

bool CollisionName(FString Name)
{
	Name = Lower(Name);
	// 후속 충돌 임포트는 이 분류에서 별도 데이터 경로로 연결한다.
	for (const char* Prefix : { "ucx_", "ubx_", "usp_", "ucp_", "mcdcX_" })
		if (Name.starts_with(Lower(Prefix))) return true;
	return false;
}

FbxAMatrix Geometry(FbxNode* Node)
{
	FbxAMatrix Out;
	Out.SetT(Node->GetGeometricTranslation(FbxNode::eSourcePivot));
	Out.SetR(Node->GetGeometricRotation(FbxNode::eSourcePivot));
	Out.SetS(Node->GetGeometricScaling(FbxNode::eSourcePivot));
	return Out;
}

FVector Reflect(const FbxVector4& V) { return FVector(static_cast<float>(V[0]), static_cast<float>(-V[1]), static_cast<float>(V[2])); }

FMatrix EngineMatrix(const FbxAMatrix& M, double UnitScale, bool bEngineInput = true)
{
	const FbxVector4 O = M.MultT(FbxVector4(0, 0, 0));
	const FVector X = Reflect(M.MultT(FbxVector4(1, 0, 0)) - O);
	const FVector Y = Reflect(M.MultT(FbxVector4(0, 1, 0)) - O) * (bEngineInput ? -1.f : 1.f);
	const FVector Z = Reflect(M.MultT(FbxVector4(0, 0, 1)) - O);
	const FVector T = Reflect(O) * static_cast<float>(UnitScale);
	return FMatrix(X.X, X.Y, X.Z, 0, Y.X, Y.Y, Y.Z, 0, Z.X, Z.Y, Z.Z, 0, T.X, T.Y, T.Z, 1);
}

bool FiniteMatrix(const FMatrix& M)
{
	for (int R = 0; R < 4; ++R) for (int C = 0; C < 4; ++C) if (!std::isfinite(M.M[R][C])) return false;
	return std::abs(M.Determinant()) > 1.e-12f;
}

bool Near(const FbxAMatrix& A, const FbxAMatrix& B)
{
	for (int R = 0; R < 4; ++R) for (int C = 0; C < 4; ++C)
		if (std::abs(A.Get(R, C) - B.Get(R, C)) > 1.e-4 * (1 + std::abs(A.Get(R, C)))) return false;
	return true;
}

struct FMeshItem
{
	FbxNode* Node = nullptr;
	FbxMesh* Mesh = nullptr;
	FbxNode* Rig = nullptr;
	FbxNode* LODGroupNode = nullptr;
	FString UnitKey;
	FString Label;
	int LOD = -1;
};

struct FRig
{
	FbxNode* Root = nullptr;
	std::set<FbxNode*> Needed;
	std::vector<FbxNode*> Bones;
	std::unordered_map<FbxNode*, uint16> Indices;
	FReferenceSkeleton Reference;
	FbxAMatrix ParentBind;
	FString Key;
};

struct FOutputGroup
{
	FString Identity;
	FString Label;
	FbxNode* Root = nullptr;
	std::vector<FMeshItem*> Items;
};

struct FCornerKey
{
	int CP;
	FVertex Vertex;
	bool operator==(const FCornerKey& Other) const { return CP == Other.CP && !std::memcmp(&Vertex, &Other.Vertex, sizeof(Vertex)); }
};
struct FCornerHash
{
	size_t operator()(const FCornerKey& Key) const
	{
		uint64 Hash = static_cast<uint32>(Key.CP);
		for (size_t I = 0; I < sizeof(FVertex); ++I) Hash = (Hash ^ reinterpret_cast<const uint8*>(&Key.Vertex)[I]) * 1099511628211ull;
		return Hash;
	}
};

class FImport
{
public:
	FbxScene* Scene;
	FFbxImportOptions Options;
	FString SourceKey;
	fs::path Source;
	double UnitScale = 1;
	bool bBlender = false;
	TArray<FFbxAssetData>& Output;
	TArray<FString>& Warnings;
	FString& Error;
	std::vector<FMeshItem> Meshes;
	std::map<FString, FRig> Rigs;
	std::unordered_map<FbxNode*, FbxAMatrix> ClusterBones;
	std::unordered_map<FbxMesh*, FbxAMatrix> ClusterMeshes;
	std::unordered_map<FbxNode*, FbxAMatrix> BindCache;
	std::unordered_map<FbxSurfaceMaterial*, FString> Materials;
	std::unordered_map<FString, FString> Textures;
	std::unordered_map<FString, FString> FileOwners;
	std::unordered_set<FString> Warned;
	std::vector<FbxPose*> Poses;

	FImport(FbxScene* S, const FFbxImportOptions& O, const FString& K, const fs::path& P,
		TArray<FFbxAssetData>& Out, TArray<FString>& W, FString& E)
		: Scene(S), Options(O), SourceKey(K), Source(P), Output(Out), Warnings(W), Error(E) {}

	void Warn(const FString& Message) { if (Warned.insert(Message).second) Warnings.Add(Message); }
	FString MakeKey(const char* Prefix, const FString& Label, const FString& Identity);
	FFbxAssetData Data(EFbxAssetType Type, const FString& Key, const FString& Identity)
	{
		FFbxAssetData Out; Out.Type = Type; Out.Key = Key; Out.SourcePath = SourceKey; Out.SourceObject = Identity; Out.Options = Options; return Out;
	}
	void Gather(FbxNode* Node, bool bParentVisible, FbxNode* LODGroup = nullptr, int LOD = -1);
	void FindRigs();
	void PreparePoses();
	bool PoseMatrix(FbxPose* Pose, FbxNode* Node, FbxAMatrix& Out);
	FbxAMatrix Bind(FbxNode* Node);
	FbxAMatrix MeshBind(const FMeshItem& Item);
	bool BuildRig(FRig& Rig);
	FString Material(FbxSurfaceMaterial* SourceMaterial, const FString& FirstUV);
	FString Texture(FbxProperty Property, const FString& FirstUV);
	bool CookMesh(const FOutputGroup& Group);
	bool AppendMesh(const FMeshItem& Item, FFbxAssetData& Asset, int LOD, std::map<uint32, std::vector<uint32>>& Sections);
	void LODThresholds(const FOutputGroup& Group, FFbxAssetData& Asset);
	bool Run();
};

FString FImport::MakeKey(const char* Prefix, const FString& Label, const FString& Identity)
{
	const FString Base = FString(Prefix) + "_" + FbxPath::FileName(FbxPath::ToString(Source.stem())) + "_" + FbxPath::FileName(Label);
	FString Candidate = FbxPath::ToString(Source.parent_path() / FbxPath::FromString(Base + ".fbxbin"));
	FString Key;
	if (!FbxPath::GetAssetKey(Candidate, Key, Error, false)) return {};
	bool Conflict = false;
	if (auto It = FileOwners.find(Lower(Key)); It != FileOwners.end()) Conflict = It->second != Identity;
	if (fs::exists(FbxPath::FromString(Candidate)))
	{
		FString PreviousSource, PreviousObject;
		// 읽을 수 없는 파일은 덮어쓰지 않고 별도 안정 이름을 선택한다.
		if (!FFbxAssetBake::ReadSourceIdentity(Candidate, PreviousSource, PreviousObject)) Conflict = true;
		else Conflict |= Lower(PreviousSource) != Lower(SourceKey) || PreviousObject != Identity;
	}
	if (Conflict)
	{
		std::ostringstream Hash; Hash << std::hex << FbxPath::StableHash(SourceKey + "/" + Identity);
		Candidate = FbxPath::ToString(Source.parent_path() / FbxPath::FromString(Base + "_" + Hash.str() + ".fbxbin"));
		if (!FbxPath::GetAssetKey(Candidate, Key, Error, false)) return {};
		if (fs::exists(FbxPath::FromString(Candidate)))
		{
			FString PreviousSource, PreviousObject;
			if (!FFbxAssetBake::ReadSourceIdentity(Candidate, PreviousSource, PreviousObject) ||
				Lower(PreviousSource) != Lower(SourceKey) || PreviousObject != Identity) { Error = "Output identity collision: " + Key; return {}; }
		}
	}
	FileOwners[Lower(Key)] = Identity;
	return Key;
}

void FImport::Gather(FbxNode* Node, bool ParentVisible, FbxNode* Group, int LOD)
{
	const bool Visible = Node->Visibility.Get() > 0 && (!Node->VisibilityInheritance.Get() || ParentVisible);
	for (int A = 0; A < Node->GetNodeAttributeCount(); ++A)
	{
		auto* Attribute = Node->GetNodeAttributeByIndex(A);
		if (Attribute->GetAttributeType() != FbxNodeAttribute::eMesh || !Visible || CollisionName(Node->GetName())) continue;
		auto* Mesh = static_cast<FbxMesh*>(Attribute);
		FMeshItem Item; Item.Node = Node; Item.Mesh = Mesh; Item.LODGroupNode = Group; Item.LOD = LOD;
		Item.Label = Group ? Group->GetName() : Node->GetName();
		Item.UnitKey = Group ? NodePath(Group) : NodePath(Node) + "Mesh[" + std::to_string(A) + "]";
		if (!Group)
		{
			std::smatch Match;
			const FString Name = Node->GetName();
			if (std::regex_match(Name, Match, std::regex("(.+)_LOD([0-9]+)", std::regex::icase)))
			{
				Item.Label = Match[1].str();
				Item.UnitKey = NodePath(Node->GetParent()) + "NamedLOD/" + Item.Label;
				try { Item.LOD = std::stoi(Match[2].str()); } catch (...) { Item.LOD = 4; }
			}
		}
		if (Item.LOD < 4) Meshes.push_back(std::move(Item));
		else Warn("LOD4 and later geometry is omitted: " + Item.UnitKey);
	}
	const bool NewGroup = !Group && HasAttribute(Node, FbxNodeAttribute::eLODGroup);
	for (int I = 0; I < Node->GetChildCount(); ++I)
		Gather(Node->GetChild(I), Visible, NewGroup ? Node : Group, NewGroup ? I : LOD);
}

void FImport::FindRigs()
{
	std::set<FbxNode*> Links;
	for (int N = 0; N < Scene->GetNodeCount(); ++N)
	{
		FbxNode* Node = Scene->GetNode(N);
		if (HasAttribute(Node, FbxNodeAttribute::eSkeleton)) Links.insert(Node);
	}
	for (auto& Item : Meshes)
	{
		for (int D = 0; D < Item.Mesh->GetDeformerCount(FbxDeformer::eSkin); ++D)
		{
			auto* Skin = static_cast<FbxSkin*>(Item.Mesh->GetDeformer(D, FbxDeformer::eSkin));
			if (D) Warn("Additional Skin deformers are ignored, matching the mesh influence import path: " + NodePath(Item.Node));
			if (Skin->GetSkinningType() != FbxSkin::eLinear && Skin->GetSkinningType() != FbxSkin::eRigid)
				Warn("DQ/Blend skinning is imported as Linear: " + NodePath(Item.Node));
			for (int C = 0; C < Skin->GetClusterCount(); ++C)
			{
				FbxCluster* Cluster = Skin->GetCluster(C);
				if (!Cluster || !Cluster->GetLink() || IsCompensation(Cluster)) continue;
				FbxNode* Link = Cluster->GetLink(); Links.insert(Link);
				FbxAMatrix B, M; Cluster->GetTransformLinkMatrix(B); Cluster->GetTransformMatrix(M);
				if (auto It = ClusterBones.find(Link); It != ClusterBones.end())
				{ if (!Near(It->second, B)) Warn("Conflicting bind matrices; the selected UE-style bind pose is retained: " + NodePath(Link)); }
				else ClusterBones.emplace(Link, B);
				if (auto It = ClusterMeshes.find(Item.Mesh); It != ClusterMeshes.end())
				{ if (!Near(It->second, M)) Warn("Conflicting mesh bind matrices; first Cluster fallback retained: " + NodePath(Item.Node)); }
				else ClusterMeshes.emplace(Item.Mesh, M);
				if (D == 0)
				{
					FbxNode* Root = FindRoot(Scene, Link, bBlender);
					if (Item.Rig && Item.Rig != Root) { Error = "One mesh references incompatible rig roots: " + NodePath(Item.Node); return; }
					Item.Rig = Root;
				}
			}
		}
	}
	for (FbxNode* Link : Links)
	{
		FbxNode* Root = FindRoot(Scene, Link, bBlender);
		if (!Root || Root == Scene->GetRootNode()) continue;
		auto& Rig = Rigs[NodePath(Root)]; Rig.Root = Root;
		for (FbxNode* N = Link; N && DescendsFrom(N, Root); N = N->GetParent()) Rig.Needed.insert(N);
	}
	for (auto& Item : Meshes)
	{
		if (!Item.Rig)
		{
			for (auto& [Path, Rig] : Rigs)
				if (DescendsFrom(Item.Node, Rig.Root) && (!Item.Rig || DescendsFrom(Rig.Root, Item.Rig))) Item.Rig = Rig.Root;
		}
		if (Item.Rig)
		{
			auto& Rig = Rigs[NodePath(Item.Rig)]; Rig.Root = Item.Rig;
			if (!Item.Mesh->GetDeformerCount(FbxDeformer::eSkin))
				for (FbxNode* N = Item.Node; N && DescendsFrom(N, Rig.Root); N = N->GetParent()) Rig.Needed.insert(N);
		}
	}
}

void FImport::PreparePoses()
{
	if (!Scene->GetPoseCount()) Scene->GetFbxManager()->CreateMissingBindPoses(Scene);
	for (int I = 0; I < Scene->GetPoseCount(); ++I)
	{
		FbxPose* Pose = Scene->GetPose(I);
		if (Pose && Pose->IsBindPose()) Poses.push_back(Pose);
	}
	if (Poses.empty() && !Rigs.empty()) Warn("No usable BindPose; Cluster bind matrices and evaluated reference transforms are used");
}

bool FImport::PoseMatrix(FbxPose* Pose, FbxNode* Node, FbxAMatrix& Out)
{
	const int Index = Pose->Find(Node);
	if (Index < 0) return false;
	// UE RetrievePoseFromBindPose는 리그 전체의 Pose 하나를 고정하지 않고 노드마다 검증한다.
	FbxArray<FbxNode*> Ancestors, Deformers, DeformerAncestors, Wrong;
	bool Valid = Pose->IsValidBindPoseVerbose(Node, Ancestors, Deformers, DeformerAncestors, Wrong, 1.e-4);
	if (!Valid)
	{
		for (int A = 0; A < Ancestors.GetCount(); ++A)
			Pose->Add(Ancestors[A], Ancestors[A]->EvaluateGlobalTransform(FBXSDK_TIME_ZERO));
		Valid = Pose->IsValidBindPose(Node);
		if (!Valid)
		{
			FbxNode* Parent = Node->GetParent();
			for (; Parent; Parent = Parent->GetParent())
				if (auto* Attribute = Parent->GetNodeAttribute(); Attribute && Attribute->GetAttributeType() == FbxNodeAttribute::eNull) break;
			Valid = Parent && Pose->IsValidBindPose(Parent);
		}
	}
	if (!Valid) return false;
	const FbxMatrix& Matrix = Pose->GetMatrix(Index);
	for (int R = 0; R < 4; ++R) Out.SetRow(R, Matrix.GetRow(R));
	if (Pose->IsLocalMatrix(Index)) Out = Bind(Node->GetParent()) * Out;
	return true;
}

FbxAMatrix FImport::Bind(FbxNode* Node)
{
	if (!Node || Node == Scene->GetRootNode()) return FbxAMatrix();
	if (auto It = BindCache.find(Node); It != BindCache.end()) return It->second;
	FbxAMatrix Result;
	bool Found = false;
	for (FbxPose* Pose : Poses)
	{
		FbxAMatrix Candidate;
		if (!PoseMatrix(Pose, Node, Candidate)) continue;
		if (Found) { if (!Near(Result, Candidate)) Warn("Multiple BindPoses differ; first valid pose retained: " + NodePath(Node)); }
		else { Result = Candidate; Found = true; }
	}
	if (auto It = ClusterBones.find(Node); It != ClusterBones.end())
	{
		if (Found && !Near(Result, It->second)) Warn("BindPose and Cluster differ; BindPose retained: " + NodePath(Node));
		if (!Found) { Result = It->second; Found = true; }
	}
	if (!Found) Result = Node->EvaluateGlobalTransform(FBXSDK_TIME_ZERO);
	BindCache.emplace(Node, Result);
	return Result;
}

FbxAMatrix FImport::MeshBind(const FMeshItem& Item)
{
	for (FbxPose* Pose : Poses)
	{
		FbxAMatrix Result;
		if (PoseMatrix(Pose, Item.Node, Result))
		{
			if (auto It = ClusterMeshes.find(Item.Mesh); It != ClusterMeshes.end() && !Near(Result, It->second))
				Warn("Mesh BindPose and Cluster differ; BindPose retained: " + NodePath(Item.Node));
			return Result;
		}
	}
	if (auto It = ClusterMeshes.find(Item.Mesh); It != ClusterMeshes.end()) return It->second;
	return Bind(Item.Node);
}

bool FImport::BuildRig(FRig& Rig)
{
	Rig.ParentBind = Bind(Rig.Root->GetParent());
	const FbxAMatrix FrameInverse = Options.bBakeSkeletalMeshes ? FbxAMatrix() : Rig.ParentBind.Inverse();
	if (!FiniteMatrix(EngineMatrix(Rig.ParentBind, UnitScale))) { Error = "Singular rig parent bind transform"; return false; }
	std::function<bool(FbxNode*, int)> Visit = [&](FbxNode* Node, int Parent)
	{
		if (!Rig.Needed.contains(Node)) return true;
		if (Rig.Bones.size() >= 65536) { Error = "More than 65536 bones in a rig"; return false; }
		const uint16 Index = static_cast<uint16>(Rig.Bones.size());
		Rig.Bones.push_back(Node); Rig.Indices[Node] = Index;
		const FbxAMatrix Global = FrameInverse * Bind(Node);
		const FbxAMatrix Local = Parent < 0 ? Global : (FrameInverse * Bind(Rig.Bones[Parent])).Inverse() * Global;
		const FMatrix Converted = EngineMatrix(Local, UnitScale);
		if (!FiniteMatrix(Converted)) { Error = "Invalid bind transform: " + NodePath(Node); return false; }
		const FbxQuaternion Q = Local.GetQ();
		const FVector Translation = Reflect(Local.GetT()) * static_cast<float>(UnitScale);
		const FbxVector4 S = Local.GetS();
		FTransform Transform(FQuat(static_cast<float>(Q[0]), static_cast<float>(-Q[1]), static_cast<float>(Q[2]), static_cast<float>(-Q[3])).Normalized().ToFRotator(),
			Translation, FVector(static_cast<float>(S[0]), static_cast<float>(S[1]), static_cast<float>(S[2])));
		const FMatrix Rebuilt = Transform.GetLocalMatrix();
		bool Difference = false;
		for (int R = 0; R < 4; ++R) for (int C = 0; C < 4; ++C)
			Difference |= std::abs(Rebuilt.M[R][C] - Converted.M[R][C]) > 1.e-3f * (1 + std::abs(Converted.M[R][C]));
		if (Difference) Warn("Bone transform is approximated as TRS: " + NodePath(Node));
		Rig.Reference.RefBoneInfo.Add({ Node->GetName(), Parent });
		Rig.Reference.RefBonePose.Add(Transform);
		for (int C = 0; C < Node->GetChildCount(); ++C) if (!Visit(Node->GetChild(C), Index)) return false;
		return true;
	};
	if (!Visit(Rig.Root, -1) || !Rig.Reference.Validate(Error)) return false;
	Rig.Key = MakeKey("SKEL", Rig.Root->GetName(), "Skeleton:" + NodePath(Rig.Root));
	if (Rig.Key.empty()) return false;
	auto Asset = Data(EFbxAssetType::Skeleton, Rig.Key, "Skeleton:" + NodePath(Rig.Root));
	Asset.RefSkeleton = Rig.Reference;
	Output.Add(std::move(Asset));
	return true;
}

FString FImport::Texture(FbxProperty Property, const FString& FirstUV)
{
	if (!Property.IsValid()) return {};
	if (Property.GetSrcObjectCount<FbxLayeredTexture>()) Warn("Layered textures are not converted: " + FString(Property.GetNameAsCStr()));
	if (!Property.GetSrcObjectCount<FbxFileTexture>()) return {};
	if (Property.GetSrcObjectCount<FbxFileTexture>() > 1) Warn("Only the first texture connection is used: " + FString(Property.GetNameAsCStr()));
	auto* T = Property.GetSrcObject<FbxFileTexture>(0);
	const FString UV = T->UVSet.Get().Buffer();
	if (!UV.empty() && UV != FirstUV) Warn("Texture uses another UV set; rebuild it for UV0: " + FString(T->GetName()));
	if (std::abs(T->GetTranslationU()) > 1.e-8 || std::abs(T->GetTranslationV()) > 1.e-8 ||
		std::abs(T->GetScaleU() - 1) > 1.e-8 || std::abs(T->GetScaleV() - 1) > 1.e-8 ||
		std::abs(T->GetRotationU()) > 1.e-8 || std::abs(T->GetRotationV()) > 1.e-8 || std::abs(T->GetRotationW()) > 1.e-8)
		Warn("Texture UV transform ignored; rebuild the texture for UV0: " + FString(T->GetName()));
	std::vector<fs::path> Candidates;
	if (T->GetFileName()[0]) Candidates.push_back(FbxPath::FromString(T->GetFileName()));
	if (T->GetRelativeFileName()[0]) Candidates.push_back(Source.parent_path() / FbxPath::FromString(T->GetRelativeFileName()));
	if (T->GetFileName()[0]) Candidates.push_back(Source.parent_path() / FbxPath::FromString(T->GetFileName()).filename());
	FString SourceTexture;
	for (auto Candidate : Candidates)
	{
		if (!Candidate.is_absolute()) Candidate = Source.parent_path() / Candidate;
		if (fs::is_regular_file(Candidate)) { SourceTexture = FbxPath::ToString(Candidate); break; }
	}
	if (SourceTexture.empty()) { Error = "Texture file not found: " + FString(T->GetFileName()); return {}; }
	FString TextureKey;
	if (!FbxPath::GetAssetKey(SourceTexture, TextureKey, Error)) return {};
	if (auto It = Textures.find(Lower(TextureKey)); It != Textures.end()) return It->second;
	FImageData Image = ImageLoader::LoadAuto(SourceTexture);
	if (!Image.IsValid()) { Error = "Texture format is not supported by the existing image loader: " + SourceTexture; return {}; }
	// 임시 내장 경로 대신 소스 FBX 안의 논리 이름으로 출력 이름을 고정한다.
	int TextureIndex = 0;
	for (; TextureIndex < Scene->GetTextureCount() && Scene->GetTexture(TextureIndex) != T; ++TextureIndex) {}
	FString Identity = "Texture:" + FString(T->GetName()) + "[" + std::to_string(TextureIndex) + "]/" + FbxPath::ToString(FbxPath::FromString(T->GetFileName()).filename());
	const FString Key = MakeKey("T", T->GetName(), Identity);
	if (Key.empty()) return {};
	auto Asset = Data(EFbxAssetType::Texture2D, Key, Identity); Asset.Texture = std::move(Image);
	Output.Add(std::move(Asset)); Textures[Lower(TextureKey)] = Key;
	return Key;
}

FString FImport::Material(FbxSurfaceMaterial* M, const FString& UV)
{
	if (!M) return "DefaultMaterial";
	if (auto It = Materials.find(M); It != Materials.end()) return It->second;
	int SourceIndex = 0;
	for (; SourceIndex < Scene->GetMaterialCount() && Scene->GetMaterial(SourceIndex) != M; ++SourceIndex) {}
	const FString Identity = "Material:" + FString(M->GetName()) + "[" + std::to_string(SourceIndex) + "]";
	const FString Key = MakeKey("M", M->GetName(), Identity);
	if (Key.empty()) return {};
	auto Asset = Data(EFbxAssetType::Material, Key, Identity);
	if (auto* Lambert = FbxCast<FbxSurfaceLambert>(M))
	{
		const FbxDouble3 Color = Lambert->Diffuse.Get();
		const double Factor = Lambert->DiffuseFactor.Get();
		Asset.Material.BaseColor = FVector4(static_cast<float>(Color[0] * Factor), static_cast<float>(Color[1] * Factor),
			static_cast<float>(Color[2] * Factor), static_cast<float>(std::clamp(1. - Lambert->TransparencyFactor.Get(), 0., 1.)));
		Asset.Material.ShadingModel = ELightingModel::Lambert;
	}
	else Warn("Unsupported material model; engine default used: " + FString(M->GetName()));
	if (auto* Phong = FbxCast<FbxSurfacePhong>(M))
	{
		Asset.Material.ShadingModel = ELightingModel::BlinnPhong;
		Asset.Material.Shininess = static_cast<float>(std::max(0., Phong->Shininess.Get()));
	}
	Asset.Material.DiffuseTexture = Texture(M->FindProperty(FbxSurfaceMaterial::sDiffuse), UV);
	if (!Error.empty()) return {};
	Asset.Material.NormalTexture = Texture(M->FindProperty(FbxSurfaceMaterial::sNormalMap), UV);
	if (!Error.empty()) return {};
	if (Asset.Material.NormalTexture.empty()) Asset.Material.NormalTexture = Texture(M->FindProperty(FbxSurfaceMaterial::sBump), UV);
	if (!Error.empty()) return {};
	Output.Add(std::move(Asset)); Materials[M] = Key;
	return Key;
}

bool FImport::AppendMesh(const FMeshItem& Item, FFbxAssetData& Asset, int LODIndex, std::map<uint32, std::vector<uint32>>& Sections)
{
	auto& LOD = Asset.LODs[LODIndex]; auto& Mesh = LOD.MeshData;
	FRig* Rig = Item.Rig ? &Rigs.at(NodePath(Item.Rig)) : nullptr;
	FbxAMatrix Full;
	if (Rig)
	{
		// Cluster.Transform은 이미 글로벌이다. Bake off는 루트 부모만 제거한다.
		Full = (Options.bBakeSkeletalMeshes ? FbxAMatrix() : Rig->ParentBind.Inverse()) * MeshBind(Item) * Geometry(Item.Node);
	}
	else if (Options.bBakeStaticMeshes) Full = Item.Node->EvaluateGlobalTransform(FBXSDK_TIME_ZERO) * Geometry(Item.Node);
	// Static Bake off는 자기 노드 변환도 적용하지 않는다. Combine이 배치를 대신 복원하지 않는다.
	const FMatrix Transform = EngineMatrix(Full, UnitScale, false);
	if (!FiniteMatrix(Transform)) { Error = "Invalid mesh transform: " + NodePath(Item.Node); return false; }
	const FMatrix NormalMatrix = Transform.Inverse().GetTransposed();
	const bool Reverse = Transform.Determinant() < 0;
	FbxStringList UVSets; Item.Mesh->GetUVSetNames(UVSets);
	const FString FirstUV = UVSets.GetCount() ? UVSets[0].Buffer() : "";
	std::vector<uint32> MaterialMap;
	const int SlotCount = std::max(1, Item.Node->GetMaterialCount());
	for (int I = 0; I < SlotCount; ++I)
	{
		FbxSurfaceMaterial* SourceMaterial = I < Item.Node->GetMaterialCount() ? Item.Node->GetMaterial(I) : nullptr;
		const FString Key = Material(SourceMaterial, FirstUV);
		if (!Error.empty()) return false;
		int Index = -1;
		for (int M = 0; M < Asset.MaterialKeys.Num(); ++M) if (Asset.MaterialKeys[M] == Key) { Index = M; break; }
		if (Index < 0)
		{
			Index = Asset.MaterialKeys.Num(); Asset.MaterialKeys.Add(Key);
			// 모든 LOD는 애셋 단위 슬롯 인덱스를 사용한다.
			for (auto& Existing : Asset.LODs)
			{
				FStaticMaterialSlot Slot; Slot.Name = SourceMaterial ? SourceMaterial->GetName() : "Default";
				Existing.MeshData.MaterialSlots.Add(std::move(Slot));
			}
		}
		MaterialMap.push_back(static_cast<uint32>(Index));
	}
	const int CPCount = Item.Mesh->GetControlPointsCount();
	std::vector<std::map<uint16, float>> Influences(Rig ? CPCount : 0);
	if (Rig)
	{
		if (Item.Mesh->GetDeformerCount(FbxDeformer::eSkin))
		{
			auto* Skin = static_cast<FbxSkin*>(Item.Mesh->GetDeformer(0, FbxDeformer::eSkin));
			for (int C = 0; C < Skin->GetClusterCount(); ++C)
			{
				FbxCluster* Cluster = Skin->GetCluster(C);
				if (!Cluster || !Cluster->GetLink() || IsCompensation(Cluster)) continue;
				if (!Rig->Indices.contains(Cluster->GetLink())) { Error = "Bone is not in the mesh reference skeleton"; return false; }
				if (Cluster->GetLinkMode() == FbxCluster::eAdditive) Warn("Additive Link Mode is approximated using normalized Linear weights: " + NodePath(Item.Node));
				const uint16 Bone = Rig->Indices.at(Cluster->GetLink());
				for (int I = 0; I < Cluster->GetControlPointIndicesCount(); ++I)
				{
					const int CP = Cluster->GetControlPointIndices()[I]; const double W = Cluster->GetControlPointWeights()[I];
					if (CP < 0 || CP >= CPCount || !std::isfinite(W)) { Error = "Invalid control point influence"; return false; }
					if (W > 0) Influences[CP][Bone] = std::max(Influences[CP][Bone], static_cast<float>(W));
				}
			}
		}
		else
		{
			const uint16 Bone = Rig->Indices.at(Item.Node);
			for (auto& Vertex : Influences) Vertex[Bone] = 1;
		}
	}
	std::unordered_map<FCornerKey, uint32, FCornerHash> Cache;
	int32 PositionBase = 0;
	for (const auto& SourceVertex : Mesh.LODSourceVertices) PositionBase = std::max(PositionBase, SourceVertex.PositionIndex + 1);
	const int32 AttributeBase = Mesh.Vertices.Num();
	std::map<std::array<float, 2>, int32> UVIndices;
	std::map<std::array<float, 3>, int32> NormalIndices;
	FbxGeometryElementMaterial* MaterialsElement = Item.Mesh->GetElementMaterial();
	for (int P = 0; P < Item.Mesh->GetPolygonCount(); ++P)
	{
		if (Item.Mesh->GetPolygonSize(P) != 3) { Error = "FBX triangulation did not produce triangles"; return false; }
		int Slot = 0;
		if (MaterialsElement && MaterialsElement->GetIndexArray().GetCount())
		{
			const int Index = MaterialsElement->GetMappingMode() == FbxLayerElement::eByPolygon ? P : 0;
			if (Index < MaterialsElement->GetIndexArray().GetCount()) Slot = MaterialsElement->GetIndexArray().GetAt(Index);
		}
		if (Slot < 0 || Slot >= static_cast<int>(MaterialMap.size())) { Warn("Invalid material slot replaced with the first slot: " + NodePath(Item.Node)); Slot = 0; }
		FVertex Vertices[3]; int CPs[3];
		for (int C = 0; C < 3; ++C)
		{
			const int CP = Item.Mesh->GetPolygonVertex(P, C); CPs[C] = CP;
			if (CP < 0 || CP >= CPCount) { Error = "Invalid polygon control point index"; return false; }
			auto& V = Vertices[C];
			V.Position = Reflect(Full.MultT(Item.Mesh->GetControlPointAt(CP))) * static_cast<float>(UnitScale);
			FbxVector4 N;
			if (Item.Mesh->GetPolygonVertexNormal(P, C, N)) V.Normal = NormalMatrix.TransformVector(FVector(static_cast<float>(N[0]), static_cast<float>(N[1]), static_cast<float>(N[2]))).GetSafeNormal();
			if (!FirstUV.empty())
			{
				FbxVector2 UV; bool Unmapped = false;
				if (Item.Mesh->GetPolygonVertexUV(P, C, FirstUV.c_str(), UV, Unmapped) && !Unmapped)
					V.UV = FVector2(static_cast<float>(UV[0]), 1.f - static_cast<float>(UV[1]));
			}
			if (auto* Colors = Item.Mesh->GetElementVertexColor())
			{
				int Index = -1;
				switch (Colors->GetMappingMode())
				{
				case FbxLayerElement::eByControlPoint: Index = CP; break;
				case FbxLayerElement::eByPolygonVertex: Index = Item.Mesh->GetPolygonVertexIndex(P) + C; break;
				case FbxLayerElement::eByPolygon: Index = P; break;
				case FbxLayerElement::eAllSame: Index = 0; break;
				default: break;
				}
				if (Colors->GetReferenceMode() == FbxLayerElement::eIndexToDirect)
					Index = Index >= 0 && Index < Colors->GetIndexArray().GetCount() ? Colors->GetIndexArray().GetAt(Index) : -1;
				if (Index >= 0 && Index < Colors->GetDirectArray().GetCount())
				{
					const FbxColor Color = Colors->GetDirectArray().GetAt(Index);
					V.Color = FVector4(static_cast<float>(Color.mRed), static_cast<float>(Color.mGreen), static_cast<float>(Color.mBlue), static_cast<float>(Color.mAlpha));
				}
			}
		}
		FVector FaceNormal = (Vertices[1].Position - Vertices[0].Position).Cross(Vertices[2].Position - Vertices[0].Position).GetSafeNormal();
		if (Reverse) FaceNormal = FaceNormal * -1.f;
		uint32 Corners[3];
		for (int C = 0; C < 3; ++C)
		{
			if (Vertices[C].Normal.SizeSquared() < 1.e-12f) Vertices[C].Normal = FaceNormal;
			const auto& V = Vertices[C];
			if (!std::isfinite(V.Position.X) || !std::isfinite(V.Position.Y) || !std::isfinite(V.Position.Z) ||
				!std::isfinite(V.Normal.X) || !std::isfinite(V.Normal.Y) || !std::isfinite(V.Normal.Z) ||
				!std::isfinite(V.UV.X) || !std::isfinite(V.UV.Y)) { Error = "Invalid FBX vertex attribute"; return false; }
			const FCornerKey Key{ CPs[C], Vertices[C] };
			if (auto It = Cache.find(Key); It != Cache.end()) { Corners[C] = It->second; continue; }
			Corners[C] = Mesh.Vertices.Num(); Mesh.Vertices.Add(Vertices[C]); Cache.emplace(Key, Corners[C]);
			// 기존 스태틱 LOD 생성기에 필요한 원본 위치/이음매 식별자다.
			const auto UV = UVIndices.try_emplace({ V.UV.X, V.UV.Y }, AttributeBase + static_cast<int32>(UVIndices.size())).first->second;
			const auto Normal = NormalIndices.try_emplace({ V.Normal.X, V.Normal.Y, V.Normal.Z }, AttributeBase + static_cast<int32>(NormalIndices.size())).first->second;
			Mesh.LODSourceVertices.Add({ PositionBase + CPs[C], UV, Normal });
			if (Rig)
			{
				std::vector<std::pair<uint16, float>> Weights(Influences[CPs[C]].begin(), Influences[CPs[C]].end());
				std::sort(Weights.begin(), Weights.end(), [](auto A, auto B) { return A.second != B.second ? A.second > B.second : A.first < B.first; });
				if (Weights.size() > 4) Warn("Weights reduced to four influences: " + NodePath(Item.Node));
				Weights.resize(std::min<size_t>(Weights.size(), 4));
				std::array<uint16, 4> Bones{}; std::array<float, 4> Values{};
				float Total = 0; for (auto W : Weights) Total += W.second;
				if (Total <= 0) { Values[0] = 1; Warn("Unweighted vertices attached to root: " + NodePath(Item.Node)); }
				else for (size_t I = 0; I < Weights.size(); ++I) { Bones[I] = Weights[I].first; Values[I] = Weights[I].second / Total; }
				LOD.SkinWeights.InfluenceBones.Add(Bones); LOD.SkinWeights.InfluenceWeights.Add(Values);
			}
		}
		auto& Indices = Sections[MaterialMap[Slot]];
		Indices.push_back(Corners[0]); Indices.push_back(Corners[Reverse ? 2 : 1]); Indices.push_back(Corners[Reverse ? 1 : 2]);
	}
	return true;
}

void FImport::LODThresholds(const FOutputGroup& Group, FFbxAssetData& Asset)
{
	const auto& Box = Asset.LODs[0].MeshData.AABB;
	const float Radius = (Box.Max - Box.Min).Size() * .5f;
	std::set<FbxNode*> Seen;
	bool Set[3]{};
	for (auto* Item : Group.Items)
	{
		if (!Item->LODGroupNode || !Seen.insert(Item->LODGroupNode).second) continue;
		FbxLODGroup* LOD = nullptr;
		for (int A = 0; A < Item->LODGroupNode->GetNodeAttributeCount(); ++A)
			if (Item->LODGroupNode->GetNodeAttributeByIndex(A)->GetAttributeType() == FbxNodeAttribute::eLODGroup)
				LOD = static_cast<FbxLODGroup*>(Item->LODGroupNode->GetNodeAttributeByIndex(A));
		if (!LOD) continue;
		if (LOD->MinMaxDistance.Get()) Warn("LOD Min/MaxDistance visibility is not imported: " + NodePath(Item->LODGroupNode));
		for (int I = 0; I < std::min(3, LOD->GetNumThresholds()); ++I)
		{
			float Threshold = 0;
			if (LOD->ThresholdsUsedAsPercentage.Get())
			{
				FbxDouble Percentage = 0;
				if (LOD->GetThreshold(I, Percentage)) Threshold = static_cast<float>(Percentage / 100.);
			}
			else
			{
				FbxDistance Distance;
				if (LOD->GetThreshold(I, Distance))
				{
					// FbxDistance는 자체 단위를 갖는다. 장면 단위를 중복 곱하지 않는다.
					const double D = Distance.valueAs(FbxSystemUnit::m);
					if (D > 0) Threshold = static_cast<float>(Radius * 1.7320508075688772 / D);
				}
			}
			if (Threshold > 0 && std::isfinite(Threshold))
			{
				Asset.ScreenThresholds[I] = Set[I] ? std::min(Asset.ScreenThresholds[I], Threshold) : Threshold; Set[I] = true;
			}
		}
	}
	for (int I = 1; I < 3; ++I)
		if (Asset.ScreenThresholds[I] >= Asset.ScreenThresholds[I - 1]) Asset.ScreenThresholds[I] = Asset.ScreenThresholds[I - 1] * .5f;
}

bool FImport::CookMesh(const FOutputGroup& Group)
{
	const bool Skinned = Group.Root != nullptr;
	const auto Type = Skinned ? EFbxAssetType::SkeletalMesh : EFbxAssetType::StaticMesh;
	const FString Key = MakeKey(Skinned ? "SK" : "SM", Group.Label, Group.Identity);
	if (Key.empty()) return false;
	auto Asset = Data(Type, Key, Group.Identity);
	int MaxLOD = 0; for (auto* Item : Group.Items) MaxLOD = std::max(MaxLOD, Item->LOD);
	Asset.LODs.SetNum(std::min(4, MaxLOD + 1));
	if (Skinned) { const auto& Rig = Rigs.at(NodePath(Group.Root)); Asset.RefSkeleton = Rig.Reference; Asset.SkeletonKey = Rig.Key; }
	for (int L = 0; L < Asset.LODs.Num(); ++L)
	{
		std::map<uint32, std::vector<uint32>> Sections;
		// 그룹 밖 조각은 모든 단계에 포함한다. 그룹의 누락 LOD는 마지막 기하를 반복하지 않는다.
		for (auto* Item : Group.Items) if (Item->LOD < 0 || Item->LOD == L)
			if (!AppendMesh(*Item, Asset, L, Sections)) return false;
		auto& Mesh = Asset.LODs[L].MeshData;
		for (const auto& [MaterialIndex, Indices] : Sections)
		{
			Mesh.Sections.Add({ static_cast<uint32>(Mesh.Indices.Num()), static_cast<uint32>(Indices.size()), MaterialIndex });
			for (auto Index : Indices) Mesh.Indices.Add(Index);
		}
		if (!Mesh.Vertices.IsEmpty())
		{
			FVector Min = Mesh.Vertices[0].Position, Max = Min;
			for (const auto& V : Mesh.Vertices)
			{
				Min.X = std::min(Min.X, V.Position.X); Min.Y = std::min(Min.Y, V.Position.Y); Min.Z = std::min(Min.Z, V.Position.Z);
				Max.X = std::max(Max.X, V.Position.X); Max.Y = std::max(Max.Y, V.Position.Y); Max.Z = std::max(Max.Z, V.Position.Z);
			}
			Mesh.AABB = FBox{ Min, Max };
		}
	}
	if (Asset.LODs[0].MeshData.Vertices.IsEmpty()) { Error = "No visible LOD0 geometry: " + Group.Label; return false; }
	LODThresholds(Group, Asset);
	if (!Asset.Validate(Error)) return false;
	Output.Add(std::move(Asset));
	return true;
}

bool FImport::Run()
{
	Gather(Scene->GetRootNode(), true);
	if (Meshes.empty()) { Error = "No visible supported mesh geometry in FBX"; return false; }
	FindRigs(); if (!Error.empty()) return false;
	PreparePoses();
	// 메시가 연결되는 리그만 출력한다. 포즈/컨트롤 본은 실제 본 테이블에 유지된다.
	std::set<FbxNode*> Used;
	for (const auto& Item : Meshes) if (Item.Rig) Used.insert(Item.Rig);
	for (auto& [Path, Rig] : Rigs) if (Used.contains(Rig.Root) && !BuildRig(Rig)) return false;
	std::map<FString, FOutputGroup> Groups;
	for (auto& Item : Meshes)
	{
		const bool Combine = Item.Rig ? Options.bCombineSkeletalMeshes : Options.bCombineStaticMeshes;
		const FString Identity = Item.Rig ? "Skeletal:" + NodePath(Item.Rig) + (Combine ? "Combined" : Item.UnitKey)
			: "Static:" + (Combine ? FString("Combined") : Item.UnitKey);
		auto& Group = Groups[Identity]; Group.Identity = Identity; Group.Root = Item.Rig;
		Group.Label = Combine ? (Item.Rig ? FString(Item.Rig->GetName()) : FString("Combined")) : Item.Label;
		Group.Items.push_back(&Item);
	}
	for (const auto& [Key, Group] : Groups) if (!CookMesh(Group)) return false;
	for (const auto& Asset : Output) if (!Asset.Validate(Error)) return false;
	return true;
}
}
#endif

bool FFbxImporter::IsAvailable() { return WITH_FBX_SDK != 0; }

bool FFbxImporter::Cook(const FString& SourcePath, const FFbxImportOptions& Options, const FString& ExtractionDirectory,
	TArray<FFbxAssetData>& Out, TArray<FString>& Warnings, FString& Error)
{
	Out.Empty(); Warnings.Empty(); Error.clear();
#if WITH_FBX_SDK
	FString SourceKey;
	if (!FbxPath::GetAssetKey(SourcePath, SourceKey, Error)) return false;
	try
	{
		struct FManagerDelete { void operator()(FbxManager* P) const { if (P) P->Destroy(); } };
		std::unique_ptr<FbxManager, FManagerDelete> Manager(FbxManager::Create());
		if (!Manager) { Error = "Cannot create FBX SDK manager"; return false; }
		Manager->SetIOSettings(FbxIOSettings::Create(Manager.get(), IOSROOT));
		FbxImporter* Parser = FbxImporter::Create(Manager.get(), "");
		if (!Parser->Initialize(SourcePath.c_str(), -1, Manager->GetIOSettings())) { Error = Parser->GetStatus().GetErrorString(); return false; }
		Parser->SetEmbeddingExtractionFolder(ExtractionDirectory.c_str());
		FbxScene* Scene = FbxScene::Create(Manager.get(), "Import");
		if (!Parser->Import(Scene)) { Error = Parser->GetStatus().GetErrorString(); return false; }
		// 후속 애니메이션 임포트: AnimStack/Layer/Curve를 별도 애셋으로 샘플링한다.
		// 이 단계는 바인드 기하/골격만 구성하며 런타임 포즈 평가를 수행하지 않는다.
		bool Blender = false;
		if (auto* Info = Scene->GetSceneInfo()) Blender = Lower(Info->Original_ApplicationName.Get().Buffer()).find("blender") != FString::npos;
		const double UnitScale = Scene->GetGlobalSettings().GetSystemUnit().GetScaleFactor() / 100.;
		if (!std::isfinite(UnitScale) || UnitScale <= 0) { Error = "Invalid FBX scene unit"; return false; }
		// UE의 Z-up/-ParityOdd 기준을 사용한다. Deep 변환으로 Bake off의 로컬 기하도 같은 축이 된다.
		FbxAxisSystem Target(FbxAxisSystem::eZAxis, static_cast<FbxAxisSystem::EFrontVector>(-FbxAxisSystem::eParityOdd), FbxAxisSystem::eRightHanded);
		Target.DeepConvertScene(Scene);
		FbxGeometryConverter Converter(Manager.get());
		if (!Converter.Triangulate(Scene, true)) { Error = "FBX SDK triangulation failed"; return false; }
		FImport Import(Scene, Options, SourceKey, fs::canonical(FbxPath::FromString(SourcePath)), Out, Warnings, Error);
		Import.UnitScale = UnitScale; Import.bBlender = Blender;
		const bool Result = Import.Run();
		if (!Result) Out.Empty();
		return Result;
	}
	catch (const std::exception& E) { Error = E.what(); Out.Empty(); return false; }
#else
	Error = "FBX SDK is not configured. Set FBX_SDK_ROOT and regenerate the solution; existing .fbxbin assets can still be loaded.";
	return false;
#endif
}

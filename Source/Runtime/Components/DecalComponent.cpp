#include "EnginePCH.h"
#include "DecalComponent.h"
#include "Engine/World.h"

void UDecalComponent::SetDecalMaterial(UMaterial* NewDecalMaterial)
{
	DecalMaterial = NewDecalMaterial;
}

void UDecalComponent::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	// 디테일 패널에서 텍스처를 넣으면 머티리얼 인스턴스가 생기므로, 에셋 경로만 저장하는 리플렉션 대신
	// 기준 에셋 + 값을 함께 저장하는 SerializeMaterialReference를 쓴다 (BillboardComponent와 같은 방식).
	UMaterial* Loaded = DecalMaterial;
	UMaterial::SerializeMaterialReference(Record.EnterField("DecalMaterial"), Loaded);
	if (Record.GetUnderlyingArchive().IsLoading())
	{
		DecalMaterial = Loaded;
	}
}

UMaterial* UDecalComponent::GetDecalMaterial() const
{
	return DecalMaterial;
}

void UDecalComponent::SetDecalSize(const FVector& Size)
{
	DecalSize = Size;
}

FVector UDecalComponent::GetDecalSize() const
{
	return DecalSize;
}

void UDecalComponent::SetDecalColor(const FLinearColor& Color)
{
	DecalColor = Color;
}

FLinearColor UDecalComponent::GetDecalColor() const
{
	return DecalColor;
}

void UDecalComponent::SetSortOrder(int32 Order)
{
	SortOrder = Order;
}

int32 UDecalComponent::GetSortOrder() const
{
	return SortOrder;
}

void UDecalComponent::SetFadeStartDelay(float Delay)
{
	FadeStartDelay = Delay;
}

float UDecalComponent::GetFadeStartDelay() const
{
	return FadeStartDelay;
}

void UDecalComponent::SetFadeDuration(float Duration)
{
	FadeDuration = Duration;
}

float UDecalComponent::GetFadeDuration() const
{
	return FadeDuration;
}

void UDecalComponent::SetFadeInStartDelay(float Delay)
{
	FadeInStartDelay = Delay;
}

float UDecalComponent::GetFadeInStartDelay() const
{
	return FadeInStartDelay;
}

void UDecalComponent::SetFadeInDuration(float Duration)
{
	FadeInDuration = Duration;
}

float UDecalComponent::GetFadeInDuration() const
{
	return FadeInDuration;
}

void UDecalComponent::SetDestroyOwnerAfterFade(bool bDestroy)
{
	bDestroyOwnerAfterFade = bDestroy;
}

bool UDecalComponent::GetDestroyOwnerAfterFade() const
{
	return bDestroyOwnerAfterFade;
}

float UDecalComponent::GetFadeAlpha() const
{
	return FadeAlpha;
}

FMatrix UDecalComponent::GetDecalWorldMatrix() const
{
	FMatrix Scale = FMatrix::Identity;
	Scale.M[0][0] = DecalSize.X;
	Scale.M[1][1] = DecalSize.Y;
	Scale.M[2][2] = DecalSize.Z;
	return Scale * GetWorldMatrix();
}

FMatrix UDecalComponent::GetDecalViewProjection() const
{
	return GetDecalWorldMatrix().Inverse();
}

Collision::FOrientedBox UDecalComponent::GetOrientedBox() const
{
	const FQuat Rot = GetWorldRotation().Quaternion();
	const FVector S = GetWorldScale3D();

	Collision::FOrientedBox Box;
	Box.Center = GetWorldLocation();
	Box.Axis[0] = Rot.GetForwardVector();
	Box.Axis[1] = Rot.GetRightVector();
	Box.Axis[2] = Rot.GetUpVector();
	Box.Extent = FVector(DecalSize.X * std::abs(S.X), DecalSize.Y * std::abs(S.Y), DecalSize.Z * std::abs(S.Z));
	return Box;
}

FBox UDecalComponent::CalcLocalBounds() const
{
	return FBox{ -DecalSize, DecalSize };
}

bool UDecalComponent::ShouldCreateRenderState() const
{
	return true;
}

void UDecalComponent::CreateRenderState()
{
	Super::CreateRenderState();
	GetWorld()->GetScene().AddDecal(this);
}

void UDecalComponent::DestroyRenderState()
{
	GetWorld()->GetScene().RemoveDecal(this);
	Super::DestroyRenderState();
}

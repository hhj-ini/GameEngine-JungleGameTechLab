#pragma once

#include "EnginePCH.h"
#include "GameFramework/Pawn.h"
#include "UObject/Class.h"

#include "Components/ShapeComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ScriptComponent.h"


// 플레이어가 조종하는 기본 Pawn. 게임 시작 시 PlayerController가 자동으로 조종한다.
class APlayerActor : public APawn
{
	DECLARE_CLASS(APlayerActor, APawn)

public:
	APlayerActor();
	virtual void BeginPlay() override;

	UShapeComponent* GetShape() const { return ShapeComponent; }
	UStaticMeshComponent* GetStaticMesh() const { return StaticMeshComponent; }
	UScriptComponent* GetScript() const { return ScriptComponent; }

private:
	// 실제 충돌 모양은 에디터에서 추가한 루트 Shape로 결정한다.
	UShapeComponent* ShapeComponent = nullptr;
	UStaticMeshComponent* StaticMeshComponent = nullptr;
	UScriptComponent* ScriptComponent = nullptr;
};

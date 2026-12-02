#pragma once

#include "GameFramework/PlayerController.h"
#include "Core/Delegate/Delegate.h"
#include "Collision/GroundPicking.h"
#include "MyPlayerController.generated.h"

class UCameraModifier_Photo;
class UPathFollowingComponent;

// 땅(터레인 + 스태틱메시)을 클릭 목적지가 정해지면 이벤트 브로드캐스트
DECLARE_DELEGATE(FOnGroundDestinationPicked, const FGroundHit&);

UCLASS()
class AMyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMyPlayerController();

	void Tick(float DeltaTime) override;
	virtual void InputKey(int32 Key, bool bDown) override;
	virtual void InputAxis(EGameInputAxis Axis, float Delta) override;

	bool MoveToLocation(const FVector& GoalLocation, float AcceptanceRadius = 0.05f);
	UPathFollowingComponent* GetPathFollowingComponent() const { return PathFollowingComponent; }

	bool HasGroundPick() const { return bHasGroundPick; }
	const FGroundHit& GetLastGroundPick() const { return LastGroundPick; }
	void ClearGroundPick() { bHasGroundPick = false; }

	FOnGroundDestinationPicked OnDestinationPicked;

protected:
	// 사진 모드 중에는 WASD·마우스를 캐릭터가 아니라 자유 카메라로 보낸다
	virtual void ProcessPlayerInput(float DeltaTime) override;

private:
	// 처음 사진 모드를 켤 때 PCM에 붙인다. PCM이 소유하므로 여기서는 지우지 않는다
	UCameraModifier_Photo* GetPhotoModifier(bool bCreate);
	bool IsPhotoModeActive();
	// 사진 모드 중 눌린 키를 처리했으면 true (캐릭터 액션으로 넘기지 않는다)
	bool HandlePhotoKey(int32 Key);
	// 커서(클릭 이동) 모드면 쿼터뷰로, 아니면 원래 3인칭 시점으로 팔 길이·Pitch를 부드럽게 옮긴다
	void UpdateCursorModeCamera(float DeltaTime);

private:
	// 클릭 이동 쿼터뷰 카메라. Pitch는 +가 아래를 본다
	float TopDownPitch = 70.0f;
	float TopDownArmLength = 30.0f;   // 휠로 바뀌고, 다음에 커서 모드를 켤 때도 이 값을 쓴다
	float TopDownMinArmLength = 10.0f;
	float TopDownMaxArmLength = 60.0f;
	float TopDownZoomPerNotch = 3.0f;
	float CameraBlendSpeed = 6.0f;

	// 커서 모드에 들어갈 때의 3인칭 값. 나올 때 되돌린다
	bool bCursorCameraActive = false;
	bool bRestoringCamera = false;
	float SavedArmLength = 0.0f;
	float SavedPitch = 0.0f;

	UPathFollowingComponent* PathFollowingComponent = nullptr;

	// 땅 피킹 (터레인 + 스태틱메시)
	bool bHasGroundPick = false;
	FGroundHit LastGroundPick;
};

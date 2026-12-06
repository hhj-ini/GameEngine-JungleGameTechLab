/**
 * @file UCommandableComponent.h
 * @brief 선택할 수 있고 명령을 받을 수 있는 유닛의 표시입니다. 입력(A)과 유닛(B) 사이의 유일한 통로입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FVector4.h"
#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "UCommandableComponent.generated.h"

namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense {

    /**
     * @brief 선택 상태와 명령 수신 이벤트를 가진 컴포넌트입니다. (소유: A)
     * @details A는 IssueCommand만 부르고, B는 OnCommand를 구독합니다. 서로 내부를 모릅니다.
     *          선택 표시는 월드 메시 링을 사용합니다.
     */
    UCLASS()
    class UCommandableComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        using FCommandDelegate = CoreUObject::TDelegate<const TowerDefense::FUnitCommand&>;
        using FSelectionDelegate = CoreUObject::TDelegate<bool>; ///< 바뀐 뒤 선택 여부입니다.

        UCommandableComponent();
        ~UCommandableComponent() override;
        void EndPlay() override;

        /**
         * @brief 명령을 보냅니다. A가 호출하고 OnCommand 구독자(B)가 처리합니다.
         */
        void IssueCommand(const TowerDefense::FUnitCommand& Command);

        bool IsSelected() const;
        void SetSelected(bool Selected);
        float GetSelectRadius() const;
        const Core::FString& GetUnitName() const;
        void SetUnitName(const Core::FString& Name) { mUnitName = Name; }
        const Core::FString& GetCardName() const { return mCardName.empty() ? mUnitName : mCardName; }
        void SetCardName(const Core::FString& Name) { mCardName = Name; }
        void SetSelectionVoice(const wchar_t* Event) { mSelectionVoice = Event; }
        const FVector4& GetLabStripeColor() const { return mLabStripeColor; }
        void SetLabStripeColor(const FVector4& Color) { mLabStripeColor = Color; }
        const Core::FString& GetHudIconPath() const;
        void SetHudIconPath(const Core::FString& Path) { mHudIconPath = Path; }

        FCommandDelegate& GetOnCommand();
        FSelectionDelegate& GetOnSelectionChanged();

    private:
        /** @brief 유닛의 발밑에 피킹과 충돌에서 제외한 링 메시를 붙입니다. */
        Engine::UStaticMeshComponent* CreateSelectionRing();

        /**
         * @brief 유닛 발밑에 그릴 선택 링의 반경입니다. 단위는 미터입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Selection")
        float mSelectRadius{1.15f};

        /** @brief 같은 병종의 선택 수량을 묶을 때 쓰는 표시 이름입니다. */
        UPROPERTY(Edit, Serialize, Category = "Selection", Meta = (LuaReadable = "true"))
        Core::FString mUnitName{"기본 병사"};

        UPROPERTY(Transient, ReadOnly, Getter = GetCardName, Meta = (LuaReadable = "true"))
        Core::FString mCardName{};
        FVector4 mLabStripeColor{0, 0, 0, 0};

        /** @brief 선택 카드에 사용할 병종 아이콘입니다. 비우면 이름만 표시합니다. */
        UPROPERTY(Edit, Serialize, Category = "Selection")
        Core::FString mHudIconPath{"UI/Portraits/Infantry.png"};

        /** @brief 살아 있는 아군만 Lua에서 선택할 수 있습니다. 선택 해제는 항상 허용합니다. */
        bool TrySetSelected(bool Selected);
        bool TryPlaySelectionVoice(bool Requested);
        const wchar_t* mSelectionVoice{};
        UPROPERTY(Transient, Setter = TryPlaySelectionVoice, Meta = (LuaWritable = "true"))
        bool mSelectionVoiceRequested{};
        bool IsLivingAlly() const;
        bool SetSelectionPreview(bool Preview);
        void UpdateSelectionRing();
        bool CanIssueOrder();

        float GetQuestionCooldown() const;
        UPROPERTY(Transient, ReadOnly, Getter = GetQuestionCooldown, Meta = (LuaReadable = "true"))
        float mQuestionCooldown{};
        bool IsCoach() const;
        UPROPERTY(Transient, ReadOnly, Getter = IsCoach, Meta = (LuaReadable = "true"))
        bool mHasQuestionCommand{};
        bool PreviewQuestion(const CoreUObject::TObjectRef<Engine::AActor>& Target);
        UPROPERTY(Transient, Setter = PreviewQuestion, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mQuestionPreview{};
        bool TryIssueQuestion(const CoreUObject::TObjectRef<Engine::AActor>& Target);
        UPROPERTY(Transient, Setter = TryIssueQuestion, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mQuestionTarget{};

        /** @brief Lua에서 받은 목적지를 Move 명령으로 전달합니다. 같은 지점도 클릭마다 다시 보냅니다. */
        bool TryIssueMove(const FVector& Destination);
        bool TryIssueAttackMove(const FVector& Destination);
        bool TryIssueStop(bool Requested);

        /** @brief 같은 월드의 살아 있는 적에게 집중 공격 명령을 보냅니다. */
        bool TryIssueAttack(const CoreUObject::TObjectRef<Engine::AActor>& Target);

        UPROPERTY(Transient, Setter = TryIssueAttack, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mAttackTarget{};

        UPROPERTY(Transient, Setter = TryIssueMove, Meta = (LuaWritable = "true"))
        FVector mMoveDestination{};

        UPROPERTY(Transient, Setter = TryIssueAttackMove, Meta = (LuaWritable = "true"))
        FVector mAttackMoveDestination{};

        UPROPERTY(Transient, Setter = TryIssueStop, Meta = (LuaWritable = "true"))
        bool mStopRequested{};

        UPROPERTY(Transient, Getter = IsSelected, Setter = TrySetSelected, Meta = (LuaWritable = "true", LuaReadable = "true"))
        bool mSelected{};
        UPROPERTY(Transient, ReadOnly, Getter = IsLivingAlly, Meta = (LuaReadable = "true"))
        bool mSelectable{};
        UPROPERTY(Transient, Setter = SetSelectionPreview, Meta = (LuaWritable = "true"))
        bool mSelectionPreview{};
        CoreUObject::TObjectRef<Engine::UStaticMeshComponent> mSelectionRing{};
        FCommandDelegate mOnCommand{};
        FSelectionDelegate mOnSelectionChanged{};
    };

}

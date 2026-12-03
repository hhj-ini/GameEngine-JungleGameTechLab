/**
 * @file UCommandableComponent.h
 * @brief 선택할 수 있고 명령을 받을 수 있는 유닛의 표시입니다. 입력(A)과 유닛(B) 사이의 유일한 통로입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "UCommandableComponent.generated.h"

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

        /**
         * @brief 명령을 보냅니다. A가 호출하고 OnCommand 구독자(B)가 처리합니다.
         */
        void IssueCommand(const TowerDefense::FUnitCommand& Command);

        bool IsSelected() const;
        void SetSelected(bool Selected);
        float GetSelectRadius() const;

        FCommandDelegate& GetOnCommand();
        FSelectionDelegate& GetOnSelectionChanged();

    private:
        /**
         * @brief 클릭·드래그 선택 판정에 쓰는 반경입니다. 선택 데칼 크기에도 씁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Selection")
        float mSelectRadius{50.0f};

        /** @brief 살아 있는 아군만 Lua에서 선택할 수 있습니다. 선택 해제는 항상 허용합니다. */
        bool TrySetSelected(bool Selected);

        UPROPERTY(Transient, Getter = IsSelected, Setter = TrySetSelected, Meta = (LuaWritable = "true"))
        bool mSelected{};
        FCommandDelegate mOnCommand{};
        FSelectionDelegate mOnSelectionChanged{};
    };

}

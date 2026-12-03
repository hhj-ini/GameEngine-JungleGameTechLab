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
     *          D는 IsSelected를 보고 선택 데칼을 그립니다.
     */
    UCLASS()
    class UCommandableComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        using FCommandDelegate = CoreUObject::TDelegate<const TowerDefense::FUnitCommand&>;
        using FSelectionDelegate = CoreUObject::TDelegate<bool>; ///< 바뀐 뒤 선택 여부. D: 선택 데칼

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
         * @brief 클릭·드래그 선택 판정에 쓰는 반경(m)입니다. 선택 데칼 크기에도 씁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Selection")
        float mSelectRadius{0.5f};

        bool mSelected{};
        FCommandDelegate mOnCommand{};
        FSelectionDelegate mOnSelectionChanged{};
    };

}

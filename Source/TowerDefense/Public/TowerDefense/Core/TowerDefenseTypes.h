/**
 * @file TowerDefenseTypes.h
 * @brief 모든 트랙(A·B·C·D)이 함께 쓰는 공용 계약 타입입니다. 바꿀 때는 전원에게 알립니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "CoreUObject/TObjectRef.h"
#include "TowerDefenseTypes.generated.h"

namespace Engine {
    class AActor;
}

namespace TowerDefense {

    /**
     * @brief 전투 대상이 속한 진영입니다. 엔진에 충돌 채널이 없어 아군·적 구분은 이 값으로 합니다.
     */
    UENUM()
    enum class ETeam : Uint8 {
        /**
         * @brief 어느 쪽도 공격하지 않고 공격받지도 않습니다.
         */
        Neutral,
        /**
         * @brief 플레이어 쪽 유닛·타워·본진입니다.
         */
        Ally,
        /**
         * @brief 웨이브로 몰려오는 적입니다.
         */
        Enemy
    };

    /**
     * @brief 입력(A)이 유닛(B)에게 보내는 명령 종류입니다.
     */
    UENUM()
    enum class ECommandType : Uint8 {
        /**
         * @brief 지정 위치로 이동합니다. 이동 중에는 반격하지 않습니다.
         */
        Move,
        /**
         * @brief 지정 대상을 사거리까지 쫓아가 공격합니다.
         */
        Attack,
        /**
         * @brief 하던 일을 멈추고 대기합니다.
         */
        Stop,
        /** @brief 지정 위치로 이동하며 도중에 만나는 적과 교전합니다. */
        AttackMove
    };

    /**
     * @brief 한 번의 피해 정보입니다. 전투(C)는 누가 쐈는지 몰라도 이것만으로 판정합니다.
     */
    struct FDamageInfo {
        /**
         * @brief 깎을 HP 양입니다.
         */
        float Amount{};

        /**
         * @brief 공격한 액터입니다. 처치 보상과 통계에 씁니다. 없을 수 있습니다.
         */
        CoreUObject::TObjectRef<Engine::AActor> Instigator{};

        /**
         * @brief 맞은 위치입니다. 피격 이펙트(D)를 붙일 자리입니다.
         */
        FVector HitLocation{};
    };

    /**
     * @brief 입력(A)이 UCommandableComponent로 보내는 명령 한 건입니다.
     */
    struct FUnitCommand {
        /**
         * @brief 명령 종류입니다.
         */
        TowerDefense::ECommandType Type{TowerDefense::ECommandType::Stop};

        /**
         * @brief Move 또는 AttackMove 명령의 목적지입니다.
         */
        FVector Location{};

        /**
         * @brief Attack 명령의 대상입니다.
         */
        CoreUObject::TObjectRef<Engine::AActor> Target{};

        /** @brief 막힌 AttackMove를 다시 시도하기까지 기다리는 초입니다. 0이면 자동 재시도하지 않습니다. */
        float MarchRetryInterval{1.0f};
    };

}

/**
 * @file AStaticMeshActor.cpp
 * @brief 기본 UStaticMeshComponent를 생성하는 프리미티브 액터입니다.
 * @ingroup Engine
 */

#include "Engine/AStaticMeshActor.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <utility>

namespace Engine {

    /**
     * @brief AStaticMeshActor의 초기 상태와 전달받은 의존성을 구성합니다.
     */
    Engine::AStaticMeshActor::AStaticMeshActor() {
        // 정적 메시 액터는 Tick에서 할 일이 없습니다(AActor::Tick은 빈 함수). 수천 개를 배치하는 맵에서 매 프레임 빈 Tick을 큐에 넣고 실행하지 않도록 끕니다.
        GetPrimaryActorTick().SetCanEverTick(false);
    }

    /**
     * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
     */
    Engine::AStaticMeshActor::~AStaticMeshActor() = default;

    /**
     * @brief 액터의 기본 컴포넌트를 생성하고 루트 컴포넌트를 정합니다.
     */
    bool Engine::AStaticMeshActor::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Component{CoreUObject::NewObject<Engine::UStaticMeshComponent>()};
        Component->SetName("StaticMeshComponent");

        return AddComponent(std::move(Component));
    }

    /**
     * @brief 액터의 기본 메시 컴포넌트 비소유 주소를 반환합니다.
     */
    Engine::UStaticMeshComponent* Engine::AStaticMeshActor::GetStaticMeshComponent() const {
        return static_cast<Engine::UStaticMeshComponent*>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{"StaticMeshComponent"}));
    }

}

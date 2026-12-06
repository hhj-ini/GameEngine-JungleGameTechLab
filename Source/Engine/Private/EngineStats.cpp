/**
 * @file EngineStats.cpp
 * @brief 엔진·월드 처리의 시간과 개수를 측정하는 통계 항목입니다.
 * @ingroup Engine
 */

#include "Engine/EngineStats.h"

namespace Engine {

    /**
     * @brief 엔진·월드 처리의 시간과 개수를 측정하는 통계 항목입니다.
     */
    namespace EngineStats {
        Core::FStat EngineTick{"unit", "Engine tick CPU", Core::EStatUnit::Milliseconds};
        Core::FStat Synchronize{"unit", "Scene synchronization CPU", Core::EStatUnit::Milliseconds};
        Core::FStat WorldTick{"world", "World tick CPU (inclusive)", Core::EStatUnit::Milliseconds};
        Core::FStat RenderUpdates{"world", "Render updates CPU", Core::EStatUnit::Milliseconds};
        Core::FStat Raycast{"world", "Raycast CPU", Core::EStatUnit::Milliseconds};
        Core::FStat TickQueue{"world", "Tick queue build CPU", Core::EStatUnit::Milliseconds};
        Core::FStat TickGroups{"world", "Tick groups run CPU (inclusive)", Core::EStatUnit::Milliseconds};
        Core::FStat SkeletalAnimation{"world", "Skeletal animation CPU (inclusive)", Core::EStatUnit::Milliseconds};
        Core::FStat ActorTicks{"game", "Actor ticks"};
        Core::FStat ComponentTicks{"game", "Component ticks"};
        Core::FStat WorldTicks{"game", "World ticks"};
        Core::FStat Worlds{"scene", "Worlds (engine)", Core::EStatUnit::Count, Core::EStatMode::Gauge};
        Core::FStat Actors{"scene", "Actors (engine worlds)", Core::EStatUnit::Count, Core::EStatMode::Gauge};
        Core::FStat Components{"scene", "Components (engine worlds)", Core::EStatUnit::Count, Core::EStatMode::Gauge};
        Core::FStat SharedGeometry{"memory", "Shared CPU meshes", Core::EStatUnit::Bytes, Core::EStatMode::Gauge};
    }

}

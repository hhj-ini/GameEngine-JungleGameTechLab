/**
 * @file FSceneInterface.h
 * @brief 엔진이 렌더 장면의 프리미티브를 추가, 갱신, 제거하는 추상 인터페이스입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Guid.h"
#include <memory>

struct FMatrix;
struct FBox;

namespace Engine {

    struct FPrimitiveSceneProxy;
    struct FPrimitivePoseUpdate;
    struct FLightSceneProxy;
    struct FHeightFogSceneProxy;
    struct FFogOfWarSceneProxy;
    struct FSkyAtmosphereSceneProxy;
    struct FSkyDomeSceneProxy;
    struct FDecalSceneProxy;

    /**
     * @brief 엔진이 렌더 장면의 프리미티브를 추가, 갱신, 제거하는 추상 인터페이스입니다.
     * @ingroup Engine
     */
    class FSceneInterface {
    public:

        /**
         * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
         */
        virtual ~FSceneInterface();

    public:

        /**
         * @brief 광원 프록시의 GUID로 렌더 장면에 광원을 추가하거나 교체합니다.
         * @param[in] Proxy 장면에 복사할 광원 상태입니다.
         */
        virtual void AddLight(const Engine::FLightSceneProxy& Proxy);

        /**
         * @brief 지정한 GUID의 광원을 렌더 장면에서 제거합니다.
         * @param[in] Id 제거할 광원의 GUID입니다.
         */
        virtual void RemoveLight(const Core::FGuid& Id);

        /**
         * @brief 컴포넌트 GUID를 키로 높이 안개 프록시를 렌더 장면에 추가하거나 교체합니다.
         * @param[in] Proxy 장면에 복사할 높이 안개 프록시입니다.
         */
        virtual void AddHeightFog(const Engine::FHeightFogSceneProxy& Proxy);

        /**
         * @brief 지정한 GUID의 높이 안개 프록시를 렌더 장면에서 제거합니다.
         * @param[in] Id 제거할 안개 컴포넌트의 GUID입니다.
         */
        virtual void RemoveHeightFog(const Core::FGuid& Id);

        /**
         * @brief 전장의 안개(시야) 마스크를 렌더 장면에 설정하거나 교체합니다. 장면마다 하나뿐입니다.
         * @param[in] Proxy 장면에 복사할 시야 마스크와 밝기 설정입니다.
         */
        virtual void SetFogOfWar(const Engine::FFogOfWarSceneProxy& Proxy);

        /**
         * @brief 설정한 전장의 안개를 렌더 장면에서 없앱니다.
         */
        virtual void ClearFogOfWar();

        virtual void AddSkyAtmosphere(const Engine::FSkyAtmosphereSceneProxy& Proxy);
        virtual void RemoveSkyAtmosphere(const Core::FGuid& Id);

        virtual void AddSkyDome(const Engine::FSkyDomeSceneProxy& Proxy);
        virtual void RemoveSkyDome(const Core::FGuid& Id);

        /**
         * @brief GUID가 같은 데칼 프록시를 갱신하거나 새로 등록합니다.
         * @param Proxy 등록·갱신할 데칼 렌더 프록시입니다.
         */
        virtual void AddDecal(const Engine::FDecalSceneProxy& Proxy);

        /**
         * @brief GUID로 장면의 데칼 프록시를 제거합니다.
         * @param Id 조회 또는 변경할 항목 ID입니다.
         */
        virtual void RemoveDecal(const Core::FGuid& Id);

        /**
         * @brief 프록시의 GUID로 렌더 장면에 프리미티브를 추가하거나 교체합니다.
         * @param[in] Proxy 장면이 소유할 렌더 프록시입니다.
         */
        virtual void AddPrimitive(std::unique_ptr<Engine::FPrimitiveSceneProxy> Proxy) = 0;

        /**
         * @brief 지정한 프리미티브의 월드 행렬과 경계 상자를 갱신합니다.
         * @param[in] Id 장면 프리미티브의 식별자입니다.
         * @param[in] World 프리미티브의 새 월드 변환 행렬입니다.
         * @param[in] Bounds 프리미티브의 새 월드 경계 상자입니다.
         */
        virtual void UpdatePrimitiveTransform(const Core::FGuid& Id, const FMatrix& World, const FBox& Bounds) = 0;

        /**
         * @brief 스켈레탈 프리미티브의 프록시를 다시 만들지 않고 포즈, 월드 행렬, 경계 상자, 천 결과만 교체합니다.
         * @param[in] Id 장면 프리미티브의 식별자입니다.
         * @param[in] Update 새 포즈와 변환입니다.
         * @return 갱신했으면 true이며, 장면에 없거나 스키닝 프록시가 아니거나 본 행렬이 모자라서 전체 재생성이 필요하면 false입니다.
         */
        virtual bool UpdatePrimitivePose(const Core::FGuid& Id, Engine::FPrimitivePoseUpdate Update);

        /**
         * @brief 가시성 기록의 프레임을 넘깁니다. 월드는 컴포넌트 Tick 전에 호출합니다.
         * @details 지난 호출 뒤에 장면을 그린 적이 없으면 넘기지 않으므로, 렌더링 없이 이어지는 Tick은 가시성을 바꾸지 않습니다.
         */
        virtual void AdvanceVisibilityFrame();

        /**
         * @brief 프리미티브가 마지막으로 그린 프레임에 카메라 뷰나 그림자 맵의 대상이었는지 반환합니다.
         * @param[in] Id 장면 프리미티브의 식별자입니다.
         * @return 대상이었거나 아직 판단할 수 없으면 true입니다.
         */
        virtual bool WasPrimitiveRecentlyVisible(const Core::FGuid& Id) const;

        /**
         * @brief 식별자에 해당하는 프리미티브와 관련 GPU 리소스를 제거합니다.
         * @param[in] Id 장면 프리미티브의 식별자입니다.
         */
        virtual void RemovePrimitive(const Core::FGuid& Id) = 0;

        /**
         * @brief 현재 장면에 등록된 프리미티브 개수를 반환합니다.
         * @return 현재 장면에 등록된 프리미티브 개수입니다.
         */
        virtual std::size_t GetPrimitiveCount() const = 0;
    };

}

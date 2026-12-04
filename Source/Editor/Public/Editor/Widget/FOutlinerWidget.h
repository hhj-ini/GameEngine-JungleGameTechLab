/**
 * @file FOutlinerWidget.h
 * @brief 월드의 액터 목록과 선택 상태를 표시합니다.
 * @ingroup Editor
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Editor/FEditorContext.h"
#include "Editor/Widget/FEditorContextWidget.h"
#include "Core/Types.h"
#include <filesystem>
#include <optional>

namespace Editor {

    /**
     * @brief Outliner 목록의 한 줄입니다.
     * @ingroup Editor
     */
    struct FOutlinerRow {
        CoreUObject::TObjectRef<Engine::AActor> mActor{};
        float mIndent{};
        std::optional<Uint32> mExpansionId{};
    };

    /**
     * @brief Outliner 목록을 다시 만들어야 하는지 비교하는 액터 하나의 상태입니다.
     * @ingroup Editor
     */
    struct FOutlinerActorState {
        CoreUObject::TObjectRef<Engine::AActor> mActor{};
        const Engine::AActor* mAttachParent{};
        const Engine::AActor* mOutlinerParent{};
        /** @brief 검색 중에만 채웁니다. 이름은 검색 결과에만 영향을 줍니다. */
        std::size_t mNameHash{};

        bool operator==(const FOutlinerActorState&) const = default;
    };

    /**
     * @brief 월드의 액터 목록과 선택 상태를 표시합니다.
     * @ingroup Editor
     */
    class FOutlinerWidget final : public Editor::FEditorContextWidget {
    public:
        /**
         * @brief FOutlinerWidget의 초기 상태와 전달받은 의존성을 구성합니다.
         * @param[in,out] Context 패널이 조회하고 편집할 에디터 컨텍스트입니다.
         */
        explicit FOutlinerWidget(Editor::FEditorContext* Context);

        /**
         * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
         */
        ~FOutlinerWidget() override;

    private:
        /**
         * @brief 패널 고유의 ImGui 위젯과 내용을 그립니다.
         * @param[in] DeltaTime 이전 프레임 이후 경과한 시간(초)입니다.
         */
        void DrawContent(float DeltaTime) override;

		// 프로젝트 콘텐츠 폴더에서 차량용 FBX 및 스태틱 메시 후보를 수집
		void RefreshVehicleMeshCandidates();

		// 차량 생성 모달 팝업을 그리고 입력값으로 차량 폰을 생성
		void DrawNewVehicleModal();

    private:
		struct FVehicleMeshCandidate {
			Core::FString mLabel{};
			std::filesystem::path mFullPath{};
		};

        /**
         * @brief 액터의 이름과 타입을 거르는 검색어 버퍼입니다.
         */
        Core::TStaticArray<char, 128> mSearch{};

        /** @brief 마지막으로 만든 목록과 그때의 입력입니다. 입력이 같으면 목록을 그대로 씁니다. */
        Core::TArray<Editor::FOutlinerRow> mRows{};
        Core::TArray<Editor::FOutlinerActorState> mActorStates{};
        Core::TArray<Editor::FOutlinerActorState> mCurrentStates{};
        Core::TStaticArray<char, 128> mRowsSearch{};
        float mRowsIndentStep{};
        bool mRowsDirty{true};
		bool mOpenNewVehicleModal{};
		Core::TStaticArray<char, 128> mVehicleName{"MonsterTruck"};
		Editor::FVehicleCreateSettings mVehicleSettings{};
		Core::TArray<FVehicleMeshCandidate> mVehicleMeshCandidates{};
		Int32 mSelectedBodyMesh{-1};
		Int32 mSelectedWheelLeftMesh{-1};
		Int32 mSelectedWheelRightMesh{-1};
		Core::FString mVehicleModalError{};
    };

}

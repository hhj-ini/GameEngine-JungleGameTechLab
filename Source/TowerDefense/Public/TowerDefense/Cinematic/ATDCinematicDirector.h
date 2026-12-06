#pragma once

#include "Core/Math/FTransform.h"
#include "Core/Math/FVector.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Core/ReflectionMacros.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "ATDCinematicDirector.generated.h"

namespace TowerDefense {

    class ATDCinematicHUD;

    /**
     * @brief 컷신 이벤트 종류입니다. 언리얼 시퀀서의 Event Track 키 하나가 부르는 일을 종류별로 정해 둔 것입니다.
     * @details 카메라 컷과 위치 이동은 엔진 시퀀서(ALevelSequenceActor)가 하고, 이 이벤트는 그 밖의 일(자막·소리·애니 바꾸기)을 맡습니다.
     */
    UENUM()
    enum class ECinematicEvent : Uint8 {
        Caption,    ///< 화면 위쪽 큰 자막을 타자기처럼 씁니다. Text=글, Path=글자마다 낼 소리.
        Dialogue,   ///< 아래쪽 대사 상자. Target=말하는 이름, Text=대사, Path=글자마다 낼 소리(샌즈 '띠띠').
        ClearText,  ///< 자막과 대사를 지웁니다.
        Sound,      ///< 효과음 한 번. Path=wav, Value=볼륨(0이면 1).
        Music,      ///< 배경 음악 반복 시작. Path=wav, Value=볼륨.
        StopMusic,  ///< 배경 음악을 멈춥니다.
        Fade,       ///< 검은 화면으로 덮기. Value=목표 불투명도(1=완전히 검정), Text=걸리는 초(비우면 0.5).
        Letterbox,  ///< 위아래 검은 띠. Value 1=켜기, 0=끄기.
        Show,       ///< Target 액터들(쉼표로 여러 개)을 보이게 합니다.
        Hide,       ///< Target 액터들을 숨깁니다.
        Animation,  ///< Target 액터들의 스켈레탈 메시 애니를 Path로 바꿉니다. Value 1=반복, 0=한 번.
        Particle,   ///< Target 액터 위치에 파티클 Path를 띄웁니다. Value=높이(m).
        Static,     ///< 화면 전체 TV 노이즈. Value=지속 시간(초).
        Flash,      ///< 하얀 섬광. Value=지속 시간(초).
        Title,      ///< 화면 가운데 큰 글자(예: VS). Text=글, Value=지속 시간(초).
        Flicker,    ///< Target 액터들을 번갈아 하나씩만 보이게 합니다(TV 지지직). Value=지속 시간(초).
        Finish,     ///< 컷신 끝. NextScene 맵으로 넘어갑니다.
    };

    /**
     * @brief 시간표 한 줄입니다. 예: {Time 3.5, Dialogue, Target "오퍼스", Text "너네 수료 자격 없다", Path "Audio/Cinematic/Blip.wav"}
     */
    USTRUCT()
    struct FCinematicEventKey {
        GENERATED_BODY()

    public:
        UPROPERTY(Edit, Serialize)
        float mTime{};

        UPROPERTY(Edit, Serialize)
        TowerDefense::ECinematicEvent mType{TowerDefense::ECinematicEvent::Sound};

        UPROPERTY(Edit, Serialize)
        Core::FString mTarget{};

        UPROPERTY(Edit, Serialize, Meta = (MultiLine))
        Core::FString mText{};

        UPROPERTY(Edit, Serialize)
        Core::FString mPath{};

        UPROPERTY(Edit, Serialize)
        float mValue{};
    };

    /**
     * @brief 임시 상자를 진짜 메시로 바꾸는 규칙 하나입니다. 에디터에서 FBX를 임포트해 Mesh 경로의 .masset이 생기면 그때부터 바뀝니다.
     * @details 예: {Target "Student1:CapBase", Mesh "Meshes/Cinematic/SM_GradCap.masset", Hide "CapBoard,CapTassel"}
     *          → Student1 액터의 CapBase 상자가 학사모 메시가 되고, 판·술 상자는 숨습니다. .masset이 없으면 상자를 그대로 씁니다.
     */
    USTRUCT()
    struct FCinematicMeshSwap {
        GENERATED_BODY()

    public:
        /** "액터이름:컴포넌트이름" */
        UPROPERTY(Edit, Serialize)
        Core::FString mTarget{};

        UPROPERTY(Edit, Serialize)
        Core::FString mMesh{};

        /** 바꾼 뒤 컴포넌트의 위치·회전(pitch, yaw, roll)·크기입니다. 이 엔진은 컴포넌트 Transform을 월드 기준으로 저장합니다. */
        UPROPERTY(Edit, Serialize)
        FVector mLocation{};

        UPROPERTY(Edit, Serialize)
        FVector mRotation{};

        UPROPERTY(Edit, Serialize)
        FVector mScale{1.0f, 1.0f, 1.0f};

        /** 같은 액터에서 숨길 임시 컴포넌트 이름들(쉼표). */
        UPROPERTY(Edit, Serialize)
        Core::FString mHide{};
    };

    /**
     * @brief 컴포넌트를 스켈레탈 메시의 뼈에 붙여 따라가게 하는 규칙입니다. 예: 학사모를 Head 뼈에.
     * @details 언리얼은 AttachToComponent(Mesh, Rules, SocketName)로 소켓에 붙입니다. 우리 엔진은 소켓 부착이 없어서
     *          감독이 매 프레임 "뼈 월드 변환 × 처음 잰 상대 변환"으로 위치를 다시 잡습니다. (단순화)
     */
    USTRUCT()
    struct FCinematicBoneFollow {
        GENERATED_BODY()

    public:
        /** 액터 이름들(쉼표). 예: "Student1,Student2" */
        UPROPERTY(Edit, Serialize)
        Core::FString mActors{};

        /** 같은 액터에서 따라갈 컴포넌트 이름들(쉼표). 예: "CapBase,CapBoard,CapTassel" */
        UPROPERTY(Edit, Serialize)
        Core::FString mComponents{};

        /** 뼈 이름. 예: "Head" */
        UPROPERTY(Edit, Serialize)
        Core::FString mBone{};

        /** 첫 컴포넌트(모자 받침)를 뼈 위치에서 몇 m 위에 둘지. 예: 0.17이면 머리 뼈보다 17cm 위(정수리). */
        UPROPERTY(Edit, Serialize)
        float mHeight{};
    };

    /**
     * @brief 맵에 하나 두는 컷신 감독입니다. 시간이 흐르면 Events를 순서대로 실행하고, 끝나면 NextScene으로 넘어갑니다.
     * @details 언리얼에서는 Level Sequence 안의 Event Track이 블루프린트 이벤트를 부릅니다. 우리 엔진 시퀀서에는 이벤트 트랙이 없어서
     *          같은 맵의 ALevelSequenceActor(카메라·이동)와 시간을 0초부터 같이 세는 액터로 따로 둡니다. (단순화)
     *          ESC·스페이스·엔터·클릭을 누르면 건너뛰기(ATDCinematicHUD가 RequestSkip을 부름).
     */
    UCLASS()
    class ATDCinematicDirector : public Engine::AActor {
        GENERATED_BODY()

    public:
        void BeginPlay() override;

        void Tick(float DeltaTime) override;

        void EndPlay() override;

        /** @brief 남은 컷을 건너뛰고 다음 맵으로 갑니다. 시작 1초 안의 입력은 무시합니다(이전 맵에서 누른 키). */
        void RequestSkip();

        float GetElapsed() const { return mElapsed; }

    private:
        void Fire(const TowerDefense::FCinematicEventKey& Key);

        void Finish();

        ATDCinematicHUD* GetCinematicHUD() const;

        /** @brief 이름이 같은 액터들을 찾습니다. Names는 "A,B,C"처럼 쉼표로 여러 개를 줄 수 있습니다. */
        Core::TArray<Engine::AActor*> FindActors(const Core::FString& Names) const;

        void UpdateFlicker(float DeltaTime);

        /** @brief BeginPlay에서 한 번: .masset이 있는 규칙만 적용합니다. */
        void ApplyMeshSwaps();

        /** @brief BeginPlay에서 한 번: 규칙마다 (컴포넌트, 메시, 뼈 번호)를 찾아 둡니다. */
        void BindBoneFollows();

        /** @brief 매 프레임: 컴포넌트를 뼈 위치로 옮깁니다. 첫 포즈가 나온 뒤 상대 변환을 한 번 잽니다. */
        void UpdateBoneFollows();

    private:
        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::TArray<TowerDefense::FCinematicEventKey> mEvents{};

        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::TArray<TowerDefense::FCinematicMeshSwap> mMeshSwaps{};

        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::TArray<TowerDefense::FCinematicBoneFollow> mBoneFollows{};

        /** 끝나면 열 맵입니다. 예: "Maps/MapGame.masset". 비우면 마지막 화면에 머뭅니다. */
        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::FString mNextScene{};

        /** 다음 맵으로 넘길 세션 값입니다. 예: TD.Entry=Retry면 전투 화면에서 바로 시작합니다. 비우면 넘기지 않습니다. */
        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::FString mNextEntry{};

        float mElapsed{};
        Index_t mNextEvent{};
        bool mFinished{};
        Uint32 mMusicId{};

        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> mFlickerActors{};
        float mFlickerRemaining{};
        float mFlickerTimer{};
        Index_t mFlickerIndex{};

        struct FSpawnedEffect {
            CoreUObject::TObjectRef<Engine::AActor> Actor{};
            float Remaining{};
        };
        Core::TArray<FSpawnedEffect> mEffects{};

        struct FBoneFollower {
            CoreUObject::TObjectRef<Engine::USceneComponent> Component{};
            CoreUObject::TObjectRef<Engine::USkeletalMeshComponent> Mesh{};
            Index_t Bone{};
            float Height{};
            bool Anchor{};   ///< 규칙의 첫 컴포넌트. 이것을 뼈 위 Height에 맞추고 나머지는 같은 만큼 옮깁니다.
            FTransform Relative{};
            bool Captured{};
        };
        Core::TArray<FBoneFollower> mFollowers{};
    };

}

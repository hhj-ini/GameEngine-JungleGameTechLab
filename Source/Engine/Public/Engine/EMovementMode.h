#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "EMovementMode.generated.h"

namespace Engine {

	// 캐릭터 이동 컴포넌트의 현재 이동 상태
	UENUM()
	enum class EMovementMode : Uint8 {
		None,
		Walking,
		Falling,
		Flying,
		// 지형과 부딪히는 검사 없이 NavMesh 위를 걷습니다(RTS 유닛용). 언리얼 MOVE_NavWalking과 같은 역할입니다.
		NavWalking
	};

}

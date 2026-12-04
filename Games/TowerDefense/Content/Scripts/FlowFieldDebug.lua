-- 흐름장 화살표(M7 5단계 디버그 오버레이)를 V 키로 켜고 끕니다. (소유: B)
-- 웨이브 러너(AWaveRunner)가 흐름장을 만든 뒤 자기에게 이 스크립트를 붙입니다. 키 입력은 Lua만 받기 때문입니다.
-- 화살표를 꺼도 흐름장과 적 이동은 그대로입니다.

function Tick(dt)
    if not Input.WasPressed(Key.V) then
        return
    end

    for _, arrows in ipairs(World.FindComponentsByClass("UFlowFieldDebugComponent")) do
        local show = not arrows:GetProperty("ShowArrows")
        arrows:SetBoolProperty("ShowArrows", show)
        print("[Flow] arrows " .. (show and "on" or "off"))
    end
end

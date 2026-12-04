-- 지면 액터에 붙인다. Camera Bounds 상자의 XY 범위와 중심 높이가 카메라 초점 영역이다.
function BeginPlay()
    local bounds = Actor:GetComponentByName("Camera Bounds")
    local surface = bounds or Actor:GetComponentByClass("UPrimitiveComponent")
    if not surface then
        return
    end

    local low, high = surface:GetWorldBounds()
    if not low or low.x >= high.x or low.y >= high.y then
        return
    end

    local height = bounds and (low.z + high.z) / 2 or high.z
    World.BattlefieldMap = {ground = Actor, min = low, max = high, height = height}
    if World.CenterBattlefieldCamera then
        World.CenterBattlefieldCamera((low.x + high.x) / 2, (low.y + high.y) / 2)
    end
end

function EndPlay()
    local map = World.BattlefieldMap
    if map and map.ground.UUID == Actor.UUID then
        World.BattlefieldMap = nil
    end
end

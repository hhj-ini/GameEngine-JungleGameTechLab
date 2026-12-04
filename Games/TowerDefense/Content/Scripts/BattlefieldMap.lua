-- 지면 액터에 붙인다. Camera Bounds 상자의 XY 범위와 중심 높이가 카메라 초점 영역이다.
-- 맵에 랜드스케이프가 있으면 지형이 지면이다. 이때 중심 높이는 카메라가 내려가는 하한이다.
local function findTerrain()
    local actors, ids = {}, {}
    for _, component in ipairs(World.FindComponentsByClass("ULandscapeComponent")) do
        local owner = component.Owner
        if not ids[owner.UUID] then
            ids[owner.UUID] = true
            table.insert(actors, owner)
        end
    end
    return actors, ids
end

-- 지면 질의를 채운다. raycast는 맞지 않으면 nil이거나 IsHit이 거짓이다.
local function bindSurface(map, ground)
    local terrain, terrainIds = findTerrain()
    if #terrain == 0 then
        map.isGround = function(actor) return actor.UUID == ground.UUID end
        map.raycast = function(origin, direction) return ground:Raycast(origin, direction) end
        map.heightAt = function() return map.height end
        return
    end

    -- 지형 맵은 넓어서 전체를 조망할 수 있게 카메라를 더 멀리 뺀다.
    map.maxDistance = 200
    map.isGround = function(actor) return terrainIds[actor.UUID] == true end
    map.raycast = function(origin, direction)
        local nearest
        for _, actor in ipairs(terrain) do
            if actor:IsValid() then
                local hit = actor:Raycast(origin, direction)
                if hit.IsHit and (not nearest or hit.Distance < nearest.Distance) then
                    nearest = hit
                end
            end
        end
        return nearest
    end
    map.heightAt = function(x, y)
        local hit = map.raycast(Vector.new(x, y, 200), Vector.new(0, 0, -1))
        return hit and math.max(map.height, hit.Position.z) or map.height
    end
end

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
    bindSurface(World.BattlefieldMap, Actor)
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

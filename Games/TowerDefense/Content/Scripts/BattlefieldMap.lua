-- Camera Bounds는 이동·미니맵 목표의 경계다. 그 밖의 실제 지형은 화면 여백으로 쓴다.
-- 랜드스케이프에서는 실제 지면 높이를 사용해 낮은 가장자리에서도 초점이 공중에 뜨지 않게 한다.
local function findTerrain(map)
    local actors, ids = {}, {}
    local tiles = {}
    for _, component in ipairs(World.FindComponentsByClass("ULandscapeComponent")) do
        local low, high = component:GetWorldBounds()
        if low and low.x <= map.max.x and high.x >= map.min.x and low.y <= map.max.y and high.y >= map.min.y then
            map.floorZ = math.min(map.floorZ, low.z)
            map.ceilingZ = math.max(map.ceilingZ, high.z)
            table.insert(tiles, {low = low, high = high})
        end
        local owner = component.Owner
        if not ids[owner.UUID] then
            ids[owner.UUID] = true
            table.insert(actors, owner)
        end
    end
    -- 직사각형으로 빈틈없이 이어진 타일만 화면 경계로 사용한다.
    -- 같은 열의 Y 구간을 확인한 뒤, 모든 열이 같은 남북 끝을 공유하는지 확인한다.
    table.sort(tiles, function(a, b)
        if a.low.x == b.low.x then return a.low.y < b.low.y end
        return a.low.x < b.low.x
    end)
    if #tiles > 0 then
        local first, last = tiles[1].low, tiles[#tiles].high
        local x, right, y = first.x, tiles[1].high.x, first.y
        local filled = first.x <= map.min.x and first.y <= map.min.y
            and last.x >= map.max.x and last.y >= map.max.y
        for _, tile in ipairs(tiles) do
            if tile.low.x ~= x then
                filled = filled and tile.low.x == right and y == last.y
                x, right, y = tile.low.x, tile.high.x, first.y
            end
            filled = filled and tile.high.x == right and tile.low.y == y
            y = tile.high.y
        end
        if filled and y == last.y then
            map.cameraMin, map.cameraMax = first, last
            map.hasTerrainMargin = first.x < map.min.x or first.y < map.min.y
                or last.x > map.max.x or last.y > map.max.y
        end
    end
    return actors, ids
end

-- 지면 질의를 채운다. raycast는 맞지 않으면 nil이거나 IsHit이 거짓이다.
local function bindSurface(map, ground)
    map.floorZ, map.ceilingZ = map.height, map.height
    local terrain, terrainIds = findTerrain(map)
    -- View Bounds가 있으면 지형 밖 바위산까지 화면에 담아, 전장 끝을 HUD 위로 끌어올려 볼 수 있게 한다.
    local view = ground:GetComponentByName("View Bounds")
    local viewLow, viewHigh
    if view then viewLow, viewHigh = view:GetWorldBounds() end
    if viewLow and viewLow.x <= map.min.x and viewLow.y <= map.min.y and viewHigh.x >= map.max.x and viewHigh.y >= map.max.y then
        map.cameraMin, map.cameraMax = viewLow, viewHigh
        map.hasTerrainMargin = true
    end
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
        local hit = map.raycast(Vector.new(x, y, map.ceilingZ + 1), Vector.new(0, 0, -1))
        return hit and hit.Position.z or map.height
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
    World.BattlefieldMap = {ground = Actor, min = low, max = high, cameraMin = low, cameraMax = high, height = height}
    -- World XY in metres. The fixed-tower exclusion keeps the base exit open for moving troops.
    if Actor:GetName() == "Battlefield Ground" then
        local base = World.FindActor("Training Base")
        local basePos = base and base:GetActorLocation()
        if basePos and basePos.y > 40 then
            World.BattlefieldMap.deployment = {-84, 72, -52, 92}
            World.BattlefieldMap.protectedLane = {-74, 72, -62, 86}
        else
            World.BattlefieldMap.deployment = {-100, -86, -60, -54}
            World.BattlefieldMap.protectedLane = {-86, -74, -60, -70}
        end
    elseif Actor:GetName() == "Training Field" then
        World.BattlefieldMap.deployment = {-16, -20, 6, 4}
        World.BattlefieldMap.protectedLane = {-4, -10, 6, -6}
    end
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

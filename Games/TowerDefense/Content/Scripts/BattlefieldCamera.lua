-- 초점 거리 26m에서 초당 28m. 맵에 배치한 카메라의 방향과 렌즈를 따른다.
local openingDistance = 26
local panRate, zoomStep, minDistance = 28 / openingDistance, 2.5, 12
local keepZoom
local zoomTarget, zoomPoint, zoomRay
local zoomRate = 22 -- 약 0.18초에 남은 거리의 98%를 이동한다.
-- 초점 높이는 주변 지면의 평균을 약 0.3초 시간상수로 따라가 언덕을 넘을 때 화면이 출렁이지 않게 한다.
local heightRate, heightRadius = 3.5, 5
-- 언덕 때문에 시야 폭을 줄이는 거리 변화도 약 0.25초 시간상수로 따라간다.
local widthRate = 4
local widthTarget
-- 렌더러의 단정도 역투영 오차(먼 평면 10km)를 경계 안쪽으로 흡수한다.
local boundaryMargin = 0.1
local focusX, focusY, focusZ, targetZ, distance = 0, 0, nil, nil, openingDistance
local aimX, aimY, requestedDistance = 0, 0, distance
local lens, rotation, forward, right, up, headingX, headingY
local preferredFocal, appliedFocal, projection
local grabX, grabY
local home, homeAnchorX, homeAnchorY

local function clamp(value, low, high)
    return math.max(low, math.min(value, high))
end

local function axis(positive, negative)
    return (Input.IsDown(positive) and 1 or 0) - (Input.IsDown(negative) and 1 or 0)
end

-- 가장자리 띠에 닿으면 곧바로 최고 속도로 움직인다.
local function edgeAxis(pixel, size, band)
    if pixel < band then
        return -1
    elseif pixel >= size - band then
        return 1
    end
    return 0
end

-- 초점 주변 다섯 점의 평균 높이. 작은 둔덕마다 카메라가 오르내리지 않게 한다.
local function smoothHeightAt(map, x, y)
    local r = heightRadius
    return (map.heightAt(x, y) * 2 + map.heightAt(x + r, y) + map.heightAt(x - r, y)
        + map.heightAt(x, y + r) + map.heightAt(x, y - r)) / 6
end

-- 지면까지 높이 1m당 각 화면 모서리가 눈 위치에서 이동하는 XY 거리.
local function cornerSlopes(aspect, tangent)
    local minX, minY, maxX, maxY = math.huge, math.huge, -math.huge, -math.huge
    for sx = -1, 1, 2 do
        for sy = -1, 1, 2 do
            local ray = rotation:RotateVector(Vector.new(1, sx * aspect * tangent, sy * tangent))
            if ray.z >= -0.0001 then return nil end
            local x, y = -ray.x / ray.z, -ray.y / ray.z
            minX, maxX = math.min(minX, x), math.max(maxX, x)
            minY, maxY = math.min(minY, y), math.max(maxY, y)
        end
    end
    return {minX = minX, maxX = maxX, minY = minY, maxY = maxY}
end

-- 최저 지면과 최고 지면 사이의 모든 교점을 포함한다. 네 광선이 한 방향으로
-- 기울면 높은 지형의 가까운 교점이 최저 평면의 사각형보다 카메라 쪽에 있다.
local function maxEyeHeight(span, low, high, relief)
    local spread = high - low
    local near = math.max(0, low, -high)
    if span <= (spread + near) * relief then
        return span / (spread + near)
    end
    return (span - near * relief) / spread
end

local function fitProjection(map, aspect, tangent)
    local slopes = cornerSlopes(aspect, tangent)
    if not slopes then return nil end
    local relief = map.ceilingZ - map.floorZ
    local spanX = map.cameraMax.x - map.cameraMin.x - 2 * boundaryMargin
    local spanY = map.cameraMax.y - map.cameraMin.y - 2 * boundaryMargin
    slopes.maxHeight = math.min(maxEyeHeight(spanX, slopes.minX, slopes.maxX, relief),
        maxEyeHeight(spanY, slopes.minY, slopes.maxY, relief))
    return slopes
end

local function updateProjection(map, z)
    local width, height = Input.GetViewportSize()
    local aspect = width and width / height or (projection and projection.aspect) or 16 / 9
    local actual = lens:GetFocalLength()
    if not appliedFocal or math.abs(actual - appliedFocal) > actual * 0.00001 then
        preferredFocal = actual
    end
    local sensor = lens:GetSensorHeight()
    local minEyeHeight = z - map.floorZ - forward.z * minDistance
    if projection and projection.map == map and projection.aspect == aspect and projection.sensor == sensor
        and projection.preferred == preferredFocal and projection.maxHeight >= minEyeHeight
        and (not projection.narrowed or projection.atHeight == z) then
        return projection
    end

    -- 초광폭 화면은 16:9의 가로 화각을 유지한다. 같은 수직 화각으로 계속 넓히면
    -- 모서리 광선 때문에 본진이 최소 거리에서도 화면 밖에 놓인다.
    local viewFocal = preferredFocal * math.max(1, aspect / (16 / 9))
    local focal = viewFocal
    local fit = fitProjection(map, aspect, sensor / (2 * focal))
    if not fit or fit.maxHeight < minEyeHeight then
        -- 수평선이 보이거나 극단적인 창 비율에서 최소 줌도 안 들어가면 렌즈를 좁힌다.
        local low, high = focal, focal
        for _ = 1, 32 do
            high = high * 2
            fit = fitProjection(map, aspect, sensor / (2 * high))
            if fit and fit.maxHeight >= minEyeHeight then break end
        end
        if not fit or fit.maxHeight < minEyeHeight then return nil end
        for _ = 1, 16 do
            local mid = (low + high) / 2
            local candidate = fitProjection(map, aspect, sensor / (2 * mid))
            if candidate and candidate.maxHeight >= minEyeHeight then
                high, fit = mid, candidate
            else
                low = mid
            end
        end
        focal = high
    end
    if actual ~= focal then lens:SetFocalLength(focal) end
    appliedFocal = lens:GetFocalLength()
    fit.map, fit.aspect, fit.sensor, fit.preferred = map, aspect, sensor, preferredFocal
    fit.tanY = sensor / (2 * appliedFocal)
    fit.leftRay = rotation:RotateVector(Vector.new(1, -aspect * fit.tanY, 0))
    fit.rightRay = rotation:RotateVector(Vector.new(1, aspect * fit.tanY, 0))
    fit.narrowed, fit.atHeight = focal ~= viewFocal, z
    projection = fit
    return fit
end

local function constrainedFocus(map, fit, x, y, z, nextDistance)
    local eyeZ = z - forward.z * nextDistance
    local far, near = eyeZ - map.floorZ, math.max(0, eyeZ - map.ceilingZ)
    local function limit(value, low, high, minSlope, maxSlope, direction)
        local back = direction * nextDistance
        return clamp(value, low + boundaryMargin + back - math.min(far * minSlope, near * minSlope),
            high - boundaryMargin + back - math.max(far * maxSlope, near * maxSlope))
    end
    return limit(x, map.cameraMin.x, map.cameraMax.x, fit.minX, fit.maxX, forward.x),
        limit(y, map.cameraMin.y, map.cameraMax.y, fit.minY, fit.maxY, forward.y)
end

-- 본진은 탑과 깃발을 포함한 실제 메시 경계 전체를 본다. 아래 30%는
-- HUD 115%의 미니맵·명령판까지 비워 두고, 위쪽은 전투 정보 바를 피한다.
local function homeFits(fit, cx, cy, z, d)
    for _, corner in ipairs(home.corners) do
        local dx, dy, dz = corner.x - cx, corner.y - cy, corner.z - z
        local depth = d + forward.x * dx + forward.y * dy + forward.z * dz
        if depth <= 0 then return false end
        local sx = (right.x * dx + right.y * dy + right.z * dz) / (depth * fit.tanY * fit.aspect)
        local sy = (up.x * dx + up.y * dy + up.z * dz) / (depth * fit.tanY)
        if math.abs(sx) > 0.88 or sy > 0.84 or sy < -0.40 then return false end
    end
    return true
end

-- 화면비가 바뀌어도 현재 전선이나 확대 상태가 본진의 최대 거리를 정하지 않게 한다.
local function openingLimit(map, fit)
    if not home then return openingDistance end
    if fit.homeDistance then return fit.homeDistance end
    local z = map.heightAt(home.x, home.y)
    local limit = math.min(openingDistance, (fit.maxHeight - (z - map.floorZ)) / -forward.z)
    local function fits(d)
        local cx, cy = constrainedFocus(map, fit, home.x, home.y, z, d)
        return homeFits(fit, cx, cy, z, d)
    end
    -- 가까워도 지붕이 잘릴 수 있어 먼 쪽부터 유효 구간을 찾는다.
    local blocked = limit
    for i = 0, 32 do
        local d = limit - (limit - minDistance) * i / 32
        if fits(d) then
            if i > 0 then
                for _ = 1, 16 do
                    local mid = (d + blocked) / 2
                    if fits(mid) then d = mid else blocked = mid end
                end
            end
            limit = d
            break
        end
        blocked = d
    end
    fit.homeDistance = limit
    return limit
end

-- 지도 끝에서는 높이에 따라 허용되는 XY도 바뀐다. 이동 직후부터 보정한 초점과 지면을 맞춘다.
local function groundedFocus(map, fit, x, y, z, d)
    local low, high = map.floorZ, map.ceilingZ
    for _ = 1, 12 do
        local cx, cy = constrainedFocus(map, fit, x, y, z, d)
        local ground = map.heightAt(cx, cy)
        if math.abs(ground - z) < 0.005 then return cx, cy, z end
        if ground > z then low = z else high = z end
        -- 경사면에서 두 높이를 왕복할 때만 탐색 구간을 줄인다.
        z = (ground > low and ground < high) and ground or (low + high) / 2
    end
    local cx, cy = constrainedFocus(map, fit, x, y, z, d)
    return cx, cy, z
end

-- 화면 중앙 가로선 양 끝의 지형 교점을 수평면에 투영한 폭이다.
local function groundWidth(map, fit, x, y, z, d)
    local eye = Vector.new(x - forward.x * d, y - forward.y * d, z - forward.z * d)
    local left = map.raycast(eye, fit.leftRay)
    local rightHit = map.raycast(eye, fit.rightRay)
    if not (left and left.IsHit and rightHit and rightHit.IsHit) then return nil end
    local a, b = left.Position, rightHit.Position
    return math.sqrt((a.x - b.x)^2 + (a.y - b.y)^2)
end

local function mapGameView(map, fit, x, y, z, d, snapHeight)
    if home and not fit.homeWidth then
        local hx, hy, hz = groundedFocus(map, fit, home.x, home.y, map.heightAt(home.x, home.y), fit.homeDistance)
        fit.homeWidth = groundWidth(map, fit, hx, hy, hz, fit.homeDistance)
    end

    local function focusAt(candidate)
        local ax, ay = x, y
        if zoomPoint then
            -- 임시 거리 제한이 걸려도 휠을 돌린 지면이 같은 픽셀에 남게 한다.
            local t = (zoomPoint.z - (z - forward.z * candidate)) / zoomRay.z
            ax = clamp(zoomPoint.x - zoomRay.x * t + forward.x * candidate, map.min.x, map.max.x)
            ay = clamp(zoomPoint.y - zoomRay.y * t + forward.y * candidate, map.min.y, map.max.y)
        end
        if snapHeight then return groundedFocus(map, fit, ax, ay, z, candidate) end
        local cx, cy = constrainedFocus(map, fit, ax, ay, z, candidate)
        return cx, cy, z
    end

    local cx, cy, cz = focusAt(d)
    local width = fit.homeWidth and groundWidth(map, fit, cx, cy, cz, d)
    if width and width > fit.homeWidth + 0.005 then
        -- 평지에서의 폭 변화로 첫 후보를 구하고, 양쪽의 지형이 달라질 때만 다시 좁힌다.
        local low, high = minDistance, d
        local candidate = math.max(low, d - (width - fit.homeWidth) / (2 * fit.aspect * fit.tanY))
        for _ = 1, 9 do
            local tx, ty, tz = focusAt(candidate)
            local span = groundWidth(map, fit, tx, ty, tz, candidate)
            if span and span <= fit.homeWidth + 0.005 then
                low = candidate
                if fit.homeWidth - span < 0.02 then break end
            else
                high = candidate
            end
            candidate = (low + high) / 2
        end
        d = low
        cx, cy, cz = focusAt(d)
    end
    return cx, cy, cz, d
end

local function applyView(map, x, y, z, zoom, frameTarget, snapHeight, dt)
    local previousFit = projection
    local fit = updateProjection(map, z)
    if not fit then return end
    x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
    if keepZoom then
        local easing = widthTarget and math.abs(distance - widthTarget) > 0.001
        if not snapHeight and not easing and fit == previousFit and x == aimX and y == aimY
            and z == focusZ and zoom == requestedDistance then return end
    elseif not targetZ or aimX ~= x or aimY ~= y then
        targetZ = smoothHeightAt(map, x, y)
    end
    aimX, aimY = x, y
    local maxZoom = (fit.maxHeight - (z - map.floorZ)) / -forward.z
    -- 좁은 전장의 모서리는 일반 줌 하한에서도 본진이 화면 끝에 걸릴 수 있다.
    local closest = keepZoom and minDistance or (homeAnchorX and 8 or math.min(minDistance, distance))
    local limit = keepZoom and openingDistance or (map.maxDistance or 40)
    requestedDistance = clamp(zoom, closest, limit)
    maxZoom = math.min(limit, maxZoom)
    local nextDistance = math.min(requestedDistance, maxZoom)
    if keepZoom then
        nextDistance = math.min(nextDistance, openingLimit(map, fit))
    else
        requestedDistance = nextDistance
    end
    if not keepZoom and (frameTarget or homeAnchorX or map.hasTerrainMargin) then
        local function targetFits(d)
            local cx, cy = constrainedFocus(map, fit, x, y, z, d)
            if homeAnchorX and not homeFits(fit, cx, cy, z, d) then return false end
            local dx, dy = x - cx, y - cy
            local depth = d + forward.x * dx + forward.y * dy
            if depth <= 0 then return false end
            local sx = (right.x * dx + right.y * dy) / (depth * fit.tanY * fit.aspect)
            local sy = (up.x * dx + up.y * dy) / (depth * fit.tanY)
            if homeAnchorX then return not frameTarget or (math.abs(sx) <= 0.25 and math.abs(sy) <= 0.25) end
            -- 조작 목표가 위 상태 바나 아래 명령창 뒤로 넘어가기 전에 줌을 당긴다.
            return math.abs(sx) <= 0.62 and sy >= -0.16 and sy <= 0.36
        end
        if not targetFits(nextDistance) then
            local accepted, blocked = closest, nextDistance
            local previous = clamp(distance, closest, maxZoom)
            -- 가까이 당길 때도 깃발이 위로 잘릴 수 있다. 직전 유효한 거리에서 요청 거리 쪽으로 찾는다.
            if targetFits(previous) then
                accepted = previous
            elseif homeAnchorX and not targetFits(closest) then
                -- 화면비를 바꾸면 직전 거리와 최단 거리 모두 유효하지 않을 수 있다.
                for i = 1, 32 do
                    local candidate = closest + (maxZoom - closest) * i / 32
                    if targetFits(candidate) then
                        accepted = candidate
                        break
                    end
                end
            end
            for _ = 1, 16 do
                local mid = (accepted + blocked) / 2
                if targetFits(mid) then accepted = mid else blocked = mid end
            end
            nextDistance = accepted
        end
    end
    if keepZoom then
        local snap = snapHeight or previousFit ~= fit
        local wantedX, wantedY = x, y
        x, y, z, nextDistance = mapGameView(map, fit, x, y, z, nextDistance, snap)
        widthTarget = nextDistance
        -- 화면을 옮기다 언덕 때문에 바뀐 거리는 한 번에 건너뛰지 않고 따라간다.
        -- 휠 줌과 위치 이동(미니맵·본진)은 바로 맞춘다.
        if dt and not snap and not zoomPoint and not zoomTarget and math.abs(nextDistance - distance) > 0.001 then
            nextDistance = nextDistance + (distance - nextDistance) * math.exp(-widthRate * dt)
            x, y = constrainedFocus(map, fit, wantedX, wantedY, z, nextDistance)
        end
        targetZ = snap and z or smoothHeightAt(map, x, y)
        if zoomPoint then aimX, aimY = x, y end
    else
        x, y = constrainedFocus(map, fit, x, y, z, nextDistance)
    end
    local eyeZ = z - forward.z * nextDistance
    if focusX == x and focusY == y and focusZ == z and distance == nextDistance then return end
    focusX, focusY, focusZ, distance = x, y, z, nextDistance
    local pose = Actor:GetActorTransform()
    pose.Rotation = rotation
    pose.Location = Vector.new(x - forward.x * distance, y - forward.y * distance, eyeZ)
    Actor:SetActorTransform(pose)
end

local function readHome(actor)
    local pos = actor:GetActorLocation()
    local minX, minY, minZ, maxX, maxY, maxZ = pos.x, pos.y, pos.z, pos.x, pos.y, pos.z
    for _, mesh in ipairs(World.FindComponentsByClass("UStaticMeshComponent")) do
        if mesh.Owner.UUID == actor.UUID then
            local low, high = mesh:GetWorldBounds()
            if low then
                minX, minY, minZ = math.min(minX, low.x), math.min(minY, low.y), math.min(minZ, low.z)
                maxX, maxY, maxZ = math.max(maxX, high.x), math.max(maxY, high.y), math.max(maxZ, high.z)
            end
        end
    end
    local corners = {}
    for _, x in ipairs({minX, maxX}) do
        for _, y in ipairs({minY, maxY}) do
            for _, z in ipairs({minZ, maxZ}) do table.insert(corners, Vector.new(x, y, z)) end
        end
    end
    return {id = actor.UUID, x = pos.x, y = pos.y, corners = corners}
end

local function stopZoom()
    zoomTarget, zoomPoint, zoomRay = nil, nil, nil
end

local function groundUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin or direction.z >= 0 then return end
    local t = (focusZ - origin.z) / direction.z
    return origin.x + direction.x * t, origin.y + direction.y * t
end

function BeginPlay()
    keepZoom = World.GetScenePath() == "Maps/MapGame.masset"
    lens = Actor:GetComponentByClass("UCameraComponent")
    if not lens then return end
    local pose = Actor:GetActorTransform()
    local angles = pose:GetRotator()
    if angles.Pitch >= -1 then
        pose:SetRotator(Rotator.new(-50, angles.Yaw, angles.Roll))
    end
    rotation = pose.Rotation:Normalized()
    forward = rotation:RotateVector(Vector.new(1, 0, 0))
    right = rotation:RotateVector(Vector.new(0, 1, 0))
    up = rotation:RotateVector(Vector.new(0, 0, 1))
    headingX, headingY = math.cos(math.rad(angles.Yaw)), math.sin(math.rad(angles.Yaw))
    World.GetBattlefieldView = function()
        return {x = aimX, y = aimY, distance = requestedDistance, atBase = homeAnchorX ~= nil}
    end
    local function center(x, y, zoom, frameTarget)
        grabX, grabY = nil, nil
        stopZoom()
        local map = World.BattlefieldMap
        if not map then return end
        x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
        targetZ, aimX, aimY = map.heightAt(x, y), x, y
        applyView(map, x, y, targetZ, zoom or requestedDistance, frameTarget, true)
    end
    World.CenterBattlefieldCamera = function(x, y, zoom)
        homeAnchorX, homeAnchorY = nil, nil
        -- 미니맵에서 본진 바로 주변을 짚으면 현재 배율에서 성이 잘리는 경우만 당긴다.
        if not keepZoom and not zoom and home and (x - home.x)^2 + (y - home.y)^2 <= minDistance^2 then
            homeAnchorX, homeAnchorY = x, y
        end
        center(x, y, zoom)
    end
    World.FocusBattlefieldTarget = function(x, y)
        homeAnchorX, homeAnchorY = nil, nil
        if not keepZoom and home and x == home.x and y == home.y then homeAnchorX, homeAnchorY = x, y end
        center(x, y, keepZoom and requestedDistance or distance, true)
    end
    World.FocusBattlefieldBase = function(actor)
        if not home or home.id ~= actor.UUID then home = readHome(actor) end
        homeAnchorX, homeAnchorY = home.x, home.y
        center(home.x, home.y, openingDistance, true)
    end
    local map = World.BattlefieldMap
    if map then World.CenterBattlefieldCamera((map.min.x + map.max.x) / 2, (map.min.y + map.max.y) / 2) end
end

function EndPlay()
    if lens and lens:IsValid() and preferredFocal then lens:SetFocalLength(preferredFocal) end
    World.GetBattlefieldView = nil
    World.CenterBattlefieldCamera = nil
    World.FocusBattlefieldTarget = nil
    World.FocusBattlefieldBase = nil
end

local function smoothZoom(map, wheel, sensitivity, dt)
    if wheel ~= 0 then
        -- 연속 입력은 누적하고, 방향을 바꾸면 현재 보이는 거리에서 바로 반전한다.
        local start = zoomTarget or (wheel < 0 and requestedDistance or distance)
        if (start - distance) * wheel > 0 then start = distance end
        local limit = openingLimit(map, projection)
        zoomTarget = clamp(start - wheel * zoomStep * sensitivity, minDistance, limit)
        local origin, ray = Input.GetPointerRay()
        local hit = origin and ray.z < 0 and zoomTarget ~= distance and map.raycast(origin, ray)
        zoomPoint = hit and hit.IsHit and hit.Position or nil
        zoomRay = zoomPoint and ray or nil
    end
    if not zoomTarget then return requestedDistance end
    local current = zoomTarget > distance and requestedDistance or distance
    local nextDistance = zoomTarget + (current - zoomTarget) * math.exp(-zoomRate * dt)
    if math.abs(nextDistance - zoomTarget) < 0.01 then
        nextDistance = zoomTarget
        zoomTarget = nil
    end
    return nextDistance
end

function Tick(dt)
    local map = World.BattlefieldMap
    if not map or not focusZ then return end
    if not Input.IsWorldInputActive() or (World.BattlefieldHUD and World.BattlefieldHUD.isLocked()) then
        grabX, grabY = nil, nil
        stopZoom()
        applyView(map, aimX, aimY, focusZ, requestedDistance)
        return
    end

    if Input.IsDown(Key.MouseMiddle) then
        stopZoom()
        local x, y = groundUnderPointer()
        if not x then
            grabX, grabY = nil, nil
        elseif Input.WasPressed(Key.MouseMiddle) and not Input.IsDown(Key.MouseLeft) then
            grabX, grabY = x, y
        elseif grabX then
            local previousX, previousY = focusX, focusY
            if x ~= grabX or y ~= grabY then homeAnchorX, homeAnchorY = nil, nil end
            applyView(map, aimX + grabX - x, aimY + grabY - y, focusZ, requestedDistance)
            -- 실제 이동량으로 기준점을 갱신해야 경계에서 반대로 끄는 즉시 빠져나온다.
            grabX, grabY = x + focusX - previousX, y + focusY - previousY
            return
        end
        applyView(map, aimX, aimY, focusZ, requestedDistance)
        return
    end
    grabX, grabY = nil, nil

    local x, y = axis(Key.Up, Key.Down), axis(Key.Right, Key.Left)
    local dragging = Input.IsDown(Key.MouseLeft) or Input.WasReleased(Key.MouseLeft) or Input.WasReleased(Key.MouseMiddle)
    local hud = World.GetHUD()
    if not dragging and (not hud or hud:GetProperty("EdgeScroll") ~= false) then
        local px, py = Input.GetPointerPosition()
        local edgeX, edgeY
        if px then
            local width, height = Input.GetViewportSize()
            local band = math.max(2, math.min(width / 1280, height / 720) * 10)
            edgeX, edgeY = edgeAxis(px, width, band), edgeAxis(py, height, band)
        else
            edgeX, edgeY = Input.GetOutsideViewportDirection()
        end
        x, y = clamp(x - edgeY, -1, 1), clamp(y + edgeX, -1, 1)
    end

    local wheel = Input.GetMouseWheel()
    if x ~= 0 or y ~= 0 then
        homeAnchorX, homeAnchorY = nil, nil
    elseif keepZoom and wheel > 0 then
        homeAnchorX, homeAnchorY = nil, nil
    elseif not keepZoom and wheel < 0 and home and not homeAnchorX and projection
        and (focusX - home.x)^2 + (focusY - home.y)^2 <= distance^2
        and homeFits(projection, focusX, focusY, focusZ, distance) then
        homeAnchorX, homeAnchorY = focusX, focusY
    end
    local speed = hud and hud:GetProperty("CameraSpeed") or 1
    local sensitivity = hud and hud:GetProperty("ZoomSpeed") or 1
    local step = distance * panRate * speed * dt / math.max(1, math.sqrt(x * x + y * y))
    local z = targetZ + (focusZ - targetZ) * math.exp(-heightRate * dt)
    if math.abs(targetZ - z) < 0.01 then z = targetZ end
    local zoom = requestedDistance
    if keepZoom then
        zoom = smoothZoom(map, wheel, sensitivity, dt)
    elseif wheel ~= 0 then
        local notch = zoomStep + math.max(0, distance - 40) * 0.2
        zoom = distance - wheel * notch * sensitivity
    end
    local cx, cy = homeAnchorX or aimX, homeAnchorY or aimY
    if x ~= 0 or y ~= 0 then
        zoomPoint, zoomRay = nil, nil
        cx = cx + (headingX * x - headingY * y) * step
        cy = cy + (headingY * x + headingX * y) * step
    end
    applyView(map, cx, cy, z, zoom, nil, nil, dt)
    if zoomPoint and not zoomTarget and focusZ == targetZ then
        zoomPoint, zoomRay = nil, nil
    end
end

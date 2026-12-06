-- 초점 거리 26m에서 초당 36m. 맵에 배치한 카메라의 방향과 렌즈를 따른다.
local openingDistance = 26
local panRate, zoomStep, minDistance = 36 / openingDistance, 2.5, 12
local keepZoom
local zoomTarget, zoomPoint, zoomRay
local zoomRate = 22 -- 약 0.18초에 남은 거리의 98%를 이동한다.
-- 초점은 지형 높이와 무관한 고정 평면(본진 지면 높이)에 둔다. 언덕이나 맵 끝 지형 때문에
-- 카메라가 오르내려 확대·축소된 것처럼 보이지 않게 한다.
local planeZ
-- 렌더러의 단정도 역투영 오차(먼 평면 10km)를 경계 안쪽으로 흡수한다.
local boundaryMargin = 0.1
local focusX, focusY, focusZ, distance = 0, 0, nil, openingDistance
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
    local z = planeZ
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

-- 휠을 돌린 지면이 같은 픽셀에 남도록 초점을 옮긴 뒤 지도 경계 안으로 제한한다.
local function wheelFocus(map, fit, x, y, z, d)
    if zoomPoint then
        local t = (zoomPoint.z - (z - forward.z * d)) / zoomRay.z
        x = clamp(zoomPoint.x - zoomRay.x * t + forward.x * d, map.min.x, map.max.x)
        y = clamp(zoomPoint.y - zoomRay.y * t + forward.y * d, map.min.y, map.max.y)
    end
    return constrainedFocus(map, fit, x, y, z, d)
end

-- 카메라 거리(확대·축소)는 휠로만 바뀐다. 이동·지형·맵 끝·대상 선택은 거리를 건드리지 않고
-- 초점만 지도 경계 안으로 제한한다.
local function applyView(map, x, y, z, zoom, force)
    local previousFit = projection
    local fit = updateProjection(map, z)
    if not fit then return end
    x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
    if keepZoom and not force and fit == previousFit and x == aimX and y == aimY
        and z == focusZ and zoom == requestedDistance then return end
    aimX, aimY = x, y
    local limit = keepZoom and openingDistance or (map.maxDistance or 40)
    local maxZoom = math.min(limit, (fit.maxHeight - (z - map.floorZ)) / -forward.z)
    requestedDistance = clamp(zoom, minDistance, limit)
    local nextDistance = math.min(requestedDistance, maxZoom)
    if keepZoom then
        nextDistance = math.min(nextDistance, openingLimit(map, fit))
    else
        requestedDistance = nextDistance
    end
    x, y = wheelFocus(map, fit, x, y, z, nextDistance)
    if zoomPoint then aimX, aimY = x, y end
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
    -- 위치만 옮기고 배율은 그대로 둔다. 확대·축소는 휠로만 한다.
    local function center(x, y)
        grabX, grabY = nil, nil
        stopZoom()
        local map = World.BattlefieldMap
        if not map then return end
        x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
        planeZ = planeZ or map.heightAt(x, y)
        aimX, aimY = x, y
        applyView(map, x, y, planeZ, requestedDistance, true)
    end
    World.CenterBattlefieldCamera = function(x, y)
        homeAnchorX, homeAnchorY = nil, nil
        -- 미니맵에서 본진 바로 주변을 짚으면 본진에 있는 것으로 본다.
        if not keepZoom and home and (x - home.x)^2 + (y - home.y)^2 <= minDistance^2 then
            homeAnchorX, homeAnchorY = x, y
        end
        center(x, y)
    end
    World.FocusBattlefieldTarget = function(x, y)
        homeAnchorX, homeAnchorY = nil, nil
        if not keepZoom and home and x == home.x and y == home.y then homeAnchorX, homeAnchorY = x, y end
        center(x, y)
    end
    World.FocusBattlefieldBase = function(actor)
        if not home or home.id ~= actor.UUID then
            home = readHome(actor)
            local map = World.BattlefieldMap
            if map then planeZ = map.heightAt(home.x, home.y) end
        end
        homeAnchorX, homeAnchorY = home.x, home.y
        center(home.x, home.y)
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
    local z = planeZ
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
    applyView(map, cx, cy, z, zoom)
    if zoomPoint and not zoomTarget then
        zoomPoint, zoomRay = nil, nil
    end
end

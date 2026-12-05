-- 초점 거리 26m에서 초당 28m. 맵에 배치한 카메라의 방향과 렌즈를 따른다.
local panRate, minDistance = 28 / 26, 12
-- 렌더러의 단정도 역투영 오차(먼 평면 10km)를 경계 안쪽으로 흡수한다.
local boundaryMargin = 0.1
local focusX, focusY, focusZ, targetZ, distance = 0, 0, nil, nil, 26
local aimX, aimY, requestedDistance = 0, 0, distance
local lens, rotation, forward, right, up, headingX, headingY
local preferredFocal, appliedFocal, projection
local grabX, grabY
local home, homeAnchorX, homeAnchorY
-- 커서 중심 줌: 휠 한 칸마다 목표 거리를 비율로 줄이고 늘린다(가까울수록 잘게, 멀수록 크게).
-- 실제 거리는 목표를 지수 감쇠로 따라가며, 매 프레임 커서가 가리키는 지면점을 화면에 고정한다.
local zoomRate, zoomRatio = 12, 0.88
local zoomGoal

local function clamp(value, low, high)
    return math.max(low, math.min(value, high))
end

local function axis(positive, negative)
    return (Input.IsDown(positive) and 1 or 0) - (Input.IsDown(negative) and 1 or 0)
end

local function edgeAxis(pixel, size, band)
    if pixel < band then
        return -clamp((band - pixel) / band, 0, 1)
    elseif pixel >= size - band then
        return clamp((pixel - size + band + 1) / band, 0, 1)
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

local function applyView(map, x, y, z, zoom, frameTarget)
    local fit = updateProjection(map, z)
    if not fit then return end
    x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
    if not targetZ or aimX ~= x or aimY ~= y then targetZ = map.heightAt(x, y) end
    aimX, aimY = x, y
    local maxZoom = (fit.maxHeight - (z - map.floorZ)) / -forward.z
    -- 좁은 전장의 모서리는 일반 줌 하한에서도 본진이 화면 끝에 걸릴 수 있다.
    local closest = homeAnchorX and 8 or math.min(minDistance, distance)
    maxZoom = math.min(map.maxDistance or 40, maxZoom)
    local nextDistance = clamp(zoom, closest, maxZoom)
    requestedDistance = nextDistance
    -- 일반 이동·줌은 맵 끝에서 멈추기만 하고 거리를 건드리지 않는다.
    -- 대상·본진을 화면에 담아야 할 때만 거리를 당긴다.
    if frameTarget or homeAnchorX then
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
    x, y = constrainedFocus(map, fit, x, y, z, nextDistance)
    if not frameTarget and not homeAnchorX and (aimX ~= x or aimY ~= y) then
        -- 목표점이 경계 밖으로 쌓이지 않게 실제 화면 중심으로 되돌린다.
        -- 그래야 끝에서 계속 밀어도 더 나가지 않고, 반대로 누르면 즉시 돌아온다.
        aimX, aimY = x, y
        targetZ = map.heightAt(x, y)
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

local function groundUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin or direction.z >= 0 then return end
    local t = (focusZ - origin.z) / direction.z
    return origin.x + direction.x * t, origin.y + direction.y * t
end

-- 초점 (x, y, focusZ)·거리 distance인 카메라에서 커서가 가리키는 지면점 P를 구하고,
-- 눈을 P를 지나는 같은 광선 위로 옮겨 거리 nextDistance·초점 높이 z가 되도록 한 초점 XY를 돌려준다.
-- 카메라는 회전하지 않으므로 커서 광선의 방향은 위치와 무관하게 그대로 쓸 수 있다.
local function zoomToCursor(x, y, z, nextDistance)
    local _, ray = Input.GetPointerRay()
    if not ray or ray.z >= -0.0001 then return x, y end
    local eyeX, eyeY = x - forward.x * distance, y - forward.y * distance
    local height = -forward.z * distance
    local t = -height / ray.z
    local px, py = eyeX + ray.x * t, eyeY + ray.y * t
    local k = (z - forward.z * nextDistance - focusZ) / height
    return px + (eyeX - px) * k + forward.x * nextDistance, py + (eyeY - py) * k + forward.y * nextDistance
end

function BeginPlay()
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
        zoomGoal = nil
        local map = World.BattlefieldMap
        if not map then return end
        x, y = clamp(x, map.min.x, map.max.x), clamp(y, map.min.y, map.max.y)
        targetZ, aimX, aimY = map.heightAt(x, y), x, y
        applyView(map, x, y, targetZ, zoom or requestedDistance, frameTarget)
    end
    World.CenterBattlefieldCamera = function(x, y, zoom)
        homeAnchorX, homeAnchorY = nil, nil
        -- 미니맵에서 본진 바로 주변을 짚으면 현재 배율에서 성이 잘리는 경우만 당긴다.
        if not zoom and home and (x - home.x)^2 + (y - home.y)^2 <= minDistance^2 then
            homeAnchorX, homeAnchorY = x, y
        end
        center(x, y, zoom)
    end
    World.FocusBattlefieldTarget = function(x, y)
        homeAnchorX, homeAnchorY = nil, nil
        if home and x == home.x and y == home.y then homeAnchorX, homeAnchorY = x, y end
        center(x, y, distance, true)
    end
    World.FocusBattlefieldBase = function(actor)
        if not home or home.id ~= actor.UUID then home = readHome(actor) end
        homeAnchorX, homeAnchorY = home.x, home.y
        center(home.x, home.y, 26, true)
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

function Tick(dt)
    local map = World.BattlefieldMap
    if not map or not focusZ then return end
    if not Input.IsWorldInputActive() or (World.BattlefieldHUD and World.BattlefieldHUD.isLocked()) then
        grabX, grabY = nil, nil
        zoomGoal = nil
        applyView(map, aimX, aimY, focusZ, requestedDistance)
        return
    end

    if Input.IsDown(Key.MouseMiddle) then
        zoomGoal = nil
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
            local band = math.max(1, math.min(width / 1280, height / 720) * 24)
            edgeX, edgeY = edgeAxis(px, width, band), edgeAxis(py, height, band)
        else
            edgeX, edgeY = Input.GetOutsideViewportDirection()
        end
        x, y = clamp(x - edgeY, -1, 1), clamp(y + edgeX, -1, 1)
    end

    local wheel = Input.GetMouseWheel()
    local pointerOrigin = Input.GetPointerRay()
    if x ~= 0 or y ~= 0 then
        homeAnchorX, homeAnchorY = nil, nil
    elseif wheel < 0 and not pointerOrigin and home and not homeAnchorX and projection
        and (focusX - home.x)^2 + (focusY - home.y)^2 <= distance^2
        and homeFits(projection, focusX, focusY, focusZ, distance) then
        -- 커서가 화면 밖이라 화면 중심으로 축소할 때만 본진을 붙잡는다.
        homeAnchorX, homeAnchorY = focusX, focusY
    end
    local speed = hud and hud:GetProperty("CameraSpeed") or 1
    local sensitivity = hud and hud:GetProperty("ZoomSpeed") or 1
    local step = distance * panRate * speed * dt / math.max(1, math.sqrt(x * x + y * y))
    local panX, panY = (headingX * x - headingY * y) * step, (headingY * x + headingX * y) * step
    local z = focusZ + (targetZ - focusZ) * math.min(1, dt * 6)
    if math.abs(targetZ - z) < 0.01 then z = targetZ end

    if wheel ~= 0 then
        -- 커서 중심 줌은 화면 중심 고정(본진 고정)과 함께 쓸 수 없다.
        if pointerOrigin then homeAnchorX, homeAnchorY = nil, nil end
        -- 목표를 실제로 갈 수 있는 범위로 미리 묶어야 한계에서 커서 점이 미끄러지지 않는다.
        local closest = homeAnchorX and 8 or math.min(minDistance, distance)
        local farthest = map.maxDistance or 40
        if projection then
            farthest = math.min(farthest, (projection.maxHeight - (focusZ - map.floorZ)) / -forward.z)
        end
        zoomGoal = clamp((zoomGoal or distance) * zoomRatio ^ (wheel * sensitivity), closest, math.max(closest, farthest))
    end

    if not zoomGoal then
        applyView(map, (homeAnchorX or aimX) + panX, (homeAnchorY or aimY) + panY, z, requestedDistance)
        return
    end

    -- 프레임 시간과 무관하게 같은 곡선으로 목표 거리에 다가간다(약 0.25초에 95%).
    local zoom = distance + (zoomGoal - distance) * (1 - math.exp(-zoomRate * dt))
    if math.abs(zoomGoal - zoom) < 0.005 then zoom = zoomGoal end
    if homeAnchorX then
        applyView(map, homeAnchorX + panX, homeAnchorY + panY, z, zoom)
    else
        local fx, fy = zoomToCursor(focusX + panX, focusY + panY, z, zoom)
        applyView(map, fx, fy, z, zoom)
    end
    -- 경계·화면 제약에 막혀 요청 거리와 달라지면 남은 줌을 버린다.
    if distance ~= zoom or zoom == zoomGoal then zoomGoal = nil end
end

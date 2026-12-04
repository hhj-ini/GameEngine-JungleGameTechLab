-- 전장 설정의 초점 영역을 따라 움직인다. 좌표 단위는 미터다.
local pitch = -50
local focusX, focusY, distance = 0, 0, 26
local moveSpeed, zoomStep = 14, 2.5
local edgeWidth = 32
local grabX, grabY

local function clamp(value, low, high)
    return math.max(low, math.min(value, high))
end

local function axis(positive, negative)
    return (Input.IsDown(positive) and 1 or 0) - (Input.IsDown(negative) and 1 or 0)
end

local function edgeAxis(pixel, size)
    local band = math.min(edgeWidth, size * 0.25)
    if pixel < band then
        return -1
    elseif pixel >= size - band then
        return 1
    end
    return 0
end

local function updateCamera()
    local angle = math.rad(pitch)
    local pose = Actor:GetActorTransform()
    pose:SetRotator(Rotator.new(pitch, 0, 0))
    pose.Location = Vector.new(focusX - math.cos(angle) * distance, focusY, World.BattlefieldMap.height - math.sin(angle) * distance)
    Actor:SetActorTransform(pose)
end

local function groundUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin or direction.z >= 0 then
        return
    end

    -- 유닛 위에서 시작해도 같은 바닥 높이에서 전장을 잡는다.
    local t = (World.BattlefieldMap.height - origin.z) / direction.z
    return origin.x + direction.x * t, origin.y + direction.y * t
end

function BeginPlay()
    World.GetBattlefieldView = function()
        return {x = focusX, y = focusY, distance = distance}
    end
    World.CenterBattlefieldCamera = function(x, y, zoom)
        grabX, grabY = nil, nil
        local map = World.BattlefieldMap
        if not map then
            return
        end
        focusX = clamp(x, map.min.x, map.max.x)
        focusY = clamp(y, map.min.y, map.max.y)
        distance = zoom or distance
        updateCamera()
    end
    local map = World.BattlefieldMap
    if map then
        World.CenterBattlefieldCamera((map.min.x + map.max.x) / 2, (map.min.y + map.max.y) / 2)
    end
end

function EndPlay()
    World.GetBattlefieldView = nil
    World.CenterBattlefieldCamera = nil
end

function Tick(dt)
    local map = World.BattlefieldMap
    if not map or (World.BattlefieldHUD and World.BattlefieldHUD.isLocked()) then
        grabX, grabY = nil, nil
        return
    end

    if Input.IsDown(Key.MouseMiddle) then
        local x, y = groundUnderPointer()
        if not x then
            grabX, grabY = nil, nil
        elseif Input.WasPressed(Key.MouseMiddle) and not Input.IsDown(Key.MouseLeft) then
            grabX, grabY = x, y
        elseif grabX then
            focusX = clamp(focusX + grabX - x, map.min.x, map.max.x)
            focusY = clamp(focusY + grabY - y, map.min.y, map.max.y)
            updateCamera()
        end
        return
    end
    grabX, grabY = nil, nil

    local x, y = axis(Key.Up, Key.Down), axis(Key.Right, Key.Left)
    local dragging = Input.IsDown(Key.MouseLeft) or Input.WasReleased(Key.MouseLeft)
        or Input.WasReleased(Key.MouseMiddle)
    if not dragging then
        local px, py = Input.GetPointerPosition()
        local edgeX, edgeY = 0, 0
        if px then
            local width, height = Input.GetViewportSize()
            edgeX, edgeY = edgeAxis(px, width), edgeAxis(py, height)
        elseif Input.GetOutsideViewportDirection then
            edgeX, edgeY = Input.GetOutsideViewportDirection()
        end
        x = clamp(x - edgeY, -1, 1)
        y = clamp(y + edgeX, -1, 1)
    end

    local wheel = Input.GetMouseWheel()

    if x == 0 and y == 0 and wheel == 0 then
        return
    end

    local length = math.max(1, math.sqrt(x * x + y * y))
    focusX = clamp(focusX + x / length * moveSpeed * dt, map.min.x, map.max.x)
    focusY = clamp(focusY + y / length * moveSpeed * dt, map.min.y, map.max.y)
    distance = clamp(distance - wheel * zoomStep, 12, 40)
    updateCamera()
end

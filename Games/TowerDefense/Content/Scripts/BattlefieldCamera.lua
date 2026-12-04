-- 전장 설정의 초점 영역을 따라 움직인다. 좌표 단위는 미터다.
-- 내려다보는 각(Pitch)과 방향(Yaw)은 맵에 놓은 카메라의 회전값을 따른다.
local pitch, yaw = -50, 0
local forwardX, forwardY = 1, 0
local focusX, focusY, distance = 0, 0, 26
-- 초점 거리 26m에서 초당 28m. 줌을 바꿔도 화면을 가로지르는 시간은 비슷하게 유지한다.
local panRate, zoomStep = 28 / 26, 2.5
local minDistance, maxDistance = 12, 40
local farZoomRate = 0.2
local followRate = 6
local focusZ, targetZ
local grabX, grabY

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

local function readPlacedView()
    local rotation = Actor:GetActorTransform():GetRotator()
    -- 수평이거나 위를 보는 값은 지면을 비출 수 없으므로 기본 각을 쓴다.
    if rotation.Pitch < -1 then
        pitch = math.max(rotation.Pitch, -89)
    end
    yaw = rotation.Yaw
    forwardX, forwardY = math.cos(math.rad(yaw)), math.sin(math.rad(yaw))
end

local function updateCamera()
    local angle = math.rad(pitch)
    local back = math.cos(angle) * distance
    local pose = Actor:GetActorTransform()
    pose:SetRotator(Rotator.new(pitch, yaw, 0))
    pose.Location = Vector.new(focusX - forwardX * back, focusY - forwardY * back, focusZ - math.sin(angle) * distance)
    Actor:SetActorTransform(pose)
end

local function setFocus(x, y)
    local map = World.BattlefieldMap
    focusX = clamp(x, map.min.x, map.max.x)
    focusY = clamp(y, map.min.y, map.max.y)
    targetZ = map.heightAt(focusX, focusY)
end

-- 지형 높이가 바뀌는 곳(절벽, 경사로)에서 화면이 튀지 않게 천천히 따라간다.
local function followHeight(dt)
    if focusZ == targetZ then
        return
    end
    focusZ = focusZ + (targetZ - focusZ) * math.min(1, dt * followRate)
    if math.abs(targetZ - focusZ) < 0.01 then
        focusZ = targetZ
    end
    updateCamera()
end

local function groundUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin or direction.z >= 0 then
        return
    end

    -- 유닛 위에서 시작해도 같은 바닥 높이에서 전장을 잡는다.
    local t = (focusZ - origin.z) / direction.z
    return origin.x + direction.x * t, origin.y + direction.y * t
end

function BeginPlay()
    readPlacedView()
    World.GetBattlefieldView = function()
        return {x = focusX, y = focusY, distance = distance}
    end
    World.CenterBattlefieldCamera = function(x, y, zoom)
        grabX, grabY = nil, nil
        if not World.BattlefieldMap then
            return
        end
        setFocus(x, y)
        focusZ = targetZ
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
        local x, y
        if focusZ then
            x, y = groundUnderPointer()
        end
        if not x then
            grabX, grabY = nil, nil
        elseif Input.WasPressed(Key.MouseMiddle) and not Input.IsDown(Key.MouseLeft) then
            grabX, grabY = x, y
        elseif grabX then
            -- 잡고 끄는 동안에는 높이를 고정해야 잡은 지점이 흔들리지 않는다.
            setFocus(focusX + grabX - x, focusY + grabY - y)
            updateCamera()
        end
        return
    end
    grabX, grabY = nil, nil
    if not focusZ then
        return
    end
    followHeight(dt)

    local x, y = axis(Key.Up, Key.Down), axis(Key.Right, Key.Left)
    local dragging = Input.IsDown(Key.MouseLeft) or Input.WasReleased(Key.MouseLeft)
        or Input.WasReleased(Key.MouseMiddle)
    if not dragging then
        local px, py = Input.GetPointerPosition()
        local edgeX, edgeY = 0, 0
        if px then
            local width, height = Input.GetViewportSize()
            local band = math.max(1, math.min(width / 1280, height / 720) * 24)
            edgeX, edgeY = edgeAxis(px, width, band), edgeAxis(py, height, band)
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

    -- x는 화면 위쪽, y는 화면 오른쪽 입력이다. 카메라 방향만큼 돌려 월드 이동으로 바꾼다.
    local step = distance * panRate * dt / math.max(1, math.sqrt(x * x + y * y))
    setFocus(focusX + (forwardX * x - forwardY * y) * step, focusY + (forwardY * x + forwardX * y) * step)
    -- 멀리 뺀 상태에서는 휠 한 칸의 이동량을 키운다. 40m까지는 항상 zoomStep이다.
    local notch = zoomStep + math.max(0, distance - 40) * farZoomRate
    distance = clamp(distance - wheel * notch, minDistance, map.maxDistance or maxDistance)
    updateCamera()
end

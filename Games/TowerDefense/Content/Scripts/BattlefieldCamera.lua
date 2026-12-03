-- 평지 시험 전장의 탑뷰 조작. 좌표 단위는 미터다.
local pitch = -50
local focusX, focusY, distance = 0, 0, 26
local moveSpeed, zoomStep = 14, 2.5
local edgeWidth = 20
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
    pose.Location = Vector.new(focusX - math.cos(angle) * distance, focusY, -math.sin(angle) * distance)
    Actor:SetActorTransform(pose)
end

local function groundUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin or direction.z >= 0 then
        return
    end

    -- 유닛 위에서 시작해도 같은 바닥 높이에서 전장을 잡는다.
    local t = -origin.z / direction.z
    return origin.x + direction.x * t, origin.y + direction.y * t
end

function BeginPlay()
    World.CenterBattlefieldCamera = function(x, y)
        grabX, grabY = nil, nil
        focusX = clamp(x, -18, 18)
        focusY = clamp(y, -22, 22)
        updateCamera()
    end
    updateCamera()
    print("[Battlefield] top-view camera ready")
end

function EndPlay()
    World.CenterBattlefieldCamera = nil
end

function Tick(dt)
    if World.BattlefieldHUD and World.BattlefieldHUD.isLocked() then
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
            focusX = clamp(focusX + grabX - x, -18, 18)
            focusY = clamp(focusY + grabY - y, -22, 22)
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
        if px then
            local width, height = Input.GetViewportSize()
            x = clamp(x - edgeAxis(py, height), -1, 1)
            y = clamp(y + edgeAxis(px, width), -1, 1)
        end
    end

    local wheel = Input.GetMouseWheel()

    if x == 0 and y == 0 and wheel == 0 then
        return
    end

    local length = math.max(1, math.sqrt(x * x + y * y))
    focusX = clamp(focusX + x / length * moveSpeed * dt, -18, 18)
    focusY = clamp(focusY + y / length * moveSpeed * dt, -22, 22)
    distance = clamp(distance - wheel * zoomStep, 12, 40)
    updateCamera()
end

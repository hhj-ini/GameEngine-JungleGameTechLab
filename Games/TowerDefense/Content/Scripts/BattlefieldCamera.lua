-- 평지 시험 전장의 탑뷰 조작. 좌표 단위는 미터다.
local pitch = -60
local focusX, focusY, distance = 0, 0, 26
local moveSpeed, zoomStep = 14, 2.5
local marker, clicks

local function clamp(value, low, high)
    return math.max(low, math.min(value, high))
end

local function axis(positive, negative)
    return (Input.IsDown(positive) and 1 or 0) - (Input.IsDown(negative) and 1 or 0)
end

local function updateCamera()
    local angle = math.rad(pitch)
    local pose = Actor:GetActorTransform()
    pose:SetRotator(Rotator.new(pitch, 0, 0))
    pose.Location = Vector.new(focusX - math.cos(angle) * distance, focusY, -math.sin(angle) * distance)
    Actor:SetActorTransform(pose)
end

function BeginPlay()
    marker = World.FindActor("Move Marker")
    clicks = 0
    updateCamera()
    print("[Battlefield] top-view camera ready")
end

function Tick(dt)
    if Input.WasPressed(Key.MouseRight) and marker then
        local origin, direction = Input.GetPointerRay()

        if origin and direction.z < -0.0001 then
            local t = -origin.z / direction.z
            local point = origin + direction * t

            if t >= 0 and math.abs(point.x) <= 80 and math.abs(point.y) <= 80 then
                marker:SetActorLocation(point)
                marker:SetVisible(true)
                clicks = clicks + 1
                print(string.format("[Battlefield] ground %d (%.3f, %.3f)", clicks, point.x, point.y))
            end
        end
    end

    local x, y = axis(Key.W, Key.S), axis(Key.D, Key.A)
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

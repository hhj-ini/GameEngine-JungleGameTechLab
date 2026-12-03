-- 5픽셀 이내의 손떨림은 클릭으로 처리한다.
local dragThreshold = 5
local startX, startY, pressedTarget
local dragging = false
local selected = {}
local ground, moveMarker

function BeginPlay()
    ground = World.FindActor("Training Field")
    moveMarker = World.FindActor("Move Marker")
end

local function moveSelection()
    if not next(selected) or not ground or not ground:IsValid() then
        return
    end

    local origin, direction = Input.GetPointerRay()
    local hit = World.Raycast(origin, direction)
    local target = hit.Actor
    if not target or target.UUID ~= ground.UUID then
        return
    end

    local issued = false
    local destination = hit.Position
    for id, component in pairs(selected) do
        if not component:IsValid() then
            selected[id] = nil
        elseif component:SetVectorProperty("MoveDestination", destination) then
            issued = true
        end
    end

    if issued and moveMarker and moveMarker:IsValid() then
        moveMarker:SetActorLocation(destination)
        moveMarker:SetVisible(true)
    end
end

local function replaceSelection(candidates)
    local nextSelection = {}
    for _, component in ipairs(candidates) do
        if component:IsValid() and component:SetBoolProperty("Selected", true) then
            nextSelection[component.Owner.UUID] = component
        end
    end

    for id, component in pairs(selected) do
        if not nextSelection[id] and component:IsValid() then
            component:SetBoolProperty("Selected", false)
        end
    end
    selected = nextSelection
end

local function showBox(x, y, width, height)
    local hud = World.GetHUD()
    if hud then
        hud:SetVector4Property("SelectionRect", x, y, width, height)
    end
end

local function endGesture()
    if dragging then
        showBox(0, 0, 0, 0)
    end
    startX, startY, pressedTarget = nil, nil, nil
    dragging = false
end

function Tick()
    local x, y = Input.GetPointerPosition()
    if not x then
        -- HUD 위, 뷰포트 밖, 포커스 해제는 진행 중인 선택을 취소한다.
        endGesture()
        return
    end

    if Input.WasPressed(Key.MouseLeft) then
        startX, startY = x, y
        local origin, direction = Input.GetPointerRay()
        local target = World.Raycast(origin, direction).Actor
        pressedTarget = target and target:GetComponentByClass("UCommandableComponent")
    end

    if not startX then
        if Input.WasPressed(Key.MouseRight) then
            moveSelection()
        end
        return
    end

    local dx, dy = x - startX, y - startY
    dragging = dragging or dx * dx + dy * dy > dragThreshold * dragThreshold
    local left, top = math.min(startX, x), math.min(startY, y)
    local right, bottom = math.max(startX, x), math.max(startY, y)

    if Input.WasReleased(Key.MouseLeft) then
        if dragging then
            replaceSelection(World.FindComponentsInScreenRect("UCommandableComponent", left, top, right, bottom))
        else
            replaceSelection({pressedTarget})
        end
        endGesture()
    elseif not Input.IsDown(Key.MouseLeft) then
        endGesture()
    elseif dragging then
        showBox(left, top, math.max(1, right - left), math.max(1, bottom - top))
    end
end

function EndPlay()
    endGesture()
    replaceSelection({})
end

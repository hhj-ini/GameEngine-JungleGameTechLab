-- 5픽셀 이내의 손떨림은 클릭으로 처리한다.
local dragThreshold = 5
local startX, startY, pressedTarget
local dragging = false
local selected = {}
local ground, moveMarker
local markerDuration = 0.30
local markerRemaining = 0

function BeginPlay()
    ground = World.FindActor("Training Field")
    moveMarker = World.FindActor("Move Marker")
end

local function updateMoveMarker(dt)
    if markerRemaining <= 0 then
        return
    end

    if not moveMarker:IsValid() then
        markerRemaining = 0
        return
    end

    markerRemaining = math.max(0, markerRemaining - dt)
    if markerRemaining == 0 then
        moveMarker:SetVisible(false)
        return
    end

    local fraction = markerRemaining / markerDuration
    local scale = 0.35 + 0.65 * fraction
    local pose = moveMarker:GetActorTransform()
    pose.Scale = Vector.new(scale, scale, 1)
    moveMarker:SetActorTransform(pose)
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
        local pose = moveMarker:GetActorTransform()
        pose.Location = destination
        pose.Scale = Vector.new(1, 1, 1)
        moveMarker:SetActorTransform(pose)
        moveMarker:SetVisible(true)
        markerRemaining = markerDuration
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

function Tick(dt)
    updateMoveMarker(dt)

    local x, y = Input.GetPointerPosition()
    if not x then
        -- 포커스를 잃는 등 월드 입력이 끊기면 진행 중인 선택을 취소한다.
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
    if moveMarker and moveMarker:IsValid() then
        moveMarker:SetVisible(false)
    end
end

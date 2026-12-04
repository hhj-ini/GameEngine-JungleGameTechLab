local moveMarker, attackMarker
local markerDuration = 0.30
local markerRemaining = 0
local focusByUnit = {}
local visibleMarkers, freeMarkers = {}, {}
local hoverMarker, hoverTargetID
local cursorKind, cursorX, cursorY, hintTargetID

local function isLivingEnemy(health)
    return health and health:IsValid() and health:GetProperty("LivingEnemy")
end

local function showMoveMarker(position)
    if moveMarker and moveMarker:IsValid() then
        local pose = moveMarker:GetActorTransform()
        pose.Location = position
        pose.Scale = Vector.new(1, 1, 1)
        moveMarker:SetActorTransform(pose)
        moveMarker:SetVisible(true)
        markerRemaining = markerDuration
    end
end

local function footprintSize(target)
    local bounds = target:GetComponentByName("Selection Bounds")
        or target:GetComponentByClass("UPrimitiveComponent")
    if bounds then
        local low, high = bounds:GetWorldBounds()
        if low then
            return high.x - low.x, high.y - low.y
        end
    end
    return 0, 0
end

local function updateFocusMarkers(selected)
    local wanted = {}
    for id, order in pairs(focusByUnit) do
        if not order.command:IsValid() or not order.health:IsValid() or order.health:GetProperty("HP") <= 0
            or not order.target:IsValid() or not isLivingEnemy(order.targetHealth) then
            focusByUnit[id] = nil
        elseif selected[id] then
            wanted[order.target.UUID] = order.target
        end
    end

    -- 먼저 사라진 표식을 회수하면 부대를 바꿔 호출할 때 같은 메시를 재사용할 수 있다.
    for id, marker in pairs(visibleMarkers) do
        if not wanted[id] then
            marker:SetVisible(false)
            table.insert(freeMarkers, marker)
            visibleMarkers[id] = nil
        end
    end
    for id, target in pairs(wanted) do
        local marker = visibleMarkers[id]
        if marker then
            marker:SetActorLocation(target:GetActorLocation())
        else
            local width, depth = footprintSize(target)
            local scale = math.max(1.5, width, depth)
            local pose = Transform.new()
            pose.Location = target:GetActorLocation()
            pose.Scale = Vector.new(scale, scale, 1)
            marker = table.remove(freeMarkers)
            if marker then
                marker:SetActorTransform(pose)
                marker:SetVisible(true)
            else
                marker = World.SpawnMarkerMesh("Focus Marker", "Meshes/FocusTarget.masset", "Materials/AttackRed.masset", pose)
            end
            visibleMarkers[id] = marker
        end
    end
end

local function updateHoverMarker()
    local controller = World.GetPlayerController()
    local target
    if controller and controller:GetProperty("AttackTargeting")
        and not Input.IsDown(Key.MouseLeft) and not Input.IsDown(Key.MouseRight) and not Input.IsDown(Key.MouseMiddle)
        and not Input.WasPressed(Key.S) and not (World.BattlefieldHUD and World.BattlefieldHUD.isLocked()) then
        local origin, direction = Input.GetPointerRay()
        if origin then
            target = World.Raycast(origin, direction).Actor
        end
    end

    local health = target and target:GetComponentByClass("UHealthComponent")
    if not isLivingEnemy(health) then
        if hoverTargetID and hoverMarker and hoverMarker:IsValid() then
            hoverMarker:SetVisible(false)
        end
        hoverTargetID = nil
        return
    end

    if hoverMarker and hoverMarker:IsValid() and hoverTargetID == target.UUID then
        hoverMarker:SetActorLocation(target:GetActorLocation())
        return
    end

    -- 사각 본진의 모서리까지 드러나도록 원본 링 지름(2.36m)을 피킹 박스의 대각선에 맞춘다.
    local width, depth = footprintSize(target)
    local scale = math.max(1.5, math.sqrt(width * width + depth * depth)) * 1.12 / 2.36
    local pose = Transform.new()
    pose.Location = target:GetActorLocation()
    pose.Scale = Vector.new(scale, scale, 1)
    if hoverMarker and hoverMarker:IsValid() then
        hoverMarker:SetActorTransform(pose)
        hoverMarker:SetVisible(true)
    else
        hoverMarker = World.SpawnMarkerMesh("Attack Hover", "Meshes/SelectionRing.masset", "Materials/AttackRed.masset", pose)
    end
    hoverTargetID = hoverMarker and target.UUID
end

local function pickOrderTarget()
    local origin, direction = Input.GetPointerRay()
    if not origin then
        return
    end
    local hit = World.Raycast(origin, direction)
    local target = hit.Actor
    if not target then
        return
    end

    local health = target:GetComponentByClass("UHealthComponent")
    if isLivingEnemy(health) then
        return "Attack", target, health
    end
    local ground = World.BattlefieldMap and World.BattlefieldMap.ground
    if ground and ground:IsValid() and target.UUID == ground.UUID then
        return "Move", hit.Position
    end
    return nil, target
end

local function reportOrder(action, count, target)
    if World.BattlefieldHUD then
        World.BattlefieldHUD.showOrderResult(action, count, target)
    end
end

local function issuePointerOrder(selected, attackMove, kind, target, health)
    local destinationProperty = attackMove and "AttackMoveDestination" or "MoveDestination"
    local issued = 0
    for id, unit in pairs(selected) do
        if unit.command:IsValid() then
            if kind == "Attack" then
                if unit.command:SetActorProperty("AttackTarget", target) then
                    focusByUnit[id] = {command = unit.command, health = unit.health, target = target, targetHealth = health}
                    issued = issued + 1
                end
            elseif unit.command:SetVectorProperty(destinationProperty, target) then
                focusByUnit[id] = nil
                issued = issued + 1
            end
        end
    end

    local hud = World.BattlefieldHUD
    if hud then
        if kind == "Attack" then
            hud.traceOrder(selected, target, "집중 공격", issued)
        else
            hud.traceOrder(selected, "지면", attackMove and "공격 이동" or "이동", issued)
        end
    end
    if issued > 0 then
        if kind == "Attack" then
            if moveMarker and moveMarker:IsValid() then
                moveMarker:SetVisible(false)
            end
            markerRemaining = 0
            reportOrder("집중 공격", issued, target)
        else
            showMoveMarker(target)
            reportOrder(attackMove and "공격 이동 명령" or "이동 명령", issued)
        end
    end
end

local function handlePointer(selected)
    local kind, target, health = pickOrderTarget()
    if kind then
        if not next(selected) then
            return
        end
        if Input.WasPressed(Key.MouseRight) then
            issuePointerOrder(selected, false, kind, target, health)
        end
        if kind == "Attack" then
            return kind, target
        end
    elseif target then
        local selectable = target:GetComponentByClass("UCommandableComponent")
            or target:GetComponentByClass("UTDBuildingComponent")
        if selectable and selectable:GetProperty("Selectable") then
            return "Select", target
        end
    end
end

local function showCursor(kind, x, y, target)
    local hud = World.GetHUD()
    if not hud then
        return
    end
    local id = target and target.UUID
    if id ~= hintTargetID and hud:SetActorProperty("PointerHintTarget", target) then
        hintTargetID = id
    end
    if kind ~= "Attack" then
        x, y = nil, nil
    end
    if cursorKind == kind and cursorX == x and cursorY == y then
        return
    end

    local style = kind == "Attack" and 2 or 0
    if hud:SetVector4Property("OrderCursor", x or 0, y or 0, style, 0) then
        cursorKind, cursorX, cursorY = kind, x, y
    end
end

local function handleTargeting(selected, command)
    local controller = World.GetPlayerController()
    if not controller then
        return false
    end

    local targeting = controller:GetProperty("AttackTargeting")
    if not next(selected) then
        if targeting then
            controller:SetBoolProperty("AttackTargeting", false)
        end
        return false
    end

    if command == "Stop" or Input.WasPressed(Key.S) then
        controller:SetBoolProperty("AttackTargeting", false)
        local issued = 0
        for id, unit in pairs(selected) do
            if unit.command:IsValid() and unit.command:SetBoolProperty("StopRequested", true) then
                focusByUnit[id] = nil
                issued = issued + 1
            end
        end
        if World.BattlefieldHUD then
            World.BattlefieldHUD.traceOrder(selected, command == "Stop" and "정지 버튼" or "S 키", "정지", issued)
        end
        if issued > 0 then
            if moveMarker and moveMarker:IsValid() then
                moveMarker:SetVisible(false)
            end
            markerRemaining = 0
            reportOrder("정지 명령", issued)
        end
        return true
    end

    if command == "AttackMove" or Input.WasPressed(Key.A) then
        targeting = controller:SetBoolProperty("AttackTargeting", true)
        if command == "AttackMove" then
            return true
        end
    end
    if not targeting then
        return false
    end
    if Input.GetPointerPosition() then
        if Input.WasPressed(Key.MouseRight) then
            controller:SetBoolProperty("AttackTargeting", false)
        elseif Input.WasPressed(Key.MouseLeft) then
            local kind, target, health = pickOrderTarget()
            if kind then
                issuePointerOrder(selected, true, kind, target, health)
            end
            controller:SetBoolProperty("AttackTargeting", false)
        end
    end
    return true
end

function BeginPlay()
    moveMarker = World.FindActor("Move Marker")
    attackMarker = World.FindActor("Attack Marker")
    if attackMarker then
        table.insert(freeMarkers, attackMarker)
    end
    World.BattlefieldOrders = {
        handlePointer = handlePointer, showCursor = showCursor,
        handleTargeting = handleTargeting, updateFocusMarkers = updateFocusMarkers
    }
end

function Tick(dt)
    updateHoverMarker()
    if markerRemaining <= 0 or not moveMarker or not moveMarker:IsValid() then
        return
    end
    if World.BattlefieldHUD and World.BattlefieldHUD.isLocked() then
        markerRemaining = 0
    else
        markerRemaining = math.max(0, markerRemaining - dt)
    end
    if markerRemaining == 0 then
        moveMarker:SetVisible(false)
        return
    end

    local scale = 0.35 + 0.65 * markerRemaining / markerDuration
    local pose = moveMarker:GetActorTransform()
    pose.Scale = Vector.new(scale, scale, 1)
    moveMarker:SetActorTransform(pose)
end

function EndPlay()
    showCursor(nil)
    World.BattlefieldOrders = nil
    if hoverMarker and hoverMarker:IsValid() then
        World.DestroyActor(hoverMarker)
    end
    for _, marker in pairs(visibleMarkers) do
        table.insert(freeMarkers, marker)
    end
    for _, marker in ipairs(freeMarkers) do
        if marker:IsValid() then
            if attackMarker and marker.UUID == attackMarker.UUID then
                marker:SetVisible(false)
            else
                World.DestroyActor(marker)
            end
        end
    end
    if moveMarker and moveMarker:IsValid() then
        moveMarker:SetVisible(false)
    end
end

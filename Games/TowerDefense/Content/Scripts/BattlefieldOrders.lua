local moveMarker, attackMarker
local markerDuration = 0.30
local markerRemaining = 0
local attackTarget, targetHealth

local function clearAttackMarker()
    attackTarget, targetHealth = nil, nil
    if attackMarker and attackMarker:IsValid() then
        attackMarker:SetVisible(false)
    end
end

local function showMoveMarker(position)
    clearAttackMarker()
    if moveMarker and moveMarker:IsValid() then
        local pose = moveMarker:GetActorTransform()
        pose.Location = position
        pose.Scale = Vector.new(1, 1, 1)
        moveMarker:SetActorTransform(pose)
        moveMarker:SetVisible(true)
        markerRemaining = markerDuration
    end
end

local function showAttackMarker(target, health)
    if moveMarker and moveMarker:IsValid() then
        moveMarker:SetVisible(false)
    end
    markerRemaining = 0
    if not attackMarker or not attackMarker:IsValid() then
        return
    end

    attackTarget, targetHealth = target, health
    local scale = 1.5
    local bounds = target:GetComponentByName("Selection Bounds")
        or target:GetComponentByClass("UPrimitiveComponent")
    if bounds then
        local low, high = bounds:GetWorldBounds()
        if low then
            scale = math.max(scale, high.x - low.x, high.y - low.y)
        end
    end

    local pose = attackMarker:GetActorTransform()
    pose.Location = target:GetActorLocation()
    pose.Scale = Vector.new(scale, scale, 1)
    attackMarker:SetActorTransform(pose)
    attackMarker:SetVisible(true)
end

local function issuePointerOrder(selected, attackMove)
    if not next(selected) then
        return
    end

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
    local ground = World.BattlefieldMap and World.BattlefieldMap.ground
    local isGround = ground and ground:IsValid() and target.UUID == ground.UUID
    local destinationProperty = attackMove and "AttackMoveDestination" or "MoveDestination"
    local issued = false
    for _, unit in pairs(selected) do
        if unit.command:IsValid() then
            if health then
                if unit.command:SetActorProperty("AttackTarget", target) then
                    issued = true
                end
            elseif isGround and unit.command:SetVectorProperty(destinationProperty, hit.Position) then
                issued = true
            end
        end
    end

    if issued then
        if health then
            showAttackMarker(target, health)
        else
            showMoveMarker(hit.Position)
        end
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
        local issued = false
        for _, unit in pairs(selected) do
            if unit.command:IsValid() and unit.command:SetBoolProperty("StopRequested", true) then
                issued = true
            end
        end
        if issued then
            clearAttackMarker()
            if moveMarker and moveMarker:IsValid() then
                moveMarker:SetVisible(false)
            end
            markerRemaining = 0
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
            issuePointerOrder(selected, true)
            controller:SetBoolProperty("AttackTargeting", false)
        end
    end
    return true
end

function BeginPlay()
    moveMarker = World.FindActor("Move Marker")
    attackMarker = World.FindActor("Attack Marker")
    World.BattlefieldOrders = {issuePointerOrder = issuePointerOrder, handleTargeting = handleTargeting}
end

function Tick(dt)
    if attackTarget then
        if attackTarget:IsValid() and targetHealth:IsValid() and targetHealth:GetProperty("HP") > 0 and attackMarker:IsValid() then
            attackMarker:SetActorLocation(attackTarget:GetActorLocation())
        else
            clearAttackMarker()
        end
    end

    if markerRemaining <= 0 or not moveMarker:IsValid() then
        return
    end
    markerRemaining = math.max(0, markerRemaining - dt)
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
    World.BattlefieldOrders = nil
    clearAttackMarker()
    if moveMarker and moveMarker:IsValid() then
        moveMarker:SetVisible(false)
    end
end

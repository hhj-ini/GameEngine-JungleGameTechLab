local ground, moveMarker, attackMarker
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
    local body = target:GetComponentByClass("UPrimitiveComponent")
    if body then
        local low, high = body:GetWorldBounds()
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

local function issuePointerOrder(selected)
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
    local isGround = ground and ground:IsValid() and target.UUID == ground.UUID
    local issued = false
    for _, unit in pairs(selected) do
        if unit.command:IsValid() then
            if health then
                if unit.command:SetActorProperty("AttackTarget", target) then
                    issued = true
                end
            elseif isGround and unit.command:SetVectorProperty("MoveDestination", hit.Position) then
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

function BeginPlay()
    ground = World.FindActor("Training Field")
    moveMarker = World.FindActor("Move Marker")
    attackMarker = World.FindActor("Attack Marker")
    World.BattlefieldOrders = {issuePointerOrder = issuePointerOrder}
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

-- 5픽셀 이내의 손떨림은 클릭으로 처리한다.
local dragThreshold = 5
local startX, startY, pressedActor, pressedTarget
local dragging = false
local clickWindow = 0.35
local clickRemaining, lastClickID = 0, nil
local lastClickX, lastClickY
local selected = {}
local groupKeys = {
    Key.Digit0, Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4,
    Key.Digit5, Key.Digit6, Key.Digit7, Key.Digit8, Key.Digit9
}
local controlGroups = {}
local lastGroup, groupRemaining = nil, 0
local selectionChanged = false
local lastHP, lastMaxHP

local function applySelection(candidates, additive)
    if World.BattlefieldHUD then
        World.BattlefieldHUD.clearBuilding()
    end
    local nextSelection = additive and selected or {}
    for _, component in ipairs(candidates) do
        if component:IsValid() and component:SetBoolProperty("Selected", true) then
            local owner = component.Owner
            nextSelection[owner.UUID] = {
                command = component,
                health = owner:GetComponentByClass("UHealthComponent"),
                name = component:GetProperty("UnitName")
            }
        end
    end

    for id, unit in pairs(selected) do
        if not nextSelection[id] and unit.command:IsValid() then
            unit.command:SetBoolProperty("Selected", false)
        end
    end
    selected = nextSelection
    selectionChanged = true
end

local function handleGroupKeys(dt)
    groupRemaining = math.max(0, groupRemaining - dt)
    if startX or Input.IsDown(Key.MouseLeft) or Input.IsDown(Key.MouseMiddle) then
        groupRemaining = 0
        return
    end

    for slot, key in ipairs(groupKeys) do
        if Input.WasPressed(key) then
            clickRemaining = 0
            if Input.IsDown(Key.Control) then
                local members = {}
                for _, unit in pairs(selected) do
                    table.insert(members, unit.command)
                end
                controlGroups[slot] = members
                groupRemaining = 0
                return
            end

            local members = controlGroups[slot]
            if members and #members > 0 then
                applySelection(members)
                local living, x, y = {}, 0, 0
                for _, unit in pairs(selected) do
                    local pos = unit.command.Owner:GetActorLocation()
                    x, y = x + pos.x, y + pos.y
                    table.insert(living, unit.command)
                end
                controlGroups[slot] = living

                if slot == lastGroup and groupRemaining > 0 and #living > 0 then
                    World.CenterBattlefieldCamera(x / #living, y / #living)
                    groupRemaining = 0
                    return
                end
            end
            lastGroup, groupRemaining = slot, clickWindow
            return
        end
    end
end

local function selectClickedUnit(x, y)
    local id = pressedTarget and pressedTarget:IsValid() and pressedTarget.Owner.UUID
    if id and clickRemaining > 0 and id == lastClickID
        and (x - lastClickX)^2 + (y - lastClickY)^2 <= dragThreshold^2 then
        local width, height = Input.GetViewportSize()
        local name = pressedTarget:GetProperty("UnitName")
        local matching = {}
        -- 클릭한 대상이 선택 가능한 아군일 때만 같은 병종으로 확장한다.
        if pressedTarget:SetBoolProperty("Selected", true) then
            for _, unit in ipairs(World.FindComponentsInScreenRect("UCommandableComponent", 0, 0, width, height)) do
                if unit:GetProperty("UnitName") == name then
                    table.insert(matching, unit)
                end
            end
        end
        applySelection(matching)
        clickRemaining = 0
        return
    end

    applySelection({pressedTarget})
    lastClickID, lastClickX, lastClickY = id, x, y
    clickRemaining = clickWindow
end

local function updateSelectionInfo()
    local count, single = 0, nil
    for id, unit in pairs(selected) do
        local hp = unit.health and unit.health:IsValid() and unit.health:GetProperty("HP")
        if not hp or hp <= 0 or not unit.command:IsValid() or not unit.command:GetProperty("Selected") then
            if unit.command:IsValid() then
                unit.command:SetBoolProperty("Selected", false)
            end
            selected[id] = nil
            selectionChanged = true
        else
            count = count + 1
            single = unit
            unit.hp = hp
        end
    end

    local hp, maxHP
    if count == 1 then
        hp, maxHP = single.hp, single.health:GetProperty("MaxHP")
    end
    if not selectionChanged and hp == lastHP and maxHP == lastMaxHP then
        return
    end

    local text = ""
    if count == 1 then
        text = string.format("%s   HP %.0f / %.0f", single.name, math.ceil(hp), math.ceil(maxHP))
    elseif count > 1 then
        local totals, groups = {}, {}
        for _, unit in pairs(selected) do
            totals[unit.name] = (totals[unit.name] or 0) + 1
        end
        for name, total in pairs(totals) do
            table.insert(groups, string.format("%s %d기", name, total))
        end
        table.sort(groups)
        text = table.concat(groups, "   ")
    end

    local hud = World.GetHUD()
    if hud and hud:SetStringProperty("SelectionInfo", text) then
        lastHP, lastMaxHP = hp, maxHP
        selectionChanged = false
    end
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
    startX, startY, pressedActor, pressedTarget = nil, nil, nil, nil
    dragging = false
end

function Tick(dt)
    if World.BattlefieldHUD and World.BattlefieldHUD.handleInput(selected) then
        clickRemaining, groupRemaining = 0, 0
        endGesture()
        return
    end
    clickRemaining = math.max(0, clickRemaining - dt)
    updateSelectionInfo()
    handleGroupKeys(dt)

    if not startX and not Input.IsDown(Key.MouseMiddle) and World.BattlefieldOrders.handleTargeting(selected) then
        clickRemaining = 0
        return
    end

    local x, y = Input.GetPointerPosition()
    if not x then
        clickRemaining = 0
        -- 포커스를 잃는 등 월드 입력이 끊기면 진행 중인 선택을 취소한다.
        endGesture()
        return
    end

    if not startX and Input.IsDown(Key.MouseMiddle) then
        clickRemaining = 0
        return
    end

    if Input.WasPressed(Key.MouseLeft) then
        startX, startY = x, y
        local origin, direction = Input.GetPointerRay()
        pressedActor = World.Raycast(origin, direction).Actor
        pressedTarget = pressedActor and pressedActor:GetComponentByClass("UCommandableComponent")
    end

    if not startX then
        if Input.WasPressed(Key.MouseRight) then
            clickRemaining = 0
            World.BattlefieldOrders.issuePointerOrder(selected)
        end
        return
    end

    local dx, dy = x - startX, y - startY
    dragging = dragging or dx * dx + dy * dy > dragThreshold * dragThreshold
    local left, top = math.min(startX, x), math.min(startY, y)
    local right, bottom = math.max(startX, x), math.max(startY, y)

    if Input.WasReleased(Key.MouseLeft) then
        local additive = Input.IsDown(Key.Shift)
        if dragging or additive then
            clickRemaining = 0
        end
        if dragging then
            applySelection(World.FindComponentsInScreenRect("UCommandableComponent", left, top, right, bottom), additive)
        elseif additive and pressedTarget and pressedTarget:IsValid() and selected[pressedTarget.Owner.UUID] then
            selected[pressedTarget.Owner.UUID] = nil
            pressedTarget:SetBoolProperty("Selected", false)
            selectionChanged = true
        elseif additive then
            applySelection({pressedTarget}, true)
        else
            selectClickedUnit(x, y)
            if World.BattlefieldHUD and not pressedTarget then
                World.BattlefieldHUD.selectBuilding(pressedActor)
            end
        end
        updateSelectionInfo()
        endGesture()
    elseif not Input.IsDown(Key.MouseLeft) then
        endGesture()
    elseif dragging then
        showBox(left, top, math.max(1, right - left), math.max(1, bottom - top))
    end
end

function EndPlay()
    endGesture()
    applySelection({})
    updateSelectionInfo()
end

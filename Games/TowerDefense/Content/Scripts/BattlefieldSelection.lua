-- 5픽셀 이내의 손떨림은 클릭으로 처리한다.
local dragThreshold = 5
local startX, startY, pressedActor, pressedTarget
local dragging = false
local previewUnits = {}
local clickWindow = 0.35
local clickRemaining, lastClickID = 0, nil
local lastClickX, lastClickY
local selected = {}
local groupKeys = {
    Key.Digit0, Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4,
    Key.Digit5, Key.Digit6, Key.Digit7, Key.Digit8, Key.Digit9
}
local controlGroups = {}
local shownGroups = {}
local groupRefresh = 0

local function liveGroup(slot)
    local group = controlGroups[slot]
    if not group then return end
    if group.building then
        if group.building:IsValid() and group.building:GetProperty("Selectable") then return group end
    else
        local members = group.members
        for i = #members, 1, -1 do
            local command = members[i]
            local hp = command:IsValid() and command.Owner:GetComponentByClass("UHealthComponent")
            if not hp or hp:GetProperty("HP") <= 0 then table.remove(members, i) end
        end
        if #members > 0 then return group end
    end
    controlGroups[slot] = nil
end

local function refreshGroups(dt)
    groupRefresh = groupRefresh - dt
    if groupRefresh > 0 then return end
    groupRefresh = 0.2
    local hud = World.GetHUD()
    if not hud then return end
    for slot in ipairs(groupKeys) do
        local group = liveGroup(slot)
        local building = group and group.building
        local count = group and (building and 1 or #group.members) or 0
        -- 유닛 한 기와 건물 한 채를 바꿔 지정할 때도 슬롯 표시를 갱신한다.
        local display = building and -1 or count
        if (shownGroups[slot] or 0) ~= display and hud:SetVector4Property("ControlGroup", slot - 1, count, building and 1 or 0, 0) then
            shownGroups[slot] = display
        end
    end
end
local lastGroup, groupRemaining = nil, 0
local lastSelectionInfo
local openingView = true
local frontView
local selectionOrder = 0   -- 고른 순서 번호. 가장 작은 유닛이 대표로 대답한다(BattlefieldOrders.pickLeader).

local function applySelection(candidates, additive)
    if World.BattlefieldHUD then
        World.BattlefieldHUD.clearBuilding()
    end
    local nextSelection = additive and selected or {}
    for _, component in ipairs(candidates) do
        if component:IsValid() and component:SetBoolProperty("Selected", true) then
            local owner = component.Owner
            local previous = nextSelection[owner.UUID]
            selectionOrder = selectionOrder + 1
            nextSelection[owner.UUID] = {
                command = component,
                health = owner:GetComponentByClass("UHealthComponent"),
                name = component:GetProperty("UnitName"),
                order = previous and previous.order or selectionOrder
            }
        end
    end

    for id, unit in pairs(selected) do
        if not nextSelection[id] and unit.command:IsValid() then
            unit.command:SetBoolProperty("Selected", false)
        end
    end
    selected = nextSelection
    if World.BattlefieldHUD then
        World.BattlefieldHUD.selectionTrace(selected)
    end
    if #candidates > 0 and World.BattlefieldOrders and World.BattlefieldOrders.playSelectVoice then
        World.BattlefieldOrders.playSelectVoice(selected)
    end
end

local function removeUnit(id, silent)
    local unit = selected[id]
    if unit.command:IsValid() then
        unit.command:SetBoolProperty("Selected", false)
    end
    selected[id] = nil
    if not silent and World.BattlefieldHUD then
        World.BattlefieldHUD.selectionTrace(selected)
    end
end

local function selectArmySlot(target)
    if not target or not target:IsValid() then return end
    local command = target:GetComponentByClass("UCommandableComponent")
    if not command or not command:GetProperty("Selectable") then return end
    if Input.IsDown(Key.Control) then
        local name = command:GetProperty("UnitName")
        local matching = {}
        if selected[target.UUID] then
            for _, member in pairs(selected) do
                if member.name == name then table.insert(matching, member.command) end
            end
        else
            for _, candidate in ipairs(World.FindComponentsByClass("UCommandableComponent")) do
                if candidate:GetProperty("Selectable") and candidate:GetProperty("UnitName") == name then
                    table.insert(matching, candidate)
                end
            end
        end
        applySelection(matching)
    elseif Input.IsDown(Key.Shift) and selected[target.UUID] then
        removeUnit(target.UUID)
    else
        applySelection({command}, Input.IsDown(Key.Shift))
    end
    if selected[target.UUID] then command:SetBoolProperty("SelectionVoiceRequested", true) end
end

local function visitBase(rememberFront)
    if not World.BattlefieldHUD or not World.BattlefieldMap or not World.FocusBattlefieldBase then return false end
    for _, building in ipairs(World.FindComponentsByClass("UTDBuildingComponent")) do
        if building:GetProperty("IsBase") and building:SetBoolProperty("SelectionRequested", true) then
            -- 본진 연속 호출은 그대로 두고, 새 전선에서 호출하면 그 시점과 부대로 교체한다.
            local view = World.GetBattlefieldView()
            if rememberFront and not view.atBase then
                frontView = view
                frontView.members = {}
                for _, unit in pairs(selected) do
                    table.insert(frontView.members, unit.command)
                end
            end
            applySelection({})
            World.BattlefieldHUD.selectBuilding(building.Owner)
            World.FocusBattlefieldBase(building.Owner)
            return true
        end
    end
    return false
end

local function selectionCenter()
    local x, y, count = 0, 0, 0
    for _, unit in pairs(selected) do
        local pos = unit.command.Owner:GetActorLocation()
        x, y, count = x + pos.x, y + pos.y, count + 1
    end
    if count > 0 then
        return x / count, y / count
    end
end

local function recallGroup(slot)
    local group = liveGroup(slot)
    if not group then return end
    local building = group.building
    if building then
        if not World.BattlefieldHUD then return end
        applySelection({})
        World.BattlefieldHUD.selectBuilding(building.Owner)
    else
        applySelection(group.members)
    end
    if slot == lastGroup and groupRemaining > 0 and (building or next(selected)) then
        if building then
            local pos = building.Owner:GetActorLocation()
            World.FocusBattlefieldTarget(pos.x, pos.y)
        else
            World.FocusBattlefieldTarget(selectionCenter())
        end
        groupRemaining = 0
    else
        lastGroup, groupRemaining = slot, clickWindow
    end
end

local function handleGroupKeys(dt)
    groupRemaining = math.max(0, groupRemaining - dt)
    if startX or Input.IsDown(Key.MouseLeft) or Input.IsDown(Key.MouseMiddle) then
        groupRemaining = 0
        return
    end

    if Input.WasPressed(Key.Backspace) or Input.WasPressed(Key.Space) then
        if Input.WasPressed(Key.Backspace) then
            visitBase(true)
        elseif frontView then
            applySelection(frontView.members)
            World.CenterBattlefieldCamera(frontView.x, frontView.y, frontView.distance)
            frontView = nil
        end
        clickRemaining, groupRemaining = 0, 0
        return true
    end

    if Input.WasPressed(Key.F) then
        World.BattlefieldHUD.focusSelection(selectionCenter())
        groupRemaining = 0
        return true
    end

    for slot, key in ipairs(groupKeys) do
        if Input.WasPressed(key) then
            clickRemaining = 0
            local replace = Input.IsDown(Key.Control)
            if replace or Input.IsDown(Key.Shift) then
                local previous = not replace and liveGroup(slot)
                local hud = World.BattlefieldHUD
                local building = hud and hud.getSelectedBuilding()
                if building then
                    if not previous and building:IsValid() and building:GetProperty("Selectable") then
                        controlGroups[slot] = {building = building}
                    end
                elseif not previous or not previous.building then
                    local members, stored = previous and previous.members or {}, {}
                    for _, command in ipairs(members) do
                        stored[command.Owner.UUID] = true
                    end
                    for id, unit in pairs(selected) do
                        if not stored[id] then
                            table.insert(members, unit.command)
                        end
                    end
                    controlGroups[slot] = {members = members}
                end
                groupRefresh = 0
                groupRemaining = 0
                return
            end

            recallGroup(slot)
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
            removeUnit(id, true)
        else
            count, single = count + 1, unit
        end
    end

    local text = ""
    if count == 1 then
        text = single.command:GetProperty("CardName")
    end
    local hud = World.GetHUD()
    if hud and text ~= lastSelectionInfo and hud:SetStringProperty("SelectionInfo", text) then
        lastSelectionInfo = text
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
        for _, unit in pairs(previewUnits) do
            if unit:IsValid() then
                unit:SetBoolProperty("SelectionPreview", false)
            end
        end
        previewUnits = {}
        showBox(0, 0, 0, 0)
    end
    startX, startY, pressedActor, pressedTarget = nil, nil, nil, nil
    dragging = false
end

local function handleInput(dt)
    -- HUD와 전장 경계가 등록된 첫 프레임에 본진을 연다.
    if openingView then
        openingView = not visitBase(false)
    end

    local handled
    if World.BattlefieldHUD then
        handled = World.BattlefieldHUD.handleInput(selected, selectArmySlot, applySelection, recallGroup)
    end
    updateSelectionInfo()
    if handled then
        clickRemaining, groupRemaining = 0, 0
        endGesture()
        return
    end
    clickRemaining = math.max(0, clickRemaining - dt)
    if handleGroupKeys(dt) then
        return
    end

    if not startX and not Input.IsDown(Key.MouseMiddle) then
        local targeting, kind, x, y, target = World.BattlefieldOrders.handleTargeting(selected)
        if targeting then
            clickRemaining = 0
            return kind, x, y, target
        end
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
        end
        local kind, target = World.BattlefieldOrders.handlePointer(selected)
        return kind, x, y, target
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
            removeUnit(pressedTarget.Owner.UUID)
        elseif additive then
            applySelection({pressedTarget}, true)
        else
            local target = pressedActor and pressedActor:IsValid() and pressedActor
            local health = target and target:GetComponentByClass("UHealthComponent")
            if health and health:GetProperty("LivingEnemy") then
                clickRemaining = 0
                applySelection({})
                World.BattlefieldHUD.inspectEnemy(target, health)
            else
                selectClickedUnit(x, y)
                if World.BattlefieldHUD and not pressedTarget then
                    World.BattlefieldHUD.selectBuilding(target)
                end
            end
        end
        if not dragging and pressedTarget and pressedTarget:IsValid() and selected[pressedTarget.Owner.UUID] then
            pressedTarget:SetBoolProperty("SelectionVoiceRequested", true)
        end
        updateSelectionInfo()
        endGesture()
    elseif not Input.IsDown(Key.MouseLeft) then
        endGesture()
    elseif dragging then
        showBox(left, top, math.max(1, right - left), math.max(1, bottom - top))
        -- 놓을 때와 같은 판정으로 후보만 표시하고, 실제 선택은 건드리지 않는다.
        local candidates = {}
        for _, unit in ipairs(World.FindComponentsInScreenRect("UCommandableComponent", left, top, right, bottom)) do
            if unit:GetProperty("Selectable") then
                local id = unit.Owner.UUID
                candidates[id] = unit
                if not previewUnits[id] then
                    unit:SetBoolProperty("SelectionPreview", true)
                end
            end
        end
        for id, unit in pairs(previewUnits) do
            if not candidates[id] and unit:IsValid() then
                unit:SetBoolProperty("SelectionPreview", false)
            end
        end
        previewUnits = candidates
    end
end

function BeginPlay()
    World.VisitBattlefieldBase = function() return visitBase(true) end
end

function Tick(dt)
    local kind, x, y, target = handleInput(dt)
    refreshGroups(dt)
    if World.BattlefieldHUD then
        World.BattlefieldHUD.refreshSelectionPanel(selected)
    end
    World.BattlefieldOrders.showCursor(kind, x, y, target)
    World.BattlefieldOrders.updateFocusMarkers(selected)
end

function EndPlay()
    World.VisitBattlefieldBase = nil
    endGesture()
    applySelection({})
    updateSelectionInfo()
end

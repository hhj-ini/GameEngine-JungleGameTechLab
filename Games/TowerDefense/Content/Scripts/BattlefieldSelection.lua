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
local lastGroup, groupRemaining = nil, 0
local selectionChanged = false
local lastHP, lastMaxHP
local cardOrder, visibleCards = {}, {}
local cardPage, cardPageText = 1, ""
local cardsPerPage = 3
local openingView = true
local frontView
local typeCounts, filterLabels = {}, {}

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
    if World.BattlefieldHUD then
        World.BattlefieldHUD.selectionTrace(selected)
    end
    cardPage = 1
    selectionChanged = true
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
    selectionChanged = true
end

local function handleCardAction(action)
    local filter = selected[action:match("^SelectType/(.+)$")]
    if filter and filter.command:IsValid() then
        local members = {}
        for _, unit in pairs(selected) do
            if unit.name == filter.name then
                table.insert(members, unit.command)
            end
        end
        if #members > 0 then
            applySelection(members)
        end
        return
    end
    if action == "CardPage" then
        local pages = math.max(1, math.ceil(#cardOrder / cardsPerPage))
        cardPage = cardPage % pages + 1
        return
    end
    local id = action:match("^SelectUnit/(.+)$")
    local unit = selected[id]
    if unit then
        if Input.IsDown(Key.Shift) then
            removeUnit(id)
        else
            applySelection({unit.command})
        end
    end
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
                local members, stored = {}, {}
                if not replace then
                    for _, command in ipairs(controlGroups[slot] or {}) do
                        if command:IsValid() then
                            local owner = command.Owner
                            local health = owner:GetComponentByClass("UHealthComponent")
                            if health and health:GetProperty("HP") > 0 then
                                stored[owner.UUID] = true
                                table.insert(members, command)
                            end
                        end
                    end
                end
                for id, unit in pairs(selected) do
                    if not stored[id] then
                        table.insert(members, unit.command)
                    end
                end
                controlGroups[slot] = members
                groupRemaining = 0
                return
            end

            local members = controlGroups[slot]
            if members and #members > 0 then
                applySelection(members)
                local living = {}
                for _, unit in pairs(selected) do
                    table.insert(living, unit.command)
                end
                controlGroups[slot] = living

                if slot == lastGroup and groupRemaining > 0 and #living > 0 then
                    World.FocusBattlefieldTarget(selectionCenter())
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

local function updateCards(hud, visible)
    if selectionChanged then
        cardOrder = {}
        typeCounts = {}
        for id, unit in pairs(selected) do
            table.insert(cardOrder, id)
            typeCounts[unit.name] = (typeCounts[unit.name] or 0) + 1
        end
        -- 체력이 변해도 칸 순서는 유지한다. 같은 병종끼리는 고유 ID로 정렬한다.
        table.sort(cardOrder, function(a, b)
            if selected[a].name == selected[b].name then
                return a < b
            end
            return selected[a].name < selected[b].name
        end)
    end

    local pages = math.max(1, math.ceil(#cardOrder / cardsPerPage))
    cardPage = math.min(cardPage, pages)
    local pageText = visible and pages > 1 and string.format("%d/%d >", cardPage, pages) or ""
    if pageText ~= cardPageText and hud:SetStringProperty("CardPage", pageText) then
        cardPageText = pageText
    end

    -- 같은 페이지에서 같은 병종은 한 번만 표시하고 수량은 선택 전체에서 센다.
    local firstType = next(typeCounts)
    local mixed = firstType and next(typeCounts, firstType)
    local lastType
    for slot = 1, cardsPerPage do
        local id = visible and cardOrder[(cardPage - 1) * cardsPerPage + slot] or nil
        local unit = selected[id]
        local name = mixed and unit and unit.name or nil
        local label = name and name ~= lastType and string.format("%s %d기", name, typeCounts[name]) or ""
        lastType = name
        if label ~= (filterLabels[slot] or "") and hud:SetStringProperty("TypeFilter" .. slot, label) then
            filterLabels[slot] = label
        end
        local previous = visibleCards[slot]
        if unit then
            local maxHP = unit.health:GetProperty("MaxHP")
            if not previous or previous.id ~= id or previous.hp ~= unit.hp or previous.maxHP ~= maxHP then
                if hud:SetActorProperty("UnitCard" .. slot, unit.command.Owner) then
                    visibleCards[slot] = {id = id, hp = unit.hp, maxHP = maxHP}
                end
            end
        elseif previous and hud:SetActorProperty("UnitCard" .. slot, nil) then
            visibleCards[slot] = nil
        end
    end
end

local function updateSelectionInfo(cardsVisible)
    local count, single = 0, nil
    for id, unit in pairs(selected) do
        local hp = unit.health and unit.health:IsValid() and unit.health:GetProperty("HP")
        if not hp or hp <= 0 or not unit.command:IsValid() or not unit.command:GetProperty("Selected") then
            removeUnit(id, true)
        else
            count = count + 1
            single = unit
            unit.hp = hp
        end
    end

    local hud = World.GetHUD()
    if not hud then
        return
    end
    updateCards(hud, cardsVisible)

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
        local name = next(typeCounts)
        local title = name and not next(typeCounts, name) and name or "선택 부대"
        text = string.format("%s   %d기", title, count)
    end

    if hud:SetStringProperty("SelectionInfo", text) then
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

    local handled, hideCards
    if World.BattlefieldHUD then
        handled, hideCards = World.BattlefieldHUD.handleInput(selected, handleCardAction, applySelection)
    end
    updateSelectionInfo(not hideCards)
    if handled then
        clickRemaining, groupRemaining = 0, 0
        endGesture()
        return
    end
    clickRemaining = math.max(0, clickRemaining - dt)
    if handleGroupKeys(dt) then
        return
    end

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
        updateSelectionInfo(true)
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

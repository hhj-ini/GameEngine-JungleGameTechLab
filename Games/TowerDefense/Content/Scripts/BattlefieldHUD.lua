local controller, mode, previewModel
local outline = {name = "Building Outline", mesh = "BuildingOutline", material = "SelectionGreen"}
local enemyOutline = {name = "Inspected Building", mesh = "BuildingOutline", material = "AttackRed"}
local range = {name = "Tower Range", mesh = "TowerRange", material = "SelectionRingGreen"}
local enemyRange = {name = "Enemy Tower Range", mesh = "TowerRange", material = "AttackRed"}
local selectedBuilding, selectedAttack
local inspectedHealth, inspectedName
local healthCardID
local labels = {}
local notice = ""
local restartError = ""
local orderNotice, orderTime = "", 0
local traceEnabled = false
local minimapMap
local placementHint
local trainMenu, ordered = false, false
local deploymentMap
local placementMessages = {
    OUTSIDE = "배치 구역 안의 칸을 고르세요.",
    BLOCKED = "이 칸은 막혔습니다. 다른 칸을 고르세요.",
    FULL = "대기열 가득 참 / 주문을 눌러 취소",
    ["NO GOLD"] = "골드가 부족합니다.",
    -- 설치 도중 선행 타워가 부서지면 나옵니다.
    LOCKED = "선행 타워가 없어 지을 수 없습니다.",
}

local function show(property, value)
    if labels[property] == value then
        return
    end
    local applied
    if type(value) == "boolean" then
        applied = Actor:SetBoolProperty(property, value)
    elseif type(value) == "number" then
        applied = Actor:SetFloatProperty(property, value)
    else
        applied = Actor:SetStringProperty(property, value)
    end
    if applied then
        labels[property] = value
    end
end

local function unitCount(selected)
    local count = 0
    for _ in pairs(selected) do
        count = count + 1
    end
    return count
end

local function selectionTrace(selected)
    if traceEnabled then
        show("InputTrace", string.format("아군 %d기 선택", unitCount(selected)))
    end
end

local function isLocked()
    return mode and mode:IsValid() and mode:GetProperty("GameOver") == true
end

local function hideProduction()
    show("ProductionInfo", "")
    show("WaitingInfo", "")
    show("ProductionProgress", -1)
end

local function clearBuilding()
    trainMenu = false
    selectedBuilding, selectedAttack = nil, nil
    inspectedHealth, inspectedName = nil, nil
    notice = ""
    orderNotice = ""
end

local function selectBuilding(target)
    clearBuilding()
    if target and target:IsValid() then
        local building = target:GetComponentByClass("UTDBuildingComponent")
        if building and building:SetBoolProperty("SelectionRequested", true) then
            selectedBuilding = building
            if not building:GetProperty("IsBase") then
                selectedAttack = target:GetComponentByClass("UAttackComponent")
            end
        end
    end
end

local function targetName(target)
    local building = target:GetComponentByClass("UTDBuildingComponent")
    local command = target:GetComponentByClass("UCommandableComponent")
    if building then return building:GetProperty("DisplayName") end
    if command then return command:GetProperty("UnitName") end
    local fighter = target:GetProperty("FighterName")
    return fighter and fighter ~= "" and fighter or target:GetName()
end

local function traceOrder(selected, pick, action, issued)
    if traceEnabled then
        local source = type(pick) == "string" and pick or targetName(pick) .. " 피킹"
        show("InputTrace", string.format("아군 %d기 선택 -> %s -> %s %d건", unitCount(selected), source, action, issued))
    end
end

local function inspectEnemy(target, health)
    inspectedHealth = health
    inspectedName = targetName(target)
    if not inspectedName:match("^적 ") then inspectedName = "적 " .. inspectedName end
end

local function focusSelection(x, y)
    local target = selectedBuilding or inspectedHealth
    if not x and target and target:IsValid() then
        local pos = target.Owner:GetActorLocation()
        x, y = pos.x, pos.y
    end

    if x then
        World.FocusBattlefieldTarget(x, y)
        orderNotice = "선택한 대상 보기"
    else
        orderNotice = "먼저 유닛이나 건물을 선택하세요."
    end
    orderTime = 1.25
    show("Notice", orderNotice)
end

local function showOrderResult(action, count, target, silent)
    if count > 0 and not silent then Actor:SetStringProperty("BattleCue", "Confirm") end
    orderNotice = string.format("아군 %d기  %s", count, action)
    if target and target:IsValid() then
        orderNotice = orderNotice .. " -> " .. targetName(target)
    end
    orderTime = 1.25
    show("Notice", orderNotice)
end

local function upgradeStats(building, attack)
    local parts = {}
    local function compare(label, current, upcoming)
        if upcoming >= 0 and current ~= upcoming then
            table.insert(parts, string.format("%s %g -> %g", label, current, upcoming))
        end
    end
    if attack and attack:IsValid() then
        compare("사거리", attack:GetProperty("Range"), building:GetProperty("NextRange"))
        compare(building:GetProperty("PowerLabel"), attack:GetProperty("Damage"), building:GetProperty("NextDamage"))
    end
    -- 강화하면 최대 체력도 오릅니다. 몸빵탑은 이것만 오릅니다.
    local hp = building.Owner:GetComponentByClass("UHealthComponent")
    if hp then
        compare("체력", math.ceil(hp:GetProperty("MaxHP")), math.ceil(building:GetProperty("NextMaxHP")))
    end
    return table.concat(parts, "\n")
end

local function updateBuilding(building, placing)
    local title = building:GetProperty("DisplayName")
    local action = building:GetProperty("ActionName")
    local cost = building:GetProperty("ActionCost")
    if building:GetProperty("IsBase") then
        title = "본진"
        show("UpgradeInfo", not placing and not trainMenu and "[X] 생산 목록\n우클릭  집결지 지정\nShift + 우클릭  해제" or "")
        action = nil
    elseif building:GetProperty("ConstructionProgress") < 1 then
        -- 건설 중에는 강화 버튼 대신 진행도를 보여 준다.
        local progress = building:GetProperty("ConstructionProgress")
        local remaining = building:GetProperty("ConstructionRemaining")
        title = string.format("%s   건설 중 %d%%", title, math.floor(progress * 100))
        show("UpgradeInfo", not placing and string.format("완성까지 %d초\n건설 중에는 공격·강화할 수 없습니다.", math.ceil(remaining)) or "")
        action = nil
    else
        local level = building:GetProperty("Level")
        title = string.format("%s   LV.%d", title, level)
        if cost >= 0 then
            action = string.format("강화\nLV.%d", level + 1)
        end
        show("UpgradeInfo", not placing and cost >= 0 and upgradeStats(building, selectedAttack) or "")
    end
    show("BuildingInfo", title)
    return action
end

local function updateProduction(building)
    local count = building and building:GetProperty("QueueCount") or 0
    if count == 0 then
        hideProduction()
        return
    end

    local remaining = building:GetProperty("RemainingSeconds")
    local duration = building:GetProperty("QueueSeconds")
    local status = remaining <= 0 and "출격 대기" or string.format("%d초", math.ceil(remaining))
    show("ProductionInfo", string.format("%s  %s", building:GetProperty("QueueName"), status))
    -- 맨 앞 한 기는 생산 중이고 나머지만 대기 수량입니다.
    show("WaitingInfo", count > 1 and string.format("+%d", count - 1) or "")
    show("ProductionProgress", duration > 0 and math.max(0, 1 - remaining / duration) or -1)
end

local function showBuildingAction(building, action, gold)
    local cost = building and building:GetProperty("ActionCost")
    if not action or not cost or cost < 0 then
        show("ActionInfo", "")
        show("ActionPrice", "")
        show("ActionIcon", "")
        return
    end
    local affordable = gold >= cost
    show("ActionInfo", action)
    show("ActionPrice", affordable and tostring(cost) or "NEED " .. tostring(cost - gold))
    show("ActionIcon", building:GetProperty("IsBase") and "Infantry" or "Upgrade")
    show("ActionEnabled", affordable)
end

local function getProductionBuilding()
    local base = mode:GetActorProperty("ProductionBase")
    return base and base:GetComponentByClass("UTDBuildingComponent")
end

local function hideMark(mark)
    if mark.center then
        if mark.actor and mark.actor:IsValid() then
            mark.actor:SetVisible(false)
        end
        mark.center = nil
    end
end

-- 표식은 피킹에서 제외된 월드 메시다. 칸이나 선택이 바뀔 때 같은 액터를 옮겨 쓴다.
local function showMark(mark, center, width, depth)
    local last = mark.center
    if last and last.x == center.x and last.y == center.y and last.z == center.z
        and mark.width == width and mark.depth == depth and mark.actor:IsValid() then
        return
    end
    local pose = Transform.new()
    pose.Location = center
    pose.Scale = Vector.new(width, depth, 1)
    if mark.actor and mark.actor:IsValid() then
        mark.actor:SetActorTransform(pose)
        mark.actor:SetVisible(true)
    else
        mark.actor = World.SpawnMarkerMesh(mark.name, "Meshes/" .. mark.mesh .. ".masset",
            "Materials/" .. mark.material .. ".masset", pose)
    end
    if mark.actor then
        mark.center, mark.width, mark.depth = center, width, depth
    end
end

local function showRange(center, radius, hostile)
    local ring = hostile and enemyRange or range
    hideMark(hostile and range or enemyRange)
    if radius and radius > 0 then
        showMark(ring, center, 2 * radius, 2 * radius)
    else
        hideMark(ring)
    end
end

local function hidePreviewModel()
    if previewModel and previewModel:IsValid() then
        previewModel:SetVisible(false)
    end
end

local function hidePlacementHint()
    if placementHint then
        Actor:SetVector4Property("PlacementHint", 0, 0, 0, 0)
        placementHint = nil
    end
end

local function hideMarks()
    hidePlacementHint()
    hidePreviewModel()
    hideMark(outline)
    hideMark(enemyOutline)
    hideMark(range)
    hideMark(enemyRange)
end

local function showBuildingSelection()
    hidePlacementHint()
    hidePreviewModel()
    local building = selectedBuilding
    local mark = outline
    if inspectedHealth and inspectedHealth:IsValid() then
        building = inspectedHealth.Owner:GetComponentByClass("UTDBuildingComponent")
        mark = enemyOutline
    end
    hideMark(mark == outline and enemyOutline or outline)
    local owner = building and building:IsValid() and building.Owner
    local bounds = owner and (owner:GetComponentByName("Selection Bounds")
        or owner:GetComponentByClass("UPrimitiveComponent"))
    if not bounds then
        hideMark(mark)
        showRange(nil, 0)
        return
    end

    local low, high = bounds:GetWorldBounds()
    if not low or low.x >= high.x or low.y >= high.y then
        hideMark(mark)
        showRange(nil, 0)
        return
    end
    local map = World.BattlefieldMap
    local center = Vector.new((low.x + high.x) / 2, (low.y + high.y) / 2, math.max(low.z, map and map.height or low.z))
    -- 외곽선을 피킹 박스 바깥으로 12cm씩 빼서 건물 바닥에 가려지지 않게 한다.
    showMark(mark, center, high.x - low.x + 0.24, high.y - low.y + 0.24)
    local attack = selectedAttack
    if mark == enemyOutline then attack = owner:GetComponentByClass("UAttackComponent") end
    showRange(owner:GetActorLocation(), attack and attack:IsValid() and attack:GetProperty("Range"), mark == enemyOutline)
end

local function showPreview(center, size, blocked)
    hideMark(enemyRange)
    local width = blocked and -size or size
    if not placementHint or placementHint.x ~= center.x or placementHint.y ~= center.y
        or placementHint.z ~= center.z or placementHint.width ~= width then
        Actor:SetVector4Property("PlacementHint", center.x, center.y, center.z, width)
        placementHint = {x = center.x, y = center.y, z = center.z, width = width}
    end
    hideMark(enemyOutline)
    hideMark(outline)
    if blocked then
        hideMark(range)
        hidePreviewModel()
        return
    end
    -- 타워 모양 미리보기는 컨트롤러가 그립니다(ATDTowerPreview). 맵의 옛 상자 모델은 쓰지 않습니다.
    hidePreviewModel()
    showRange(center, controller:GetProperty("TowerPreviewRange"))
end

-- 선택 입력이 끝난 뒤 이번 프레임에 그릴 패널과 명령을 함께 정합니다.
local function refreshSelectionPanel(selected)
    if not mode or not mode:IsValid() or not controller or not controller:IsValid() then
        return
    end

    local locked = isLocked()
    local healthTarget
    if not locked then
        if inspectedHealth and inspectedHealth:IsValid() then
            healthTarget = inspectedHealth.Owner
        elseif selectedBuilding and selectedBuilding:IsValid() then
            healthTarget = selectedBuilding.Owner
        else
            local id, unit = next(selected)
            if id and not next(selected, id) and unit.command:IsValid() then healthTarget = unit.command.Owner end
        end
    end
    local id = healthTarget and healthTarget.UUID
    if id ~= healthCardID and Actor:SetActorProperty("HealthCardTarget", healthTarget) then healthCardID = id end
    local placing = controller:GetProperty("PlacementActive")
    if locked then
        hideMarks()
    elseif not placing then
        showBuildingSelection()
    end
    local friendlyUnits = not inspectedHealth and not selectedBuilding and next(selected) ~= nil
    local unitActions = not locked and not placing and not trainMenu and friendlyUnits
    local remaining = unitActions and World.BattlefieldOrders and World.BattlefieldOrders.questionCooldown(selected)
    show("QuestionCooldown", remaining and math.ceil(remaining) or -1)
    local aiming = remaining and controller:GetProperty("AttackTargeting") and World.BattlefieldOrders.questionPrompt()
    show("QuestionTargeting", not not aiming)
    local friendly = not locked and (selectedBuilding ~= nil or friendlyUnits)
    local building, action
    if not locked and selectedBuilding then
        building = selectedBuilding
        action = updateBuilding(building, placing)
    else
        local title = ""
        if not locked and inspectedHealth then
            title = inspectedName
        end
        show("BuildingInfo", title)
        local detail = ""
        if friendlyUnits and healthTarget then
            local command = healthTarget:GetComponentByClass("UCommandableComponent")
            local attack = healthTarget:GetComponentByClass("UAttackComponent")
            if attack and command and command:GetProperty("HasQuestionCommand") then
                detail = string.format("근접 %gm / 피해 %g\n5m 안 아군 공격 속도 +25%%\nQ  2초 기절 / 사거리 7m",
                    attack:GetProperty("Range"), attack:GetProperty("Damage"))
            elseif attack then
                detail = string.format("기본 사거리 %gm\n공격 피해 %g", attack:GetProperty("Range"), attack:GetProperty("Damage"))
            end
        end
        show("UpgradeInfo", detail)
        if friendlyUnits and not locked then
            building = getProductionBuilding()
        end
    end

    local gold = mode:GetProperty("Gold")
    show("TowerSelected", not locked and selectedBuilding ~= nil and not selectedBuilding:GetProperty("IsBase"))
    show("BaseSelected", not locked and selectedBuilding ~= nil and selectedBuilding:GetProperty("IsBase"))
    show("TrainMenu", friendly and trainMenu and not placing)
    if friendly and building and building:GetProperty("IsBase") and not placing and not trainMenu then
        show("ActionInfo", "생산 목록")
        show("ActionPrice", "")
        show("ActionIcon", "Train")
        show("ActionEnabled", true)
    elseif friendly and building and not trainMenu and not placing and building:GetProperty("ActionCost") < 0 then
        show("ActionInfo", "MAX")
        show("ActionPrice", "")
        show("ActionIcon", "Upgrade")
        show("ActionEnabled", false)
    else
        showBuildingAction(building, not placing and not trainMenu and action, gold)
    end
    show("UnitActionsVisible", unitActions)
    for _, kind in ipairs({"Heal", "Drone", "Laser", "Pool", "Tank", "Buff"}) do
        local cost = controller:GetProperty(kind .. "TowerCost")
        local visible = not locked and not inspectedHealth and not trainMenu and not placing and cost >= 0
        local prefix = kind .. "Build"
        -- 테크 트리: 선행 타워가 없으면(부서져도) 잠깁니다. 잠금 이유는 툴팁에 나옵니다.
        local lock = controller:GetProperty(kind .. "TowerLock") or ""
        local locked = lock ~= ""
        show(prefix .. "Info", visible and controller:GetProperty(kind .. "TowerName") or "")
        show(prefix .. "Price", visible and (locked and "LOCK" or (gold >= cost and tostring(cost) or "NEED " .. tostring(cost - gold))) or "")
        show(prefix .. "Lock", visible and lock or "")
        show(prefix .. "Enabled", visible and not locked and gold >= cost)
    end
    if locked or inspectedHealth then
        show("BuildInfo", "")
        show("BuildPrice", "")
    elseif placing then
        show("BuildInfo", "CANCEL")
        show("BuildPrice", "")
        show("BuildEnabled", true)
    elseif trainMenu then
        show("BuildInfo", "BACK")
        show("BuildPrice", "")
        show("BuildEnabled", true)
    else
        local cost = controller:GetProperty("TowerCost")
        local affordable = cost < 0 or gold >= cost
        local lock = controller:GetProperty("TowerLock") or ""
        show("BuildInfo", controller:GetProperty("TowerName"))
        show("BuildPrice", lock ~= "" and "LOCK" or (cost < 0 and "" or (affordable and tostring(cost) or "NEED " .. tostring(cost - gold))))
        show("BuildLock", lock)
        show("BuildEnabled", affordable and lock == "")
    end
    if placing or trainMenu or not friendly then
        show("BuildLock", "")
    end
end

local function hitGround(map, origin, direction)
    if map and map.raycast then
        return map.raycast(origin, direction)
    end
    local ground = map and map.ground
    return ground and ground:IsValid() and ground:Raycast(origin, direction)
end

local function updatePlacement(applySelection)
    local origin, direction = Input.GetPointerRay()
    if not origin then
        hideMarks()
        return ""
    end
    local map = World.BattlefieldMap
    local hit = hitGround(map, origin, direction)
    if not hit or not hit.IsHit then
        hideMarks()
        if Input.WasPressed(Key.MouseLeft) then Actor:SetStringProperty("BattleCue", "Denied") end
        return placementMessages.OUTSIDE
    end

    local size = controller:GetProperty("GridCellSize")
    if size <= 0 then
        hideMarks()
        return "배치 구역을 준비하고 있습니다."
    end
    local ox, oy = controller:GetProperty("GridOriginX"), controller:GetProperty("GridOriginY")
    local x = ox + (math.floor((hit.Position.x - ox) / size) + 0.5) * size
    local y = oy + (math.floor((hit.Position.y - oy) / size) + 0.5) * size
    -- 커서가 셀 가장자리에 있어도 미리보기와 요청은 셀 중심의 지면 높이를 쓴다.
    local center = hitGround(map, Vector.new(x, y, origin.z), Vector.new(0, 0, -1))
    if not center or not center.IsHit then
        hideMarks()
        if Input.WasPressed(Key.MouseLeft) then Actor:SetStringProperty("BattleCue", "Denied") end
        return placementMessages.OUTSIDE
    end
    local z = center.Position.z
    local valid = controller:SetVector4Property("PlacementCell", x, y, z, 0)
    local position = Vector.new(x, y, z)
    if not valid then
        if Input.WasPressed(Key.MouseLeft) then Actor:SetStringProperty("BattleCue", "Denied") end
        showPreview(position, size, true)
        return placementMessages[controller:GetProperty("PlacementReason")] or "다른 칸을 고르세요."
    end
    if Input.WasPressed(Key.MouseLeft) then
        if controller:SetVector4Property("PlacementCell", x, y, z, 1) then
            Actor:SetStringProperty("BattleCue", "Deploy")
            hideMarks()
            local tower = controller:GetActorProperty("PlacedTower")
            if tower then
                applySelection({})
                selectBuilding(tower)
            end
            return ""
        end
        Actor:SetStringProperty("BattleCue", "Denied")
        showPreview(position, size, true)
        return placementMessages[controller:GetProperty("PlacementReason")] or "다른 칸을 고르세요."
    end
    showPreview(position, size, false)
    return ""
end

-- 선택 스크립트가 먼저 호출해 건설 취소와 같은 프레임에 일반 명령이 나가는 것을 막는다.
local function handleInput(selected, selectArmySlot, applySelection, recallGroup)
    -- HUD는 월드가 첫 컨트롤러를 등록하기 전에 시작될 수 있다.
    if not controller or not controller:IsValid() then
        controller = World.GetPlayerController()
    end
    if not controller or not controller:IsValid() or not mode or not mode:IsValid() then
        return false
    end

    local pending = Actor:GetProperty("PendingAction")
    local u = Actor:GetProperty("MinimapU")
    if u >= 0 then Actor:SetFloatProperty("MinimapU", -1) end
    if pending ~= "" then
        Actor:SetStringProperty("PendingAction", "")
    end

    local gold = mode:GetProperty("Gold")
    local wave = mode:GetProperty("CurrentWave")
    local waveText = "WAVE READY"
    if wave >= 0 then
        waveText = string.format("WAVE %d%s", wave, mode:GetProperty("WaveActive") and "" or " CLEAR")
    end
    show("GoldText", tostring(gold))
    show("StatusInfo", waveText)

    if isLocked() then
        if not labels.ResultTitle then
            traceEnabled = false
            show("InputTrace", "")
            applySelection({})
        end
        if controller:GetProperty("AttackTargeting") then
            controller:SetBoolProperty("AttackTargeting", false)
        end
        if controller:GetProperty("PlacementActive") then
            controller:SetBoolProperty("PlacementActive", false)
        end
        hideMarks()
        hideProduction()
        local victory = mode:GetProperty("Victory")
        if pending == "Restart" then
            -- 지금 연 맵을 다시 엽니다. 경로를 모르는 월드(파일에서 열지 않음)면 기본 맵 Main으로 갑니다.
            local scene = World.GetScenePath()
            if scene == "" then scene = "Maps/Main.masset" end
            restartError = World.OpenScene(scene) and "" or "전장을 다시 열 수 없습니다. 게임을 다시 실행하세요."
        end
        show("Notice", restartError)
        show("ResultTitle", victory and "승리" or "패배")
        show("ResultReason", victory and "적 본진 파괴" or "아군 본진 파괴")
        return true, true
    end

    local base = getProductionBuilding()
    updateProduction(base)
    if pending == "SelectArmy" or Input.WasPressed(Key.F2) then
        controller:SetBoolProperty("PlacementActive", false)
        controller:SetBoolProperty("AttackTargeting", false)
        hideMarks()
        local army = {}
        for _, unit in ipairs(World.FindComponentsByClass("UCommandableComponent")) do
            if unit:GetProperty("Selectable") then
                table.insert(army, unit)
            end
        end
        applySelection(army)
        return true
    end
    if pending == "ArmySlot" then
        controller:SetBoolProperty("PlacementActive", false)
        controller:SetBoolProperty("AttackTargeting", false)
        hideMarks()
        selectArmySlot(Actor:GetActorProperty("ArmyClickTarget"))
        return true
    end
    local groupKey = pending:match("^Group(%d)$")
    if groupKey then
        trainMenu = false
        controller:SetBoolProperty("PlacementActive", false)
        controller:SetBoolProperty("AttackTargeting", false)
        hideMarks()
        recallGroup(tonumber(groupKey) + 1)
        return true
    end
    if pending == "HomeBase" then
        trainMenu = false
        controller:SetBoolProperty("PlacementActive", false)
        controller:SetBoolProperty("AttackTargeting", false)
        hideMarks()
        World.VisitBattlefieldBase()
        return true
    end
    local map = World.BattlefieldMap
    if map and map.deployment and deploymentMap ~= map then
        controller:SetActorProperty("PlacementGround", map.ground)
        local zone, lane = map.deployment, map.protectedLane
        controller:SetVector4Property("DeploymentZone", zone[1], zone[2], zone[3], zone[4])
        controller:SetVector4Property("ProtectedLane", lane[1], lane[2], lane[3], lane[4])
        deploymentMap = map
    end

    -- 개발자 모드: Ctrl+Shift+D로 켜고 끄고, 켜져 있으면 Ctrl+G로 골드 1000 추가
    if Input.IsDown(Key.Control) and Input.IsDown(Key.Shift) and Input.WasPressed(Key.D) then
        local enabled = not mode:GetProperty("DevMode")
        if mode:SetBoolProperty("DevMode", enabled) then
            orderNotice = enabled and "[개발자 모드 켜짐]  Ctrl+G: 골드 +1000   Ctrl+T: 2배속   Ctrl+N: 전장의 안개" or "[개발자 모드 꺼짐]"
            orderTime = 2
        end
    elseif mode:GetProperty("DevMode") and Input.IsDown(Key.Control) and Input.WasPressed(Key.T) then
        local speed = mode:GetProperty("DevSpeed") > 1 and 1 or 2
        if mode:SetFloatProperty("DevSpeed", speed) then
            orderNotice, orderTime = string.format("[개발자] %dx 배속", speed), 1.25
        end
    elseif mode:GetProperty("DevMode") and Input.IsDown(Key.Control) and Input.WasPressed(Key.N) then
        local fog = not mode:GetProperty("FogOfWarEnabled")
        if mode:SetBoolProperty("FogOfWarEnabled", fog) then
            orderNotice, orderTime = fog and "[개발자] 전장의 안개 켜짐" or "[개발자] 전장의 안개 꺼짐", 1.25
        end
    elseif mode:GetProperty("DevMode") and Input.IsDown(Key.Control) and Input.WasPressed(Key.G)
        and mode:SetFloatProperty("DevGoldRequest", 1000) then
        orderNotice, orderTime = "[개발자] 골드 +1000", 1.25
        show("GoldText", tostring(mode:GetProperty("Gold")))
    end

    if Input.WasPressed(Key.K) then
        traceEnabled = not traceEnabled
        if traceEnabled then
            selectionTrace(selected)
        else
            show("InputTrace", "")
        end
    end

    local placing = controller:GetProperty("PlacementActive")
    local mapOrder
    if u >= 0 and map then
        local v = Actor:GetProperty("MinimapV")
        local q = Actor:GetProperty("MinimapQuarterTurns") or 0
        local x, y
        if q == 1 then
            x = map.min.x + u * (map.max.x - map.min.x)
            y = map.min.y + v * (map.max.y - map.min.y)
        elseif q == 2 then
            x = map.min.x + v * (map.max.x - map.min.x)
            y = map.max.y - u * (map.max.y - map.min.y)
        elseif q == 3 then
            x = map.max.x - u * (map.max.x - map.min.x)
            y = map.max.y - v * (map.max.y - map.min.y)
        else
            x = map.max.x - v * (map.max.x - map.min.x)
            y = map.min.y + u * (map.max.y - map.min.y)
        end
        if pending == "MinimapRight" or pending == "MinimapAttack" then
            if trainMenu then
                trainMenu = false
            elseif placing then
                controller:SetBoolProperty("PlacementActive", false)
                hideMarks()
            elseif pending == "MinimapRight" and controller:GetProperty("AttackTargeting") then
                controller:SetBoolProperty("AttackTargeting", false)
            else
                local attack = pending == "MinimapAttack"
                if attack then controller:SetBoolProperty("AttackTargeting", false) end
                mapOrder = Vector.new(x, y, map.heightAt(x, y))
                if next(selected) then
                    World.BattlefieldOrders.issuePointerOrder(selected, attack, "Move", mapOrder, nil, pending == "MinimapRight")
                    return true
                end
                if attack or not selectedBuilding or not selectedBuilding:GetProperty("IsBase") then return true end
            end
            if not mapOrder then
                notice, orderNotice = "", ""
                show("Notice", "")
                return true
            end
        elseif World.CenterBattlefieldCamera then
            World.CenterBattlefieldCamera(x, y)
        end
    end
    if inspectedHealth then
        if inspectedHealth:IsValid() and inspectedHealth:GetProperty("LivingEnemy") then
            show("Notice", orderNotice)
            -- 전장 클릭과 부대 호출은 계속 받아 열람을 끝낼 수 있게 한다.
            return pending ~= ""
        end
        clearBuilding()
    end
    if pending == "Denied" then
        Actor:SetStringProperty("BattleCue", "Denied")
        return true
    end
    if not placing and labels.BuildInfo == "CANCEL" then
        notice = ""
    end
    if selectedBuilding and (not selectedBuilding:IsValid() or not selectedBuilding:SetBoolProperty("SelectionRequested", true)) then
        clearBuilding()
    end
    local unitActions = not selectedBuilding and next(selected) ~= nil
    local friendly = selectedBuilding or unitActions
    if pending == "QueueChanged" then
        orderNotice, orderTime = "생산 취소로 골드를 돌려받았습니다.", 1.25
        return true
    end
    if trainMenu then
        local cancel = pending == "Back" or pending == "Build" or Input.WasPressed(Key.MouseRight)
        local selectField = pending == "" and Input.WasPressed(Key.MouseLeft) and Input.GetPointerPosition() ~= nil
        if cancel or selectField then
            trainMenu = false
            orderNotice, notice = "", ""
            show("Notice", "")
            -- 전장 좌클릭은 누른 프레임부터 기존 단일·추가·드래그 선택에 넘긴다.
            return cancel
        end
    end
    if not placing and not trainMenu and selectedBuilding and selectedBuilding:GetProperty("IsBase")
        and (mapOrder or Input.WasPressed(Key.MouseRight)) and not controller:GetProperty("AttackTargeting") then
        local production = selectedBuilding.Owner:GetComponentByClass("UProductionComponent")
        local origin, direction = Input.GetPointerRay()
        if production and (mapOrder or origin) then
            local hit = not mapOrder and hitGround(map, origin, direction)
            local point = mapOrder or (hit and hit.IsHit and hit.Position)
            if Input.IsDown(Key.Shift) then
                production:SetBoolProperty("ClearRally", true)
                orderNotice = "집결지 해제"
            elseif point and production:SetVectorProperty("RallyPoint", point) then
                orderNotice = "집결지 지정"
            else
                orderNotice = "이동할 수 있는 땅을 고르세요."
            end
            orderTime = 1.4
        end
        return true
    end
    if pending == "Build" or pending == "BuildHeal" or pending == "BuildDrone" or pending == "BuildLaser" or pending == "BuildPool" or pending == "BuildTank" or pending == "BuildBuff" then
        orderNotice = ""
        controller:SetBoolProperty("AttackTargeting", false)
        if trainMenu then
            trainMenu = false
        else
            if not placing then
                local towerClass = ({BuildHeal = "ATDHealingTower", BuildDrone = "ATDDroneTower", BuildLaser = "ATDLaserTower", BuildPool = "ATDPoolTower", BuildTank = "ATDTankTower", BuildBuff = "ATDBuffTower"})[pending] or "ATDTower"
                controller:SetStringProperty("RequestedTower", towerClass)
            end
            controller:SetBoolProperty("PlacementActive", not placing)
        end
        notice = ""
        hideMarks()
        return true
    end
    if not placing and friendly and base and (unitActions or selectedBuilding:GetProperty("IsBase")) and Input.WasPressed(Key.X) then
        trainMenu = true
        orderNotice, notice = "", ""
        controller:SetBoolProperty("AttackTargeting", false)
    end
    if pending == "Building" and friendly and not placing then
        local building = selectedBuilding or base
        if building and building:GetProperty("IsBase") then
            controller:SetBoolProperty("AttackTargeting", false)
            trainMenu = true
            notice = ""
        elseif building then
            local ok = building:SetBoolProperty("ActionRequested", true)
            Actor:SetStringProperty("BattleCue", ok and "Confirm" or "Denied")
            notice = building:GetProperty("ActionResult")
        end
        orderNotice = ""
    elseif trainMenu and pending:match("^Train/%d+$") then
        local index = tonumber(pending:match("%d+$"))
        if controller:SetFloatProperty("TrainingRequest", index) then
            ordered = true
            Actor:SetStringProperty("BattleCue", "Confirm")
            orderNotice, notice = "", ""
        else
            Actor:SetStringProperty("BattleCue", "Denied")
            -- 대기열 상태는 다음 프레임에도 다시 확인하므로 일시 알림으로 남기지 않는다.
            local reason = controller:GetProperty("PlacementReason")
            orderNotice = reason == "FULL" and "" or placementMessages[reason] or "지금은 생산할 수 없습니다."
            orderTime = 1.25
        end
        return true
    end
    if trainMenu then
        local prompt = ordered and "" or "유닛 클릭 시 본진에서 생산"
        if base and base:GetProperty("QueueFull") then prompt = placementMessages.FULL end
        show("Notice", orderNotice ~= "" and orderNotice or prompt)
        return true
    end
    if not placing and unitActions and (pending == "AttackMove" or pending == "Stop" or pending == "CoachQuestion") then
        World.BattlefieldOrders.handleTargeting(selected, pending)
    end
    if placing then
        if Input.GetPointerPosition() and Input.WasPressed(Key.MouseRight) then
            controller:SetBoolProperty("PlacementActive", false)
            if traceEnabled then
                show("InputTrace", "건설 취소 / 부대 명령 0건")
            end
            hideMarks()
            notice = ""
        else
            notice = updatePlacement(applySelection)
        end
        if controller:GetProperty("PlacementActive") and notice == "" then
            notice = controller:GetProperty("TowerName") .. " 배치할 칸 클릭 / 우클릭 취소"
        end
        show("Notice", notice)
        return true, true
    end

    if controller:GetProperty("AttackTargeting") then
        orderNotice = ""
        local prompt = World.BattlefieldOrders and World.BattlefieldOrders.questionPrompt()
        show("Notice", prompt or "목적지나 적 클릭 / 우클릭 취소")
    else
        show("Notice", orderNotice ~= "" and orderNotice or notice)
    end
    return pending ~= ""
end

function BeginPlay()
    mode = World.GetGameMode()
    previewModel = World.FindActor("Tower Model Preview")
    World.BattlefieldHUD = {
        handleInput = handleInput,
        refreshSelectionPanel = refreshSelectionPanel,
        clearBuilding = clearBuilding,
        selectBuilding = selectBuilding,
        getSelectedBuilding = function() return selectedBuilding end,
        focusSelection = focusSelection,
        inspectEnemy = inspectEnemy,
        showOrderResult = showOrderResult,
        showOrderFailure = function(message, silent)
            orderNotice, orderTime = message, 1.6
            if not silent then Actor:SetStringProperty("BattleCue", "Denied") end
            show("Notice", orderNotice)
        end,
        selectionTrace = selectionTrace,
        traceOrder = traceOrder,
        isLocked = isLocked
    }
end

-- 위젯 이름별 글꼴. Content/Fonts/<이름>.json을 쓰고, 목록에 없는 텍스트는 기본 글꼴(Pretendard)로 둡니다.
local widgetFonts = {
    RestartButton = "Paperlogy-ExtraBold",
    ResultTitle = "Paperlogy-Black"
}
local fontsApplied = false

-- HUD 위젯은 C++ BeginPlay에서 만들어지므로, 위젯이 생긴 뒤 첫 Tick에 한 번 적용합니다.
local function applyFonts()
    local applied = 0
    for widget, font in pairs(widgetFonts) do
        if Actor:SetWidgetFont(widget, font) then
            applied = applied + 1
        end
    end
    return applied > 0
end

function Tick(dt)
    if not fontsApplied then
        fontsApplied = applyFonts()
    end
    local map = World.BattlefieldMap
    if minimapMap ~= map then
        minimapMap = map
        if map then
            Actor:SetFloatProperty("MinimapGroundZ", map.height)
            Actor:SetVector4Property("MinimapBounds", map.min.x, map.min.y, map.max.x, map.max.y)
            -- 전장이 바뀔 때만 배치된 본진을 찾습니다.
            local allyBase, enemyBase
            for _, building in ipairs(World.FindComponentsByClass("UTDBuildingComponent")) do
                if building:GetProperty("IsBase") then
                    local owner = building.Owner
                    if building:GetProperty("Selectable") then
                        allyBase = owner
                    else
                        local health = owner:GetComponentByClass("UHealthComponent")
                        if health and health:GetProperty("LivingEnemy") then
                            enemyBase = owner
                        end
                    end
                end
            end
            Actor:SetActorProperty("MinimapAllyBase", allyBase)
            Actor:SetActorProperty("MinimapEnemyBase", enemyBase)
        else
            Actor:SetVector4Property("MinimapBounds", 0, 0, 0, 0)
        end
    end

    if orderNotice ~= "" then
        orderTime = orderTime - dt
        if orderTime <= 0 then
            orderNotice = ""
        end
    end
end

function EndPlay()
    hideMarks()
    for _, mark in ipairs({outline, enemyOutline, range, enemyRange}) do
        if mark.actor and mark.actor:IsValid() then
            World.DestroyActor(mark.actor)
        end
    end
    World.BattlefieldHUD = nil
end

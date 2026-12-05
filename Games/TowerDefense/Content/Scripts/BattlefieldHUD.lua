local controller, mode, previewModel
local outline = {name = "Building Outline", mesh = "BuildingOutline", material = "SelectionGreen"}
local enemyOutline = {name = "Inspected Building", mesh = "BuildingOutline", material = "AttackRed"}
local blockedCell = {name = "Blocked Cell", mesh = "BlockedCell", material = "AttackRed"}
local range = {name = "Tower Range", mesh = "TowerRange", material = "SelectionRingGreen"}
local selectedBuilding, selectedAttack
local inspectedHealth, inspectedName
local labels = {}
local notice = ""
local restartError = ""
local orderNotice, orderTime = "", 0
local traceEnabled = false
local minimapMap
local placementHint
local rejectedX, rejectedY, rejectedReason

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
    return building and building:GetProperty("DisplayName")
        or command and command:GetProperty("UnitName") or target:GetName()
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
end

local function focusSelection(x, y)
    local target = selectedBuilding or inspectedHealth
    if not x and target and target:IsValid() then
        local pos = target.Owner:GetActorLocation()
        x, y = pos.x, pos.y
    end

    if x then
        World.CenterBattlefieldCamera(x, y)
        orderNotice = "선택 중심 보기"
    else
        orderNotice = "먼저 유닛이나 건물을 선택하세요"
    end
    orderTime = 1.25
    show("Notice", orderNotice)
end

local function showOrderResult(action, count, target)
    orderNotice = string.format("%s / %d기", action, count)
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
    return table.concat(parts, "   ")
end

local function updateBuilding(building, placing)
    local title = building:GetProperty("DisplayName")
    local action = building:GetProperty("ActionName")
    local cost = building:GetProperty("ActionCost")
    if building:GetProperty("IsBase") then
        if building:GetProperty("CanCycle") then
            title = title .. "   [X] 병종 전환"
        end
        show("UpgradeInfo", "")
        action = string.format("%s 생산\n%d초", action, math.ceil(building:GetProperty("ProductionSeconds")))
    else
        local level = building:GetProperty("Level")
        title = string.format("%s   Lv.%d", title, level)
        if cost >= 0 then
            action = string.format("%s\nLv.%d", action, level + 1)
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
    show("ProductionInfo", string.format("%s 생산 / %d초", building:GetProperty("QueueName"), math.ceil(remaining)))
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
    show("ActionPrice", tostring(cost) .. (affordable and "" or " 부족"))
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

local function showRange(center, radius)
    if radius and radius > 0 then
        showMark(range, center, 2 * radius, 2 * radius)
    else
        hideMark(range)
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
    hideMark(blockedCell)
    hideMark(range)
end

local function showBuildingSelection()
    hidePlacementHint()
    hidePreviewModel()
    hideMark(blockedCell)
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
        hideMark(range)
        return
    end

    local low, high = bounds:GetWorldBounds()
    if not low or low.x >= high.x or low.y >= high.y then
        hideMark(mark)
        hideMark(range)
        return
    end
    local map = World.BattlefieldMap
    local center = Vector.new((low.x + high.x) / 2, (low.y + high.y) / 2, math.max(low.z, map and map.height or low.z))
    -- 외곽선을 피킹 박스 바깥으로 12cm씩 빼서 건물 바닥에 가려지지 않게 한다.
    showMark(mark, center, high.x - low.x + 0.24, high.y - low.y + 0.24)
    if selectedAttack and selectedAttack:IsValid() then
        showRange(owner:GetActorLocation(), selectedAttack:GetProperty("Range"))
    else
        hideMark(range)
    end
end

local function showPreview(center, size, blocked)
    local width = blocked and -size or size
    if not placementHint or placementHint.x ~= center.x or placementHint.y ~= center.y
        or placementHint.z ~= center.z or placementHint.width ~= width then
        Actor:SetVector4Property("PlacementHint", center.x, center.y, center.z, width)
        placementHint = {x = center.x, y = center.y, z = center.z, width = width}
    end
    hideMark(enemyOutline)
    if blocked then
        hideMark(outline)
        hideMark(range)
        hidePreviewModel()
        showMark(blockedCell, center, size, size)
        return
    end
    hideMark(blockedCell)
    showMark(outline, center, size, size)
    if previewModel and previewModel:IsValid() then
        previewModel:SetActorLocation(center)
        previewModel:SetVisible(true)
    end
    showRange(center, controller:GetProperty("TowerPreviewRange"))
end

-- 선택 입력이 끝난 뒤 이번 프레임에 그릴 패널과 명령을 함께 정합니다.
local function refreshSelectionPanel(selected)
    if not mode or not mode:IsValid() or not controller or not controller:IsValid() then
        return
    end

    local locked = isLocked()
    local placing = controller:GetProperty("PlacementActive")
    if locked then
        hideMarks()
    elseif not placing then
        showBuildingSelection()
    end
    local unitActions = not locked and not placing and not inspectedHealth and not selectedBuilding and next(selected) ~= nil
    local building, action
    if not locked and selectedBuilding then
        building = selectedBuilding
        action = updateBuilding(building, placing)
    else
        local title = ""
        if not locked and inspectedHealth then
            title = string.format("%s   HP %.0f / %.0f", inspectedName,
                math.ceil(inspectedHealth:GetProperty("HP")), math.ceil(inspectedHealth:GetProperty("MaxHP")))
        end
        show("BuildingInfo", title)
        show("UpgradeInfo", "")
        if unitActions then
            building = getProductionBuilding()
            if building then
                action = string.format("%s 생산\n%d초", building:GetProperty("ActionName"), math.ceil(building:GetProperty("ProductionSeconds")))
            end
        end
    end

    local gold = mode:GetProperty("Gold")
    show("TowerSelected", not locked and selectedBuilding ~= nil and not selectedBuilding:GetProperty("IsBase"))
    showBuildingAction(building, not placing and action, gold)
    show("UnitActionsVisible", unitActions)
    -- 치유탑 건설은 경비탑 왼쪽 칸(8번)입니다. 건물 동작(생산·강화)이 그 칸을 쓰는 동안과 설치 중에는 숨깁니다.
    local healCost = controller:GetProperty("HealTowerCost")
    local actionCost = building and building:GetProperty("ActionCost")
    local slotTaken = action and actionCost and actionCost >= 0
    if locked or inspectedHealth or placing or slotTaken or healCost < 0 then
        show("HealBuildInfo", "")
        show("HealBuildPrice", "")
    else
        local affordable = gold >= healCost
        show("HealBuildInfo", controller:GetProperty("HealTowerName") .. " 건설")
        show("HealBuildPrice", tostring(healCost) .. (affordable and "" or " 부족"))
        show("HealBuildEnabled", affordable)
    end
    -- 벌레탑 건설은 치유탑 왼쪽 칸(7번)입니다. 다른 버튼과 겹치지 않으므로 설치 중에만 숨깁니다.
    local droneCost = controller:GetProperty("DroneTowerCost")
    if locked or inspectedHealth or placing or droneCost < 0 then
        show("DroneBuildInfo", "")
        show("DroneBuildPrice", "")
    else
        local affordable = gold >= droneCost
        show("DroneBuildInfo", controller:GetProperty("DroneTowerName") .. " 건설")
        show("DroneBuildPrice", tostring(droneCost) .. (affordable and "" or " 부족"))
        show("DroneBuildEnabled", affordable)
    end
    -- 레이저탑 건설은 경비탑 바로 위 칸(6번)입니다. 다른 버튼과 겹치지 않으므로 설치 중에만 숨깁니다.
    local laserCost = controller:GetProperty("LaserTowerCost")
    if locked or inspectedHealth or placing or laserCost < 0 then
        show("LaserBuildInfo", "")
        show("LaserBuildPrice", "")
    else
        local affordable = gold >= laserCost
        show("LaserBuildInfo", controller:GetProperty("LaserTowerName") .. " 건설")
        show("LaserBuildPrice", tostring(laserCost) .. (affordable and "" or " 부족"))
        show("LaserBuildEnabled", affordable)
    end
    -- 장판탑 건설은 레이저탑 왼쪽 칸(5번)입니다. 다른 버튼과 겹치지 않으므로 설치 중에만 숨깁니다.
    local poolCost = controller:GetProperty("PoolTowerCost")
    if locked or inspectedHealth or placing or poolCost < 0 then
        show("PoolBuildInfo", "")
        show("PoolBuildPrice", "")
    else
        local affordable = gold >= poolCost
        show("PoolBuildInfo", controller:GetProperty("PoolTowerName") .. " 건설")
        show("PoolBuildPrice", tostring(poolCost) .. (affordable and "" or " 부족"))
        show("PoolBuildEnabled", affordable)
    end
    if locked or inspectedHealth then
        show("BuildInfo", "")
        show("BuildPrice", "")
    elseif placing then
        show("BuildInfo", "건설 취소")
        show("BuildPrice", "")
        show("BuildEnabled", true)
    else
        local cost = controller:GetProperty("TowerCost")
        local affordable = cost < 0 or gold >= cost
        show("BuildInfo", controller:GetProperty("TowerName") .. " 건설")
        show("BuildPrice", cost < 0 and "" or tostring(cost) .. (affordable and "" or " 부족"))
        show("BuildEnabled", affordable)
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
        return "전장 밖"
    end

    local size = controller:GetProperty("GridCellSize")
    if size <= 0 then
        hideMarks()
        return "격자 정보 대기"
    end
    local ox, oy = controller:GetProperty("GridOriginX"), controller:GetProperty("GridOriginY")
    local x = ox + (math.floor((hit.Position.x - ox) / size) + 0.5) * size
    local y = oy + (math.floor((hit.Position.y - oy) / size) + 0.5) * size
    -- 커서가 셀 가장자리에 있어도 미리보기와 요청은 셀 중심의 지면 높이를 쓴다.
    local center = hitGround(map, Vector.new(x, y, origin.z), Vector.new(0, 0, -1))
    if not center or not center.IsHit then
        hideMarks()
        return "전장 밖"
    end
    local z = center.Position.z
    if x ~= rejectedX or y ~= rejectedY then
        rejectedX, rejectedY, rejectedReason = nil, nil, nil
    end

    local valid = controller:SetVector4Property("PlacementCell", x, y, z, 0)
    local position = Vector.new(x, y, z)
    if not valid then
        showPreview(position, size, true)
        return controller:GetProperty("PlacementReason")
    end
    if Input.WasPressed(Key.MouseLeft) then
        if controller:SetVector4Property("PlacementCell", x, y, z, 1) then
            hideMarks()
            local tower = controller:GetActorProperty("PlacedTower")
            if tower then
                applySelection({})
                selectBuilding(tower)
            end
            return ""
        end
        rejectedX, rejectedY = x, y
        rejectedReason = controller:GetProperty("PlacementReason")
    end
    showPreview(position, size, rejectedReason ~= nil)
    return rejectedReason or ""
end

-- 선택 스크립트가 먼저 호출해 건설 취소와 같은 프레임에 일반 명령이 나가는 것을 막는다.
local function handleInput(selected, handleCardAction, applySelection)
    -- HUD는 월드가 첫 컨트롤러를 등록하기 전에 시작될 수 있다.
    if not controller or not controller:IsValid() then
        controller = World.GetPlayerController()
    end
    if not controller or not controller:IsValid() or not mode or not mode:IsValid() then
        return false
    end

    local pending = Actor:GetProperty("PendingAction")
    if pending ~= "" then
        Actor:SetStringProperty("PendingAction", "")
    end

    local gold = mode:GetProperty("Gold")
    local wave = mode:GetProperty("CurrentWave")
    local waveText = "Wave 대기"
    if wave >= 0 then
        waveText = string.format("Wave %d%s", wave, mode:GetProperty("WaveActive") and "" or " 완료")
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
            restartError = World.OpenScene(scene) and "" or "전장을 다시 열 수 없습니다"
        end
        show("Notice", restartError)
        show("ResultTitle", victory and "승리" or "패배")
        show("ResultReason", victory and "적 본진 파괴" or "아군 본진 파괴")
        return true, true
    end

    updateProduction(getProductionBuilding())

    if Input.WasPressed(Key.K) then
        traceEnabled = not traceEnabled
        if traceEnabled then
            selectionTrace(selected)
        else
            show("InputTrace", "")
        end
    end

    local placing = controller:GetProperty("PlacementActive")
    if inspectedHealth then
        if inspectedHealth:IsValid() and inspectedHealth:GetProperty("LivingEnemy") then
            show("Notice", orderNotice)
            -- 전장 클릭과 부대 호출은 계속 받아 열람을 끝낼 수 있게 한다.
            return pending ~= ""
        end
        clearBuilding()
    end
    if not placing and labels.BuildInfo == "건설 취소" then
        notice = ""
    end
    if not placing and (pending == "CardPage" or pending:match("^SelectUnit/") or pending:match("^SelectType/")) then
        controller:SetBoolProperty("AttackTargeting", false)
        handleCardAction(pending)
    elseif pending == "Build" or pending == "BuildHeal" or pending == "BuildDrone" or pending == "BuildLaser" or pending == "BuildPool" then
        orderNotice = ""
        controller:SetBoolProperty("AttackTargeting", false)
        rejectedX, rejectedY, rejectedReason = nil, nil, nil
        if placing then
            -- 설치 중에는 경비탑 칸이 "건설 취소"이고 치유탑 칸은 숨어 있습니다.
            controller:SetBoolProperty("PlacementActive", false)
        else
            local towerClass = ({BuildHeal = "ATDHealingTower", BuildDrone = "ATDDroneTower", BuildLaser = "ATDLaserTower", BuildPool = "ATDPoolTower"})[pending] or "ATDTower"
            controller:SetStringProperty("RequestedTower", towerClass)
            controller:SetBoolProperty("PlacementActive", true)
        end
        placing = controller:GetProperty("PlacementActive")
        notice = ""
    end

    if selectedBuilding and (not selectedBuilding:IsValid() or not selectedBuilding:SetBoolProperty("SelectionRequested", true)) then
        clearBuilding()
    end
    if not placing and selectedBuilding and selectedBuilding:GetProperty("CanCycle") and Input.WasPressed(Key.X) then
        selectedBuilding:SetBoolProperty("CycleRequested", true)
    end
    local unitActions = not placing and not selectedBuilding and next(selected) ~= nil
    if pending == "Building" and not placing then
        local actionBuilding = selectedBuilding or (unitActions and getProductionBuilding())
        if actionBuilding then
            actionBuilding:SetBoolProperty("ActionRequested", true)
            notice = actionBuilding:GetProperty("ActionResult")
            orderNotice = ""
        end
    end
    if unitActions and (pending == "AttackMove" or pending == "Stop") then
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
        show("Notice", controller:GetProperty("PlacementActive") and notice == ""
            and string.format("%s %d골드   좌클릭 설치 / 우클릭 취소",
                controller:GetProperty("TowerName"), controller:GetProperty("TowerCost"))
            or notice)
        return true, true
    end

    if controller:GetProperty("AttackTargeting") then
        orderNotice = ""
        show("Notice", "적 또는 지면 클릭   우클릭/Esc 취소")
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
        focusSelection = focusSelection,
        inspectEnemy = inspectEnemy,
        showOrderResult = showOrderResult,
        selectionTrace = selectionTrace,
        traceOrder = traceOrder,
        isLocked = isLocked
    }
end

-- 위젯 이름별 글꼴. Content/Fonts/<이름>.json을 쓰고, 목록에 없는 텍스트는 기본 글꼴(Pretendard)로 둡니다.
local widgetFonts = {
    RestartButton = "Paperlogy-ExtraBold",
    ResultTitle = "Paperlogy-Black",
    CardPage = "BebasNeue"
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

    local u = Actor:GetProperty("MinimapU")
    if u >= 0 then
        if map and World.CenterBattlefieldCamera and not isLocked() then
            local v = Actor:GetProperty("MinimapV")
            World.CenterBattlefieldCamera(map.max.x - v * (map.max.x - map.min.x),
                map.min.y + u * (map.max.y - map.min.y))
        end
        Actor:SetFloatProperty("MinimapU", -1)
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
    for _, mark in ipairs({outline, enemyOutline, blockedCell, range}) do
        if mark.actor and mark.actor:IsValid() then
            World.DestroyActor(mark.actor)
        end
    end
    World.BattlefieldHUD = nil
end

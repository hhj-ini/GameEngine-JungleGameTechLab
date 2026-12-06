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

local function footprint(target)
    local pos = target:GetActorLocation()
    local capsule = target:GetComponentByClass("UCapsuleComponent")
    local bounds = capsule or target:GetComponentByName("Selection Bounds") or target:GetComponentByClass("UPrimitiveComponent")
    if bounds then
        local low, high = bounds:GetWorldBounds()
        if low then
            if capsule then pos = Vector.new(pos.x, pos.y, low.z) end
            return pos, high.x - low.x, high.y - low.y
        end
    end
    return pos, 0, 0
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
        local feet, width, depth = footprint(target)
        if marker then
            marker:SetActorLocation(feet)
        else
            local scale = math.max(1.5, width, depth)
            local pose = Transform.new()
            pose.Location = feet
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

    local feet, width, depth = footprint(target)
    if hoverMarker and hoverMarker:IsValid() and hoverTargetID == target.UUID then
        hoverMarker:SetActorLocation(feet)
        return
    end

    -- 사각 본진의 모서리까지 드러나도록 원본 링 지름(2.36m)을 피킹 박스의 대각선에 맞춘다.
    local scale = math.max(1.5, math.sqrt(width * width + depth * depth)) * 1.12 / 2.36
    local pose = Transform.new()
    pose.Location = feet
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
    local map = World.BattlefieldMap
    if map and map.ground:IsValid() and map.isGround(target) then
        return "Move", hit.Position
    end
    return nil, target
end

local function reportOrder(action, count, target, sound)
    if World.BattlefieldHUD then
        World.BattlefieldHUD.showOrderResult(action, count, target, sound)
    elseif sound then
        Audio.PlaySound(sound, 0.8, "Voice")
    end
end

-- M6 진형 1단계 (B): 여러 명에게 이동을 내리면 한 점에 몰리지 않게 목적지 주변에 인원수만큼 자리를 만들어 나눠 줍니다.
-- 언리얼 엔진에는 진형 기능이 없어서 직접 만듭니다. 자리 배정은 2단계(improveAssignment)에서 이동 거리 합이 짧아지게 다듬습니다.
-- 목적지 target을 가운데로, 무리가 걸어가는 방향(facing)을 앞으로 하는 격자 자리를 count개 만듭니다.
-- 예: 4명, 앞 = +X → 2열 2줄, 자리 = target + (앞 ±0.6, 옆 ±0.6).
-- 예: 5명 → 3열 2줄, 앞줄 3명, 뒷줄 2명(가운데 정렬).
local function makeFormationSlots(target, count, facingX, facingY, spacing)
    local cols = math.ceil(math.sqrt(count))
    local rows = math.ceil(count / cols)
    -- 옆(오른쪽) 방향 = 앞 방향을 +90° 돌린 것입니다. 예: 앞 (1, 0) → 옆 (0, 1).
    local rightX, rightY = -facingY, facingX
    local slots = {}
    for i = 0, count - 1 do
        local row = math.floor(i / cols)
        local col = i % cols
        local inRow = (row == rows - 1) and (count - row * cols) or cols
        local side = (col - (inRow - 1) / 2) * spacing     -- 가운데 0, 왼쪽 음수, 오른쪽 양수
        local ahead = ((rows - 1) / 2 - row) * spacing     -- 앞줄 양수, 뒷줄 음수
        local x = target.x + facingX * ahead + rightX * side
        local y = target.y + facingY * ahead + rightY * side
        local slot = Vector.new(x, y, target.z)
        -- 자리가 벽이나 NavMesh 밖이면 목적지 쪽에서 닿는 가장 가까운 점으로 당깁니다. 그것도 없으면 목적지 그대로.
        slots[#slots + 1] = World.FindReachableNavigationPoint(target, slot) or target
    end
    return slots
end

local function distance2D(a, b)
    local dx, dy = a.x - b.x, a.y - b.y
    return math.sqrt(dx * dx + dy * dy)
end

-- M6 진형 2단계 (B): 두 유닛의 자리를 바꿨을 때 이동 거리 합이 줄면 바꿉니다. 더 줄일 쌍이 없을 때까지 반복합니다.
-- 예: A (0,0)→자리 (10,1) 10.05m, B (0,1)→자리 (10,0) 10.05m, 합 20.1m (길이 엇갈림)
--     바꾸면 A→(10,0) 10m, B→(10,1) 10m, 합 20m → 바꿈. 거리 합이 가장 짧으면 두 길이 엇갈리지 않습니다.
-- 단순화: 가장 좋은 배정(헝가리안 알고리즘)은 아니고, 두 명씩 바꿔 보는 개선입니다. 10~20명이면 거의 같은 결과입니다.
local function improveAssignment(positions, slots, order)
    for _ = 1, 20 do -- 보통 2~3번이면 더 바꿀 쌍이 없습니다. 무한 반복을 막는 상한입니다.
        local swapped = false
        for i = 1, #order - 1 do
            for k = i + 1, #order do
                local current = distance2D(positions[i], slots[order[i]]) + distance2D(positions[k], slots[order[k]])
                local exchanged = distance2D(positions[i], slots[order[k]]) + distance2D(positions[k], slots[order[i]])
                if exchanged < current - 0.01 then
                    order[i], order[k] = order[k], order[i]
                    swapped = true
                end
            end
        end
        if not swapped then
            break
        end
    end
end

-- 선택된 유닛마다 자리를 하나씩 줍니다. 돌려주는 표: 유닛 id → 자리.
local function assignFormationSlots(selected, target)
    local ids = {}
    local positions = {}
    local centerX, centerY = 0, 0
    local spacing = 1.2
    for id, unit in pairs(selected) do
        if unit.command:IsValid() then
            local pos, width, depth = footprint(unit.command.Owner)
            -- 회전한 캡슐의 월드 경계가 넓어져도 최대 지름 1.3m에 여유 0.2m면 충분하다.
            spacing = math.min(1.5, math.max(spacing, width + 0.2, depth + 0.2))
            ids[#ids + 1] = id
            centerX, centerY = centerX + pos.x, centerY + pos.y
        end
    end
    if #ids <= 1 then
        return nil -- 한 명이면 목적지 그대로
    end
    table.sort(ids) -- 같은 선택이면 매번 같은 순서가 되게 합니다.
    for i, id in ipairs(ids) do
        positions[i] = selected[id].command.Owner:GetActorLocation()
    end

    -- 앞 방향 = 무리 중심 → 목적지. 예: 중심 (0, 0), 목적지 (6, 8) → (0.6, 0.8).
    centerX, centerY = centerX / #ids, centerY / #ids
    local dx, dy = target.x - centerX, target.y - centerY
    local length = math.sqrt(dx * dx + dy * dy)
    if length < 0.01 then
        dx, dy, length = 1, 0, 1
    end
    local slots = makeFormationSlots(target, #ids, dx / length, dy / length, spacing)

    -- order[i] = i번째 유닛이 갈 자리 번호. 처음엔 순서대로 주고 교환으로 다듬습니다.
    local order = {}
    for i = 1, #ids do
        order[i] = i
    end
    improveAssignment(positions, slots, order)

    -- before: 교환 전 자리(디버그 비교용), result: 교환 후 자리(실제 목적지)
    local result, before = {}, {}
    local beforeTotal, afterTotal = 0, 0
    for i, id in ipairs(ids) do
        before[id] = slots[i]
        result[id] = slots[order[i]]
        beforeTotal = beforeTotal + distance2D(positions[i], slots[i])
        afterTotal = afterTotal + distance2D(positions[i], slots[order[i]])
    end
    print(string.format("[Formation] %d units, total move %.1fm -> %.1fm after swaps", #ids, beforeTotal, afterTotal))
    return result, before
end

-- M6 디버그 (B): 진형 명령마다 유닛에 교환 전(빨강)·후(초록) 자리를 넘겨 바닥에 선으로 그립니다. C 키로 켜고 끕니다.
local function showFormationDebug(selected, slots, before)
    for id, unit in pairs(selected) do
        if unit.command:IsValid() then
            local debug = unit.command.Owner:GetComponentByClass("UFormationDebugComponent")
            if debug and debug:IsValid() then
                if slots and slots[id] then
                    debug:SetVectorProperty("BeforeSlot", before[id])
                    debug:SetVectorProperty("AfterSlot", slots[id])
                else
                    debug:SetBoolProperty("ClearLines", true)
                end
            end
        end
    end
end

local function toggleFormationDebug()
    for _, debug in ipairs(World.FindComponentsByClass("UFormationDebugComponent")) do
        debug:SetBoolProperty("ShowLines", not debug:GetProperty("ShowLines"))
    end
end

-- RVO 회피 디버그 선(검정 원래 방향, 파랑 꺾은 방향, 자홍 부딪힐 뻔한 상대)을 R 키로 켜고 끕니다. (B)
local function toggleAvoidanceDebug()
    for _, debug in ipairs(World.FindComponentsByClass("UAvoidanceDebugComponent")) do
        debug:SetBoolProperty("ShowLines", not debug:GetProperty("ShowLines"))
    end
end

-- 유닛 머리 위 상태 글자(Move, Attack, Dead ...)를 H 키(Head)로 켜고 끕니다. 기본은 숨김입니다. (B)
local stateTextVisible = false
local function toggleStateText()
    stateTextVisible = not stateTextVisible
    for _, text in ipairs(World.FindComponentsByClass("UBillboardTextComponent")) do
        if text.Name == "StateText" then
            text:SetHiddenInGame(not stateTextVisible)
        end
    end
end

-- 우클릭 이동 명령 소리입니다. 유닛마다가 아니라 명령 한 번에 한 번만 냅니다(RTS의 "명령 확인" 소리). (B)
-- 대답 소리 (스타크래프트처럼 "부대 하나에 목소리 하나")
-- 대표 = 선택 목록에서 가장 먼저 고른 유닛(BattlefieldSelection이 매긴 order가 가장 작은 유닛). 늘 같은 유닛이 대답합니다.
-- 예: 페페 3을 고른 뒤 Shift로 포도 2를 더함 → 대표는 계속 먼저 고른 페페 → 이동하면 페페 소리 하나.
local moveOrderSound = "Audio/Move.wav"
local selectVoiceVolume = 0.7
local selectVoiceCooldown = 0.5   -- 같은 대표를 연달아 클릭하면 이 시간(초) 안에는 다시 내지 않습니다.
local selectVoiceRemaining, lastSelectLeader = 0, nil

local function pickLeader(selected)
    local leader, leaderOrder
    for _, unit in pairs(selected) do
        local owner = unit.command:IsValid() and unit.command.Owner
        local order = unit.order or math.huge
        if owner and owner:IsValid() and (not leaderOrder or order < leaderOrder) then
            leader, leaderOrder = owner, order
        end
    end
    return leader
end

local function nonEmpty(text)
    return text and text ~= "" and text or nil
end

-- 대표의 이동 소리를 냅니다. 대표가 걷는 동안 스스로 소리를 내는 유닛(MoveLoopSound, 고양이)이면 명령 소리는 없습니다(nil).
-- 대표에게 이동 소리가 없으면(피카츄 등) 공용 Move.wav입니다.
local function pickMoveSound(selected)
    local leader = pickLeader(selected)
    if not leader then
        return nil
    end
    local sound = nonEmpty(leader:GetProperty("MoveSound"))
    if sound then
        return sound
    end
    return not nonEmpty(leader:GetProperty("MoveLoopSound")) and moveOrderSound or nil
end

-- 선택이 바뀌면 대표가 등장 소리로 대답합니다(스타의 "What" 대사를 등장 소리로 대신 씀). 대답 종류(Voice)라 이전 대답은 끊깁니다.
local function playSelectVoice(selected)
    local leader = pickLeader(selected)
    if not leader then
        lastSelectLeader = nil
        return
    end
    if leader.UUID == lastSelectLeader and selectVoiceRemaining > 0 then
        return
    end
    local sound = nonEmpty(leader:GetProperty("SpawnSound"))
    if sound then
        Audio.PlaySound(sound, selectVoiceVolume, "Voice")
    end
    lastSelectLeader, selectVoiceRemaining = leader.UUID, selectVoiceCooldown
end

local function issuePointerOrder(selected, attackMove, kind, target, health)
    local destinationProperty = attackMove and "AttackMoveDestination" or "MoveDestination"
    local issued = 0
    local slots, beforeSlots = nil, nil
    if kind ~= "Attack" then
        slots, beforeSlots = assignFormationSlots(selected, target)
    end
    showFormationDebug(selected, slots, beforeSlots)
    for id, unit in pairs(selected) do
        if unit.command:IsValid() then
            if kind == "Attack" then
                if unit.command:SetActorProperty("AttackTarget", target) then
                    focusByUnit[id] = {command = unit.command, health = unit.health, target = target, targetHealth = health}
                    issued = issued + 1
                end
            elseif unit.command:SetVectorProperty(destinationProperty, (slots and slots[id]) or target) then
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
            reportOrder(attackMove and "공격 이동" or "이동", issued, nil, not attackMove and pickMoveSound(selected))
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

local questionTargeting = false
local questionHint
local function questionCooldown(selected)
    local remaining
    for _, unit in pairs(selected) do
        if unit.command:IsValid() and unit.command:GetProperty("HasQuestionCommand") then
            local seconds = unit.command:GetProperty("QuestionCooldown")
            remaining = remaining and math.min(remaining, seconds) or seconds
        end
    end
    return remaining
end

local function handleTargeting(selected, command)
    local controller = World.GetPlayerController()
    if not controller then
        return false
    end

    local targeting = controller:GetProperty("AttackTargeting")
    if not targeting then questionTargeting = false end
    if not next(selected) or (questionTargeting and questionCooldown(selected) == nil) then
        questionTargeting = false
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
            reportOrder("정지", issued)
        end
        return true
    end

    if command == "CoachQuestion" or Input.WasPressed(Key.Q) then
        local remaining = questionCooldown(selected)
        if remaining ~= nil then
            if remaining > 0 then
                World.BattlefieldHUD.showQuestionFailure(string.format("질문 스턴 재사용까지 %d초", math.ceil(remaining)))
            else
                questionHint = "7m 안의 적 클릭 (우클릭 취소)"
                questionTargeting = controller:SetBoolProperty("AttackTargeting", true)
            end
            return true
        end
    end
    if command == "AttackMove" or Input.WasPressed(Key.A) then
        questionTargeting = false
        targeting = controller:SetBoolProperty("AttackTargeting", true)
        if command == "AttackMove" then
            return true
        end
    end
    if not targeting then
        return false
    end
    local x, y = Input.GetPointerPosition()
    if x then
        if Input.WasPressed(Key.MouseRight) then
            controller:SetBoolProperty("AttackTargeting", false)
        elseif Input.WasPressed(Key.MouseLeft) then
            local kind, target, health = pickOrderTarget()
            if questionTargeting then
                local issued = 0
                for _, unit in pairs(selected) do
                    if kind == "Attack" and unit.command:IsValid() and unit.command:GetProperty("HasQuestionCommand")
                        and unit.command:SetActorProperty("AttackTarget", target) then issued = issued + 1 end
                end
                if issued == 0 then
                    questionHint = kind == "Attack" and not target:GetComponentByClass("UTDBuildingComponent")
                        and "코치를 적에게 더 가까이 옮겨 주세요"
                        or "적 유닛을 클릭하세요"
                    World.BattlefieldHUD.showQuestionFailure(questionHint)
                    return true
                end
                reportOrder("질문 스턴 시전", issued)
            elseif kind then
                issuePointerOrder(selected, true, kind, target, health)
            end
            controller:SetBoolProperty("AttackTargeting", false)
        elseif questionTargeting then
            local kind, target = pickOrderTarget()
            local enemy = kind == "Attack" and not target:GetComponentByClass("UTDBuildingComponent")
            return true, "Attack", x, y, enemy and target or nil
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
        questionCooldown = questionCooldown,
        questionPrompt = function() return questionTargeting and questionHint end,
        handlePointer = handlePointer, showCursor = showCursor,
        handleTargeting = handleTargeting, updateFocusMarkers = updateFocusMarkers,
        playSelectVoice = playSelectVoice
    }
end

function Tick(dt)
    selectVoiceRemaining = math.max(0, selectVoiceRemaining - dt)
    if Input.WasPressed(Key.C) then
        toggleFormationDebug()
    end
    if Input.WasPressed(Key.R) then
        toggleAvoidanceDebug()
    end
    if Input.WasPressed(Key.H) then
        toggleStateText()
    end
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

-- 단일 선택 상태는 유닛의 UCommandableComponent에 기록한다.
local selected, commandable, ring

local function clearSelection()
    if commandable and commandable:IsValid() then
        commandable:SetBoolProperty("Selected", false)
    end

    selected, commandable = nil, nil
    if ring and ring:IsValid() then
        ring:SetVisible(false)
    end
end

local function selectUnderPointer()
    local origin, direction = Input.GetPointerRay()
    if not origin then
        return
    end

    -- 링은 지면에 놓인 표시이므로 선택 판정에서 제외한다.
    local target = World.Raycast(origin, direction, ring).Actor
    if target and selected and target.UUID == selected.UUID then
        return
    end

    clearSelection()

    local candidate = target and target:GetComponentByClass("UCommandableComponent")
    if candidate and candidate:SetBoolProperty("Selected", true) then
        selected, commandable = target, candidate
        if ring then
            ring:SetVisible(true)
        end
    end
end

function BeginPlay()
    ring = World.FindActor("Selection Ring")
end

function Tick(dt)
    if ring and not ring:IsValid() then
        ring = nil
    end

    if selected and not commandable:IsValid() then
        clearSelection()
    end

    if Input.WasPressed(Key.MouseLeft) then
        selectUnderPointer()
    end

    if selected and ring then
        ring:SetActorLocation(selected:GetActorLocation())
    end
end

function EndPlay()
    clearSelection()
end

-- 캐릭터 테스트 맵(Maps/CharacterTest.masset) 전용: 고른 유닛의 애니·소리를 키로 하나씩 틀어 본다. (B)
-- 아무도 안 골랐으면 맵의 모든 유닛에 한꺼번에 튼다. 선택·우클릭 이동은 원래 전장 스크립트가 그대로 한다(이동 소리·걷기 확인).
--   Q 공격 (애니 + 공격 소리)      W 피격 (애니)
--   E 죽음 (래그돌 유닛은 래그돌, 아니면 죽음 애니)   K 진짜 죽이기
--   D 등장 소리                    V 제자리 걷기 반복 (+ 이동 소리)
--   Z 서기로 되돌리기              X 맵 다시 불러오기 (죽은 유닛 되살리기)
--   마우스 휠 줌 인/아웃 (렌즈 초점거리를 바꿈. 카메라 위치는 전장 카메라 스크립트가 그대로 맡는다)

local actions = {
    {key = Key.Q, action = "Attack"},
    {key = Key.W, action = "Hit"},
    {key = Key.E, action = "Death"},
    {key = Key.K, action = "Kill"},
    {key = Key.D, action = "Spawn"},
    {key = Key.V, action = "Walk"},
    {key = Key.Z, action = "Idle"},
}

local function targets()
    local all, chosen = {}, {}
    for _, command in ipairs(World.FindComponentsByClass("UCommandableComponent")) do
        local owner = command:IsValid() and command.Owner
        if owner and owner:IsValid() then
            all[#all + 1] = owner
            if command:GetProperty("Selected") == true then
                chosen[#chosen + 1] = owner
            end
        end
    end
    return #chosen > 0 and chosen or all
end

function BeginPlay()
    print("[CharacterTest] Q 공격 / W 피격 / E 죽음 애니 / K 진짜 죽이기 / D 등장 소리 / V 걷기 / Z 서기 / X 다시 불러오기 / 휠 줌")
end

-- 휠 한 칸에 초점거리 ×1.2. 예: 35mm → 휠 위로 3칸 → 60mm(약 1.7배 확대). 8~300mm 사이.
local function zoom()
    local wheel = Input.GetMouseWheel()
    if wheel == 0 then return end
    local lens = Actor:GetComponentByClass("UCameraComponent")
    if not lens or not lens:IsValid() then return end
    local focal = lens:GetFocalLength() * (1.2 ^ wheel)
    lens:SetFocalLength(math.max(8, math.min(focal, 300)))
end

function Tick(dt)
    zoom()
    if Input.WasPressed(Key.X) then
        World.OpenScene(World.GetScenePath())
        return
    end

    for _, entry in ipairs(actions) do
        if Input.WasPressed(entry.key) then
            local count = 0
            for _, unit in ipairs(targets()) do
                if unit:SetStringProperty("PreviewAction", entry.action) then
                    count = count + 1
                end
            end
            print(string.format("[CharacterTest] %s -> %d units", entry.action, count))
        end
    end
end

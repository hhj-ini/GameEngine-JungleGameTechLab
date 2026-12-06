-- 파티클·사운드 시험 맵(Maps/Test_FXSound.masset) 전용: 키를 눌러 이펙트와 소리 규칙을 직접 확인한다. (B)
--   1~9   받침대 이펙트 + 그 소리 (1 등장, 2 피격, 3 죽음, 4~9 캐릭터 공격)
--   0     공격 이펙트 6개 한꺼번에
--   Q     같은 소리 파일 10번 요청 → 1번만 (같은 파일 상한 1)
--   W     서로 다른 전투 소리 9개 → 6개만 (전투 종류 상한 6)
--   E     클릭 응답(Reply) 3개를 0.4초 간격으로 → 앞 응답이 끊기고 마지막만 남음 (대사·응답 합쳐 1개, 응답은 끊고 들어감)
--   R     전투 소리를 가득 채운 뒤 본진 경보 → 경보는 우선순위가 가장 높아 들림
--   Z X C 화면 중앙에서 5m / 27.5m / 45m 떨어진 기둥에서 같은 소리 → 100% / 50% / 무음
--   Space 맵 다시 불러오기
-- 몇 개가 실제로 났는지는 로그의 "Play ... (N voices now)"와 "Skip ..." 줄로 확인한다.

local PEDESTALS = {   -- 받침대 순서 = 숫자 키. y는 맵 생성기와 같은 값(-7.2 + i * 1.8)
    {name = "등장",     effect = "Particles/PS_UnitSpawn.masset",  sound = "Audio/Spawn.wav",              height = 0.45},
    {name = "피격",     effect = "Particles/PS_UnitHit.masset",    sound = "Audio/Pepe_Hit.wav",           height = 1.0},
    {name = "죽음",     effect = "Particles/PS_UnitDeath.masset",  sound = "Audio/Dead.wav",               height = 0.45},
    {name = "피카츄",   effect = "Particles/PS_FX_Pikachu.masset", sound = "Audio/Attack_Thunder.wav",     height = 1.0},
    {name = "페페",     effect = "Particles/PS_FX_Pepe.masset",    sound = "Audio/Pepe_Attack_2.wav",      height = 1.0},
    {name = "포도",     effect = "Particles/PS_FX_Grape.masset",   sound = "Audio/Grape_Move_Attack.wav",  height = 1.0},
    {name = "고양이",   effect = "Particles/PS_FX_Cat.masset",     sound = "Audio/Cat_Move_Attack.wav",    height = 1.0},
    {name = "히토리",   effect = "Particles/PS_FX_Hitori.masset",  sound = "Audio/Hitori_Attack.wav",      height = 1.0},
    {name = "치이카와", effect = "Particles/PS_FX_Chiikawa.masset", sound = "Audio/Chiwi_Spawn_Attack.wav", height = 1.0},
}
local DIGITS = {Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4, Key.Digit5, Key.Digit6, Key.Digit7, Key.Digit8, Key.Digit9}
local DISTANCE = {   -- 화면 중앙(카메라 정면이 높이 1m 땅에 닿는 점 ≈ (3.3, 0))에서 떨어진 기둥
    {key = Key.Z, label = "5m → 100%",    at = Vector(8.0, 3.0, 1.0)},
    {key = Key.X, label = "27.5m → 50%",  at = Vector(25.7, 16.0, 1.0)},
    {key = Key.C, label = "45m → 무음",    at = Vector(39.8, 26.0, 1.0)},
}
local VOICES = {"Audio/Pepe_Spawn.wav", "Audio/Grape_Spawn.wav", "Audio/Hitori_Spawn.wav"}

local effects = {}   -- 띄운 파티클: {actor, left}. 3초 뒤 지운다.
local queue = {}     -- 나중에 할 일: {left, run}
local clock = 0

local function pedestalLocation(index, height)
    return Vector(0.0, -7.2 + (index - 1) * 1.8, height)
end

local function spawnEffect(path, location)
    local actor = World.SpawnParticle(path, location)
    if actor then
        effects[#effects + 1] = {actor = actor, left = 3.0}
    end
end

local function firePedestal(index, withSound)
    local p = PEDESTALS[index]
    spawnEffect(p.effect, pedestalLocation(index, p.height))
    if withSound then
        Audio.PlaySound(p.sound, 1.0, "Combat")
    end
end

local function later(seconds, run)
    queue[#queue + 1] = {left = seconds, run = run}
end

local function fillCombat()
    for index = 1, #PEDESTALS do
        Audio.PlaySound(PEDESTALS[index].sound, 1.0, "Combat")
        firePedestal(index, false)
    end
end

function BeginPlay()
    print("[FXSoundTest] 1~9 이펙트 / 0 공격 6개 / Q 같은 소리 10번 / W 전투 9개 / E 대답 끊기 / R 경보 / Z X C 거리 / Space 다시")
end

function Tick(dt)
    clock = clock + dt

    if Input.WasPressed(Key.Space) then
        World.OpenScene(World.GetScenePath())
        return
    end

    for index, key in ipairs(DIGITS) do
        if Input.WasPressed(key) then
            firePedestal(index, true)
            print("[FXSoundTest] " .. PEDESTALS[index].name)
        end
    end

    if Input.WasPressed(Key.Digit0) then
        for index = 4, 9 do
            firePedestal(index, false)
        end
        print("[FXSoundTest] 공격 이펙트 6개")
    end

    if Input.WasPressed(Key.Q) then
        for _ = 1, 10 do
            Audio.PlaySound("Audio/Attack_Normal.wav", 1.0, "Combat")
        end
        firePedestal(2, false)
        print("[FXSoundTest] 같은 소리 10번 요청 → 1번만 나야 함")
    end

    if Input.WasPressed(Key.W) then
        fillCombat()
        print("[FXSoundTest] 다른 전투 소리 9개 요청 → 6개만 나야 함")
    end

    if Input.WasPressed(Key.E) then
        for order, path in ipairs(VOICES) do
            later((order - 1) * 0.4, function()
                Audio.PlaySound(path, 1.0, "Reply")
                firePedestal(order + 4, false)
            end)
        end
        print("[FXSoundTest] 대답 3개 → 앞 대답이 끊기고 마지막만 끝까지")
    end

    if Input.WasPressed(Key.R) then
        fillCombat()
        later(0.3, function()
            Audio.PlaySound("Audio/BaseAlert.wav", 1.0, "Alert")
        end)
        print("[FXSoundTest] 전투 소리 가득 + 경보 → 경보가 들려야 함")
    end

    for _, entry in ipairs(DISTANCE) do
        if Input.WasPressed(entry.key) then
            Audio.PlaySoundAt("Audio/Attack_Thunder.wav", entry.at, 1.0, "Combat")
            spawnEffect("Particles/PS_UnitHit.masset", entry.at)
            print("[FXSoundTest] 거리 " .. entry.label)
        end
    end

    for index = #queue, 1, -1 do
        local job = queue[index]
        job.left = job.left - dt
        if job.left <= 0 then
            table.remove(queue, index)
            job.run()
        end
    end

    for index = #effects, 1, -1 do
        local effect = effects[index]
        effect.left = effect.left - dt
        if effect.left <= 0 then
            if effect.actor:IsValid() then
                World.DestroyActor(effect.actor)
            end
            table.remove(effects, index)
        end
    end
end

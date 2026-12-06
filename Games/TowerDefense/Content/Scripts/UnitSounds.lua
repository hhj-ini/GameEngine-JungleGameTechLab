-- 유닛 효과음을 애니 노티파이·이동·죽음에 맞춰 냅니다. 유닛 액터에 이 스크립트를 붙이면 됩니다.
-- 어떤 소리를 낼지는 액터 이름에 들어 있는 캐릭터 이름("Ally Opus", "Enemy Astra" 등)으로 아래 표에서 고릅니다.
-- 소리 파일은 Content 기준 16비트 PCM wav만 됩니다(mp3는 안 납니다).
--
-- 표 항목
--   notify : 노티파이 이름 -> { 소리, 음량, kind = 종류(선택) }.  AttackHit는 공격이 맞는 순간에 엔진이 항상 보냅니다.
--   die    : 죽는 순간(체력이 0 이하가 될 때) 한 번.
--   move   : 걷는 동안 반복하는 소리. length(초)마다 다시 틉니다.
--   always : 살아 있는 동안 계속 반복하는 소리.
local DEBUG = false

local SOUNDS = {
    Opus = {
        notify = {
            attack_start = { "Audio/Opus/Opus_beforeattack.wav", 0.8, kind = "AttackCue" },
            slash        = { "Audio/Opus/Opus_attack.wav", 0.8 },
        },
        die = { "Audio/Opus/Opus_die.wav", 0.8 },
    },
    Astra = {
        notify = {
            beamattack_start = { "Audio/Astra/Astra_beforeattack.wav", 0.8, kind = "AttackCue" },
            beam_start       = { "Audio/Astra/Astra_attack.wav", 0.8 },
        },
        die = { "Audio/Astra/Astra_die.wav", 0.8 },
    },
    Neon = {
        notify = {
            attack_start = { "Audio/Neon/Neon_beforeattack.wav", 0.8, kind = "AttackCue" },
            attack       = { "Audio/Neon/Neon_attack.wav", 0.8 },
        },
        die = { "Audio/Neon/Neon_die.wav", 0.8 },
    },
    Macaw = {
        notify = { AttackHit = { "Audio/Macaw/Macaw_Attack.wav", 0.8 } },
        move = { "Audio/Macaw/Macaw_Flapping.wav", 0.35, length = 2.39 },
    },
    Argon = {
        notify = { AttackHit = { "Audio/Argon/Argon_Attack.wav", 0.8 } },
        move = { "Audio/Argon/Argon_walk.wav", 0.5, length = 0.64 },
    },
    Sol = {
        always = { "Audio/Sol/Sol_hovering.wav", 0.3, length = 3.59 },
    },
    Sonnet = {
        notify = { AttackHit = { "Audio/Sonnet/Sonnet_attack.wav", 0.8 } },
    },
}

local MOVE_SPEED = 0.3   -- 이 속도(m/s)보다 빠르면 걷는 중으로 봅니다.
local LOOP_OVERLAP = 0.05 -- 반복 소리가 끊기지 않게 살짝 겹쳐 틉니다.

local set, health
local lastPos, clock = nil, 0
local moveNext, alwaysNext = 0, 0
local dead = false

-- 유닛 위치에서 난 소리로 냅니다. 화면 중앙에서 15m 안은 100%, 40m 밖은 내지 않습니다(다른 유닛 소리와 같은 규칙).
-- 예전에는 Audio.PlaySound(위치 없음)라 맵 반대편 Opus의 공격도 화면 앞에서 나는 것처럼 들렸습니다.
-- 공격 준비는 "AttackCue", 죽음은 "Death", 나머지 소리는 기본으로 "Combat" 무리를 씁니다.
local function play(entry, kind)
    if entry == nil then return end
    local ok = Audio.PlaySoundAt(entry[1], Actor:GetActorLocation(), entry[2] or 1.0, kind or entry.kind or "Combat")
    if DEBUG then print(("[UnitSounds] %s %s -> %s"):format(Actor:GetName(), entry[1], tostring(ok))) end
end

local function findSet(name)
    local lower = name:lower()
    for key, value in pairs(SOUNDS) do
        if lower:find(key:lower(), 1, true) then return value end
    end
    return nil
end

function BeginPlay()
    set = findSet(Actor:GetName())
    health = Actor:GetComponentByName("Health")
    lastPos = Actor:GetActorLocation()
    if DEBUG then print("[UnitSounds] " .. Actor:GetName() .. " set=" .. tostring(set ~= nil)) end
end

function OnAnimNotify(name)
    if set == nil or dead or set.notify == nil then return end
    play(set.notify[name])
end

function Tick(dt)
    -- 웨이브 스포너가 템플릿을 본떠 만든 유닛은 액터 이름에 캐릭터 이름이 없습니다. 대신 스포너가 정해 주는 병종 이름(FighterName, 예: "Opus")으로 찾습니다.
    -- 이름은 스폰한 바로 그 프레임에 정해지므로 첫 1초 안에만 한 번씩 물어봅니다.
    if set == nil and clock < 1.0 then
        local fighter = Actor:GetProperty("FighterName")
        if fighter ~= nil and fighter ~= "" then
            set = findSet(fighter)
            clock = 1.0
        end
    end

    if set == nil or dt <= 0 then
        clock = clock + math.max(dt, 0)
        return
    end
    clock = clock + dt

    if not dead and health ~= nil and health:GetProperty("HP") <= 0 then
        dead = true
        play(set.die, "Death")
    end
    if dead then return end

    if set.always ~= nil and clock >= alwaysNext then
        play(set.always)
        alwaysNext = clock + set.always.length - LOOP_OVERLAP
    end

    if set.move ~= nil then
        local pos = Actor:GetActorLocation()
        local dx, dy, dz = pos.x - lastPos.x, pos.y - lastPos.y, pos.z - lastPos.z
        lastPos = pos
        if math.sqrt(dx * dx + dy * dy + dz * dz) / dt > MOVE_SPEED then
            if clock >= moveNext then
                play(set.move)
                moveNext = clock + set.move.length - LOOP_OVERLAP
            end
        else
            moveNext = 0
        end
    end
end

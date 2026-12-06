local health, lastHP, rest
local hitTime = 1

function BeginPlay()
    health = Actor:GetComponentByName("Armor")
    lastHP = health:GetProperty("HP")
    rest = Actor:GetActorTransform():GetRotator().Yaw
end

function Tick(dt)
    local hp = health:GetProperty("HP")
    if hp < lastHP then hitTime = 0 end
    lastHP = hp
    if hitTime >= 0.65 then return end
    hitTime = math.min(hitTime + dt, 0.65)
    local kick = 0
    if hitTime < 0.65 then
        kick = 23 * math.exp(-7.5 * hitTime) * math.sin(17 * hitTime)
    end
    local pose = Actor:GetActorTransform()
    pose:SetRotator(Rotator.new(0, rest, kick))
    Actor:SetActorTransform(pose)
end

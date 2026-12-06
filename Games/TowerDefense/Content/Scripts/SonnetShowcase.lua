local cycle = 4.6
local fireAt = 1.55
local roundInterval = 0.125
local time = 0
local fired = false
local origin, heading, flash, brass

function BeginPlay()
    origin = Actor:GetActorLocation()
    heading = Actor:GetActorTransform():GetRotator().Yaw
    flash = Actor:GetComponentByName("Autocannon")
    brass = Actor:GetComponentByName("Ejection port")
end

function Tick(dt)
    time = time + dt
    if time >= cycle then
        time = time % cycle
        fired = false
    end
    local travel = 0
    if time < fireAt then
        travel = (1 - math.cos(math.pi * time / fireAt)) * 0.84
    elseif time < 2.38 then
        travel = 1.68
    else
        travel = (1 + math.cos(math.pi * (time - 2.38) / (cycle - 2.38))) * 0.84
    end

    local recoil = 0
    local shotTime = time - fireAt
    if shotTime >= 0 and shotTime < 5 * roundInterval then
        local phase = (shotTime % roundInterval) / roundInterval
        recoil = math.min(phase / 0.20, 1) * (1 - phase) ^ 2
    end
    -- The mesh's longitudinal axis is local +Y. The trails and ejection port follow the hull.
    local yaw = math.rad(heading)
    local distance = travel - 0.8 - 0.19 * recoil
    local pose = Actor:GetActorTransform()
    pose.Location = Vector.new(origin.x - math.sin(yaw) * distance,
                               origin.y + math.cos(yaw) * distance, origin.z)
    pose:SetRotator(Rotator.new(0, heading, 2.6 * recoil))
    Actor:SetActorTransform(pose)

    if time >= fireAt and not fired then
        fired = true
        flash:RestartParticles()
        brass:RestartParticles()
    end
end

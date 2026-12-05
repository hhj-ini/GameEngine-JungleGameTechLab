local origin
local time = 0

function BeginPlay()
    origin = Actor:GetActorLocation()
end

function Tick(dt)
    time = time + dt
    local hover = 0.16 * math.sin(time * 1.85)
    Actor:SetActorLocation(Vector.new(origin.x, origin.y, origin.z + hover))
end

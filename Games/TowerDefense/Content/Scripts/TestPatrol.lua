-- 테스트 맵 전용: 붙은 액터를 시작 위치에서 +X 방향으로 왕복시킨다.
-- 예측 조준을 켠 타워와 끈 타워의 명중률을 비교할 때 움직이는 표적으로 쓴다.
local Distance = 8
local Speed = 3

local origin
local offset = 0
local direction = 1

function BeginPlay()
    origin = Actor:GetActorLocation()
end

function Tick(dt)
    if not origin then
        return
    end

    offset = offset + direction * Speed * dt

    if offset >= Distance then
        offset = Distance
        direction = -1
    elseif offset <= 0 then
        offset = 0
        direction = 1
    end

    Actor:SetActorLocation(Vector.new(origin.x + offset, origin.y, origin.z))
end

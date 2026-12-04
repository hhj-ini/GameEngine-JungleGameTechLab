-- 애니메이션 벤치마크 씬의 프레임 시간 측정기입니다. Play 중에 고정 길이 구간을 반복해서 측정합니다.
-- 엔진이 DeltaTime을 0.1초로 제한하므로 10 FPS 이하에서는 실제보다 좋게 나옵니다.

local WarmupSeconds = 5.0
local WindowSeconds = 20.0
local StatusInterval = 0.5
local ClampedDelta = 0.0999

local Status = nil
local Result = nil

local Samples = {}
local Elapsed = 0
local SinceStatus = 0
local SkipFrames = 0
local Run = 0
local IsWarmingUp = true

local function Percentile(Sorted, Fraction)
    return Sorted[math.max(1, math.ceil(#Sorted * Fraction))]
end

local function Report()
    local Total, Clamped = 0, 0
    for Index = 1, #Samples do
        Total = Total + Samples[Index]
        if Samples[Index] >= ClampedDelta then
            Clamped = Clamped + 1
        end
    end

    table.sort(Samples)

    local Average = Total / #Samples
    local Text = string.format("RUN %d  AVG %.2f ms (%.1f FPS)  P50 %.2f  P95 %.2f  P99 %.2f  MAX %.2f  N %d",
        Run, Average * 1000, 1 / Average, Percentile(Samples, 0.5) * 1000, Percentile(Samples, 0.95) * 1000,
        Percentile(Samples, 0.99) * 1000, Samples[#Samples] * 1000, #Samples)

    if Clamped > 0 then
        Text = Text .. string.format("  CLAMPED %d", Clamped)
    end

    Result:SetText(Text)
end

function BeginPlay()
    Status = assert(Actor:GetComponentByName("Bench Status"))
    Result = assert(Actor:GetComponentByName("Bench Result"))
    Result:SetText("-")
end

function Tick(DeltaTime)
    -- 직전 보고의 정렬 비용이 다음 구간에 섞이지 않도록 몇 프레임을 버립니다.
    if SkipFrames > 0 then
        SkipFrames = SkipFrames - 1
        return
    end

    Elapsed = Elapsed + DeltaTime
    SinceStatus = SinceStatus + DeltaTime

    if IsWarmingUp then
        if Elapsed >= WarmupSeconds then
            IsWarmingUp = false
            Elapsed = 0
            Run = 1
        end
    else
        Samples[#Samples + 1] = DeltaTime

        if Elapsed >= WindowSeconds then
            Report()
            Samples = {}
            Elapsed = 0
            Run = Run + 1
            SkipFrames = 2
        end
    end

    if SinceStatus >= StatusInterval then
        SinceStatus = 0

        if IsWarmingUp then
            Status:SetText(string.format("WARMUP %.0f / %.0f s", Elapsed, WarmupSeconds))
        else
            Status:SetText(string.format("MEASURING RUN %d  %.0f / %.0f s", Run, Elapsed, WindowSeconds))
        end
    end
end

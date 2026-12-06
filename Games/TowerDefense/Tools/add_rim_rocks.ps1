<#
.SYNOPSIS
    MapGame 전장 둘레 바깥에 큰 바위산을 촘촘히 깔고, 카메라가 그 바위까지 비출 수 있는 "View Bounds" 상자를 추가합니다.
.DESCRIPTION
    카메라는 지형(랜드스케이프) 밖을 보지 않도록 초점을 안쪽으로 당기기 때문에, 전장 끝이 HUD 뒤에 숨어 보이지 않았습니다.
    이 스크립트는 지형 밖 고리(체비쇼프 반경 RingInner~RingOuter m)를 바위산으로 채우고,
    Battlefield Ground 액터에 View Bounds 상자를 붙입니다. BattlefieldMap.lua는 이 상자를 카메라가 비출 수 있는 범위로 씁니다.
    이미 추가된 바위(DECO_RIM_MOUNTAIN_*)나 View Bounds가 있으면 아무것도 바꾸지 않습니다.
#>
param(
    [string]$Scene = (Join-Path $PSScriptRoot '..\Content\Maps\MapGame.masset'),
    [double]$RingInner = 127,
    [double]$RingOuter = 188,
    [double]$Spacing = 12,
    [double]$ViewExtent = 175,
    [int]$Seed = 1507
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$Scene = (Resolve-Path -LiteralPath $Scene).Path
$bytes = [IO.File]::ReadAllBytes($Scene)
$magic = [Text.Encoding]::ASCII.GetString($bytes, 0, 8)
$version = [BitConverter]::ToUInt32($bytes, 8)
if ($magic -ne 'MACAWAST' -or $version -ne 3) { throw "Unsupported asset header ($magic v$version)." }
$headerSize = 44
$payloadSize = [BitConverter]::ToUInt64($bytes, 16)
$thumbnailSize = [BitConverter]::ToUInt32($bytes, 40)
if ($thumbnailSize -ne 0 -or $headerSize + $payloadSize -ne $bytes.Length) { throw 'Unexpected payload or thumbnail size.' }

$utf8 = New-Object Text.UTF8Encoding($false)
$text = $utf8.GetString($bytes, $headerSize, [int]$payloadSize)
if ($text.Contains('"DECO_RIM_MOUNTAIN_') -or $text.Contains('"Name": "View Bounds"')) {
    Write-Host 'Rim rocks or View Bounds already exist. Nothing to do.'
    return
}

$inv = [Globalization.CultureInfo]::InvariantCulture
function Format-Number([double]$Value) { $Value.ToString('0.0###', $inv) }

# 겹치지 않게 기존 바위산·바깥 바위 위치를 모은다.
$occupied = New-Object 'System.Collections.Generic.List[double[]]'
$pattern = '"Name": "DECO_(?:MOUNTAIN_LARGE|MOUNTAIN_SMALL|VOID_ROCK)_[^"]*",.*?"Location": \{\s*"X": ([-0-9.eE]+),\s*"Y": ([-0-9.eE]+)'
foreach ($m in [regex]::Matches($text, $pattern, 'Singleline')) {
    $occupied.Add(@([double]::Parse($m.Groups[1].Value, $inv), [double]::Parse($m.Groups[2].Value, $inv), 6.0))
}

$random = New-Object Random($Seed)
function Get-Range([double]$Low, [double]$High) { $Low + ($High - $Low) * $random.NextDouble() }

$meshes = 'SM_Mountain_A', 'SM_Mountain_B', 'SM_Mountain_C'
$placed = New-Object 'System.Collections.Generic.List[object]'
for ($gx = -$RingOuter; $gx -le $RingOuter; $gx += $Spacing) {
    for ($gy = -$RingOuter; $gy -le $RingOuter; $gy += $Spacing) {
        $x = $gx + (Get-Range (-$Spacing * 0.35) ($Spacing * 0.35))
        $y = $gy + (Get-Range (-$Spacing * 0.35) ($Spacing * 0.35))
        $ring = [Math]::Max([Math]::Abs($x), [Math]::Abs($y))
        if ($ring -lt $RingInner -or $ring -gt $RingOuter) { continue }
        # 안쪽은 낮은 바위산으로 전장 끝을 가리지 않게 하고, 바깥으로 갈수록 크게 둔다.
        $t = ($ring - $RingInner) / ($RingOuter - $RingInner)
        $scale = (Get-Range 8 11) + 8 * $t
        $radius = $scale * 0.55
        $blocked = $false
        foreach ($o in $occupied) {
            $dx = $o[0] - $x; $dy = $o[1] - $y; $gap = $o[2] + $radius * 0.6
            if ($dx * $dx + $dy * $dy -lt $gap * $gap) { $blocked = $true; break }
        }
        if ($blocked) { continue }
        $occupied.Add(@($x, $y, $radius))
        $placed.Add([pscustomobject]@{
            X = $x; Y = $y; Yaw = (Get-Range 0 360); ScaleXY = $scale; ScaleZ = $scale * (Get-Range 0.72 0.92)
            Mesh = $meshes[$random.Next($meshes.Count)]
        })
    }
}

$actors = New-Object Text.StringBuilder
$index = 0
foreach ($rock in $placed) {
    $index++
    $actorId = [guid]::NewGuid().ToString().ToUpperInvariant()
    $componentId = [guid]::NewGuid().ToString().ToUpperInvariant()
    $block = @"
,
                {
                    "Class": "AStaticMeshActor",
                    "Id": "$actorId",
                    "Name": "DECO_RIM_MOUNTAIN_R$($index.ToString('0000'))",
                    "EditorTickable": false,
                    "TickGroup": 0,
                    "Visible": true,
                    "EditorTransformLocked": false,
                    "IsSpatiallyLoaded": true,
                    "Components": [
                        {
                            "Class": "UStaticMeshComponent",
                            "Id": "$componentId",
                            "Name": "StaticMeshComponent",
                            "CreationMethod": 1,
                            "EditorTickable": false,
                            "TickGroup": 0,
                            "Transform": {
                                "Location": {
                                    "X": $(Format-Number $rock.X),
                                    "Y": $(Format-Number $rock.Y),
                                    "Z": -1.0
                                },
                                "Rotation": {
                                    "Pitch": 0.0,
                                    "Yaw": $(Format-Number $rock.Yaw),
                                    "Roll": -0.0
                                },
                                "Scale": {
                                    "X": $(Format-Number $rock.ScaleXY),
                                    "Y": $(Format-Number $rock.ScaleXY),
                                    "Z": $(Format-Number $rock.ScaleZ)
                                }
                            },
                            "CastShadow": false,
                            "CastFarShadow": false,
                            "ReceiveShadow": true,
                            "ReceivesDecals": true,
                            "HiddenInGame": false,
                            "RaycastEnabled": false,
                            "GenerateOverlapEvents": false,
                            "BodyInstance": {
                                "SimulatePhysics": false,
                                "EnableGravity": true,
                                "UseCCD": false,
                                "MassInKg": 0.0,
                                "LinearDamping": 0.009999999776482582,
                                "AngularDamping": 0.05000000074505806,
                                "OverridePhysicalMaterial": false,
                                "StaticFriction": 0.5,
                                "DynamicFriction": 0.5,
                                "Restitution": 0.6000000238418579,
                                "CollisionPreset": 2,
                                "CollisionEnabled": 3,
                                "CollisionResponse": 2
                            },
                            "Material": "",
                            "Primitive": 1,
                            "Mesh": "Meshes/Decoration/$($rock.Mesh).masset",
                            "CollisionEnabled": false,
                            "SlotMaterials": [],
                            "AttachParent": ""
                        }
                    ],
                    "RootComponent": "$componentId"
                }
"@
    [void]$actors.Append($block.Replace("`r`n", "`n").TrimEnd("`n"))
}

# 액터 배열의 끝(레벨 들여쓰기 12칸의 "]") 바로 앞에 붙인다.
$actorsEnd = $text.IndexOf("`n            ]`n        },`n        `"ActiveCamera`"")
if ($actorsEnd -lt 0) { throw 'Cannot find the end of the actor list.' }
$text = $text.Insert($actorsEnd, $actors.ToString())

# Battlefield Ground의 Camera Bounds 상자 바로 뒤에 View Bounds 상자를 붙인다.
$boundsMatch = [regex]::Match($text, '(?s)(\n {24}\{\n {28}"Class": "UBoxComponent",\n {28}"Id": "[^"]+",\n {28}"Name": "Camera Bounds",.*?\n {24}\})')
if (-not $boundsMatch.Success) { throw 'Cannot find the Camera Bounds component.' }
$view = $boundsMatch.Groups[1].Value
$view = [regex]::Replace($view, '"Id": "[^"]+"', "`"Id`": `"$([guid]::NewGuid().ToString().ToUpperInvariant())`"", 1)
$view = $view.Replace('"Name": "Camera Bounds"', '"Name": "View Bounds"')
$view = [regex]::Replace($view, '(?s)("Location": \{\s*"X": )[-0-9.eE]+(,\s*"Y": )[-0-9.eE]+', '${1}0.0${2}0.0')
$view = [regex]::Replace($view, '(?s)("BoxExtent": \{\s*"X": )[-0-9.eE]+(,\s*"Y": )[-0-9.eE]+', "`${1}$(Format-Number $ViewExtent)`${2}$(Format-Number $ViewExtent)")
$insertAt = $boundsMatch.Index + $boundsMatch.Length
$text = $text.Insert($insertAt, ',' + $view)

$payload = $utf8.GetBytes($text)
$output = New-Object byte[] ($headerSize + $payload.Length)
[Array]::Copy($bytes, 0, $output, 0, $headerSize)
[Array]::Copy([BitConverter]::GetBytes([UInt64]$payload.Length), 0, $output, 16, 8)
[Array]::Copy($payload, 0, $output, $headerSize, $payload.Length)
[IO.File]::WriteAllBytes($Scene, $output)
Write-Host "Added $($placed.Count) rim rocks and View Bounds (+/-$ViewExtent m) to $Scene"

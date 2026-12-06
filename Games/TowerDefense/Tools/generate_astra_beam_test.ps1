param(
    [string]$Base   = "$PSScriptRoot/../Content/Maps/EnemyShowcase.masset",
    [string]$Units  = "$PSScriptRoot/../Content/Maps/MapGame.masset",
    [string]$Output = "$PSScriptRoot/../Content/Maps/AstraBeamTest.masset"
)
# Builds a test map for Astra's beam. Astra (enemy team) stands at x = -12 and faces +x.
# A grid of fixed target plates (ally team, 1,000,000 HP) stands in front of her:
#   columns 6, 12, 18, 24, 30, 36 m ahead, rows y = -6 .. 6 every 2 m.
# The beam band is Range (33 m) long from BlastOffset (1.8 m) and BeamWidth (8.4 m) wide,
# so the plates at y = +-6 and the 36 m column sit outside it and should never shake.
# Astra and her stats are copied from "Enemy Astra" in MapGame, so rerun this after changing her there.
# Camera, lights, floor and the combat registry (ATDGameMode) come from EnemyShowcase.
# ATDGameMode bakes the NavMesh at game start because this map does not save one.
$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
public static class JsonCut {
    // Returns the {...} object that starts at index open. Strings are respected.
    public static string ObjectAt(string json, int open) {
        int depth = 0; bool str = false;
        for (int i = open; i < json.Length; i++) {
            char c = json[i];
            if (str) { if (c == '\\') { i++; } else if (c == '"') str = false; continue; }
            if (c == '"') { str = true; continue; }
            if (c == '{' || c == '[') depth++;
            else if (c == '}' || c == ']') { depth--; if (depth == 0) return json.Substring(open, i - open + 1); }
        }
        throw new Exception("object not closed");
    }
    // Splits the top-level objects of the array that starts right after key.
    public static List<string> Split(string json, string key, out int start, out int end) {
        int k = json.IndexOf(key, StringComparison.Ordinal);
        if (k < 0) throw new Exception("key not found: " + key);
        int i = k + key.Length;
        start = i;
        var list = new List<string>();
        int depth = 0; bool str = false; int objStart = -1;
        for (; i < json.Length; i++) {
            char c = json[i];
            if (str) { if (c == '\\') { i++; } else if (c == '"') str = false; continue; }
            if (c == '"') { str = true; continue; }
            if (c == '{' || c == '[') { if (depth == 0 && c == '{') objStart = i; depth++; }
            else if (c == '}' || c == ']') {
                if (depth == 0) { end = i; return list; }
                depth--;
                if (depth == 0 && c == '}') list.Add(json.Substring(objStart, i - objStart + 1));
            }
        }
        throw new Exception("array not closed");
    }
}
"@

$Inv = [Globalization.CultureInfo]::InvariantCulture
function F([double]$V) { $V.ToString('R', $Inv) }
function N([string]$S) { [double]::Parse($S, $Inv) }

function Read-MapJson([string]$Path) {
    $Bytes = [IO.File]::ReadAllBytes((Resolve-Path $Path))
    if ([Text.Encoding]::ASCII.GetString($Bytes, 44, 8) -eq 'MACAWSCN') {
        $Size = [BitConverter]::ToUInt32($Bytes, 56)
        return [Text.Encoding]::UTF8.GetString($Bytes, 60, $Size)
    }
    return [Text.Encoding]::UTF8.GetString($Bytes, 44, $Bytes.Length - 44)
}

$GuidPattern = '[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}'

# Clones an actor with fresh ids. Ids the clone owns are remapped consistently (AttachParent, RootComponent follow).
function Copy-Actor([string]$A) {
    $Map = @{}
    foreach ($m in [regex]::Matches($A, '"Id":\s*"(' + $GuidPattern + ')"')) {
        $Map[$m.Groups[1].Value] = [Guid]::NewGuid().ToString().ToUpperInvariant()
    }
    [regex]::Replace($A, $GuidPattern, { param($m) if ($Map.ContainsKey($m.Value)) { $Map[$m.Value] } else { $m.Value } })
}

function Set-ActorName([string]$A, [string]$Name) {
    ([regex]'"Name":\s*"[^"]*"').Replace($A, '"Name": "' + $Name + '"', 1)
}

# Rewrites every component "Location" (not LocationOffset) with a script block that maps (x, y, z) to new text.
$LocationPattern = '"Location":\s*\{\s*"X":\s*(-?[0-9.eE+-]+),\s*"Y":\s*(-?[0-9.eE+-]+),\s*"Z":\s*(-?[0-9.eE+-]+)\s*\}'
function Edit-Locations([string]$A, [scriptblock]$Map) {
    [regex]::Replace($A, $LocationPattern, {
        param($m)
        $p = & $Map (N $m.Groups[1].Value) (N $m.Groups[2].Value) (N $m.Groups[3].Value)
        '"Location": { "X": ' + (F $p[0]) + ', "Y": ' + (F $p[1]) + ', "Z": ' + (F $p[2]) + ' }'
    })
}

# --- Base map: camera, lights, floor, combat registry ---
$Json = Read-MapJson $Base
$s = 0; $e = 0
$Actors = [JsonCut]::Split($Json, '"Actors": [', [ref]$s, [ref]$e)
$Keep = @('Showcase Camera', 'Showcase Sun', 'Showcase Ambient', 'Showcase Floor', 'Showcase combat registry')
$Out = New-Object System.Collections.Generic.List[string]
$Plate = $null
foreach ($A in $Actors) {
    $Name = ([regex]::Match($A, '"Name":\s*"([^"]*)"')).Groups[1].Value
    if ($Name -eq 'Argon range plate') { $Plate = $A; continue }
    if ($Keep -notcontains $Name) { continue }
    if ($Name -eq 'Showcase Camera') {
        # The camera actor also carries EnemyShowcase's name labels. Keep the camera only; one label becomes the template for ours.
        $cs = 0; $ce = 0
        $Parts = [JsonCut]::Split($A, '"Components": [', [ref]$cs, [ref]$ce)
        $CameraId = ([regex]::Match($Parts[0], '"Id":\s*"([^"]*)"')).Groups[1].Value
        $LabelTemplate = $Parts[1]
        # Oblique view from the side so the whole 33 m band and the grid fit on screen.
        $Cam = Edit-Locations $Parts[0] { param($px, $py, $pz) @(18.0, 44.0, 46.0) }
        $Cam = ([regex]'"Pitch":\s*-?[0-9.]+').Replace($Cam, '"Pitch": -50', 1)
        $Cam = ([regex]'"Yaw":\s*-?[0-9.]+').Replace($Cam, '"Yaw": -90', 1)
        $Cam = ([regex]'"FieldOfView":\s*[0-9.]+').Replace($Cam, '"FieldOfView": 66', 1)
        $CameraParts = New-Object System.Collections.Generic.List[string]
        $CameraParts.Add($Cam)
        $CameraActor = $A.Substring(0, $cs) + 'CAMERAPARTS' + $A.Substring($ce)
        $Out.Add('CAMERAACTOR')
        continue
    }
    $Out.Add($A)
}

# A floating label attached to the camera actor, like EnemyShowcase's name tags.
function Add-Label([string]$Text, [double]$X, [double]$Y, [double]$Z, [double]$Size, [string]$Rgb) {
    $L = Copy-Actor $LabelTemplate
    $L = Set-ActorName $L ('Label ' + $Text)
    $L = Edit-Locations $L { param($px, $py, $pz) @($X, $Y, $Z) }
    $L = [regex]::Replace($L, '"Text":\s*"[^"]*"', '"Text": "' + $Text + '"')
    $L = [regex]::Replace($L, '"TextSize":\s*[0-9.]+', '"TextSize": ' + (F $Size))
    $L = [regex]::Replace($L, '"TextColor":\s*\{[^}]*\}', '"TextColor": { ' + $Rgb + ', "W": 1 }')
    $CameraParts.Add($L)
}
if ($null -eq $Plate) { throw 'Argon range plate not found in base map' }

# --- Astra from MapGame ---
$UnitJson = Read-MapJson $Units
$NameAt = $UnitJson.IndexOf('"Name": "Enemy Astra"', [StringComparison]::Ordinal)
if ($NameAt -lt 0) { throw 'Enemy Astra not found in MapGame' }
$Open = $UnitJson.LastIndexOf('"Class": "ATDUnit"', $NameAt, [StringComparison]::Ordinal)
$Open = $UnitJson.LastIndexOf('{', $Open, [StringComparison]::Ordinal)
$Astra = [JsonCut]::ObjectAt($UnitJson, $Open)
$UnitJson = $null

$Capsule = [regex]::Match($Astra, $LocationPattern)
$Ax = N $Capsule.Groups[1].Value; $Ay = N $Capsule.Groups[2].Value; $Az = N $Capsule.Groups[3].Value
$AstraX = -12.0; $AstraY = 0.0
$Dx = $AstraX - $Ax; $Dy = $AstraY - $Ay; $Dz = 1.8 - $Az      # capsule center at its half height above the floor
$Astra = Copy-Actor $Astra
$Astra = Set-ActorName $Astra 'Astra'
$Astra = $Astra.Replace('"IsSpawnTemplate": true', '"IsSpawnTemplate": false')
$Astra = Edit-Locations $Astra { param($px, $py, $pz) @(($px + $Dx), ($py + $Dy), ($pz + $Dz)) }
$Out.Add($Astra)

$Range = N ([regex]::Match($Astra, '"Range":\s*([0-9.]+)')).Groups[1].Value
$Width = N ([regex]::Match($Astra, '"BeamWidth":\s*([0-9.]+)')).Groups[1].Value

# --- Target plates ---
# The template plate's mark sits 0.109 m in front of the face. Here every plate turns to face -x (toward Astra).
$PlateYaw = ([regex]::Match($Plate, '"Yaw":\s*(-?[0-9.]+)')).Groups[1].Value
$MarkX = N ([regex]::Match($Plate, '"Name":\s*"Impact mark"[\s\S]*?"X":\s*(-?[0-9.eE+-]+)')).Groups[1].Value
# Script block parameters are named $px/$py/$pz: PowerShell names ignore case, so $y would hide the row $Row.
$Count = 0
$Reach = 1.8 + $Range        # BlastOffset + Range
$HalfWidth = $Width / 2
$White = '"X": 1, "Y": 0.93, "Z": 0.6'
$Gray = '"X": 0.55, "Y": 0.55, "Z": 0.55'
foreach ($D in 6, 12, 18, 24, 30, 36) {
    $Col = $AstraX + $D
    foreach ($Row in -6, -4, -2, 0, 2, 4, 6) {
        $P = Copy-Actor $Plate
        $P = Set-ActorName $P ("Plate {0}m y{1}" -f $D, $Row)
        $P = Edit-Locations $P { param($px, $py, $pz) if ([Math]::Abs($px - $MarkX) -lt 0.001) { @(($Col - 0.11), $Row, $pz) } else { @($Col, $Row, $pz) } }
        $P = $P.Replace('"Yaw": ' + $PlateYaw, '"Yaw": -90')
        $Out.Add($P)
        $Count++
    }
    $Inside = ($D - 0.3) -le $Reach
    Add-Label ("{0}m" -f $D) $Col 8.5 0.4 0.6 ($(if ($Inside) { $White } else { $Gray }))
}
foreach ($Row in -6, 6) {
    $Inside = ([Math]::Abs($Row) - 0.3) -le $HalfWidth
    Add-Label ("y {0:+0;-0}m" -f $Row) ($AstraX + 40) $Row 0.4 0.5 ($(if ($Inside) { $White } else { $Gray }))
}
Add-Label ("beam {0:0.#}m long x {1:0.#}m wide (gray = outside)" -f $Range, $Width) ($AstraX + 18) 11 0.4 0.55 $White

$Out[$Out.IndexOf('CAMERAACTOR')] = $CameraActor.Replace('CAMERAPARTS', ($CameraParts -join ",`n"))

# --- NavMesh bounds (baked at game start by ATDGameMode) ---
$Nav = @"
{"Class":"ANavMeshBoundsVolume","Id":"$([Guid]::NewGuid().ToString().ToUpperInvariant())","Name":"NavMeshBounds","EditorTickable":false,"TickGroup":0,"Visible":true,"EditorTransformLocked":false,"IsSpatiallyLoaded":true,"Components":[{"Class":"UBoxComponent","Id":"NAVBOXID","Name":"Bounds","CreationMethod":1,"EditorTickable":false,"TickGroup":0,"Transform":{"Location":{"X":8.0,"Y":0.0,"Z":1.0},"Rotation":{"Pitch":0.0,"Yaw":0.0,"Roll":0.0},"Scale":{"X":1.0,"Y":1.0,"Z":1.0}},"CastShadow":false,"CastFarShadow":false,"ReceiveShadow":false,"ReceivesDecals":false,"HiddenInGame":true,"GenerateOverlapEvents":false,"BodyInstance":{"SimulatePhysics":false,"EnableGravity":true,"UseCCD":false,"MassInKg":0.0,"LinearDamping":0.009999999776482582,"AngularDamping":0.05000000074505806,"OverridePhysicalMaterial":false,"StaticFriction":0.5,"DynamicFriction":0.5,"Restitution":0.6000000238418579,"CollisionPreset":1,"CollisionEnabled":0,"CollisionResponse":0},"ShapeColor":{"X":0.8745098114013672,"Y":0.5843137502670288,"Z":0.615686297416687,"W":1.0},"DrawOnlyIfSelected":true,"BoxExtent":{"X":26.0,"Y":14.0,"Z":2.5},"AttachParent":"","RaycastEnabled":false}],"RootComponent":"NAVBOXID"}
"@
$Out.Add($Nav.Trim().Replace('NAVBOXID', [Guid]::NewGuid().ToString().ToUpperInvariant()))

$NewJson = $Json.Substring(0, $s) + ($Out -join ",`n") + $Json.Substring($e)
$NewJson = ([regex]'"Name":\s*"EnemyShowcase"').Replace($NewJson, '"Name": "AstraBeamTest"', 1)
# Editor viewport starts at the same place as the game camera.
$Pc = $NewJson.IndexOf('"PerspectiveCamera"', [StringComparison]::Ordinal)
$Tail = Edit-Locations $NewJson.Substring($Pc) { param($px, $py, $pz) @(18.0, 44.0, 46.0) }
$Tail = ([regex]'"Pitch":\s*-?[0-9.]+').Replace($Tail, '"Pitch": -50', 1)
$Tail = ([regex]'"Yaw":\s*-?[0-9.]+').Replace($Tail, '"Yaw": -90', 1)
$Tail = ([regex]'"FOV":\s*[0-9.]+').Replace($Tail, '"FOV": 66', 1)
$NewJson = $NewJson.Substring(0, $Pc) + $Tail
$null = $NewJson | ConvertFrom-Json   # parse check

$JsonBytes = (New-Object Text.UTF8Encoding $false).GetBytes($NewJson)
$Ms = New-Object IO.MemoryStream
$W = New-Object IO.BinaryWriter $Ms
$W.Write([Text.Encoding]::ASCII.GetBytes('MACAWAST'))
$W.Write([UInt32]3)                                    # version
$W.Write([UInt32]1)                                    # type: world
$W.Write([UInt64]$JsonBytes.Length)
$Md5 = [Security.Cryptography.MD5]::Create()
$W.Write($Md5.ComputeHash([Text.Encoding]::UTF8.GetBytes('TowerDefense/Maps/AstraBeamTest')))
$W.Write([UInt32]0)                                    # no thumbnail
$W.Write($JsonBytes)
$W.Flush()
[IO.File]::WriteAllBytes([IO.Path]::GetFullPath($Output), $Ms.ToArray())

"Wrote $Output : $($Out.Count) actors ($Count plates), Astra Range $Range m, BeamWidth $Width m, json $($JsonBytes.Length) bytes"

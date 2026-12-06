param(
    [string]$Source = "$PSScriptRoot/../Content/Maps/TowerShowcase_hhz.masset",
    [string]$Output = "$PSScriptRoot/../Content/Maps/AllTowers_hhz.masset"
)
# Builds a map with all 7 ally towers (fantasy meshes) and all 7 enemy towers (SF meshes), levels 1-3.
# It starts from TowerShowcase_hhz: the ally towers move left, mirrored enemy copies go on the right.
# The two sides sit 20m apart, farther than the longest range (drone 10m x 1.5 chase), so they do not fight.
$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
public static class ActorSplitter {
    // Splits the top-level objects of the "Actors":[ ... ] array. Strings are respected.
    public static List<string> Split(string json, string key, out int start, out int end) {
        int k = json.IndexOf(key, StringComparison.Ordinal);
        if (k < 0) throw new Exception("Actors not found");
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
        throw new Exception("Actors array not closed");
    }
}
"@

function K([int[]]$Codes) { -join ($Codes | ForEach-Object { [char]$_ }) }
$TextAlly  = (K 0xC544,0xAD70) + ' ' + (K 0xD0C0,0xC6CC)   # ally towers
$TextEnemy = (K 0xC801,0xAD70) + ' ' + (K 0xD0C0,0xC6CC)   # enemy towers
$PrefixEnemy = (K 0xC801) + ' '                            # "enemy " name prefix

$Bytes = [IO.File]::ReadAllBytes((Resolve-Path $Source))
$JsonSize = [BitConverter]::ToUInt32($Bytes, 56)
$Json = [Text.Encoding]::UTF8.GetString($Bytes, 60, $JsonSize)
$NavStart = 60 + $JsonSize
$Nav = New-Object byte[] ($Bytes.Length - $NavStart)
[Array]::Copy($Bytes, $NavStart, $Nav, 0, $Nav.Length)

$s = 0; $e = 0
$Actors = [ActorSplitter]::Split($Json, '"Actors":[', [ref]$s, [ref]$e)

$GuidPattern = '[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}'

function Get-ActorName([string]$A) { ([regex]::Match($A, '"Name":"([^"]*)"')).Groups[1].Value }
function Get-ActorClass([string]$A) { ([regex]::Match($A, '"Class":"([^"]*)"')).Groups[1].Value }

function Move-Actor([string]$A, [double]$Dx, [double]$Dy) {
    [regex]::Replace($A, '"Location":\{"X":(-?[0-9.eE+-]+),"Y":(-?[0-9.eE+-]+)', {
        param($m)
        $x = [double]::Parse($m.Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture) + $Dx
        $y = [double]::Parse($m.Groups[2].Value, [Globalization.CultureInfo]::InvariantCulture) + $Dy
        '"Location":{"X":' + $x.ToString('R', [Globalization.CultureInfo]::InvariantCulture) + ',"Y":' + $y.ToString('R', [Globalization.CultureInfo]::InvariantCulture)
    })
}

function Set-ActorX([string]$A, [double]$X) {
    [regex]::Replace($A, '"Location":\{"X":(-?[0-9.eE+-]+)', '"Location":{"X":' + $X.ToString('R', [Globalization.CultureInfo]::InvariantCulture))
}

# Clones an actor with fresh ids. Ids the clone owns are remapped consistently (AttachParent follows).
function Copy-Actor([string]$A) {
    $Map = @{}
    foreach ($m in [regex]::Matches($A, '"Id":"(' + $GuidPattern + ')"')) {
        $Map[$m.Groups[1].Value] = [Guid]::NewGuid().ToString().ToUpperInvariant()
    }
    [regex]::Replace($A, $GuidPattern, { param($m) if ($Map.ContainsKey($m.Value)) { $Map[$m.Value] } else { $m.Value } })
}

function Set-ActorName([string]$A, [string]$Name) {
    ([regex]'"Name":"[^"]*"').Replace($A, '"Name":"' + $Name + '"', 1)
}

function Set-LabelText([string]$A, [string]$Text) {
    [regex]::Replace($A, '"Text":"[^"]*"', '"Text":"' + $Text + '"')
}

function Set-LabelColor([string]$A, [string]$Rgb) {
    [regex]::Replace($A, '"TextColor":\{[^}]*\}', '"TextColor":{' + $Rgb + ',"W":1}')
}

# Old column x (-8, 0, 8) -> ally x / enemy x.
$AllyX  = @{ '-8' = -24.0; '0' = -17.0; '8' = -10.0 }
$EnemyX = @{ '-8' =  10.0; '0' =  17.0; '8' =  24.0 }

function Get-ColumnKey([string]$A) {
    $x = [double]::Parse(([regex]::Match($A, '"Location":\{"X":(-?[0-9.eE+-]+)')).Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
    [string][int][Math]::Round($x)
}

$Out = New-Object System.Collections.Generic.List[string]
$Enemies = New-Object System.Collections.Generic.List[string]
$LevelLabel = $null

foreach ($A in $Actors) {
    $Class = Get-ActorClass $A
    $Name = Get-ActorName $A

    if ($Class -like 'ATD*Tower') {
        $Key = Get-ColumnKey $A
        $Out.Add((Set-ActorX $A $AllyX[$Key]))
        $Enemy = Copy-Actor $A
        $Enemy = Set-ActorX $Enemy $EnemyX[$Key]
        $Enemy = Set-ActorName $Enemy ($PrefixEnemy + $Name)
        $Enemy = $Enemy.Replace('"Team":1', '"Team":2')
        $Enemies.Add($Enemy)
        continue
    }

    if ($Class -eq 'AActor' -and $Name -like 'Label *') {
        if ($Name -match '^Label \d') {
            # Level label row: one set per side.
            $Key = Get-ColumnKey $A
            $Out.Add((Set-ActorX $A $AllyX[$Key]))
            $Enemies.Add((Set-ActorX (Copy-Actor $A) $EnemyX[$Key]))
            if ($null -eq $LevelLabel) { $LevelLabel = $A }
        } else {
            # Tower kind labels sit in the middle lane between the two sides.
            $Out.Add((Set-ActorX $A 0.0))
        }
        continue
    }

    switch ($Name) {
        'Training Base'       { $Out.Add((Move-Actor $A -25 20)); continue }   # -> (-40, 0)
        'Training Enemy Base' { $Out.Add((Move-Actor $A 24 -20)); continue }   # -> (40, 0)
        'AllyTemplate'        { $Out.Add((Move-Actor $A -25 16)); continue }
        'CoachTemplate'       { $Out.Add((Move-Actor $A -25 16)); continue }
        'EnemyTemplate'       { $Out.Add((Move-Actor $A 57 -16)); continue }
        default               { $Out.Add($A) }
    }
}

# Side headers above each block.
$Header = Copy-Actor $LevelLabel
$Header = Set-ActorName $Header 'Label Ally Side'
$Header = Set-LabelText $Header $TextAlly
$Header = Set-LabelColor $Header '"X":0.45,"Y":0.75,"Z":1'
$Header = [regex]::Replace($Header, '"Location":\{"X":(-?[0-9.eE+-]+),"Y":(-?[0-9.eE+-]+)', '"Location":{"X":-17,"Y":-24.5')
$Header = $Header.Replace('"TextSize":0.55', '"TextSize":0.9')
$Out.Add($Header)

$Header = Copy-Actor $LevelLabel
$Header = Set-ActorName $Header 'Label Enemy Side'
$Header = Set-LabelText $Header $TextEnemy
$Header = Set-LabelColor $Header '"X":1,"Y":0.4,"Z":0.35'
$Header = [regex]::Replace($Header, '"Location":\{"X":(-?[0-9.eE+-]+),"Y":(-?[0-9.eE+-]+)', '"Location":{"X":17,"Y":-24.5')
$Header = $Header.Replace('"TextSize":0.55', '"TextSize":0.9')
$Out.Add($Header)

$Out.AddRange($Enemies)

$NewJson = $Json.Substring(0, $s) + ($Out -join ',') + $Json.Substring($e)
$NewJson = $NewJson.Replace('"Name":"Tower Showcase"', '"Name":"All Towers"')
# Camera and navmesh bounds must reach the outer columns (x = +-24) and the bases (x = +-40).
$NewJson = $NewJson.Replace('"BoxExtent":{"X":18.0,"Y":22.0,', '"BoxExtent":{"X":44.0,"Y":27.0,')
$null = $NewJson | ConvertFrom-Json   # parse check

$JsonBytes = (New-Object Text.UTF8Encoding $false).GetBytes($NewJson)
$PayloadSize = 16 + $JsonBytes.Length + $Nav.Length

$Ms = New-Object IO.MemoryStream
$W = New-Object IO.BinaryWriter $Ms
$W.Write([byte[]]$Bytes[0..15])                       # MACAWAST, version, type
$W.Write([UInt64]$PayloadSize)
$Md5 = [Security.Cryptography.MD5]::Create()
$W.Write($Md5.ComputeHash([Text.Encoding]::UTF8.GetBytes('TowerDefense/Maps/AllTowers_hhz')))
$W.Write([UInt32]0)                                    # no thumbnail
$W.Write([byte[]]$Bytes[44..51])                       # MACAWSCN
$W.Write([UInt32]1)
$W.Write([UInt32]$JsonBytes.Length)
$W.Write($JsonBytes)
$W.Write($Nav)
$W.Flush()
[IO.File]::WriteAllBytes([IO.Path]::GetFullPath($Output), $Ms.ToArray())

"Wrote $Output : actors $($Out.Count), enemy copies $($Enemies.Count), json $($JsonBytes.Length) bytes, nav $($Nav.Length) bytes"

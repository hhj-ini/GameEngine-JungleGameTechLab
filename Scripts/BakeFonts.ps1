<#
.SYNOPSIS
    글꼴 목록 파일을 읽어 게임 UI용 MTSDF 폰트 아틀라스(JSON + PNG)를 굽습니다.

.DESCRIPTION
    목록의 각 글꼴을 msdf-atlas-gen 1.4로 구워 출력 폴더에 <Name>.json과 <Name>.png를 만듭니다.
    엔진은 Content/Fonts/<Name>.json을 글꼴 이름 <Name>으로 불러옵니다.
    도구가 없으면 공식 GitHub 릴리스에서 받아 SHA-256을 확인한 뒤 .tools/msdf-atlas-gen/1.4에 풉니다.
    라이선스 파일은 출력 폴더의 Licenses/<Name>.txt로 복사해 게임과 함께 배포되게 합니다.

.PARAMETER Manifest
    글꼴 목록 JSON 경로입니다. 비우면 Games\TowerDefense\Fonts\Fonts.json입니다. 목록 안의 경로는 이 파일 기준입니다.

.PARAMETER Only
    이 이름의 글꼴만 굽습니다. 비우면 목록 전체를 굽습니다.

.EXAMPLE
    Scripts\BakeFonts.ps1
    Scripts\BakeFonts.ps1 -Only BebasNeue
#>
[CmdletBinding()]
param(
    [string]$Manifest = '',
    [string[]]$Only = @()
)

$ErrorActionPreference = 'Stop'

$ToolVersion = '1.4'
$ToolUrl = "https://github.com/Chlumsky/msdf-atlas-gen/releases/download/v$ToolVersion/msdf-atlas-gen-$ToolVersion-win64.zip"
$ToolSha256 = '55AB2BEF57B9C7BF305B610989FA8EEDA812D85BC93E632B8C39CE05B6E64E9D'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ToolDirectory = Join-Path $RepoRoot ".tools\msdf-atlas-gen\$ToolVersion"
$ToolPath = Join-Path $ToolDirectory 'msdf-atlas-gen\msdf-atlas-gen.exe'

function Get-AtlasTool {
    if (Test-Path -LiteralPath $ToolPath) {
        return $ToolPath
    }

    New-Item -ItemType Directory -Force -Path $ToolDirectory | Out-Null
    $Archive = Join-Path $ToolDirectory 'msdf-atlas-gen.zip'
    Write-Host "msdf-atlas-gen $ToolVersion 받는 중: $ToolUrl"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -Uri $ToolUrl -OutFile $Archive -UseBasicParsing

    $Hash = (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash
    if ($Hash -ne $ToolSha256) {
        Remove-Item -LiteralPath $Archive -Force
        throw "msdf-atlas-gen 압축 파일의 SHA-256이 다릅니다. 기대값 $ToolSha256, 실제값 $Hash"
    }

    Expand-Archive -LiteralPath $Archive -DestinationPath $ToolDirectory -Force
    Remove-Item -LiteralPath $Archive -Force

    if (-not (Test-Path -LiteralPath $ToolPath)) {
        throw "압축을 풀었지만 $ToolPath 가 없습니다."
    }

    return $ToolPath
}

# 문자 집합 파일의 코드 포인트를 펼칩니다. 형식: 0x숫자, 10진수, [a, b] 범위.
function Get-CharsetCodePoints([string]$Path) {
    $Text = Get-Content -LiteralPath $Path -Raw -Encoding UTF8
    $Set = New-Object 'System.Collections.Generic.HashSet[int]'

    foreach ($Match in [regex]::Matches($Text, '\[\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\]')) {
        $First = [Convert]::ToInt32($Match.Groups[1].Value, $(if ($Match.Groups[1].Value -like '0x*') { 16 } else { 10 }))
        $Last = [Convert]::ToInt32($Match.Groups[2].Value, $(if ($Match.Groups[2].Value -like '0x*') { 16 } else { 10 }))
        for ($Code = $First; $Code -le $Last; ++$Code) {
            [void]$Set.Add($Code)
        }
    }

    $Singles = [regex]::Replace($Text, '\[[^\]]*\]', ' ')
    foreach ($Match in [regex]::Matches($Singles, '0x[0-9A-Fa-f]+|\b\d+\b')) {
        $Value = $Match.Value
        [void]$Set.Add([Convert]::ToInt32($Value, $(if ($Value -like '0x*') { 16 } else { 10 })))
    }

    return $Set
}

# Windows PowerShell 5.1은 매개변수 기본값을 계산할 때 $PSScriptRoot가 비어 있으므로 여기서 정합니다.
if (-not $Manifest) {
    $Manifest = Join-Path $RepoRoot 'Games\TowerDefense\Fonts\Fonts.json'
}

$ManifestPath = (Resolve-Path -LiteralPath $Manifest).Path
$ManifestDirectory = Split-Path -Parent $ManifestPath
$List = Get-Content -LiteralPath $ManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
$OutputDirectory = [IO.Path]::GetFullPath((Join-Path $ManifestDirectory $List.Output))
$LicenseDirectory = Join-Path $OutputDirectory 'Licenses'
New-Item -ItemType Directory -Force -Path $OutputDirectory, $LicenseDirectory | Out-Null

$Tool = $null
$Failed = 0

foreach ($Font in $List.Fonts) {
    if ($Only.Count -gt 0 -and $Only -notcontains $Font.Name) {
        continue
    }

    $Sources = @(Get-ChildItem -Path (Join-Path $ManifestDirectory $Font.Source) -File -ErrorAction SilentlyContinue)
    if ($Sources.Count -eq 0) {
        if ($Font.Optional) {
            Write-Host "[$($Font.Name)] 원본 글꼴이 없어 건너뜁니다: $($Font.Source)"
            continue
        }
        Write-Error "[$($Font.Name)] 원본 글꼴이 없습니다: $($Font.Source)" -ErrorAction Continue
        ++$Failed
        continue
    }
    if ($Sources.Count -gt 1) {
        Write-Error "[$($Font.Name)] 원본 글꼴이 여러 개입니다. 하나만 두세요: $($Sources.Name -join ', ')" -ErrorAction Continue
        ++$Failed
        continue
    }

    $License = Join-Path $ManifestDirectory $Font.License
    if (-not (Test-Path -LiteralPath $License)) {
        Write-Error "[$($Font.Name)] 라이선스 파일이 없습니다: $($Font.License). 배포할 수 없으므로 굽지 않습니다." -ErrorAction Continue
        ++$Failed
        continue
    }

    if ($null -eq $Tool) {
        $Tool = Get-AtlasTool
    }

    $Charset = Join-Path $ManifestDirectory $Font.Charset
    $Json = Join-Path $OutputDirectory "$($Font.Name).json"
    $Image = Join-Path $OutputDirectory "$($Font.Name).png"

    Write-Host "[$($Font.Name)] $($Sources[0].Name) → $($Font.Name).json/.png (크기 $($Font.Size))"
    & $Tool -font $Sources[0].FullName -charset $Charset -type mtsdf -format png -imageout $Image -json $Json -size $Font.Size -pxrange 4 -square -yorigin bottom
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Json) -or -not (Test-Path -LiteralPath $Image)) {
        Write-Error "[$($Font.Name)] 굽기에 실패했습니다 (종료 코드 $LASTEXITCODE)." -ErrorAction Continue
        ++$Failed
        continue
    }

    Copy-Item -LiteralPath $License -Destination (Join-Path $LicenseDirectory "$($Font.Name).txt") -Force

    $Atlas = Get-Content -LiteralPath $Json -Raw -Encoding UTF8 | ConvertFrom-Json
    $Baked = New-Object 'System.Collections.Generic.HashSet[int]'
    foreach ($Glyph in $Atlas.glyphs) {
        [void]$Baked.Add([int]$Glyph.unicode)
    }
    $Missing = @(Get-CharsetCodePoints $Charset | Where-Object { -not $Baked.Contains($_) })
    $Sample = ($Missing | Select-Object -First 12 | ForEach-Object { [char]::ConvertFromUtf32($_) }) -join ' '
    Write-Host ("[{0}] 아틀라스 {1}×{2}, 글리프 {3}개, 글꼴에 없는 문자 {4}개 {5}" -f $Font.Name, $Atlas.atlas.width, $Atlas.atlas.height, $Atlas.glyphs.Count, $Missing.Count, $Sample)
}

if ($Failed -gt 0) {
    exit 1
}

exit 0

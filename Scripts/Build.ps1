[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_ROOT,
    [ValidateSet('Check','Editor','Import','Slice','Package','Play','Verify')] [string] $Stage = 'Check',
    [ValidateRange(2,15)] [int] $Teams = 15,
    [switch] $Portraits,
    [switch] $LowMemory,
    [switch] $IncrementalCook
)
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$projectFile = Join-Path $projectRoot 'OddDerby.uproject'
if ($Stage -in @('Play','Slice','Verify')) {
    $game = Join-Path $projectRoot 'Builds/Windows/SW Night Derby.exe'
    if (!(Test-Path -LiteralPath $game)) { throw '먼저 Package 단계를 실행하세요.' }
    if ($Stage -eq 'Play') {
        & $game -windowed -ResX=1920 -ResY=1080
    } else {
        $testTeams=if($Stage -eq 'Slice'){2}else{$Teams}
        & (Join-Path $PSScriptRoot 'CheckFestival.ps1') -Game $game -Teams $testTeams -Portraits:$Portraits
    }
    return
}
if ([string]::IsNullOrWhiteSpace($EngineRoot)) { throw 'UE_ROOT 또는 -EngineRoot로 설치된 UE 5.6 폴더를 지정하세요.' }
$engine = (Resolve-Path -LiteralPath $EngineRoot).Path
$build = Join-Path $engine 'Engine/Build/BatchFiles/Build.bat'
$uat = Join-Path $engine 'Engine/Build/BatchFiles/RunUAT.bat'
$editor = Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor.exe'
$cmd = Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$versionFile = Join-Path $engine 'Engine/Build/Build.version'
foreach ($item in @($build,$uat,$editor,$cmd,$versionFile)) {
    if (!(Test-Path -LiteralPath $item -PathType Leaf)) { throw "설치 구성 요소 누락 $item" }
}
$version = Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 6) { throw "이 소스의 API 기준은 UE 5.6.x입니다. 실제 엔진 $($version.MajorVersion).$($version.MinorVersion).$($version.PatchVersion)" }
$receipts = Join-Path $projectRoot 'Saved/Workshop'
$null = New-Item $receipts -Force -ItemType Directory
$versionPath = Join-Path $receipts 'engine-lock.json'
if (Test-Path -LiteralPath $versionPath) {
    $old = Get-Content $versionPath -Raw | ConvertFrom-Json
    if ($old.Changelist -ne $version.Changelist -or $old.PatchVersion -ne $version.PatchVersion) { throw '에디터 빌드가 변경되었습니다. Saved/Workshop/engine-lock.json을 보관하고 새 버전으로 재검증하세요.' }
} else {
    $version | ConvertTo-Json | Set-Content -LiteralPath $versionPath -Encoding UTF8
}
$compileLimits=@()
if($LowMemory){$compileLimits=@('-NoUBA','-MaxParallelActions=1')}
function CompileEditor {
    & $build OddDerbyEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE @compileLimits
    if ($LASTEXITCODE -ne 0) { throw 'UnrealBuildTool 에디터 대상 빌드 실패' }
}
function ImportAssets {
    CompileEditor
    $script = Join-Path $projectRoot 'Scripts/editor_setup.py'
    $env:ODD_DERBY_IMPORT_ID = [guid]::NewGuid().ToString()
    & $cmd $projectFile '/Engine/Maps/Entry' '-run=pythonscript' "-script=$script" -unattended -nop4 -NoSplash -UTF8Output -NullRHI
    if ($LASTEXITCODE -ne 0) { throw '에디터 임포트 실패. Saved/Logs와 Saved/Workshop/import-report.json 확인' }
    $report = Get-Content -LiteralPath (Join-Path $receipts 'import-report.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if (!$report.ok -or $report.run_id -ne $env:ODD_DERBY_IMPORT_ID -or $report.entrants -ne 15 -or $report.sound_waves -ne 39) { throw '행사판 출전 유형 15개와 음원 39개의 임포트 성공 기록을 확인할 수 없습니다.' }
    if(!(TestFestivalContent)){throw '임포트한 행사장·출전마·마구를 다시 확인해 주세요.'}
    Copy-Item -LiteralPath (Join-Path $receipts 'reference-cast.json') -Destination (Join-Path $projectRoot 'Docs/Event/ReferenceCast.json') -Force
    Copy-Item -LiteralPath (Join-Path $receipts 'event-park.json') -Destination (Join-Path $projectRoot 'Docs/Event/EventPark.json') -Force
    Copy-Item -LiteralPath (Join-Path $receipts 'track-skins.json') -Destination (Join-Path $projectRoot 'Docs/SWNight15/TrackSkinImport.json') -Force
}
function ReadReceipt([string]$SavedName,[string]$DeliveredName) {
    $path=Join-Path $receipts $SavedName
    if(!(Test-Path -LiteralPath $path -PathType Leaf)){$path=Join-Path $projectRoot "Docs/Event/$DeliveredName"}
    if(Test-Path -LiteralPath $path -PathType Leaf){return Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json}
}
function TestGameAsset([string]$Reference) {
    if($Reference -notmatch '^/Game/(?<Package>[A-Za-z0-9_/]+)\.[A-Za-z0-9_]+$'){return $false}
    return (Test-Path -LiteralPath (Join-Path $projectRoot ('Content/'+$Matches.Package+'.uasset')) -PathType Leaf)
}
function TestFestivalContent {
    foreach($relative in @('Audio/Parade','Audio/TwinJet','Environment/Materials/M_JetCore','Environment/Materials/M_JetExhaust')){
        if(!(Test-Path -LiteralPath (Join-Path $projectRoot ('Content/'+$relative+'.uasset')) -PathType Leaf)){return $false}
    }
    foreach($name in @('LapBell','RivalFill','TurfBrace','ShellGround','ShellLatch','ShellSeam')){
        if(!(TestGameAsset "/Game/Audio/${name}.${name}")){return $false}
    }
    foreach($relative in @('Content/Maps/DerbyPark.umap','Content/Audio/Race.uasset','Content/Data/rigs.json','Content/Data/entrants.json')){
        if(!(Test-Path -LiteralPath (Join-Path $projectRoot $relative) -PathType Leaf)){return $false}
    }
    $catalog=Get-Content -LiteralPath (Join-Path $projectRoot 'Content/Data/entrants.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $rigs=Get-Content -LiteralPath (Join-Path $projectRoot 'Content/Data/rigs.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $art=ReadReceipt 'reference-cast.json' 'ReferenceCast.json'
    $park=ReadReceipt 'event-park.json' 'EventPark.json'
    if(@($catalog).Count -ne 15 -or @($rigs.entrants).Count -ne 15 -or !$art.ok -or !$park.reopened -or
        $park.map -ne '/Game/Maps/DerbyPark' -or @($park.turf | Select-Object -Unique).Count -ne 12 -or
        $park.garden.newTrees -lt 1 -or $park.garden.hedgeGroups -lt 1 -or $park.garden.grassGroups -lt 1 -or $park.garden.wildflowerGroups -lt 1 -or
        @($art.species.PSObject.Properties).Count -ne 3 -or @($art.variants.PSObject.Properties).Count -ne 3 -or
        $art.maskLengthCm -lt 40 -or $art.maskLengthCm -gt 120 -or !(TestGameAsset $art.horseMask)){return $false}
    foreach($name in @('DuetRunner','DuetWait','DuetSprint','DuetFrontFall','DuetRearFall','DuetFront','DuetRear')){
        if(!(TestGameAsset "/Game/Characters/DuetHorse/${name}.${name}")){return $false}
    }
    foreach($name in @('M_HoneyKraft','M_RawLiner','M_UmberKraft')){
        if(!(TestGameAsset "/Game/Characters/DuetHorse/Paper/${name}.${name}")){return $false}
    }
    foreach($name in @('CoinBase','CoilColumn','RockRail','WindKey','CoinChute','ArcadeCoin','RoadWheel','CycleHull','AxleFork','RelayPennon')){
        if(!(TestGameAsset "/Game/Environment/Encore/${name}.${name}")){return $false}
    }
    if(!(TestGameAsset '/Game/Characters/Encore/ClockworkCoat.ClockworkCoat')){return $false}
    foreach($name in @('CourseHedgerow','CourseSedges','CourseWildflowers')){
        if(!(TestGameAsset "/Game/Environment/EventField/${name}.${name}")){return $false}
    }
    foreach($name in @('MeadowBlade','MeadowCream')){
        if(!(TestGameAsset "/Game/Environment/Materials/M_${name}.M_${name}")){return $false}
    }
    foreach($key in @('Bell','Tempo','Tuba')){
        if(!$art.species.$key.clips.Idle -or !$art.species.$key.clips.Run){return $false}
    }
    foreach($key in @('Limo','Tower','Pony')){
        if(!$art.variants.$key.clips.Idle -or !$art.variants.$key.clips.Gallop){return $false}
        if(!(Test-Path -LiteralPath (Join-Path $projectRoot "Content/Characters/FestivalHorses/${key}_Skeleton.uasset") -PathType Leaf)){return $false}
    }
    foreach($runner in $rigs.entrants){
        foreach($binding in @('horse','rider','idle','rest','gallop','ride')){
            if(!(TestGameAsset $runner.$binding)){return $false}
        }
        foreach($binding in @('coatMap','gagRider','gagHorse')){
            if($runner.$binding -and !(TestGameAsset $runner.$binding)){return $false}
        }
    }
    foreach($name in $art.geometry){
        if(!(Test-Path -LiteralPath (Join-Path $projectRoot "Content/Environment/EventField/$name.uasset") -PathType Leaf)){return $false}
    }
    foreach($map in @('BlackFiber','HoneyFiber','FiberNormal','FiberRoughness','M_RegentMane','M_GoldRegent')){
        if(!(Test-Path -LiteralPath (Join-Path $projectRoot "Content/Environment/EventField/Tack/$map.uasset") -PathType Leaf)){return $false}
    }
    return $true
}
function RequireMap {
    if(!(TestFestivalContent)){
        ImportAssets
        if(!(TestFestivalContent)){throw '행사장·출전 유형·실제 에디터 저장 기록이 불완전합니다.'}
    }
}
$archive = Join-Path $projectRoot 'Builds'
switch ($Stage) {
    'Check' { Write-Output "UE $($version.MajorVersion).$($version.MinorVersion).$($version.PatchVersion), CL $($version.Changelist) · $engine" }
    'Editor' { CompileEditor }
    'Import' { ImportAssets }
    'Package' {
        CompileEditor; RequireMap
        $extraCook = @()
        if ($IncrementalCook) { $extraCook += '-iterate' }
        if ($LowMemory) { $extraCook += '-ubtargs=-NoUBA -MaxParallelActions=1' }
        & $uat BuildCookRun "-project=$projectFile" -noP4 -platform=Win64 -clientconfig=Development -build -cook @extraCook -stage -pak -iostore -prereqs -nodebuginfo -archive "-archivedirectory=$archive" -map=/Game/Maps/DerbyPark -utf8output
        if ($LASTEXITCODE -ne 0) { throw 'Windows 패키징 실패. RunUAT 로그 확인' }
        if (!(Test-Path -LiteralPath (Join-Path $archive 'Windows/OddDerby.exe'))) { throw '패키지 루트에서 게임 실행파일을 찾지 못했습니다.' }
        & (Join-Path $PSScriptRoot 'IncludeNotices.ps1') -WindowsFolder (Join-Path $archive 'Windows')
    }
}

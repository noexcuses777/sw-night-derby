[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Game,
    [ValidateRange(2,15)][int]$Teams=15,
    [ValidateSet(1024,1280,1920,2560)][int]$Width=1920,
    [ValidateRange(0,2160)][int]$Height=0,
    [switch]$RealTime,
    [switch]$Offscreen,
    [switch]$Record,
    [switch]$NoFrames,
    [switch]$Portraits,
    [switch]$PortraitSession,
    [switch]$Acts,
    [switch]$LongNames,
    [switch]$TAA,
    [switch]$FXAA,
    [ValidateSet(20,30)][int]$SampleRate=30,
    [uint32]$Seed,
    [string]$RunRoot
)
$ErrorActionPreference='Stop'
$exe=(Resolve-Path -LiteralPath $Game).Path
if(!$RunRoot){$RunRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'Saved/FestivalChecks'}
$session=Join-Path $RunRoot ('field-'+$Teams+'-'+[Guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $session -Force
$session=(Resolve-Path -LiteralPath $session).Path
if($Height -eq 0){$Height=[int]($Width*9/16)}
$log=Join-Path $session 'festival.log'
$launch=@('-windowed','-ForceRes','-nosplash',"-ResX=$Width","-ResY=$height",
    "-FestivalCheck=$Teams", ('-UserDir="{0}"' -f $session), ('-abslog="{0}"' -f $log))
if($TAA -and $FXAA){throw '한 번에 한 가지 안티앨리어싱 방식을 선택하세요.'}
if($TAA){$launch+='-ExecCmds="r.AntiAliasingMethod 2"'}
if($FXAA){$launch+='-ExecCmds="r.AntiAliasingMethod 1,r.ScreenPercentage 100"'}
if($PSBoundParameters.ContainsKey('Seed')){$launch+="-FestivalSeed=$Seed"}
if($NoFrames){$launch+='-FestivalNoFrames'}
if($RealTime -and $Offscreen){$launch+='-RenderOffscreen'}
if($Portraits){$launch+='-FestivalPortraits'}
if($LongNames){$launch+='-FestivalLongNames'}
if($PortraitSession){
    if($Teams -ne 15 -or $NoFrames -or $Record){throw '선택 사진 촬영에는 15팀의 소개 화면이 필요합니다.'}
    $launch+=@('-FestivalPortraits','-FestivalPortraitSession')
}
if($Acts){
    if($Record -or $NoFrames){throw '기술별 검수 사진은 별도의 화면 검수에서 촬영합니다.'}
    $launch+='-FestivalActs'
}
if($Record -and $NoFrames){throw 'Record와 NoFrames를 함께 사용할 수 없습니다.'}
if($Record){
    # An offscreen window is unfocused. UE mutes its master bus by default.
    # This process-only override keeps the recorded mix on its normal gain.
    $launch+=@('-RenderOffscreen','-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0',
        '-FestivalFilm','-DerbyRecord','-DerbyRecordSeconds=265')
}
if($PSBoundParameters.ContainsKey('SampleRate') -and ($Record -or $RealTime)){throw '고정 시간 간격은 무음 화면 검수에서만 지정할 수 있습니다.'}
if(!$Record -and !$RealTime){$launch+=@('-RenderOffscreen','-unattended','-nosound','-benchmark',"-fps=$SampleRate")}
$style=if(($RealTime -and !$Offscreen)  ){'Normal'}else{'Hidden'}
Write-Output "시험 $Teams 팀, $Width x $height. 실행 폴더 $session"
$process=Start-Process -FilePath $exe -ArgumentList $launch -WindowStyle $style -PassThru -Wait
$status=@(Get-ChildItem -LiteralPath $session -Recurse -Filter 'status.txt' -File)
if($status.Count -ne 1){throw "게임 검수 기록을 찾지 못했습니다. $log"}
Get-Content $status[0].FullName | Select-Object -Last 5 | Write-Output
if($process.ExitCode -ne 0 -or !(Select-String -LiteralPath $status[0].FullName -Pattern '^PASS ' -Quiet)){
    throw "패키지 시험이 중단됐습니다. $($status[0].FullName)"
}
$evidence=$status[0].Directory.FullName
$pngs=@(Get-ChildItem -LiteralPath $evidence -Filter '*.png' -File)
if($NoFrames){
    if($pngs.Count -ne 0){throw '무촬영 시험에서 PNG가 발견되었습니다.'}
    if($RealTime -and !(Test-Path -LiteralPath (Join-Path $evidence 'frames.csv'))){throw '실제 프레임 간격 파일 누락'}
}else{
    Add-Type -AssemblyName System.Drawing
    $manifest=@(foreach($file in $pngs){
        $bitmap=New-Object Drawing.Bitmap -ArgumentList $file.FullName
        try{
            if($bitmap.Width -ne $Width -or $bitmap.Height -ne $height){throw "$($file.Name) 가로세로 불일치"}
            $colours=[Collections.Generic.HashSet[int]]::new()
            for($iy=1;$iy -le 17;$iy++){for($ix=1;$ix -le 29;$ix++){
                $x=[int]($bitmap.Width*$ix/30);$y=[int]($bitmap.Height*$iy/18)
                $null=$colours.Add($bitmap.GetPixel($x,$y).ToArgb())
            }}
            if($colours.Count -lt 16){throw "$($file.Name) 화면에 서로 다른 색의 표본이 부족합니다."}
            [pscustomobject]@{file=$file.Name;width=$bitmap.Width;height=$bitmap.Height;sampledColours=$colours.Count;sha256=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash}
        } finally {$bitmap.Dispose()}
    })
    if($manifest.Count -lt $Teams+16){throw '필수 게임 캡처가 부족합니다.'}
    $manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $evidence 'images.json') -Encoding UTF8
    Write-Output "$($manifest.Count)장 원본 PNG의 크기, 표본 색, SHA-256 확인"
}
if($Record){
    $recordings=@(Get-ChildItem -LiteralPath $session -Recurse -Filter recording.json -File)
    if($recordings.Count -ne 1){throw 'UE 게임 녹화 영수증을 찾을 수 없습니다.'}
    $movie=Get-Content -LiteralPath $recordings[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    if(!$movie.audio -or $movie.image_errors -gt 0 -or $movie.images -lt 100){throw "녹화 화면 또는 게임 소리 확인 필요 $($recordings[0].FullName)"}
    & (Join-Path $PSScriptRoot 'TestFestivalMix.ps1') -Wave (Join-Path $recordings[0].DirectoryName 'GameMix.wav') -Report (Join-Path $evidence 'recording-audio-test.json')
    Write-Output "녹화 폴더 $($recordings[0].Directory.FullName)"
}
$gameFolder=Split-Path -Parent $exe
$relativeFiles=@([IO.Path]::GetFileName($exe),'OddDerby/Binaries/Win64/OddDerby.exe')
foreach($name in @('entrants.json','rigs.json','prop_motion.json','performances.json','animal_saddles.bin','twin_saddles.bin','saddle_cloths.json','SaddleNumbers.png','FittedSaddleNumbers.png','registration_service.json')){
    $relativeFiles+="OddDerby/Content/Data/$name"
}
$relativeFiles+="OddDerby/Content/Data/mount_clearance.bin"
$portraitsFolder=Join-Path $gameFolder 'OddDerby/Content/Data/FestivalPortraits'
if(Test-Path -LiteralPath $portraitsFolder -PathType Container){
    foreach($i in 0..14){$relativeFiles+="OddDerby/Content/Data/FestivalPortraits/$i.jpg"}
}
$files=@(foreach($rel in $relativeFiles){Get-Item -LiteralPath (Join-Path $gameFolder $rel)}
    Get-ChildItem (Join-Path $gameFolder 'OddDerby/Content/Paks') -File | Where-Object {$_.Extension -in @('.utoc','.ucas','.pak')})
$stamp=@(foreach($file in $files){[ordered]@{file=$file.FullName.Substring($gameFolder.Length+1).Replace('\','/');size=$file.Length;sha256=(Get-FileHash -LiteralPath $file.FullName).Hash}})
$stamp | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'package-files.json') -Encoding UTF8
Write-Output "검수 기록 $evidence"

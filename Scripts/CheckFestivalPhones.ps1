[CmdletBinding()]
param([Parameter(Mandatory)][string]$Game,[string]$RunRoot,[switch]$LogicOnly,[switch]$Online,[string]$RelayOrigin,[switch]$CaptureQr,[switch]$CheckLocalName)
$ErrorActionPreference='Stop'
$exe=(Resolve-Path -LiteralPath $Game).Path
$project=Split-Path $PSScriptRoot -Parent
if(!$RunRoot){$RunRoot=Join-Path $project 'Saved/FestivalChecks'}
$work=Join-Path $RunRoot ('phones-'+[Guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $work -Force
$work=(Resolve-Path -LiteralPath $work).Path
$chrome=if($env:ODD_TEST_CHROME){$env:ODD_TEST_CHROME}else{"$env:ProgramFiles/Google/Chrome/Application/chrome.exe"}
if(!(Test-Path -LiteralPath $chrome -PathType Leaf)){throw '시험용 Chrome의 경로를 ODD_TEST_CHROME 환경 변수에 설정해 주세요.'}
$node=(Get-Command node -ErrorAction Stop).Source
$browserTest=Join-Path $project 'Tests/EventPhoneBrowser.mjs'
$browser=Join-Path $work 'PhoneBrowser'
$log=Join-Path $work 'game.log'
$launch=@('-nullrhi','-nosound','-unattended','-RenderOffscreen','-windowed','-ResX=640','-ResY=360',
    '-FestivalCheck=2','-FestivalPhoneCheck','-ExecCmds="t.MaxFPS 20"',('-UserDir="{0}"' -f $work),('-abslog="{0}"' -f $log))
if($Online){$launch+='-FestivalOnlinePhones'}
if($CheckLocalName){
    if(!$Online -or $RelayOrigin -ne 'http://127.0.0.1:8718'){throw '기존 이름 보호 시험에는 별도 로컬 검사 주소 127.0.0.1:8718을 사용하세요.'}
    $launch+='-FestivalPriorSeatCheck'
}
if($RelayOrigin){$launch+=('-FestivalRelay="'+$RelayOrigin+'"')}
if($CaptureQr){
    $launch=@($launch | Where-Object {$_ -notin @('-nullrhi','-ResX=640','-ResY=360')})
    $launch+=@('-FestivalQrPicture','-ResX=1280','-ResY=720')
}
$gameProcess=Start-Process -FilePath $exe -ArgumentList $launch -WindowStyle Hidden -PassThru
$deadline=[DateTime]::UtcNow.AddSeconds(150)
do {
    $address=Get-ChildItem -LiteralPath $work -Recurse -File -Filter 'phone-join.tmp' | Select-Object -First 1
    if($address){break}
    if($gameProcess.HasExited){throw "패키지가 참가 접수를 열기 전에 종료됐습니다. $log"}
    Start-Sleep -Milliseconds 250
}while([DateTime]::UtcNow -lt $deadline)
if(!$address){throw "패키지의 로컬 참가 접수가 열리지 않았습니다. $log"}
$testJoin=[IO.File]::ReadAllText($address.FullName).Trim()
$photoMode=if($LogicOnly){'logic-only'}else{'full'}
& $node $browserTest packaged $browser $address.DirectoryName $photoMode
if($LASTEXITCODE){throw '모바일 화면 두 개의 실제 선택·등록 또는 경주 마감 확인이 실패했습니다.'}
if(!$gameProcess.WaitForExit(45000)){throw "패키지 시험이 종료되지 않았습니다. $log"}
$receipt=Join-Path $address.DirectoryName 'phone-status.txt'
if($gameProcess.ExitCode -ne 0 -or !(Test-Path -LiteralPath $receipt) -or
    !(Select-String -LiteralPath $receipt -Pattern '^PASS ' -Quiet)){throw "패키지 검수 기록 확인 필요. $log"}
Copy-Item -LiteralPath $receipt -Destination $browser -Force
$meta=[ordered]@{executable=[IO.Path]::GetFileName($exe);sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;finishedUtc=[DateTime]::UtcNow.ToString('o');renderer='NullRHI';connection='loopback';browser=(Get-Item -LiteralPath $chrome).VersionInfo.ProductVersion}
if($Online){$meta['connection']=if($RelayOrigin){$RelayOrigin}else{'configured internet relay'}}
if($Online -and $testJoin.StartsWith('https://')){
    $deadline=[DateTime]::UtcNow.AddSeconds(25)
    do{
        $code= & curl.exe --silent --max-time 4 --output NUL --write-out '%{http_code}' $testJoin
        if($code -in @('404','410')){break}
        Start-Sleep -Milliseconds 600
    }while([DateTime]::UtcNow -lt $deadline)
    if($code -notin @('404','410')){throw '운영 노트북 종료 후 인터넷 시험 방 폐쇄 상태를 확인할 수 없습니다.'}
    $meta['closedRoomHttpStatus']=[int]$code
    $meta['connection']=([uri]$testJoin).GetLeftPart([System.UriPartial]::Authority)
}
if($CaptureQr){
    $shot=Join-Path $address.DirectoryName 'phone-qr.png'
    if(!(Test-Path -LiteralPath $shot)){throw '운영진 QR 화면 캡처가 저장되지 않았습니다.'}
    Copy-Item -LiteralPath $shot -Destination $browser -Force
    $meta['renderer']='GPU'
}
if($inner=Get-Item -LiteralPath (Join-Path (Split-Path $exe -Parent) 'OddDerby/Binaries/Win64/OddDerby.exe') -ErrorAction SilentlyContinue){
    $meta['gameBinarySha256']=(Get-FileHash -LiteralPath $inner.FullName -Algorithm SHA256).Hash
}
$meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $browser 'package-checks.json') -Encoding UTF8
Write-Output "패키지 연동 시험 통과. 참가 화면과 기록은 $browser 에 있습니다."

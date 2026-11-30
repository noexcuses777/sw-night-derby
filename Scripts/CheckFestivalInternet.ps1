[CmdletBinding()]
param([Parameter(Mandatory)][string]$Game,[Parameter(Mandatory)][string]$RunRoot,[switch]$CaptureQr,[switch]$CheckLocalName)
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot -Parent
$node=(Get-Command node -ErrorAction Stop).Source
$rootPath=[IO.Path]::GetFullPath((Join-Path (Get-Location) $RunRoot))
$null=New-Item -ItemType Directory -Force -Path $rootPath
$port=if($CheckLocalName){8718}else{8723}
$entry=if($CheckLocalName){'Tests/InspectPhonePayload.mjs'}else{'RegistrationRelay/local.mjs'}
$outFile=Join-Path $rootPath 'relay-inspection.txt'
$errFile=Join-Path $rootPath 'relay-errors.txt'
$server=Start-Process $node -WorkingDirectory $project -ArgumentList @($entry,$port) -WindowStyle Hidden -PassThru -RedirectStandardOutput $outFile -RedirectStandardError $errFile
try {
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    $origin="http://127.0.0.1:$port"
    do {
        if($server.HasExited){throw (Get-Content -Raw -LiteralPath $errFile)}
        try{$up=(Invoke-WebRequest -UseBasicParsing -Uri ($origin+'/') -TimeoutSec 2).StatusCode -eq 200}
        catch{$up=$false;Start-Sleep -Milliseconds 200}
    }while(!$up -and [DateTime]::UtcNow -lt $deadline)
    if(!$up){throw '로컬 접수 서비스에 연결할 수 없습니다.'}
    & (Join-Path $PSScriptRoot 'CheckFestivalPhones.ps1') -Game $Game -RunRoot $rootPath -Online -RelayOrigin $origin -CaptureQr:$CaptureQr -CheckLocalName:$CheckLocalName
    if($CheckLocalName){
        if(!$server.WaitForExit(15000) -or $server.ExitCode -ne 0 -or !(Select-String -LiteralPath $outFile -Pattern '^PASS ' -Quiet)){
            throw '기존 참가자 이름과 PIN의 전송 제외 검증이 완료되지 않았습니다.'
        }
        Get-Content -LiteralPath $outFile -Encoding UTF8 | Select-String -Pattern '^PASS '
    }
} finally {
    if(!$server.HasExited){$server.Kill();$server.WaitForExit(5000) | Out-Null}
}

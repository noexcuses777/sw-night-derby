param([Parameter(Mandatory)][string]$WindowsFolder,[switch]$RequirePortraits)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$target=(Resolve-Path -LiteralPath $WindowsFolder).Path
if (!(Test-Path -LiteralPath (Join-Path $target 'OddDerby.exe'))) {throw 'Windows 패키지를 찾을 수 없습니다.'}
$bootstrap=Join-Path $target 'OddDerby.exe'
$launcher=Join-Path $target 'SW Night Derby.exe'
$skinCredit=Join-Path $target 'Credits/ArtSource/TrackSkins'
$null=New-Item -ItemType Directory -Force -Path $skinCredit
Copy-Item -LiteralPath (Join-Path $projectRoot 'Source/OddDerby/ThirdParty/QrCode/LICENSE.txt') -Destination (Join-Path $target 'Credits/QR-Code-generator-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'ArtSource/TrackSkins/README.md') -Destination $skinCredit -Force
if(!(Test-Path -LiteralPath $launcher) -or (Get-FileHash -LiteralPath $bootstrap).Hash -ne (Get-FileHash -LiteralPath $launcher).Hash){
    Copy-Item -LiteralPath $bootstrap -Destination $launcher -Force
}
foreach ($relative in @('Docs/AssetManifest.md','Docs/SWNight12/Reference.md','ArtSource/Encore/LICENSE.md','ArtSource/DuetHorse/LICENSE.md','Docs/SWNight/Attachments.md','Docs/SWNight/Motion.md','Docs/SWNight/motion-core.txt','Docs/Audio.md','Docs/Event/ReferenceCast.json','Docs/Event/Conformations.json','Docs/Event/EventPark.json','Docs/Event/Landscape.md','Docs/Event/TurfSamples.json','ArtSource/RigLab/LICENSE.md','ArtSource/EventField/LICENSE.md','ArtSource/FestivalHorses/LICENSE.md','ArtSource/EventField/species.json','ArtSource/Planting/LICENSE.md','ArtSource/Ground/sources.json','ArtSource/Planting/sources.json','AudioSource/Instruments/LICENSE-VSCO.txt','Content/UI/OFL-NotoSansKR.txt')) {
    $out=Join-Path (Join-Path $target 'Credits') $relative
    $null=New-Item -ItemType Directory -Force -Path (Split-Path -Parent $out)
    Copy-Item -LiteralPath (Join-Path $projectRoot $relative) -Destination $out -Force
}
$operator=[IO.File]::ReadAllText((Join-Path $projectRoot 'Docs/Festival/Operator.md'))
$operator=$operator.Replace('../SWNight12/','SWNight12/').Replace('../SWNight13/','SWNight13/').Replace('../SWNight14/','SWNight14/').Replace('../SWNight15/','SWNight15/').Replace('../SWNight16/','SWNight16/').Replace('../SWNight17/','SWNight17/').Replace('../EventRegistration.md','EventRegistration.md')
Copy-Item -LiteralPath (Join-Path $projectRoot 'Docs/audio_qc.json') -Destination (Join-Path $target 'Credits/Docs/audio_qc.json') -Force
[IO.File]::WriteAllText((Join-Path $target 'README.md'),$operator,[Text.UTF8Encoding]::new($false))
$proofDir=Join-Path $target 'SWNight12'
$null=New-Item -ItemType Directory -Force -Path $proofDir
foreach($name in @('Reference.md','Participants.md','EventCoreChecks.txt','Verification.md','Performance/1080p.json')){
    $source=Join-Path $projectRoot "Docs/SWNight12/$name"
    if(Test-Path -LiteralPath $source){
        $destination=Join-Path $proofDir $name
        $null=New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination)
        Copy-Item -LiteralPath $source -Destination $destination -Force
    }
}
Copy-Item -LiteralPath (Join-Path $projectRoot 'Docs/EventRace.md') -Destination (Join-Path $target 'EventRace.md') -Force
foreach($edition in @('SWNight13','SWNight14','SWNight15','SWNight16','SWNight17')){
$currentNotes=Join-Path $projectRoot ('Docs/'+$edition)
if(Test-Path -LiteralPath $currentNotes){
    $outNotes=Join-Path $target $edition
    $null=New-Item -ItemType Directory -Force -Path $outNotes
    foreach($doc in Get-ChildItem -LiteralPath $currentNotes -File){
        Copy-Item -LiteralPath $doc.FullName -Destination (Join-Path $outNotes $doc.Name) -Force
    }
    $reference=Join-Path $currentNotes 'Reference.md'
    if(Test-Path -LiteralPath $reference -PathType Leaf){
        $creditNotes=Join-Path $target ('Credits/Docs/'+$edition)
        $null=New-Item -ItemType Directory -Force -Path $creditNotes
        Copy-Item -LiteralPath $reference -Destination (Join-Path $creditNotes 'Reference.md') -Force
    }
    $timings=Join-Path $currentNotes 'Performance/1080p.json'
    if(Test-Path -LiteralPath $timings -PathType Leaf){
        $outTiming=Join-Path $outNotes 'Performance'
        $null=New-Item -ItemType Directory -Force -Path $outTiming
        Copy-Item -LiteralPath $timings -Destination (Join-Path $outTiming '1080p.json') -Force
        $frameNote=Join-Path $currentNotes 'Performance/FrameTiming.md'
        if(Test-Path -LiteralPath $frameNote -PathType Leaf){
            Copy-Item -LiteralPath $frameNote -Destination (Join-Path $outTiming 'FrameTiming.md') -Force
        }
    }
    if($edition -in @('SWNight14','SWNight15','SWNight16')){
        $mediaNotes=Join-Path $currentNotes 'Video'
        if(Test-Path -LiteralPath $mediaNotes -PathType Container){
            $outMedia=Join-Path $outNotes 'Video'
            $null=New-Item -ItemType Directory -Force -Path $outMedia
            foreach($file in Get-ChildItem -LiteralPath $mediaNotes -File){
                Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $outMedia $file.Name) -Force
            }
        }
    }
    if($edition -eq 'SWNight16'){
        $projection=Join-Path $currentNotes 'Projection'
        if(Test-Path -LiteralPath $projection -PathType Container){
            $outProjection=Join-Path $outNotes 'Projection'
            $null=New-Item -ItemType Directory -Path $outProjection -Force
            Get-ChildItem -LiteralPath $projection -Filter '*.json' -File | ForEach-Object {
                Copy-Item -LiteralPath $_.FullName -Destination $outProjection -Force
            }
        }
    }
    if($edition -eq 'SWNight14'){
        $creditNotes=Join-Path $target 'Credits/Docs/SWNight14'
        $null=New-Item -ItemType Directory -Force -Path $creditNotes
        foreach($name in @('Duet.md','DuetContact.json','DuetImport.json','SourceAudio.json')){
            $note=Join-Path $currentNotes $name
            if(Test-Path -LiteralPath $note){Copy-Item -LiteralPath $note -Destination (Join-Path $creditNotes $name) -Force}
        }
        $sourceReadme=Join-Path $projectRoot 'ArtSource/DuetHorse/README.md'
        Copy-Item -LiteralPath $sourceReadme -Destination (Join-Path $target 'Credits/ArtSource/DuetHorse/README.md') -Force
        $duet=Join-Path $outNotes 'Duet.md'
        if(Test-Path -LiteralPath $duet){
            $body=[IO.File]::ReadAllText($duet).Replace('../../ArtSource/DuetHorse/','../Credits/ArtSource/DuetHorse/')
            [IO.File]::WriteAllText($duet,$body,[Text.UTF8Encoding]::new($false))
        }
    }
}
}
Copy-Item -LiteralPath (Join-Path $projectRoot 'Docs/EventRegistration.md') -Destination (Join-Path $target 'EventRegistration.md') -Force
$photos=Join-Path $projectRoot 'Content/Data/FestivalPortraits'
$photoReceipt=Join-Path $projectRoot 'Docs/Event/FestivalPortraits.json'
if((Test-Path -LiteralPath $photos -PathType Container) -or $RequirePortraits){
    if(!(Test-Path -LiteralPath $photoReceipt -PathType Leaf)){throw '참가 접수 사진과 일치하는 FestivalPortraits.json을 확인해 주세요.'}
    $rows=@(Get-Content -LiteralPath $photoReceipt -Raw -Encoding UTF8 | ConvertFrom-Json)
    $catalog=Get-Content -LiteralPath (Join-Path $projectRoot 'Content/Data/entrants.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if($rows.Count -ne 15 -or @($rows.kind | Sort-Object -Unique).Count -ne 15){
        if($RequirePortraits){throw '참가 접수용 사진 15종이 필요합니다.'}
        Write-Output '이번 빌드에서 15종을 촬영한 뒤 -RequirePortraits로 최종 동봉하세요.'
        return
    }
    foreach($i in 0..14){
        $row=@($rows | Where-Object kind -eq $i)
        $source=Join-Path $photos "$i.jpg"
        if(!$RequirePortraits -and $row.Count -eq 1 -and $row[0].type -cne $catalog[$i].name){
            Write-Output '출전마 목록이 변경되었습니다. 새 실행본에서 소개 사진을 촬영한 후 최종 배포본에 연결하세요.'
            return
        }
        if($row.Count -ne 1 -or $row[0].type -cne $catalog[$i].name -or $row[0].image -ne "$i.jpg" -or !(Test-Path -LiteralPath $source -PathType Leaf) -or
            (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $row[0].sha256){
            throw "실제 게임에서 만든 참가 사진 또는 해시 불일치 $i.jpg"
        }
    }
    $staged=Join-Path $target 'OddDerby/Content/Data/FestivalPortraits'
    $null=New-Item -ItemType Directory -Path $staged -Force
    foreach($i in 0..14){Copy-Item -LiteralPath (Join-Path $photos "$i.jpg") -Destination (Join-Path $staged "$i.jpg") -Force}
    $creditDir=Join-Path $target 'Credits/Docs/Event'
    $null=New-Item -ItemType Directory -Path $creditDir -Force
    Copy-Item -LiteralPath $photoReceipt -Destination (Join-Path $creditDir 'FestivalPortraits.json') -Force
}
# Incremental UAT archives may retain the two old generated betting files.
# Keep an unrelated file from a manually edited archive intact.
$legacyRules=Join-Path $target 'Rules.md'
if ((Test-Path -LiteralPath $legacyRules -PathType Leaf) -and (Select-String -LiteralPath $legacyRules -Pattern '^# 경주 규칙과 저장 기록' -Quiet)){
    Remove-Item -LiteralPath $legacyRules -Force
}
$legacyJson=Join-Path $target 'OddDerby/Content/Data/default_rules.json'
if ((Test-Path -LiteralPath $legacyJson -PathType Leaf) -and (Select-String -LiteralPath $legacyJson -Pattern '"odds100"' -Quiet)){
    Remove-Item -LiteralPath $legacyJson -Force
}

[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$EvidenceFolder,
    [string]$OutputDirectory,
    [string]$ReceiptPath,
    [string]$CropPlan,
    [string]$ContactSheet
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$source=(Resolve-Path -LiteralPath $EvidenceFolder).Path
$catalog=Get-Content -LiteralPath (Join-Path $root 'Content/Data/entrants.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$lineupFile=Join-Path $source 'portrait-roster.txt'
if(!(Test-Path -LiteralPath $lineupFile -PathType Leaf)){throw '이번 빌드가 촬영한 종류 목록 portrait-roster.txt가 필요합니다.'}
$lineup=@(Get-Content -LiteralPath $lineupFile -Encoding UTF8)
if($lineup.Count -ne 15 -or @($catalog).Count -ne 15){throw '촬영된 경기의 종류 수와 프로젝트 목록을 확인해 주세요.'}
foreach($i in 0..14){if($lineup[$i] -cne $catalog[$i].name){throw "이전 출전마 사진을 새 종류에 연결할 수 없습니다. 종류 $($i+1)"}}
if(!$OutputDirectory){$OutputDirectory=Join-Path $root 'Content/Data/FestivalPortraits'}
if(!$ReceiptPath){$ReceiptPath=Join-Path $root 'Docs/Event/FestivalPortraits.json'}
if(!$CropPlan){
    $published=Join-Path $root 'Docs/Event/PortraitFraming.json'
    if(Test-Path -LiteralPath $published -PathType Leaf){$CropPlan=$published}
}
$temp=Join-Path (Join-Path $root 'Saved/Workshop') ('portraits-'+[guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $temp -Force
$settings=@{}
if($CropPlan){
    foreach($item in @(Get-Content -LiteralPath $CropPlan -Raw -Encoding UTF8 | ConvertFrom-Json)){
        $id=[int]$item.kind
        if($id -lt 0 -or $id -gt 14 -or $settings.ContainsKey($id)){throw '크롭 목록에 잘못되거나 중복된 종류 번호가 있습니다.'}
        $settings[$id]=$item
    }
}
Add-Type -AssemblyName System.Drawing
$width=960
$height=720
$codec=[Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
$parameters=[Drawing.Imaging.EncoderParameters]::new(1)
$quality=[Drawing.Imaging.EncoderParameter]::new([Drawing.Imaging.Encoder]::Quality,[long]93)
$parameters.Param[0]=$quality
$seen=[Collections.Generic.HashSet[string]]::new()
try {
    $rows=@(foreach($kind in 0..14){
        $filename='portrait-{0:d2}.png' -f ($kind+1)
        $inputFile=Join-Path $source $filename
        if(!(Test-Path -LiteralPath $inputFile -PathType Leaf)){throw "필수 게임 캡처 누락 $filename"}
        $hash=(Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash
        if(!$seen.Add($hash)){throw "중복된 원본 게임 캡처 $filename"}
        $img=[Drawing.Bitmap]::new($inputFile)
        $thumb=[Drawing.Bitmap]::new($width,$height,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
        $graphics=[Drawing.Graphics]::FromImage($thumb)
        try {
            if($img.Width -lt 640 -or $img.Height -lt 360 -or $img.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid){
                throw "PNG 형식이나 원본 화면 해상도를 확인해 주세요. $filename"
            }
            if(!$settings.ContainsKey($kind)){throw "캐릭터 영역 기록이 필요합니다. $filename"}
            $c=$settings[$kind]
            if(!($c.left -ge 0 -and $c.right -gt $c.left -and $c.right -le 1 -and $c.top -ge 0 -and $c.bottom -gt $c.top -and $c.bottom -le 1)){throw "캐릭터 영역을 확인해 주세요. $filename"}
            $left=$img.Width*$c.left;$right=$img.Width*$c.right
            $top=$img.Height*$c.top;$bottom=$img.Height*$c.bottom
            # Keep a clear border around the complete costume, including its tallest accessory.
            $cw=[Math]::Max(($right-$left)/.84,($bottom-$top)/.84*$width/$height)
            $cw=[Math]::Min($cw,[Math]::Min($img.Width,$img.Height*$width/$height))
            $ch=$cw*$height/$width
            $x=[Math]::Max(0.,[Math]::Min(($left+$right-$cw)*.5,$img.Width-$cw))
            $y=[Math]::Max(0.,[Math]::Min(($top+$bottom-$ch)*.5,$img.Height-$ch))
            $margins=@((($left-$x)/$cw),(($top-$y)/$ch),(($x+$cw-$right)/$cw),(($y+$ch-$bottom)/$ch))
            if(($margins | Measure-Object -Minimum).Minimum -lt .049){throw "전신 주변에 5% 여백을 확보하지 못했습니다. $filename"}
            $rect=[Drawing.RectangleF]::new([float]$x,[float]$y,[float]$cw,[float]$ch)
            $graphics.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $graphics.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::HighQuality
            $graphics.DrawImage($img,[Drawing.RectangleF]::new(0,0,$width,$height),$rect,[Drawing.GraphicsUnit]::Pixel)
            $file=Join-Path $temp "$kind.jpg"
            $thumb.Save($file,$codec,$parameters)
            $samples=[Collections.Generic.HashSet[int]]::new()
            for($sy=10;$sy -lt $height;$sy+=20){for($sx=10;$sx -lt $width;$sx+=20){$null=$samples.Add($thumb.GetPixel($sx,$sy).ToArgb())}}
            if($samples.Count -lt 20 -or (Get-Item -LiteralPath $file).Length -gt 1048576){throw "출전마 사진의 크기나 화면 표본이 올바르지 않습니다. $filename"}
            [pscustomobject]@{
                kind=$kind;type=$lineup[$kind];source=$filename;sourceSHA256=$hash;sourceWidth=$img.Width;sourceHeight=$img.Height
                crop=@([Math]::Round($x,2),[Math]::Round($y,2),[Math]::Round($cw,2),[Math]::Round($ch,2))
                subjectBounds=@($c.left,$c.top,$c.right,$c.bottom)
                subjectMargins=@($margins | ForEach-Object {[Math]::Round($_,4)})
                image="$kind.jpg";width=$width;height=$height;sha256=(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
            }
        } finally {$graphics.Dispose();$thumb.Dispose();$img.Dispose()}
    })
} finally {$parameters.Dispose()}
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
$null=New-Item -ItemType Directory -Path (Split-Path -Parent ([IO.Path]::GetFullPath($ReceiptPath))) -Force
foreach($row in $rows){
    $candidate=Join-Path $temp $row.image
    Copy-Item -LiteralPath $candidate -Destination (Join-Path $OutputDirectory $row.image) -Force
}
$rows | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $ReceiptPath -Encoding UTF8
if($ContactSheet){
    $board=[Drawing.Bitmap]::new(1080,912)
    $brush=[Drawing.Graphics]::FromImage($board)
    $font=[Drawing.Font]::new('Malgun Gothic',11)
    $names=Get-Content -LiteralPath (Join-Path $root 'Content/Data/entrants.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    try {
        $brush.Clear([Drawing.Color]::FromArgb(16,36,27))
        $brush.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        foreach($row in $rows){
            $x=270*($row.kind%4);$y=228*[Math]::Floor($row.kind/4)
            $img=[Drawing.Bitmap]::new((Join-Path $OutputDirectory $row.image))
            try{$brush.DrawImage($img,[int]$x,[int]$y,270,203)}finally{$img.Dispose()}
            $label=('{0:d2}  {1}' -f ($row.kind+1),$names[$row.kind].name)
            $brush.DrawString($label,$font,[Drawing.Brushes]::Ivory,[single]($x+6),[single]($y+204))
        }
        $board.Save([IO.Path]::GetFullPath($ContactSheet),[Drawing.Imaging.ImageFormat]::Jpeg)
    } finally{$font.Dispose();$brush.Dispose();$board.Dispose()}
}
Write-Output "실제 게임 PNG 15장으로 참가 사진 960×720 JPEG를 저장했습니다. $OutputDirectory"
Write-Output "원본 해시와 크롭 좌표 $ReceiptPath"

[CmdletBinding()]
param([Parameter(Mandatory)][string]$Wave,[Parameter(Mandatory)][string]$Report)
$ErrorActionPreference='Stop'
$reader=[IO.BinaryReader]::new([IO.File]::OpenRead($wave))
try{
    $ascii=[Text.Encoding]::ASCII
    if($ascii.GetString($reader.ReadBytes(4)) -ne 'RIFF'){throw '녹화 PCM 컨테이너 오류'}
    $null=$reader.ReadUInt32()
    if($ascii.GetString($reader.ReadBytes(4)) -ne 'WAVE'){throw '녹화 WAV 형식 오류'}
    $rate=0;$dataStart=-1L;$dataLength=0L
    while($reader.BaseStream.Position+8 -le $reader.BaseStream.Length){
        $id=$ascii.GetString($reader.ReadBytes(4));$length=$reader.ReadUInt32();$start=$reader.BaseStream.Position
        if($start+$length -gt $reader.BaseStream.Length){throw '녹화 음향 파일이 잘렸습니다.'}
        if($id -eq 'fmt '){
            $format=$reader.ReadUInt16();$channels=$reader.ReadUInt16();$rate=$reader.ReadUInt32()
            $bytesPerSecond=$reader.ReadUInt32();$align=$reader.ReadUInt16();$bits=$reader.ReadUInt16()
            # UE 5.6 records stereo PCM blocks with a 2-byte sample alignment in its WAV header.
                # Derive the physical frame size from channels, sample width, and byte rate.
                if($format -ne 1 -or $channels -ne 2 -or $bits -ne 16 -or ($align -ne 4 -and $align -ne 2) -or $bytesPerSecond -ne 4*$rate){throw '스테레오 PCM16 형식을 기대합니다.'}
        }elseif($id -eq 'data'){$dataStart=$start;$dataLength=[long]$length;break}
        $reader.BaseStream.Position=$start+$length+($length%2)
    }
    if($rate -le 0 -or $dataStart -lt 0 -or $dataLength -le 4*$rate){throw '녹화에 충분한 게임 소리 표본이 없습니다.'}
    $seconds=$dataLength/(4.0*$rate)
    $probes=@(foreach($fraction in @(.10,.25,.45,.65,.82,.95)){
        $frame=[long][Math]::Floor($dataLength/4*$fraction)
        $reader.BaseStream.Position=$dataStart+4*$frame
        $bytes=$reader.ReadBytes([int](.1*$rate)*4)
        $peak=0
        for($j=0;$j+1 -lt $bytes.Length;$j+=2){
            $amplitude=[Math]::Abs([int][BitConverter]::ToInt16($bytes,$j))
            if($amplitude -gt $peak){$peak=$amplitude}
        }
        [pscustomobject]@{seconds=[Math]::Round($frame/$rate,3);peak_pcm16=$peak}
    })
    $audible=@($probes|Where-Object {$_.peak_pcm16 -gt 64}).Count
    [pscustomobject]@{sample_rate=$rate;channels=$channels;wav_header_block_align=$align;bytes_per_second=$bytesPerSecond;seconds=$seconds;non_silent_probes=$audible;probes=$probes} |
        ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 -LiteralPath $Report
    if($audible -lt 2){throw '실제 게임 믹스에서 비무음 PCM 표본을 확인할 수 없습니다.'}
    Write-Output "게임 음향 $rate Hz 스테레오, $audible/6 구간에서 비무음 표본 확인"
}finally{$reader.Dispose()}

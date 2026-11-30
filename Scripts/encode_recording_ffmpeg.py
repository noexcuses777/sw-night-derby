"""Encode the actual Unreal viewport on its wall clock with a local FFmpeg installation."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from encode_game_recording import aligned_mix, read_timeline, write_receipt


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('recording', type=Path)
    parser.add_argument('target', type=Path)
    parser.add_argument('--ffmpeg', default='ffmpeg')
    parser.add_argument('--ffprobe', default='ffprobe')
    parser.add_argument('--encoder', choices=('libx264', 'h264_qsv', 'h264_mf'), default='libx264')
    parser.add_argument('--mbps', type=int, choices=range(2,33), metavar='2..32', help='target H.264 video bitrate')
    args = parser.parse_args()
    folder, target = args.recording.resolve(), args.target.resolve()
    if target.exists() or target.suffix.lower() != '.mp4':
        raise ValueError('Supply a new .mp4 output filename')
    target.parent.mkdir(parents=True, exist_ok=True)
    info, shots, fps, width, height, wall, count, clock, lookup = read_timeline(folder)
    settings = {'libx264': ['-preset', 'veryfast', '-crf', '18', '-pix_fmt', 'yuv420p'],
                'h264_qsv': ['-preset', 'medium', '-global_quality', '18', '-pix_fmt', 'nv12'],
                'h264_mf': ['-hw_encoding', '0', '-rate_control', 'pc_vbr', '-b:v', '16M', '-maxrate', '26M', '-pix_fmt', 'nv12']}
    if args.mbps:
        quality = settings[args.encoder]
        for flag in ('-crf','-global_quality','-rate_control','-b:v','-maxrate'):
            if flag in quality:
                pos=quality.index(flag)
                del quality[pos:pos+2]
        quality += ['-b:v',f'{args.mbps}M','-maxrate',f'{args.mbps+2}M','-bufsize',f'{2*args.mbps}M']
    with tempfile.TemporaryDirectory(dir=str(target.parent), prefix='derby-export-') as temporary:
        temp = Path(temporary)
        wav = temp / 'aligned.wav'
        if not info['audio']:
            raise ValueError('No game mixer in source recording')
        audio_clock = {}
        audio, rate = aligned_mix(folder / 'GameMix.wav', wav, count / fps, info['audio_begin_seconds'],audio_clock)
        if not audio:
            raise ValueError('Captured mixer contains silence')
        out = temp / 'encoded.mp4'
        command = [str(args.ffmpeg), '-hide_banner', '-loglevel', 'error', '-nostats', '-f', 'image2pipe',
                   '-c:v', 'mjpeg', '-framerate', str(fps), '-i', 'pipe:0', '-i', str(wav),
                   '-map', '0:v:0', '-map', '1:a:0', '-vf', 'scale=in_range=full:out_range=limited:out_color_matrix=bt709',
                   '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709',
                   '-c:v', args.encoder, *settings[args.encoder], '-g', str(fps * 2),
                   '-c:a', 'aac', '-ar', str(rate), '-b:a', '192k', '-movflags', '+faststart', str(out)]
        with subprocess.Popen(command, stdin=subprocess.PIPE) as process:
            previous = -1
            try:
                for index in lookup:
                    if index != previous:
                        raw = (folder / shots[index][1]).read_bytes()
                        previous = index
                    process.stdin.write(raw)
            except BrokenPipeError:
                pass
            process.stdin.close()
            if process.wait():
                raise RuntimeError(f'{args.encoder} failed to encode captured frames')
        probe = subprocess.check_output([str(args.ffprobe), '-v', 'error', '-count_frames', '-show_streams',
                                         '-of', 'json', str(out)])
        streams = json.loads(probe)['streams']
        video = next(s for s in streams if s['codec_type'] == 'video')
        sound = next(s for s in streams if s['codec_type'] == 'audio')
        if (video['codec_name'], video['width'], video['height'], int(video['nb_read_frames'])) != ('h264', width, height, count):
            raise RuntimeError('Decoded video resolution, frame count or codec mismatch')
        if (sound['codec_name'], int(sound['sample_rate']), sound['channels']) != ('aac', rate, 2):
            raise RuntimeError('AAC stereo audio mismatch')
        out.replace(target)
    write_receipt(target, width, height, shots, wall, lookup, clock, fps, count, audio, rate,audio_clock)


if __name__ == '__main__':
    main()

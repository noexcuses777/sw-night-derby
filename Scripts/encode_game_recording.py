"""Blender 3.3 VSE. Arguments after --: captured folder and destination .mp4."""
import bisect
import csv
import json
import math
from pathlib import Path
import statistics
import sys
import tempfile
import wave


def aligned_mix(source, target, seconds, offset, report=None):
    with wave.open(str(source), "rb") as original:
        if original.getsampwidth() != 2 or original.getnchannels() != 2:
            raise ValueError("Expected stereo PCM16 from the game mixer")
        rate = original.getframerate()
        pcm = original.readframes(original.getnframes())
    total = round(seconds * rate)
    pcm_frames = len(pcm)//4
    initial = round(offset * rate)
    timing = Path(source).with_name("audio-buffers.csv")
    insertions = []
    marker_count = 0
    if timing.is_file():
        with timing.open(encoding="utf-8-sig", newline="") as file:
            blocks = [(int(row["first_frame"]),int(row["frames"]),float(row["wall_end_seconds"]))
                      for row in csv.DictReader(file)]
        if (not blocks or blocks[0][0]!=0 or blocks[-1][0]+blocks[-1][1]!=pcm_frames or
                any(n<=0 or not math.isfinite(t) for _,n,t in blocks) or
                any(a+n!=b or u<t for (a,n,t),(b,_,u) in zip(blocks,blocks[1:]))):
            raise ValueError("The mixer buffer clock does not cover the recorded stereo PCM.")
        marker_count = len(blocks)
        # A late callback can be followed immediately by several queued blocks.
        # Only count wall time that is still absent after *all* subsequent blocks
        # have arrived. This rejects catch-up bursts and never retimes a note.
        stable = [round(end*rate)-first-count for first,count,end in blocks]
        for i in range(len(stable)-2,-1,-1):
            stable[i]=min(stable[i],stable[i+1])
        placed=initial
        quiet_threshold=round(.010*rate)
        for (first,_,_),target_offset in zip(blocks,stable):
            gap=target_offset-placed
            if gap>quiet_threshold:
                insertions.append((first,gap))
                placed=target_offset
    data = bytearray(4*total)
    shift,first = initial,0
    for stop,add in [*insertions,(pcm_frames,0)]:
        src_first=max(first,-shift)
        src_end=min(stop,total-shift)
        if src_first<src_end:
            data[4*(src_first+shift):4*(src_end+shift)]=memoryview(pcm)[4*src_first:4*src_end]
        first=stop
        shift+=add
    with wave.open(str(target), "wb") as dest:
        dest.setparams((2, 2, rate, 0, "NONE", "not compressed"))
        dest.writeframes(data)
    if report is not None:
        report.update(method="persistent callback wall-clock gaps" if timing.is_file() else "initial offset only",
                      sample_rate=rate,buffer_mark_count=marker_count,source_seconds=pcm_frames/rate,
                      output_seconds=total/rate,first_audio_seconds=initial/rate,
                      inserted_seconds=sum(add for _,add in insertions)/rate,
                      largest_gap_seconds=max((add/rate for _,add in insertions),default=0.),
                      gaps=[dict(firstSourceFrame=first,insertedFrames=add) for first,add in insertions])
    return any(data), rate


def read_timeline(folder):
    info = json.loads((folder / "recording.json").read_text("utf-8-sig"))
    with (folder / "frames.csv").open(encoding="utf-8-sig", newline="") as csv_file:
        shots = sorted((float(row["wall_seconds"]), row["file"]) for row in csv.DictReader(csv_file))
    if len(shots) != info["images"] or len(shots) < 2:
        raise ValueError("Recording is missing its expected frame files or ended before two images")
    for _, name in shots:
        if Path(name).name != name or not name.lower().endswith(".jpg") or not (folder / name).is_file():
            raise ValueError(f"Invalid or missing JPEG in frame index: {name}")
    if info["image_errors"]:
        raise ValueError(f"Game reported {info['image_errors']} image write/shape errors")
    fps = int(info["fps"])
    width, height = int(info["width"]), int(info["height"])
    if width % 2 or height % 2:
        raise ValueError("Re-record using an even-width, even-height game viewport for H.264")
    wall = float(info["seconds"])
    frames = max(1, math.ceil(wall * fps))
    clock = [s[0] for s in shots]
    if not (0 < wall < 3600) or clock[0] < 0 or clock[-1] > wall or not all(map(math.isfinite, clock)):
        raise ValueError("Invalid presentation timestamps")
    lookup = [max(0, bisect.bisect_right(clock, i / fps) - 1) for i in range(frames)]
    return info, shots, fps, width, height, wall, frames, clock, lookup


def main():
    import aud
    import bpy
    args = sys.argv[sys.argv.index("--") + 1:]
    if len(args) not in (2, 3) or (len(args) == 3 and args[2] != "--allow-silent"):
        raise ValueError("Supply capture folder, new .mp4 filename, optionally --allow-silent")
    folder, target = Path(args[0]).resolve(), Path(args[1]).resolve()
    if target.suffix.lower() != ".mp4" or target.exists():
        raise ValueError("Supply a new .mp4 output filename")
    target.parent.mkdir(parents=True, exist_ok=True)
    info, shots, fps, width, height, wall, frames, clock, lookup = read_timeline(folder)
    silent_ok = "--allow-silent" in args
    with tempfile.TemporaryDirectory(dir=str(target.parent), prefix="derby-mux-") as temp:
        temp = Path(temp)
        out = temp / "encoded.mp4"
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        sc.render.fps = fps
        sc.render.resolution_x, sc.render.resolution_y = width, height
        sc.render.resolution_percentage = 100
        sc.sequence_editor_create()
        strips = sc.sequence_editor.sequences
        video = strips.new_image("Game viewport", str(folder / shots[lookup[0]][1]), 1, 1)
        for index in lookup[1:]:
            video.elements.append(shots[index][1])
        audio = False
        source_rate = 0
        audio_clock = {}
        if info["audio"]:
            sound = temp / "aligned.wav"
            audio, source_rate = aligned_mix(folder / "GameMix.wav", sound, frames / fps, info["audio_begin_seconds"], audio_clock)
            if audio:
                strips.new_sound("Game main submix", str(sound), 2, 1)
        if not audio and not silent_ok:
            raise ValueError("No nonzero game audio recorded. Use --allow-silent for an explicitly silent verification movie")
        sc.frame_start, sc.frame_end = 1, frames
        sc.render.image_settings.file_format = "FFMPEG"
        sc.render.ffmpeg.format = "MPEG4"
        sc.render.ffmpeg.codec = "H264"
        sc.render.ffmpeg.constant_rate_factor = "HIGH"
        sc.render.ffmpeg.audio_codec = "AAC" if audio else "NONE"
        sc.render.ffmpeg.audio_bitrate = 192
        sc.render.ffmpeg.audio_mixrate = 48000
        sc.view_settings.view_transform = "Standard"
        sc.render.filepath = str(out)
        bpy.ops.render.render(animation=True)
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        sc.sequence_editor_create()
        check = sc.sequence_editor.sequences.new_movie("Decode MP4", str(out), 1, 1)
        try:
            if check.frame_duration != frames:
                raise RuntimeError(f"Decoded {check.frame_duration} frames, expected {frames}")
            if (check.elements[0].orig_width, check.elements[0].orig_height) != (width, height):
                raise RuntimeError("Decoded video size differs from source")
            if audio:
                pcm = aud.Sound.file(str(out)).rechannel(1).data()
                if not pcm.size or float(abs(pcm).max()) <= 0.00001:
                    raise RuntimeError("Decoded movie has no audible PCM sample data")
        finally:
            # Release VSE handles before moving or clearing the media on Windows.
            bpy.ops.wm.read_factory_settings(use_empty=True)
        out.replace(target)
    write_receipt(target, width, height, shots, wall, lookup, clock, fps, frames, audio, source_rate,audio_clock)


def write_receipt(target, width, height, shots, wall, lookup, clock, fps, frames, audio, source_rate,audio_clock=None):
    gaps = [b - a for a, b in zip(clock, clock[1:])]
    report = dict(game_window_resolution=[width,height], game_jpeg_count=len(shots),
        actual_recorded_seconds=wall, unique_source_images_in_movie=len(set(lookup)),
        median_source_interval_seconds=statistics.median(gaps), longest_source_interval_seconds=max(gaps),
        first_image_seconds=clock[0], final_image_to_record_stop_seconds=wall-clock[-1],
        output_fps=fps, decoded_frames=frames, game_master_mix=audio, input_audio_rate=source_rate,
        note="Frames are placed on their actual wall-clock timestamps. The previous image is held when the game, GPU or capture writer supplied no new image.")
    if audio_clock:
        report['game_mixer_clock']=audio_clock
    target.with_suffix(".capture.json").write_text(json.dumps(report,indent=2),"utf8")
    print("VERIFIED_GAME_WINDOW_ENCODING", report, flush=True)


if __name__=="__main__":
    main()

"""Mux the inspected animation frames and the offline reference mix using Blender."""
from pathlib import Path
import sys
import bpy

ROOT=Path(__file__).resolve().parents[1]
TMP=Path(sys.argv[sys.argv.index('--')+1]).resolve()
OUT=ROOT/'Docs'/'ArtReview'/'FBX-motion-review.mp4'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.sequence_editor_create()
seq=scene.sequence_editor.sequences
folder=TMP/'labelled'
video=seq.new_image('FBX animation review',str(folder/'0001.png'),channel=1,frame_start=1)
for i in range(2,99):
    video.elements.append(f'{i:04}.png')
seq.new_sound('Illustrative offline mix',str(TMP/'illustrative-mix.wav'),channel=2,frame_start=1)
scene.render.resolution_x=768
scene.render.resolution_y=480
scene.render.resolution_percentage=100
scene.frame_start=1
scene.frame_end=98
scene.render.fps=24
scene.render.image_settings.file_format='FFMPEG'
scene.render.ffmpeg.format='MPEG4'
scene.render.ffmpeg.codec='H264'
scene.render.ffmpeg.constant_rate_factor='HIGH'
scene.render.ffmpeg.audio_codec='AAC'
scene.render.ffmpeg.audio_bitrate=192
scene.render.ffmpeg.audio_mixrate=48000
scene.view_settings.view_transform='Standard'
scene.render.filepath=str(OUT)
bpy.ops.render.render(animation=True)
print('ENCODED',OUT,OUT.stat().st_size)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.sequence_editor_create()
seq=scene.sequence_editor.sequences
check=seq.new_movie('Decode exported film',str(OUT),1,1)
sound=seq.new_sound('Decode audio',str(OUT),2,1)
print('DECODED',check.frame_duration,check.elements[0].orig_width,check.elements[0].orig_height,sound.frame_duration)
assert check.frame_duration==98 and check.elements[0].orig_width==768
scene.render.resolution_x=768
scene.render.resolution_y=480
scene.render.resolution_percentage=100
scene.view_settings.view_transform='Standard'
scene.frame_end=98
scene.frame_set(44)
scene.render.image_settings.file_format='PNG'
scene.render.filepath=str(TMP/'decoded-frame-44.png')
bpy.ops.render.render(write_still=True)
bpy.ops.sound.mixdown(filepath=str(TMP/'decoded-stereo.wav'),container='WAV',codec='PCM',format='S16')

"""Import the entrance score, or independently reopen the saved SoundWave in UE 5.6."""
import os
import sys
from pathlib import Path
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
sys.path.insert(0, str(root/'Scripts'))
from audio_import import import_audio

if os.environ.get('DERBY_CHECK_PARADE') != '1':
    import_audio({'Parade'})
sound = unreal.EditorAssetLibrary.load_asset('/Game/Audio/Parade')
assert isinstance(sound, unreal.SoundWave)
assert abs(sound.get_editor_property('duration') - 44.8) < .001
assert sound.get_editor_property('num_channels') == 2
assert sound.get_editor_property('looping')
assert sound.get_editor_property('loading_behavior') == unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD
unreal.log('DERBY_PARADE_OK: /Game/Audio/Parade.Parade, 44.8 s, 2 channels, loop, retained')

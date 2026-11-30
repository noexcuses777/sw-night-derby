"""Run inside Unreal Editor 5.6. Imports only AudioSource/Waves into /Game/Audio."""
from pathlib import Path
import unreal

TWO_LAP_SOUNDS = {'LapBell','ShellSeam','TurfBrace','ShellGround','ShellLatch','RivalFill'}

def import_audio(only=None):
    # A headless editor does not start a playback device to load these codecs.
    for decoder in ('AdpcmAudioDecoder','BinkAudioDecoder'):
        unreal.load_module(decoder)
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    folder = project / 'AudioSource' / 'Waves'
    stems = {'Race', 'FinalLayer', 'Menu', 'Parade', 'Countdown', 'Win', 'Loss', 'Wind', 'Crowd', 'Breath',
             'Neigh', 'Gate', 'Finish', 'Cheer', 'Tack', 'Select', 'Confirm', 'Cancel'}
    stems |= {f'Hoof{index:02}' for index in range(1, 7)} | {f'Gag{index:02}' for index in range(1, 9)}
    stems.add('TwinJet')
    stems |= TWO_LAP_SOUNDS
    if only is not None:
        if not set(only) <= stems:
            raise ValueError('Unknown sound requested')
        stems=set(only)
    loop = {'Menu', 'Parade', 'Race', 'FinalLayer', 'Crowd', 'Wind'}
    files = [folder / (name + '.wav') for name in sorted(stems)]
    missing = [f.name for f in files if not f.is_file()]
    if missing:
        raise RuntimeError('Missing source audio: ' + ', '.join(missing))
    tasks = []
    for file in files:
        task = unreal.AssetImportTask()
        task.filename = str(file)
        task.destination_path = '/Game/Audio'
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for task, file in zip(tasks, files):
        name = file.stem
        sounds = [s for s in task.get_objects() if isinstance(s, unreal.SoundWave)]
        if len(sounds) != 1 or sounds[0].get_path_name() != f'/Game/Audio/{name}.{name}':
            raise RuntimeError('Unexpected result when importing ' + name)
        sound = sounds[0]
        sound.set_editor_property('looping', name in loop)
        sound.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
        if name in loop:
            sound.set_editor_property('virtualization_mode', unreal.VirtualizationMode.PLAY_WHEN_SILENT)
            sound.set_editor_property('bypass_volume_scale_for_priority', True)
            sound.set_editor_property('priority', 4.0)
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
        if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
            raise RuntimeError('Failed to save ' + name)
    unreal.log(f'SW Night Derby imported and saved {len(files)} SoundWave assets.')


if __name__ == '__main__':
    import_audio()

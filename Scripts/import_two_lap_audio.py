"""Update the six two-lap cues in an existing SW Night Derby editor project."""
from pathlib import Path
import sys
import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
sys.path.insert(0, str(project/'Scripts'))
from audio_import import TWO_LAP_SOUNDS, import_audio

import_audio(TWO_LAP_SOUNDS)

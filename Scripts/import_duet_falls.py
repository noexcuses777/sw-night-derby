"""Refresh only the two human stunt clips on the existing UE 5.6 skeleton."""
from pathlib import Path
import json
import sys
import unreal as ue

root=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0,str(root/'Scripts'))
from import_event_field import import_one,save

folder='/Game/Characters/DuetHorse'
mesh=ue.EditorAssetLibrary.load_asset(folder+'/DuetRunner')
skel=mesh.get_editor_property('skeleton')
receipt={}
for name in ('DuetFrontFall','DuetRearFall'):
    clip=import_one(root/'ArtSource/DuetHorse'/(name+'.fbx'),folder,ue.AnimSequence,skel,sample_rate=30)
    if clip.get_editor_property('skeleton')!=skel or abs(clip.get_play_length()-6.8)>.034:
        raise RuntimeError(f'{name}: invalid skeleton or length {clip.get_play_length()}')
    save(clip)
    receipt[name]={'asset':clip.get_path_name(),'seconds':clip.get_play_length(),'skeleton':skel.get_path_name()}
(root/'Saved/Workshop/duet-fall.json').write_text(json.dumps(receipt,indent=2),encoding='utf8')
ue.log('DUET_FALL_SAVED '+str(receipt))

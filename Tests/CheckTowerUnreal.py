"""Evaluate imported UE compressed gait, using the same skeletal mesh for proportions as the game."""
import json
import math
import time
from pathlib import Path
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
names = [f'Horse_{part}_{side}' for side in ('L','R') for part in ('shoulder','upperarm','Arm','Forearm','Hand','Hoof')]
extensions = u.AnimPoseExtensions

def poses(asset, clip):
    mesh = u.load_asset(asset)
    sequence = u.load_asset(asset + clip)
    options = u.AnimPoseEvaluationOptions()
    options.set_editor_property('evaluation_type',u.AnimDataEvalType.COMPRESSED)
    options.set_editor_property('optional_skeletal_mesh',mesh)
    # The editor returns the rest pose while its startup compression job is
    # pending. Wait for the actual compressed pose before sampling the cycle.
    ready = u.AnimPoseEvaluationOptions()
    ready.set_editor_property('optional_skeletal_mesh',mesh)
    probe_time=.23*sequence.get_play_length()
    raw=extensions.get_anim_pose_at_time(sequence,probe_time,ready)
    hoof=extensions.get_bone_pose(raw,names[5],u.AnimPoseSpaces.WORLD).translation
    for attempt in range(120):
        probe=extensions.get_anim_pose_at_time(sequence,probe_time,options)
        value=extensions.get_bone_pose(probe,names[5],u.AnimPoseSpaces.WORLD).translation
        if (hoof-value).length()<2.0:
            break
        time.sleep(.05)
    else:
        raise RuntimeError(f'{sequence.get_name()} compressed animation not available')
    for i in range(97):
        sample = extensions.get_anim_pose_at_time(sequence,sequence.get_play_length()*i/96,options)
        yield [extensions.get_bone_pose(sample,n,u.AnimPoseSpaces.WORLD).translation for n in names]

receipt = {}
source=json.loads((root/'Saved/Workshop/tower-gait-reference.json').read_text('utf-8'))
for clip in ('Idle','Gallop'):
    rendered=list(poses('/Game/Characters/FestivalHorses/Tower',clip))
    authored=source[clip]
    def separation(b, a):
        return math.dist((b.x,b.y,b.z),(a[0],-a[1],a[2]))
    errors=[max(separation(b,a) for b,a in zip(row,authored[i])) for i,row in enumerate(rendered)]
    receipt[clip]=dict(phases=97,maximumPositionDifferenceCm=max(errors),
                       meanMaximumJointDifferenceCm=sum(errors)/len(errors),largestFrame=errors.index(max(errors)),
                       firstEngineHoof=[rendered[0][5].x,rendered[0][5].y,rendered[0][5].z],
                       firstFBXHoof=authored[0][5],minimumLeftHoofJointCm=min(row[5].z for row in rendered),
                       minimumRightHoofJointCm=min(row[11].z for row in rendered))
    if max(errors)>3.:
        for idx in (0,12,24,36,48,60,72,84,96):
            r=rendered[idx][5]
            u.log(f'SW16_TRACE {clip} {idx} engine {r.x} {r.y} {r.z} authored {authored[idx][5]}')
(root/'Docs/SWNight16/TowerEnginePoses.json').write_text(json.dumps(receipt,indent=2)+'\n','utf-8')
u.log('SW16_ENGINE_FORELIMBS '+str(receipt))
if any(value['maximumPositionDifferenceCm']>2 for value in receipt.values()):
    raise ValueError('Compressed forelimb paths differ by more than 2 cm from the authored gait')

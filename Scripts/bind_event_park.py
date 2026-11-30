"""Save the mown racing surface and meet facilities into the actual editor map."""
import json
import math
from pathlib import Path
import sys
import unreal as u

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from make_park import track
import import_course_gardens

level=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
path="/Game/Maps/DerbyPark"
if not level.load_level(path):raise RuntimeError(path)
park,=[a for a in actors.get_all_level_actors() if a.get_class().get_name()=="DerbyPark"]
park.modify()
park.set_actor_label("SW Night Derby · 남측 관람석")
def mesh(name):
    m=u.EditorAssetLibrary.load_asset("/Game/Environment/EventField/"+name)
    if not m:raise RuntimeError(name)
    return m
groups=park.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent)
names=set();turf=[]
for group in groups:
    obj=group.get_editor_property("static_mesh")
    if not obj:continue
    n=obj.get_name();names.add(n)
    if n.startswith("Bend"):
        replacement=mesh("FestivalTurf"+n[-2:])
        group.modify();group.set_static_mesh(replacement);turf.append(replacement.get_name())
    elif n.startswith("FestivalTurf"):turf.append(n)
if len(set(turf))!=12:raise RuntimeError(("expected all turf bends",turf))
def section(name,stations,lateral):
    if name in names:return
    poses=[]
    for s in stations:
        x,y,yaw=track(s,lateral)
        poses.append(u.Transform(location=u.Vector(x*100,y*100,0),rotation=u.Rotator(yaw=math.degrees(yaw)),scale=u.Vector(1,1,1)))
    park.add_park_group(mesh(name),poses)
section("TerracePlanter",[1200-116+4*i for i in range(58)],11.2)
section("FestivalPennants",[18+31*i for i in range(38)],-12.3)
section("BroadcastShelter",[147,317,632,850,1089],-20.5)
garden_rows=import_course_gardens.install(park)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
settings=world.get_world_settings()
override=settings.get_editor_property("default_game_mode")
if override:
    settings.modify();settings.set_editor_property("default_game_mode",None)
park.modify()
if not level.save_current_level():raise RuntimeError("Map save failed")
if not level.load_level(path):raise RuntimeError("Re-open failed")
again,=[a for a in actors.get_all_level_actors() if a.get_class().get_name()=="DerbyPark"]
counts={}
for c in again.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent):
    m=c.get_editor_property("static_mesh")
    if m:counts[m.get_name()]=c.get_instance_count()
assert len([n for n in counts if n.startswith("FestivalTurf")])==12
assert all(counts[n]==v for n,v in (("TerracePlanter",58),("FestivalPennants",38),("BroadcastShelter",5)))
report={"map":path,"reopened":True,"turf":sorted(turf),"mapGameModeOverride":None,
        "newProps":{n:counts[n] for n in ["TerracePlanter","FestivalPennants","BroadcastShelter"]}}
report["garden"]=import_course_gardens.inspect(again,garden_rows)
report["actorLabel"]=again.get_actor_label()
assert report["actorLabel"]=="SW Night Derby · 남측 관람석"
(root/"Saved/Workshop/event-park.json").write_text(json.dumps(report,indent=2)+"\n")

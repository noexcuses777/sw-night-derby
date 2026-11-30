"""Apply the trackside finish to existing editor assets without reimporting any rigs."""
import json
import sys
from pathlib import Path
import unreal as ue

project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(project / "Scripts"))
from ground_finish import apply_ground_finish, set_fabric_specular
from park_daylight import set_track_shadows

library = ue.EditorAssetLibrary
changed = []
def edit(path, operation, *args):
    mat = library.load_asset(path)
    if not mat:
        raise RuntimeError(path)
    mat.modify()
    operation(mat, *args)
    ue.MaterialEditingLibrary.recompile_material(mat)
    if not library.save_loaded_asset(mat, False):
        raise RuntimeError("Could not save " + path)
    changed.append(path)

for name in ("Lawn", "LawnLight", "Turf"):
    edit("/Game/Environment/Materials/M_" + name, apply_ground_finish, name)
spec = json.loads((project / "ArtSource/RigLab/materials.json").read_text("utf-8-sig"))
for i, row in enumerate(spec.values()):
    if row.get("role") in ("coat", "silk", "cloth"):
        edit(f"/Game/Characters/RigLab/Materials/M_Rig_{i:02}", set_fabric_specular,
             .31 if row["role"] == "coat" else .22)
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
def sun():
    matches = [a for a in actors.get_all_level_actors() if isinstance(a, ue.DirectionalLight)]
    actor, = matches
    return actor, actor.get_component_by_class(ue.DirectionalLightComponent)
path = "/Game/Maps/DerbyPark"
if not level.load_level(path):
    raise RuntimeError(path)
actor, light = sun()
actor.modify()
light.modify()
set_track_shadows(light)
if not level.save_current_level() or not level.load_level(path):
    raise RuntimeError("Could not reopen DerbyPark")
_, light = sun()
if not light.get_editor_property("contact_shadow_length_in_ws") or light.get_editor_property("contact_shadow_length") != 13.:
    raise RuntimeError("Contact shadow settings were not saved")
receipt = {"materials": changed, "map": path, "contactLengthCm": 13, "reopened": True}
(project/"Saved/Workshop/broadcast-surfaces.json").write_text(json.dumps(receipt, indent=2))

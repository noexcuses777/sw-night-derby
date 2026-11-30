"""Bind every imported skeletal material and verify the stored slot table before saving."""


def bind_rig_materials(mesh, materials, spec):
    fixed, expected, roles = [], [], {}
    for i, slot in enumerate(mesh.get_editor_property("materials")):
        name = str(slot.get_editor_property("imported_material_slot_name"))
        if name not in materials:
            name = str(slot.get_editor_property("material_slot_name"))
        if name not in materials or not materials[name]:
            raise RuntimeError(f"{mesh.get_name()} 슬롯 {i}의 재질을 찾을 수 없습니다: {name}")
        # Struct wrappers returned by UE array iteration are value copies.
        slot.set_editor_property("material_interface", materials[name])
        fixed.append(slot)
        expected.append(materials[name])
        role = spec[name].get("role")
        if role:
            roles.setdefault(role, []).append(i)
    mesh.set_editor_property("materials", fixed)
    actual = [slot.get_editor_property("material_interface") for slot in mesh.get_editor_property("materials")]
    if not fixed or actual != expected:
        raise RuntimeError(f"{mesh.get_name()}의 재질 바인딩을 확인할 수 없습니다.")
    return roles

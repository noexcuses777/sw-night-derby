"""Grade the scanned DerbyPark surfaces. Shared by full and focused imports."""
import unreal as ue

ml = ue.MaterialEditingLibrary
GROUND_TINTS = {
    "Clay": (.59, .50, .45),
    "Turf": (.108, .245, .105),
    "Lawn": (.112, .252, .102),
    "LawnLight": (.135, .286, .121),
}


def connect(a, output, b, pin):
    if not ml.connect_material_expressions(a, output, b, pin):
        raise RuntimeError(f"Material graph connection failed: {pin}")


def nodes(material, root):
    stack, seen = [root], {}
    while stack:
        n = stack.pop()
        if n is None or n.get_path_name() in seen:
            continue
        seen[n.get_path_name()] = n
        stack.extend(ml.get_inputs_for_material_expression(material, n))
    return list(seen.values())


def set_fabric_specular(material, value):
    prop = ue.MaterialProperty.MP_SPECULAR
    response = ml.get_material_property_input_node(material, prop)
    if response is None:
        response = ml.create_material_expression(material, ue.MaterialExpressionConstant, -100, 540)
        if not ml.connect_material_property(response, "", prop):
            raise RuntimeError("Specular response did not connect")
    if not isinstance(response, ue.MaterialExpressionConstant):
        raise RuntimeError("Unexpected specular input on " + material.get_name())
    response.set_editor_property("r", value)


def apply_ground_finish(material, name):
    base = ue.MaterialProperty.MP_BASE_COLOR
    root = ml.get_material_property_input_node(material, base)
    graph = nodes(material, root)
    tint, = [n for n in graph if isinstance(n, ue.MaterialExpressionConstant3Vector)]
    tint.set_editor_property("constant", ue.LinearColor(*GROUND_TINTS[name], 1))
    if name == "Clay":
        return

    def create(cls, x, y):
        return ml.create_material_expression(material, cls, x, y)

    grade, = [n for n in graph if isinstance(n, ue.MaterialExpressionMultiply)
              and tint in ml.get_inputs_for_material_expression(material, n)]
    source, = [n for n in ml.get_inputs_for_material_expression(material, grade) if n and n != tint]
    if isinstance(source, ue.MaterialExpressionDesaturation):
        scan, = [n for n in ml.get_inputs_for_material_expression(material, source)
                 if isinstance(n, ue.MaterialExpressionTextureSample)]
        amount, = [n for n in ml.get_inputs_for_material_expression(material, source)
                   if isinstance(n, ue.MaterialExpressionConstant)]
    else:
        scan = source
        desaturate = create(ue.MaterialExpressionDesaturation, -530, 0)
        amount = create(ue.MaterialExpressionConstant, -760, -130)
        connect(scan, "RGB", desaturate, "")
        connect(amount, "", desaturate, "Fraction")
        connect(desaturate, "", grade, "A")
    amount.set_editor_property("r", .10)

    # Short turf stays matte in direct sun. Keep the photogrammetry roughness and
    # the fine normal map, including when an existing map is upgraded in place.
    specular = ml.get_material_property_input_node(material, ue.MaterialProperty.MP_SPECULAR)
    if specular is None:
        specular = create(ue.MaterialExpressionConstant, 50, 420)
        ml.connect_material_property(specular, "", ue.MaterialProperty.MP_SPECULAR)
    if isinstance(specular, ue.MaterialExpressionConstant):
        specular.set_editor_property("r", .12)

    # Keep the scan's variation without a broad white reflection across cut grass
    # when the television lens looks along the turf at a shallow angle.
    rough = ue.MaterialProperty.MP_ROUGHNESS
    sampled = ml.get_material_property_input_node(material, rough)
    if sampled.get_editor_property("desc") != "Cut grass roughness":
        remap = create(ue.MaterialExpressionLinearInterpolate, 60, 300)
        remap.set_editor_property("desc", "Cut grass roughness")
        remap.set_editor_property("const_a", .65)
        remap.set_editor_property("const_b", .96)
        connect(sampled, "R", remap, "Alpha")
        if not ml.connect_material_property(remap, "", rough):
            raise RuntimeError("Cut grass roughness did not connect")

    # De-correlate neighboring mowing stripes with the G channel of the same
    # field scan sampled over about 50 x 33 m. Preserve full-rate base/normal UVs.
    if name.startswith("Lawn") and root.get_editor_property("desc") != "Mowing variation":
        uv = create(ue.MaterialExpressionTextureCoordinate, -760, -480)
        uv.set_editor_property("u_tiling", .039)
        uv.set_editor_property("v_tiling", .061)
        macro = create(ue.MaterialExpressionTextureSample, -535, -370)
        macro.set_editor_property("texture", scan.get_editor_property("texture"))
        macro.set_editor_property("sampler_type", ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
        connect(uv, "", macro, "UVs")
        contrast = create(ue.MaterialExpressionLinearInterpolate, -250, -330)
        contrast.set_editor_property("const_a", .89)
        contrast.set_editor_property("const_b", 1.20)
        connect(macro, "G", contrast, "Alpha")
        varied = create(ue.MaterialExpressionMultiply, 60, -30)
        varied.set_editor_property("desc", "Mowing variation")
        connect(grade, "", varied, "A")
        connect(contrast, "", varied, "B")
        if not ml.connect_material_property(varied, "", base):
            raise RuntimeError("Mowing variation base color did not connect")

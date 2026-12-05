"""Import the seated VRM bake into Unreal. Input comes from BakeCompanion.py."""

import json
from pathlib import Path

import unreal


FOLDER = "/Game/PillowStars/Companion"
MEDIA = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "VRMCompanion" / "Baked"
LIBRARY = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


def get_asset(name, asset_type, factory):
    path = f"{FOLDER}/{name}"
    return LIBRARY.load_asset(path) if LIBRARY.does_asset_exist(path) else TOOLS.create_asset(name, FOLDER, asset_type, factory)


def import_asset(filename, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(MEDIA / filename))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    if options:
        task.set_editor_property("factory", unreal.FbxFactory())
        task.set_editor_property("options", options)
        task.set_editor_property("replace_existing_settings", True)
    TOOLS.import_asset_tasks([task])
    assets = task.get_objects()
    if len(assets) != 1:
        raise RuntimeError(f"Expected one asset from {filename}, got {assets}")
    return assets[0]


def node(material, expression, x, y, **properties):
    item = GRAPH.create_material_expression(material, expression, x, y)
    for key, value in properties.items():
        item.set_editor_property(key, value)
    return item


def connect(source, channel, target, port):
    if not GRAPH.connect_material_expressions(source, channel, target, port):
        raise RuntimeError(f"Could not connect {channel} to {port}")


def save(asset):
    if not LIBRARY.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def shader(material, code, output_type, connections, y):
    inputs = []
    for _, _, name in connections:
        port = unreal.CustomInput()
        port.set_editor_property("input_name", name)
        inputs.append(port)
    result = node(material, unreal.MaterialExpressionCustom, -220, y, output_type=output_type, inputs=inputs, code=code)
    for source, pin, name in connections:
        connect(source, pin, result, name)
    return result


def create_material(default_texture):
    material = get_asset("M_Companion", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("float_precision_mode",
                                 unreal.MaterialFloatPrecisionMode.MFPM_FULL_MATERIAL_EXPRESSION_ONLY)
    GRAPH.delete_all_material_expressions(material)
    base = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -620, -190,
                parameter_name="CompanionBase", texture=default_texture)
    tint = node(material, unreal.MaterialExpressionVectorParameter, -620, 120,
                parameter_name="CompanionTint", default_value=unreal.LinearColor(1, 1, 1, 1))
    fade = node(material, unreal.MaterialExpressionScalarParameter, -620, 260,
                parameter_name="CompanionFade", default_value=1.0)
    cutoff = node(material, unreal.MaterialExpressionScalarParameter, -620, 390,
                  parameter_name="CompanionAlphaCutoff", default_value=0.0)
    pixel = node(material, unreal.MaterialExpressionScreenPosition, -620, 520)
    normal = node(material, unreal.MaterialExpressionPixelNormalWS, -620, 640)
    bed_enabled = node(material, unreal.MaterialExpressionScalarParameter, -620, 760,
                       parameter_name="CompanionBedEnabled", default_value=0.0)
    center, outward, extents = [
        node(material, unreal.MaterialExpressionVectorParameter, -1100, 760 + index * 180,
             parameter_name="CompanionBed" + name, default_value=unreal.LinearColor(0, 0, 0, 0))
        for index, name in enumerate(("Center", "Outward", "HalfExtents"))
    ]
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -1100, 1340)
    position = node(material, unreal.MaterialExpressionWorldPosition, -1100, 1470)
    # Subtract in the material graph so UE resolves LWC coordinates before the custom shader sees them.
    origin = node(material, unreal.MaterialExpressionSubtract, -620, 900)
    ray = node(material, unreal.MaterialExpressionSubtract, -620, 1050)
    for left, left_pin, right, right_pin, result in (
            (camera, "", center, "", origin), (position, "", camera, "", ray)):
        connect(left, left_pin, result, "A")
        connect(right, right_pin, result, "B")

    emissive = shader(material, """float light = 0.32 + 0.16 * saturate(dot(Normal, normalize(float3(0.55,-0.24,0.80))));
return Base * Tint.rgb * light * lerp(0.68,1.0,Fade);""",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                      ((base, "RGB", "Base"), (tint, "", "Tint"), (fade, "", "Fade"), (normal, "", "Normal")), 0)
    mask = shader(material, """if (BedEnabled > 0.5)
{
    float2 across = float2(-Outward.y, Outward.x);
    float3 eye = float3(dot(EyeOffset.xy, Outward.xy), dot(EyeOffset.xy, across), EyeOffset.z);
    float3 ray = float3(dot(EyeToFragment.xy, Outward.xy), dot(EyeToFragment.xy, across), EyeToFragment.z);
    float3 extent = HalfExtents.xyz;
    // One segment per eye. An eye inside an approximate proxy keeps its view of the companion.
    if (any(abs(eye) > extent))
    {
        float enter = 0.0;
        float exit = 1.0 - 0.25 / max(length(ray), 0.25);
        bool misses = false;
        [unroll] for (int axis = 0; axis < 3; ++axis)
        {
            if (abs(ray[axis]) < 0.0001)
            {
                misses = misses || abs(eye[axis]) > extent[axis];
            }
            else
            {
                float first = (-extent[axis] - eye[axis]) / ray[axis];
                float second = (extent[axis] - eye[axis]) / ray[axis];
                enter = max(enter, min(first, second));
                exit = min(exit, max(first, second));
            }
        }
        if (!misses && enter < exit)
            return 0.0;
    }
}
float threshold = frac(dot(floor(Pixel.xy), float2(0.754877666,0.569840296)));
return (Opacity >= Cutoff && Fade > threshold) ? 1.0 : 0.0;""",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  ((base, "A", "Opacity"), (fade, "", "Fade"), (cutoff, "", "Cutoff"),
                   (pixel, "PixelPosition", "Pixel"), (bed_enabled, "", "BedEnabled"),
                   (origin, "", "EyeOffset"), (ray, "", "EyeToFragment"),
                   (outward, "", "Outward"), (extents, "", "HalfExtents")), 260)
    for target, property_name in ((emissive, unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                                  (mask, unreal.MaterialProperty.MP_OPACITY_MASK)):
        if not GRAPH.connect_material_property(target, "", property_name):
            raise RuntimeError(f"Failed to set {property_name}")
    GRAPH.recompile_material(material)
    save(material)
    return material


def assign_surfaces(manifest):
    textures = {slot: import_asset(info["filename"]) for slot, info in manifest.items()}
    master = create_material(next(iter(textures.values())))
    surfaces = {}
    for slot, info in manifest.items():
        instance = get_asset("MI_" + slot, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        GRAPH.set_material_instance_parent(instance, master)
        GRAPH.set_material_instance_texture_parameter_value(instance, "CompanionBase", textures[slot])
        GRAPH.set_material_instance_vector_parameter_value(instance, "CompanionTint", unreal.LinearColor(*info["color"], 1.0))
        GRAPH.set_material_instance_scalar_parameter_value(instance, "CompanionAlphaCutoff", info["cutoff"])
        save(instance)
        save(textures[slot])
        surfaces[slot] = instance
    return surfaces


def import_mesh(name, surfaces):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    options.static_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    mesh = import_asset(name + ".fbx", options)
    slots = mesh.get_editor_property("static_materials")
    for index, slot in enumerate(slots):
        imported_name = str(slot.material_slot_name)
        if imported_name not in surfaces:
            raise RuntimeError(f"Unknown VRM surface {imported_name}")
        mesh.set_material(index, surfaces[imported_name])
    save(mesh)
    bounds = mesh.get_bounding_box()
    unreal.log(f"{name}: {len(slots)} materials, bounds {bounds.min} to {bounds.max}")
    if name.startswith("Seated") and bounds.max.x - abs(bounds.min.x) < 20.0:
        raise RuntimeError("The companion's legs must extend along Unreal +X from the seat pivot")
    if name.startswith("Lying") and (bounds.max.x - bounds.min.x < 85.0 or bounds.min.z < -1.0 or bounds.max.z > 55.0):
        raise RuntimeError("The lying pose must run along Unreal X and stay above the mattress contact plane")


def main():
    manifest = json.loads((MEDIA / "materials.json").read_text(encoding="utf-8"))
    surfaces = assign_surfaces(manifest)
    for name in ("SeatedOpen", "SeatedClosed", "LyingOpen", "LyingClosed"):
        import_mesh(name, surfaces)


if __name__ == "__main__":
    main()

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


def masked_material(name):
    material = get_asset(name, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("float_precision_mode",
                                 unreal.MaterialFloatPrecisionMode.MFPM_FULL_MATERIAL_EXPRESSION_ONLY)
    GRAPH.delete_all_material_expressions(material)
    return material


def room_occlusion(material):
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -1100, 1340)
    position = node(material, unreal.MaterialExpressionWorldPosition, -1100, 1470)
    # Subtract in the material graph so UE resolves LWC coordinates before the custom shader sees them.
    ray = node(material, unreal.MaterialExpressionSubtract, -620, 1050)
    connect(position, "", ray, "A")
    connect(camera, "", ray, "B")
    connections = [(ray, "", "EyeToFragment")]
    for shape, y in (("Bed", 780), ("Pillow", 1550)):
        enabled = node(material, unreal.MaterialExpressionScalarParameter, -620, y,
                       parameter_name=f"Companion{shape}Enabled", default_value=0.0)
        center, outward, extents = [
            node(material, unreal.MaterialExpressionVectorParameter, -1100, y + index * 180,
                 parameter_name=f"Companion{shape}{name}", default_value=unreal.LinearColor(0, 0, 0, 0))
            for index, name in enumerate(("Center", "Outward", "HalfExtents"))
        ]
        origin = node(material, unreal.MaterialExpressionSubtract, -620, y + 140)
        connect(camera, "", origin, "A")
        connect(center, "", origin, "B")
        connections.extend(((enabled, "", f"{shape}Enabled"), (origin, "", f"{shape}EyeOffset"),
                            (outward, "", f"{shape}Outward"), (extents, "", f"{shape}HalfExtents")))
    pillow_up = node(material, unreal.MaterialExpressionVectorParameter, -1100, 2090,
                     parameter_name="CompanionPillowUp", default_value=unreal.LinearColor(0, 0, 1, 0))
    connections.append((pillow_up, "", "PillowUp"))
    return tuple(connections)


OCCLUSION_HLSL = """bool occluded = false;
[unroll] for (int proxy = 0; proxy < 2; ++proxy)
{
    bool pillow = proxy == 1;
    if (!occluded && (pillow ? PillowEnabled : BedEnabled) > 0.5)
    {
        float3 outward = pillow ? PillowOutward.xyz : BedOutward.xyz;
        float3 up = pillow ? PillowUp.xyz : float3(0, 0, 1);
        float3 extent = pillow ? PillowHalfExtents.xyz : BedHalfExtents.xyz;
        float3 eyeOffset = pillow ? PillowEyeOffset : BedEyeOffset;
        float3 across = cross(up, outward);
        float3 eye = float3(dot(eyeOffset, outward), dot(eyeOffset, across), dot(eyeOffset, up));
        float3 ray = float3(dot(EyeToFragment, outward), dot(EyeToFragment, across), dot(EyeToFragment, up));
        if (all(abs(eye) <= extent))
        {
            // In the pillow, clip only the fragments still embedded in it.
            occluded = pillow && all(abs(eye + ray) <= extent);
        }
        else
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
                    float second = ( extent[axis] - eye[axis]) / ray[axis];
                    enter = max(enter, min(first, second));
                    exit = min(exit, max(first, second));
                }
            }
            occluded = !misses && enter < exit;
        }
    }
}
if (occluded)
    return 0.0;
"""


def save_surfaces(material, emissive, mask):
    for target, property_name in ((emissive, unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                                  (mask, unreal.MaterialProperty.MP_OPACITY_MASK)):
        if not GRAPH.connect_material_property(target, "", property_name):
            raise RuntimeError(f"Failed to set {property_name}")
    GRAPH.recompile_material(material)
    save(material)
    return material


def create_material(default_texture):
    material = masked_material("M_Companion")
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

    warmth = node(material, unreal.MaterialExpressionScalarParameter, -620, -340,
                  parameter_name="CompanionWarmth", default_value=0.0)
    camera = node(material, unreal.MaterialExpressionCameraVectorWS, -620, -490)
    # A broad, room-fixed key with sky fill and a small amount of reflected light.
    # Keep the silhouette tint proportional to the albedo: no glowing black hair or lashes.
    emissive = shader(material, """
float up = saturate(0.5 + 0.5 * Normal.z);
float key = saturate(0.30 + 0.70 * dot(Normal, float3(0.793,-0.316,0.521)));
float edge = 1.0 - saturate(abs(dot(Normal, ToEye)));
float3 sky = lerp(float3(0.181,0.157,0.161), float3(0.27,0.307,0.362), up);
float3 keyColor = float3(1.02,0.986,0.948) + Warmth * float3(0.21,-0.037,-0.27);
float3 bounce = float3(0.042,0.031,0.025) * saturate(-Normal.z);
float3 light = sky + bounce + keyColor * (0.222 * key + 0.078 * edge * edge * up);
return Base * Tint.rgb * light * lerp(0.68,1.0,Fade);""",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                      ((base, "RGB", "Base"), (tint, "", "Tint"), (fade, "", "Fade"), (normal, "", "Normal"),
                       (camera, "", "ToEye"), (warmth, "", "Warmth")), 0)
    mask = shader(material, OCCLUSION_HLSL + """float threshold = frac(dot(floor(Pixel.xy), float2(0.754877666,0.569840296)));
return (Opacity >= Cutoff && Fade > threshold) ? 1.0 : 0.0;""",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  ((base, "A", "Opacity"), (fade, "", "Fade"), (cutoff, "", "Cutoff"),
                   (pixel, "PixelPosition", "Pixel")) + room_occlusion(material), 260)
    return save_surfaces(material, emissive, mask)


def create_contact_material():
    material = get_asset("M_CompanionContact", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("two_sided", False)
    material.set_editor_property("float_precision_mode",
                                 unreal.MaterialFloatPrecisionMode.MFPM_FULL_MATERIAL_EXPRESSION_ONLY)
    GRAPH.delete_all_material_expressions(material)
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -620, 0)
    density = node(material, unreal.MaterialExpressionScalarParameter, -620, 190,
                   parameter_name="ContactDensity", default_value=0.0, use_custom_primitive_data=True,
                   primitive_data_index=0)
    # The opaque bed is a real-world proxy, not in the depth buffer. Keep
    # the projected footprints behind it and feather the mattress edges.
    opacity = shader(material, OCCLUSION_HLSL + """
float2 delta = UV * 2.0 - 1.0;
float r2 = dot(delta, delta);
float weight = saturate(1.0 - r2);
float3 p = BedEyeOffset + EyeToFragment;
if (BedEnabled > 0.5 && p.z >= BedHalfExtents.z)
{
    float2 local = float2(dot(p.xy, BedOutward.xy), dot(p.xy, float2(-BedOutward.y, BedOutward.x)));
    float2 margin = BedHalfExtents.xy - abs(local);
    weight *= saturate(min(margin.x, margin.y) * 0.6);
}
return Density * weight * weight * (0.52 + 0.48 * saturate(1.0 - 3.0 * r2));
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                     ((uv, "", "UV"), (density, "", "Density")) + room_occlusion(material), 0)
    if not GRAPH.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("Could not connect contact opacity")
    GRAPH.recompile_material(material)
    save(material)


def create_book_material():
    material = masked_material("M_CompanionBook")
    tint = node(material, unreal.MaterialExpressionVectorParameter, -620, 120, parameter_name="Tint",
                default_value=unreal.LinearColor(0.01, 0.01, 0.01, 1))
    mask = shader(material, OCCLUSION_HLSL + "return 1.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  room_occlusion(material), 260)
    return save_surfaces(material, tint, mask)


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
    create_contact_material()
    create_book_material()
    for name in ("SeatedOpen", "SeatedClosed", "LyingOpen", "LyingClosed"):
        import_mesh(name, surfaces)


if __name__ == "__main__":
    main()

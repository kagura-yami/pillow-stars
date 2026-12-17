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
        // Most seated fragments and the viewer are both above the support.
        // A segment wholly above that plane cannot intersect this box.
        float eyeHeight = dot(eyeOffset, up);
        float rayHeight = dot(EyeToFragment, up);
        if (min(eyeHeight, eyeHeight + rayHeight) > extent.z)
            continue;
        float3 across = cross(up, outward);
        float3 eye = float3(dot(eyeOffset, outward), dot(eyeOffset, across), eyeHeight);
        float3 ray = float3(dot(EyeToFragment, outward), dot(EyeToFragment, across), rayHeight);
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
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -620, 750)

    warmth = node(material, unreal.MaterialExpressionScalarParameter, -620, -340,
                  parameter_name="CompanionWarmth", default_value=0.0)
    surface = node(material, unreal.MaterialExpressionVectorParameter, -940, -1460,
                   parameter_name="CompanionSurface", default_value=unreal.LinearColor(0, 0, 0, 0))
    room = room_occlusion(material)
    # CPD layout is shared with UPillowStarsCompanionRig::ProjectContacts.
    # Subtract positions in the graph, before the large-world to float conversion.
    position = node(material, unreal.MaterialExpressionWorldPosition, -1480, -1080)
    lights = []
    for index, name in enumerate(("Head", "LeftPalm", "RightPalm", "Key", "Crown")):
        y = -1150 + index * 200
        control = node(material, unreal.MaterialExpressionVectorParameter, -1120, y,
                       parameter_name="CompanionLight" + name, default_value=unreal.LinearColor(0, 0, 0, 0),
                       use_custom_primitive_data=True, primitive_data_index=index * 4)
        if name not in ("Key", "Crown"):
            offset = node(material, unreal.MaterialExpressionSubtract, -650, y)
            connect(control, "", offset, "A")
            connect(position, "", offset, "B")
            control = offset
        lights.append((control, "", name))
    # No view vector. Stereo eyes see the same diffuse shading, even at grazing angles.
    # Facing terms keep each probe from darkening its own outward-facing surface.
    emissive = shader(material, """
float rig = step(0.5, Key.z);
half3 L = lerp(float3(-0.33,-0.50,0.80), Key.xyz, rig);
// Surface.xyz = face, hair, skin. Unclassified pieces use a matte fabric response.
half face = Surface.x;
half hair = Surface.y;
half skin = Surface.z;
half3 radial = -Head * rsqrt(max(1.0, dot(Head,Head)));
half roundness = rig * (0.49 * face + 0.32 * hair) * saturate((515.0 - dot(Head,Head)) * 0.003);
half3 N = lerp(Normal.xyz, radial, roundness);
half up = saturate(0.5 + 0.5 * N.z);
// Painted half-tones over a continuous diffuse rolloff. The wider transition
// on skin keeps the nose and lips readable as the head turns through the key.
half d = dot(N,L);
half wrap = saturate(0.38 + 0.62 * d);
half ramp = smoothstep(-0.08 - skin * 0.25, 0.24 + skin * 0.23, d);
half key = 0.57 * wrap + 0.43 * ramp;
// Fade the portrait fill before nightfall. Tint already contains room transmission,
// so the reflections below are multiplied by it exactly once, like the diffuse.
half daylight = smoothstep(0.12, 0.76, max(Tint.r, max(Tint.g, Tint.b)));
half3 sky = lerp(half3(0.078,0.054,0.094), half3(0.132,0.145,0.219), up);
half3 sun = half3(1.11,0.982,0.85) + Warmth * half3(0.19,-0.012,-0.22);
half3 light = sky + sun * ((0.30 + daylight * 0.115) * key);
light += half3(0.126,0.051,0.033) * saturate(0.52 - N.z);
light += skin * (1.0 - key) * half3(0.108,0.047,0.031);
// A fixed side light catches the outside of locks, ears and sleeves. Its axis
// turns with the key and does not depend on either eye's position.
half2 side = normalize(half2(1.0 - 0.35 * L.y, 0.35 * L.x));
half sideN = dot(N.xy,side);
half edge = smoothstep(0.81, 1.03, abs(sideN) + 0.28 * N.z);
half3 rim = lerp(half3(0.94,0.63,0.98), half3(1.34,0.87,0.48), saturate(sideN + 0.5));
half3 dye = Base;
half3 reflection = 0.0;
[branch] if (face > 0.5)
{
    // Keep eyelash ink and brows dark. The cheek comes from the authored blush.
    half3 fill = half3(0.302,0.286,0.294) + daylight * half3(0.52,0.478,0.405);
    light = lerp(light, fill + sun * (0.105 + 0.133 * key), 0.78);
    half iris = 0.0;
    half lid = 0.0;
    if (EyeLayout > 0.5)
    {
        // Victoria has dedicated iris materials. The two mirrored islands on
        // the other faces live at the top of the sheet, or at the foot for Eku.
        half2 center = EyeLayout > 2.5 ? half2(0.382,0.858) : half2(0.350,0.162);
        half2 delta = (half2(abs(UV.x-0.5), UV.y) - center) * half2(7.08,6.22);
        iris = EyeLayout < 1.5 ? 1.0 : 1.0 - smoothstep(0.80,1.04,dot(delta,delta));
        lid = EyeLayout < 1.5 ? 0.0 : iris * (1.0 - smoothstep(-0.52,0.35,delta.y));
    }
    // Increase colour separation proportionally, preserving iris gradients and
    // white catchlights. Subtracting a constant clips the weaker channels.
    half peak = max(Base.r,max(Base.g,Base.b));
    half3 relative = Base / max(peak,0.01);
    dye = Base * lerp(1.0, relative, 0.54 + 0.40 * iris);
    dye *= 1.0 - iris * 0.54 * (1.0 - relative);
    light *= (0.46 + 0.54 * smoothstep(0.08,0.84,peak) + 0.025 * iris) * (1.0 - 0.40 * lid);
    // Recess the upper face under the fringe. This follows head tilt and
    // blinking without projecting a painted shadow over the closed lids.
    half brow = smoothstep(-6.1, -0.65, dot(-Head,Crown.xyz)) * rig;
    light *= 1.0 - brow * (1.0 - 0.58 * iris) * half3(0.39,0.45,0.42);
}
else if (hair > 0.5)
{
    half lift = dot(radial, Crown.xyz);
    half strand = dot(Normal.xyz, Crown.xyz);
    half band = 1.0 - smoothstep(0.024, 0.14, abs(lift - 0.44 + 0.24 * (strand - lift)));
    half gloss = band * smoothstep(0.05, 0.88, d)
        * saturate((570.0 - dot(Head,Head)) * 0.004) * rig;
    // Preserve hand-painted dark roots and coloured glints on dark hair.
    half peak = max(Base.r, max(Base.g,Base.b));
    half pale = smoothstep(0.42,0.90,peak);
    dye = Base * lerp(1.0, Base / max(peak,0.01), 0.34 - 0.24 * pale);
    light *= lerp(half3(1.04,0.82,1.24),half3(1.30,1.20,1.12),pale);
    light += daylight * half3(0.158,0.096,0.085) * (0.6 + 0.4 * key);
    reflection = gloss * lerp(half3(0.068,0.045,0.176),half3(0.14,0.13,0.12),pale);
    // Soft backlight on the crown and outer tufts. Use the radial term as
    // well as the strand normals so a broad front lock cannot turn white.
    half outer = max(abs(dot(radial.xy,side)),radial.z);
    half outline = smoothstep(0.84,1.0,outer) * rig;
    half facing = saturate(0.18 + 0.86 * max(abs(sideN), N.z));
    reflection += outline * facing * (0.10 + 0.77 * daylight) * rim;
    light *= 0.82 + 0.19 * smoothstep(0.03,0.48,peak);
}
else
{
    half peak = max(Base.r,max(Base.g,Base.b));
    dye = Base * lerp(1.0, Base / max(peak,0.01), 0.23);
    light += daylight * (0.44 + 0.56 * key) * (0.2 + 0.8 * smoothstep(0.19,0.87,peak))
        * (half3(0.13,0.12,0.104) + skin * half3(0.18,0.126,0.08));
}
reflection += rim * edge * (0.05 + 0.31 * daylight) * (0.59 + 0.32 * hair - 0.56 * face);
// A broad chin shadow and two smaller, short-range palm occluders.
half head = saturate(1.0 - dot(Head,Head) / 1100.0) * saturate((dot(Head,N) + 4.0) * 0.095);
half left = saturate(1.0 - dot(LeftPalm,LeftPalm) / 230.0) * saturate((dot(LeftPalm,N) + 0.6) * 0.26);
half right = saturate(1.0 - dot(RightPalm,RightPalm) / 230.0) * saturate((dot(RightPalm,N) + 0.6) * 0.26);
half shade = rig * max(0.59 * head, 0.51 * max(left,right));
// Keep the mattress response local to its top. Legs hanging past the edge
// must not turn dark below the imaginary extension of the bed plane.
float3 p = BedEyeOffset + EyeToFragment;
float2 xy = float2(dot(p.xy, BedOutward.xy), dot(p.xy, float2(-BedOutward.y, BedOutward.x)));
float3 gap = float3(abs(xy) - BedHalfExtents.xy, abs(p.z - BedHalfExtents.z));
half bed = BedEnabled * saturate(1.0 - max(gap.z, max(gap.x,gap.y)) * 0.0833);
shade = max(shade, bed * (0.51 - 0.22 * up));
// Reflections remain tied to the garment's dyed colour and dim with the room.
half3 color = (dye * light + reflection * lerp(sqrt(max(Base,0.0)),Base,0.5)) * Tint.rgb;
color *= (1.0 - shade * half3(0.93,0.99,0.89)) * lerp(0.68,1.0,Fade);
#if FEATURE_LEVEL == FEATURE_LEVEL_ES3_1
// No mobile HDR tonemapper. Roll off peaks together to retain the colour of
// bright strands. A common scale avoids clipping red before blue or green.
float brightest = max(color.r, max(color.g, color.b));
float excess = max(brightest - 0.76, 0.0);
color *= 1.0 - excess * excess / (max(brightest,0.76) * (0.24 + excess));
#endif
return color;""",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                      ((base, "RGB", "Base"), (tint, "", "Tint"), (fade, "", "Fade"), (normal, "", "Normal"),
                       (warmth, "", "Warmth"), (surface, "", "Surface"), (surface, "A", "EyeLayout"),
                       (uv, "", "UV")) + tuple(lights)
                      + tuple(entry for entry in room if not entry[2].startswith("Pillow")), 0)
    mask = shader(material, OCCLUSION_HLSL + """float threshold = frac(dot(floor(Pixel.xy), float2(0.754877666,0.569840296)));
return (Opacity >= Cutoff && Fade > threshold) ? 1.0 : 0.0;""",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  ((base, "A", "Opacity"), (fade, "", "Fade"), (cutoff, "", "Cutoff"),
                   (pixel, "PixelPosition", "Pixel")) + room, 260)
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
    elongated = node(material, unreal.MaterialExpressionScalarParameter, -620, 360,
                      parameter_name="ContactElongated", default_value=0.0, use_custom_primitive_data=True,
                      primitive_data_index=1)
    # The opaque bed is a real-world proxy, not in the depth buffer. Keep
    # the projected footprints behind it and feather the mattress edges.
    opacity = shader(material, OCCLUSION_HLSL + """
float2 delta = UV * 2.0 - 1.0;
// A shallow capsule reaches both the heel and the toe without a second draw.
delta.x = lerp(abs(delta.x), max(0.0, 1.52 * abs(delta.x) - 0.52), Elongated);
float r2 = dot(delta, delta);
float outer = saturate(1.0 - r2);
float inner = saturate(1.0 - 2.75 * r2);
float weight = 0.78 * outer * outer + 0.22 * inner * inner;
float3 p = BedEyeOffset + EyeToFragment;
if (BedEnabled > 0.5 && p.z >= BedHalfExtents.z)
{
    float2 local = float2(dot(p.xy, BedOutward.xy), dot(p.xy, float2(-BedOutward.y, BedOutward.x)));
    float2 margin = BedHalfExtents.xy - abs(local);
    weight *= smoothstep(0.0, 3.2, min(margin.x, margin.y));
}
return Density * weight;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                     ((uv, "", "UV"), (density, "", "Density"), (elongated, "", "Elongated"))
                     + room_occlusion(material), 0)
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

"""Recover the dormant eye and cheek meshes in Eku's VRM 0 face atlas."""

from math import copysign


def _islands(data):
    """Iterate connected surfaces, independent of Blender's vertex ordering."""
    neighbours = [[] for _ in data.vertices]
    for edge in data.edges:
        a, b = edge.vertices
        neighbours[a].append(b)
        neighbours[b].append(a)
    pending = set(range(len(neighbours)))
    while pending:
        group = [pending.pop()]
        for i in group:
            for j in neighbours[i]:
                if j in pending:
                    pending.remove(j)
                    group.append(j)
        yield group


def apply_eku_expressions(mesh, basis, targets):
    """Run before rig normalization, while the original eye poses and UVs exist."""
    data = mesh.data
    keys = data.shape_keys.key_blocks
    required = ("extra_shy_2", "eye_look_left", "eye_smile_1", "mouth_ω", "mouth_o_1",
                "eyebrow_fun", "eyebrow_sad", "mouth_straight", "eye_jito_1")
    if not data.uv_layers.active or any(name not in keys for name in required):
        return
    if not {"CompanionSqueeze", "CompanionBlank"} <= targets.keys():
        return

    # These pieces have no VRM expression bindings. Check both atlas coordinates
    # and topology, so another model with similar key names keeps its own poses.
    uv = {loop.vertex_index: item.uv.copy()
          for loop, item in zip(data.loops, data.uv_layers.active.data, strict=True)}
    groups = list(_islands(data))
    skin = max(groups, key=len)
    parts = {"squeeze": [], "blank": [], "heart": [], "spiral": [], "sweat": [], "pupil": []}
    for group in groups:
        n = len(group)
        if n not in (25, 38, 65, 73, 193):
            continue
        u = sum(uv[i].x for i in group) / n
        v = 1.0 - sum(uv[i].y for i in group) / n
        if n == 38 and .04 < u < .07 and .42 < v < .45:
            parts["squeeze"].append(group)
        elif n == 25 and .11 < u < .13 and .42 < v < .45:
            parts["blank"].append(group)
        elif n == 193 and .03 < u < .05 and .24 < v < .27:
            parts["heart"].append(group)
        elif n == 193 and .05 < u < .15 and .05 < v < .07:
            parts["spiral"].append(group)
        elif n == 73 and .15 < u < .18 and .18 < v < .21:
            parts["sweat"].append(group)
        elif n == 65 and .27 < min(u, 1 - u) < .30 and .92 < v < .95:
            parts["pupil"].append(group)
    if len(skin) != 2718 or any(len(pieces) != (1 if name == "sweat" else 2)
                               for name, pieces in parts.items()):
        return
    if any(abs(basis[i].z - 1.118) > .012 for group in parts["blank"] for i in group):
        return

    # Close the skin, then retract whole moving eyelash/iris layers, including
    # static seam vertices. Reuse the artist's two pairs of pre-textured symbols.
    closed = keys["eye_smile_1"].data
    hide = [group for group in groups if group is not skin
            and any((closed[i].co - basis[i]).length > .00001 for i in group)]
    for pose, symbol, center in (("CompanionSqueeze", "squeeze", 1115.5),
                                 ("CompanionBlank", "blank", 1118.0)):
        target = targets[pose]
        for i in skin:
            target[i] += closed[i].co - basis[i]
        for group in hide:
            for i in group:
                target[i].y -= .040
        for group in parts[symbol]:
            for i in group:
                # Follow the curvature of the closed cheeks in source millimetres.
                x = (abs(basis[i].x) * 1000 - 38) * 1.8 + 35
                z = (basis[i].z * 1000 - center) * 1.8 + 1120
                y = 61.8 - .375 * (x - 34) + .205 * (z - 1120) - .0045 * (x - 34) ** 2
                target[i].xyz = copysign(x, basis[i].x) * .001, y * .001, z * .001

    def compose(name, **weights):
        target = [p.copy() for p in basis]
        for key, weight in weights.items():
            for i, vertex in enumerate(keys[key].data):
                target[i] += (vertex.co - basis[i]) * weight
        targets[name] = target
        return target

    heart = compose("CompanionHeart", eyebrow_fun=.57, mouth_ω=1.)
    spiral = compose("CompanionDizzy", eyebrow_sad=.70, mouth_o_1=.56)
    sweat = compose("CompanionSweat", eyebrow_sad=.68, eye_jito_1=.65, mouth_straight=1.)
    for target, part, distance in ((heart, "heart", .03902), (spiral, "spiral", .05064),
                                   (sweat, "sweat", .035)):
        for group in parts[part]:
            for i in group:
                target[i].y += distance
    cat = compose("CompanionCat", eyebrow_fun=.50, mouth_ω=1.)
    for group in parts["pupil"]:
        center = sum((basis[i] for i in group[1:]), basis[group[0]].copy()) / len(group)
        for i in group:
            cat[i].x -= (basis[i].x - center.x) * .58
            cat[i].z += (basis[i].z - center.z) * .39
            cat[i].y += .0015

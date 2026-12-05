"""Map Merge: play on the field of one arena surrounded by the background of another.

How it works
------------
Every standard Soccar arena keeps its playing field, gameplay actors and its
scenery (stands, crowd, sky, lights, fog...) together in one persistent level
package (``<Arena>_P.upk``). Each level also lists sublevels that the game
always streams in with it (``LevelStreamingAlwaysLoaded``: SFX, out-of-bounds
art, and so on).

Map Merge builds two packages from the stock files:

* **Field package** (encrypted, built from the *field* arena): the level keeps
  its field geometry, collision and every gameplay actor, but its scenery
  actors and scenery mesh components are switched off by nulling their
  references (an in-place 4-byte edit, so no object is moved or resized).
  Its always-loaded sublevel slots are pointed at the background package
  (and at the background arena's own scenery sublevels).

* **Background package** (``RS_MapMerge_BG.upk``, unencrypted like a workshop
  map, built from the *background* arena): the level keeps only scenery; its
  field, collision and gameplay actors and its Kismet are switched off.

The field package then becomes the Match Map donor, so the existing
online-safe aliasing (source keys, forced packages, NetIndex sync) installs it
in place of every arena. The background package is a client-only sublevel and
never replicates.
"""
from __future__ import annotations

from dataclasses import dataclass, field, replace
import io
import math
import struct
import uuid
from pathlib import Path

import rl_upk_editor as editor

RF_HAS_STACK = 0x0200000000000000

BACKGROUND_PACKAGE = 'RS_MapMerge_BG'
# Bump when the split rules or the package layout change, so cached builds are rebuilt.
CACHE_VERSION = 'v5'

# Standard Soccar field (Unreal units). The playing volume is 8192 x 10240 x
# 2044 plus the goals (about 880 deep); the margin keeps wall trim, glass and
# goal frames on the field side.
FIELD_HALF_X = 4096.0
FIELD_HALF_Y = 6000.0
FIELD_TOP_Z = 2100.0
FIELD_MARGIN = 300.0

# Actor classes that are part of the match itself: always kept with the field
# and removed from the background level.
GAMEPLAY_CLASSES = frozenset({
    'VehiclePickup_Boost_TA', 'PlayerStart_TA', 'GoalVolume_TA', 'GoalCrossbarVolume_TA',
    'GoalCrossbarVolumeManager_TA', 'Pylon_Soccar_TA', 'PointInSpace_TA', 'DecalBlockingActor_TA',
    'CameraActor', 'TriggerVolume', 'BlockingVolume', 'Note', 'Brush', 'KillZVolume_TA',
    'LightmassImportanceVolume', 'LightmassCharacterIndirectDetailVolume', 'PrecomputedVisibilityVolume',
})

# Actor classes that make up the look of the surroundings: taken from the
# background arena only.
ENVIRONMENT_CLASSES = frozenset({
    'SkyLight', 'SkyLightToggleable', 'SkyLightVolume_TA', 'ExponentialHeightFog', 'HeightFog',
    'DirectionalLight', 'DirectionalLightToggleable', 'DominantDirectionalLight',
    'DominantDirectionalLightMovable', 'PointLight', 'PointLightMovable', 'PointLightToggleable',
    'DominantPointLight', 'SpotLight', 'SpotLightMovable', 'SpotLightToggleable', 'DominantSpotLight',
    'StaticLightCollectionActor', 'StaticLensFlareSource', 'LensFlareSource', 'Emitter',
    'StaticEmitterCollectionActor', 'SceneCaptureCubeMapActor', 'SceneCapture2DActor',
    'WindDirectionalSource', 'AmbientSound', 'AmbientSoundSimple', 'AmbientSoundNonLoop',
    'AmbientSoundSimpleToggleable', 'AmbientSoundMovable', 'AkAmbientSound', 'PostProcessVolume',
    'CrowdActor_TA', 'CrowdManager_TA', 'FogVolumeDensityInfo', 'FogVolumeConstantDensityInfo',
})

# Actor classes that do not render on their own and that both levels may
# depend on (for example through Kismet).
SHARED_CLASSES = frozenset({'WorldInfo', 'MaterialInstanceActor', 'PrefabInstance'})

# Mesh name fragments that always mean scenery, wherever the mesh sits.
BACKGROUND_MESH_WORDS = (
    'oob', 'sky', 'fog', 'tree', 'bush', 'bleacher', 'crowd', 'mountain', 'hill', 'city',
    'terrain', 'building', 'cloud', 'roof', 'banner', 'lightcone', 'light_cone', 'field_lights',
    'seat', 'skyline', 'horizon', 'water_plane', 'ocean', 'monorail', 'blimp',
)
# Mesh name fragments that always mean the playing field.
FIELD_MESH_WORDS = ('fieldcollision', '_collision', 'collision_')


@dataclass
class Slot:
    """A 4-byte object reference that can be nulled in place."""
    export_index: int      # export that holds the reference (0-based)
    offset: int            # byte offset inside that export's serialized data
    target: int            # referenced object (1-based export index)
    label: str             # human readable description for reports
    verdict: str           # 'field', 'background', 'shared'


@dataclass
class StreamingSlot:
    export_index: int
    offset: int            # offset of the PackageName FName value inside the export
    package_name: str
    class_name: str

    @property
    def always_loaded(self) -> bool:
        return self.class_name == 'LevelStreamingAlwaysLoaded'


@dataclass
class LevelLayout:
    level_export: int                      # 0-based
    slots: list[Slot] = field(default_factory=list)
    streaming: list[StreamingSlot] = field(default_factory=list)
    game_sequences: list[tuple[int, int]] = field(default_factory=list)  # (offset, target)


def _object_ref(raw: bytes, offset: int) -> int:
    return struct.unpack_from('<i', raw, offset)[0]


def _properties(pkg, export) -> tuple[bytes, int | None, list]:
    """Serialized bytes, end of the tagged property stream and the properties."""
    raw = pkg.object_data(export)
    starts = (26,) if export.object_flags & RF_HAS_STACK else ()
    for start in starts + (4, 8, 12, 0, 16):
        end, props, ok = editor._try_parse_property_stream(pkg, raw, start)
        if ok and (props or start in starts):
            return raw, end, props
    return raw, None, []


def _prop(props, name: str):
    return next((p for p in props if p.name == name), None)


def _vector(raw: bytes, prop, default=(0.0, 0.0, 0.0)):
    if prop is None or prop.size < 12:
        return default
    return struct.unpack_from('<3f', raw, prop.value_offset)


def _rotator(raw: bytes, prop):
    if prop is None or prop.size < 12:
        return (0, 0, 0)
    return struct.unpack_from('<3i', raw, prop.value_offset)


def _float(raw: bytes, prop, default=1.0):
    if prop is None or prop.size < 4:
        return default
    return struct.unpack_from('<f', raw, prop.value_offset)[0]


def _rotation_matrix(rotator):
    """UE3 FRotator (pitch, yaw, roll in 65536ths of a turn) to a 3x3 matrix."""
    pitch, yaw, roll = (v * math.tau / 65536.0 for v in rotator)
    sp, cp = math.sin(pitch), math.cos(pitch)
    sy, cy = math.sin(yaw), math.cos(yaw)
    sr, cr = math.sin(roll), math.cos(roll)
    return (
        (cp * cy, cp * sy, sp),
        (sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp),
        (-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp),
    )


@dataclass
class Transform:
    location: tuple = (0.0, 0.0, 0.0)
    rotation: tuple = (0, 0, 0)
    scale: tuple = (1.0, 1.0, 1.0)

    def apply_box(self, origin, extent):
        """World axis-aligned box (center, half extent) of a local box."""
        rows = _rotation_matrix(self.rotation)
        local = [origin[i] * self.scale[i] for i in range(3)]
        half = [abs(extent[i] * self.scale[i]) for i in range(3)]
        center = [self.location[j] + sum(local[i] * rows[i][j] for i in range(3)) for j in range(3)]
        world_half = [sum(half[i] * abs(rows[i][j]) for i in range(3)) for j in range(3)]
        return center, world_half

    def then(self, parent: 'Transform') -> 'Transform':
        """This transform placed inside ``parent`` (translation and scale exact,
        rotations summed, which is exact for the yaw-only placements arenas use)."""
        rows = _rotation_matrix(parent.rotation)
        local = [self.location[i] * parent.scale[i] for i in range(3)]
        location = tuple(parent.location[j] + sum(local[i] * rows[i][j] for i in range(3)) for j in range(3))
        rotation = tuple(self.rotation[i] + parent.rotation[i] for i in range(3))
        scale = tuple(self.scale[i] * parent.scale[i] for i in range(3))
        return Transform(location, rotation, scale)


def _actor_transform(raw, props) -> Transform:
    draw = _float(raw, _prop(props, 'DrawScale'))
    draw3d = _vector(raw, _prop(props, 'DrawScale3D'), (1.0, 1.0, 1.0))
    return Transform(_vector(raw, _prop(props, 'Location')), _rotator(raw, _prop(props, 'Rotation')),
                     tuple(v * draw for v in draw3d))


def _component_transform(raw, props) -> Transform:
    scale = _float(raw, _prop(props, 'Scale'))
    scale3d = _vector(raw, _prop(props, 'Scale3D'), (1.0, 1.0, 1.0))
    return Transform(_vector(raw, _prop(props, 'Translation')), _rotator(raw, _prop(props, 'Rotation')),
                     tuple(v * scale for v in scale3d))


class _Arena:
    """Read-only view of one decrypted arena level."""

    def __init__(self, pkg):
        self.pkg = pkg
        self._bounds: dict[int, tuple | None] = {}
        self._props: dict[int, tuple] = {}

    def props(self, index: int):
        """Properties of a 1-based export index (cached)."""
        if index not in self._props:
            self._props[index] = _properties(self.pkg, self.pkg.exports[index - 1])
        return self._props[index]

    def path(self, index: int) -> str:
        if index == 0:
            return 'None'
        try:
            return self.pkg.resolve_object_path(index)
        except Exception:
            return f'?{index}'

    def class_name(self, index: int) -> str:
        if index <= 0:
            return 'import' if index < 0 else 'None'
        return self.pkg.export_class_name(self.pkg.exports[index - 1])

    def mesh_bounds(self, index: int):
        """(origin, extent) of a StaticMesh export, from its cooked Bounds."""
        if index in self._bounds:
            return self._bounds[index]
        result = None
        if index > 0 and self.class_name(index) == 'StaticMesh':
            raw, end, _ = self.props(index)
            if end is not None and end + 28 <= len(raw):
                values = struct.unpack_from('<7f', raw, end)
                if all(math.isfinite(v) for v in values):
                    result = (values[0:3], values[3:6])
        self._bounds[index] = result
        return result

    def component_mesh(self, component: int) -> int:
        if component <= 0:
            return 0
        raw, _, props = self.props(component)
        prop = _prop(props, 'StaticMesh')
        if prop is not None:
            return _object_ref(raw, prop.value_offset)
        export = self.pkg.exports[component - 1]
        archetype = export.archetype_index
        if archetype > 0 and self.class_name(archetype) in ('StaticMeshComponent', 'DynamicMeshComponent_TA'):
            return self.component_mesh(archetype)
        return 0

    def classify_mesh(self, mesh: int, world: Transform) -> tuple[str, str]:
        """('field' | 'background', reason) for a mesh placed with ``world``."""
        name = self.path(mesh).lower() if mesh else ''
        if any(word in name for word in FIELD_MESH_WORDS):
            return 'field', 'collision mesh'
        if any(word in name for word in BACKGROUND_MESH_WORDS):
            return 'background', 'scenery mesh name'
        bounds = self.mesh_bounds(mesh) if mesh > 0 else None
        if bounds is None:
            # No bounds (import or unreadable): decide by the pivot alone.
            x, y, z = world.location
            inside = (abs(x) <= FIELD_HALF_X + FIELD_MARGIN and abs(y) <= FIELD_HALF_Y + FIELD_MARGIN
                      and -FIELD_MARGIN <= z <= FIELD_TOP_Z + FIELD_MARGIN)
            return ('field', 'pivot inside field') if inside else ('background', 'pivot outside field')
        center, half = world.apply_box(*bounds)
        inside = (abs(center[0]) + half[0] <= FIELD_HALF_X + FIELD_MARGIN
                  and abs(center[1]) + half[1] <= FIELD_HALF_Y + FIELD_MARGIN
                  and center[2] - half[2] >= -FIELD_MARGIN
                  and center[2] + half[2] <= FIELD_TOP_Z + FIELD_MARGIN)
        return ('field', 'inside field bounds') if inside else ('background', 'reaches outside field')


def find_persistent_level(pkg) -> int:
    for index, export in enumerate(pkg.exports):
        if pkg.export_class_name(export) == 'Level' and \
                pkg.resolve_object_path(index + 1) == 'TheWorld.PersistentLevel':
            return index
    raise ValueError('The arena has no persistent level.')


def _skip_fstring(raw: bytes, offset: int) -> int:
    length = struct.unpack_from('<i', raw, offset)[0]
    size = length if length >= 0 else -length * 2
    if size < 0 or size > 4096:
        raise ValueError('Unexpected level URL string')
    return offset + 4 + size


def analyze_level(pkg) -> LevelLayout:
    """Classify every actor (and every collection component) of the arena level."""
    arena = _Arena(pkg)
    level_index = find_persistent_level(pkg)
    level = pkg.exports[level_index]
    raw = pkg.object_data(level)
    end, _, ok = editor._try_parse_property_stream(pkg, raw, 4)   # NetIndex, then properties
    if not ok:
        raise ValueError('The arena level could not be read.')
    layout = LevelLayout(level_index)

    # ULevel: Actors (TTransArray: owner, then the array), URL, Model,
    # ModelComponents, GameSequences.
    offset = end + 4
    count = struct.unpack_from('<i', raw, offset)[0]
    if not 0 < count < 100000:
        raise ValueError('Unexpected actor list in the arena level.')
    offset += 4
    actor_slots = [(offset + 4 * k, _object_ref(raw, offset + 4 * k)) for k in range(count)]
    offset += 4 * count
    for _ in range(4):                                   # Protocol, Host, Map, Portal
        offset = _skip_fstring(raw, offset)
    options = struct.unpack_from('<i', raw, offset)[0]
    offset += 4
    for _ in range(options):
        offset = _skip_fstring(raw, offset)
    offset += 8                                          # Port, Valid
    offset += 4                                          # Model
    model_components = struct.unpack_from('<i', raw, offset)[0]
    offset += 4 + 4 * model_components
    sequences = struct.unpack_from('<i', raw, offset)[0]
    if 0 <= sequences < 64:
        offset += 4
        for k in range(sequences):
            layout.game_sequences.append((offset + 4 * k, _object_ref(raw, offset + 4 * k)))

    for position, (slot_offset, actor) in enumerate(actor_slots):
        if actor <= 0:
            continue
        cls = arena.class_name(actor)
        label = arena.path(actor).rsplit('.', 1)[-1] + ' (' + cls + ')'
        if position < 2 or cls in SHARED_CLASSES:
            verdict = 'shared'
        elif cls in GAMEPLAY_CLASSES:
            verdict = 'field'
        elif cls in ENVIRONMENT_CLASSES:
            verdict = 'background'
        elif cls == 'StaticMeshCollectionActor':
            verdict = 'shared'
            _classify_collection(arena, actor, layout)
        else:
            verdict = _classify_placed_actor(arena, actor)
        layout.slots.append(Slot(level_index, slot_offset, actor, label, verdict))

    for index, export in enumerate(pkg.exports):
        cls = pkg.export_class_name(export)
        if not cls.startswith('LevelStreaming'):
            continue
        sraw, _, sprops = _properties(pkg, export)
        name = _prop(sprops, 'PackageName')
        if name is not None and name.tag_type == 'NameProperty':
            value = editor.decode_name_ref(sraw[name.value_offset:name.value_offset + 8], pkg)
            layout.streaming.append(StreamingSlot(index, name.value_offset, value, cls))
    return layout


def _classify_collection(arena: _Arena, actor: int, layout: LevelLayout) -> None:
    raw, _, props = arena.props(actor)
    array = _prop(props, 'StaticMeshComponents')
    if array is None:
        return
    count = struct.unpack_from('<i', raw, array.value_offset)[0]
    for k in range(count):
        offset = array.value_offset + 4 + 4 * k
        component = _object_ref(raw, offset)
        if component <= 0:
            continue
        craw, _, cprops = arena.props(component)
        mesh = arena.component_mesh(component)
        verdict, reason = arena.classify_mesh(mesh, _component_transform(craw, cprops))
        label = arena.path(mesh).rsplit('.', 1)[-1] if mesh else arena.path(component).rsplit('.', 1)[-1]
        layout.slots.append(Slot(actor - 1, offset, component, f'{label} [{reason}]', verdict))


def _classify_placed_actor(arena: _Arena, actor: int) -> str:
    """Mesh actors (StaticMeshActor, InterpActor, DynamicMeshActor_TA, FX...)
    and anything unknown: decided by where they sit."""
    raw, _, props = arena.props(actor)
    placement = _actor_transform(raw, props)
    mesh = 0
    for name in ('StaticMeshComponent', 'SkeletalMeshComponent'):
        prop = _prop(props, name)
        if prop is not None:
            component = _object_ref(raw, prop.value_offset)
            if component > 0:
                craw, _, cprops = arena.props(component)
                mesh = arena.component_mesh(component)
                placement = _component_transform(craw, cprops).then(placement)
            break
    return arena.classify_mesh(mesh, placement)[0]


# ---------------------------------------------------------------------------
# Building the two packages
# ---------------------------------------------------------------------------

NAME_FLAGS = 0x0007001000000000
FIELD_SUBLEVEL_WORDS = ('field', 'collision')


class PackageBuilder:
    """Edits a decrypted (plain) package image.

    In-place edits keep every offset. New names and exports grow the header
    tables; new or relocated export data is appended after the last export,
    so every existing object keeps its relative position.
    """

    def __init__(self, pkg):
        self.pkg = pkg
        self.summary = pkg.summary
        self.data = bytearray(pkg.file_bytes)
        self.names = list(pkg.names)
        self._name_lookup = {}
        for entry in self.names:
            self._name_lookup.setdefault(entry.name.lower(), entry.index)
        self.exports = [replace(e, net_objects=list(e.net_objects)) for e in pkg.exports]
        self.tail = bytearray()
        self._tail_exports: dict[int, int] = {}   # 0-based export -> offset inside tail

    # Names -----------------------------------------------------------------
    def name_index(self, text: str) -> int:
        index = self._name_lookup.get(text.lower())
        if index is None:
            index = len(self.names)
            self.names.append(editor.NameEntry(index, text, NAME_FLAGS))
            self._name_lookup[text.lower()] = index
        return index

    def fname(self, text: str, instance: int = -1) -> bytes:
        return editor.serialize_fname(editor.FNameRef(self.name_index(text), instance), self.summary)

    # Export data -----------------------------------------------------------
    def export_data(self, export_index: int) -> bytes:
        if export_index in self._tail_exports:
            start = self._tail_exports[export_index]
            return bytes(self.tail[start:start + self.exports[export_index].serial_size])
        export = self.exports[export_index]
        return bytes(self.data[export.serial_offset:export.serial_offset + export.serial_size])

    def write(self, export_index: int, offset: int, value: bytes) -> None:
        if export_index in self._tail_exports:
            raise ValueError('Relocated exports are written whole.')
        export = self.exports[export_index]
        if offset < 0 or offset + len(value) > export.serial_size:
            raise ValueError('Edit outside the object.')
        start = export.serial_offset + offset
        self.data[start:start + len(value)] = value

    def null(self, export_index: int, offset: int) -> None:
        self.write(export_index, offset, b'\0\0\0\0')

    def relocate(self, export_index: int, value: bytes) -> None:
        """Give an export new serialized data (stored after the last export)."""
        self._tail_exports[export_index] = len(self.tail)
        self.tail += value
        self.exports[export_index].serial_size = len(value)

    def add_export(self, template_index: int, name: str, instance: int, value: bytes) -> int:
        """A copy of a template export's table entry with new data. Returns the
        new 1-based object index."""
        template = self.exports[template_index]
        entry = replace(template, table_index=len(self.exports), net_objects=[],
                        object_name=editor.FNameRef(self.name_index(name), instance), export_flags=0)
        self.exports.append(entry)
        self.relocate(entry.table_index, value)
        return entry.table_index + 1

    # Output ----------------------------------------------------------------
    def build(self) -> bytes:
        summary = self.summary
        old_depends = summary.depends_offset
        if not (summary.name_offset < summary.import_offset < summary.export_offset < old_depends):
            raise ValueError('Unexpected package table order.')
        imports_blob = bytes(self.data[summary.import_offset:summary.export_offset])
        names_blob = b''.join(editor.serialize_name_entry(n) for n in self.names)
        import_offset = summary.name_offset + len(names_blob)
        export_offset = import_offset + len(imports_blob)

        def serialize_exports() -> bytes:
            return b''.join(editor.serialize_export_entry(e, summary) for e in self.exports)

        new_depends = export_offset + len(serialize_exports())
        delta = new_depends - old_depends
        body = self.data[old_depends:]
        tail_base = new_depends + len(body)
        original = self.pkg.exports
        for index, export in enumerate(self.exports):
            if index in self._tail_exports:
                export.serial_offset = tail_base + self._tail_exports[index]
            elif export.serial_size > 0 and original[index].serial_offset >= old_depends:
                export.serial_offset = original[index].serial_offset + delta
        exports_blob = serialize_exports()

        offsets = editor._find_summary_offsets(self.data)
        header = bytearray(self.data[:summary.name_offset]) + names_blob + imports_blob + exports_blob
        patch = editor.patch_i32_le
        patch(header, offsets['name_count_offset'], len(self.names))
        patch(header, offsets['export_count_offset'], len(self.exports))
        patch(header, offsets['import_offset_offset'], import_offset)
        patch(header, offsets['export_offset_offset'], export_offset)
        patch(header, offsets['depends_offset_offset'], new_depends)
        if summary.import_export_guids_offset:
            patch(header, offsets['import_export_guids_offset_offset'], summary.import_export_guids_offset + delta)
        if 'thumbnail_table_offset_offset' in offsets and summary.thumbnail_table_offset:
            patch(header, offsets['thumbnail_table_offset_offset'], summary.thumbnail_table_offset + delta)
        editor._patch_generation_counts(header, offsets, len(self.exports), len(self.names))
        return bytes(header) + bytes(body) + bytes(self.tail)


def _find_world_info(arena: _Arena, layout: LevelLayout) -> int:
    for slot in layout.slots:
        if slot.export_index == layout.level_export and arena.class_name(slot.target) == 'WorldInfo':
            return slot.target - 1
    raise ValueError('The arena has no WorldInfo.')


def _set_streaming_levels(builder: PackageBuilder, arena: _Arena, layout: LevelLayout,
                          wanted: list[str]) -> None:
    """Make the level always load exactly ``wanted`` sublevels (in order),
    leaving its Kismet-driven streaming entries as they are."""
    always = [s for s in layout.streaming if s.always_loaded]
    if not always:
        raise ValueError('The field arena has no always-loaded sublevel to extend.')
    template = always[0]
    template_data = builder.export_data(template.export_index)
    chosen: list[int] = []      # 1-based LevelStreaming objects, in order
    for position, package in enumerate(wanted):
        if position < len(always):
            slot = always[position]
            builder.write(slot.export_index, slot.offset, builder.fname(package))
            chosen.append(slot.export_index + 1)
        else:
            value = bytearray(template_data)
            value[template.offset:template.offset + 8] = builder.fname(package)
            struct.pack_into('<i', value, 0, -1)          # NetIndex: not a network object
            chosen.append(builder.add_export(template.export_index, 'LevelStreamingAlwaysLoaded',
                                             9000 + position, bytes(value)))

    world_info = _find_world_info(arena, layout)
    raw, _, props = _properties(builder.pkg, builder.pkg.exports[world_info])
    raw = builder.export_data(world_info)
    array = _prop(props, 'StreamingLevels')
    if array is None or array.tag_type != 'ArrayProperty':
        raise ValueError('The arena WorldInfo has no streaming level list.')
    count = struct.unpack_from('<i', raw, array.value_offset)[0]
    current = [_object_ref(raw, array.value_offset + 4 + 4 * k) for k in range(count)]
    always_objects = {s.export_index + 1 for s in always}
    kept = [ref for ref in current if ref not in always_objects]
    refs = kept + chosen
    value = struct.pack('<i', len(refs)) + b''.join(struct.pack('<i', r) for r in refs)
    old_end = array.value_offset + array.size
    rebuilt = bytearray(raw[:array.value_offset]) + value + raw[old_end:]
    struct.pack_into('<i', rebuilt, array.tag_offset + 16, len(value))   # tag Size
    builder.relocate(world_info, bytes(rebuilt))


def background_sublevels(layout: LevelLayout) -> list[str]:
    """The background arena's always-loaded scenery sublevels."""
    return [s.package_name for s in layout.streaming if s.always_loaded and
            not any(word in s.package_name.lower() for word in FIELD_SUBLEVEL_WORDS)]


def field_sublevels(layout: LevelLayout) -> list[str]:
    return [s.package_name for s in layout.streaming if s.always_loaded and
            any(word in s.package_name.lower() for word in FIELD_SUBLEVEL_WORDS)]


def build_field_package(field_pkg, background_layout: LevelLayout) -> bytes:
    """Plain image of the field arena without its scenery, loading the background."""
    arena = _Arena(field_pkg)
    layout = analyze_level(field_pkg)
    builder = PackageBuilder(field_pkg)
    for slot in layout.slots:
        if slot.verdict == 'background':
            builder.null(slot.export_index, slot.offset)
    wanted = field_sublevels(layout) + [BACKGROUND_PACKAGE] + background_sublevels(background_layout)
    _set_streaming_levels(builder, arena, layout, wanted)
    return builder.build()


def build_background_package(background_pkg) -> bytes:
    """Decrypted image of a sublevel with only the background arena's scenery."""
    layout = analyze_level(background_pkg)
    builder = PackageBuilder(background_pkg)
    for slot in layout.slots:
        if slot.verdict == 'field':
            builder.null(slot.export_index, slot.offset)
    # Its own Kismet would run a second copy of the match logic.
    for offset, target in layout.game_sequences:
        if target:
            builder.null(layout.level_export, offset)
    return builder.build()


def _new_identity(path: Path) -> None:
    """A new package GUID, so the network package map never confuses the
    background sublevel with the arena it came from."""
    data = bytearray(path.read_bytes())
    guid_offset = _guid_offset(data)
    data[guid_offset:guid_offset + 16] = uuid.uuid4().bytes
    path.write_bytes(data)


def _guid_offset(data) -> int:
    length = struct.unpack_from('<i', data, 12)[0]
    folder_bytes = length if length >= 0 else -length * 2
    return 16 + folder_bytes + 12 * 4


def _stock_header_layout(stock: Path, rebuilt: Path, provider) -> None:
    """Give the rebuilt package the header bookkeeping every stock arena has.

    Stock arenas count the AES padding of the encrypted header inside
    garbage_size and keep last_block_size equal to the physical gap (between
    the encrypted header and the first chunk) mod 16. Match Map and the
    loader rely on all three of:
      total_header_size == first chunk offset
      total_header_size - garbage_size - name_offset == chunk table end
      last_block_size == gap % 16
    The re-encrypt helper keeps the stock garbage_size and rewrites
    last_block_size, so both are recomputed from the rebuilt layout.
    """
    _, _, _, entry_size = _chunk_table(stock, provider)
    data = bytearray(rebuilt.read_bytes())
    handle = io.BytesIO(bytes(data))
    summary = editor.parse_file_summary(handle)
    meta = editor.parse_file_compression_metadata(handle)
    key = editor.find_key_for_encrypted_upk(rebuilt, provider)
    head_end = summary.name_offset + ((meta.compressed_chunks_offset + 4 + 15) & ~15)
    head = editor.DecryptionProvider.decrypt_ecb(key, bytes(data[summary.name_offset:head_end]))
    chunk_count = struct.unpack_from('<i', head, meta.compressed_chunks_offset)[0]
    table_end = meta.compressed_chunks_offset + 4 + chunk_count * entry_size
    encrypted_length = (table_end + 15) & ~15
    gap = summary.total_header_size - summary.name_offset - encrypted_length
    if gap < 0:
        raise ValueError('The rebuilt package header has an unexpected size.')
    with rebuilt.open('rb') as stream:
        offsets = editor._find_file_compression_metadata_offsets(stream)
    editor.patch_i32_le(data, offsets['garbage_size_offset'], gap + encrypted_length - table_end)
    editor.patch_i32_le(data, offsets['last_block_size_offset'], gap % 16)
    rebuilt.write_bytes(data)

    summary, meta, chunks, entry_size = _chunk_table(rebuilt, provider)
    encrypted = summary.total_header_size - meta.garbage_size - summary.name_offset
    physical_gap = chunks[0].compressed_offset - summary.name_offset - ((encrypted + 15) & ~15)
    if (summary.total_header_size != chunks[0].compressed_offset
            or encrypted != meta.compressed_chunks_offset + 4 + len(chunks) * entry_size
            or meta.last_block_size != physical_gap % 16):
        raise ValueError('The rebuilt package header does not match the stock layout.')


def _chunk_table(path: Path, provider):
    summary, meta, encrypted_header, key = editor.find_valid_key(path, provider)
    plain = editor.DecryptionProvider.decrypt_ecb(key, encrypted_header)
    chunks, entry_size = editor.parse_rl_compressed_chunks(
        plain, meta.compressed_chunks_offset, package_size=path.stat().st_size,
        expected_uncompressed_offset=summary.depends_offset, return_entry_size=True)
    return summary, meta, chunks, entry_size


def build(field_path: Path, background_path: Path, keys: Path, work: Path,
          field_out: Path, background_out: Path) -> dict:
    """Build both packages from stock arena files. Returns a summary for logs."""
    keys_dir = keys.parent if keys.is_file() else keys
    keys_file = keys if keys.is_file() else keys / 'keys.txt'
    provider = editor.DecryptionProvider(str(keys_file))
    _, field_pkg, _, _, field_encrypted = editor.resolve_input_package(field_path, work / 'field', keys_dir)
    _, background_pkg, _, _, bg_encrypted = editor.resolve_input_package(background_path, work / 'background', keys_dir)
    if not (field_encrypted and bg_encrypted):
        raise ValueError('Map Merge needs the stock arena files. Verify the game files and try again.')

    background_layout = analyze_level(background_pkg)
    field_plain = build_field_package(field_pkg, background_layout)
    background_plain = build_background_package(background_pkg)

    field_out.parent.mkdir(parents=True, exist_ok=True)
    editor.build_reencrypted_package(field_path, field_plain, provider, field_out)
    _stock_header_layout(field_path, field_out, provider)
    # Rocket League looks up a package's AES key by file name and decrypts any
    # name it does not know with DEFAULT_KEY; it decrypts every package header,
    # so the background must be encrypted (a plain package crashes the loader).
    background_out.parent.mkdir(parents=True, exist_ok=True)
    editor.build_reencrypted_package(background_path, background_plain, provider, background_out,
                                     override_key=editor.DEFAULT_KEY)
    _new_identity(background_out)
    _stock_header_layout(background_path, background_out, provider)

    # Read both back the way the next steps will.
    _, check_field, _, _, encrypted = editor.resolve_input_package(field_out, work / 'check-field', keys_dir)
    if not encrypted:
        raise ValueError('The merged field package did not re-encrypt.')
    check_layout = analyze_level(check_field)
    names = [s.package_name for s in check_layout.streaming if s.always_loaded]
    if BACKGROUND_PACKAGE not in names:
        raise ValueError('The merged field package does not load the background.')
    if editor.find_valid_key(background_out, provider)[3] != editor.DEFAULT_KEY:
        raise ValueError('The background package is not encrypted with the default key.')
    _, check_background, _, _, encrypted = editor.resolve_input_package(
        background_out, work / 'check-background', keys_dir)
    if not encrypted:
        raise ValueError('The background package did not encrypt.')
    analyze_level(check_background)
    return {
        'fieldRemoved': sum(1 for s in analyze_level(field_pkg).slots if s.verdict == 'background'),
        'backgroundRemoved': sum(1 for s in background_layout.slots if s.verdict == 'field'),
        'sublevels': names,
    }


def report(pkg) -> str:
    """Readable summary of how an arena would be split."""
    layout = analyze_level(pkg)
    lines = []
    for verdict in ('field', 'background', 'shared'):
        chosen = [s.label for s in layout.slots if s.verdict == verdict]
        lines.append(f'{verdict.upper()} ({len(chosen)})')
        lines.extend('  ' + label for label in sorted(chosen))
    lines.append('STREAMING: ' + ', '.join(s.package_name for s in layout.streaming))
    lines.append(f'GAME SEQUENCES: {len(layout.game_sequences)}')
    return '\n'.join(lines)


def _main():
    import argparse
    import json
    import tempfile
    parser = argparse.ArgumentParser(description='Map Merge developer tool (reads stock files only).')
    parser.add_argument('--keys', type=Path, required=True)
    sub = parser.add_subparsers(dest='command', required=True)
    show = sub.add_parser('report', help='Show how an arena would be split.')
    show.add_argument('package', type=Path)
    make = sub.add_parser('build', help='Build the two merged packages into a folder.')
    make.add_argument('--field', type=Path, required=True)
    make.add_argument('--background', type=Path, required=True)
    make.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    keys_dir = args.keys.parent if args.keys.is_file() else args.keys
    with tempfile.TemporaryDirectory(prefix='rs-map-merge-') as folder:
        if args.command == 'report':
            _, pkg, _, _, _ = editor.resolve_input_package(args.package, Path(folder), keys_dir)
            print(report(pkg))
        else:
            summary = build(args.field, args.background, args.keys, Path(folder),
                            args.out / args.field.name, args.out / (BACKGROUND_PACKAGE + '.upk'))
            print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    _main()

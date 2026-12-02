"""Render the CC0 Syrian hamster GLB into transparent idle frames with Blender.

Usage:
  blender.exe -b --python tools/render_hamster.py

Input : assets/hamster.glb
Output: skeleton-widgets/assets/pet3d/idle_00.png ... idle_07.png
        skeleton-widgets/assets/pet3d/preview_front.png / preview_back.png
"""
import math
import os

import bpy
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GLB = os.environ.get("DUN_GLB", os.path.join(ROOT, "assets", "hamster.glb"))
OUT = os.environ.get("DUN_OUT", os.path.join(ROOT, "skeleton-widgets", "assets", "pet3d"))
os.makedirs(OUT, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=GLB)
print("imported", flush=True)

meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
if not meshes:
    raise RuntimeError("no mesh imported")
print("meshes:", [o.name for o in meshes], flush=True)

# Parent all imported meshes to one rig (do NOT join; join crashes on this asset).
rig = bpy.data.objects.new("rig", None)
bpy.context.collection.objects.link(rig)
for o in meshes:
    o.parent = rig
    o.matrix_parent_inverse = rig.matrix_world.inverted()


def world_bounds(objs):
    pts = []
    for o in objs:
        for corner in o.bound_box:
            pts.append(o.matrix_world @ Vector(corner))
    xs = [p.x for p in pts]
    ys = [p.y for p in pts]
    zs = [p.z for p in pts]
    return (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))


minx, maxx, miny, maxy, minz, maxz = world_bounds(meshes)
height = maxz - minz
scale = 2.2 / height
rig.scale = (scale, scale, scale)
rig.location = (-(minx + maxx) * 0.5 * scale,
                -(miny + maxy) * 0.5 * scale,
                -minz * scale)
print("bounds", minx, maxx, miny, maxy, minz, maxz, "scale", scale, flush=True)

target = bpy.data.objects.new("target", None)
bpy.context.collection.objects.link(target)
target.location = (0.0, 0.0, 1.05)

cam_data = bpy.data.cameras.new("camera")
cam_data.lens = 50
cam = bpy.data.objects.new("camera", cam_data)
bpy.context.collection.objects.link(cam)
cam.location = (2.6, -5.0, 1.6)
trk = cam.constraints.new(type="TRACK_TO")
trk.target = target
trk.track_axis = "TRACK_NEGATIVE_Z"
trk.up_axis = "UP_Y"
bpy.context.scene.camera = cam


def area(name, loc, energy, size, color):
    data = bpy.data.lights.new(name, type="AREA")
    data.energy = energy
    data.shape = "DISK"
    data.size = size
    data.color = color
    light = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(light)
    light.location = loc
    c = light.constraints.new(type="TRACK_TO")
    c.target = target
    c.track_axis = "TRACK_NEGATIVE_Z"
    c.up_axis = "UP_Y"
    return light


area("key", (3.0, -4.0, 5.0), 500.0, 4.0, (1.0, 0.90, 0.78))
area("fill", (-4.0, -2.0, 2.5), 220.0, 5.0, (0.72, 0.83, 1.0))
area("rim", (0.5, 4.0, 4.0), 450.0, 4.0, (1.0, 0.94, 0.82))

world = bpy.data.worlds.new("world")
bpy.context.scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.12, 0.11, 0.10, 1.0)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.35

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 32
scene.cycles.use_denoising = True
scene.render.resolution_x = 512
scene.render.resolution_y = 512
scene.render.resolution_percentage = 100
scene.render.film_transparent = True
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.render.image_settings.color_depth = "8"
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "None"
print("setup done", flush=True)

preview_cams = [
    ("preview_yneg", (0.0, -5.5, 1.6)),
    ("preview_xneg", (-5.0, -2.0, 1.6)),
    ("preview_xpos", (5.0, -2.0, 1.6)),
    ("preview_low", (2.6, -5.0, 0.9)),
]
for name, loc in preview_cams:
    cam.location = loc
    rig.rotation_euler[2] = 0.0
    scene.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("wrote", scene.render.filepath, flush=True)
cam.location = (2.6, -5.0, 1.6)

rig.rotation_euler[2] = 0.0
for i in range(8):
    t = 2.0 * math.pi * i / 8.0
    rig.rotation_euler[2] = 0.06 * math.sin(t)
    rig.rotation_euler[0] = 0.015 * math.sin(t * 2.0)
    scene.render.filepath = os.path.join(OUT, "idle_%02d.png" % i)
    bpy.ops.render.render(write_still=True)
    print("wrote", scene.render.filepath, flush=True)

print("done", OUT, flush=True)

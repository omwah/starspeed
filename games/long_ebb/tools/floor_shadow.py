"""The shadow a figure throws on the floor, rendered by itself: black, as dark as its alpha says, with soft edges.

    shadow = FloorShadow(floor)
    shadow.render(<file.png>)       # the figure as it is posed, in the scene's own camera and light

A figure's own picture is rendered without the floor, as it always was; the sheets lay it over this one. The picture is
as large as the sprite, half the size the figures are rendered at."""
import bpy

SAMPLES = 64


class FloorShadow:
    def __init__(self, floor):
        self.floor = floor

    def render(self, path):
        s = bpy.context.scene
        images, layer = s.render.image_settings, s.view_layers[0]
        kept = {k: getattr(images, k) for k in ("media_type", "file_format", "color_mode", "color_depth")}
        was = s.render.resolution_percentage, s.cycles.samples, s.render.filepath, self.floor.visible_camera
        hidden = [o for o in s.objects if o is not self.floor and o.type != "LIGHT" and o.visible_camera]
        for o in hidden:
            o.visible_camera = False
        self.floor.visible_camera = self.floor.is_shadow_catcher = True
        s.render.resolution_percentage, s.cycles.samples, s.render.filepath = 50, SAMPLES, path
        s.cycles.use_denoising = layer.cycles.use_denoising = True
        images.media_type, images.file_format, images.color_mode, images.color_depth = "IMAGE", "PNG", "RGBA", "8"
        bpy.ops.render.render(write_still=True)
        for o in hidden:
            o.visible_camera = True
        self.floor.is_shadow_catcher = False
        s.render.resolution_percentage, s.cycles.samples, s.render.filepath, self.floor.visible_camera = was
        for k, v in kept.items():
            setattr(images, k, v)

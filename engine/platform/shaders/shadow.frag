#version 450
// A shadow map holds depth alone: nothing is written. With CUTOUT defined, what the mesh's picture
// covers too little of throws no shadow.

#ifdef CUTOUT
layout(location = 0) in vec2 uv;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform cut {
    float alpha; // the base colour's
    float cutoff;
};
#endif

void main() {
#ifdef CUTOUT
    if (texture(picture, uv).a * alpha < cutoff)
        discard;
#endif
}

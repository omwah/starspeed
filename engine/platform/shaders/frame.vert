#version 450
// One triangle over the whole target (its corners at -1,-1, 3,-1 and -1,3 of clip space): each of
// the target's pixels is drawn once, by the fragment shader drawn with it.

void main() {
    const vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}

#version 450
// SPDX-License-Identifier: Apache-2.0
layout(location = 0) out vec3 color;
void main() {
    vec2 p = vec2(gl_VertexIndex == 1, gl_VertexIndex == 2);
    gl_Position = vec4(2.0 * p - 1.0, 0.0, 1.0);
    color = vec3(1.0 - p.x - p.y, p);
}

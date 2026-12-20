#version 450
// SPDX-License-Identifier: Apache-2.0
layout(location = 0) in vec3 color;
layout(location = 0) out vec4 pixel;
void main() {
    pixel = vec4(color, 1.0);
}

/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <string.h>

/* The worker imports the native buffer as a regular 2D texture. Keep line
 * numbers and byte offsets intact for the shader compiler's diagnostics. */
static int shader_identifier(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_';
}

static void external_shader(char *src)
{
    static const char sampler[] = "samplerExternalOES";
    static const char ext[] = "GL_OES_EGL_image_external";
    for (char *p = src; *p; ) {
        if (p[0] == '/' && p[1] == '/') {
            p += strcspn(p, "\n");
        } else if (p[0] == '/' && p[1] == '*') {
            char *end = strstr(p + 2, "*/");
            if (!end) break;
            p = end + 2;
        } else if (*p == '#') {
            size_t n = strcspn(p, "\n");
            const char *directive = p + 1 + strspn(p + 1, " \t");
            if (!strncmp(directive, "extension", 9)) {
                const char *name = directive + 9 + strspn(directive + 9, " \t");
                if (!strncmp(name, ext, sizeof(ext)-1) &&
                    !shader_identifier(name[sizeof(ext)-1])) memset(p, ' ', n);
            }
            p += n;
        } else if (shader_identifier(*p)) {
            char *start = p;
            while (shader_identifier(*p)) ++p;
            if (p - start == sizeof(sampler)-1 && !memcmp(start, sampler, sizeof(sampler)-1)) {
                memset(start, ' ', sizeof(sampler)-1);
                memcpy(start, "sampler2D", 9);
            }
        } else ++p;
    }
}

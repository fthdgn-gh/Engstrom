/* glbench: what a draw costs through vitaGL, for comparing with the
 * SDL_gpu-over-vkvita path (docs/port/vita.md, "Performance").
 *
 * Draws the shape of a race frame: many small draws (60 triangles from one
 * vertex and index buffer), each with its own uniforms (26 vectors for the
 * vertex shader, 28 for the fragment one, the size of Engstrom's) and its own
 * two textures out of 300. Several cases, each for 120 frames after 30 to
 * settle, and appends to ux0:data/glbench/results.txt the CPU time a frame
 * spends issuing its draws, per draw, and the whole frame's time. */

#include <psp2/kernel/processmgr.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>

#define FOLDER "ux0:data/glbench/"
#define TEXTURES 300
#define VERTEX_VECTORS 26
#define FRAGMENT_VECTORS 28
#define GRID 6  /* GRID x (GRID - 1) quads: 60 triangles */

static FILE *results;

static void note(const char *text) {
    fputs(text, results);
    fflush(results);
}

static const char *vertexSource =
    "void main(float3 aPos, float2 aTex, uniform float4 vu[26],\n"
    "          float2 out vTex : TEXCOORD0, float4 out vCol : COLOR0, float4 out gl_Position : POSITION) {\n"
    "    float4x4 m = float4x4(vu[0], vu[1], vu[2], vu[3]);\n"
    "    gl_Position = mul(m, float4(aPos, 1.0));\n"
    "    float4 acc = float4(0.0, 0.0, 0.0, 0.0);\n"
    "    for (int i = 4; i < 26; i++) acc += vu[i];\n"
    "    vCol = acc * 0.001;\n"
    "    vTex = aTex;\n"
    "}\n";

static const char *fragmentSource =
    "float4 main(float2 vTex : TEXCOORD0, float4 vCol : COLOR0, uniform sampler2D tex0, uniform sampler2D tex1,\n"
    "            uniform float4 fu[28]) {\n"
    "    float4 acc = float4(0.0, 0.0, 0.0, 0.0);\n"
    "    for (int i = 0; i < 28; i++) acc += fu[i];\n"
    "    return tex2D(tex0, vTex) * tex2D(tex1, vTex * 2.0) + vCol + acc * 0.001;\n"
    "}\n";

/* The same shaders in GLSL, for a vitaGL built to translate GLSL. */
static const char *vertexGlsl =
    "attribute vec3 aPos;\n"
    "attribute vec2 aTex;\n"
    "uniform vec4 vu[26];\n"
    "varying vec2 vTex;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    gl_Position = vec4(dot(vu[0], vec4(aPos, 1.0)), dot(vu[1], vec4(aPos, 1.0)),\n"
    "                       dot(vu[2], vec4(aPos, 1.0)), dot(vu[3], vec4(aPos, 1.0)));\n"
    "    vec4 acc = vec4(0.0);\n"
    "    for (int i = 4; i < 26; i++) acc += vu[i];\n"
    "    vCol = acc * 0.001;\n"
    "    vTex = aTex;\n"
    "}\n";

static const char *fragmentGlsl =
    "precision mediump float;\n"
    "uniform sampler2D tex0;\n"
    "uniform sampler2D tex1;\n"
    "uniform vec4 fu[28];\n"
    "varying vec2 vTex;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    vec4 acc = vec4(0.0);\n"
    "    for (int i = 0; i < 28; i++) acc += fu[i];\n"
    "    gl_FragColor = texture2D(tex0, vTex) * texture2D(tex1, vTex * 2.0) + vCol + acc * 0.001;\n"
    "}\n";

static int compileFailed;

static GLuint compile(GLenum kind, const char *source) {
    GLuint shader = glCreateShader(kind);
    GLint length = (GLint)strlen(source);
    glShaderSource(shader, 1, &source, &length);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    char log[1024] = "";
    GLsizei logLength = 0;
    glGetShaderInfoLog(shader, sizeof log, &logLength, log);
    if (!ok || strstr(log, "error")) compileFailed = 1;
    char text[1200];
    snprintf(text, sizeof text, "%s shader: %s%s%s\n", kind == GL_VERTEX_SHADER || kind == GL_CG_VERTEX_SHADER_EXT ? "vertex" : "fragment",
             ok ? "compiled" : "FAILED", logLength ? ", log:\n" : "", log);
    note(text);
    return shader;
}

typedef struct {
    const char *name;
    int draws;
    int uniformsEachDraw; /* 0: set once a frame */
    int texturesEachDraw; /* 0: the same two all frame */
} Case;

int main(void) {
    sceIoMkdir("ux0:data/glbench", 0777);
    results = fopen(FOLDER "results.txt", "a");
    if (!results) return 1;
    note("glbench start\n");

    vglInitExtended(0, 960, 544, 8 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);

    /* Cg needs the _EXT kinds: the plain ones are GLSL to vitaGL (compiled at
       link time, "compiled" till then). */
    GLuint vs = compile(GL_CG_VERTEX_SHADER_EXT, vertexSource), fs = compile(GL_CG_FRAGMENT_SHADER_EXT, fragmentSource);
    if (compileFailed) {
        note("Cg failed, trying GLSL\n");
        compileFailed = 0;
        vs = compile(GL_VERTEX_SHADER, vertexGlsl);
        fs = compile(GL_FRAGMENT_SHADER, fragmentGlsl);
        if (compileFailed) {
            note("GLSL failed too; stopping\n");
            fclose(results);
            sceKernelExitProcess(0);
        }
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glBindAttribLocation(program, 0, "aPos");
    glBindAttribLocation(program, 1, "aTex");
    note("linking\n");
    glLinkProgram(program);
    note("linked\n");
    glUseProgram(program);
    GLint vuAt = glGetUniformLocation(program, "vu");
    GLint fuAt = glGetUniformLocation(program, "fu");
    glUniform1i(glGetUniformLocation(program, "tex0"), 0);
    glUniform1i(glGetUniformLocation(program, "tex1"), 1);
    {
        char text[120];
        snprintf(text, sizeof text, "uniforms at %d, %d\n", (int)vuAt, (int)fuAt);
        note(text);
    }

    /* The mesh: a GRID x GRID grid of vertices, 60 triangles, small. */
    float vertices[GRID * GRID * 5];
    for (int y = 0; y < GRID; y++)
        for (int x = 0; x < GRID; x++) {
            float *v = &vertices[(y * GRID + x) * 5];
            v[0] = x * 0.012f;
            v[1] = y * 0.015f;
            v[2] = 0.5f;
            v[3] = x / (float)(GRID - 1);
            v[4] = y / (float)(GRID - 1);
        }
    unsigned short indices[(GRID - 1) * (GRID - 2) * 6];
    int n = 0;
    for (int y = 0; y < GRID - 2; y++)
        for (int x = 0; x < GRID - 1; x++) {
            unsigned short a = (unsigned short)(y * GRID + x), b = a + 1, c = a + GRID, d = c + 1;
            indices[n++] = a, indices[n++] = b, indices[n++] = c;
            indices[n++] = b, indices[n++] = d, indices[n++] = c;
        }
    GLuint buffers[2];
    glGenBuffers(2, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof vertices, vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof indices, indices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, (void *)12);

    /* The textures: 64 x 64, each its own colour. */
    static GLuint textures[TEXTURES];
    glGenTextures(TEXTURES, textures);
    static unsigned char pixels[64 * 64 * 4];
    for (int t = 0; t < TEXTURES; t++) {
        for (int i = 0; i < 64 * 64; i++) {
            pixels[i * 4 + 0] = (unsigned char)(t * 37 + (i & 63));
            pixels[i * 4 + 1] = (unsigned char)(t * 91 + (i >> 6));
            pixels[i * 4 + 2] = (unsigned char)(t * 13);
            pixels[i * 4 + 3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D, textures[t]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    glEnable(GL_DEPTH_TEST);

    static const Case cases[] = {
        {"2000 draws, own uniforms and textures", 2000, 1, 1},
        {"2000 draws, own uniforms, same textures", 2000, 1, 0},
        {"2000 draws, own textures, uniforms once", 2000, 0, 1},
        {"2000 draws, nothing changed", 2000, 0, 0},
        {"500 draws, own uniforms and textures", 500, 1, 1},
    };
    float vu[VERTEX_VECTORS * 4], fu[FRAGMENT_VECTORS * 4];
    for (int i = 0; i < VERTEX_VECTORS * 4; i++) vu[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    for (int i = 0; i < FRAGMENT_VECTORS * 4; i++) fu[i] = 0.0f;

    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        const Case *c = &cases[k];
        uint64_t issue = 0, whole = 0;
        int counted = 0;
        uint64_t frameStart = sceKernelGetProcessTimeWide();
        for (int frame = 0; frame < 150; frame++) {
            glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            uint64_t t0 = sceKernelGetProcessTimeWide();
            for (int d = 0; d < c->draws; d++) {
                if (c->uniformsEachDraw || d == 0) {
                    /* The model matrix's rows: a scale of 1, moved across the screen. */
                    vu[0] = 1.0f, vu[3] = -0.95f + (d % 50) * 0.038f;
                    vu[5] = 1.0f, vu[7] = -0.95f + (d / 50 % 40) * 0.047f;
                    vu[10] = 1.0f, vu[15] = 1.0f;
                    vu[16] = (float)d;
                    fu[0] = (float)(d & 7);
                    glUniform4fv(vuAt, VERTEX_VECTORS, vu);
                    glUniform4fv(fuAt, FRAGMENT_VECTORS, fu);
                }
                if (c->texturesEachDraw || d == 0) {
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, textures[(d * 7 + 3) % TEXTURES]);
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, textures[d % TEXTURES]);
                }
                glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_SHORT, (void *)0);
            }
            uint64_t t1 = sceKernelGetProcessTimeWide();
            vglSwapBuffers(GL_FALSE);
            uint64_t t2 = sceKernelGetProcessTimeWide();
            if (frame >= 30) {
                issue += t1 - t0;
                whole += t2 - frameStart;
                counted++;
            }
            frameStart = t2;
        }
        char text[240];
        snprintf(text, sizeof text, "%s: issuing %.1f ms a frame (%.2f us a draw), frame %.1f ms (%.1f fps)\n",
                 c->name, issue / 1000.0 / counted, (double)issue / counted / c->draws, whole / 1000.0 / counted,
                 1e6 * counted / (double)whole);
        note(text);
    }
    note("done\n");
    fclose(results);
    sceKernelExitProcess(0);
    return 0;
}

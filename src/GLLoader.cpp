#include "EasyHammer/GLLoader.h"

#include <SDL2/SDL.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

// ---------------------------------------------------------------------------
// Direct OpenGL pointers
// ---------------------------------------------------------------------------
void (*glClearColor)(float, float, float, float) = nullptr;
void (*glClear)(unsigned int) = nullptr;
void (*glViewport)(int, int, int, int) = nullptr;
void (*glDepthFunc)(unsigned int) = nullptr;
void (*glFrontFace)(unsigned int) = nullptr;
void (*glCullFace)(unsigned int) = nullptr;
void (*glBlendFunc)(unsigned int, unsigned int) = nullptr;

void (*glGenFramebuffers)(int, unsigned int*) = nullptr;
void (*glDeleteFramebuffers)(int, const unsigned int*) = nullptr;
void (*glBindFramebuffer)(unsigned int, unsigned int) = nullptr;
void (*glFramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int) = nullptr;
void (*glFramebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int) = nullptr;
unsigned int (*glCheckFramebufferStatus)(unsigned int) = nullptr;
void (*glPixelStorei)(unsigned int, int) = nullptr;
void (*glReadBuffer)(unsigned int) = nullptr;
void (*glReadPixels)(int, int, int, int, unsigned int, unsigned int, void*) = nullptr;
void (*glFinish)(void) = nullptr;

void (*glGenTextures)(int, unsigned int*) = nullptr;
void (*glDeleteTextures)(int, const unsigned int*) = nullptr;
void (*glTexImage2D)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*) = nullptr;
void (*glTexParameteri)(unsigned int, unsigned int, int) = nullptr;

void (*glGenRenderbuffers)(int, unsigned int*) = nullptr;
void (*glDeleteRenderbuffers)(int, const unsigned int*) = nullptr;
void (*glBindRenderbuffer)(unsigned int, unsigned int) = nullptr;
void (*glRenderbufferStorage)(unsigned int, unsigned int, int, int) = nullptr;

void (*glGenVertexArrays)(int, unsigned int*) = nullptr;
void (*glBindVertexArray)(unsigned int) = nullptr;
void (*glGenBuffers)(int, unsigned int*) = nullptr;
void (*glBindBuffer)(unsigned int, unsigned int) = nullptr;
void (*glBufferData)(unsigned int, int, const void*, unsigned int) = nullptr;
void (*glEnableVertexAttribArray)(unsigned int) = nullptr;
void (*glVertexAttribPointer)(unsigned int, int, unsigned int, unsigned int, int, const void*) = nullptr;
void (*glDrawElements)(unsigned int, int, unsigned int, const void*) = nullptr;
void (*glDrawArrays)(unsigned int, int, int) = nullptr;

const unsigned char* (*glGetString)(unsigned int) = nullptr;
unsigned int (*glGetError)(void) = nullptr;
void (*glGetIntegerv)(unsigned int, int*) = nullptr;

// ---------------------------------------------------------------------------
// Internal raw pointers for emulated entry points and shader management
// ---------------------------------------------------------------------------
static void (*p_glEnable)(unsigned int) = nullptr;
static void (*p_glDisable)(unsigned int) = nullptr;
static void (*p_glBindTexture)(unsigned int, unsigned int) = nullptr;
static void (*p_glUseProgram)(unsigned int) = nullptr;
static void (*p_glLineWidth)(float) = nullptr;
static void (*p_glPointSize)(float) = nullptr;

static unsigned int (*p_glCreateShader)(unsigned int) = nullptr;
static void (*p_glShaderSource)(unsigned int, int, const char* const*, const int*) = nullptr;
static void (*p_glCompileShader)(unsigned int) = nullptr;
static void (*p_glGetShaderiv)(unsigned int, unsigned int, int*) = nullptr;
static void (*p_glGetShaderInfoLog)(unsigned int, int, int*, char*) = nullptr;
static unsigned int (*p_glCreateProgram)(void) = nullptr;
static void (*p_glAttachShader)(unsigned int, unsigned int) = nullptr;
static void (*p_glBindAttribLocation)(unsigned int, unsigned int, const char*) = nullptr;
static void (*p_glLinkProgram)(unsigned int) = nullptr;
static void (*p_glGetProgramiv)(unsigned int, unsigned int, int*) = nullptr;
static void (*p_glGetProgramInfoLog)(unsigned int, int, int*, char*) = nullptr;
static void (*p_glDeleteShader)(unsigned int) = nullptr;
static int (*p_glGetUniformLocation)(unsigned int, const char*) = nullptr;
static void (*p_glUniformMatrix4fv)(int, int, unsigned char, const float*) = nullptr;
static void (*p_glUniform1i)(int, int) = nullptr;

static void* LoadProc(const char* name) {
    void* p = SDL_GL_GetProcAddress(name);
    if (!p) {
        fprintf(stderr, "GLLoader: failed to load %s\n", name);
    }
    return p;
}

// ---------------------------------------------------------------------------
// Immediate-mode emulation: CPU vertex queue + matrix stacks + GLSL pipeline
// ---------------------------------------------------------------------------
namespace {

struct IVertex {
    float x, y, z;
    float r, g, b, a;
    float u, v;
};

enum MatrixMode { MM_MODELVIEW = 0, MM_PROJECTION = 1, MM_TEXTURE = 2 };

std::vector<IVertex> g_verts;
std::vector<IVertex> g_drawVerts;
unsigned int g_prim = 0;
bool g_inBegin = false;
IVertex g_cur = {0, 0, 0, 1, 1, 1, 1, 0, 0};

glm::mat4 g_matrices[3] = { glm::mat4(1.f), glm::mat4(1.f), glm::mat4(1.f) };
std::vector<glm::mat4> g_matrixStack[3];
MatrixMode g_matrixMode = MM_MODELVIEW;

bool g_tex2D = false;
unsigned int g_boundTex = 0;

unsigned int g_prog = 0;
unsigned int g_vao = 0;
unsigned int g_vbo = 0;
int g_locMVP = -1;
int g_locUseTex = -1;
int g_locTex = -1;
bool g_pipelineReady = false;

const char* kVertexShader =
    "#version 150\n"
    "in vec3 aPos;\n"
    "in vec4 aColor;\n"
    "in vec2 aUV;\n"
    "uniform mat4 uMVP;\n"
    "out vec4 vColor;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "    gl_Position = uMVP * vec4(aPos, 1.0);\n"
    "    vColor = aColor;\n"
    "    vUV = aUV;\n"
    "}\n";

const char* kFragmentShader =
    "#version 150\n"
    "in vec4 vColor;\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uUseTex;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec4 c = vColor;\n"
    "    if (uUseTex != 0) {\n"
    "        c *= texture(uTex, vUV);\n"
    "    }\n"
    "    fragColor = c;\n"
    "}\n";

unsigned int CompileShader(unsigned int type, const char* src) {
    if (!p_glCreateShader) return 0;
    unsigned int sh = p_glCreateShader(type);
    p_glShaderSource(sh, 1, &src, nullptr);
    p_glCompileShader(sh);
    int ok = 0;
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        p_glGetShaderInfoLog(sh, (int)sizeof(log) - 1, nullptr, log);
        fprintf(stderr, "GLSL compile error: %s\n", log);
    }
    return sh;
}

bool BuildPipeline() {
    if (!p_glCreateShader || !p_glCreateProgram || !glGenVertexArrays ||
        !glGenBuffers || !glBindVertexArray || !glBindBuffer || !glBufferData) {
        return false;
    }

    unsigned int vs = CompileShader(GL_VERTEX_SHADER, kVertexShader);
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
    g_prog = p_glCreateProgram();
    p_glAttachShader(g_prog, vs);
    p_glAttachShader(g_prog, fs);
    p_glBindAttribLocation(g_prog, 0, "aPos");
    p_glBindAttribLocation(g_prog, 1, "aColor");
    p_glBindAttribLocation(g_prog, 2, "aUV");
    p_glLinkProgram(g_prog);
    int ok = 0;
    p_glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        p_glGetProgramInfoLog(g_prog, (int)sizeof(log) - 1, nullptr, log);
        fprintf(stderr, "GLSL link error: %s\n", log);
    }
    if (p_glDeleteShader) {
        p_glDeleteShader(vs);
        p_glDeleteShader(fs);
    }
    g_locMVP = p_glGetUniformLocation(g_prog, "uMVP");
    g_locUseTex = p_glGetUniformLocation(g_prog, "uUseTex");
    g_locTex = p_glGetUniformLocation(g_prog, "uTex");

    glGenVertexArrays(1, &g_vao);
    glBindVertexArray(g_vao);
    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (int)sizeof(IVertex),
                          reinterpret_cast<const void*>(offsetof(IVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, (int)sizeof(IVertex),
                          reinterpret_cast<const void*>(offsetof(IVertex, r)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (int)sizeof(IVertex),
                          reinterpret_cast<const void*>(offsetof(IVertex, u)));
    glBindVertexArray(0);
    g_pipelineReady = true;
    return true;
}

void Flush() {
    if (!g_inBegin) return;
    g_inBegin = false;
    if (g_verts.empty()) return;
    if (!g_pipelineReady) { g_verts.clear(); return; }

    // Convert quads/polygons into triangles, fan for strips where needed.
    g_drawVerts.clear();
    unsigned int drawMode = GL_TRIANGLES;
    switch (g_prim) {
        case GL_QUADS: {
            size_t n = g_verts.size() / 4;
            g_drawVerts.reserve(n * 6);
            for (size_t q = 0; q < n; ++q) {
                const IVertex* v = &g_verts[q * 4];
                g_drawVerts.push_back(v[0]);
                g_drawVerts.push_back(v[1]);
                g_drawVerts.push_back(v[2]);
                g_drawVerts.push_back(v[0]);
                g_drawVerts.push_back(v[2]);
                g_drawVerts.push_back(v[3]);
            }
            drawMode = GL_TRIANGLES;
            break;
        }
        case GL_POLYGON: {
            size_t n = g_verts.size();
            if (n < 3) { g_verts.clear(); return; }
            g_drawVerts.reserve((n - 2) * 3);
            for (size_t i = 1; i + 1 < n; ++i) {
                g_drawVerts.push_back(g_verts[0]);
                g_drawVerts.push_back(g_verts[i]);
                g_drawVerts.push_back(g_verts[i + 1]);
            }
            drawMode = GL_TRIANGLES;
            break;
        }
        case GL_QUAD_STRIP: {
            size_t n = g_verts.size();
            g_drawVerts.reserve(n * 3);
            for (size_t i = 0; i + 3 < n; i += 2) {
                const IVertex* v = &g_verts[i];
                g_drawVerts.push_back(v[0]);
                g_drawVerts.push_back(v[1]);
                g_drawVerts.push_back(v[3]);
                g_drawVerts.push_back(v[1]);
                g_drawVerts.push_back(v[2]);
                g_drawVerts.push_back(v[3]);
            }
            drawMode = GL_TRIANGLES;
            break;
        }
        default: {
            g_drawVerts = g_verts;
            drawMode = g_prim;
            break;
        }
    }
    g_verts.clear();
    if (g_drawVerts.empty()) return;

    glUseProgram(0);  // no-op wrapper; real program bound below
    p_glUseProgram(g_prog);
    glm::mat4 mvp = g_matrices[MM_PROJECTION] * g_matrices[MM_MODELVIEW];
    if (g_locMVP >= 0) p_glUniformMatrix4fv(g_locMVP, 1, GL_FALSE, glm::value_ptr(mvp));
    bool useTex = g_tex2D && g_boundTex != 0;
    if (g_locUseTex >= 0) p_glUniform1i(g_locUseTex, useTex ? 1 : 0);
    if (g_locTex >= 0) p_glUniform1i(g_locTex, 0);
    p_glBindTexture(GL_TEXTURE_2D, useTex ? g_boundTex : 0);

    glBindVertexArray(g_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, (int)(g_drawVerts.size() * sizeof(IVertex)),
                 g_drawVerts.data(), GL_STREAM_DRAW);
    glDrawArrays(drawMode, 0, (int)g_drawVerts.size());
    glBindVertexArray(0);
    p_glUseProgram(0);
}

}  // namespace

// ---------------------------------------------------------------------------
// Emulated fixed-function API definitions
// ---------------------------------------------------------------------------
void glEnable(unsigned int cap) {
    if (cap == GL_TEXTURE_2D) { g_tex2D = true; return; }
    if (p_glEnable) p_glEnable(cap);
}

void glDisable(unsigned int cap) {
    if (cap == GL_TEXTURE_2D) { g_tex2D = false; return; }
    if (p_glDisable) p_glDisable(cap);
}

void glBindTexture(unsigned int target, unsigned int tex) {
    g_boundTex = tex;
    if (p_glBindTexture) p_glBindTexture(target, tex);
}

void glUseProgram(unsigned int prog) {
    // Scene rendering always uses the emulation shader during Flush();
    // external requests to reset the program are ignored.
    (void)prog;
}

void glLineWidth(float width) {
    if (p_glLineWidth) p_glLineWidth(width > 1.f ? 1.f : width);
}

void glPointSize(float size) {
    if (p_glPointSize) p_glPointSize(size);
}

void glMatrixMode(unsigned int mode) {
    if (mode == GL_PROJECTION) g_matrixMode = MM_PROJECTION;
    else if (mode == GL_TEXTURE) g_matrixMode = MM_TEXTURE;
    else g_matrixMode = MM_MODELVIEW;
}

void glPushMatrix(void) {
    g_matrixStack[g_matrixMode].push_back(g_matrices[g_matrixMode]);
}

void glPopMatrix(void) {
    auto& st = g_matrixStack[g_matrixMode];
    if (!st.empty()) {
        g_matrices[g_matrixMode] = st.back();
        st.pop_back();
    }
}

void glLoadIdentity(void) {
    g_matrices[g_matrixMode] = glm::mat4(1.f);
}

void glLoadMatrixf(const float* m) {
    if (m) g_matrices[g_matrixMode] = glm::make_mat4(m);
}

void glOrtho(double left, double right, double bottom, double top, double nearVal, double farVal) {
    g_matrices[g_matrixMode] *= glm::ortho(static_cast<float>(left), static_cast<float>(right),
                                           static_cast<float>(bottom), static_cast<float>(top),
                                           static_cast<float>(nearVal), static_cast<float>(farVal));
}

void glBegin(unsigned int mode) {
    g_prim = mode;
    g_verts.clear();
    g_inBegin = true;
}

void glEnd(void) {
    Flush();
}

void glVertex2f(float x, float y) {
    IVertex v = g_cur;
    v.x = x; v.y = y; v.z = 0.f;
    if (g_inBegin) g_verts.push_back(v);
}

void glVertex3f(float x, float y, float z) {
    IVertex v = g_cur;
    v.x = x; v.y = y; v.z = z;
    if (g_inBegin) g_verts.push_back(v);
}

void glVertex3fv(const float* p) {
    if (p) glVertex3f(p[0], p[1], p[2]);
}

void glTexCoord2f(float u, float v) {
    g_cur.u = u;
    g_cur.v = v;
}

void glColor3f(float r, float g, float b) {
    g_cur.r = r; g_cur.g = g; g_cur.b = b; g_cur.a = 1.f;
}

void glColor4f(float r, float g, float b, float a) {
    g_cur.r = r; g_cur.g = g; g_cur.b = b; g_cur.a = a;
}

void glColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    g_cur.r = r / 255.f; g_cur.g = g / 255.f; g_cur.b = b / 255.f; g_cur.a = a / 255.f;
}

void glTexEnvi(unsigned int target, unsigned int pname, int param) {
    (void)target; (void)pname; (void)param;
}

// ---------------------------------------------------------------------------
// Initialization
// ---------------------------------------------------------------------------
bool InitGL() {
#define LOAD(fn) fn = decltype(fn)(LoadProc(#fn))
    LOAD(glClearColor);
    LOAD(glClear);
    LOAD(glViewport);
    LOAD(glDepthFunc);
    LOAD(glFrontFace);
    LOAD(glCullFace);
    LOAD(glBlendFunc);

    LOAD(glGenFramebuffers);
    LOAD(glDeleteFramebuffers);
    LOAD(glBindFramebuffer);
    LOAD(glFramebufferTexture2D);
    LOAD(glFramebufferRenderbuffer);
    LOAD(glCheckFramebufferStatus);
    LOAD(glPixelStorei);
    LOAD(glReadBuffer);
    LOAD(glReadPixels);
    LOAD(glFinish);

    LOAD(glGenTextures);
    LOAD(glDeleteTextures);
    LOAD(glTexImage2D);
    LOAD(glTexParameteri);

    LOAD(glGenRenderbuffers);
    LOAD(glDeleteRenderbuffers);
    LOAD(glBindRenderbuffer);
    LOAD(glRenderbufferStorage);

    LOAD(glGenVertexArrays);
    LOAD(glBindVertexArray);
    LOAD(glGenBuffers);
    LOAD(glBindBuffer);
    LOAD(glBufferData);
    LOAD(glEnableVertexAttribArray);
    LOAD(glVertexAttribPointer);
    LOAD(glDrawElements);
    LOAD(glDrawArrays);

    LOAD(glGetString);
    LOAD(glGetError);
    LOAD(glGetIntegerv);

#define LOADP(fn, real) fn = decltype(fn)(LoadProc(real))
    LOADP(p_glEnable, "glEnable");
    LOADP(p_glDisable, "glDisable");
    LOADP(p_glBindTexture, "glBindTexture");
    LOADP(p_glUseProgram, "glUseProgram");
    LOADP(p_glLineWidth, "glLineWidth");
    LOADP(p_glPointSize, "glPointSize");

    LOADP(p_glCreateShader, "glCreateShader");
    LOADP(p_glShaderSource, "glShaderSource");
    LOADP(p_glCompileShader, "glCompileShader");
    LOADP(p_glGetShaderiv, "glGetShaderiv");
    LOADP(p_glGetShaderInfoLog, "glGetShaderInfoLog");
    LOADP(p_glCreateProgram, "glCreateProgram");
    LOADP(p_glAttachShader, "glAttachShader");
    LOADP(p_glBindAttribLocation, "glBindAttribLocation");
    LOADP(p_glLinkProgram, "glLinkProgram");
    LOADP(p_glGetProgramiv, "glGetProgramiv");
    LOADP(p_glGetProgramInfoLog, "glGetProgramInfoLog");
    LOADP(p_glDeleteShader, "glDeleteShader");
    LOADP(p_glGetUniformLocation, "glGetUniformLocation");
    LOADP(p_glUniformMatrix4fv, "glUniformMatrix4fv");
    LOADP(p_glUniform1i, "glUniform1i");
#undef LOADP
#undef LOAD

    if (glGetString) {
        const unsigned char* version = glGetString(GL_VERSION);
        if (version) fprintf(stderr, "OpenGL: %s\n", version);
    }

    if (!BuildPipeline()) {
        fprintf(stderr, "GL: failed to initialize immediate-mode shader pipeline\n");
    }
    return glClearColor != nullptr && glClear != nullptr;
}

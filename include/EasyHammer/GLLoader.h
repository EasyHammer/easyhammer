#pragma once

// Minimal OpenGL loader + immediate-mode compatibility layer.
//
// The editor code is written in classic immediate-mode style (glBegin/glVertex/
// glColor/glMatrixMode/...).  Modern OpenGL 3.2+ core contexts on some drivers
// (e.g. Mesa/Wine) no longer implement those entry points.  To stay portable we
// emulate the small fixed-function subset we use on the CPU and flush it
// through a tiny GLSL shader + VAO/VBO.  Everything else is loaded directly.

#ifdef __cplusplus
extern "C" {
#endif

// OpenGL constants (GL/gl.h equivalents)
#define GL_COLOR_BUFFER_BIT       0x00004000
#define GL_DEPTH_BUFFER_BIT       0x00000100
#define GL_DEPTH_TEST             0x0B71
#define GL_LINES                  0x0001
#define GL_LINE_LOOP              0x0002
#define GL_LINE_STRIP             0x0003
#define GL_TRIANGLES              0x0004
#define GL_POINTS                 0x0000
#define GL_POLYGON                0x0009
#define GL_FRAMEBUFFER            0x8D40
#define GL_PROJECTION             0x1708
#define GL_MODELVIEW              0x1700
#define GL_TEXTURE                0x1702
#define GL_COLOR_ATTACHMENT0      0x8CE0
#define GL_TEXTURE_2D             0x0DE1
#define GL_RGBA8                  0x8058
#define GL_RGBA                   0x1908
#define GL_UNSIGNED_BYTE          0x1401
#define GL_LINEAR                 0x2601
#define GL_TEXTURE_MIN_FILTER     0x2801
#define GL_TEXTURE_MAG_FILTER     0x2800
#define GL_RENDERBUFFER           0x8D41
#define GL_DEPTH_COMPONENT24      0x81A6
#define GL_DEPTH24_STENCIL8       0x88F0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_FRAMEBUFFER_COMPLETE   0x8CD5
#define GL_SCISSOR_TEST           0x0C11
#define GL_PACK_ALIGNMENT         0x0D05
#define GL_NO_ERROR               0
#define GL_VERSION                0x1F02
#define GL_ARRAY_BUFFER           0x8892
#define GL_ELEMENT_ARRAY_BUFFER   0x8893
#define GL_STATIC_DRAW            0x88E4
#define GL_STREAM_DRAW            0x88E0
#define GL_DYNAMIC_DRAW           0x88E8
#define GL_QUADS                  0x0007
#define GL_QUAD_STRIP             0x0008
#define GL_TEXTURE_WRAP_S         0x2802
#define GL_TEXTURE_WRAP_T         0x2803
#define GL_REPEAT                 0x2901
#define GL_CLAMP                  0x2900
#define GL_TEXTURE_ENV            0x2300
#define GL_TEXTURE_ENV_MODE       0x2200
#define GL_MODULATE               0x2100
#define GL_BLEND                  0x0BE2
#define GL_SRC_ALPHA              0x0302
#define GL_ONE_MINUS_SRC_ALPHA    0x0303
#define GL_LEQUAL                 0x0203
#define GL_UNSIGNED_SHORT         0x1403
#define GL_FLOAT                  0x1406
#define GL_FALSE                  0
#define GL_TRUE                   1
#define GL_CULL_FACE              0x0B44
#define GL_DEPTH_WRITEMASK        0x0B72
#define GL_VERTEX_SHADER          0x8B31
#define GL_FRAGMENT_SHADER        0x8B30
#define GL_COMPILE_STATUS         0x8B81
#define GL_LINK_STATUS            0x8B82
#define GL_INFO_LOG_LENGTH        0x8B84

typedef unsigned int GLuint;
typedef unsigned int GLenum;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef unsigned char GLubyte;
typedef float GLfloat;
typedef char GLchar;

// ---------------------------------------------------------------------------
// Directly loaded OpenGL function pointers
// ---------------------------------------------------------------------------
extern void (*glClearColor)(float, float, float, float);
extern void (*glClear)(unsigned int);
extern void (*glViewport)(int, int, int, int);
extern void (*glDepthFunc)(unsigned int);
extern void (*glFrontFace)(unsigned int);
extern void (*glCullFace)(unsigned int);
extern void (*glBlendFunc)(unsigned int, unsigned int);

// Framebuffer / texture / renderbuffer
extern void (*glGenFramebuffers)(int, unsigned int*);
extern void (*glDeleteFramebuffers)(int, const unsigned int*);
extern void (*glBindFramebuffer)(unsigned int, unsigned int);
extern void (*glFramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int);
extern void (*glFramebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int);
extern unsigned int (*glCheckFramebufferStatus)(unsigned int);
extern void (*glPixelStorei)(unsigned int, int);
extern void (*glReadBuffer)(unsigned int);
extern void (*glReadPixels)(int, int, int, int, unsigned int, unsigned int, void*);
extern void (*glFinish)(void);

extern void (*glGenTextures)(int, unsigned int*);
extern void (*glDeleteTextures)(int, const unsigned int*);
extern void (*glTexImage2D)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
extern void (*glTexParameteri)(unsigned int, unsigned int, int);

extern void (*glGenRenderbuffers)(int, unsigned int*);
extern void (*glDeleteRenderbuffers)(int, const unsigned int*);
extern void (*glBindRenderbuffer)(unsigned int, unsigned int);
extern void (*glRenderbufferStorage)(unsigned int, unsigned int, int, int);

// Vertex arrays / buffers
extern void (*glGenVertexArrays)(int, unsigned int*);
extern void (*glBindVertexArray)(unsigned int);
extern void (*glGenBuffers)(int, unsigned int*);
extern void (*glBindBuffer)(unsigned int, unsigned int);
extern void (*glBufferData)(unsigned int, int, const void*, unsigned int);
extern void (*glEnableVertexAttribArray)(unsigned int);
extern void (*glVertexAttribPointer)(unsigned int, int, unsigned int, unsigned int, int, const void*);
extern void (*glDrawElements)(unsigned int, int, unsigned int, const void*);
extern void (*glDrawArrays)(unsigned int, int, int);

// Queries
extern const unsigned char* (*glGetString)(unsigned int);
extern unsigned int (*glGetError)(void);
extern void (*glGetIntegerv)(unsigned int, int*);

// ---------------------------------------------------------------------------
// Emulated fixed-function API (implemented in GLLoader.cpp via GLSL shader)
// ---------------------------------------------------------------------------
void glEnable(unsigned int cap);
void glDisable(unsigned int cap);
void glBindTexture(unsigned int target, unsigned int tex);
void glUseProgram(unsigned int prog);
void glLineWidth(float width);
void glPointSize(float size);

void glMatrixMode(unsigned int mode);
void glPushMatrix(void);
void glPopMatrix(void);
void glLoadIdentity(void);
void glLoadMatrixf(const float* m);
void glOrtho(double left, double right, double bottom, double top, double nearVal, double farVal);

void glBegin(unsigned int mode);
void glEnd(void);
void glVertex2f(float x, float y);
void glVertex3f(float x, float y, float z);
void glVertex3fv(const float* v);
void glTexCoord2f(float u, float v);
void glColor3f(float r, float g, float b);
void glColor4f(float r, float g, float b, float a);
void glColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
void glTexEnvi(unsigned int target, unsigned int pname, int param);

// Load all GL function pointers and build the immediate-mode shader pipeline.
// Call after SDL_GL_MakeCurrent.
bool InitGL();

#ifdef __cplusplus
}
#endif

#pragma once

// Minimal OpenGL function loader using SDL_GL_GetProcAddress.
// Replaces glad for the small subset of GL functions EasyHammer uses.
// All pointers are resolved at InitGL() time.

#ifdef __cplusplus
extern "C" {
#endif

// OpenGL constants (GL/gl.h equivalents)
#define GL_COLOR_BUFFER_BIT       0x00004000
#define GL_DEPTH_BUFFER_BIT       0x00000100
#define GL_DEPTH_TEST             0x0B71
#define GL_LINES                  0x0001
#define GL_FRAMEBUFFER            0x8D40
#define GL_PROJECTION             0x1708
#define GL_MODELVIEW              0x1700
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
#define GL_VERSION                0x1F02
#define GL_ARRAY_BUFFER           0x8892
#define GL_ELEMENT_ARRAY_BUFFER   0x8893
#define GL_STATIC_DRAW            0x88E4
#define GL_TRIANGLES              0x0004
#define GL_LINE_LOOP              0x0002
#define GL_LINE_STRIP             0x0003
#define GL_POINTS                 0x0000
#define GL_UNSIGNED_SHORT         0x1403
#define GL_FALSE                  0
#define GL_TRUE                   1
#define GL_FLOAT                  0x1406

typedef unsigned int GLuint;
typedef unsigned int GLenum;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef unsigned char GLubyte;
typedef float GLfloat;

typedef void (*GL_GL_PROC)();

// Core / immediate-mode functions
extern void (*glClearColor)(float, float, float, float);
extern void (*glClear)(unsigned int);
extern void (*glEnable)(unsigned int);
extern void (*glDisable)(unsigned int);
extern void (*glViewport)(int, int, int, int);
extern void (*glMatrixMode)(unsigned int);
extern void (*glPushMatrix)(void);
extern void (*glPopMatrix)(void);
extern void (*glLoadIdentity)(void);
extern void (*glOrtho)(double, double, double, double, double, double);
extern void (*glLineWidth)(float);
extern void (*glPointSize)(float);
extern void (*glDepthFunc)(unsigned int);
extern void (*glFrontFace)(unsigned int);
extern void (*glCullFace)(unsigned int);

// Framebuffer / texture / renderbuffer
extern void (*glGenFramebuffers)(int, unsigned int*);
extern void (*glDeleteFramebuffers)(int, const unsigned int*);
extern void (*glBindFramebuffer)(unsigned int, unsigned int);
extern void (*glFramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int);
extern void (*glFramebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int);
extern unsigned int (*glCheckFramebufferStatus)(unsigned int);

extern void (*glGenTextures)(int, unsigned int*);
extern void (*glDeleteTextures)(int, const unsigned int*);
extern void (*glBindTexture)(unsigned int, unsigned int);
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

// Immediate mode (compatibility profile)
extern void (*glBegin)(unsigned int);
extern void (*glEnd)(void);
extern void (*glVertex2f)(float, float);
extern void (*glVertex3f)(float, float, float);
extern void (*glVertex3fv)(const float*);
extern void (*glColor3f)(float, float, float);
extern void (*glColor4f)(float, float, float, float);
extern void (*glColor4ub)(unsigned char, unsigned char, unsigned char, unsigned char);

// Queries
extern const unsigned char* (*glGetString)(unsigned int);

// Load all GL function pointers via SDL_GL_GetProcAddress.
// Call after SDL_GL_MakeCurrent.
bool InitGL();

#ifdef __cplusplus
}
#endif

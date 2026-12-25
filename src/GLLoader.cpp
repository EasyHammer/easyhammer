#include "EasyHammer/GLLoader.h"

#include <SDL2/SDL.h>

#include <cstdio>

// ----- Function pointer definitions -----
void (*glClearColor)(float, float, float, float) = nullptr;
void (*glClear)(unsigned int) = nullptr;
void (*glEnable)(unsigned int) = nullptr;
void (*glDisable)(unsigned int) = nullptr;
void (*glViewport)(int, int, int, int) = nullptr;
void (*glMatrixMode)(unsigned int) = nullptr;
void (*glPushMatrix)(void) = nullptr;
void (*glPopMatrix)(void) = nullptr;
void (*glLoadIdentity)(void) = nullptr;
void (*glOrtho)(double, double, double, double, double, double) = nullptr;
void (*glLineWidth)(float) = nullptr;
void (*glPointSize)(float) = nullptr;
void (*glDepthFunc)(unsigned int) = nullptr;
void (*glFrontFace)(unsigned int) = nullptr;
void (*glCullFace)(unsigned int) = nullptr;

void (*glGenFramebuffers)(int, unsigned int*) = nullptr;
void (*glDeleteFramebuffers)(int, const unsigned int*) = nullptr;
void (*glBindFramebuffer)(unsigned int, unsigned int) = nullptr;
void (*glFramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int) = nullptr;
void (*glFramebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int) = nullptr;
unsigned int (*glCheckFramebufferStatus)(unsigned int) = nullptr;

void (*glGenTextures)(int, unsigned int*) = nullptr;
void (*glDeleteTextures)(int, const unsigned int*) = nullptr;
void (*glBindTexture)(unsigned int, unsigned int) = nullptr;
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

void (*glBegin)(unsigned int) = nullptr;
void (*glEnd)(void) = nullptr;
void (*glVertex2f)(float, float) = nullptr;
void (*glVertex3f)(float, float, float) = nullptr;
void (*glVertex3fv)(const float*) = nullptr;
void (*glColor3f)(float, float, float) = nullptr;
void (*glColor4f)(float, float, float, float) = nullptr;
void (*glColor4ub)(unsigned char, unsigned char, unsigned char, unsigned char) = nullptr;

const unsigned char* (*glGetString)(unsigned int) = nullptr;

static void* LoadProc(const char* name) {
    void* p = SDL_GL_GetProcAddress(name);
    if (!p) {
        fprintf(stderr, "GLLoader: failed to load %s\n", name);
    }
    return p;
}

bool InitGL() {
#define LOAD(fn) fn = decltype(fn)(LoadProc(#fn))
    LOAD(glClearColor);
    LOAD(glClear);
    LOAD(glEnable);
    LOAD(glDisable);
    LOAD(glViewport);
    LOAD(glMatrixMode);
    LOAD(glPushMatrix);
    LOAD(glPopMatrix);
    LOAD(glLoadIdentity);
    LOAD(glOrtho);
    LOAD(glLineWidth);
    LOAD(glPointSize);
    LOAD(glDepthFunc);
    LOAD(glFrontFace);
    LOAD(glCullFace);

    LOAD(glGenFramebuffers);
    LOAD(glDeleteFramebuffers);
    LOAD(glBindFramebuffer);
    LOAD(glFramebufferTexture2D);
    LOAD(glFramebufferRenderbuffer);
    LOAD(glCheckFramebufferStatus);

    LOAD(glGenTextures);
    LOAD(glDeleteTextures);
    LOAD(glBindTexture);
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

    LOAD(glBegin);
    LOAD(glEnd);
    LOAD(glVertex2f);
    LOAD(glVertex3f);
    LOAD(glVertex3fv);
    LOAD(glColor3f);
    LOAD(glColor4f);
    LOAD(glColor4ub);

    LOAD(glGetString);
#undef LOAD

    const unsigned char* version = glGetString ? glGetString(0x1F02 /* GL_VERSION */) : nullptr;
    if (version) {
        fprintf(stderr, "OpenGL: %s\n", version);
    }
    return glClearColor != nullptr && glClear != nullptr;
}

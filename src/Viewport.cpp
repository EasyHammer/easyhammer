#include "EasyHammer/Viewport.h"

#include <SDL2/SDL.h>
#include <imgui.h>

#include "EasyHammer/GLLoader.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

// Hammer dark charcoal #1E1E1E
static const ImVec4 kBgColor{0.118f, 0.118f, 0.118f, 1.0f};
// 2D grid lines (minor / major every 4 cells)
static const glm::vec3 kGridMinor{0.19f, 0.19f, 0.20f};
static const glm::vec3 kGridMajor{0.31f, 0.31f, 0.33f};
static const glm::vec3 kAxisX{1.f, 0.25f, 0.25f};
static const glm::vec3 kAxisY{0.3f, 0.9f, 0.35f};
static const glm::vec3 kAxisZ{0.35f, 0.55f, 1.f};

Viewport::Viewport(Type type, const char* name)
    : type_(type), name_(name) {}

Viewport::~Viewport() {
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (fboTex_) glDeleteTextures(1, &fboTex_);
    if (fboDepth_) glDeleteRenderbuffers(1, &fboDepth_);
}

void Viewport::RebuildFBO(int w, int h) {
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    if (w == lastSize_.width && h == lastSize_.height) return;

    lastSize_.width = w;
    lastSize_.height = h;

    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (fboTex_) glDeleteTextures(1, &fboTex_);
    if (fboDepth_) glDeleteRenderbuffers(1, &fboDepth_);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);

    glGenTextures(1, &fboTex_);
    glBindTexture(GL_TEXTURE_2D, fboTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, 0x2802 /*GL_TEXTURE_WRAP_S*/, 0x2901 /*GL_REPEAT*/);
    glTexParameteri(GL_TEXTURE_2D, 0x2803 /*GL_TEXTURE_WRAP_T*/, 0x2901 /*GL_REPEAT*/);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex_, 0);

    glGenRenderbuffers(1, &fboDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, fboDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fboDepth_);

    // Unbind the color texture so rendering into this FBO never samples it
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Viewport::PanByPixels(float dx, float dy) {
    if (type_ == Type::Perspective3D) return;
    float h = (contentSize_.y > 1.f) ? contentSize_.y : 512.f;
    float wpp = orthoSize / h;  // world units per pixel
    // Right = +X (Top/Side) or +Y (Front); up = +Y (Top) or +Z (Front/Side).
    pan.x -= dx * wpp;
    pan.y += dy * wpp;
}

void Viewport::ZoomBy(float wheel) {
    if (type_ == Type::Perspective3D) {
        fov = std::clamp(fov - wheel * 4.f, 15.f, 100.f);
        return;
    }
    orthoSize = std::clamp(orthoSize * std::pow(0.88f, wheel), 32.f, 8192.f);
}

void Viewport::ZoomAt(const glm::vec2& localMouse, float wheel) {
    if (type_ == Type::Perspective3D) { ZoomBy(wheel); return; }
    float cx = pan.x, cy = pan.y;
    float h = std::max(1.f, contentSize_.y);
    float newSize = std::clamp(orthoSize * std::pow(0.88f, wheel), 32.f, 8192.f);
    float oldWpp = orthoSize / h;
    float newWpp = newSize / h;
    float dx = localMouse.x - contentSize_.x * 0.5f;
    float dy = contentSize_.y * 0.5f - localMouse.y;
    float wx = cx + dx * oldWpp;
    float wy = cy + dy * oldWpp;
    orthoSize = newSize;
    pan.x = wx - dx * newWpp;
    pan.y = wy - dy * newWpp;
}

bool Viewport::RenderToPixels(int width, int height,
                              const std::function<void(Viewport&)>& sceneDraw,
                              std::vector<unsigned char>& rgba) {
    width = std::max(1, std::min(width, 4096));
    height = std::max(1, std::min(height, 4096));
    const ImVec2 savedContent = contentSize_;
    contentSize_ = ImVec2((float)width, (float)height);
    RebuildFBO(width, height);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    if (type_ == Type::Perspective3D) {
        glDisable(GL_BLEND);
        glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);
        Setup3DMatrices();
        DrawGrid3D();
        DrawAxes();
    } else {
        glDisable(GL_BLEND);
        glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        Setup2DMatrices();
        DrawGrid2D();
        DrawAxes();
    }
    if (sceneDraw) sceneDraw(*this);
    glFinish();

    std::vector<unsigned char> raw((size_t)width * (size_t)height * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    rgba.resize(raw.size());
    const size_t rowBytes = (size_t)width * 4;
    for (int y = 0; y < height; ++y) {
        std::memcpy(rgba.data() + (size_t)y * rowBytes,
                    raw.data() + (size_t)(height - 1 - y) * rowBytes,
                    rowBytes);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    contentSize_ = savedContent;
    const ImGuiIO& io = ImGui::GetIO();
    glViewport(0, 0, (int)std::max(1.f, io.DisplaySize.x), (int)std::max(1.f, io.DisplaySize.y));
    return glGetError() == GL_NO_ERROR;
}

void Viewport::HandleInput() {
    if (!hovered_) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;

    glm::vec2 local(io.MousePos.x - screenPos_.x, io.MousePos.y - screenPos_.y);

    if (type_ != Type::Perspective3D) {
        if (io.MouseWheel != 0.f) ZoomAt(local, io.MouseWheel);
        if (io.MouseDown[2] && (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f)) {
            PanByPixels(io.MouseDelta.x, io.MouseDelta.y);
        }
    } else {
        if (io.MouseWheel != 0.f) {
            glm::vec3 fwd = target - eye;
            if (glm::length(fwd) > 1e-4f) fwd = glm::normalize(fwd);
            eye += fwd * (io.MouseWheel * 64.f);
            target += fwd * (io.MouseWheel * 64.f);
        }
        if (io.MouseDown[1] && (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f)) {
            // Screen-right should turn the view to the right (toward -Y from +X).
            yaw -= io.MouseDelta.x * 0.15f;
            pitch = std::clamp(pitch - io.MouseDelta.y * 0.15f, -89.f, 89.f);
        }
        float speed = 512.f * io.DeltaTime * (io.KeyShift ? 2.5f : 1.f);
        glm::vec3 forward(
            cosf(glm::radians(yaw)) * cosf(glm::radians(pitch)),
            sinf(glm::radians(yaw)) * cosf(glm::radians(pitch)),
            sinf(glm::radians(pitch)));
        forward = glm::normalize(forward);
        glm::vec3 right = glm::cross(forward, glm::vec3(0.f, 0.f, 1.f));
        if (glm::length(right) > 1e-4f) right = glm::normalize(right);
        glm::vec3 move(0.f);
        // Keep keyboard flight deliberate; hovering a viewport must not move the camera.
        if (io.MouseDown[1]) {
            if (ImGui::IsKeyDown(ImGuiKey_W)) move += forward;
            if (ImGui::IsKeyDown(ImGuiKey_S)) move -= forward;
            if (ImGui::IsKeyDown(ImGuiKey_D)) move += right;
            if (ImGui::IsKeyDown(ImGuiKey_A)) move -= right;
            if (ImGui::IsKeyDown(ImGuiKey_E)) move += glm::vec3(0.f, 0.f, 1.f);
            if (ImGui::IsKeyDown(ImGuiKey_Q)) move -= glm::vec3(0.f, 0.f, 1.f);
        }
        if (glm::length(move) > 1e-4f) eye += glm::normalize(move) * speed;
        target = eye + forward * 256.f;
    }
}

glm::vec2 Viewport::ProjectLocal(const glm::vec3& world) const {
    glm::vec4 clip = proj * view * glm::vec4(world, 1.f);
    if (clip.w == 0.f) return glm::vec2(-1e6f, -1e6f);
    glm::vec3 ndc = glm::vec3(clip) / clip.w;
    float w = (contentSize_.x > 0.f) ? contentSize_.x : 1.f;
    float h = (contentSize_.y > 0.f) ? contentSize_.y : 1.f;
    return glm::vec2((ndc.x * 0.5f + 0.5f) * w, (1.f - (ndc.y * 0.5f + 0.5f)) * h);
}

void Viewport::Setup3DMatrices() {
    float w = (contentSize_.x > 1.f) ? contentSize_.x : 1.f;
    float h = (contentSize_.y > 1.f) ? contentSize_.y : 1.f;
    proj = glm::perspective(glm::radians(fov), w / h, 0.5f, 16384.f);
    view = glm::lookAt(eye, target, up);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(glm::value_ptr(proj));
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(glm::value_ptr(view));
}

void Viewport::Setup2DMatrices() {
    // Keep each 2D view centred on its own in-plane pan position.  (The camera
    // eye is derived fresh each frame so the four viewports never share pan
    // state through their eye vectors.)
    if (type_ == Type::TopXY) {
        eye = glm::vec3(pan.x, pan.y, 512.f);
        target = glm::vec3(pan.x, pan.y, 0.f);
        up = glm::vec3(0.f, 1.f, 0.f);
    } else if (type_ == Type::FrontYZ) {
        eye = glm::vec3(512.f, pan.x, pan.y);
        target = glm::vec3(0.f, pan.x, pan.y);
        up = glm::vec3(0.f, 0.f, 1.f);
    } else {  // SideXZ: look along +Y from -Y so +X is right and +Z is up
        eye = glm::vec3(pan.x, -512.f, pan.y);
        target = glm::vec3(pan.x, 0.f, pan.y);
        up = glm::vec3(0.f, 0.f, 1.f);
    }

    float w = (contentSize_.x > 1.f) ? contentSize_.x : 1.f;
    float h = (contentSize_.y > 1.f) ? contentSize_.y : 1.f;
    float halfH = orthoSize * 0.5f;
    float halfW = halfH * (w / h);

    proj = glm::ortho(-halfW, halfW, -halfH, halfH, -100000.f, 100000.f);
    view = glm::lookAt(eye, target, up);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(glm::value_ptr(proj));
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(glm::value_ptr(view));
}

void Viewport::DrawGrid3D() {
    if (!showGrid) return;
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    const float step = 64.f;
    const float half = 2048.f;
    glBegin(GL_LINES);
    for (float i = -half; i <= half; i += step) {
        bool major = (std::fmod(std::abs(i / step), 4.f) < 0.5f);
        if (major) glColor3f(kGridMajor.x, kGridMajor.y, kGridMajor.z);
        else glColor3f(kGridMinor.x, kGridMinor.y, kGridMinor.z);
        glVertex3f(i, -half, 0.f); glVertex3f(i, half, 0.f);
        glVertex3f(-half, i, 0.f); glVertex3f(half, i, 0.f);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::DrawGrid2D() {
    if (!showGrid) return;
    float aspect = (contentSize_.y > 1.f) ? contentSize_.x / contentSize_.y : 1.f;
    float halfH = orthoSize * 0.5f;
    float halfW = halfH * aspect;

    float cx = pan.x, cy = pan.y;

    float step = (gridSize > 0.f) ? gridSize : 16.f;
    while (orthoSize / step > 96.f) step *= 2.f;

    float x0 = std::floor((cx - halfW) / step) * step;
    float x1 = std::ceil((cx + halfW) / step) * step;
    float y0 = std::floor((cy - halfH) / step) * step;
    float y1 = std::ceil((cy + halfH) / step) * step;

    // Minor lines
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    glColor3f(kGridMinor.x, kGridMinor.y, kGridMinor.z);
    glBegin(GL_LINES);
    int ix0 = static_cast<int>(std::lround(x0 / step));
    int ix1 = static_cast<int>(std::lround(x1 / step));
    int iy0 = static_cast<int>(std::lround(y0 / step));
    int iy1 = static_cast<int>(std::lround(y1 / step));
    for (int i = ix0; i <= ix1; ++i) {
        if (i % 4 == 0) continue;  // drawn as major below
        float a = i * step;
        if (type_ == Type::TopXY) {
            glVertex3f(a, y0, 0.f); glVertex3f(a, y1, 0.f);
        } else if (type_ == Type::FrontYZ) {
            glVertex3f(0.f, a, y0); glVertex3f(0.f, a, y1);
        } else {
            glVertex3f(a, 0.f, y0); glVertex3f(a, 0.f, y1);
        }
    }
    for (int j = iy0; j <= iy1; ++j) {
        if (j % 4 == 0) continue;
        float b = j * step;
        if (type_ == Type::TopXY) {
            glVertex3f(x0, b, 0.f); glVertex3f(x1, b, 0.f);
        } else if (type_ == Type::FrontYZ) {
            glVertex3f(0.f, x0, b); glVertex3f(0.f, x1, b);
        } else {
            glVertex3f(x0, 0.f, b); glVertex3f(x1, 0.f, b);
        }
    }
    glEnd();

    // Major lines (every 4 cells)
    glColor3f(kGridMajor.x, kGridMajor.y, kGridMajor.z);
    glBegin(GL_LINES);
    for (int i = ix0; i <= ix1; ++i) {
        if (i % 4 != 0) continue;
        float a = i * step;
        if (type_ == Type::TopXY) {
            glVertex3f(a, y0, 0.f); glVertex3f(a, y1, 0.f);
        } else if (type_ == Type::FrontYZ) {
            glVertex3f(0.f, a, y0); glVertex3f(0.f, a, y1);
        } else {
            glVertex3f(a, 0.f, y0); glVertex3f(a, 0.f, y1);
        }
    }
    for (int j = iy0; j <= iy1; ++j) {
        if (j % 4 != 0) continue;
        float b = j * step;
        if (type_ == Type::TopXY) {
            glVertex3f(x0, b, 0.f); glVertex3f(x1, b, 0.f);
        } else if (type_ == Type::FrontYZ) {
            glVertex3f(0.f, x0, b); glVertex3f(0.f, x1, b);
        } else {
            glVertex3f(x0, 0.f, b); glVertex3f(x1, 0.f, b);
        }
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::DrawAxes() {
    if (!showAxes) return;
    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.f);
    glBegin(GL_LINES);
    if (type_ == Type::Perspective3D) {
        glColor3f(kAxisX.x, kAxisX.y, kAxisX.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(64.f, 0.f, 0.f);
        glColor3f(kAxisY.x, kAxisY.y, kAxisY.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 64.f, 0.f);
        glColor3f(kAxisZ.x, kAxisZ.y, kAxisZ.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 0.f, 64.f);
    } else if (type_ == Type::TopXY) {
        glColor3f(kAxisX.x, kAxisX.y, kAxisX.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(64.f, 0.f, 0.f);
        glColor3f(kAxisY.x, kAxisY.y, kAxisY.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 64.f, 0.f);
    } else if (type_ == Type::FrontYZ) {
        glColor3f(kAxisY.x, kAxisY.y, kAxisY.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 64.f, 0.f);
        glColor3f(kAxisZ.x, kAxisZ.y, kAxisZ.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 0.f, 64.f);
    } else {
        glColor3f(kAxisX.x, kAxisX.y, kAxisX.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(64.f, 0.f, 0.f);
        glColor3f(kAxisZ.x, kAxisZ.y, kAxisZ.z);
        glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 0.f, 64.f);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::DrawPerspective3D() {
    glDisable(GL_BLEND);
    glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    Setup3DMatrices();
    DrawGrid3D();
    DrawAxes();
}

void Viewport::Draw2DOrtho() {
    glDisable(GL_BLEND);
    glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    Setup2DMatrices();
    DrawGrid2D();
    DrawAxes();
}

void Viewport::RenderUI(const std::function<void(Viewport&)>& sceneDraw,
                        const std::function<void(Viewport&)>& overlayDraw) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.f, 4.f));  // 4px padding
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);             // 1px border
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);               // 0px rounding
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.f);

    ImVec4 col = ImVec4(0.118f, 0.118f, 0.118f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, col);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, col);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.3f, 0.3f, 0.3f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.2f, 0.2f, 0.2f, 1.0f));

    bool visible = ImGui::Begin(name_, nullptr,
                 ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse);
    if (!visible) {
        hovered_ = false;
        ImGui::End();
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(10);
        return;
    }

    ImVec2 avail = ImGui::GetContentRegionAvail();
    int w = (int)avail.x;
    int h = (int)avail.y;
    screenPos_ = ImGui::GetCursorScreenPos();
    contentSize_ = avail;
    hovered_ = false;

    // Reserve room for the small controls row under the image.
    float controlsH = (type_ == Type::Perspective3D) ? 24.f : 20.f;
    int imgH = std::max(1, h - (int)controlsH);
    contentSize_ = ImVec2((float)w, (float)imgH);

    RebuildFBO(std::max(1, w), imgH);

    if (w > 2 && imgH > 2) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glViewport(0, 0, w, imgH);

        if (type_ == Type::Perspective3D) {
            DrawPerspective3D();
        } else {
            Draw2DOrtho();
        }

        if (sceneDraw) sceneDraw(*this);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, (int)ImGui::GetIO().DisplaySize.x, (int)ImGui::GetIO().DisplaySize.y);
    }

    // Show the FBO texture inside the viewport window (flipped vertically for ImGui)
    // An interactive item keeps viewport clicks from starting an ImGui window move.
    ImGui::InvisibleButton("##scene", ImVec2((float)std::max(1, w), (float)imgH));
    hovered_ = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)fboTex_, screenPos_,
        ImVec2(screenPos_.x + w, screenPos_.y + imgH), ImVec2(0, 1), ImVec2(1, 0));
    contentSize_ = ImVec2((float)w, (float)imgH);
    if (overlayDraw) overlayDraw(*this);
    HandleInput();

    // Controls row
    if (type_ == Type::Perspective3D) {
        const char* modes[3] = {"Textured", "Shaded", "Wireframe"};
        int cur = (int)drawMode_;
        ImGui::SetNextItemWidth(110.f);
        if (ImGui::BeginCombo("##drawmode", modes[cur])) {
            for (int i = 0; i < 3; ++i) {
                bool selected = (cur == i);
                if (ImGui::Selectable(modes[i], selected)) {
                    cur = i;
                    drawMode_ = (DrawMode)cur;
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("RMB+drag look  WASD fly  wheel zoom");
    } else {
        ImGui::TextDisabled("Wheel zoom | MMB drag pan | 16-unit grid");
    }

    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();

    ImGui::PopStyleVar(10);
}

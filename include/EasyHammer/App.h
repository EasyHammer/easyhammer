#pragma once

#include "EasyHammer/Viewport.h"

#include <SDL2/SDL.h>
#include "EasyHammer/GLLoader.h"
#include <imgui.h>

#include <memory>
#include <vector>
#include <string>

// Top-level EasyHammer application.
// Owns the SDL window, OpenGL context, ImGui context, and the four viewports.
class App {
public:
    App();
    ~App();

    bool Init();
    void Run();
    void Shutdown();

    EditorMode editorMode() const { return editorMode_; }
    void setEditorMode(EditorMode m);

    // File / VMF stubs (filled in Milestone 2)
    bool LoadVMF(const std::string& path);
    bool SaveVMF(const std::string& path);

private:
    void ProcessInput();
    void RenderDockLayout();
    void RenderTopBar();
    void RenderToolPalette();
    void RenderRightSidebar();
    void RenderStatusBar();
    void RenderViewports();

    SDL_Window* window_ = nullptr;
    SDL_GLContext glContext_ = nullptr;

    bool running_ = true;
    EditorMode editorMode_ = EditorMode::Beginner;

    // Four viewports: TL=3D, TR=Top, BL=Front, BR=Side
    std::unique_ptr<Viewport> vp3D_;
    std::unique_ptr<Viewport> vpTop_;
    std::unique_ptr<Viewport> vpFront_;
    std::unique_ptr<Viewport> vpSide_;

    // UI state
    bool showWireframe_ = false;
    bool showGrid_ = true;
    bool showAxes_ = true;
    bool openFileDialog_ = false;
    char openPath_[512] = "";
};

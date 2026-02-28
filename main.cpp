// ============================================================
//  Image Click Coordinates Tracker — Improved Version
//  Features: Zoom/Pan, Undo, Reset, Export TXT/CSV/JSON, Clean UI
// ============================================================

// --- Standard library includes ---
#include <iostream>   // std::cerr, std::cout — for printing errors/info to terminal
#include <vector>     // std::vector — dynamic array to store clicked points
#include <fstream>    // std::ofstream — for writing output files
#include <string>     // std::string — for file paths and text
#include <sstream>    // std::ostringstream — for building strings (used in JSON/CSV export)
#include <cmath>      // std::round — for rounding float coords to int

// --- SDL2: window creation, rendering, input events ---
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>   // IMG_Load — loads PNG/JPG/BMP into an SDL_Surface

// --- Dear ImGui: the immediate-mode GUI library ---
// "Immediate mode" means the UI is redrawn every frame from scratch — no persistent widget state
#include <imgui.h>
#include <imgui_impl_sdl2.h>          // Connects ImGui input to SDL2 events
#include <imgui_impl_sdlrenderer2.h>  // Connects ImGui rendering to SDL2's renderer
#include "ImGuiFileDialog.h"          // Third-party ImGui addon for OS file picker dialog


// ============================================================
//  AppState — holds ALL the application's state in one place.
//  Keeping state in a struct makes it easy to reason about
//  what data exists and avoids scattered global variables.
// ============================================================
struct AppState {
    // --- Window / renderer (SDL2 handles) ---
    SDL_Window*   window   = nullptr;  // The OS window
    SDL_Renderer* renderer = nullptr;  // The GPU-accelerated 2D renderer attached to the window

    // --- Image data ---
    SDL_Texture* texture  = nullptr;   // GPU-side image data (uploaded from surface)
    int imgWidth  = 0;                 // Original image pixel width
    int imgHeight = 0;                 // Original image pixel height
    std::string currentImageName = "No image loaded";  // Display name in sidebar

    // --- Zoom & Pan ---
    float zoom   = 1.0f;   // 1.0 = 100%, 2.0 = 200%, 0.5 = 50%
    float panX   = 0.0f;   // Horizontal offset in screen pixels
    float panY   = 0.0f;   // Vertical offset in screen pixels
    bool  isPanning = false;      // True while middle mouse button is held
    int   lastMouseX = 0;         // Mouse position from previous frame (for pan delta)
    int   lastMouseY = 0;

    // --- Click points ---
    // Each point stores the SCREEN pixel where the user clicked.
    // We convert to image-relative coords only when displaying or exporting.
    std::vector<SDL_Point> clickPoints;

    // --- UI state flags ---
    bool finished = false;   // True after "Finish" is clicked; blocks further clicking

    // --- Sidebar panel width (pixels) ---
    // The right side of the window is a fixed ImGui panel; the left side is the canvas.
    const int PANEL_WIDTH = 260;

    // --- Window dimensions (updated on resize) ---
    int windowW = 1100;
    int windowH = 700;
};


// ============================================================
//  Helper: compute the destination SDL_Rect for the image
//  given the current zoom level and pan offset.
//
//  The image is centered in the CANVAS area (window minus the
//  right-side panel), then zoom and pan are applied on top.
// ============================================================
SDL_Rect ComputeImageRect(const AppState& app) {
    // Canvas is the left portion of the window
    int canvasW = app.windowW - app.PANEL_WIDTH;
    int canvasH = app.windowH;

    // Scaled image dimensions
    int scaledW = (int)(app.imgWidth  * app.zoom);
    int scaledH = (int)(app.imgHeight * app.zoom);

    // Center in canvas + pan offset
    int x = (canvasW - scaledW) / 2 + (int)app.panX;
    int y = (canvasH - scaledH) / 2 + (int)app.panY;

    return {x, y, scaledW, scaledH};
}


// ============================================================
//  Helper: convert a SCREEN pixel coordinate to an
//  IMAGE-RELATIVE coordinate (origin at image center, Y up).
//
//  This is what gets saved to files and shown in the sidebar.
// ============================================================
void ScreenToImageCoords(const AppState& app, const SDL_Rect& dstRect,
                         int sx, int sy, int& outX, int& outY) {
    // Center of the rendered image in screen space
    int centerX = dstRect.x + dstRect.w / 2;
    int centerY = dstRect.y + dstRect.h / 2;

    // Raw pixel offset from center (Y is flipped: screen Y grows down, math Y grows up)
    float rawX = (float)(sx - centerX) / app.zoom;
    float rawY = (float)(centerY - sy) / app.zoom;  // negate so Y+ = up

    outX = (int)std::round(rawX);
    outY = (int)std::round(rawY);
}


// ============================================================
//  LoadImage — loads a new image file, uploads it to the GPU,
//  and resets zoom/pan/points for the new session.
// ============================================================
void LoadImage(AppState& app, const std::string& filePath) {
    // IMG_Load reads the file from disk into a CPU-side SDL_Surface (raw pixel data)
    SDL_Surface* surface = IMG_Load(filePath.c_str());
    if (!surface) {
        std::cerr << "IMG_Load Error: " << IMG_GetError() << std::endl;
        return;
    }

    // If we already had a texture loaded, free the old GPU memory first
    if (app.texture) SDL_DestroyTexture(app.texture);

    // Upload the surface to the GPU as a texture (much faster to render)
    app.texture   = SDL_CreateTextureFromSurface(app.renderer, surface);
    app.imgWidth  = surface->w;
    app.imgHeight = surface->h;
    SDL_FreeSurface(surface);  // CPU copy no longer needed after GPU upload

    // Extract just the filename from the full path (works on both / and \ separators)
    size_t sep = filePath.find_last_of("/\\");
    app.currentImageName = (sep == std::string::npos) ? filePath : filePath.substr(sep + 1);

    // Auto-fit zoom so the image fills ~90% of the canvas on load
    int canvasW = app.windowW - app.PANEL_WIDTH;
    int canvasH = app.windowH;
    float fitZoomW = (float)(canvasW * 0.9f) / app.imgWidth;
    float fitZoomH = (float)(canvasH * 0.9f) / app.imgHeight;
    app.zoom = std::min(fitZoomW, fitZoomH);   // use whichever is smaller to fit both dims
    app.zoom = std::min(app.zoom, 1.0f);        // never zoom in above 100% on load

    // Reset pan and points for the new image
    app.panX = 0.0f;
    app.panY = 0.0f;
    app.clickPoints.clear();
    app.finished = false;
}


// ============================================================
//  Export functions — write clickPoints to different formats.
//  Each takes the current app state and a dstRect to compute
//  image-relative coordinates.
// ============================================================

// Plain text — matches the original details.txt format
void ExportTXT(const AppState& app, const SDL_Rect& dstRect) {
    std::ofstream f("../details.txt", std::ios::app);  // append mode
    if (!f.is_open()) { std::cerr << "Cannot open details.txt\n"; return; }
    f << "Image: " << app.currentImageName << "\n";
    for (size_t i = 0; i < app.clickPoints.size(); ++i) {
        int rx, ry;
        ScreenToImageCoords(app, dstRect, app.clickPoints[i].x, app.clickPoints[i].y, rx, ry);
        f << i + 1 << ": X = " << rx << ", Y = " << ry << "\n";
    }
    f << "\n";
    std::cout << "Exported TXT\n";
}

// CSV — header row + one data row per point
void ExportCSV(const AppState& app, const SDL_Rect& dstRect) {
    std::ofstream f("../details.csv", std::ios::app);
    if (!f.is_open()) { std::cerr << "Cannot open details.csv\n"; return; }
    f << "image,point,x,y\n";
    for (size_t i = 0; i < app.clickPoints.size(); ++i) {
        int rx, ry;
        ScreenToImageCoords(app, dstRect, app.clickPoints[i].x, app.clickPoints[i].y, rx, ry);
        f << app.currentImageName << "," << i + 1 << "," << rx << "," << ry << "\n";
    }
    std::cout << "Exported CSV\n";
}

// JSON — array of point objects
void ExportJSON(const AppState& app, const SDL_Rect& dstRect) {
    std::ofstream f("../details.json", std::ios::app);
    if (!f.is_open()) { std::cerr << "Cannot open details.json\n"; return; }
    f << "{\n  \"image\": \"" << app.currentImageName << "\",\n  \"points\": [\n";
    for (size_t i = 0; i < app.clickPoints.size(); ++i) {
        int rx, ry;
        ScreenToImageCoords(app, dstRect, app.clickPoints[i].x, app.clickPoints[i].y, rx, ry);
        f << "    {\"id\": " << i + 1 << ", \"x\": " << rx << ", \"y\": " << ry << "}";
        if (i + 1 < app.clickPoints.size()) f << ",";
        f << "\n";
    }
    f << "  ]\n}\n";
    std::cout << "Exported JSON\n";
}


// ============================================================
//  DrawCanvas — renders the image, axes, origin dot, and
//  click point markers directly via SDL2 draw calls.
//  This runs every frame (60fps) inside the main loop.
// ============================================================
void DrawCanvas(AppState& app, const SDL_Rect& dstRect) {
    // --- Background fill ---
    // SDL_SetRenderDrawColor sets the current drawing color (R, G, B, A)
    SDL_SetRenderDrawColor(app.renderer, 22, 22, 30, 255);
    SDL_RenderClear(app.renderer);  // fills the entire renderer with the draw color

    // --- Image ---
    if (app.texture) {
        // SDL_RenderCopy draws a texture to the renderer.
        // nullptr for srcRect = use the full texture.
        // dstRect specifies where on screen to draw it.
        SDL_RenderCopy(app.renderer, app.texture, nullptr, &dstRect);

        int cx = dstRect.x + dstRect.w / 2;  // screen X of image center
        int cy = dstRect.y + dstRect.h / 2;  // screen Y of image center

        // --- Crosshair axes (white, semi-transparent feel via color choice) ---
        SDL_SetRenderDrawColor(app.renderer, 255, 255, 255, 180);
        // Horizontal axis — full image width at center Y
        SDL_RenderDrawLine(app.renderer, dstRect.x, cy, dstRect.x + dstRect.w, cy);
        // Vertical axis — full image height at center X
        SDL_RenderDrawLine(app.renderer, cx, dstRect.y, cx, dstRect.y + dstRect.h);

        // --- Origin dot (white ring with black fill) ---
        SDL_Rect outerDot = {cx - 4, cy - 4, 8, 8};
        SDL_SetRenderDrawColor(app.renderer, 255, 255, 255, 255);
        SDL_RenderFillRect(app.renderer, &outerDot);
        SDL_Rect innerDot = {cx - 2, cy - 2, 4, 4};
        SDL_SetRenderDrawColor(app.renderer, 0, 0, 0, 255);
        SDL_RenderFillRect(app.renderer, &innerDot);

        // --- Click point markers ---
        // Each point is a colored dot with its index label drawn via ImGui's foreground draw list
        for (size_t i = 0; i < app.clickPoints.size(); ++i) {
            SDL_Point pt = app.clickPoints[i];

            // Outer dot (orange/yellow)
            SDL_Rect dotOuter = {pt.x - 5, pt.y - 5, 10, 10};
            SDL_SetRenderDrawColor(app.renderer, 255, 180, 50, 255);
            SDL_RenderFillRect(app.renderer, &dotOuter);

            // Inner dot (dark center for contrast)
            SDL_Rect dotInner = {pt.x - 2, pt.y - 2, 4, 4};
            SDL_SetRenderDrawColor(app.renderer, 40, 20, 0, 255);
            SDL_RenderFillRect(app.renderer, &dotInner);

            // Label text — ImGui's ForegroundDrawList renders on top of EVERYTHING,
            // including SDL content, because it's composited last.
            ImVec2 labelPos((float)pt.x + 8.0f, (float)pt.y - 14.0f);
            std::string label = std::to_string(i + 1);
            // Draw a shadow first (offset by 1px) for readability
            ImGui::GetForegroundDrawList()->AddText(
                {labelPos.x + 1, labelPos.y + 1}, IM_COL32(0, 0, 0, 200), label.c_str());
            ImGui::GetForegroundDrawList()->AddText(
                labelPos, IM_COL32(255, 210, 80, 255), label.c_str());
        }
    }
}


// ============================================================
//  DrawSidePanel — the right-side ImGui panel with all controls
//  and the coordinate list.
// ============================================================
void DrawSidePanel(AppState& app, const SDL_Rect& dstRect) {
    // Position and size the ImGui window to occupy the right portion of the screen
    ImGui::SetNextWindowPos(ImVec2((float)(app.windowW - app.PANEL_WIDTH), 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2((float)app.PANEL_WIDTH, (float)app.windowH), ImGuiCond_Always);

    // ImGuiWindowFlags_NoMove etc. make it a fixed, non-dockable panel (not movable by user)
    ImGuiWindowFlags panelFlags =
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##panel", nullptr, panelFlags);

    // ---- Title ----
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6);
    ImGui::TextColored(ImVec4(0.98f, 0.82f, 0.31f, 1.0f), "Coordinate Tracker");
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Image info ----
    ImGui::TextDisabled("Image:");
    ImGui::TextWrapped("%s", app.currentImageName.c_str());
    if (app.texture) {
        ImGui::TextDisabled("%d x %d px", app.imgWidth, app.imgHeight);
        ImGui::TextDisabled("Zoom: %.0f%%", app.zoom * 100.0f);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Load Image button ----
    if (ImGui::Button("Load Image", ImVec2(-1, 0))) {
        IGFD::FileDialogConfig config;
        config.path = ".";
        ImGuiFileDialog::Instance()->OpenDialog(
            "ChooseFileDlgKey", "Choose Image", ".png,.jpg,.jpeg,.bmp", config);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Zoom controls ----
    ImGui::TextDisabled("View Controls");
    ImGui::Spacing();

    // Zoom in/out buttons + reset
    if (ImGui::Button(" + ##zoomin", ImVec2(40, 0))) {
        app.zoom = std::min(app.zoom * 1.25f, 8.0f);  // cap at 800%
    }
    ImGui::SameLine();
    if (ImGui::Button(" - ##zoomout", ImVec2(40, 0))) {
        app.zoom = std::max(app.zoom * 0.8f, 0.05f);  // floor at 5%
    }
    ImGui::SameLine();
    if (ImGui::Button("Fit", ImVec2(50, 0))) {
        // Re-fit the image to the canvas
        int canvasW = app.windowW - app.PANEL_WIDTH;
        float fitZoomW = (float)(canvasW * 0.9f) / app.imgWidth;
        float fitZoomH = (float)(app.windowH * 0.9f) / app.imgHeight;
        app.zoom = std::min({fitZoomW, fitZoomH, 1.0f});
        app.panX = 0.0f;
        app.panY = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("1:1", ImVec2(40, 0))) {
        app.zoom = 1.0f;  // 100% — one screen pixel per image pixel
        app.panX = 0.0f;
        app.panY = 0.0f;
    }
    ImGui::TextDisabled("Scroll to zoom. Middle-drag to pan.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Point actions ----
    ImGui::TextDisabled("Points  (%zu marked)", app.clickPoints.size());
    ImGui::Spacing();

    // Undo — removes the last point from the vector
    bool canUndo = !app.clickPoints.empty() && !app.finished;
    if (!canUndo) ImGui::BeginDisabled();  // grey out the button when unavailable
    if (ImGui::Button("Undo Last", ImVec2(-1, 0))) {
        app.clickPoints.pop_back();  // std::vector::pop_back removes the last element
    }
    if (!canUndo) ImGui::EndDisabled();

    ImGui::Spacing();

    // Reset — clears ALL points and unfreezes clicking
    bool canReset = !app.clickPoints.empty();
    if (!canReset) ImGui::BeginDisabled();
    if (ImGui::Button("Reset All Points", ImVec2(-1, 0))) {
        app.clickPoints.clear();
        app.finished = false;
    }
    if (!canReset) ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Export buttons ----
    ImGui::TextDisabled("Export");
    ImGui::Spacing();

    bool canExport = !app.clickPoints.empty();
    if (!canExport) ImGui::BeginDisabled();

    // TXT export
    if (ImGui::Button("Save as TXT", ImVec2(-1, 0))) {
        ExportTXT(app, dstRect);
        app.finished = true;
    }
    ImGui::Spacing();

    // CSV export
    if (ImGui::Button("Save as CSV", ImVec2(-1, 0))) {
        ExportCSV(app, dstRect);
        app.finished = true;
    }
    ImGui::Spacing();

    // JSON export
    if (ImGui::Button("Save as JSON", ImVec2(-1, 0))) {
        ExportJSON(app, dstRect);
        app.finished = true;
    }

    if (!canExport) ImGui::EndDisabled();

    if (app.finished) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Saved! Load a new image");
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "or Reset to continue.");
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // ---- Coordinate list ----
    if (!app.clickPoints.empty()) {
        ImGui::TextDisabled("Coordinates (image-relative):");
        ImGui::Spacing();

        // A scrollable child region so the list doesn't overflow the panel
        // 0 height = auto-fill remaining space
        ImGui::BeginChild("##coords", ImVec2(-1, 0), true);
        for (size_t i = 0; i < app.clickPoints.size(); ++i) {
            int rx, ry;
            ScreenToImageCoords(app, dstRect,
                app.clickPoints[i].x, app.clickPoints[i].y, rx, ry);
            ImGui::TextColored(ImVec4(0.98f, 0.82f, 0.31f, 1.0f), "%zu", i + 1);
            ImGui::SameLine();
            ImGui::Text("X=%-5d Y=%d", rx, ry);
        }
        ImGui::EndChild();
    } else if (app.texture) {
        ImGui::TextDisabled("Click on the image to\nmark coordinate points.");
    } else {
        ImGui::TextDisabled("Load an image to begin.");
    }

    ImGui::End();

    // ---- File dialog display ----
    // This must be called every frame — ImGuiFileDialog manages its own open/close state
    if (ImGuiFileDialog::Instance()->Display("ChooseFileDlgKey")) {
        if (ImGuiFileDialog::Instance()->IsOk()) {
            std::string filePath = ImGuiFileDialog::Instance()->GetFilePathName();
            LoadImage(app, filePath);
        }
        ImGuiFileDialog::Instance()->Close();
    }
}


// ============================================================
//  HandleEvents — processes SDL2 input events:
//  - Window close
//  - Mouse scroll  → zoom
//  - Middle mouse  → pan
//  - Left click    → place point (if on canvas, not on ImGui panel)
//  - Keyboard Ctrl+Z → undo
// ============================================================
void HandleEvents(AppState& app, bool& running) {
    SDL_Event event;

    // SDL_PollEvent returns 1 as long as there are pending events
    while (SDL_PollEvent(&event)) {
        // Always forward events to ImGui first so it can update its own input state
        ImGui_ImplSDL2_ProcessEvent(&event);

        switch (event.type) {

        case SDL_QUIT:
            running = false;
            break;

        // --- Mouse wheel: zoom in/out centered on mouse position ---
        case SDL_MOUSEWHEEL:
            // Only zoom when the mouse is NOT over the ImGui panel
            if (!ImGui::GetIO().WantCaptureMouse) {
                int mx, my;
                SDL_GetMouseState(&mx, &my);

                float zoomBefore = app.zoom;
                if (event.wheel.y > 0)
                    app.zoom = std::min(app.zoom * 1.15f, 8.0f);   // scroll up = zoom in
                else
                    app.zoom = std::max(app.zoom * (1.0f / 1.15f), 0.05f);  // scroll down = zoom out

                // Adjust pan so the pixel under the mouse cursor stays fixed
                float scale = app.zoom / zoomBefore;
                int canvasW = app.windowW - app.PANEL_WIDTH;
                int canvasH = app.windowH;
                // Mouse offset from canvas center
                float dx = mx - canvasW / 2.0f;
                float dy = my - canvasH / 2.0f;
                // Pan shifts proportionally to keep that point stationary
                app.panX = app.panX * scale + dx * (1.0f - scale);
                app.panY = app.panY * scale + dy * (1.0f - scale);
            }
            break;

        // --- Middle mouse button: start pan ---
        case SDL_MOUSEBUTTONDOWN:
            if (event.button.button == SDL_BUTTON_MIDDLE) {
                app.isPanning = true;
                app.lastMouseX = event.button.x;
                app.lastMouseY = event.button.y;
            }
            // --- Left click: place a coordinate point ---
            if (event.button.button == SDL_BUTTON_LEFT && !app.finished) {
                // WantCaptureMouse is true when the mouse is hovering over an ImGui widget
                // We ONLY record a point when the click is on the canvas
                if (!ImGui::GetIO().WantCaptureMouse) {
                    int mx = event.button.x;
                    int my = event.button.y;
                    // Extra guard: don't register clicks in the panel column
                    if (mx < app.windowW - app.PANEL_WIDTH) {
                        app.clickPoints.push_back({mx, my});
                    }
                }
            }
            break;

        // --- Middle mouse button released: stop pan ---
        case SDL_MOUSEBUTTONUP:
            if (event.button.button == SDL_BUTTON_MIDDLE)
                app.isPanning = false;
            break;

        // --- Mouse motion: apply pan delta ---
        case SDL_MOUSEMOTION:
            if (app.isPanning) {
                // Delta = how much mouse moved since last frame
                app.panX += (float)(event.motion.x - app.lastMouseX);
                app.panY += (float)(event.motion.y - app.lastMouseY);
                app.lastMouseX = event.motion.x;
                app.lastMouseY = event.motion.y;
            }
            break;

        // --- Keyboard: Ctrl+Z = Undo ---
        case SDL_KEYDOWN:
            if (event.key.keysym.sym == SDLK_z &&
                (event.key.keysym.mod & KMOD_CTRL) &&
                !app.clickPoints.empty() && !app.finished) {
                app.clickPoints.pop_back();
            }
            break;

        // --- Window resized: update stored dimensions ---
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_RESIZED) {
                app.windowW = event.window.data1;
                app.windowH = event.window.data2;
            }
            break;
        }
    }
}


// ============================================================
//  ApplyImGuiStyle — sets a clean, dark, minimal visual theme.
//  ImGui exposes every color and rounding value via ImGuiStyle.
// ============================================================
void ApplyImGuiStyle() {
    ImGuiStyle& style = ImGui::GetStyle();

    // Rounding — soft corners feel more modern
    style.WindowRounding   = 6.0f;
    style.FrameRounding    = 4.0f;
    style.GrabRounding     = 4.0f;
    style.PopupRounding    = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.ChildRounding    = 4.0f;

    // Padding and spacing
    style.WindowPadding  = ImVec2(12, 12);
    style.FramePadding   = ImVec2(8, 4);
    style.ItemSpacing    = ImVec2(8, 6);
    style.ScrollbarSize  = 10.0f;

    // Colors — dark slate base with warm yellow accent
    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.11f, 0.11f, 0.15f, 1.0f);  // near-black navy
    c[ImGuiCol_ChildBg]          = ImVec4(0.08f, 0.08f, 0.12f, 1.0f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.16f, 0.16f, 0.22f, 1.0f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.22f, 0.22f, 0.30f, 1.0f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.28f, 0.28f, 0.38f, 1.0f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.08f, 0.08f, 0.12f, 1.0f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.11f, 0.11f, 0.15f, 1.0f);
    c[ImGuiCol_Button]           = ImVec4(0.20f, 0.20f, 0.28f, 1.0f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.95f, 0.75f, 0.20f, 1.0f);  // warm yellow hover
    c[ImGuiCol_ButtonActive]     = ImVec4(0.80f, 0.60f, 0.10f, 1.0f);
    c[ImGuiCol_Separator]        = ImVec4(0.25f, 0.25f, 0.35f, 1.0f);
    c[ImGuiCol_ScrollbarBg]      = ImVec4(0.08f, 0.08f, 0.12f, 1.0f);
    c[ImGuiCol_ScrollbarGrab]    = ImVec4(0.30f, 0.30f, 0.40f, 1.0f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.50f, 0.50f, 0.65f, 1.0f);
    c[ImGuiCol_Text]             = ImVec4(0.90f, 0.90f, 0.92f, 1.0f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.45f, 0.45f, 0.55f, 1.0f);
    c[ImGuiCol_Header]           = ImVec4(0.20f, 0.20f, 0.28f, 1.0f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.28f, 0.28f, 0.38f, 1.0f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.36f, 0.36f, 0.50f, 1.0f);
    c[ImGuiCol_Border]           = ImVec4(0.22f, 0.22f, 0.30f, 1.0f);
}


// ============================================================
//  main — entry point.
//  1. Initialize SDL2 and ImGui
//  2. Run the main loop (event → update → render)
//  3. Clean up on exit
// ============================================================
int main(int argc, char* argv[]) {

    // --- Initialize SDL2 video subsystem ---
    // SDL_INIT_VIDEO sets up the window/renderer system
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "SDL_Init Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    // --- Initialize SDL2_image for PNG/JPG support ---
    // IMG_INIT_PNG | IMG_INIT_JPG enables those format decoders
    if (IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG) == 0) {
        std::cerr << "IMG_Init Error: " << IMG_GetError() << std::endl;
        return -1;
    }

    // --- Create the OS window ---
    // SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE makes it visible and user-resizable
    AppState app;
    app.window = SDL_CreateWindow(
        "Image Coordinate Tracker",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        app.windowW, app.windowH,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    if (!app.window) {
        std::cerr << "SDL_CreateWindow Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    // --- Create a GPU-accelerated 2D renderer attached to the window ---
    // SDL_RENDERER_ACCELERATED uses the GPU; SDL_RENDERER_PRESENTVSYNC caps to monitor refresh
    app.renderer = SDL_CreateRenderer(app.window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.renderer) {
        std::cerr << "SDL_CreateRenderer Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    // --- Initialize Dear ImGui ---
    IMGUI_CHECKVERSION();         // runtime ABI sanity check
    ImGui::CreateContext();       // creates ImGui's internal state
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;     // disable imgui.ini file so no layout is saved/loaded
    (void)io;

    ApplyImGuiStyle();  // apply our custom color theme

    // Connect ImGui to SDL2's event/input system
    ImGui_ImplSDL2_InitForSDLRenderer(app.window, app.renderer);
    // Connect ImGui to SDL2's renderer so it can draw its triangles
    ImGui_ImplSDLRenderer2_Init(app.renderer);

    // --- Main loop ---
    bool running = true;

    while (running) {
        // 1. Process input events (keyboard, mouse, window resize, quit)
        HandleEvents(app, running);

        // 2. Compute the image's screen rect this frame
        //    (done once and passed to both DrawCanvas and DrawSidePanel
        //     so both use the same coordinate system)
        SDL_Rect dstRect = {0, 0, 0, 0};
        if (app.texture) dstRect = ComputeImageRect(app);

        // 3. Start a new ImGui frame
        //    "New frame" means ImGui resets its per-frame state and is ready
        //    to accept widget calls (Button, Text, etc.)
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // 4. Build the side panel UI (all ImGui::Button / ImGui::Text calls)
        DrawSidePanel(app, dstRect);

        // 5. Finalize ImGui's render command list
        //    ImGui::Render() doesn't draw to screen — it compiles draw commands
        ImGui::Render();

        // 6. Draw the canvas (SDL2 direct draw calls: image, axes, dots)
        DrawCanvas(app, dstRect);

        // 7. Flush ImGui draw commands to the SDL2 renderer
        //    This must come AFTER DrawCanvas so ImGui renders on top
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), app.renderer);

        // 8. Present the back buffer to the screen (double buffering swap)
        SDL_RenderPresent(app.renderer);

        // SDL_Delay not needed — SDL_RENDERER_PRESENTVSYNC already limits to ~60fps
    }

    // --- Cleanup (reverse order of initialization) ---
    if (app.texture) SDL_DestroyTexture(app.texture);  // free GPU texture memory
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    IMG_Quit();
    SDL_Quit();

    return 0;
}

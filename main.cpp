#include <iostream>
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include "ImGuiFileDialog.h"

int main(int argc, char* argv[]) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0 || IMG_Init(IMG_INIT_PNG) == 0) {
        std::cerr << "SDL Init Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    SDL_Window* window = SDL_CreateWindow("Image Click Coordinates",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 600, SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);

    SDL_Texture* texture = nullptr;
    SDL_Rect dstRect = {0, 0, 0, 0};
    int imgWidth = 0, imgHeight = 0;

    // Load default image
    SDL_Surface* surface = IMG_Load("image.png");
    if (surface) {
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        imgWidth = surface->w;
        imgHeight = surface->h;
        SDL_FreeSurface(surface);
        dstRect = {400 - imgWidth / 2, 300 - imgHeight / 2, imgWidth, imgHeight};
    }

    // ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    bool running = true;
    SDL_Event event;
    int clickX = 0, clickY = 0;
    bool clicked = false;

    while (running) {
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT)
                running = false;

            // Handle image click only if not clicking ImGui
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                if (!ImGui::GetIO().WantCaptureMouse) {
                    int mx = event.button.x;
                    int my = event.button.y;
                    clickX = mx - (dstRect.x + dstRect.w / 2);
                    clickY = (dstRect.y + dstRect.h / 2) - my; // Y flipped (Cartesian)
                    clicked = true;
                }
            }
        }

        // ImGui UI
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("Image Viewer");
        if (clicked)
            ImGui::Text("Click: X = %d, Y = %d (relative to center)", clickX, clickY);
        else
            ImGui::Text("Click inside the image to see coordinates.");

        if (ImGui::Button("Load Image")) {
            IGFD::FileDialogConfig config;
            config.path = ".";
            ImGuiFileDialog::Instance()->OpenDialog("ChooseFileDlgKey", "Choose Image", ".png,.jpg,.jpeg,.bmp", config);
        }

        if (ImGuiFileDialog::Instance()->Display("ChooseFileDlgKey")) {
            if (ImGuiFileDialog::Instance()->IsOk()) {
                std::string filePath = ImGuiFileDialog::Instance()->GetFilePathName();
                if (texture) SDL_DestroyTexture(texture);
                SDL_Surface* newSurface = IMG_Load(filePath.c_str());
                if (newSurface) {
                    texture = SDL_CreateTextureFromSurface(renderer, newSurface);
                    imgWidth = newSurface->w;
                    imgHeight = newSurface->h;
                    SDL_FreeSurface(newSurface);
                    dstRect = {400 - imgWidth / 2, 300 - imgHeight / 2, imgWidth, imgHeight};
                } else {
                    std::cerr << "IMG_Load Error: " << IMG_GetError() << std::endl;
                }
            }
            ImGuiFileDialog::Instance()->Close();
        }
        ImGui::End();

        // Render SDL
        SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
        SDL_RenderClear(renderer);

        if (texture) {
            SDL_RenderCopy(renderer, texture, nullptr, &dstRect);

            // Crosshair axes
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderDrawLine(renderer, dstRect.x, dstRect.y + dstRect.h / 2,
                                          dstRect.x + dstRect.w, dstRect.y + dstRect.h / 2);
            SDL_RenderDrawLine(renderer, dstRect.x + dstRect.w / 2, dstRect.y,
                                          dstRect.x + dstRect.w / 2, dstRect.y + dstRect.h);

            // Origin dot
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_Rect outer = {dstRect.x + dstRect.w / 2 - 2, dstRect.y + dstRect.h / 2 - 2, 4, 4};
            SDL_RenderFillRect(renderer, &outer);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_Rect inner = {dstRect.x + dstRect.w / 2 - 1, dstRect.y + dstRect.h / 2 - 1, 2, 2};
            SDL_RenderFillRect(renderer, &inner);
        }

        ImGui::Render();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }

    // Cleanup
    if (texture) SDL_DestroyTexture(texture);
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    IMG_Quit();
    SDL_Quit();
    return 0;
}

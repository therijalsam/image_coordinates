#include <iostream>
#include <vector>
#include <fstream>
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

    std::string currentImage = "image.png";
    std::vector<SDL_Point> clickPoints;
    bool finished = false;

    SDL_Surface* surface = IMG_Load("image.png");
    if (surface) {
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        imgWidth = surface->w;
        imgHeight = surface->h;
        SDL_FreeSurface(surface);
        dstRect = {400 - imgWidth / 2, 300 - imgHeight / 2, imgWidth, imgHeight};
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    bool running = true;
    SDL_Event event;

    while (running) {
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT)
                running = false;

            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT && !finished) {
                if (!ImGui::GetIO().WantCaptureMouse) {
                    int mx = event.button.x;
                    int my = event.button.y;
                    clickPoints.push_back({mx, my});
                }
            }
        }

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("Image Viewer");
        if (!clickPoints.empty()) {
            ImGui::Text("Click Coordinates:");
            for (size_t i = 0; i < clickPoints.size(); ++i) {
                int relX = clickPoints[i].x - (dstRect.x + dstRect.w / 2);
                int relY = (dstRect.y + dstRect.h / 2) - clickPoints[i].y;
                ImGui::BulletText("%zu: X = %d, Y = %d", i + 1, relX, relY);
            }
        } else {
            ImGui::Text("Click inside the image to mark coordinates.");
        }

        if (ImGui::Button("Load Image")) {
            IGFD::FileDialogConfig config;
            config.path = ".";
            ImGuiFileDialog::Instance()->OpenDialog("ChooseFileDlgKey", "Choose Image", ".png,.jpg,.jpeg,.bmp", config);
        }

        if (!finished && !clickPoints.empty()) {
            if (ImGui::Button("Finish")) {
                finished = true;

                // Append to details.txt
                std::ofstream fout("/home/samrakshan-s-pc/CLionProjects/untitled2/details.txt", std::ios::app);
                if (fout.is_open()) {
                    fout << "Image: " << currentImage << "\n";
                    for (size_t i = 0; i < clickPoints.size(); ++i) {
                        int relX = clickPoints[i].x - (dstRect.x + dstRect.w / 2);
                        int relY = (dstRect.y + dstRect.h / 2) - clickPoints[i].y;
                        fout << i + 1 << ": X = " << relX << ", Y = " << relY << "\n";
                    }
                    fout << "\n"; // blank line after each image block
                    fout.close();
                    std::cout << "Coordinates appended to details.txt\n";
                }
            }
        }

        if (ImGuiFileDialog::Instance()->Display("ChooseFileDlgKey")) {
            if (ImGuiFileDialog::Instance()->IsOk()) {
                std::string filePath = ImGuiFileDialog::Instance()->GetFilePathName();
                currentImage = filePath.substr(filePath.find_last_of("/\\") + 1);
                if (texture) SDL_DestroyTexture(texture);
                SDL_Surface* newSurface = IMG_Load(filePath.c_str());
                if (newSurface) {
                    texture = SDL_CreateTextureFromSurface(renderer, newSurface);
                    imgWidth = newSurface->w;
                    imgHeight = newSurface->h;
                    SDL_FreeSurface(newSurface);
                    dstRect = {400 - imgWidth / 2, 300 - imgHeight / 2, imgWidth, imgHeight};

                    // Reset for new image
                    clickPoints.clear();
                    finished = false;
                } else {
                    std::cerr << "IMG_Load Error: " << IMG_GetError() << std::endl;
                }
            }
            ImGuiFileDialog::Instance()->Close();
        }

        ImGui::End();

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
            SDL_Rect outer = {dstRect.x + dstRect.w / 2 - 2, dstRect.y + dstRect.h / 2 - 2, 4, 4};
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderFillRect(renderer, &outer);
            SDL_Rect inner = {dstRect.x + dstRect.w / 2 - 1, dstRect.y + dstRect.h / 2 - 1, 2, 2};
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderFillRect(renderer, &inner);

            // Clicked points + label
            for (size_t i = 0; i < clickPoints.size(); ++i) {
                SDL_Point pt = clickPoints[i];
                SDL_Rect dot = {pt.x - 2, pt.y - 2, 4, 4};
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                SDL_RenderFillRect(renderer, &dot);

                ImVec2 labelPos(pt.x + 6.0f, pt.y - 6.0f);
                ImGui::GetForegroundDrawList()->AddText(labelPos, IM_COL32(255, 255, 255, 255), std::to_string(i + 1).c_str());
            }
        }

        ImGui::Render();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }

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

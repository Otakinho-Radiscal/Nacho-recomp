// nacho-recomp launcher: the window.
//
// SDL3 for the window, the renderer and the gamepads; Dear ImGui to draw. The
// screens are in app.cpp; the work is done by py/nacho_setup.py.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <string>

#include "app.h"
#include "runner.h"
#include "ui_common.h"


int main(int argc, char** argv) {
  SDL_SetHint(SDL_HINT_APP_NAME, "nacho-recomp");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "nacho-recomp", SDL_GetError(), nullptr);
    return 1;
  }
  const float display = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
  const float start_scale = display > 0.0f ? display : 1.0f;
  SDL_Window* window =
      SDL_CreateWindow("nacho-recomp", int(1120 * start_scale), int(700 * start_scale),
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
  SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
  if (!renderer) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "nacho-recomp", SDL_GetError(), nullptr);
    return 1;
  }
  SDL_SetRenderVSync(renderer, 1);
  SDL_SetWindowMinimumSize(window, 800, 520);
  SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  SDL_ShowWindow(window);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;  // nothing to remember between runs
  io.LogFilename = nullptr;
  ImGui::StyleColorsDark();
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);
  // The system's fonts, as the port's guide uses: Segoe UI on Windows.
  const dcc::ui::Fonts& fonts = dcc::ui::LoadFonts(*io.Fonts);

  nacho::Setup setup;
  std::string setup_error;
  nacho::FindSetup(&setup, &setup_error);
  {
    nacho::App app(window, fonts, setup, setup_error);
    // A folder or package given to it (Open with, a shortcut): looked in at once.
    if (argc > 1 && setup_error.empty()) {
      app.LookIn(argv[1]);
    }
    bool quit = false;
    while (!quit) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        app.OnEvent(event);
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
             event.window.windowID == SDL_GetWindowID(window))) {
          quit = true;
        }
      }
      if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
        SDL_Delay(50);
        continue;
      }
      ImGui_ImplSDLRenderer3_NewFrame();
      ImGui_ImplSDL3_NewFrame();
      ImGui::NewFrame();
      app.Frame();
      if (app.quit()) {
        quit = true;
      }
      ImGui::Render();
      SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
      SDL_SetRenderDrawColor(renderer, 12, 14, 18, 255);
      SDL_RenderClear(renderer);
      ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
      SDL_RenderPresent(renderer);
    }
  }
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}

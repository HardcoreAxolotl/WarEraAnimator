#define SDL_MAIN_USE_CALLBACKS 1
#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>
#include <imgui_internal.h>  // DockBuilder
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTypeface.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLAssembleInterface.h"
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLInterface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#include "render.hpp"

// What the picture in the preview shows, apart from the scene.
struct Drawn {
    double frame = -1;
    int camera = 0;  // the scene does not count this as a change
    std::optional<animation::Camera> free;
    animation::ViewOptions view;
    std::shared_ptr<const warera::World> world;
    decltype(Assets::pictures) pictures;
    MapChoice chosen;
    std::vector<animation::PlannedCapture> plan;
    bool operator==(const Drawn&) const = default;
};

struct AppState {
    SDL_Window* window = nullptr;
    SDL_GLContext gl_context = nullptr;
    bool imgui_ready = false;

    sk_sp<GrDirectContext> skia_context;
    sk_sp<SkSurface> preview;  // Skia draws here, and ImGui shows it as an image
    Drawn drawn;
    animation::Scene drawn_scene;
    double drawn_at = -1;
    Editor editor;
};

// Draws the scene with Skia and returns the OpenGL texture it is in.
ImTextureID draw_picture(AppState& state) {
    state.skia_context->resetContext();  // ImGui changed OpenGL's settings since the last frame

    Editor& editor = state.editor;
    const Settings& settings = editor.settings;
    const int quality = editor.playing ? settings.quality_playing : settings.quality;
    const int width = std::max(1, editor.scene.width / quality), height = std::max(1, editor.scene.height / quality);
    const bool new_size = !state.preview || state.preview->width() != width || state.preview->height() != height;
    if (new_size) {
        const SkImageInfo info = SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
        // With 4 samples per pixel the graphics card makes the smooth edges. That is five times faster on the map.
        for (const int samples : {4, 0}) {
            state.preview = SkSurfaces::RenderTarget(state.skia_context.get(), skgpu::Budgeted::kYes, info, samples,
                                                     kTopLeft_GrSurfaceOrigin, nullptr);
            if (state.preview) break;
        }
        if (!state.preview) return {};  // too big for the graphics card
    }
    // The last picture is still good if nothing has changed, or if the next one is not due yet.
    const Drawn now{editor.frame, editor.scene.look_through.camera, editor.scene.look_through.free, settings.view, editor.assets.world, editor.assets.pictures, editor.map_choice, editor.attack_window.plan};
    const double time = ImGui::GetTime();
    const bool is_due = !editor.playing || settings.frames_per_second == 0 || time - state.drawn_at >= 0.999 / settings.frames_per_second;
    if (new_size || (is_due && (now != state.drawn || editor.scene != state.drawn_scene))) {
        const auto start = std::chrono::steady_clock::now();
        SkCanvas& canvas = *state.preview->getCanvas();
        canvas.save();
        canvas.scale(static_cast<float>(width) / static_cast<float>(editor.scene.width), static_cast<float>(height) / static_cast<float>(editor.scene.height));
        if (settings.view == animation::ViewOptions{}) draw_scene(canvas, editor.assets, editor.scene, editor.frame);
        else draw_scene(canvas, editor.assets, animation::leave_out(editor.scene, settings.view), editor.frame);
        draw_attack_plan(canvas, editor);
        draw_map_choice(canvas, editor);
        canvas.restore();
        state.skia_context->flushAndSubmit(state.preview.get());
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        editor.picture_time = editor.picture_time == 0 ? took : editor.picture_time * 0.9 + took * 0.1;
        state.drawn = now;
        if (editor.scene != state.drawn_scene) state.drawn_scene = editor.scene;
        state.drawn_at = time;
    }

    // Finish drawing, then ask for the OpenGL texture behind the surface.
    const GrBackendTexture texture =
        SkSurfaces::GetBackendTexture(state.preview.get(), SkSurfaces::BackendHandleAccess::kFlushRead);
    GrGLTextureInfo texture_info;
    GrBackendTextures::GetGLTextureInfo(texture, &texture_info);
    return static_cast<ImTextureID>(texture_info.fID);
}

// Places the windows on the very first start, or when an update has a new layout. After that ImGui remembers yours in imgui.ini.
void show_dockspace() {
    const ImGuiID dockspace = ImGui::GetID("editor");
    if (ui::wants_new_layout()) {
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
        ImGuiID middle = dockspace;
        ImGuiID right = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.25f, nullptr, &middle);
        const ImGuiID bottom = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, 0.34f, nullptr, &middle);
        const ImGuiID left = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.24f, nullptr, &middle);
        const ImGuiID right_bottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.33f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Preview", middle);
        ImGui::DockBuilderDockWindow("Timeline", bottom);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("World", right);
        ImGui::DockBuilderDockWindow("Players", right);
        ImGui::DockBuilderDockWindow("Objects", left);
        ImGui::DockBuilderDockWindow("Easing", right_bottom);
        ImGui::DockBuilderFinish(dockspace);
    }
    ImGui::DockSpaceOverViewport(dockspace);
}

// ---------------------------------------------------------------- SDL calls these four

// What is on the screen now, as a PNG. Empty if that does not work.
std::string picture_of_window(int width, int height) {
    if (width <= 0 || height <= 0) return {};
    const SkImageInfo info = SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kOpaque_SkAlphaType);
    std::vector<unsigned char> upside_down(info.computeMinByteSize()), pixels(upside_down.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, upside_down.data());
    const std::size_t row = info.minRowBytes();
    for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y) std::copy_n(upside_down.end() - static_cast<std::ptrdiff_t>((y + 1) * row), row, pixels.begin() + static_cast<std::ptrdiff_t>(y * row));
    SkDynamicMemoryWStream png;
    if (!SkPngEncoder::Encode(&png, SkPixmap(info, pixels.data(), row), {})) return {};
    std::string bytes(png.bytesWritten(), '\0');
    png.copyTo(bytes.data());
    return bytes;
}

SDL_AppResult fail(std::string_view what) {
    spdlog::critical("{}: {}", what, SDL_GetError());
    return SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppInit(void** appstate, int, char**) {
    auto* state = new AppState;
    *appstate = state;

    // window with OpenGL 3.3
    if (!SDL_Init(SDL_INIT_VIDEO)) return fail("SDL_Init");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    state->window = SDL_CreateWindow("War Era Animator", 1600, 950, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!state->window) return fail("SDL_CreateWindow");
    state->gl_context = SDL_GL_CreateContext(state->window);
    if (!state->gl_context) return fail("SDL_GL_CreateContext");
    SDL_GL_SetSwapInterval(1);  // vsync

    // Skia on the same OpenGL context
    const auto loader = [](void*, const char* name) -> GrGLFuncPtr { return SDL_GL_GetProcAddress(name); };
    const sk_sp<const GrGLInterface> gl_interface = GrGLMakeAssembledInterface(nullptr, loader);
    if (!gl_interface) return fail("GrGLMakeAssembledInterface");
    state->skia_context = GrDirectContexts::MakeGL(gl_interface);
    if (!state->skia_context) return fail("GrDirectContexts::MakeGL");
    // Any installed font works: put its name instead of nullptr to choose one.
    const sk_sp<SkFontMgr> font_manager = SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
    state->editor.assets.typeface = font_manager->legacyMakeTypeface(nullptr, SkFontStyle::Bold());
    if (!state->editor.assets.typeface) return fail("no font found");
    state->editor.assets.art = make_map_art(*font_manager, state->editor.assets.typeface, ASSETS_FOLDER);
    if (!state->editor.assets.art->flags) spdlog::warn("no flags: {} is missing", ASSETS_FOLDER "/flags.png");

    // Usually ~/.local/share/WarEraAnimator
    if (char* folder = SDL_GetPrefPath(nullptr, "WarEraAnimator")) {
        state->editor.data_folder = folder;
        SDL_free(folder);
        state->editor.settings = state->editor.saved_settings = read_settings(state->editor.data_folder / "settings.json");
        state->editor.autosave.start(state->editor.data_folder / "autosave");
    }

    // ImGui on the same OpenGL context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly = true;  // or dragging on the timeline moves its window
    ui::start(ASSETS_FOLDER "/Roboto-Medium.ttf");
    ImGui_ImplSDL3_InitForOpenGL(state->window, state->gl_context);
    ImGui_ImplOpenGL3_Init("#version 330");
    state->imgui_ready = true;

    spdlog::info("ready, OpenGL {}", reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    ImGui_ImplSDL3_ProcessEvent(event);
    Editor& editor = static_cast<AppState*>(appstate)->editor;
    if (event->type == SDL_EVENT_QUIT) editor.asks_to_quit = true;
    if (event->type == SDL_EVENT_DROP_FILE && event->drop.data) {  // a picture or a sound from the file manager
        if (is_picture_file(event->drop.data)) add_image(editor, event->drop.data);
        else if (is_sound_file(event->drop.data)) add_sound(editor, event->drop.data);
        else editor.message = "Only pictures (PNG, JPEG, WebP) and sounds (MP3, WAV, OGG, FLAC, M4A) can be dropped here";
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    AppState& state = *static_cast<AppState*>(appstate);

    ui::update(SDL_GetWindowDisplayScale(state.window));
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    show_menu(state.editor);
    show_toolbar(state.editor);
    show_status(state.editor);
    show_dockspace();

    // The timeline comes first: it finds out which keys are selected.
    update_world(state.editor);
    update_pictures(state.editor);
    update_bases(state.editor);
    update_links(state.editor);  // both before the change is remembered for undo
    update_rules(state.editor);
    update_editor(state.editor, ImGui::GetIO().DeltaTime);
    state.editor.autosave.update(state.editor.scene, state.editor.saved_scene, state.editor.project_file, ImGui::GetTime());
    if (state.editor.settings != state.editor.saved_settings && !ImGui::IsAnyItemActive() && !state.editor.data_folder.empty()) {
        state.editor.saved_settings = state.editor.settings;
        write_settings(state.editor.settings, state.editor.data_folder / "settings.json");
    }
    update_sounds(state.editor);
    show_timeline(state.editor);
    show_objects(state.editor);
    show_inspector(state.editor);
    show_easing(state.editor);
    show_world(state.editor);
    show_players(state.editor);
    show_settings(state.editor);
    show_controls(state.editor);
    show_report(state.editor);
    show_time_window(state.editor);
    show_attack_window(state.editor);
    show_units_window(state.editor);
    show_preview(state.editor, draw_picture(state));

    ImGui::Render();
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(state.window, &width, &height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);  // Skia was drawing into its own texture: go back to the window
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, width, height);
    glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (ReportWindow& report = state.editor.report_window; report.wait > 0 && --report.wait == 0) {
        report.picture = picture_of_window(width, height);
        report.open = true;
    }
    SDL_GL_SwapWindow(state.window);
    return state.editor.quit ? SDL_APP_SUCCESS : SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult) {
    auto* state = static_cast<AppState*>(appstate);
    if (!state) return;
    state->editor.autosave.end();
    warera::ApiClient::stop_all();  // or closing would wait for a slow download
    if (state->imgui_ready) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    state->editor.sounds.player.close();
    state->preview.reset();  // Skia's things go before the OpenGL context they live in
    state->skia_context.reset();
    if (state->gl_context) SDL_GL_DestroyContext(state->gl_context);
    if (state->window) SDL_DestroyWindow(state->window);
    delete state;
}

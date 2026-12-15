// The game window. It is created, and its events are pumped, on the window thread (alngpu.cpp).
#pragma once
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_map>
#include "common/types.h"
#include "aln_cursor.h"
#include "aln_frame_report.h"
#include "aln_renderer.h"

struct SDL_Window;
union SDL_Event;

namespace Frontend {

enum class WindowSystemType : u8 { Headless, Windows, X11, Wayland, Metal };

struct WindowSystemInfo {
    void* display_connection = nullptr;
    void* render_surface = nullptr;
    float render_surface_scale = 1.0f;
    WindowSystemType type = WindowSystemType::Headless;
};

enum class GraphicsApi : u8 { Vulkan, OpenGL, Angle };

inline GraphicsApi GraphicsApiFor(AlnRenderer::Backend backend) {
    switch (backend) {
    case AlnRenderer::Backend::OpenGL:
        return GraphicsApi::OpenGL;
    case AlnRenderer::Backend::Direct3D11:
        return GraphicsApi::Angle;
    default:
        return GraphicsApi::Vulkan;
    }
}

class WindowSDL {
public:
    /// The window is created for one renderer: each API needs a different SDL window.
    WindowSDL(s32 width, s32 height, const char* title, GraphicsApi api, s32 render_width, s32 render_height);
    ~WindowSDL();
    s32 GetWidth() const { return width.load(std::memory_order_relaxed); }
    s32 GetHeight() const { return height.load(std::memory_order_relaxed); }
    SDL_Window* GetSDLWindow() const { return window; }
    WindowSystemInfo GetWindowInfo() const { return window_info; }
    bool IsOpen() const { return is_open.load(std::memory_order_relaxed); }
    /// Processes pending window events. Returns false once the user closed the window.
    bool PollEvents();
    bool ReadCameraMouse(u8* x, u8* y) const;
    bool ReadGuidingMouse(float* yaw, float* pitch) const;
    bool ReadTouchMouse(float* x, float* y) const;
    /// Asks for the same shutdown as closing the window. Callable from any thread; false when already requested.
    bool RequestClose() { return !close_requested.exchange(true); }
    /// Keyboard text entry for the system IME dialog; typed text shows in the title bar.
    void BeginTextInput(const std::string& initial, const std::string& prompt);
    /// 0 while typing, 1 confirmed (Enter), 2 cancelled (Escape); text is UTF-8.
    int PollTextInput(std::string& text);

private:
    std::atomic<s32> width, height;
    const s32 render_width, render_height;
    std::atomic<bool> is_open{true};
    std::atomic<bool> close_requested{false};
    std::mutex text_mutex;
    bool text_requested{}, text_active{};
    int display_mode = -1; ///< applied AlnSettings display mode (window thread)
    struct PadActivity {
        AlnCursor::ControllerState state;
        AlnCursor::ControllerActivityFilter filter;
    };
    void ApplyDisplayMode(int mode);
    void ToggleBorderless();
    void UpdateFpsTitle();
    void UpdateDisplayRefresh();
    void UpdateCursor();
    void UpdateMouseInput();
    u32 TrackControllerEvent(const SDL_Event& event);
    std::unordered_map<u32, PadActivity> pad_activity; ///< window thread
    AlnCursor::State cursor; ///< window thread
    AlnCursor::MouseActivityFilter prompt_motion;
    bool camera_enabled = false; ///< wheel click toggles this for the current session
    AlnCursor::MouseLook camera_motion;
    struct CameraMouse { AlnCursor::Stick stick; u16 cross = 0; };
    std::atomic<CameraMouse> mouse_camera{CameraMouse{}};
    static constexpr float kIdleMouseYaw = 360.0f;
    struct MouseAim { float yaw = kIdleMouseYaw, pitch = 0.0f; };
    std::atomic<MouseAim> mouse_aim{MouseAim{}};
    struct MouseTouch { float x = -1.0f, y = 0.0f; };
    std::atomic<MouseTouch> mouse_touch{MouseTouch{}};
    u32 mouse_blocked{}; ///< mouse buttons that must be released after an overlay or loss of focus
    void RefreshTitle();
    std::chrono::steady_clock::time_point fps_started{};
    AlnFrameReport::Counters fps_counters{};
    double fps = -1.0;           ///< the game's frame rate shown in the title; negative: none
    double presented_fps = -1.0; ///< presents per second, repeats included; negative: none
    std::string title_shown;
    int text_state{};
    std::string text, text_prompt, base_title;
    void UpdateTextTitle();
    SDL_Window* window{};
    WindowSystemInfo window_info{};
};

} // namespace Frontend

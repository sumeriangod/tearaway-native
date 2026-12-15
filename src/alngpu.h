/* Interface between the loader/runtime and the video core (shadPS4-derived, gpu/shim/alngpu.cpp). */
#ifndef ALNGPU_H
#define ALNGPU_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    const char *title;          /* window title */
    const char *serial;         /* CUSA id, names the pipeline cache */
    const char *user_dir;       /* user folder: the pipeline cache lives in its cache folder */
    const char *settings_file;  /* user settings */
    uint32_t sdk_version;       /* from the eboot's procparam */
    uint32_t psf_attributes;    /* param.sfo ATTRIBUTE */
    int32_t width, height;      /* initial window size */
    uint32_t features;          /* ALN_GPU_FEATURE_*: what the game build supports (the Options menu shows only those) */
    int32_t render_width, render_height; /* the game's render size: the display sceVideoOutGetResolutionStatus reports */
    const char *build_version;  /* "1.06": which build of the title this is, so each keeps its own pipeline cache; "" if unknown */
    const char *game_dir;       /* Installed app0, used to read original shaders for first-run preparation. */
    const char *aspect_ratio;  /* Aspect ratio selected by the loader for this session. */
    const char *render_resolution; /* Effective render preset after validation. */
    unsigned guest_vblank_hz; /* Effective guest clock, checked before VideoOut starts. */
    const char *game_locale; /* Resolved at launch, including the system-language option. */
} AlnGpuConfig;
#define ALN_GPU_FEATURE_RENDER_RESOLUTION (1u << 0)
#define ALN_GPU_FEATURE_GAMEPLAY_FRAME_RATE (1u << 1)
#define ALN_GPU_FEATURE_SKIP_INTRO (1u << 2)
#define ALN_GPU_FEATURE_SCENE_SCALE (1u << 4)
#define ALN_GPU_FEATURE_TEARAWAY_DISPLAY (1u << 5)
#define ALN_GPU_FEATURE_TEARAWAY_FRAME_CLOCK (1u << 6)
/* 1 when a video core is linked in, 0 for the stub. */
int alngpu_available(void);
/* Registers kernel event queues (needed with or without graphics). */
void alngpu_register_kernel(void);
/* Creates window, renderer and GPU command processor; 0 on success. */
int alngpu_init(const AlnGpuConfig *config);
/* Function for an imported NID ("NID#lib"), or 0 when the video core does not provide it. */
uintptr_t alngpu_resolve(const char *scoped_nid);
/* Called first by the loader's fault handler: 1 when a GPU page-tracking fault was handled. */
int alngpu_handle_fault(void *context, void *address);
void alngpu_dump_guest_writes(void *context);
/* What a GPU assertion ends the process through, after its own report; it does not return. */
void alngpu_set_fatal_stop(void (*stop)(const char *what, int status));
/* Number of symbols registered by the video core (diagnostics). */
unsigned alngpu_symbol_count(void);
/* Queues the shutdown a closed window performs (clean-exit mark, log finalize, process exit). Callable from any thread;
 * 1 for the first request, 0 with no window or once already requested. */
int alngpu_request_close(void);
/* Keyboard text entry and list selection drawn by the video core; begin returns 0 without a window.
 * text poll: 0 typing, 1 confirmed, 2 cancelled. choice poll: -1 open, -2 cancelled, else the index. */
int alngpu_text_input_begin(const char *initial_utf8, const char *prompt_utf8);
int alngpu_text_input_poll(char *out_utf8, uint64_t size);
int alngpu_choice_begin(const char *title, const char *const *items, const char *const *images, int count, int focus);
int alngpu_choice_poll(void);
/* The choice list reads PS4 pad button bits from this callback every frame while it is open. */
void alngpu_choice_set_input(uint32_t (*buttons)(void));
/* 1 while the settings menu is open: the game's pad input should be held neutral. */
int alngpu_overlay_captures_input(void);
/* Writes the virtual right stick (128 at rest), returns 1 for a camera-mode left click. */
int alngpu_camera_mouse(uint8_t *x, uint8_t *y);
/* While the right mouse button aims at the game image, returns the virtual tilt in degrees. */
int alngpu_guiding_mouse(float *yaw, float *pitch);
/* While the left mouse button is held over the game, returns the contact in normalized image coordinates. */
int alngpu_touch_mouse(float *x, float *y);
float alngpu_gyro_sensitivity(void);
float alngpu_touch_sensitivity(void);
/* The SDL gamepad buttons (bit N: button N) of the Options menu's controller shortcut; 0 when it is Off. */
uint32_t alngpu_options_shortcut_buttons(void);
/* The SDL scancode of the Visual Diagnostics shortcut; 0 when it is Off. */
int alngpu_visual_diag_key(void);
/* ALN_INPUT_LATENCY_TRACE=1: 1 when set; the SDL_GetTicksNS time of the newest host button or key press. */
int alngpu_latency_trace_enabled(void);
uint64_t alngpu_latency_press_ns(void);
#ifdef __cplusplus
}
#endif
#endif

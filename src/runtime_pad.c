/* libScePad on up to four SDL3 gamepads (pad handle N is player N), with a keyboard fallback for
 * player 1. SDL events are pumped by the window thread (gpu/shim/window.cpp); here state is only sampled.
 *
 * Keyboard layout: aln_keys.c holds the defaults; the launcher's bindings in tearaway.ini and then ALN_KEY_MAP
 * (see apply_button_map) change them. */
#define _GNU_SOURCE
#include "runtime.h"
#include "alngpu.h"
#include "aln_keys.h"
#include "aln_noclip_input.h"
#include "aln_options_shortcut.h"
#include "aln_pad_axes.h"
#include "aln_pad_diag.h"
#include "aln_pad_mapping.h"
#include "aln_sdl_compat.h"
#include "script_hook.h"
#include "tearaway_pad_prompts.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <math.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <SDL3/SDL.h>
#include <sys/stat.h>

#define ERR_INVALID_ARG ((int32_t)0x80920001)
#define ERR_INVALID_HANDLE ((int32_t)0x80920003)
#define ERR_ALREADY_OPENED ((int32_t)0x80920004)
#define ERR_NOT_INITIALIZED ((int32_t)0x80920005)
#define ERR_NO_HANDLE ((int32_t)0x80920008)
#define ERR_USER_NOT_LOGIN ((int32_t)0x809b0081)
#define MAX_PADS 4

enum {
    BTN_L3=0x2, BTN_R3=0x4, BTN_OPTIONS=0x8, BTN_UP=0x10, BTN_RIGHT=0x20, BTN_DOWN=0x40, BTN_LEFT=0x80,
    BTN_L2=0x100, BTN_R2=0x200, BTN_L1=0x400, BTN_R1=0x800, BTN_TRIANGLE=0x1000, BTN_CIRCLE=0x2000,
    BTN_CROSS=0x4000, BTN_SQUARE=0x8000, BTN_TOUCHPAD=0x100000,
};
enum { SWIPE_FINGER_MAX=123, STICK_DRAW_FINGER=124, MOUSE_DRAW_FINGER=126 };
typedef struct { uint16_t x, y; uint8_t id, reserve[3]; } PadTouch;
typedef struct {
    uint32_t buttons;
    uint8_t left_x, left_y, right_x, right_y;
    uint8_t l2, r2, analog_padding[2];
    float orientation[4], acceleration[3], angular_velocity[3];
    uint8_t touch_count, touch_reserve[3];
    uint32_t touch_held_time;
    PadTouch touches[2];
    uint8_t connected, pad0[3];
    uint64_t timestamp;
    uint8_t extension[16];
    uint8_t connected_count, reserve[2], unique_length, unique[12];
} PadData;
typedef struct {
    float pixel_density; uint16_t resolution_x, resolution_y;
    uint8_t dead_zone_left, dead_zone_right, connection_type, connected_count;
    uint8_t connected, pad[3];
    int32_t device_class;
    uint8_t reserve[8];
} ControllerInfo;
_Static_assert(sizeof(PadData)==120,"OrbisPadData layout");
_Static_assert(sizeof(PadTouch)==8,"OrbisPadTouch layout");
_Static_assert(__builtin_offsetof(PadData,touches)==60,"OrbisPadData touch offset");
_Static_assert(__builtin_offsetof(PadData,timestamp)==80,"OrbisPadData timestamp offset");
_Static_assert(sizeof(ControllerInfo)==28,"OrbisPadControllerInformation layout");

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_bool player_one_xbox;
static atomic_uint player_one_id;
static atomic_bool using_keys, mouse_camera;
static int initialized, sdl_ready;
static char keys_file[4200];
static size_t reads;
typedef struct {
    enum { SWIPE_READY, SWIPE_DRAWING, SWIPE_LIFT, SWIPE_WAIT_CENTER } phase;
    uint64_t started;
    float dx, dy;
    uint8_t finger;
    bool used_press, clicked;
} StickSwipe;
typedef struct {
    float x, y;
    uint64_t previous_us;
    uint8_t finger;
    bool engaged, touching;
} StickDraw;
typedef struct {
    float yaw, pitch;
    uint64_t drop_until;
    bool held;
} MouseTilt;
typedef struct {
    bool opened;
    int32_t user;
    SDL_Gamepad *gamepad;
    bool xbox;
    uint8_t connected_count;
    int hold_after_capture;
    AlnShortcutLatch options_shortcut;
    AlnNoClipReset noclip_reset;
    AlnPadDiag stick_diag;
    StickSwipe swipe;
    StickDraw draw;
    MouseTilt mouse;
    uint8_t mouse_finger;
    bool mouse_touching;
    float touch_start_x, touch_start_y;
    bool recenter_down;
    struct { float q[4]; uint64_t us; float yaw, pitch, roll, world_pitch; } motion; /* see sample_motion */
} PadSlot;
static PadSlot slots[MAX_PADS]; /* slots[N-1]: player N, pad handle N */

int runtime_pad_player_one_xbox(void) {
    return atomic_load_explicit(&player_one_xbox, memory_order_relaxed);
}

void runtime_pad_prompt_controller(uint32_t joystick_id) {
    if (joystick_id && joystick_id==atomic_load(&player_one_id)) atomic_store(&using_keys,false);
}

void runtime_pad_prompt_mouse(void) {
    atomic_store_explicit(&using_keys,true,memory_order_relaxed);
}

void runtime_pad_prompt_camera(int enabled) {
    atomic_store(&mouse_camera,enabled!=0);
}

TearawayPadPromptStyle runtime_pad_auto_prompts(void) {
    if (atomic_load(&using_keys) || !atomic_load(&player_one_id))
        return atomic_load(&mouse_camera) ? TEARAWAY_PAD_PROMPTS_KEYBOARD_CAMERA : TEARAWAY_PAD_PROMPTS_KEYBOARD;
    return runtime_pad_player_one_xbox() ? TEARAWAY_PAD_PROMPTS_XBOX : TEARAWAY_PAD_PROMPTS_PLAYSTATION;
}

static void (*diag_sink)(const char *line);
void runtime_pad_set_diag_sink(void (*sink)(const char *line)) { diag_sink=sink; }
static void diag_log(const char *line) {
    if (diag_sink) diag_sink(line);
    puts(line);
}
static const char *connection_name(SDL_JoystickConnectionState state) {
    return state==SDL_JOYSTICK_CONNECTION_WIRED ? "wired" : state==SDL_JOYSTICK_CONNECTION_WIRELESS ? "wireless" : NULL;
}
static void log_gamepad_connected(int slot, SDL_Gamepad *g, SDL_JoystickID id) {
    static bool context_logged;
    char line[320];
    if (!context_logged) {
        context_logged=true;
        const int version=SDL_GetVersion();
        snprintf(line,sizeof(line),"PadDiag: platform=%s, wine=%s, sdl=%d.%d.%d",SDL_GetPlatform(),
                 aln_running_under_wine() ? "yes" : "no",SDL_VERSIONNUM_MAJOR(version),SDL_VERSIONNUM_MINOR(version),SDL_VERSIONNUM_MICRO(version));
        diag_log(line);
    }
    const unsigned vendor=SDL_GetGamepadVendor(g), product=SDL_GetGamepadProduct(g);
    const SDL_GamepadType type=SDL_GetGamepadType(g);
    const AlnPadDiagInfo info={.player=slot+1,.name=SDL_GetGamepadName(g),
        .type=type==SDL_GAMEPAD_TYPE_UNKNOWN ? NULL : SDL_GetGamepadStringForType(type),
        .connection=connection_name(SDL_GetGamepadConnectionState(g)),
        .vendor=vendor,.product=product,.version=SDL_GetGamepadProductVersion(g),
        .virtual_device=SDL_IsJoystickVirtual(id),.steam_input=vendor==0x28de && product==0x11ff ? "yes" : NULL};
    aln_pad_diag_connect_line(&info,line,sizeof(line));
    diag_log(line);
}
static void log_stick_diag(int slot, AlnPadDiag *diag, AlnPadDiagVerdict verdict) {
    char line[384];
    aln_pad_diag_summary(diag,slot+1,line,sizeof(line));
    diag_log(line);
    aln_pad_diag_verdict_line(verdict,slot+1,diag->samples,line,sizeof(line));
    diag_log(line);
}
static uint64_t now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (uint64_t)t.tv_sec*1000000u+(uint64_t)t.tv_nsec/1000u; }
static uint8_t trigger(int16_t v) { int x=v>>7; return (uint8_t)(x<0 ? 0 : x>255 ? 255 : x); }
static uint16_t touch_axis(float v, int max) {
    return (uint16_t)(v<=0.0f ? 0 : v>=1.0f ? max : (int)(v*max+0.5f));
}
static void touch_contact(PadData *d, uint8_t finger, float x, float y) {
    d->touch_count=1;
    d->touches[0]=(PadTouch){.x=touch_axis(x,1919),.y=touch_axis(y,942),.id=finger};
}
static void touch_click(PadData *d, int right) {
    d->buttons|=BTN_TOUCHPAD;
    d->touch_count=1;
    d->touches[0]=(PadTouch){.x=right ? 1440 : 480,.y=471,.id=0};
}

/* A flick on a touchless pad draws one stroke. Always deliver both endpoints, even
 * across a slow frame or when the player releases the stick immediately. */
static void sample_stick_swipe(StickSwipe *s, PadData *d) {
    const bool held=(d->buttons & BTN_TOUCHPAD)!=0;
    const float x=((int)d->right_x-128)/128.0f, y=((int)d->right_y-128)/128.0f;
    const float length2=x*x+y*y;
    if (!held) s->used_press=false;
    if (s->phase==SWIPE_WAIT_CENTER && length2<=0.25f*0.25f) s->phase=SWIPE_READY;
    if (s->phase==SWIPE_READY && !held) {
        s->clicked=false;
        return;
    }
    d->right_x=d->right_y=128;
    d->buttons &= ~BTN_TOUCHPAD;
    if (s->phase==SWIPE_READY) {
        if (length2<0.55f*0.55f) {
            if (!s->used_press) {
                touch_click(d,0);
                s->clicked=true;
            }
            return;
        }
        const float length=sqrtf(length2);
        s->dx=x/length;
        s->dy=y/length;
        s->finger=(uint8_t)(s->finger%SWIPE_FINGER_MAX+1);
        s->used_press=true;
        s->started=0;
        s->phase=SWIPE_DRAWING;
        if (s->clicked) { /* lift the previous stationary contact before starting the stroke */
            s->clicked=false;
            return;
        }
    }
    if (s->phase==SWIPE_DRAWING) {
        if (!s->started) s->started=d->timestamp;
        const float progress=fminf(1.0f,(d->timestamp-s->started)/100000.0f);
        const float offset=(2.0f*progress-1.0f)*0.45f;
        touch_contact(d,s->finger,0.5f+s->dx*offset,0.5f+s->dy*offset);
        if (progress>=1.0f) s->phase=SWIPE_LIFT;
    } else if (s->phase==SWIPE_LIFT) {
        s->phase=SWIPE_WAIT_CENTER;
    }
}

static float tilt_stick(uint8_t v) {
    const float s=((float)v-128.0f)/127.0f;
    return s>0.15f ? (s-0.15f)/0.85f : s<-0.15f ? (s+0.15f)/0.85f : 0.0f;
}

/* Hold the left stick click, then View, to lay down a finger. Keep the left stick clicked and
 * release View to reposition between contacts. The old click and flick work without the modifier. */
static bool sample_stick_draw(StickDraw *draw, StickSwipe *swipe, PadData *d) {
    const uint32_t chord=BTN_L3|BTN_TOUCHPAD;
    const uint32_t held=d->buttons & chord;
    if (!draw->engaged) {
        if (held!=chord || swipe->phase==SWIPE_DRAWING || swipe->phase==SWIPE_LIFT) return false;
        draw->engaged=true;
        if (!draw->finger) draw->x=draw->y=0.5f;
        const bool lift_click=swipe->clicked;
        *swipe=(StickSwipe){.finger=swipe->finger};
        if (lift_click) {
            d->buttons &= ~chord;
            d->right_x=d->right_y=128;
            return true;
        }
    }
    d->buttons &= ~chord;
    if (!(held & BTN_L3)) {
        draw->touching=false;
        draw->previous_us=0;
        draw->engaged=held!=0; /* wait for View to be released so lifting never clicks */
        return true;
    }
    const float step=draw->previous_us
        ? fminf(0.05f,(d->timestamp-draw->previous_us)*1e-6f)*0.85f*alngpu_touch_sensitivity() : 0.0f;
    draw->previous_us=d->timestamp;
    draw->x=fminf(1.0f,fmaxf(0.0f,draw->x+tilt_stick(d->right_x)*step));
    draw->y=fminf(1.0f,fmaxf(0.0f,draw->y+tilt_stick(d->right_y)*step));
    d->right_x=d->right_y=128;
    if (held & BTN_TOUCHPAD) {
        if (!draw->touching) draw->finger=draw->finger==STICK_DRAW_FINGER ? STICK_DRAW_FINGER+1 : STICK_DRAW_FINGER;
        touch_contact(d,draw->finger,draw->x,draw->y);
        draw->touching=true;
    } else {
        draw->touching=false;
    }
    return true;
}

static bool gamepad_assigned(SDL_JoystickID id) {
    for (int i=0;i<MAX_PADS;++i) if (slots[i].gamepad && SDL_GetGamepadID(slots[i].gamepad)==id) return true;
    return false;
}
static int free_slot(void) {
    for (int i=0;i<MAX_PADS;++i) if (!slots[i].gamepad) return i;
    return -1;
}
/* The player's own mappings; SDL_GAMECONTROLLERCONFIG, which SDL reads at init, keeps priority over them. */
static void load_user_gamepad_mappings(void) {
    char path[4300], line[4500];
    if (!aln_gamepad_db_path(keys_file,path,sizeof(path)) || !SDL_GetPathInfo(path,NULL)) return;
    const int added=SDL_AddGamepadMappingsFromFile(path);
    if (added<0) snprintf(line,sizeof(line),"Runtime: gamepad mappings not read from %s: %s",path,SDL_GetError());
    else snprintf(line,sizeof(line),"Runtime: %d gamepad mappings read from %s",added,path);
    diag_log(line);
}
/* Says once per connection which joysticks SDL lists but cannot offer as gamepads. */
static void log_unmapped_joysticks(void) {
    static AlnUnmappedSeen seen;
    int count=0;
    SDL_JoystickID *ids=SDL_GetJoysticks(&count);
    aln_unmapped_forget_absent(&seen,ids,ids ? (size_t)count : 0);
    for (int j=0;ids && j<count;++j) {
        if (SDL_IsGamepad(ids[j]) || !aln_unmapped_first_sight(&seen,ids[j])) continue;
        char guid[33], line[384];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(ids[j]),guid,sizeof(guid));
        aln_unmapped_line(SDL_GetJoystickNameForID(ids[j]),guid,SDL_GetJoystickVendorForID(ids[j]),SDL_GetJoystickProductForID(ids[j]),line,sizeof(line));
        diag_log(line);
    }
    SDL_free(ids);
}
/* Gives new gamepads, in SDL's order, the lowest slots without one; called under lock. A disconnected
 * gamepad frees its slot, but the player stays logged in, as on the PS4. */
static void refresh_gamepads(void) {
    if (!sdl_ready) {
        if (!SDL_WasInit(SDL_INIT_GAMEPAD)) aln_prepare_sdl_gamepad();
        sdl_ready = SDL_WasInit(SDL_INIT_GAMEPAD) ? 1 : SDL_InitSubSystem(SDL_INIT_GAMEPAD) ? 1 : -1;
        if (sdl_ready>0) load_user_gamepad_mappings();
    }
    if (sdl_ready<0) return;
    for (int i=0;i<MAX_PADS;++i) {
        if (!slots[i].gamepad || SDL_GamepadConnected(slots[i].gamepad)) continue;
        printf("Runtime: gamepad %d disconnected\n",i+1);
        SDL_CloseGamepad(slots[i].gamepad);
        slots[i].gamepad=NULL;
        if (i==0) {
            atomic_store(&player_one_id,0);
            atomic_store_explicit(&player_one_xbox, false, memory_order_relaxed);
        }
        slots[i].swipe=(StickSwipe){0};
        slots[i].draw=(StickDraw){0};
        memset(&slots[i].motion,0,sizeof(slots[i].motion));
        slots[i].motion.q[3]=1.0f;
        slots[i].options_shortcut=(AlnShortcutLatch){0};
        aln_noclip_reset_init(&slots[i].noclip_reset);
        aln_pad_diag_reset(&slots[i].stick_diag);
    }
    static uint64_t last_scan, last_unmapped_scan;
    const uint64_t now=now_us();
    if (!last_unmapped_scan || now-last_unmapped_scan>=250000) {
        last_unmapped_scan=now;
        log_unmapped_joysticks();
    }
    if (free_slot()<0 || (last_scan && now-last_scan<250000)) return;
    last_scan=now;
    int count=0;
    SDL_JoystickID *ids=SDL_GetGamepads(&count);
    for (int j=0;ids && j<count && free_slot()>=0;++j) {
        if (gamepad_assigned(ids[j])) continue;
        SDL_Gamepad *g=SDL_OpenGamepad(ids[j]);
        if (!g) continue;
        const int slot=free_slot();
        slots[slot].gamepad=g;
        const SDL_GamepadType type=SDL_GetGamepadType(g);
        slots[slot].xbox=type==SDL_GAMEPAD_TYPE_XBOX360 || type==SDL_GAMEPAD_TYPE_XBOXONE;
        if (slot==0) {
            atomic_store_explicit(&player_one_xbox,slots[slot].xbox,memory_order_relaxed);
            atomic_store(&player_one_id,ids[j]);
        }
        /* SDL reports only the sensors that are enabled. */
        const bool gyro=SDL_GamepadHasSensor(g,SDL_SENSOR_GYRO) && SDL_SetGamepadSensorEnabled(g,SDL_SENSOR_GYRO,true);
        if (SDL_GamepadHasSensor(g,SDL_SENSOR_ACCEL)) SDL_SetGamepadSensorEnabled(g,SDL_SENSOR_ACCEL,true);
        memset(&slots[slot].motion,0,sizeof(slots[slot].motion));
        slots[slot].motion.q[3]=1.0f;
        slots[slot].recenter_down=false;
        printf("Runtime: gamepad %d motion: %s\n",slot+1,gyro ? "gyro" :
               slots[slot].xbox ? "none, LT + right stick tilts world, RT + right stick aims light" :
               "none, right stick aims while L2/R2 is held");
        slots[slot].options_shortcut=(AlnShortcutLatch){0};
        aln_noclip_reset_init(&slots[slot].noclip_reset);
        ++slots[slot].connected_count;
        const unsigned vendor=SDL_GetGamepadVendor(g), product=SDL_GetGamepadProduct(g);
        printf("Runtime: gamepad %d connected: %s (%04x:%04x%s)\n",slot+1,SDL_GetGamepadName(g),vendor,product,
               vendor==0x28de && product==0x11ff ? ", Steam Input virtual gamepad" : "");
        log_gamepad_connected(slot,g,ids[j]);
        runtime_user_login(slot+1);
    }
    SDL_free(ids);
}
/* Button sources: a host button or key and the PS4 button it presses. The defaults below can be
 * changed per PS4 button with ALN_PAD_MAP (gamepad) and ALN_KEY_MAP (keyboard), e.g.
 * ALN_KEY_MAP="cross=Q,square=Left Shift" or ALN_PAD_MAP="cross=b,circle=a": comma-separated
 * <ps4 button>=<SDL key or gamepad button name>. A mapped PS4 button loses its default sources.
 * Sticks and the touchpad keys are set by the launcher only. */
static const struct { const char *name; uint32_t ps; } ps_names[]={
    {"cross",BTN_CROSS}, {"circle",BTN_CIRCLE}, {"square",BTN_SQUARE}, {"triangle",BTN_TRIANGLE},
    {"l1",BTN_L1}, {"r1",BTN_R1}, {"l2",BTN_L2}, {"r2",BTN_R2}, {"l3",BTN_L3}, {"r3",BTN_R3},
    {"options",BTN_OPTIONS}, {"touchpad",BTN_TOUCHPAD},
    {"up",BTN_UP}, {"down",BTN_DOWN}, {"left",BTN_LEFT}, {"right",BTN_RIGHT},
};
typedef struct { int source; uint32_t ps; } ButtonSource;
typedef struct { ButtonSource entries[48]; size_t count; } ButtonMap;
static ButtonMap pad_map={{
    {SDL_GAMEPAD_BUTTON_SOUTH,BTN_CROSS}, {SDL_GAMEPAD_BUTTON_EAST,BTN_CIRCLE},
    {SDL_GAMEPAD_BUTTON_WEST,BTN_SQUARE}, {SDL_GAMEPAD_BUTTON_NORTH,BTN_TRIANGLE},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,BTN_L1}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,BTN_R1},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK,BTN_L3}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK,BTN_R3},
    {SDL_GAMEPAD_BUTTON_START,BTN_OPTIONS}, {SDL_GAMEPAD_BUTTON_BACK,BTN_TOUCHPAD},
    {SDL_GAMEPAD_BUTTON_TOUCHPAD,BTN_TOUCHPAD},
    {SDL_GAMEPAD_BUTTON_DPAD_UP,BTN_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN,BTN_DOWN},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT,BTN_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT,BTN_RIGHT},
},15};
static ButtonMap xbox_map, key_map;
static AlnKeyMap keys, prompt_keys;

static const struct { AlnKeyAction action; uint32_t ps; } key_buttons[]={
    {ALN_KEY_CROSS,BTN_CROSS}, {ALN_KEY_CIRCLE,BTN_CIRCLE}, {ALN_KEY_SQUARE,BTN_SQUARE}, {ALN_KEY_TRIANGLE,BTN_TRIANGLE},
    {ALN_KEY_L1,BTN_L1}, {ALN_KEY_R1,BTN_R1}, {ALN_KEY_L2,BTN_L2}, {ALN_KEY_R2,BTN_R2},
    {ALN_KEY_L3,BTN_L3}, {ALN_KEY_R3,BTN_R3}, {ALN_KEY_OPTIONS,BTN_OPTIONS},
    {ALN_KEY_DPAD_UP,BTN_UP}, {ALN_KEY_DPAD_DOWN,BTN_DOWN}, {ALN_KEY_DPAD_LEFT,BTN_LEFT}, {ALN_KEY_DPAD_RIGHT,BTN_RIGHT},
};
static void load_key_map(void) {
    aln_keys_load(keys_file,&keys);
    key_map.count=0;
    for (size_t i=0;i<sizeof(key_buttons)/sizeof(*key_buttons);++i)
        key_map.entries[key_map.count++]=(ButtonSource){keys.scancode[key_buttons[i].action],key_buttons[i].ps};
}

static char *trim(char *text) {
    while (*text==' ' || *text=='\t') ++text;
    char *end=text+strlen(text);
    while (end>text && (end[-1]==' ' || end[-1]=='\t' || end[-1]=='\r' || end[-1]=='\n')) *--end=0;
    return text;
}

/* Applies a ALN_PAD_MAP/ALN_KEY_MAP value; returns how many entries were used. Bad entries are
 * logged and skipped, so their PS4 button keeps its default. */
static int apply_button_map(ButtonMap *map, const char *spec, bool keyboard) {
    if (!spec || !*spec) return 0;
    char copy[1024];
    snprintf(copy,sizeof(copy),"%s",spec);
    int used=0;
    char *entry=copy;
    while (entry) {
        char *next=strchr(entry,',');
        if (next) *next++=0;
        char *eq=strchr(entry,'=');
        if (!eq) {
            if (*trim(entry)) printf("Runtime: pad map: ignored '%s' (expected button=name)\n",trim(entry));
            entry=next;
            continue;
        }
        *eq=0;
        const char *button=trim(entry), *name=trim(eq+1);
        entry=next;
        uint32_t ps=0;
        for (size_t i=0;i<sizeof(ps_names)/sizeof(*ps_names);++i) if (!SDL_strcasecmp(button,ps_names[i].name)) ps=ps_names[i].ps;
        const int source=!*name ? -1 : keyboard ? (int)SDL_GetScancodeFromName(name) : (int)SDL_GetGamepadButtonFromString(name);
        if (!ps || source<=(keyboard ? (int)SDL_SCANCODE_UNKNOWN : (int)SDL_GAMEPAD_BUTTON_INVALID)) {
            printf("Runtime: pad map: ignored '%s=%s'\n",button,name);
            continue;
        }
        size_t kept=0;
        for (size_t i=0;i<map->count;++i) if (map->entries[i].ps!=ps) map->entries[kept++]=map->entries[i];
        map->count=kept;
        if (map->count<sizeof(map->entries)/sizeof(*map->entries)) map->entries[map->count++]=(ButtonSource){source,ps};
        ++used;
    }
    return used;
}

static void load_button_maps(void) {
    static bool loaded;
    if (loaded) return;
    loaded=true;
    load_key_map();
    /* Keep the left thumb on the stick while bouncing on drums. User remaps win. */
    xbox_map=pad_map;
    apply_button_map(&xbox_map,"touchpad=rightshoulder,r1=back",false);
    apply_button_map(&xbox_map,getenv("ALN_PAD_MAP"),false);
    const int pad=apply_button_map(&pad_map,getenv("ALN_PAD_MAP"),false);
    const int changes=apply_button_map(&key_map,getenv("ALN_KEY_MAP"),true);
    if (pad || changes) printf("Runtime: pad map: %d gamepad and %d keyboard buttons remapped\n",pad,changes);
    prompt_keys=keys;
    for (size_t i=0;i<key_map.count;++i) {
        const ButtonSource source=key_map.entries[i];
        if (source.ps==BTN_TOUCHPAD) prompt_keys.scancode[ALN_KEY_TOUCHPAD_LEFT]=source.source;
        for (size_t j=0;j<sizeof(key_buttons)/sizeof(*key_buttons);++j)
            if (source.ps==key_buttons[j].ps) prompt_keys.scancode[key_buttons[j].action]=source.source;
    }
}

void runtime_pad_set_settings(const char *settings_file) {
    snprintf(keys_file,sizeof(keys_file),"%s",settings_file ? settings_file : "");
    load_button_maps(); /* Publish immutable bindings before the window and game threads start. */
}

const AlnKeyMap *runtime_pad_prompt_bindings(void) { return &prompt_keys; }

void runtime_pad_prompt_keyboard(int scancode) {
    if (scancode<=SDL_SCANCODE_UNKNOWN) return;
    for (int i=0;i<ALN_KEY_FIRST_HOTKEY;++i) {
        if (prompt_keys.scancode[i]==scancode || (i==ALN_KEY_TOUCHPAD_LEFT && keys.scancode[i]==scancode)) {
            atomic_store(&using_keys,true);
            return;
        }
    }
}

static uint32_t gamepad_buttons(int slot, uint32_t hidden) {
    const ButtonMap *map=slots[slot].xbox ? &xbox_map : &pad_map;
    uint32_t buttons=0;
    for (size_t i=0;i<map->count;++i) {
        const int source=map->entries[i].source;
        if (source>=0 && source<32 && (hidden & ALN_PAD_BIT(source))) continue;
        if (SDL_GetGamepadButton(slots[slot].gamepad,(SDL_GamepadButton)source)) buttons|=map->entries[i].ps;
    }
    return buttons;
}

/* Player 1 is always connected: the keyboard stands in for a missing gamepad. */
static bool slot_connected(int slot) { return slot==0 || slots[slot].gamepad; }

int runtime_pad_slot_human(int slot) {
    if (slot==0) return 1;
    return slot>0 && slot<MAX_PADS && slots[slot].gamepad;
}
/* The Options menu's controller shortcut belongs to the menu: the gamepad buttons of this controller the game must not see. */
static uint32_t options_shortcut_hidden(int slot, SDL_Gamepad *g) {
    const uint32_t shortcut=alngpu_options_shortcut_buttons();
    uint32_t held=0;
    for (int button=0;button<32;++button)
        if ((shortcut & ALN_PAD_BIT(button)) && SDL_GetGamepadButton(g,(SDL_GamepadButton)button)) held|=ALN_PAD_BIT(button);
    return aln_options_shortcut_hide(&slots[slot].options_shortcut,shortcut,held);
}
static void sample_host(int slot, PadData *d) {
    memset(d,0,sizeof(*d));
    d->left_x=d->left_y=d->right_x=d->right_y=128;
    d->orientation[3]=1.0f;
    d->timestamp=now_us();
    refresh_gamepads();
    SDL_Gamepad *g=slots[slot].gamepad;
    d->connected=slot_connected(slot);
    d->connected_count=slots[slot].connected_count ? slots[slot].connected_count : d->connected;
    uint32_t hidden=g ? options_shortcut_hidden(slot,g) : 0;
    if (alngpu_overlay_captures_input()) {
        slots[slot].swipe=(StickSwipe){0};
        slots[slot].draw=(StickDraw){0};
        return;
    }
    const bool *k=slot==0 && SDL_WasInit(SDL_INIT_VIDEO) ? SDL_GetKeyboardState(NULL) : NULL;
    load_button_maps();
    /* Player 1 asks for No Clip's manual ground reset; only the accepted LB + RB chord is kept from the game. */
    if (slot==0 && !slots[slot].hold_after_capture) {
        uint32_t lb_rb=0;
        if (g) {
            if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) lb_rb|=1u<<SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
            if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) lb_rb|=1u<<SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        }
        const bool chord=(lb_rb & ALN_NOCLIP_RESET_BUTTONS)==ALN_NOCLIP_RESET_BUTTONS;
        const bool home=k && k[SDL_SCANCODE_HOME] && alngpu_visual_diag_key()!=SDL_SCANCODE_HOME;
        if (aln_noclip_reset_pressed(&slots[slot].noclip_reset,lb_rb,home) && script_noclip_request_ground_reset() && chord)
            slots[slot].noclip_reset.hide_chord=true;
        if (!(lb_rb & ALN_NOCLIP_RESET_BUTTONS)) slots[slot].noclip_reset.hide_chord=false;
        if (slots[slot].noclip_reset.hide_chord) hidden|=lb_rb & ALN_NOCLIP_RESET_BUTTONS;
    }
    if (g) {
        d->buttons=gamepad_buttons(slot,hidden);
        const uint32_t mapped=d->buttons;
        const int16_t host_x=SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTX), host_y=SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTY);
        d->left_x=aln_stick_axis(host_x); d->left_y=aln_stick_axis(host_y);
        const AlnPadDiagVerdict verdict=aln_pad_diag_sample(&slots[slot].stick_diag,host_x,host_y,d->left_x,d->left_y);
        if (verdict!=ALN_PAD_DIAG_NONE) log_stick_diag(slot,&slots[slot].stick_diag,verdict);
        d->right_x=aln_stick_axis(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_RIGHTX)); d->right_y=aln_stick_axis(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_RIGHTY));
        d->l2=trigger(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)); d->r2=trigger(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
        if (d->l2>30) d->buttons|=BTN_L2;
        if (d->r2>30) d->buttons|=BTN_R2;
        if (mapped & BTN_L2) d->l2=255;
        if (mapped & BTN_R2) d->r2=255;
        if (SDL_GetNumGamepadTouchpads(g)>0) {
            const int fingers=SDL_GetNumGamepadTouchpadFingers(g,0);
            for (int finger=0;finger<fingers && d->touch_count<2;++finger) {
                bool down=false;
                float x=0, y=0;
                if (SDL_GetGamepadTouchpadFinger(g,0,finger,&down,&x,&y,NULL) && down) {
                    d->touches[d->touch_count++]=(PadTouch){.x=touch_axis(x,1919),
                        .y=touch_axis(y,942),.id=(uint8_t)finger};
                }
            }
            if ((d->buttons & BTN_TOUCHPAD) && !d->touch_count) touch_click(d,0);
        } else if (!slots[slot].hold_after_capture && !sample_stick_draw(&slots[slot].draw,&slots[slot].swipe,d)) {
            sample_stick_swipe(&slots[slot].swipe,d);
        }
    }
    if (slot==0 && !slots[slot].hold_after_capture) {
        uint8_t x, y;
        if (alngpu_camera_mouse(&x,&y)) d->buttons|=BTN_CROSS;
        /* Physical stick gestures take priority, and the keyboard can still override either axis. */
        if (d->right_x==128 && d->right_y==128 && !d->touch_count &&
            !slots[slot].draw.engaged && slots[slot].swipe.phase==SWIPE_READY) {
            d->right_x=x;
            d->right_y=y;
        }
    }
    /* The keyboard works with or without a gamepad: its buttons add to the pad's, and a stick
     * follows the keys only while one of them is held. */
    if (!k) return;
    for (size_t i=0;i<key_map.count;++i) if (k[key_map.entries[i].source]) d->buttons|=key_map.entries[i].ps;
    if (k[keys.scancode[ALN_KEY_TOUCHPAD_LEFT]]) touch_click(d,0);
    if ((d->buttons & BTN_TOUCHPAD) && !d->touch_count) touch_click(d,0); /* a remapped touchpad key */
    if (k[keys.scancode[ALN_KEY_TOUCHPAD_RIGHT]]) touch_click(d,1);
    if (d->buttons & BTN_L2) d->l2=255;
    if (d->buttons & BTN_R2) d->r2=255;
    aln_key_axis(&d->left_x,k[keys.scancode[ALN_KEY_LEFT_STICK_LEFT]],k[keys.scancode[ALN_KEY_LEFT_STICK_RIGHT]]);
    aln_key_axis(&d->left_y,k[keys.scancode[ALN_KEY_LEFT_STICK_UP]],k[keys.scancode[ALN_KEY_LEFT_STICK_DOWN]]);
    aln_key_axis(&d->right_x,k[keys.scancode[ALN_KEY_RIGHT_STICK_LEFT]],k[keys.scancode[ALN_KEY_RIGHT_STICK_RIGHT]]);
    aln_key_axis(&d->right_y,k[keys.scancode[ALN_KEY_RIGHT_STICK_UP]],k[keys.scancode[ALN_KEY_RIGHT_STICK_DOWN]]);
}

/* ALN_PAD_FILE=<file>: scripted input for automated runs. The file holds whitespace-separated
 * tokens, re-read when it changes: button names (cross circle square triangle l1 r1 l2 r2 l3 r3
 * options touchpad touchpad_left touchpad_right up down left right) are held while listed;
 * touchpad defaults to a left-side click; lx= ly= rx= ry= (0..255) override
 * the sticks; yaw= pitch= (degrees) tilt the controller for motion aiming. An empty file releases everything. */
static struct { uint32_t buttons; int stick[4]; int touch_side; int tilted; float yaw, pitch; } injected={0,{-1,-1,-1,-1},-1,0,0,0};
static int replay_armed;      /* 1 while a ALN_PAD_REPLAY recording plays, 2 once it ended */
static uint64_t replay_start; /* 0: (re)start at the next sample */
static void read_inject(void) {
    static const char *path; static int checked; static uint64_t last_check; static struct timespec mtime;
    if (!checked) { path=getenv("ALN_PAD_FILE"); checked=1; }
    if (!path || !*path) return;
    uint64_t now=now_us();
    if (now-last_check<20000) return;
    last_check=now;
    struct stat st;
    if (stat(path,&st)!=0) return;
#ifdef _WIN32
    /* Whole-second mtimes: the size tells two edits within a second apart. */
    if (st.st_mtime==mtime.tv_sec && st.st_size==mtime.tv_nsec) return;
    mtime=(struct timespec){st.st_mtime,(long)st.st_size};
#else
    if (st.st_mtim.tv_sec==mtime.tv_sec && st.st_mtim.tv_nsec==mtime.tv_nsec) return;
    mtime=st.st_mtim;
#endif
    FILE *f=fopen(path,"r");
    if (!f) return;
    static const char *sticks[]={"lx=","ly=","rx=","ry="};
    injected.buttons=0;
    injected.touch_side=-1;
    injected.tilted=0; injected.yaw=injected.pitch=0;
    for (int i=0;i<4;++i) injected.stick[i]=-1;
    char token[64];
    while (fscanf(f,"%63s",token)==1) {
        if (!strcmp(token,"replay") && replay_armed!=1) { replay_armed=1; replay_start=0; } /* ALN_PAD_REPLAY */
        if (!strcmp(token,"touchpad_left") || !strcmp(token,"touchpad_right")) {
            injected.buttons|=BTN_TOUCHPAD;
            injected.touch_side=!strcmp(token,"touchpad_right");
        }
        for (size_t i=0;i<sizeof(ps_names)/sizeof(*ps_names);++i) if (!strcmp(token,ps_names[i].name)) injected.buttons|=ps_names[i].ps;
        for (int i=0;i<4;++i) if (!strncmp(token,sticks[i],3)) { int v=atoi(token+3); injected.stick[i]=v<0 ? 0 : v>255 ? 255 : v; }
        if (!strncmp(token,"yaw=",4)) { injected.yaw=(float)atof(token+4); injected.tilted=1; }
        if (!strncmp(token,"pitch=",6)) { injected.pitch=(float)atof(token+6); injected.tilted=1; }
    }
    fclose(f);
    printf("Runtime: pad file: buttons 0x%x sticks %d %d %d %d\n",injected.buttons,
           injected.stick[0],injected.stick[1],injected.stick[2],injected.stick[3]);
}
/* ALN_PAD_RECORD=<file>: F9 starts and stops recording the pad state (gamepad or keyboard) with
 * the time since F9; ALN_PAD_REPLAY=<file> plays such a recording back, started by the token
 * "replay" in ALN_PAD_FILE (scripted tests repeat a route the player ran once). Lines: ms buttons
 * lx ly rx ry l2 r2, written when the state changes. */
typedef struct { uint32_t ms, buttons; uint8_t axes[4], l2, r2; } PadSample;
static FILE *record_file;
static uint64_t record_start;
static PadSample record_last;
static void record_sample(const PadData *d) {
    static const char *path; static int checked, f9_was_down;
    if (!checked) { path=getenv("ALN_PAD_RECORD"); checked=1; }
    if (!path || !*path || !sdl_ready) return;
    const bool *k=SDL_GetKeyboardState(NULL);
    const int f9=k && k[SDL_SCANCODE_F9];
    if (f9 && !f9_was_down) {
        if (record_file) {
            fclose(record_file); record_file=NULL;
            printf("Runtime: pad recording stopped (%s)\n",path);
        } else if ((record_file=fopen(path,"w"))) {
            record_start=now_us();
            memset(&record_last,0xff,sizeof(record_last));
            printf("Runtime: pad recording started (%s, F9 stops)\n",path);
        }
    }
    f9_was_down=f9;
    if (!record_file) return;
    PadSample s={(uint32_t)((now_us()-record_start)/1000),d->buttons,
                 {d->left_x,d->left_y,d->right_x,d->right_y},d->l2,d->r2};
    if (s.buttons==record_last.buttons && !memcmp(s.axes,record_last.axes,4) &&
        s.l2==record_last.l2 && s.r2==record_last.r2) return;
    record_last=s;
    fprintf(record_file,"%u %u %u %u %u %u %u %u\n",s.ms,s.buttons,s.axes[0],s.axes[1],s.axes[2],
            s.axes[3],s.l2,s.r2);
    fflush(record_file);
}
static PadSample *replay; static size_t replay_count, replay_next;
static void replay_sample(PadData *d) {
    if (!replay_armed) return;
    if (!replay_start) {
        static int loaded;
        if (!loaded) {
            loaded=1;
            const char *path=getenv("ALN_PAD_REPLAY");
            FILE *f=path ? fopen(path,"r") : NULL;
            PadSample s; unsigned v[8]; size_t cap=0;
            while (f && fscanf(f,"%u %u %u %u %u %u %u %u",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7])==8) {
                s=(PadSample){v[0],v[1],{(uint8_t)v[2],(uint8_t)v[3],(uint8_t)v[4],(uint8_t)v[5]},(uint8_t)v[6],(uint8_t)v[7]};
                if (replay_count==cap && !(replay=realloc(replay,(cap=cap ? cap*2 : 1024)*sizeof(*replay)))) break;
                replay[replay_count++]=s;
            }
            if (f) fclose(f);
            printf("Runtime: pad replay of %zu samples from %s\n",replay_count,path ? path : "(unset)");
        }
        replay_start=now_us();
        replay_next=0;
    }
    const uint32_t ms=(uint32_t)((now_us()-replay_start)/1000);
    while (replay_next<replay_count && replay[replay_next].ms<=ms) ++replay_next;
    if (!replay_next) return;
    if (replay_next==replay_count && ms>replay[replay_count-1].ms+500) {
        if (replay_armed==1) { puts("Runtime: pad replay finished"); replay_armed=2; }
        return;
    }
    const PadSample *s=&replay[replay_next-1];
    d->buttons=s->buttons;
    d->left_x=s->axes[0]; d->left_y=s->axes[1]; d->right_x=s->axes[2]; d->right_y=s->axes[3];
    d->l2=s->l2; d->r2=s->r2;
}
/* Buttons of player 1's gamepad and keyboard as mapped, even while the overlay holds the game neutral. */
static uint32_t host_buttons(void) {
    uint32_t buttons=0;
    load_button_maps();
    refresh_gamepads();
    if (slots[0].gamepad) buttons=gamepad_buttons(0,0);
    const bool *k=SDL_WasInit(SDL_INIT_VIDEO) ? SDL_GetKeyboardState(NULL) : NULL;
    if (k) for (size_t i=0;i<key_map.count;++i) if (k[key_map.entries[i].source]) buttons|=key_map.entries[i].ps;
    return buttons;
}
/* Buttons for the port's save list (sceSaveDataDialog), polled by the overlay every frame while
 * it is open: the game stops reading the pad during the dialog. Gamepad and keyboard as mapped,
 * scripted input, and the left stick as up/down. */
static uint32_t list_buttons(void) {
    pthread_mutex_lock(&lock);
    read_inject();
    uint32_t buttons=host_buttons()|injected.buttons;
    SDL_Gamepad *g=slots[0].gamepad;
    if (g) {
        const int y=SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTY);
        if (y<-16000) buttons|=BTN_UP;
        else if (y>16000) buttons|=BTN_DOWN;
    }
    if (injected.stick[1]>=0 && injected.stick[1]<64) buttons|=BTN_UP;
    else if (injected.stick[1]>192) buttons|=BTN_DOWN;
    pthread_mutex_unlock(&lock);
    return buttons;
}
static void sample_player1_scripts(PadData *d) {
    record_sample(d);
    read_inject();
    replay_sample(d);
    d->buttons|=injected.buttons;
    if (injected.buttons & BTN_L2) d->l2=255;
    if (injected.buttons & BTN_R2) d->r2=255;
    uint8_t *axes[4]={&d->left_x,&d->left_y,&d->right_x,&d->right_y};
    for (int i=0;i<4;++i) if (injected.stick[i]>=0) *axes[i]=(uint8_t)injected.stick[i];
    // Let ALN_PAD_FILE exercise the same L3 + RB drawing gesture as an Xbox pad.
    static StickDraw draw;
    static StickSwipe swipe;
    const uint32_t chord=BTN_L3|BTN_TOUCHPAD;
    if ((draw.engaged || (injected.buttons & chord)==chord) &&
        sample_stick_draw(&draw,&swipe,d)) return;
    if (injected.touch_side>=0) touch_click(d,injected.touch_side);
    else if ((d->buttons & BTN_TOUCHPAD) && !d->touch_count) touch_click(d,0);
}

/* Motion (Tearaway aims its Guiding Light by tilting the controller). libScePad and SDL share the axes: x right,
 * y up, z toward the player; acceleration in G, angular velocity in rad/s. */
static void set_tilt(PadData *d, float yaw, float pitch) {
    /* Orientation quaternion (x,y,z,w) = yaw about Y times pitch about X; degrees, positive = left / up. */
    const float y=yaw*0.00872665f, p=pitch*0.00872665f /* half angle in radians */;
    const float sy=sinf(y), cy=cosf(y), sp=sinf(p), cp=cosf(p);
    const float x=cy*sp, qy=sy*cp, z=-sy*sp, w=cy*cp;
    d->orientation[0]=x; d->orientation[1]=qy; d->orientation[2]=z; d->orientation[3]=w;
    /* Gravity in the pad's frame (second row of the rotation): a still pad reads 1 G, never free fall. */
    d->acceleration[0]=2*(x*qy+w*z); d->acceleration[1]=1-2*(x*x+z*z); d->acceleration[2]=2*(qy*z-w*x);
}
static void set_world_tilt(PadData *d, float roll, float pitch) {
    /* Roll about Z supplies lateral gravity, which the world-tilt scenes read. */
    const float r=roll*0.00872665f, p=pitch*0.00872665f;
    const float sr=sinf(r), cr=cosf(r), sp=sinf(p), cp=cosf(p);
    const float x=cr*sp, y=sr*sp, z=sr*cp, w=cr*cp;
    d->orientation[0]=x; d->orientation[1]=y; d->orientation[2]=z; d->orientation[3]=w;
    d->acceleration[0]=2*(x*y+w*z); d->acceleration[1]=1-2*(x*x+z*z); d->acceleration[2]=2*(y*z-w*x);
}
static bool sample_guiding_mouse(PadSlot *s, PadData *d) {
    float yaw, pitch;
    if (alngpu_guiding_mouse(&yaw,&pitch)) {
        d->buttons|=BTN_R2;
        if (!s->hold_after_capture) {
            d->r2=255;
            s->mouse=(MouseTilt){.yaw=yaw,.pitch=pitch,.held=true};
            set_tilt(d,yaw,pitch);
        }
        return true;
    }
    if (s->mouse.held) {
        s->mouse.held=false;
        // The game reads the aim as it drops a stamp when R2 is released.
        s->mouse.drop_until=d->timestamp+80000;
    }
    if (d->timestamp>=s->mouse.drop_until || (d->buttons & (BTN_L2|BTN_R2))) return false;
    set_tilt(d,s->mouse.yaw,s->mouse.pitch);
    return true;
}

static void sample_mouse_touch(PadSlot *s, PadData *d) {
    float x, y;
    if (s->hold_after_capture || d->touch_count || !alngpu_touch_mouse(&x,&y)) {
        s->mouse_touching=false;
        return;
    }
    if (!s->mouse_touching) {
        s->mouse_finger=s->mouse_finger==MOUSE_DRAW_FINGER ? MOUSE_DRAW_FINGER+1 : MOUSE_DRAW_FINGER;
        s->touch_start_x=x;
        s->touch_start_y=y;
    }
    // Scale movement around the first contact so taps still land under the pointer.
    const float gain=alngpu_touch_sensitivity();
    if (gain!=1.0f) {
        x=s->touch_start_x+(x-s->touch_start_x)*gain;
        y=s->touch_start_y+(y-s->touch_start_y)*gain;
    }
    touch_contact(d,s->mouse_finger,x,y);
    s->mouse_touching=true;
}
/* A gyro (DS4, DualSense, Switch Pro) is integrated since scePadResetOrientation. On Xbox without motion,
 * LT + right stick rolls/pitches the world without activating the light; RT + right stick aims the light.
 * Other pads without motion and the keyboard retain the L2/R2 aiming fallback. The photo view reads the
 * absolute attitude even when the light has its own new center. */
static void sample_motion(int slot, PadData *d) {
    PadSlot *s=&slots[slot];
    const uint64_t now=d->timestamp;
    float dt=s->motion.us ? (float)(now-s->motion.us)*1e-6f : 0.0f;
    if (dt>0.1f) dt=0.1f;
    s->motion.us=now;
    const bool up=(d->buttons & BTN_UP)!=0;
    const bool recenter=up && !s->recenter_down && !s->hold_after_capture;
    s->recenter_down=up;
    if (slot==0) {
        if (injected.tilted) {
            s->mouse=(MouseTilt){0};
            set_tilt(d,injected.yaw,injected.pitch);
            return;
        }
        if (sample_guiding_mouse(s,d)) return;
    }
    SDL_Gamepad *g=s->gamepad;
    float gyro[3], accel[3];
    if (g && SDL_GamepadSensorEnabled(g,SDL_SENSOR_GYRO) && SDL_GetGamepadSensorData(g,SDL_SENSOR_GYRO,gyro,3)) {
        const float gain=alngpu_gyro_sensitivity();
        for (int i=0;i<3;++i) gyro[i]*=gain;
        float *q=s->motion.q;
        /* Pass D-pad Up through to the game, and zero roll as well as aim on the press only. */
        if (recenter) {
            q[0]=q[1]=q[2]=0.0f;
            q[3]=1.0f;
            dt=0.0f;
        }
        const float h=0.5f*dt, x=q[0], y=q[1], z=q[2], w=q[3]; /* q' = q + q*(gyro,0)*dt/2, body rates */
        q[0]+=h*( w*gyro[0]+y*gyro[2]-z*gyro[1]);
        q[1]+=h*( w*gyro[1]+z*gyro[0]-x*gyro[2]);
        q[2]+=h*( w*gyro[2]+x*gyro[1]-y*gyro[0]);
        q[3]+=h*(-x*gyro[0]-y*gyro[1]-z*gyro[2]);
        const float n=sqrtf(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
        for (int i=0;i<4;++i) q[i]=n>0 ? q[i]/n : (i==3);
        memcpy(d->orientation,q,sizeof(d->orientation));
        memcpy(d->angular_velocity,gyro,sizeof(gyro));
        if (SDL_GamepadSensorEnabled(g,SDL_SENSOR_ACCEL) && SDL_GetGamepadSensorData(g,SDL_SENSOR_ACCEL,accel,3))
            for (int i=0;i<3;++i) d->acceleration[i]=accel[i]/SDL_STANDARD_GRAVITY;
        return;
    }
    const bool xbox_world_tilt=s->xbox && g && trigger(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFT_TRIGGER))>30;
    if (xbox_world_tilt) {
        const float roll=s->motion.roll, pitch=s->motion.world_pitch;
        if (recenter) s->motion.roll=s->motion.world_pitch=0.0f;
        else {
            s->motion.roll-=tilt_stick(d->right_x)*90.0f*dt;
            s->motion.world_pitch-=tilt_stick(d->right_y)*90.0f*dt;
            s->motion.roll=fminf(45.0f,fmaxf(-45.0f,s->motion.roll));
            s->motion.world_pitch=fminf(35.0f,fmaxf(-35.0f,s->motion.world_pitch));
        }
        s->motion.yaw=s->motion.pitch=0.0f;
        d->buttons&=~BTN_L2;
        d->l2=0;
        d->right_x=d->right_y=128;
        set_world_tilt(d,s->motion.roll,s->motion.world_pitch);
        if (dt>0) {
            d->angular_velocity[0]=(s->motion.world_pitch-pitch)*0.0174533f/dt;
            d->angular_velocity[2]=(s->motion.roll-roll)*0.0174533f/dt;
        }
        return;
    }
    s->motion.roll=s->motion.world_pitch=0.0f;
    const float yaw=s->motion.yaw, pitch=s->motion.pitch;
    if (d->buttons & (BTN_L2|BTN_R2)) {
        s->motion.yaw-=tilt_stick(d->right_x)*90.0f*dt;
        s->motion.pitch-=tilt_stick(d->right_y)*90.0f*dt;
        s->motion.yaw=s->motion.yaw>45 ? 45 : s->motion.yaw<-45 ? -45 : s->motion.yaw;
        s->motion.pitch=s->motion.pitch>35 ? 35 : s->motion.pitch<-35 ? -35 : s->motion.pitch;
        d->right_x=d->right_y=128;
    } else {
        s->motion.yaw=s->motion.pitch=0;
    }
    set_tilt(d,s->motion.yaw,s->motion.pitch);
    if (dt>0) {
        d->angular_velocity[0]=(s->motion.pitch-pitch)*0.0174533f/dt;
        d->angular_velocity[1]=(s->motion.yaw-yaw)*0.0174533f/dt;
    }
}

static void sample(int slot, PadData *d) {
    PadSlot *s=&slots[slot];
    sample_host(slot,d);
    /* After the menu or the text dialog closes, buttons still held (the Cross that accepted a
     * name) stay hidden until released: the game would take them as a new press. */
    if (alngpu_overlay_captures_input()) {
        s->hold_after_capture=1;
        s->mouse=(MouseTilt){0};
        s->mouse_touching=false;
        return;
    }
    if (slot==0) {
        sample_player1_scripts(d);
        sample_mouse_touch(s,d);
    }
    sample_motion(slot,d);
    if (s->hold_after_capture) {
        if (d->buttons) {
            d->buttons=0;
            d->touch_count=0;
        }
        else s->hold_after_capture=0;
    }
}

/* ALN_INPUT_LATENCY_TRACE=1: from the host press the window thread saw to the game's first read of it. */
static void trace_read(const PadData *d) {
    static uint32_t last_buttons;
    static uint64_t window_start, last_press, presses, sum_ns, max_ns, window_reads;
    if (!alngpu_latency_trace_enabled()) return;
    const uint64_t now=SDL_GetTicksNS(), press=alngpu_latency_press_ns();
    if (!window_start) window_start=now;
    ++window_reads;
    if ((d->buttons & ~last_buttons) && press && press!=last_press && press<=now) {
        last_press=press; ++presses; sum_ns+=now-press;
        if (now-press>max_ns) max_ns=now-press;
    }
    last_buttons=d->buttons;
    if (now-window_start<5000000000ull) return;
    printf("Latency trace: pad: %.0f reads/s; host press -> game read avg %.1f ms, max %.1f ms (%llu presses)\n",
           window_reads/((now-window_start)/1e9),presses ? sum_ns/1e6/presses : 0.0,max_ns/1e6,(unsigned long long)presses);
    window_start=now; presses=sum_ns=max_ns=window_reads=0;
}

static ABI int32_t pad_init(void) {
    pthread_mutex_lock(&lock);
    initialized=1;
    for (int i=0;i<MAX_PADS;++i) aln_noclip_reset_init(&slots[i].noclip_reset);
    pthread_mutex_unlock(&lock);
    alngpu_choice_set_input(list_buttons);
    return 0;
}
/* The slot of an open pad handle, or -1. */
static int open_slot(int32_t handle) { return handle>=1 && handle<=MAX_PADS && slots[handle-1].opened ? handle-1 : -1; }
static ABI int32_t pad_open(int32_t user, int32_t type, int32_t index, const void *param) {
    (void)param;
    if (!initialized) return ERR_NOT_INITIALIZED;
    if (type!=0 && type!=2) return ERR_INVALID_ARG; /* standard / special port */
    if (index) return ERR_INVALID_ARG;
    const int player=runtime_user_player(user);
    if (!player) return ERR_USER_NOT_LOGIN;
    pthread_mutex_lock(&lock);
    PadSlot *s=&slots[player-1];
    const bool already=s->opened;
    if (!already) { s->opened=true; s->user=user; }
    pthread_mutex_unlock(&lock);
    if (already) return ERR_ALREADY_OPENED;
    printf("Runtime: pad %d opened for user %d (%s)\n",player,user,player==1 ? "SDL gamepad or keyboard" : "SDL gamepad");
    return player;
}
static ABI int32_t pad_close(int32_t handle) {
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    pthread_mutex_lock(&lock);
    slots[slot].opened=false;
    slots[slot].swipe=(StickSwipe){0};
    slots[slot].draw=(StickDraw){0};
    slots[slot].mouse=(MouseTilt){0};
    slots[slot].mouse_touching=false;
    pthread_mutex_unlock(&lock);
    return 0;
}
static ABI int32_t pad_read_state(int32_t handle, PadData *data) {
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    if (!data) return ERR_INVALID_ARG;
    pthread_mutex_lock(&lock);
    sample(slot,data); ++reads;
    if (slot==0) trace_read(data);
    pthread_mutex_unlock(&lock);
    return 0;
}
/* Buffered read: the port samples once per call, so one entry is returned. */
static ABI int32_t pad_read(int32_t handle, PadData *data, int32_t count) {
    if (open_slot(handle)<0) return ERR_INVALID_HANDLE;
    if (!data || count<1 || count>64) return ERR_INVALID_ARG;
    pad_read_state(handle,data);
    return 1;
}
static ABI int32_t pad_info(int32_t handle, ControllerInfo *info) {
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    if (!info) return ERR_INVALID_ARG;
    memset(info,0,sizeof(*info));
    info->pixel_density=44.86f; info->resolution_x=1920; info->resolution_y=943;
    info->dead_zone_left=info->dead_zone_right=2;
    info->connection_type=0; info->device_class=0;
    pthread_mutex_lock(&lock);
    refresh_gamepads();
    info->connected=slot_connected(slot);
    info->connected_count=slots[slot].connected_count ? slots[slot].connected_count : info->connected;
    pthread_mutex_unlock(&lock);
    return 0;
}
static ABI int32_t pad_vibration(int32_t handle, const uint8_t *param) {
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    if (!param) return ERR_INVALID_ARG;
    pthread_mutex_lock(&lock);
    refresh_gamepads();
    SDL_Gamepad *g=slots[slot].gamepad;
    if (g) SDL_RumbleGamepad(g,(uint16_t)(param[0]*257),(uint16_t)(param[1]*257),1000);
    pthread_mutex_unlock(&lock);
    return 0;
}
static ABI int32_t pad_reset_orientation(int32_t handle) {
    pthread_mutex_lock(&lock);
    const int slot=open_slot(handle);
    if (slot<0) {
        pthread_mutex_unlock(&lock);
        return ERR_INVALID_HANDLE;
    }
    PadSlot *pad=&slots[slot];
    memset(&pad->motion,0,sizeof(pad->motion));
    pad->motion.q[3]=1.0f;
    pthread_mutex_unlock(&lock);
    return 0;
}
static ABI int32_t pad_ok_handle(int32_t handle) { return open_slot(handle)>=0 ? 0 : ERR_INVALID_HANDLE; }
static ABI int32_t pad_ok_handle_flag(int32_t handle, uint8_t flag) { (void)flag; return pad_ok_handle(handle); }

/* ScePadLightBarParam {r, g, b, reserved}: shown on gamepads that have a light (the game colours each local player). */
static void set_light(int slot, uint8_t r, uint8_t g, uint8_t b) {
    pthread_mutex_lock(&lock);
    refresh_gamepads();
    if (slots[slot].gamepad) SDL_SetGamepadLED(slots[slot].gamepad, r, g, b);
    pthread_mutex_unlock(&lock);
}
static ABI int32_t pad_light_bar(int32_t handle, const uint8_t *rgb) {
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    if (!rgb) return ERR_INVALID_ARG;
    set_light(slot,rgb[0],rgb[1],rgb[2]);
    return 0;
}
/* The PS4's colour for each user: blue, red, green, pink. */
static ABI int32_t pad_reset_light_bar(int32_t handle) {
    static const uint8_t colors[MAX_PADS][3]={{0,0,255},{255,0,0},{0,255,0},{255,0,255}};
    const int slot=open_slot(handle);
    if (slot<0) return ERR_INVALID_HANDLE;
    set_light(slot,colors[slot][0],colors[slot][1],colors[slot][2]);
    return 0;
}
/* scePadGetHandle: the handle scePadOpen returned for this user's standard port. */
static ABI int32_t pad_get_handle(int32_t user, int32_t type, int32_t index) {
    if (!initialized) return ERR_NOT_INITIALIZED;
    if ((type!=0 && type!=2) || index) return ERR_INVALID_ARG;
    int32_t handle=ERR_NO_HANDLE;
    pthread_mutex_lock(&lock);
    for (int i=0;i<MAX_PADS;++i) if (slots[i].opened && slots[i].user==user) handle=i+1;
    pthread_mutex_unlock(&lock);
    return handle;
}
static const RuntimeExport exports[]={
    {"scePadGetHandle",pad_get_handle},
    {"scePadSetLightBar",pad_light_bar}, {"scePadResetLightBar",pad_reset_light_bar},
    {"scePadInit",pad_init}, {"scePadOpen",pad_open}, {"scePadClose",pad_close},
    {"scePadReadState",pad_read_state}, {"scePadRead",pad_read},
    {"scePadGetControllerInformation",pad_info}, {"scePadSetVibration",pad_vibration},
    {"scePadResetOrientation",pad_reset_orientation},
    {"scePadSetAngularVelocityDeadbandState",pad_ok_handle_flag}, {"scePadSetTiltCorrectionState",pad_ok_handle_flag},
    {"scePadSetMotionSensorState",pad_ok_handle_flag},
};
uintptr_t runtime_pad_resolve(const char *name) { return RUNTIME_LOOKUP(exports,name); }
void runtime_pad_report(void) {
    printf("Runtime: pad reads=%zu",reads);
    for (int i=0;i<MAX_PADS;++i) printf(", gamepad %d=%s",i+1,slots[i].gamepad ? SDL_GetGamepadName(slots[i].gamepad) : "none");
    putchar('\n');
}

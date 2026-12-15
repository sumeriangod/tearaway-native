/* Focused tests of the Tearaway imports in src/runtime_tearaway.c, resolved the way the loader binds the game's
 * imports: the URI parser and builder round trip, the web browser dialog, the main module's name, the silent microphone,
 * and the sign-in question answered No after the PSN signed-out error. */
#include "runtime.h"
#include "tearaway_key_glyphs.h"
#include <SDL3/SDL_scancode.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static int checks, failures;
#define CHECK(condition) do { ++checks; if (!(condition)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (0)
typedef struct {
    uint8_t opaque; char *scheme, *username, *password, *hostname, *path, *query, *fragment;
    uint16_t port; uint8_t reserved[10];
} UriElement;
typedef int32_t (ABI *UriParse)(UriElement *out, const char *uri, void *pool, uint64_t *require, uint64_t prepare);
typedef int32_t (ABI *UriBuild)(char *out, uint64_t *require, uint64_t prepare, const UriElement *e, uint32_t option);
typedef int32_t (ABI *NoArgs)(void);
typedef int32_t (ABI *WithPointer)(void *);
typedef struct { uint64_t st_size; char name[256]; struct { void *a; uint32_t s; int32_t p; } seg[4]; uint32_t n; uint8_t f[20]; } ModuleInfo;
typedef int32_t (ABI *GetModuleInfo)(int32_t handle, ModuleInfo *info);
static void *resolve(const char *nid, const char *name) {
    void *f = (void *)runtime_resolve(nid, 0);
    CHECK(f != NULL && !strcmp(runtime_import_name(nid), name));
    return f;
}
static void round_trip(UriParse parse, UriBuild build, const char *uri, const char *expected) {
    char pool[512], out[512];
    UriElement e;
    uint64_t require = 0;
    CHECK(parse(&e, uri, pool, &require, sizeof(pool)) == 0);
    CHECK(build(NULL, &require, 0, &e, 0xff) == 0 && require == strlen(expected) + 1);
    CHECK(build(out, NULL, require - 1, &e, 0xff) == (int32_t)0x80431022); /* OUT_OF_MEMORY: no room for the NUL */
    CHECK(build(out, &require, sizeof(out), &e, 0xff) == 0 && !strcmp(out, expected));
}
static void check_key(const TearawayKeyGlyph *g) {
    CHECK(g->count>0 && g->count<=sizeof(g->path)/sizeof(*g->path) && g->count%3==0);
    int x=0,y=0;
    for (size_t i=0;i<g->count;i+=3) {
        CHECK(g->path[i]==0 || g->path[i]==1);
        CHECK(g->path[i+1]>=0 && g->path[i+1]<=5700);
        CHECK(g->path[i+2]>=0 && g->path[i+2]<=4200);
        if (g->path[i]==0) {
            if (i) CHECK(x==g->path[i-2] && y==g->path[i-1]);
            x=g->path[i+1]; y=g->path[i+2];
        }
    }
    if (g->count) CHECK(x==g->path[g->count-2] && y==g->path[g->count-1]);
}

static void test_key_prompts(void) {
    AlnKeyMap bindings;
    aln_keys_defaults(&bindings);
    static TearawayKeyGlyphs defaults, custom;
    tearaway_build_key_glyphs(&defaults,&bindings);
    for (int i=ALN_KEY_LEFT_STICK_UP;i<=ALN_KEY_TOUCHPAD_LEFT;++i) check_key(&defaults.keys[i]);
    for (int i=TEARAWAY_LEFT_STICK;i<=TEARAWAY_DPAD;++i) check_key(&defaults.keys[i]);
    check_key(&defaults.camera_cross);
    CHECK(memcmp(&defaults.camera_cross,&defaults.keys[ALN_KEY_CROSS],sizeof(TearawayKeyGlyph)));
    CHECK(aln_keys_apply(&bindings,"key_r2","g"));
    CHECK(aln_keys_apply(&bindings,"key_cross","v"));
    CHECK(aln_keys_apply(&bindings,"key_circle","rshift"));
    CHECK(aln_keys_apply(&bindings,"key_triangle","lctrl"));
    CHECK(aln_keys_apply(&bindings,"key_touchpad_left","up"));
    CHECK(aln_keys_apply(&bindings,"key_left_stick_up","y"));
    CHECK(aln_keys_apply(&bindings,"key_dpad_down","down"));
    tearaway_build_key_glyphs(&custom,&bindings);
    for (int i=ALN_KEY_CROSS;i<=ALN_KEY_TOUCHPAD_LEFT;++i) {
        check_key(&custom.keys[i]);
        CHECK((memcmp(&defaults.keys[i],&custom.keys[i],sizeof(TearawayKeyGlyph))!=0)==
              (bindings.scancode[i]!=aln_key_actions[i].default_scancode));
    }
    check_key(&custom.camera_cross);
    for (int i=TEARAWAY_LEFT_STICK;i<=TEARAWAY_DPAD;++i) {
        check_key(&custom.keys[i]);
        CHECK((memcmp(&custom.keys[i],&defaults.keys[i],sizeof(TearawayKeyGlyph))!=0)==(i!=TEARAWAY_RIGHT_STICK));
    }
    CHECK(memcmp(&custom.camera_cross,&defaults.camera_cross,sizeof(TearawayKeyGlyph)));
    /* A player can assign any named SDL key, including punctuation, modifiers
     * and keypad keys. Exercise long labels as well as the defaults. */
    for (int code=1;code<SDL_SCANCODE_COUNT;++code) {
        if (!aln_key_bindable(code)) continue;
        bindings.scancode[ALN_KEY_CROSS]=code;
        for (int i=ALN_KEY_LEFT_STICK_UP;i<=ALN_KEY_LEFT_STICK_RIGHT;++i) bindings.scancode[i]=code;
        tearaway_build_key_glyphs(&custom,&bindings);
        CHECK(custom.camera_cross.count && custom.keys[ALN_KEY_CROSS].count);
        CHECK(custom.keys[TEARAWAY_LEFT_STICK].count==4*custom.keys[ALN_KEY_CROSS].count);
    }
}

int main(void) {
    test_key_prompts();
    runtime_start(1);
    UriParse parse = (UriParse)resolve("IWalAn-guFs#libSceHttp", "sceHttpUriParse");
    UriBuild build = (UriBuild)resolve("5LZA+KPISVA#libSceHttp", "sceHttpUriBuild");
    if (parse && build) {
        round_trip(parse, build, "https://user:pw@example.com:8443/a/b?q=1#top", "https://user:pw@example.com:8443/a/b?q=1#top");
        round_trip(parse, build, "http://example.com:80/x", "http://example.com/x"); /* the scheme's own port is dropped */
        round_trip(parse, build, "https://example.com/a/./b/../c", "https://example.com/a/c");
        UriElement e = {0};
        e.scheme = "http"; e.hostname = "host"; e.path = "/p"; e.port = 81;
        char out[64];
        CHECK(build(out, NULL, sizeof(out), &e, 0x02 | 0x08) == 0 && !strcmp(out, "//host/p")); /* host and path only */
        CHECK(build(NULL, NULL, 0, &e, 0xff) == (int32_t)0x804311fe);
        CHECK(build(out, NULL, sizeof(out), NULL, 0xff) == (int32_t)0x80433060);
    }
    NoArgs init = (NoArgs)resolve("jqb7HntFQFc#libSceWebBrowserDialog", "sceWebBrowserDialogInitialize");
    WithPointer open = (WithPointer)resolve("FraP7debcdg#libSceWebBrowserDialog", "sceWebBrowserDialogOpen");
    WithPointer result = (WithPointer)resolve("vCaW0fgVQmc#libSceWebBrowserDialog", "sceWebBrowserDialogGetResult");
    NoArgs term = (NoArgs)resolve("ocHtyBwHfys#libSceWebBrowserDialog", "sceWebBrowserDialogTerminate");
    if (init && open && result && term) {
        int32_t r[4] = {0};
        CHECK(open(NULL) == (int32_t)0x80B80003);
        CHECK(init() == 0 && init() == (int32_t)0x80B80004);
        CHECK(result(r) == (int32_t)0x80B80005); /* not finished before it opens */
        CHECK(open(NULL) == 0 && result(r) == 0 && r[0] == 1); /* cancelled by the user */
        CHECK(term() == 0 && term() == (int32_t)0x80B80003);
    }
    GetModuleInfo info = (GetModuleInfo)resolve("kUpgrXIrz7Q#libkernel", "sceKernelGetModuleInfo");
    if (info) {
        ModuleInfo m;
        memset(&m, 0x5a, sizeof(m));
        m.st_size = sizeof(m);
        CHECK(info(0, &m) == 0 && !strcmp(m.name, "eboot.bin") && m.n == 0);
        CHECK(info(1, &m) == (int32_t)0x80020003);
        m.st_size = 8;
        CHECK(info(0, &m) == (int32_t)0x80020016);
    }
    /* The silent microphone: a port opens, Input paces len samples per period and writes silence. */
    typedef int32_t (ABI *AudioInOpen)(int32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    typedef int32_t (ABI *AudioInInput)(int32_t, void *);
    typedef int32_t (ABI *AudioInClose)(int32_t);
    AudioInOpen mic_open = (AudioInOpen)resolve("5NE8Sjc7VC8#libSceAudioIn", "sceAudioInOpen");
    AudioInInput mic_input = (AudioInInput)resolve("LozEOU8+anM#libSceAudioIn", "sceAudioInInput");
    AudioInClose mic_close = (AudioInClose)resolve("Jh6WbHhnI68#libSceAudioIn", "sceAudioInClose");
    if (mic_open && mic_input && mic_close) {
        const int32_t port = mic_open(0, 0, 0, 256, 16000, 0); /* 16 ms per input */
        CHECK(port >= 1 && port <= 8);
        int16_t samples[300];
        memset(samples, 0x55, sizeof(samples));
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        CHECK(mic_input(port, samples) == 256 && mic_input(port, samples) == 256);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        const double ms = (double)(t1.tv_sec - t0.tv_sec) * 1000 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
        CHECK(ms >= 25 && ms < 500); /* two periods, not at once */
        CHECK(samples[0] == 0 && samples[255] == 0 && samples[256] == 0x5555); /* len samples, no more */
        CHECK(mic_close(port) == 0 && mic_input(port, samples) == (int32_t)0x80260109);
    }
    /* After the PSN signed-out error, the yes/no question that follows is answered No; the button is in buttonId. */
    NoArgs msg_init = (NoArgs)resolve("lDqxaY1UbEo#libSceMsgDialog", "sceMsgDialogInitialize");
    WithPointer msg_open = (WithPointer)resolve("b06Hh0DPEaE#libSceMsgDialog", "sceMsgDialogOpen");
    WithPointer msg_result = (WithPointer)resolve("Lr8ovHH9l6A#libSceMsgDialog", "sceMsgDialogGetResult");
    NoArgs msg_term = (NoArgs)resolve("ePw-kqZmelo#libSceMsgDialog", "sceMsgDialogTerminate");
    NoArgs error_init = (NoArgs)resolve("I88KChlynSs#libSceErrorDialog", "sceErrorDialogInitialize");
    WithPointer error_open = (WithPointer)resolve("M2ZF-ClLhgY#libSceErrorDialog", "sceErrorDialogOpen");
    NoArgs error_term = (NoArgs)resolve("9XAxK2PMwk8#libSceErrorDialog", "sceErrorDialogTerminate");
    if (msg_init && msg_open && msg_result && msg_term && error_init && error_open && error_term) {
        struct { uint32_t buttons, pad; const char *text; } question = {1, 0, "Sign in again?"}; /* YESNO */
        unsigned char param[88] = {0};
        const uint32_t user_message = 1;
        const void *question_pointer = &question;
        memcpy(param + 56, &user_message, 4);
        memcpy(param + 64, &question_pointer, 8);
        int32_t error_param[4] = {16, (int32_t)0x80550006, 0, 0};
        uint32_t result[11];
        CHECK(msg_init() == 0 && error_init() == 0);
        CHECK(error_open(error_param) == 0 && msg_open(param) == 0);
        memset(result, 0xff, sizeof(result));
        CHECK(msg_result(result) == 0 && result[1] == 0 && result[2] == 2); /* result OK, buttonId NO */
        CHECK(msg_open(param) == 0); /* without the error first: Yes, as before */
        memset(result, 0xff, sizeof(result));
        CHECK(msg_result(result) == 0 && result[1] == 0 && result[2] == 1);
        CHECK(msg_term() == 0 && error_term() == 0);
    }
    printf("tearaway tests: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}

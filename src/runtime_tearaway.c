/* Tearaway Unfolded: the imports alienation-pc does not answer, kept in one file so upstream changes merge cleanly.
 * Devices the PC has no stand-in for (PlayStation Camera, PS App second screen, web browser) report that nothing is
 * connected or that the user cancelled; network calls stay offline like the rest of the runtime. */
#define _GNU_SOURCE
#include "runtime.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <time.h>

static ABI int32_t ok_void(void) { return 0; }

/* ---- libSceHttp URI parsing: from god-of-war-sons-of-sparta-pc (src/runtime_services.c), unchanged ---- */
/* ---- libSceHttp URI parsing: pure string work, independent of the network ---- */
#define HTTP_OUT_OF_MEMORY ((int32_t)0x80431022)
#define HTTP_INVALID_VALUE ((int32_t)0x804311fe)
#define HTTP_INVALID_URL ((int32_t)0x80433060)
#define HTTP_URI_COMPONENT_MAX 0x3fff
typedef struct {
    uint8_t opaque; char *scheme, *username, *password, *hostname, *path, *query, *fragment;
    uint16_t port; uint8_t reserved[10];
} HttpUriElement;
static int http_userinfo_punct(unsigned char c) {
    return c==0x21 || (c>=0x24 && c<=0x2e) || c==0x3a || c==0x3b || c==0x3d || c==0x5f || c==0x7e;
}
static int http_host_char(unsigned char c) { return c<0x80 && (isalnum(c) || c=='-' || c=='.' || c=='_'); }
static void http_sweep_path(char *dst, const char *src, uint64_t size) {
    if (!size) return;
    if (src[0]!='/') { memcpy(dst,src,size-1); dst[size-1]=0; return; }
    dst[0]='/'; dst[1]=0;
    if (size-1<=1) return;
    uint64_t pos=1;
    char *end=dst;
    while (pos<size-1) {
        if (src[pos]=='.') {
            if (src[pos+1]=='/') { pos+=2; continue; }
            if (src[pos+1]=='.' && src[pos+2]=='/') {
                char *next=dst;
                if (end!=dst) {
                    *end=0;
                    char *slash=strrchr(dst,'/');
                    if (!slash) return;
                    slash[1]=0;
                    next=slash;
                }
                pos+=3;
                end=next;
                continue;
            }
        }
        const char *slash=strchr(src+pos,'/');
        const uint64_t remaining=size-pos-1;
        uint64_t length=remaining;
        if (slash) { const uint64_t segment=(uint64_t)(slash+1-(src+pos)); length=segment<=remaining ? segment : remaining; }
        memcpy(end+1,src+pos,length);
        end[length+1]=0;
        end+=length;
        pos+=length;
    }
}
static ABI int32_t http_uri_parse(HttpUriElement *out, const char *uri, void *pool, uint64_t *require, uint64_t prepare) {
    if (!uri) return HTTP_INVALID_URL;
    const int write=out && pool;
    if (!write && !require) return HTTP_INVALID_VALUE;
    if (write) memset(out,0,sizeof(*out));
    char *bytes=pool;
    uint64_t scheme_length=0, used, offset;
    while (scheme_length<0x20 && uri[scheme_length] && uri[scheme_length]!=':') {
        const unsigned char c=(unsigned char)uri[scheme_length];
        if (!isalnum(c) && c!='+' && c!='-' && c!='.') break;
        ++scheme_length;
    }
    if (scheme_length && uri[scheme_length]==':' && isalpha((unsigned char)uri[0])) {
        if (write) {
            if (prepare<scheme_length+1) return HTTP_OUT_OF_MEMORY;
            memcpy(bytes,uri,scheme_length); bytes[scheme_length]=0; out->scheme=bytes;
        }
        used=scheme_length+1; offset=scheme_length+1;
    } else {
        if (write) {
            if (prepare<2) return HTTP_OUT_OF_MEMORY;
            bytes[0]=0; out->scheme=bytes;
        }
        used=1; offset=0;
    }
    int slashes=0;
    for (const char *p=uri+offset;*p=='/';++p) ++slashes;
    if (slashes>=2) offset+=2; else if (write) out->opaque=1;

    const char *authority=uri+offset;
    uint64_t scan=0, colon=0, at=0;
    int seen_colon=0, seen_at=0;
    for (;;) {
        const unsigned char c=(unsigned char)authority[scan];
        if (!c) break;
        if (c=='@') { seen_at=1; at=scan; break; }
        if (!seen_colon && c==':') { seen_colon=1; colon=scan; }
        else if (c>=0x80 || (!isalnum(c) && !http_userinfo_punct(c))) break;
        ++scan;
    }
    char *user=bytes+used;
    if (seen_at) {
        const uint64_t user_length=seen_colon ? colon : at;
        const uint64_t pass_offset=seen_colon ? colon+1 : at+1;
        const uint64_t pass_length=seen_colon ? at-pass_offset : 0;
        if (write) {
            if (prepare-used<pass_offset+pass_length+1) return HTTP_OUT_OF_MEMORY;
            memcpy(user,authority,user_length); user[user_length]=0;
            memcpy(user+pass_offset,authority+pass_offset,pass_length); user[pass_offset+pass_length]=0;
            out->username=user; out->password=user+pass_offset;
        }
        used+=pass_offset+pass_length+1;
        offset+=at+1;
    } else {
        if (write) {
            if (prepare-used<2) return HTTP_OUT_OF_MEMORY;
            user[0]=0; user[1]=0; out->username=user; out->password=user+1;
        }
        used+=2;
    }

    char *host=bytes+used;
    const char *host_start=uri+offset;
    uint64_t host_scan=0, host_stored=0;
    if (host_start[0]=='[') {
        host_scan=1;
        for (;;) {
            if (host_scan==0xff) return HTTP_INVALID_URL;
            const unsigned char c=(unsigned char)host_start[host_scan];
            if (!c || c>=0x80 || c==']') break;
            if (!isalnum(c) && c!='-' && c!='.' && c!='_' && c!=':') break;
            ++host_scan;
        }
        if (host_start[host_scan]!=']') return HTTP_INVALID_URL;
        host_stored=host_scan-1;
        ++host_scan;
    } else if (host_start[0]!='.') {
        while (http_host_char((unsigned char)host_start[host_scan])) {
            if (++host_scan==0xff) return HTTP_INVALID_URL;
        }
        host_stored=host_scan;
    }
    if (write) {
        if (prepare-used<host_stored+1) return HTTP_OUT_OF_MEMORY;
        memcpy(host,host_start[0]=='[' ? host_start+1 : host_start,host_stored);
        host[host_stored]=0; out->hostname=host;
    }
    used+=host_stored+1;
    offset+=host_scan;

    int explicit_port=0;
    uint32_t port=0;
    if (uri[offset]==':') {
        ++offset;
        uint64_t digits=0;
        while (digits<5 && isdigit((unsigned char)uri[offset+digits])) port=port*10+(uint32_t)(uri[offset+digits++]-'0');
        if (port>0x10000) return HTTP_INVALID_URL;
        const char after=uri[offset+digits];
        if (after && after!='/') return HTTP_INVALID_URL;
        explicit_port=digits>0;
        offset+=digits;
    }
    if (write) {
        if (explicit_port) out->port=(uint16_t)port;
        else if (strlen(out->scheme)<=0x20) {
            if (!strncasecmp(out->scheme,"https",5)) out->port=443;
            else if (!strncasecmp(out->scheme,"http",4) || !strncasecmp(out->scheme,"ttp",3)) out->port=80;
        }
    }

    char *path=bytes+used;
    uint64_t path_length=0;
    while (uri[offset+path_length] && uri[offset+path_length]!='?' && uri[offset+path_length]!='#') {
        if (path_length>=HTTP_URI_COMPONENT_MAX) return HTTP_INVALID_URL;
        ++path_length;
    }
    if (write) {
        if (prepare-used<path_length+1) return HTTP_OUT_OF_MEMORY;
        char *copy=malloc(path_length+1);
        if (!copy) return HTTP_OUT_OF_MEMORY;
        memcpy(copy,uri+offset,path_length); copy[path_length]=0;
        memcpy(path,copy,path_length+1);
        http_sweep_path(path,copy,path_length+1);
        free(copy);
        out->path=path;
    }
    used+=path_length+1;
    offset+=path_length;

    char *query=bytes+used;
    uint64_t query_length=0;
    if (uri[offset]=='?') {
        query_length=1;
        while (uri[offset+query_length] && uri[offset+query_length]!='#') {
            if (query_length>=HTTP_URI_COMPONENT_MAX) return HTTP_INVALID_URL;
            ++query_length;
        }
    }
    if (write) {
        if (prepare-used<query_length+1) return HTTP_OUT_OF_MEMORY;
        memcpy(query,uri+offset,query_length); query[query_length]=0; out->query=query;
    }
    used+=query_length+1;
    offset+=query_length;

    char *fragment=bytes+used;
    uint64_t fragment_length=0;
    if (uri[offset]=='#') {
        fragment_length=1;
        while (uri[offset+fragment_length]) {
            if (fragment_length>=HTTP_URI_COMPONENT_MAX) return HTTP_INVALID_URL;
            ++fragment_length;
        }
    }
    if (write) {
        if (prepare-used<fragment_length+1) return HTTP_OUT_OF_MEMORY;
        memcpy(fragment,uri+offset,fragment_length); fragment[fragment_length]=0; out->fragment=fragment;
    }
    used+=fragment_length+1;
    if (require) *require=used;
    return 0;
}

/* sceHttpUriBuild: the inverse of the parse above, following shadPS4 (src/core/libraries/network/http.cpp). */
#define URI_WITH_SCHEME 0x01
#define URI_WITH_HOSTNAME 0x02
#define URI_WITH_PORT 0x04
#define URI_WITH_PATH 0x08
#define URI_WITH_USERNAME 0x10
#define URI_WITH_PASSWORD 0x20
#define URI_WITH_QUERY 0x40
#define URI_WITH_FRAGMENT 0x80
typedef struct { char *data; uint64_t size, capacity; } UriText;
static void uri_put(UriText *t, const char *s, uint64_t n) {
    if (t->size+n<t->capacity) memcpy(t->data+t->size,s,n);
    t->size+=n;
}
static void uri_puts(UriText *t, const char *s) { if (s) uri_put(t,s,strlen(s)); }
static ABI int32_t http_uri_build(char *out, uint64_t *require, uint64_t prepare, const HttpUriElement *e, uint32_t option) {
    if (!e) return HTTP_INVALID_URL;
    if (!out && !require) return HTTP_INVALID_VALUE;
    UriText t={out, 0, out ? prepare : 0};
    const char *scheme=e->scheme ? e->scheme : "";
    if ((option&URI_WITH_SCHEME) && *scheme) { uri_puts(&t,scheme); uri_put(&t,":",1); }
    if (!e->opaque) uri_put(&t,"//",2);
    const int user=(option&URI_WITH_USERNAME) && e->username && *e->username;
    const int pass=(option&URI_WITH_PASSWORD) && e->password && *e->password;
    if (user) uri_puts(&t,e->username);
    if (pass) { uri_put(&t,":",1); uri_puts(&t,e->password); }
    if (user || pass) uri_put(&t,"@",1);
    if (option&URI_WITH_HOSTNAME) uri_puts(&t,e->hostname);
    if ((option&URI_WITH_PORT) && e->port) {
        uint16_t standard=0;
        if (strlen(scheme)<=0x20) {
            if (!strncasecmp(scheme,"https",5)) standard=443;
            else if (!strncasecmp(scheme,"http",4) || !strncasecmp(scheme,"ttp",3)) standard=80;
        }
        /* The scheme's own port is left out. */
        if (!((standard || !strcmp(scheme,"mailto")) && standard==e->port)) {
            char port[8];
            uri_put(&t,port,(uint64_t)snprintf(port,sizeof(port),":%u",(unsigned)e->port));
        }
    }
    if (option&URI_WITH_PATH) uri_puts(&t,e->path);
    if (option&URI_WITH_QUERY) uri_puts(&t,e->query);
    if (option&URI_WITH_FRAGMENT) uri_puts(&t,e->fragment);
    if (require) *require=t.size+1;
    if (!out) return 0;
    if (prepare<t.size+1) return HTTP_OUT_OF_MEMORY;
    out[t.size]=0;
    return 0;
}
/* Offline: no TLS session ever ran, so there is no error to report; cookies are accepted and unused. */
static ABI int32_t https_ssl_error(int32_t id, int32_t *error, uint32_t *detail) {
    (void)id;
    if (error) *error=0;
    if (detail) *detail=0;
    return 0;
}

/* ---- libSceWebBrowserDialog: there is no browser, an opened dialog finishes as cancelled ---- */
#define DIALOG_NOT_INITIALIZED ((int32_t)0x80B80003)
#define DIALOG_ALREADY_INITIALIZED ((int32_t)0x80B80004)
#define DIALOG_NOT_FINISHED ((int32_t)0x80B80005)
#define DIALOG_ARG_NULL ((int32_t)0x80B8000D)
#define DIALOG_STATUS_NONE 0
#define DIALOG_STATUS_INITIALIZED 1
#define DIALOG_STATUS_FINISHED 3
#define DIALOG_RESULT_USER_CANCELED 1
static int browser_status=DIALOG_STATUS_NONE;
static ABI int32_t browser_init(void) {
    if (browser_status!=DIALOG_STATUS_NONE) return DIALOG_ALREADY_INITIALIZED;
    browser_status=DIALOG_STATUS_INITIALIZED; return 0;
}
static ABI int32_t browser_open(const void *param) {
    (void)param;
    if (browser_status==DIALOG_STATUS_NONE) return DIALOG_NOT_INITIALIZED;
    printf("Runtime: WebBrowserDialog opened; no browser, finished as cancelled\n");
    browser_status=DIALOG_STATUS_FINISHED; return 0;
}
static ABI int32_t browser_update_status(void) { return browser_status; }
static ABI int32_t browser_result(int32_t *out) {
    if (browser_status!=DIALOG_STATUS_FINISHED) return DIALOG_NOT_FINISHED;
    if (!out) return DIALOG_ARG_NULL;
    out[0]=DIALOG_RESULT_USER_CANCELED;
    return 0;
}
static ABI int32_t browser_term(void) {
    if (browser_status==DIALOG_STATUS_NONE) return DIALOG_NOT_INITIALIZED;
    browser_status=DIALOG_STATUS_NONE; return 0;
}

/* ---- libSceCamera: never attached, as in dark-knight75/tearaway-unfolded-pc (src/runtime_pad.c): an open handle,
 * then NOT_CONNECTED on start and frame reads, so the game's camera features switch off ---- */
#define CAMERA_ERR_PARAM ((int32_t)0x802E0000)
#define CAMERA_ERR_NOT_CONNECTED ((int32_t)0x802E0010)
static ABI int32_t camera_is_attached(int32_t index) { return index ? CAMERA_ERR_PARAM : 0; }
static ABI int32_t camera_open(int32_t user, int32_t type, int32_t index, const void *param) {
    (void)user; (void)type; (void)param;
    return index ? CAMERA_ERR_PARAM : 1;
}
static ABI int32_t camera_not_connected(void) { return CAMERA_ERR_NOT_CONNECTED; }

/* ---- libSceCompanionHttpd: the PS App second screen; the server "starts" and no phone ever connects ---- */
static ABI int32_t companion_no_event(void *event) { (void)event; return (int32_t)0x80E40008; /* NO_EVENT */ }

/* ---- libSceAudioIn: a silent microphone, from dark-knight75/tearaway-unfolded-pc. Tearaway does not leave its first
 * loading screen without a working input port, so ports open (overriding runtime_services.c's "no device") and Input
 * delivers `len` samples of silence per period at the port's rate, as hardware paces it (bahamutfan64/shadPS4 87572655:
 * returning at once made the capture thread spin a full core).
 * shortcut: always mono S16 (len*2 bytes, never more than the game's buffer); real capture through SDL3 when the
 * microphone mechanics are done (step 7). ---- */
#define AUDIO_IN_INVALID_FREQ ((int32_t)0x80260103)
#define AUDIO_IN_PORT_FULL ((int32_t)0x80260102)
#define AUDIO_IN_NOT_OPENED ((int32_t)0x80260109)
enum { AUDIO_IN_PORTS=8 };
static pthread_mutex_t audio_in_lock=PTHREAD_MUTEX_INITIALIZER;
static struct { int open; uint32_t len, freq; uint64_t next_ns; } audio_in[AUDIO_IN_PORTS];
static uint64_t monotonic_ns(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000+(uint64_t)t.tv_nsec;
}
static ABI int32_t audio_in_open(int32_t user, uint32_t type, uint32_t index, uint32_t len, uint32_t freq, uint32_t param) {
    (void)user; (void)type; (void)index; (void)param;
    if (!len || !freq) return AUDIO_IN_INVALID_FREQ;
    pthread_mutex_lock(&audio_in_lock);
    for (int i=0;i<AUDIO_IN_PORTS;++i) if (!audio_in[i].open) {
        audio_in[i].open=1; audio_in[i].len=len; audio_in[i].freq=freq; audio_in[i].next_ns=monotonic_ns();
        pthread_mutex_unlock(&audio_in_lock);
        printf("Runtime: audio input port %d opened (%u samples at %u Hz, silent)\n",i+1,len,freq);
        return i+1;
    }
    pthread_mutex_unlock(&audio_in_lock);
    return AUDIO_IN_PORT_FULL;
}
static int audio_in_valid(int32_t handle) {
    pthread_mutex_lock(&audio_in_lock);
    const int valid=handle>0 && handle<=AUDIO_IN_PORTS && audio_in[handle-1].open;
    pthread_mutex_unlock(&audio_in_lock);
    return valid;
}
static ABI int32_t audio_in_input(int32_t handle, void *dest) {
    if (!audio_in_valid(handle)) return AUDIO_IN_NOT_OPENED;
    pthread_mutex_lock(&audio_in_lock);
    const uint32_t len=audio_in[handle-1].len;
    const uint64_t period=(uint64_t)len*1000000000/audio_in[handle-1].freq, now=monotonic_ns();
    uint64_t *next=&audio_in[handle-1].next_ns;
    *next=*next+period>now ? *next+period : now; /* never more than one period behind */
    const uint64_t wait=*next>now ? *next-now : 0;
    pthread_mutex_unlock(&audio_in_lock);
    if (wait) runtime_thread_sleep_ns(wait);
    if (dest) memset(dest,0,(size_t)len*2);
    return (int32_t)len;
}
static ABI int32_t audio_in_close(int32_t handle) {
    if (!audio_in_valid(handle)) return AUDIO_IN_NOT_OPENED;
    pthread_mutex_lock(&audio_in_lock); audio_in[handle-1].open=0; pthread_mutex_unlock(&audio_in_lock);
    return 0;
}
static ABI int32_t audio_in_silent_state(int32_t handle) { return audio_in_valid(handle) ? 0 : AUDIO_IN_NOT_OPENED; }

/* ---- libSceAppContent: temporary data lives in /temp0 (runtime_file.c maps it to the user directory) ---- */
#define APP_CONTENT_PARAMETER ((int32_t)0x80D90002)
static ABI int32_t temporary_data_mount2(uint32_t option, char mount[16]) {
    (void)option; /* shortcut: option 1 (format) does not clear /temp0; clear it if stale temporary data ever matters */
    if (!mount) return APP_CONTENT_PARAMETER;
    memset(mount,0,16); strcpy(mount,"/temp0"); return 0;
}
/* Add-on mounts stay mapped until exit (runtime_content.c); unmounting only acknowledges. */
static ABI int32_t addcont_unmount(const char *mount) { return mount ? 0 : APP_CONTENT_PARAMETER; }

/* ---- libkernel: the main module's name (handle 0), which Tearaway's startup turns into "host0:<name>" ---- */
typedef struct {
    uint64_t st_size; char name[256];
    struct { void *address; uint32_t size; int32_t prot; } segments[4];
    uint32_t segment_count; uint8_t fingerprint[20];
} ModuleInfo;
static ABI int32_t get_module_info(int32_t handle, ModuleInfo *info) {
    if (!info) return (int32_t)0x8002000e; /* EFAULT */
    if (info->st_size!=sizeof(*info)) return (int32_t)0x80020016; /* EINVAL */
    if (handle) return (int32_t)0x80020003; /* ESRCH: only the main module is described */
    memset((char *)info+8,0,sizeof(*info)-8); /* shortcut: name only, no segments; fill them if a caller reads them */
    strcpy(info->name,"eboot.bin");
    return 0;
}

/* ---- libSceVideoOut: stereo (3D) output is not supported; the call is logged so a caller shows up ---- */
static ABI int32_t video_register_stereo(int32_t handle, int32_t start, const void *left, const void *right,
                                         int32_t count, const void *attribute) {
    (void)left; (void)right; (void)attribute;
    printf("Runtime: sceVideoOutRegisterStereoBuffers(handle %d, start %d, count %d) refused: no stereo output\n",
           handle,start,count);
    return (int32_t)0x80290001; /* INVALID_VALUE */
}

static const RuntimeExport exports[]={
    {"sceHttpUriParse",http_uri_parse}, {"sceHttpUriBuild",http_uri_build},
    {"sceHttpsGetSslError",https_ssl_error}, {"sceHttpSetCookieEnabled",ok_void},
    {"sceNetCtlInit",ok_void}, {"sceNetCtlTerm",ok_void},
    {"sceWebBrowserDialogInitialize",browser_init}, {"sceWebBrowserDialogOpen",browser_open},
    {"sceWebBrowserDialogUpdateStatus",browser_update_status}, {"sceWebBrowserDialogGetResult",browser_result},
    {"sceWebBrowserDialogTerminate",browser_term},
    {"sceCameraIsAttached",camera_is_attached}, {"sceCameraOpen",camera_open},
    {"sceCameraClose",ok_void}, {"sceCameraStop",ok_void}, {"sceCameraSetConfig",ok_void},
    {"sceCameraStart",camera_not_connected}, {"sceCameraGetFrameData",camera_not_connected},
    {"sceCompanionHttpdInitialize2",ok_void}, {"sceCompanionHttpdTerminate",ok_void},
    {"sceCompanionHttpdStart",ok_void}, {"sceCompanionHttpdStop",ok_void},
    {"sceCompanionHttpdRegisterRequestCallback2",ok_void},
    {"sceCompanionHttpdRegisterRequestBodyReceptionCallback",ok_void},
    {"sceCompanionHttpdSetBody",ok_void}, {"sceCompanionHttpdSetStatus",ok_void},
    {"sceCompanionHttpdGetEvent",companion_no_event},
    {"sceContentExportInit",ok_void}, {"sceContentExportTerm",ok_void},
    {"sceAudioInOpen",audio_in_open}, {"sceAudioInHqOpen",audio_in_open}, {"sceAudioInInput",audio_in_input},
    {"sceAudioInClose",audio_in_close}, {"sceAudioInGetSilentState",audio_in_silent_state},
    {"sceAppContentTemporaryDataMount2",temporary_data_mount2}, {"sceAppContentAddcontUnmount",addcont_unmount},
    {"sceKernelGetModuleInfo",get_module_info},
    {"sceVideoOutRegisterStereoBuffers",video_register_stereo},
};
uintptr_t runtime_tearaway_resolve(const char *name) { return RUNTIME_LOOKUP(exports,name); }

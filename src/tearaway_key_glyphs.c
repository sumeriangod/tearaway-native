#include "tearaway_key_glyphs.h"

#include <SDL3/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include <string.h>

/* Same embedded font as runtime_font.c. Build once, before the game starts.
 * The text hooks don't have to call SDL, FreeType or the file system. */
extern const unsigned char aln_noto_sans[], aln_noto_sans_end[];

typedef struct {
    TearawayKeyGlyph *glyph;
    FT_Pos pen;
} Writer;

static int point(Writer *w, int op, int x, int y) {
    TearawayKeyGlyph *g=w->glyph;
    if (g->count+3 > sizeof(g->path)/sizeof(*g->path)) return 1;
    g->path[g->count++]=op;
    g->path[g->count++]=x;
    g->path[g->count++]=y;
    return 0;
}

static int move_to(const FT_Vector *p, void *ctx) {
    Writer *w=ctx;
    return point(w,0,w->pen+p->x,p->y);
}

static int line_to(const FT_Vector *p, void *ctx) {
    Writer *w=ctx;
    return point(w,1,w->pen+p->x,p->y);
}

/* Noto Sans uses quadratic curves. Three chords suffice at button size. */
static int curve_to(const FT_Vector *control, const FT_Vector *end, void *ctx) {
    Writer *w=ctx;
    const TearawayKeyGlyph *g=w->glyph;
    const int x=g->path[g->count-2], y=g->path[g->count-1];
    for (int t=1;t<=3;++t) {
        const int s=3-t;
        if (point(w,1,(s*s*x+2*s*t*(w->pen+control->x)+t*t*(w->pen+end->x))/9,
                      (s*s*y+2*s*t*control->y+t*t*end->y)/9)) return 1;
    }
    return 0;
}

static const char *key_name(int code, char name[32]) {
    switch (code) {
    case SDL_SCANCODE_LCTRL: return "LCtl";
    case SDL_SCANCODE_RCTRL: return "RCtl";
    case SDL_SCANCODE_LALT: return "LAlt";
    case SDL_SCANCODE_RALT: return "RAlt";
    case SDL_SCANCODE_LGUI: return "LWin";
    case SDL_SCANCODE_RGUI: return "RWin";
    case SDL_SCANCODE_CAPSLOCK: return "Caps";
    case SDL_SCANCODE_DELETE: return "Del";
    case SDL_SCANCODE_INSERT: return "Ins";
    case SDL_SCANCODE_PAGEUP: return "PgU";
    case SDL_SCANCODE_PAGEDOWN: return "PgD";
    case SDL_SCANCODE_KP_ENTER: return "NEnt";
    default: break;
    }
    aln_key_name(code,name,32);
    if (!strncmp(name,"kp",2)) {
        name[1]='N';
        return name+1;
    }
    name[0]=(char)SDL_toupper(name[0]);
    return name;
}

/* Keycaps are clockwise. The label and the active mouse button are cutouts. */
#define M(x,y) 0,(x)*100,(y)*100
#define L(x,y) 1,(x)*100,(y)*100
static const int32_t cap[] = {
    M(6,0), L(2,4), L(2,36), L(6,40), L(46,40), L(50,36), L(50,4), L(46,0), L(6,0)
};
static const int32_t mouse[] = {
    M(39,1), L(33,8), L(33,33), L(39,40), L(51,40), L(57,33), L(57,8), L(51,1), L(39,1),
    M(47,22), L(54,22), L(54,32), L(50,37), L(47,37), L(47,22)
};
static const int32_t space[] = {M(0,0),L(30,0),L(30,12),L(25,12),L(25,5),L(5,5),L(5,12),L(0,12),L(0,0)};
static const int32_t enter[] = {M(0,9),L(10,0),L(10,6),L(29,6),L(29,23),L(23,23),L(23,12),L(10,12),L(10,18),L(0,9)};
static const int32_t shift[] = {M(6,0),L(18,0),L(18,12),L(25,12),L(12,26),L(0,12),L(6,12),L(6,0)};
static const int32_t arrow[] = {M(0,10),L(11,0),L(11,7),L(28,7),L(28,13),L(11,13),L(11,20),L(0,10)};
#undef M
#undef L

static int label(Writer *w, FT_Face face, int code) {
    TearawayKeyGlyph *g=w->glyph;
#define SYMBOL(shape) do { memcpy(g->path,shape,sizeof(shape)); g->count=sizeof(shape)/sizeof(int32_t); } while (0)
    switch (code) {
    case SDL_SCANCODE_SPACE: SYMBOL(space); return 1;
    case SDL_SCANCODE_RETURN: SYMBOL(enter); return 1;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
        SYMBOL(shift);
        /* Side marker distinguishes the two Shift keys. */
        w->pen=code==SDL_SCANCODE_LSHIFT ? -800 : 2800;
        return !point(w,0,w->pen,0) && !point(w,1,w->pen+400,0) &&
               !point(w,1,w->pen+400,2600) && !point(w,1,w->pen,2600) && !point(w,1,w->pen,0);
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_DOWN:
        SYMBOL(arrow);
        for (size_t i=0;i<g->count;i+=3) {
            const int x=g->path[i+1], y=g->path[i+2];
            if (code==SDL_SCANCODE_RIGHT) { g->path[i+1]=-x; g->path[i+2]=-y; }
            if (code==SDL_SCANCODE_UP)    { g->path[i+1]=y; g->path[i+2]=-x; }
            if (code==SDL_SCANCODE_DOWN)  { g->path[i+1]=-y; g->path[i+2]=x; }
        }
        return 1;
    default: break;
    }
#undef SYMBOL
    char name[32];
    const char *text=key_name(code,name);
    static const FT_Outline_Funcs funcs={move_to,line_to,curve_to,NULL,0,0};
    for (int i=0;i<4 && text[i];++i) {
        const FT_UInt index=FT_Get_Char_Index(face,(unsigned char)text[i]);
        if (!index || FT_Load_Glyph(face,index,FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP)) return 0;
        FT_Outline *outline=&face->glyph->outline;
        if (FT_Outline_Embolden(outline,65)) return 0;
        FT_Outline_Reverse(outline);
        if (FT_Outline_Decompose(outline,&funcs,w)) return 0;
        w->pen+=face->glyph->advance.x+100;
    }
    return g->count!=0;
}

static void build_key(TearawayKeyGlyph *g, FT_Face face, int code, int button) {
    Writer w={g,0};
    if (!label(&w,face,code)) { g->count=0; return; }
    int left=g->path[1], right=left, bottom=g->path[2], top=bottom;
    for (size_t i=0;i<g->count;i+=3) {
        left=SDL_min(left,g->path[i+1]); right=SDL_max(right,g->path[i+1]);
        bottom=SDL_min(bottom,g->path[i+2]); top=SDL_max(top,g->path[i+2]);
    }
    const int width=button ? 28 : 48;
    if (left==right || bottom==top ||
        g->count+sizeof(cap)/sizeof(*cap)+sizeof(mouse)/sizeof(*mouse)>TEARAWAY_KEY_PATH_WORDS) {
        g->count=0;
        return;
    }
    const float sx=SDL_min((width-8)*100.f/(right-left),2600.f/(top-bottom));
    const float sy=SDL_min(2600.f/(top-bottom),sx*1.6f);
    for (size_t i=0;i<g->count;i+=3) {
        g->path[i+1]=200+width*50+(int)((g->path[i+1]-(left+right)/2)*sx);
        g->path[i+2]=2000+(int)((g->path[i+2]-(bottom+top)/2)*sy);
    }
    memmove(g->path+sizeof(cap)/sizeof(*cap),g->path,g->count*sizeof(int32_t));
    memcpy(g->path,cap,sizeof(cap));
    g->count+=sizeof(cap)/sizeof(*cap);
    for (size_t i=0;i<sizeof(cap)/sizeof(*cap);i+=3)
        g->path[i+1]=200+(cap[i+1]-200)*width/48;
    if (button) {
        for (size_t i=0;i<sizeof(mouse)/sizeof(*mouse);i+=3) {
            int x=mouse[i+1];
            if (button==SDL_BUTTON_LEFT && i>=27) x-=1100;
            point(&w,mouse[i],x,mouse[i+2]);
        }
    }
}

/* Keep the four configured directions in their spatial order, e.g. W above A S D. */
static void build_cluster(TearawayKeyGlyph *g, const TearawayKeyGlyph *directions) {
    static const int x[]={2000,2000,100,3900}, y[]={2200,0,0,0};
    Writer w={g,0};
    for (int k=0;k<4;++k) {
        const TearawayKeyGlyph *key=&directions[k];
        if (!key->count) { g->count=0; return; }
        for (size_t i=0;i<key->count;i+=3) {
            if (point(&w,key->path[i],x[k]+(key->path[i+1]-200)*3/8,y[k]+key->path[i+2]/2)) {
                g->count=0;
                return;
            }
        }
    }
}

void tearaway_build_key_glyphs(TearawayKeyGlyphs *out, const AlnKeyMap *bindings) {
    memset(out,0,sizeof(*out));
    FT_Library library;
    FT_Face face;
    if (FT_Init_FreeType(&library)) return;
    if (!FT_New_Memory_Face(library,aln_noto_sans,aln_noto_sans_end-aln_noto_sans,0,&face)) {
        for (int i=ALN_KEY_LEFT_STICK_UP;i<=ALN_KEY_TOUCHPAD_LEFT;++i)
            build_key(&out->keys[i],face,bindings->scancode[i],i==ALN_KEY_R2 ? SDL_BUTTON_RIGHT : 0);
        build_key(&out->camera_cross,face,bindings->scancode[ALN_KEY_CROSS],SDL_BUTTON_LEFT);
        build_cluster(&out->keys[TEARAWAY_LEFT_STICK],&out->keys[ALN_KEY_LEFT_STICK_UP]);
        build_cluster(&out->keys[TEARAWAY_RIGHT_STICK],&out->keys[ALN_KEY_RIGHT_STICK_UP]);
        build_cluster(&out->keys[TEARAWAY_DPAD],&out->keys[ALN_KEY_DPAD_UP]);
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
}

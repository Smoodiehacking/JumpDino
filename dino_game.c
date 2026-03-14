#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdlib.h>

#define SCREEN_W  128
#define SCREEN_H  64
#define GROUND_Y  52
#define DINO_X    10
#define DINO_W    9
#define DINO_H    12
#define GRAVITY       7
#define JUMP_VEL      (-55)
#define INITIAL_SPEED 3
#define MAX_SPEED     6
#define MAX_OBS       3
#define TICK_MS       50

typedef enum { StateStart, StatePlaying, StateOver } GState;

typedef struct {
    int x;
    int type; /* 0=inactive, 1=small, 2=tall */
} Obs;

typedef struct {
    int dy10; /* dino Y * 10 */
    int vel10;
    bool jump;
    int score;
    int hi;
    int spd;
    int frames;
    int goff;
    bool legf;
    int sdist;
    int snext;
    uint32_t rng;
    Obs obs[MAX_OBS];
    GState st;
    FuriMutex* mtx;
    char score_str[20];
    bool score_dirty;
} G;

typedef enum { EvInput, EvTick } EvType;
typedef struct {
    EvType t;
    InputEvent inp;
} Ev;

static uint32_t rng_next(G* g) {
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

static void fmt_score(G* g) {
    /* Manual int-to-string — no snprintf overhead */
    char* b = g->score_str;
    int hi = g->hi;
    int sc = g->score;
    b[0] = 'H'; b[1] = 'I'; b[2] = ' ';
    b[3] = '0' + (hi / 1000) % 10;
    b[4] = '0' + (hi / 100) % 10;
    b[5] = '0' + (hi / 10) % 10;
    b[6] = '0' + hi % 10;
    b[7] = ' '; b[8] = ' ';
    b[9] = '0' + (sc / 1000) % 10;
    b[10] = '0' + (sc / 100) % 10;
    b[11] = '0' + (sc / 10) % 10;
    b[12] = '0' + sc % 10;
    b[13] = '\0';
    g->score_dirty = false;
}

static void ginit(G* g) {
    g->dy10 = (GROUND_Y - DINO_H) * 10;
    g->vel10 = 0;
    g->jump = false;
    g->score = 0;
    g->spd = INITIAL_SPEED;
    g->frames = 0;
    g->goff = 0;
    g->legf = false;
    g->sdist = 0;
    g->snext = 60;
    g->score_dirty = true;
    for(int i = 0; i < MAX_OBS; i++) g->obs[i].type = 0;
}

static void draw_dino(Canvas* c, int x, int y, bool legf, bool air) {
    /* Head */
    canvas_draw_box(c, x + 3, y, 6, 4);
    /* Body */
    canvas_draw_box(c, x, y + 4, 7, 5);
    /* Tail */
    canvas_draw_dot(c, x - 1, y + 4);
    /* Legs */
    if(air) {
        canvas_draw_box(c, x + 1, y + 9, 2, 3);
        canvas_draw_box(c, x + 4, y + 9, 2, 3);
    } else if(legf) {
        canvas_draw_box(c, x + 1, y + 9, 2, 3);
        canvas_draw_box(c, x + 4, y + 9, 2, 2);
    } else {
        canvas_draw_box(c, x + 1, y + 9, 2, 2);
        canvas_draw_box(c, x + 4, y + 9, 2, 3);
    }
}

static void draw_cactus_s(Canvas* c, int x) {
    int y = GROUND_Y - 8;
    canvas_draw_box(c, x + 1, y, 3, 8);
    canvas_draw_box(c, x - 1, y + 2, 2, 3);
    canvas_draw_box(c, x + 4, y + 3, 2, 2);
}

static void draw_cactus_t(Canvas* c, int x) {
    int y = GROUND_Y - 13;
    canvas_draw_box(c, x + 1, y, 3, 13);
    canvas_draw_box(c, x - 1, y + 3, 2, 4);
    canvas_draw_box(c, x + 4, y + 5, 2, 3);
}

static bool collides(G* g) {
    int dy = g->dy10 / 10;
    int dl = DINO_X + 2;
    int dr = DINO_X + DINO_W - 2;
    int dt = dy + 2;
    int db = dy + DINO_H;

    for(int i = 0; i < MAX_OBS; i++) {
        if(!g->obs[i].type) continue;
        int ox = g->obs[i].x;
        /* Skip obstacles far from dino */
        if(ox > dr + 4 || ox + 6 < dl - 4) continue;

        int ol = ox - 1;
        int or_ = ox + 6;
        int ot = (g->obs[i].type == 1) ? (GROUND_Y - 8) : (GROUND_Y - 13);
        if(dr > ol && dl < or_ && db > ot && dt < GROUND_Y) return true;
    }
    return false;
}

static void update(G* g) {
    if(g->st != StatePlaying) return;
    g->frames++;

    if(g->jump) {
        g->vel10 += GRAVITY;
        g->dy10 += g->vel10;
        int gl = (GROUND_Y - DINO_H) * 10;
        if(g->dy10 >= gl) {
            g->dy10 = gl;
            g->vel10 = 0;
            g->jump = false;
        }
    }

    if((g->frames & 3) == 0) g->legf = !g->legf;

    for(int i = 0; i < MAX_OBS; i++) {
        if(g->obs[i].type) {
            g->obs[i].x -= g->spd;
            if(g->obs[i].x < -15) g->obs[i].type = 0;
        }
    }

    g->sdist += g->spd;
    if(g->sdist >= g->snext) {
        for(int i = 0; i < MAX_OBS; i++) {
            if(!g->obs[i].type) {
                g->obs[i].x = SCREEN_W + 5;
                g->obs[i].type = (rng_next(g) & 1) + 1;
                break;
            }
        }
        g->sdist = 0;
        g->snext = 70 + (int)(rng_next(g) % 50);
    }

    g->goff = (g->goff + g->spd) & 63;
    g->score++;
    g->score_dirty = true;

    if(g->score % 100 == 0 && g->spd < MAX_SPEED) g->spd++;

    if(collides(g)) {
        g->st = StateOver;
        if(g->score > g->hi) g->hi = g->score;
        g->score_dirty = true;
    }
}

static void draw_obs(Canvas* c, G* g) {
    for(int i = 0; i < MAX_OBS; i++) {
        if(!g->obs[i].type) continue;
        int ox = g->obs[i].x;
        if(ox < -8 || ox > SCREEN_W) continue;
        if(g->obs[i].type == 1) draw_cactus_s(c, ox);
        else draw_cactus_t(c, ox);
    }
}

static void draw_cb(Canvas* c, void* ctx) {
    G* g = ctx;
    furi_mutex_acquire(g->mtx, FuriWaitForever);
    canvas_clear(c);

    if(g->st == StateStart) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 30, 12, "JUMP DINO");
        draw_dino(c, 54, GROUND_Y - DINO_H, false, false);
        canvas_draw_line(c, 0, GROUND_Y, SCREEN_W - 1, GROUND_Y);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 20, 62, "Press OK to Start");

    } else if(g->st == StatePlaying) {
        if(g->score_dirty) fmt_score(g);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 42, 8, g->score_str);

        /* Ground line */
        canvas_draw_line(c, 0, GROUND_Y, SCREEN_W - 1, GROUND_Y);

        draw_obs(c, g);
        draw_dino(c, DINO_X, g->dy10 / 10, g->legf, g->jump);

    } else {
        /* Game over - frozen scene */
        canvas_draw_line(c, 0, GROUND_Y, SCREEN_W - 1, GROUND_Y);
        draw_obs(c, g);
        draw_dino(c, DINO_X, g->dy10 / 10, false, false);

        /* Overlay box */
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 24, 16, 80, 32);
        canvas_set_color(c, ColorBlack);
        canvas_draw_frame(c, 24, 16, 80, 32);

        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 33, 30, "GAME OVER");

        if(g->score_dirty) fmt_score(g);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 40, 42, g->score_str);
    }

    furi_mutex_release(g->mtx);
}

static void inp_cb(InputEvent* ie, void* ctx) {
    FuriMessageQueue* q = ctx;
    Ev ev = {.t = EvInput, .inp = *ie};
    furi_message_queue_put(q, &ev, FuriWaitForever);
}

static void tim_cb(void* ctx) {
    FuriMessageQueue* q = ctx;
    Ev ev = {.t = EvTick};
    furi_message_queue_put(q, &ev, 0);
}

int32_t jump_dino_app(void* p) {
    UNUSED(p);

    G* g = malloc(sizeof(G));
    g->mtx = furi_mutex_alloc(FuriMutexTypeNormal);
    g->hi = 0;
    g->rng = furi_hal_random_get();
    g->st = StateStart;
    ginit(g);

    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(Ev));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, g);
    view_port_input_callback_set(vp, inp_cb, q);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    FuriTimer* tmr = furi_timer_alloc(tim_cb, FuriTimerTypePeriodic, q);
    furi_timer_start(tmr, TICK_MS);

    bool run = true;
    Ev ev;
    while(run) {
        if(furi_message_queue_get(q, &ev, FuriWaitForever) != FuriStatusOk) continue;
        furi_mutex_acquire(g->mtx, FuriWaitForever);

        if(ev.t == EvInput) {
            if(ev.inp.key == InputKeyBack &&
               (ev.inp.type == InputTypeShort || ev.inp.type == InputTypeLong)) {
                run = false;
            } else if((ev.inp.key == InputKeyOk || ev.inp.key == InputKeyUp) &&
                      ev.inp.type == InputTypePress) {
                if(g->st == StateStart) {
                    ginit(g);
                    g->st = StatePlaying;
                } else if(g->st == StatePlaying && !g->jump) {
                    g->jump = true;
                    g->vel10 = JUMP_VEL;
                } else if(g->st == StateOver) {
                    int hs = g->hi;
                    ginit(g);
                    g->hi = hs;
                    g->st = StatePlaying;
                }
            }
        } else {
            update(g);
        }

        furi_mutex_release(g->mtx);
        view_port_update(vp);
    }

    furi_timer_stop(tmr);
    furi_timer_free(tmr);
    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);
    view_port_free(vp);
    furi_message_queue_free(q);
    furi_mutex_free(g->mtx);
    free(g);
    return 0;
}

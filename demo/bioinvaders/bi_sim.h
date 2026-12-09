/* Bio Invaders: the rules, with nothing drawn

   demo/bioinvaders/bi_sim.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   One game is one infection in a field of tissue under a blood vessel, seen through a microscope. Germs come in
   through cracks and multiply. White cells ride the blood along the top of the field and climb out through gates the
   player marks on the vessel's wall; in the tissue they hunt the germs near them and go where the player's alarm calls
   them. The player also posts big eaters, which stay put and eat what comes inside their circle, and plugs cracks (a
   crack shows, and can be plugged, once its first germ has come through). A
   fever rises while many germs are alive: at 1 the game is lost. The game is won when no germ is alive and no crack
   can let another in.

   This file is plain C: no pad, no clock, no drawing. The caller fills a bi_input_t (where the microscope looks, how
   deep it is focused, which buttons went down) and calls bi_step once per BI_DT. Everything else comes from the seed,
   so the same seed and the same inputs give the same game. demo/bioinvaders/test/bi_sim_test.c runs it on the host.

   UNITS. Micrometres and seconds. x runs left to right from BI_X0 to BI_X1. y runs up: the tissue is from BI_Y0 to
   the vessel's wall at BI_WALL_Y, the blood from there to BI_Y1.

   THE FIVE INFECTIONS (bi_sim_t.type; a harder game mixes in a second)
     BI_CLUMP  divides fast where it sits
     BI_SWIM   heads for the wall; one that reaches the blood is gone, and the fever jumps
     BI_BURN   poisons a circle round itself: a white cell inside loses health, a big eater does not
     BI_HIDE   goes inside a tissue cell after a few seconds and can then be hunted only for a short while after the
               microscope has looked at it in deep focus
     BI_SLIME  grows a coat that makes it slow to eat */

#ifndef BI_SIM_H
#define BI_SIM_H

#include <stdint.h>
#include <string.h>
#include "sh4der_core.h"

#define BI_DT           (1.0f / 30.0f)  /* one step, seconds */
#define BI_X0           (-160.0f)
#define BI_X1           160.0f
#define BI_Y0           (-100.0f)
#define BI_WALL_Y       60.0f           /* the vessel's wall */
#define BI_Y1           90.0f
#define BI_BLOOD_Y      75.0f           /* where the white cells ride */

#define BI_GERMS_MAX    160
#define BI_WHITES_MAX   16              /* riding and in the tissue together */
#define BI_TISSUE_MAX   10              /* white cells in the tissue at once */
#define BI_GATES_MAX    4
#define BI_EATERS_MAX   3
#define BI_CRACKS_MAX   5

#define BI_COST_GATE    4
#define BI_COST_EATER   10
#define BI_COST_PLUG    8

#define BI_BLOOD_SPEED  40.0f           /* a riding white cell, per second */
#define BI_CRAWL_SPEED  14.0f           /* a white cell in the tissue */
#define BI_SWIM_SPEED   5.0f            /* a swimmer toward the wall on Easy */
#define BI_SWIM_HARDER  0.7f            /* ... and this share faster for each difficulty above it */
#define BI_SENSE_R      30.0f           /* a white cell finds germs this near by itself */
#define BI_CATCH_R      3.5f
#define BI_ALARM_R      60.0f           /* a tap of the alarm calls the white cells this near the crosshair */
#define BI_ALARM_S      10.0f           /* an order lasts this long */
#define BI_SQUEEZE_S    1.5f            /* through a gate */
#define BI_GATE_REST_S  3.0f            /* a gate takes its next cell after this */
#define BI_EAT_S        0.8f            /* a white cell eats one germ */
#define BI_MEALS        6               /* ... and dies after this many */
#define BI_CORPSE_S     8.0f            /* a dead white cell lies this long */
#define BI_EATER_R      24.0f           /* a big eater's circle */
#define BI_EATER_S      0.7f            /* ... and its time per germ */
#define BI_BURN_R       22.0f           /* a burner's circle, full grown */
#define BI_BURN_GROW_S  20.0f
#define BI_BURN_HURT    0.25f           /* health a white cell loses per second inside it */
#define BI_HIDE_AFTER_S 6.0f            /* a hider goes inside a tissue cell at this age */
#define BI_LOOK_R       30.0f           /* deep focus shows the hiders this near the crosshair */
#define BI_LOOK_FOCUS   0.6f            /* ... when the focus is at least this deep (0 shallow, 1 deep) */
#define BI_SEEN_S       4.0f            /* ... and they stay huntable this long */
#define BI_COAT_S       10.0f           /* a slime builder's coat is whole at this age */
#define BI_COAT_EAT_S   3.0f            /* a whole coat adds this to the time to eat it */
#define BI_PLUG_S       3.0f            /* the plug button held this long shuts a crack */
#define BI_PLUG_R       12.0f
#define BI_FEVER_TOL    6.0f            /* this many germs raise no fever */
#define BI_FEVER_RATE   0.0005f         /* fever per second for each germ over that */
#define BI_FEVER_COOL   0.01f           /* fever lost per second under it */
#define BI_SWIM_JUMP    0.09f           /* fever for one swimmer in the blood */
#define BI_WIN_BASE     5000u           /* a win's score starts here, times the difficulty's number */

enum { BI_CLUMP, BI_SWIM, BI_BURN, BI_HIDE, BI_SLIME, BI_TYPES, BI_TYPE_ANY = 255 };
enum { BI_EASY, BI_NORMAL, BI_HARD, BI_DIFFS };
enum { BI_PLAY, BI_WON, BI_LOST };

enum { BI_G_NONE, BI_G_FREE, BI_G_HIDDEN, BI_G_HELD };                              /* a germ */
enum { BI_W_NONE, BI_W_BLOOD, BI_W_SQUEEZE, BI_W_CRAWL, BI_W_EAT, BI_W_DEAD };      /* a white cell */

/* what happened in the last step, for sounds and effects */
enum { BI_EV_EAT = 1, BI_EV_LEAK = 2, BI_EV_DIED = 4, BI_EV_GATE = 8, BI_EV_EATER = 16, BI_EV_PLUG = 32,
       BI_EV_ALARM = 64, BI_EV_REFUSED = 128, BI_EV_CRACK = 256, BI_EV_OUT = 512, BI_EV_DIVIDE = 1024 };

typedef struct bi_germ {
    float x, y, hx, hy;             /* its place, and the home it drifts to */
    float age, t_div;               /* seconds alive; seconds to its next division */
    float seen;                     /* a hider: seconds it stays huntable */
    uint8_t type, state, by;        /* by: the white cell eating it */
} bi_germ_t;

typedef struct bi_white {
    float x, y, t, health;          /* t: the state's timer */
    float ox, oy, order;            /* the alarm's place, and the seconds the order still holds */
    int16_t target;                 /* the germ it is after, or -1 */
    uint8_t state, meals, gate;
} bi_white_t;

typedef struct bi_gate { float x, rest; uint8_t on; } bi_gate_t;
typedef struct bi_eater { float x, y, t; uint16_t eaten; uint8_t on; } bi_eater_t;
typedef struct bi_crack {
    float x, y, t, plug;            /* t: seconds to its next germ; plug: 0 .. 1, shut at 1 */
    uint8_t left, type, paid, found; /* germs still to come; paid: the plug's cost is taken; found: its first germ
                                       has come through, so it shows and can be plugged */
} bi_crack_t;

typedef struct bi_input {
    float x, y;                     /* the crosshair, where the microscope looks */
    float focus;                    /* 0 shallow .. 1 deep */
    uint8_t alarm, alarm_all;       /* 1 on the step the button went down / is held past a tap */
    uint8_t gate, eater;            /* 1 on the step the button went down */
    uint8_t plug;                   /* 1 while the button is down */
} bi_input_t;

typedef struct bi_sim {
    bi_germ_t germ[BI_GERMS_MAX];
    bi_white_t white[BI_WHITES_MAX];
    bi_gate_t gate[BI_GATES_MAX];
    bi_eater_t eater[BI_EATERS_MAX];
    bi_crack_t crack[BI_CRACKS_MAX];
    uint32_t rng, seed, points;
    float time, fever, fever_peak, supply, alarm_x, alarm_y, alarm_t, eat_x, eat_y;
    int energy;
    unsigned alive, eaten, leaked, lost_cells, ev;
    uint8_t type, type2, diff, state, cracks;
} bi_sim_t;

/* what a difficulty changes */
typedef struct bi_diff {
    uint8_t cracks, budget, second, energy;     /* second: the cracks of the second infection */
    float gap, div_k, supply_s, fever_k;        /* seconds between a crack's germs; division time x; seconds between
                                                   white cells in the blood; fever x */
    float stagger;                              /* seconds from one crack's first germ to the next crack's */
} bi_diff_t;

static inline const bi_diff_t *bi_diff(unsigned d) {
    static const bi_diff_t table[BI_DIFFS] = {
        { 3, 10, 0, 12, 4.0f, 1.5f,  5.0f, 0.7f, 35.0f },
        { 4, 14, 1, 10, 3.5f, 1.0f,  6.0f, 1.0f, 62.0f },
        { 5, 20, 2, 7,  2.5f, 0.6f,  8.0f, 1.95f, 40.0f },
    };

    return &table[d < BI_DIFFS ? d : BI_NORMAL];
}

/* seconds between a germ's divisions, and how many a crack lets in for a budget of 1, by type */
static inline float bi_type_div_s(unsigned type) {
    static const float s[BI_TYPES] = { 14.0f, 22.0f, 26.0f, 15.0f, 18.0f };

    return s[type < BI_TYPES ? type : 0];
}

/* a crack's seconds between germs, times this, by type: swimmers come in a rush, burners one at a time */
static inline float bi_type_gap(unsigned type) {
    static const float k[BI_TYPES] = { 1.0f, 0.45f, 1.6f, 1.0f, 1.0f };

    return k[type < BI_TYPES ? type : 0];
}

static inline float bi_type_budget(unsigned type) {
    static const float k[BI_TYPES] = { 1.0f, 2.0f, 0.4f, 1.0f, 1.0f };

    return k[type < BI_TYPES ? type : 0];
}

/* ---- small helpers ------------------------------------------------------------------------------------------------ */

static inline uint32_t bi_rnd_(bi_sim_t *s) {
    uint32_t x = s->rng;

    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return s->rng = x;
}

static inline float bi_rndf_(bi_sim_t *s) { return (float)(bi_rnd_(s) >> 8) * (1.0f / 16777216.0f); }   /* 0 .. 1 */

static inline float bi_dist2_(float ax, float ay, float bx, float by) { return sh4der_len2_(ax - bx, ay - by); }

/* a step of `d` toward (tx, ty); 1 when it arrived */
static inline int bi_toward_(float *x, float *y, float tx, float ty, float d) {
    const float dx = tx - *x, dy = ty - *y, d2 = sh4der_len2_(dx, dy);

    if (d2 <= d * d) { *x = tx; *y = ty; return 1; }
    {
        const float k = d * shz_inv_sqrtf(d2);

        *x += dx * k; *y += dy * k;
    }
    return 0;
}

/* a point held inside the tissue, clear of its edges */
static inline void bi_in_tissue_(float *x, float *y) {
    *x = sh4der_clamp_(*x, BI_X0 + 8.0f, BI_X1 - 8.0f);
    *y = sh4der_clamp_(*y, BI_Y0 + 8.0f, BI_WALL_Y - 12.0f);
}

/* 1 when a white cell or a big eater may take this germ */
static inline int bi_germ_open(const bi_germ_t *g) {
    return g->state == BI_G_FREE || (g->state == BI_G_HIDDEN && g->seen > 0.0f);
}

static inline float bi_germ_coat(const bi_germ_t *g) {
    return g->type == BI_SLIME ? sh4der_sat_(g->age * (1.0f / BI_COAT_S)) : 0.0f;
}

/* a burner's circle now; 0 for the other types */
static inline float bi_germ_burn_r(const bi_germ_t *g) {
    return g->type == BI_BURN && g->state != BI_G_NONE ? BI_BURN_R * sh4der_sat_(g->age * (1.0f / BI_BURN_GROW_S)) : 0.0f;
}

/* the seconds a white cell needs to eat it */
static inline float bi_germ_eat_s(const bi_germ_t *g) {
    return (g->state == BI_G_HIDDEN ? 2.0f * BI_EAT_S : BI_EAT_S) + BI_COAT_EAT_S * bi_germ_coat(g);
}

static inline int bi_crack_open(const bi_crack_t *c) { return c->left > 0u && c->plug < 1.0f; }

static inline int bi_germ_add_(bi_sim_t *s, unsigned type, float x, float y, float hx, float hy) {
    int i;

    for (i = 0; i < BI_GERMS_MAX; i++)
        if (s->germ[i].state == BI_G_NONE) {
            bi_germ_t *g = &s->germ[i];

            memset(g, 0, sizeof *g);
            g->type = (uint8_t)type;
            g->state = BI_G_FREE;
            g->x = x; g->y = y;
            bi_in_tissue_(&hx, &hy);
            g->hx = hx; g->hy = hy;
            g->t_div = bi_type_div_s(type) * bi_diff(s->diff)->div_k * (0.8f + 0.4f * bi_rndf_(s));
            return i;
        }
    return -1;
}

static inline void bi_score_(bi_sim_t *s, float x, float y) {
    s->points += 10u * (s->diff + 1u);
    s->energy++;
    s->eaten++;
    s->eat_x = x; s->eat_y = y;
    s->ev |= BI_EV_EAT;
}

/* ---- a new game --------------------------------------------------------------------------------------------------- */

/* type: BI_CLUMP .. BI_SLIME, or BI_TYPE_ANY for one picked by the seed. */
static inline void bi_init(bi_sim_t *s, uint32_t seed, unsigned diff, unsigned type) {
    const bi_diff_t *d;
    unsigned i;

    memset(s, 0, sizeof *s);
    s->seed = seed;
    s->rng = seed * 2654435761u + 0x9e3779b9u;
    if (!s->rng) s->rng = 1u;
    for (i = 0; i < 8u; i++) bi_rnd_(s);
    s->diff = (uint8_t)(diff < BI_DIFFS ? diff : BI_NORMAL);
    d = bi_diff(s->diff);
    s->type = (uint8_t)(type < BI_TYPES ? type : bi_rnd_(s) % BI_TYPES);
    s->type2 = (uint8_t)((s->type + 1u + bi_rnd_(s) % (BI_TYPES - 1u)) % BI_TYPES);
    s->energy = d->energy;
    s->supply = 1.0f;
    s->cracks = d->cracks;
    for (i = 0; i < d->cracks; i++) {
        bi_crack_t *c = &s->crack[i];
        const float slice = (BI_X1 - BI_X0 - 40.0f) / (float)d->cracks;
        const unsigned t = i + d->second >= d->cracks ? s->type2 : s->type;   /* the last cracks: the second infection */
        float n = (float)d->budget * bi_type_budget(t);

        c->x = BI_X0 + 20.0f + slice * ((float)i + 0.15f + 0.7f * bi_rndf_(s));
        c->y = BI_Y0 + 15.0f + 45.0f * bi_rndf_(s);
        c->type = (uint8_t)t;
        c->left = (uint8_t)(n < 2.0f ? 2.0f : n);
        c->t = 2.0f + d->stagger * (float)i;                                      /* one after another */
    }
    for (i = 0; i < BI_WHITES_MAX; i++) s->white[i].target = -1;
}

/* ---- one step ------------------------------------------------------------------------------------------------------ */

static inline void bi_step_input_(bi_sim_t *s, const bi_input_t *in) {
    unsigned i, n;

    if ((in->alarm || in->alarm_all) && s->alarm_t <= 0.0f) {
        for (i = 0; i < BI_WHITES_MAX; i++) {
            bi_white_t *w = &s->white[i];

            if (w->state != BI_W_CRAWL) continue;
            if (!in->alarm_all && bi_dist2_(w->x, w->y, in->x, in->y) > BI_ALARM_R * BI_ALARM_R) continue;
            w->ox = in->x; w->oy = in->y;
            bi_in_tissue_(&w->ox, &w->oy);
            w->order = BI_ALARM_S;
            w->target = -1;
        }
        s->alarm_x = in->x; s->alarm_y = in->y; s->alarm_t = 0.5f;
        s->ev |= BI_EV_ALARM;
    }

    if (in->gate) {
        int ok = s->energy >= BI_COST_GATE && sh4der_abs_(in->y - BI_WALL_Y) < 15.0f && in->x > BI_X0 + 10.0f && in->x < BI_X1 - 10.0f;
        int slot = -1;

        for (i = 0; i < BI_GATES_MAX; i++) {
            if (!s->gate[i].on) { if (slot < 0) slot = (int)i; }
            else if (sh4der_abs_(s->gate[i].x - in->x) < 20.0f) ok = 0;
        }
        if (ok && slot >= 0) {
            s->gate[slot].on = 1u; s->gate[slot].x = in->x; s->gate[slot].rest = 0.0f;
            s->energy -= BI_COST_GATE;
            s->ev |= BI_EV_GATE;
        } else s->ev |= BI_EV_REFUSED;
    }

    if (in->eater) {
        int ok = s->energy >= BI_COST_EATER && in->y < BI_WALL_Y - 10.0f && in->y > BI_Y0 && in->x > BI_X0 && in->x < BI_X1;
        int slot = -1;

        for (i = 0; i < BI_EATERS_MAX; i++) {
            if (!s->eater[i].on) { if (slot < 0) slot = (int)i; }
            else if (bi_dist2_(s->eater[i].x, s->eater[i].y, in->x, in->y) < 20.0f * 20.0f) ok = 0;
        }
        if (ok && slot >= 0) {
            memset(&s->eater[slot], 0, sizeof s->eater[slot]);
            s->eater[slot].on = 1u; s->eater[slot].x = in->x; s->eater[slot].y = in->y;
            s->energy -= BI_COST_EATER;
            s->ev |= BI_EV_EATER;
        } else s->ev |= BI_EV_REFUSED;
    }

    if (in->plug)
        for (i = 0, n = 0; i < s->cracks && !n; i++) {
            bi_crack_t *c = &s->crack[i];

            if (!c->found || c->plug >= 1.0f || bi_dist2_(c->x, c->y, in->x, in->y) > BI_PLUG_R * BI_PLUG_R) continue;
            n = 1;
            if (!c->paid) {
                if (s->energy < BI_COST_PLUG) { s->ev |= BI_EV_REFUSED; continue; }
                s->energy -= BI_COST_PLUG;
                c->paid = 1u;
            }
            c->plug += BI_DT * (1.0f / BI_PLUG_S);
            if (c->plug >= 1.0f) { c->plug = 1.0f; s->ev |= BI_EV_PLUG; }
        }
}

static inline void bi_step_cracks_(bi_sim_t *s) {
    unsigned i;

    for (i = 0; i < s->cracks; i++) {
        bi_crack_t *c = &s->crack[i];
        float a, sn, cs, r;

        if (!bi_crack_open(c)) continue;
        c->t -= BI_DT;
        if (c->t > 0.0f) continue;
        a = 6.2831853f * bi_rndf_(s);
        r = 6.0f + 12.0f * bi_rndf_(s);
        sh4der_sincos_(a, &sn, &cs);
        if (bi_germ_add_(s, c->type, c->x, c->y, c->x + r * cs, c->y + r * sn) >= 0) {
            c->left--;
            c->found = 1u;
            s->ev |= BI_EV_CRACK;
        }
        c->t = bi_diff(s->diff)->gap * bi_type_gap(c->type);
    }
}

static inline void bi_step_germs_(bi_sim_t *s, const bi_input_t *in) {
    const int look = in->focus >= BI_LOOK_FOCUS;
    unsigned alive = 0;
    int i;

    for (i = 0; i < BI_GERMS_MAX; i++) {
        bi_germ_t *g = &s->germ[i];

        if (g->state == BI_G_NONE) continue;
        alive++;
        g->age += BI_DT;
        if (g->seen > 0.0f) g->seen -= BI_DT;
        if (g->state == BI_G_HELD) continue;

        if (g->type == BI_SWIM) {
            g->y += BI_SWIM_SPEED * (1.0f + BI_SWIM_HARDER * (float)s->diff) * BI_DT;
            g->x += 3.0f * BI_DT * shz_sinf(1.7f * g->age + (float)i);
            if (g->y >= BI_WALL_Y - 1.0f) {                    /* into the blood */
                g->state = BI_G_NONE;
                alive--;
                s->leaked++;
                s->fever += BI_SWIM_JUMP * bi_diff(s->diff)->fever_k;
                s->ev |= BI_EV_LEAK;
                continue;
            }
        } else if (g->state == BI_G_FREE) {
            bi_toward_(&g->x, &g->y, g->hx, g->hy, 4.0f * BI_DT);
            g->x += 6.0f * BI_DT * (bi_rndf_(s) - 0.5f);
            g->y += 6.0f * BI_DT * (bi_rndf_(s) - 0.5f);
            if (g->type == BI_HIDE && g->age >= BI_HIDE_AFTER_S) g->state = BI_G_HIDDEN;
        }
        if (g->state == BI_G_HIDDEN && look && bi_dist2_(g->x, g->y, in->x, in->y) < BI_LOOK_R * BI_LOOK_R) g->seen = BI_SEEN_S;

        g->t_div -= BI_DT;
        if (g->t_div <= 0.0f) {
            const float away = g->type == BI_BURN ? 30.0f : g->type == BI_HIDE ? 12.0f : 5.0f + 3.0f * bi_rndf_(s);
            float sn, cs;

            g->t_div = bi_type_div_s(g->type) * bi_diff(s->diff)->div_k * (0.8f + 0.4f * bi_rndf_(s));
            sh4der_sincos_(6.2831853f * bi_rndf_(s), &sn, &cs);
            if (bi_germ_add_(s, g->type, g->type == BI_SWIM ? g->x + 3.0f * cs : g->x, g->type == BI_SWIM ? g->y - 2.0f : g->y,
                             g->type == BI_SWIM ? g->x : g->hx + away * cs, g->type == BI_SWIM ? g->y : g->hy + away * sn) >= 0) {
                alive++;
                s->ev |= BI_EV_DIVIDE;
            }
        }
    }
    s->alive = alive;
}

/* the nearest germ a white cell may take inside r of (x, y) that no other white cell is after; -1 when none */
static inline int bi_find_germ_(const bi_sim_t *s, float x, float y, float r, int self) {
    float best = r * r;
    int i, k, at = -1;

    for (i = 0; i < BI_GERMS_MAX; i++) {
        const bi_germ_t *g = &s->germ[i];
        float d2;

        if (!bi_germ_open(g)) continue;
        d2 = bi_dist2_(g->x, g->y, x, y);
        if (d2 >= best) continue;
        for (k = 0; k < BI_WHITES_MAX; k++)
            if (k != self && s->white[k].state == BI_W_CRAWL && s->white[k].target == i) break;
        if (k < BI_WHITES_MAX) continue;
        best = d2; at = i;
    }
    return at;
}

static inline void bi_white_dies_(bi_sim_t *s, bi_white_t *w) {
    if (w->state == BI_W_EAT && w->target >= 0 && s->germ[w->target].state == BI_G_HELD)
        s->germ[w->target].state = s->germ[w->target].type == BI_HIDE && s->germ[w->target].age >= BI_HIDE_AFTER_S ? BI_G_HIDDEN : BI_G_FREE;
    w->state = BI_W_DEAD;
    w->t = BI_CORPSE_S;
    w->target = -1;
    s->lost_cells++;
    s->ev |= BI_EV_DIED;
}

static inline void bi_step_whites_(bi_sim_t *s) {
    unsigned tissue = 0;
    int i, k;

    for (i = 0; i < BI_WHITES_MAX; i++)
        if (s->white[i].state >= BI_W_SQUEEZE && s->white[i].state <= BI_W_EAT) tissue++;
    for (k = 0; k < BI_GATES_MAX; k++) if (s->gate[k].rest > 0.0f) s->gate[k].rest -= BI_DT;

    s->supply -= BI_DT;
    if (s->supply <= 0.0f) {
        s->supply = bi_diff(s->diff)->supply_s;
        for (i = 0; i < BI_WHITES_MAX; i++)
            if (s->white[i].state == BI_W_NONE) {
                bi_white_t *w = &s->white[i];

                memset(w, 0, sizeof *w);
                w->state = BI_W_BLOOD; w->x = BI_X0; w->y = BI_BLOOD_Y; w->health = 1.0f; w->target = -1;
                break;
            }
    }

    for (i = 0; i < BI_WHITES_MAX; i++) {
        bi_white_t *w = &s->white[i];

        switch (w->state) {
        case BI_W_BLOOD: {
            const float x0 = w->x;

            w->x += BI_BLOOD_SPEED * BI_DT;
            for (k = 0; k < BI_GATES_MAX && tissue < BI_TISSUE_MAX; k++) {
                bi_gate_t *g = &s->gate[k];

                if (!g->on || g->rest > 0.0f || !(x0 < g->x && g->x <= w->x)) continue;
                w->state = BI_W_SQUEEZE; w->t = BI_SQUEEZE_S; w->x = g->x; w->y = BI_WALL_Y; w->gate = (uint8_t)k;
                g->rest = BI_GATE_REST_S;
                tissue++;
                s->ev |= BI_EV_OUT;
                break;
            }
            if (w->state == BI_W_BLOOD && w->x > BI_X1) w->state = BI_W_NONE;
            break;
        }
        case BI_W_SQUEEZE:
            w->t -= BI_DT;
            w->y = BI_WALL_Y - 4.0f * (1.0f - w->t * (1.0f / BI_SQUEEZE_S));
            if (w->t <= 0.0f) { w->state = BI_W_CRAWL; w->y = BI_WALL_Y - 4.0f; }
            break;
        case BI_W_CRAWL: {
            bi_germ_t *g;

            if (w->order > 0.0f) w->order -= BI_DT;
            if (w->target >= 0 && !bi_germ_open(&s->germ[w->target])) w->target = -1;
            if (w->target < 0 && w->order <= 0.0f) w->target = (int16_t)bi_find_germ_(s, w->x, w->y, BI_SENSE_R, i);
            if (w->target < 0 && w->order > 0.0f) {
                if (bi_toward_(&w->x, &w->y, w->ox, w->oy, BI_CRAWL_SPEED * BI_DT) || bi_dist2_(w->x, w->y, w->ox, w->oy) < 12.0f * 12.0f)
                    w->order = 0.0f;
                break;
            }
            if (w->target < 0) break;
            g = &s->germ[w->target];
            bi_toward_(&w->x, &w->y, g->x, g->y, BI_CRAWL_SPEED * BI_DT);
            if (bi_dist2_(w->x, w->y, g->x, g->y) <= BI_CATCH_R * BI_CATCH_R) {
                w->t = bi_germ_eat_s(g);
                w->state = BI_W_EAT;
                g->state = BI_G_HELD; g->by = (uint8_t)i;
            }
            break;
        }
        case BI_W_EAT:
            w->t -= BI_DT;
            if (w->t <= 0.0f) {
                bi_germ_t *g = &s->germ[w->target];

                bi_score_(s, g->x, g->y);
                g->state = BI_G_NONE;
                w->target = -1;
                w->state = BI_W_CRAWL;
                if (++w->meals >= BI_MEALS) bi_white_dies_(s, w);
            }
            break;
        case BI_W_DEAD:
            w->t -= BI_DT;
            for (k = 0; k < BI_EATERS_MAX; k++)
                if (s->eater[k].on && bi_dist2_(s->eater[k].x, s->eater[k].y, w->x, w->y) < BI_EATER_R * BI_EATER_R) w->t -= 4.0f * BI_DT;
            if (w->t <= 0.0f) w->state = BI_W_NONE;
            break;
        default: break;
        }

        if (w->state == BI_W_CRAWL || w->state == BI_W_EAT) {          /* the burners' poison */
            for (k = 0; k < BI_GERMS_MAX; k++) {
                const float r = bi_germ_burn_r(&s->germ[k]);

                if (r > 0.0f && bi_dist2_(s->germ[k].x, s->germ[k].y, w->x, w->y) < r * r) { w->health -= BI_BURN_HURT * BI_DT; break; }
            }
            if (w->health <= 0.0f) bi_white_dies_(s, w);
        }
    }
}

static inline void bi_step_eaters_(bi_sim_t *s) {
    int i, k;

    for (k = 0; k < BI_EATERS_MAX; k++) {
        bi_eater_t *e = &s->eater[k];
        float best = BI_EATER_R * BI_EATER_R;
        int at = -1;

        if (!e->on) continue;
        if (e->t > 0.0f) { e->t -= BI_DT; continue; }
        for (i = 0; i < BI_GERMS_MAX; i++) {
            const float d2 = bi_dist2_(s->germ[i].x, s->germ[i].y, e->x, e->y);

            if (bi_germ_open(&s->germ[i]) && d2 < best) { best = d2; at = i; }
        }
        if (at < 0) continue;
        e->t = BI_EATER_S + BI_COAT_EAT_S * bi_germ_coat(&s->germ[at]);
        bi_score_(s, s->germ[at].x, s->germ[at].y);
        s->germ[at].state = BI_G_NONE;
        e->eaten++;
    }
}

static inline void bi_step_fever_(bi_sim_t *s) {
    float load = 0.0f;
    unsigned open = 0;
    int i;

    for (i = 0; i < BI_GERMS_MAX; i++)
        if (s->germ[i].state != BI_G_NONE) load += s->germ[i].type == BI_BURN ? 3.0f : 1.0f;
    for (i = 0; i < BI_WHITES_MAX; i++) if (s->white[i].state == BI_W_DEAD) load += 0.5f;
    if (load > BI_FEVER_TOL) s->fever += (load - BI_FEVER_TOL) * BI_FEVER_RATE * bi_diff(s->diff)->fever_k * BI_DT;
    else s->fever -= BI_FEVER_COOL * BI_DT;
    if (s->fever < 0.0f) s->fever = 0.0f;
    if (s->fever > s->fever_peak) s->fever_peak = s->fever;

    for (i = 0; i < (int)s->cracks; i++) open += (unsigned)bi_crack_open(&s->crack[i]);
    if (s->fever >= 1.0f) { s->fever = 1.0f; s->state = BI_LOST; }
    else if (!open) {
        unsigned alive = 0;

        for (i = 0; i < BI_GERMS_MAX; i++) alive += s->germ[i].state != BI_G_NONE;
        if (!alive) s->state = BI_WON;
    }
}

/* One step of BI_DT. Does nothing once the game is won or lost. */
static inline void bi_step(bi_sim_t *s, const bi_input_t *in) {
    if (s->state != BI_PLAY) return;
    s->ev = 0;
    s->time += BI_DT;
    if (s->alarm_t > 0.0f) s->alarm_t -= BI_DT;
    bi_step_input_(s, in);
    bi_step_cracks_(s);
    bi_step_germs_(s, in);
    bi_step_whites_(s);
    bi_step_eaters_(s);
    bi_step_fever_(s);
}

/* ---- the score ----------------------------------------------------------------------------------------------------- */

/* The game's score now. Each germ eaten is 10 points times the difficulty's number (1, 2, 3). A win adds BI_WIN_BASE
   times that number, up to 3,000 for speed (all of it under two minutes, none past seven), up to 2,000 for a low
   highest fever and 100 for each white cell alive in the tissue. A loss is held under BI_WIN_BASE times the number, so
   a win always scores more than a loss on the same difficulty. */
static inline uint32_t bi_score(const bi_sim_t *s) {
    const uint32_t k = (uint32_t)s->diff + 1u, base = BI_WIN_BASE * k;
    uint32_t v = s->points;
    int i;

    if (s->state != BI_WON) return v < base ? v : base - 1u;
    v += base;
    v += (uint32_t)(3000.0f * sh4der_sat_((420.0f - s->time) * (1.0f / 300.0f))) * k;
    v += (uint32_t)(2000.0f * (1.0f - sh4der_sat_(s->fever_peak))) * k;
    for (i = 0; i < BI_WHITES_MAX; i++)
        if (s->white[i].state >= BI_W_SQUEEZE && s->white[i].state <= BI_W_EAT) v += 100u * k;
    return v;
}

#endif

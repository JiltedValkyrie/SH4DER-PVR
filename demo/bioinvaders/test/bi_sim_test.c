/* Bio Invaders: host test of the rules (demo/bioinvaders/bi_sim.h)

   demo/bioinvaders/test/bi_sim_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   What it checks:
     1 replay   the same seed and the same inputs give the same game, step for step; another seed gives another
     2 idle     a player who does nothing loses every infection on every difficulty, and nothing leaves its bounds on
                the way: germs in the tissue, white cells in the blood or the tissue, the fever 0 .. 1, energy never
                under 0, at most BI_TISSUE_MAX white cells in the tissue
     3 players  three scripted players of different skill (sloppy: slow, and a third of its moves wasted; average;
                good), each moving the crosshair no faster than a person. Over every infection and eight seeds each:
                on Easy the good one always wins and the average one mostly; on Normal the good one mostly wins,
                every infection at least once, and its wins take three to four minutes; on Hard the sloppy one never
                wins, the average one rarely, the good one sometimes. A better player never wins less often.
     4 score    a win scores more than any loss on the same difficulty; the score never falls during a game
     5 rules    a swimmer that reaches the wall raises the fever and is gone; a hider cannot be hunted until deep
                focus has looked at it; a white cell in a burner's circle dies and a big eater does not; a plug needs
                its energy and its time; a gate away from the wall is refused; a slime builder takes longer to eat

   Build (from the repository's root; SH4ZAM's software back end does the maths):
     cc -std=gnu11 -O2 -Wall -Wextra -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include \
        demo/bioinvaders/test/bi_sim_test.c <the three .c files of third_party/sh4zam/source/sw> -lm -o build/bi_sim_test
*/

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../bi_sim.h"

static unsigned checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; if (fails < 40u) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define STEPS_MAX (30 * 60 * 20)        /* twenty minutes of game */

static const char *const type_name[BI_TYPES] = { "clump", "swim", "burn", "hide", "slime" };
static const char *const diff_name[BI_DIFFS] = { "easy", "normal", "hard" };

/* the parts of a game that matter, as one number */
static uint32_t hash_of(const bi_sim_t *s) {
    uint32_t h = 2166136261u;
    int i;

#define MIX(v) do { uint32_t u_; float f_ = (float)(v); memcpy(&u_, &f_, 4u); h = (h ^ u_) * 16777619u; } while (0)
    for (i = 0; i < BI_GERMS_MAX; i++) { MIX(s->germ[i].state); MIX(s->germ[i].x); MIX(s->germ[i].y); }
    for (i = 0; i < BI_WHITES_MAX; i++) { MIX(s->white[i].state); MIX(s->white[i].x); MIX(s->white[i].y); }
    MIX(s->fever); MIX(s->points); MIX(s->energy); MIX(s->time); MIX(s->state);
#undef MIX
    return h;
}

static void bounds(const bi_sim_t *s) {
    unsigned tissue = 0, alive = 0;
    int i;

    for (i = 0; i < BI_GERMS_MAX; i++) {
        const bi_germ_t *g = &s->germ[i];

        if (g->state == BI_G_NONE) continue;
        alive++;
        CHECK(g->x >= BI_X0 - 6.0f && g->x <= BI_X1 + 6.0f && g->y >= BI_Y0 - 6.0f && g->y < BI_WALL_Y);
        CHECK(g->type < BI_TYPES && g->state <= BI_G_HELD);
        if (g->state == BI_G_HELD) CHECK(s->white[g->by].state == BI_W_EAT && s->white[g->by].target == i);
    }
    for (i = 0; i < BI_WHITES_MAX; i++) {
        const bi_white_t *w = &s->white[i];

        if (w->state == BI_W_NONE) continue;
        if (w->state == BI_W_BLOOD) CHECK(w->y == BI_BLOOD_Y && w->x >= BI_X0 && w->x <= BI_X1 + 2.0f);
        else CHECK(w->x >= BI_X0 && w->x <= BI_X1 && w->y >= BI_Y0 && w->y <= BI_WALL_Y);
        if (w->state >= BI_W_SQUEEZE && w->state <= BI_W_EAT) tissue++;
    }
    CHECK(tissue <= BI_TISSUE_MAX && alive <= BI_GERMS_MAX);
    CHECK(s->fever >= 0.0f && s->fever <= 1.0f && s->energy >= 0);
}

/* ---- the scripted players ------------------------------------------------------------------------------------------- */

/* How well a scripted player plays. */
typedef struct skill {
    const char *name;
    float speed;        /* the crosshair, per second */
    float think_s;      /* seconds between two looks at what to do next */
    float waste;        /* the share of those looks spent on something useless (a gate nobody needs, a false alarm) */
    float alarm_s;      /* seconds between two alarms */
    int gates;          /* gates it wants before anything else */
    int spare;          /* energy it keeps back before it plugs a crack */
    int looks;          /* 1: uses deep focus for hiders */
    int posts;          /* 1: spends spare energy on a big eater in the thickest colony */
} skill_t;

enum { SK_SLOPPY, SK_AVERAGE, SK_GOOD, SKILLS };

static const skill_t skills[SKILLS] = {
    { "sloppy",  45.0f, 2.5f,  0.35f, 9.0f, 3, 6, 0, 0 },
    { "average", 75.0f, 0.9f,  0.10f, 5.0f, 2, 2, 1, 0 },
    { "good",    110.0f, 0.25f, 0.0f, 3.5f, 2, 0, 1, 1 },
};

typedef struct bot {
    const skill_t *sk;
    float x, y, tx, ty, think, alarm_wait;
    uint32_t rng;
    int want;           /* 1 gate, 2 eater, 3 plug, 4 alarm at a germ, 5 a false alarm */
} bot_t;

static float bot_rnd(bot_t *b) {
    b->rng = b->rng * 1664525u + 1013904223u;
    return (float)(b->rng >> 8) * (1.0f / 16777216.0f);
}

static void bot_init(bot_t *b, unsigned skill, uint32_t seed) {
    memset(b, 0, sizeof *b);
    b->sk = &skills[skill];
    b->rng = seed * 747796405u + 2891336453u;
}

/* what to do next, and where */
static void bot_think(bot_t *b, const bi_sim_t *s) {
    const skill_t *sk = b->sk;
    float best = 1e30f;
    int i, k, urgent = -1;
    unsigned gates = 0, eaters = 0;

    b->want = 0;
    for (i = 0; i < BI_GATES_MAX; i++) gates += s->gate[i].on;
    for (i = 0; i < BI_EATERS_MAX; i++) eaters += s->eater[i].on;

    /* the germ that matters most: the swimmer nearest the wall, else the one nearest the crosshair */
    for (i = 0; i < BI_GERMS_MAX; i++) {
        const bi_germ_t *g = &s->germ[i];
        float d;

        if (g->state == BI_G_NONE) continue;
        d = g->type == BI_SWIM ? -1000.0f - g->y : bi_dist2_(g->x, g->y, b->x, b->y);
        if (d < best) { best = d; urgent = i; }
    }

    if (bot_rnd(b) < sk->waste) {
        if (gates < BI_GATES_MAX && s->energy >= BI_COST_GATE) {
            b->tx = BI_X0 + 20.0f + (BI_X1 - BI_X0 - 40.0f) * bot_rnd(b); b->ty = BI_WALL_Y; b->want = 1;
        } else {
            b->tx = BI_X0 + (BI_X1 - BI_X0) * bot_rnd(b); b->ty = BI_Y0 + (BI_WALL_Y - BI_Y0) * bot_rnd(b); b->want = 5;
        }
        return;
    }
    if ((int)gates < sk->gates && s->energy >= BI_COST_GATE) {
        float gx = urgent >= 0 ? s->germ[urgent].x : s->crack[0].x;

        for (k = 0; k < BI_GATES_MAX; k++) if (s->gate[k].on && sh4der_abs_(s->gate[k].x - gx) < 25.0f) gx += 45.0f;
        b->tx = sh4der_clamp_(gx, BI_X0 + 20.0f, BI_X1 - 20.0f); b->ty = BI_WALL_Y; b->want = 1;
        return;
    }
    if (eaters < BI_EATERS_MAX && s->energy >= BI_COST_EATER)
        for (i = 0; i < BI_GERMS_MAX; i++) {
            const bi_germ_t *g = &s->germ[i];

            if (g->state == BI_G_NONE || g->type != BI_BURN) continue;
            for (k = 0; k < BI_EATERS_MAX; k++)
                if (s->eater[k].on && bi_dist2_(s->eater[k].x, s->eater[k].y, g->x, g->y) < BI_EATER_R * BI_EATER_R) break;
            if (k == BI_EATERS_MAX) { b->tx = g->x + 6.0f; b->ty = g->y; b->want = 2; return; }
        }
    if (gates)
        for (i = 0; i < (int)s->cracks; i++) {
            const bi_crack_t *c = &s->crack[i];

            if (!bi_crack_open(c) || !c->found) continue;
            if (c->paid || s->energy >= BI_COST_PLUG + sk->spare) { b->tx = c->x; b->ty = c->y; b->want = 3; return; }
        }
    if (sk->posts && eaters < BI_EATERS_MAX && s->energy >= BI_COST_EATER + BI_COST_PLUG) {
        int at = -1, most = 4;                              /* a colony of five or more with no eater over it */

        for (i = 0; i < BI_GERMS_MAX; i++) {
            const bi_germ_t *g = &s->germ[i];
            int n = 0;

            if (g->state == BI_G_NONE || g->type == BI_SWIM) continue;
            for (k = 0; k < BI_EATERS_MAX; k++)
                if (s->eater[k].on && bi_dist2_(s->eater[k].x, s->eater[k].y, g->x, g->y) < BI_EATER_R * BI_EATER_R) break;
            if (k < BI_EATERS_MAX) continue;
            for (k = 0; k < BI_GERMS_MAX; k++)
                n += s->germ[k].state != BI_G_NONE && bi_dist2_(s->germ[k].x, s->germ[k].y, g->x, g->y) < 15.0f * 15.0f;
            if (n > most) { most = n; at = i; }
        }
        if (at >= 0) { b->tx = s->germ[at].x; b->ty = s->germ[at].y; b->want = 2; return; }
    }
    if (urgent >= 0) { b->tx = s->germ[urgent].x; b->ty = s->germ[urgent].y; b->want = 4; }
}

static void bot_input(bot_t *b, const bi_sim_t *s, bi_input_t *in) {
    int i, hidden = 0;

    memset(in, 0, sizeof *in);
    b->think -= BI_DT;
    b->alarm_wait -= BI_DT;
    if (b->think <= 0.0f) { b->think = b->sk->think_s; bot_think(b, s); }
    bi_toward_(&b->x, &b->y, b->tx, b->ty, b->sk->speed * BI_DT);
    in->x = b->x; in->y = b->y;
    for (i = 0; i < BI_GERMS_MAX && !hidden; i++) hidden = s->germ[i].state == BI_G_HIDDEN;
    in->focus = hidden && b->sk->looks ? 1.0f : 0.0f;
    if (bi_dist2_(b->x, b->y, b->tx, b->ty) > 4.0f) return;
    if (b->want == 1) { in->gate = 1u; b->want = 0; }
    else if (b->want == 2) { in->eater = 1u; b->want = 0; }
    else if (b->want == 3) in->plug = 1u;
    else if ((b->want == 4 || b->want == 5) && b->alarm_wait <= 0.0f) { in->alarm_all = 1u; b->alarm_wait = b->sk->alarm_s; }
}

/* a whole game; skill -1: nobody plays. Returns the steps taken. */
static int play(bi_sim_t *s, uint32_t seed, unsigned diff, unsigned type, int skill, int check) {
    bot_t b;
    bi_input_t in;
    uint32_t last = 0;
    int n;

    bi_init(s, seed, diff, type);
    bot_init(&b, skill < 0 ? 0u : (unsigned)skill, seed);
    memset(&in, 0, sizeof in);
    for (n = 0; n < STEPS_MAX && s->state == BI_PLAY; n++) {
        if (skill >= 0) bot_input(&b, s, &in);
        bi_step(s, &in);
        if (check && (n % 7) == 0) bounds(s);
        if (check) { const uint32_t v = bi_score(s); CHECK(v >= last || s->state != BI_PLAY); last = s->state == BI_PLAY ? v : last; }
    }
    return n;
}

/* ---- the tests ------------------------------------------------------------------------------------------------------ */

static void t_replay(void) {
    static bi_sim_t a, b;
    bot_t ba, bb;
    bi_input_t in;
    int n, same = 1, differ = 0;

    bi_init(&a, 1234u, BI_NORMAL, BI_TYPE_ANY);
    bi_init(&b, 1234u, BI_NORMAL, BI_TYPE_ANY);
    bot_init(&ba, SK_AVERAGE, 5u);
    bot_init(&bb, SK_AVERAGE, 5u);
    for (n = 0; n < 3000; n++) {
        bot_input(&ba, &a, &in); bi_step(&a, &in);
        bot_input(&bb, &b, &in); bi_step(&b, &in);
        if (hash_of(&a) != hash_of(&b)) same = 0;
    }
    CHECK(same);
    bi_init(&b, 1235u, BI_NORMAL, a.type);
    memset(&in, 0, sizeof in);
    bi_init(&a, 1234u, BI_NORMAL, a.type);
    for (n = 0; n < 600; n++) { bi_step(&a, &in); bi_step(&b, &in); }
    differ = hash_of(&a) != hash_of(&b);
    CHECK(differ);

    /* the seed picks every type sooner or later */
    {
        unsigned seen = 0, i;

        for (i = 1; i <= 64u; i++) { bi_init(&a, i, BI_NORMAL, BI_TYPE_ANY); seen |= 1u << a.type; CHECK(a.type2 != a.type && a.type2 < BI_TYPES); }
        CHECK(seen == (1u << BI_TYPES) - 1u);
    }
}

static void t_idle(void) {
    static bi_sim_t s;
    unsigned d, t;

    for (d = 0; d < BI_DIFFS; d++)
        for (t = 0; t < BI_TYPES; t++) {
            const int n = play(&s, 77u + t, d, t, -1, 1);

            CHECK(s.state == BI_LOST);
            CHECK(bi_score(&s) < BI_WIN_BASE * (d + 1u));
            printf("idle   %-6s %-5s lost after %5.1f s, %u germs alive\n", diff_name[d], type_name[t], (double)((float)n * BI_DT), s.alive);
        }
}

static void t_player(void) {
    static bi_sim_t s;
    enum { SEEDS = 8, GAMES = SEEDS * BI_TYPES };
    unsigned d, t, k, sk;

    for (d = 0; d < BI_DIFFS; d++) {
        unsigned wins[SKILLS] = { 0 }, type_wins[SKILLS][BI_TYPES];
        float secs[SKILLS] = { 0 };

        memset(type_wins, 0, sizeof type_wins);
        for (t = 0; t < BI_TYPES; t++)
            for (k = 0; k < SEEDS; k++)
                for (sk = 0; sk < SKILLS; sk++) {
                    const int n = play(&s, 100u * d + 10u * t + k + 1u, d, t, (int)sk, k == 0 && sk == SK_GOOD);
                    const uint32_t v = bi_score(&s);

                    if (s.state == BI_WON) { wins[sk]++; type_wins[sk][t]++; secs[sk] += (float)n * BI_DT; CHECK(v >= BI_WIN_BASE * (d + 1u)); }
                    else CHECK(s.state == BI_LOST && v < BI_WIN_BASE * (d + 1u));
                }
        for (sk = 0; sk < SKILLS; sk++) {
            printf("player %-6s %-7s won %2u of %u", diff_name[d], skills[sk].name, wins[sk], (unsigned)GAMES);
            if (wins[sk]) printf(", a win takes %5.1f s on average", (double)(secs[sk] / (float)wins[sk]));
            printf("   by type:");
            for (t = 0; t < BI_TYPES; t++) printf(" %s %u", type_name[t], type_wins[sk][t]);
            printf("\n");
        }

        /* the better player never does worse */
        CHECK(wins[SK_GOOD] >= wins[SK_AVERAGE] && wins[SK_AVERAGE] >= wins[SK_SLOPPY]);
        if (d == BI_EASY) {
            CHECK(wins[SK_GOOD] == GAMES && wins[SK_AVERAGE] * 10u >= GAMES * 8u);
        } else if (d == BI_NORMAL) {
            const float mean = wins[SK_GOOD] ? secs[SK_GOOD] / (float)wins[SK_GOOD] : 0.0f;

            CHECK(wins[SK_GOOD] * 10u >= GAMES * 8u);
            CHECK(mean >= 180.0f && mean <= 240.0f);                     /* a game of three to four minutes */
            for (t = 0; t < BI_TYPES; t++) CHECK(type_wins[SK_GOOD][t] >= 1u);
        } else {
            CHECK(wins[SK_SLOPPY] == 0u);                                /* never */
            CHECK(wins[SK_AVERAGE] * 10u <= GAMES * 2u);                 /* rarely */
            CHECK(wins[SK_GOOD] * 10u >= GAMES * 2u && wins[SK_GOOD] * 10u <= GAMES * 8u);   /* sometimes */
        }
    }
}

static void t_rules(void) {
    static bi_sim_t s;
    bi_input_t in;
    int i, n;

    memset(&in, 0, sizeof in);

    /* a swimmer reaches the wall: gone, and the fever jumps */
    bi_init(&s, 9u, BI_NORMAL, BI_SWIM);
    for (i = 0; i < BI_CRACKS_MAX; i++) s.crack[i].left = 0;
    bi_germ_add_(&s, BI_SWIM, 0.0f, BI_WALL_Y - 3.0f, 0.0f, 0.0f);
    s.germ[0].t_div = 100.0f;
    for (n = 0; n < 60 && !s.leaked; n++) bi_step(&s, &in);
    CHECK(s.leaked == 1u && s.germ[0].state == BI_G_NONE && s.fever >= BI_SWIM_JUMP * 0.99f);

    /* a hider: not huntable until deep focus has looked at it, then for BI_SEEN_S */
    bi_init(&s, 9u, BI_NORMAL, BI_HIDE);
    for (i = 0; i < BI_CRACKS_MAX; i++) s.crack[i].left = 0;
    bi_germ_add_(&s, BI_HIDE, 0.0f, 0.0f, 0.0f, 0.0f);
    s.germ[0].t_div = 1000.0f;
    in.x = 100.0f; in.y = 0.0f; in.focus = 1.0f;
    for (n = 0; n < (int)(BI_HIDE_AFTER_S / BI_DT) + 5; n++) bi_step(&s, &in);
    CHECK(s.germ[0].state == BI_G_HIDDEN && !bi_germ_open(&s.germ[0]));       /* deep focus, but looking elsewhere */
    in.x = s.germ[0].x; in.y = s.germ[0].y; in.focus = 0.0f;
    bi_step(&s, &in);
    CHECK(!bi_germ_open(&s.germ[0]));                                         /* looking at it, but shallow */
    in.focus = 1.0f;
    bi_step(&s, &in);
    CHECK(bi_germ_open(&s.germ[0]));
    in.focus = 0.0f;
    for (n = 0; n < (int)(BI_SEEN_S / BI_DT) + 2; n++) bi_step(&s, &in);
    CHECK(!bi_germ_open(&s.germ[0]));

    /* a burner's circle: a white cell in it dies; a big eater beside it eats the burner */
    bi_init(&s, 9u, BI_NORMAL, BI_BURN);
    for (i = 0; i < BI_CRACKS_MAX; i++) s.crack[i].left = 0;
    bi_germ_add_(&s, BI_BURN, 0.0f, 0.0f, 0.0f, 0.0f);
    s.germ[0].t_div = 1000.0f; s.germ[0].age = BI_BURN_GROW_S;
    s.white[0].state = BI_W_CRAWL; s.white[0].x = 10.0f; s.white[0].y = 0.0f; s.white[0].health = 0.1f; s.white[0].target = -1;
    memset(&in, 0, sizeof in);
    for (n = 0; n < 30; n++) bi_step(&s, &in);
    CHECK(s.white[0].state == BI_W_DEAD && s.lost_cells == 1u && s.germ[0].state == BI_G_FREE);
    s.energy = BI_COST_EATER;
    in.x = 8.0f; in.y = 0.0f; in.eater = 1u;
    bi_step(&s, &in);
    in.eater = 0u;
    CHECK(s.eater[0].on && (s.ev & BI_EV_EATER) && s.energy <= 1);
    for (n = 0; n < 60; n++) bi_step(&s, &in);
    CHECK(s.germ[0].state == BI_G_NONE && s.eater[0].eaten == 1u);

    /* a plug: refused without its energy; with it, shut after BI_PLUG_S held, and paid once */
    bi_init(&s, 9u, BI_EASY, BI_CLUMP);
    s.energy = BI_COST_PLUG + 2;
    memset(&in, 0, sizeof in);
    in.x = s.crack[0].x; in.y = s.crack[0].y; in.plug = 1u;
    bi_step(&s, &in);
    CHECK(s.crack[0].plug == 0.0f && s.energy == BI_COST_PLUG + 2);          /* not showing yet: nothing to plug */
    s.crack[0].found = 1u;
    s.energy = BI_COST_PLUG - 1;
    memset(&in, 0, sizeof in);
    in.x = s.crack[0].x; in.y = s.crack[0].y; in.plug = 1u;
    bi_step(&s, &in);
    CHECK((s.ev & BI_EV_REFUSED) && s.crack[0].plug == 0.0f);
    s.energy = BI_COST_PLUG + 2;
    for (n = 0; n < (int)(BI_PLUG_S / BI_DT) - 2; n++) bi_step(&s, &in);
    CHECK(s.crack[0].plug < 1.0f && s.crack[0].plug > 0.9f && bi_crack_open(&s.crack[0]));
    for (n = 0; n < 4; n++) bi_step(&s, &in);
    CHECK(s.crack[0].plug == 1.0f && !bi_crack_open(&s.crack[0]) && s.energy >= 2);

    /* a gate: refused away from the wall, taken on it, refused again right beside the first */
    bi_init(&s, 9u, BI_EASY, BI_CLUMP);
    memset(&in, 0, sizeof in);
    in.gate = 1u; in.x = 0.0f; in.y = 0.0f;
    bi_step(&s, &in);
    CHECK((s.ev & BI_EV_REFUSED) && !s.gate[0].on);
    in.y = BI_WALL_Y;
    bi_step(&s, &in);
    CHECK((s.ev & BI_EV_GATE) && s.gate[0].on && s.energy == bi_diff(BI_EASY)->energy - BI_COST_GATE);
    in.x = 10.0f;
    bi_step(&s, &in);
    CHECK((s.ev & BI_EV_REFUSED) && !s.gate[1].on);
    in.gate = 0u;
    for (n = 0; n < 30 * 12; n++) bi_step(&s, &in);                           /* white cells come out of it */
    for (i = 0, n = 0; i < BI_WHITES_MAX; i++) n += s.white[i].state >= BI_W_SQUEEZE && s.white[i].state <= BI_W_EAT;
    CHECK(n >= 1);

    /* a slime builder with a whole coat takes longer to eat than a clumper */
    {
        bi_germ_t a, b;

        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        a.type = BI_CLUMP; a.state = BI_G_FREE; a.age = 60.0f;
        b.type = BI_SLIME; b.state = BI_G_FREE; b.age = 60.0f;
        CHECK(bi_germ_eat_s(&a) == BI_EAT_S && bi_germ_eat_s(&b) == BI_EAT_S + BI_COAT_EAT_S);
        b.age = 0.0f;
        CHECK(bi_germ_eat_s(&b) == BI_EAT_S);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    t_replay();
    t_rules();
    t_idle();
    t_player();
    printf("bi_sim_test: %u checks, %u failed\n", checks, fails);
    return fails ? 1 : 0;
}

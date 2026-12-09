/* The Paper Dancers: the rules

   demo/thepaperdancers/pd_play.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "pd_play.c"): the state machine and every rule of the game, the camera, the sound
   effects and the effects. It fills pd_game, which every other module reads, and pd_view (pd_play.h), which the HUD
   reads. It never touches the PVR.

   THE STATES. The program boots into the title card: it comes up from black over CARD_IN_S, a slightly clear dark
   card with the game's name and PRESS START, and behind it the autopilot flies the four planes in their V over the ice
   while the camera sweeps slowly round them. The card holds until Start. Left alone for IDLE_S, it goes down to black
   and the attract mode starts: the autopilot flies all four seats through every level, then the score page and the
   high-score table, then the card again. Start on any pad, on the card or at any point of the attract mode, takes the
   screen down to black over CARD_OUT_S while the title song fades with it (pd_music_play), then starts a run with that
   pad joined to the plane choice and the level's song. On the plane choice each pad picks a plane by its paint (left
   and right, A to take it, B to put it back); Start on another pad joins the choice. When every pad that joined has
   taken a plane, the screen goes to black and the run starts with those planes only: a seat no pad took stays empty,
   with no autopilot in it. A run ends on the high-score table, which fades to black and brings back the card and the
   title song.

   A RUN. Each level scrolls forward while its script (pd_script.h) sends waves of enemies. When the script is done
   and the air is clear, the guardian comes, the scroll slows to a stop, and the camera holds over the ground under it.
   Its five outer parts guard its core: shoot each part until it breaks, then the core. When the core breaks, the
   guardian's pieces fly to the middle of the screen in one second, explode, and three film-negative rings grow from
   there (pd_fx_guardian_down); six seconds after the core broke, the level is clear and its bonus is counted. After the
   last level the results page shows each player's hits and points and the squadron's time; a score that enters the
   table asks the best player for three letters, then the table is saved to the memory card.

   THE PADS. Each pad flies one plane. During a run, Start on a pad with no plane takes the next free seat (the inner
   pair first) and the plane flies in from behind the camera; holding Start for two seconds leaves the game, and that
   plane is gone. Start on a pad that flies a plane pauses the
   game for everyone. A held fires; B is a barrel roll, during which shots pass through the plane. The stick (or the
   D-pad) moves the plane anywhere on the screen at its seat's depth, and it stays where the stick leaves it. The
   limits (plane_field) come from the chase camera, and keep the plane clear of the score at the top and above the
   ground.

   LIVES. The squadron shares 3 lives plus one per player. A plane takes 3 hits and goes down; 4 seconds later it
   rejoins from behind the camera, and a plane a pad flies takes one life to do so. Planes the autopilot flies (the
   title and the attract mode only) rejoin for nothing. When no life is left and every plane a pad flies is down, the game is over; Start within 10 seconds
   continues: that level starts again with fresh lives and the score kept.

   HITS. Every hit is a test between spheres in the world, on the SH-4. A turret sits on the ground under the
   formation's height, so a shot strikes it when the shot passes over it within its radius (a column from the ground up,
   not a sphere).

   DETERMINISM. Everything that looks random comes from one small generator that the attract mode seeds with a fixed
   number, and the autopilot reads only the time, its plane and one threat. With no pad pressed, the attract mode plays
   the same way every time, whatever the frame rate, because the rules always run in steps of PD_DT. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_curve.h"
#include "pd_fx.h"
#include "pd_play.h"
#include "pd_script.h"
#include "sh4der_rumble.h"
#include "sh4der_shake.h"

pd_game_t pd_game;
pd_view_t pd_view;

/* ---- the rules' numbers ------------------------------------------------------------------------------------------- */

#define PD_PI            3.14159265f
#define PD_TWO_PI        6.28318531f

#define CARD_IN_S        1.0f               /* the title card comes up from black */
#define CARD_OUT_S       1.0f               /* Start: the card (or the attract mode) goes down to black, the music with it */
#define IDLE_S           30.0f              /* the title with no button pressed for this long: the attract mode */
#define TITLE_LAP_S      26.0f              /* one slow sweep of the camera round the formation behind the card */
#define TITLE_ROLL_S     11.0f              /* the planes behind the card roll one after another this often */
#define FADE_IN_S        0.8f               /* a level comes up from black */
#define SELECT_IN_S      0.5f               /* the plane choice comes up from black */
#define SELECT_GO_S      1.5f               /* every pad has taken a plane: the run starts this much later */
#define SELECT_OUT_S     0.6f               /* the last part of that goes down to black */

#define SPAWN_D          46.0f              /* metres ahead of the formation's middle where an enemy in the air appears */
#define GONE_D           (-14.0f)           /* metres behind: gone (the camera is 10.5 m behind) */
#define LANE_X           4.0f               /* a wave's x of -1 .. 1 is this many metres across */

#define SHOT_SPEED       42.0f              /* a player's shot, metres per second ahead of the formation */
#define SHOT_LIFE        1.15f
#define SHOT_R           0.25f
#define CAM_UP           2.2f               /* the chase camera: this far over the planes, metres, */
#define CAM_BACK         9.0f               /* this far behind the V's middle (the outer seats stay in view), */
#define CAM_AT_DOWN      1.6f               /* looking at a point this far under the planes' height */
#define CAM_AT_AHEAD     16.0f              /* and this far ahead: a low view from straight behind */
#define BOLT_TAIL_M      3.2f               /* the streak behind a shot, metres (shorter while the shot is new) */
#define FIRE_GAP         0.15f              /* seconds between two shots of one plane */
#define FIRE_GAP_RAPID   0.075f
#define RAPID_S          8.0f

#define ESHOT_SPEED      11.0f              /* an enemy's shot, metres per second against the formation */
#define ESHOT_LIFE       5.0f
#define ESHOT_R          0.30f
#define EFIRE_GAP        1.0f               /* an enemy fires at most once per this many seconds */

#define PLANE_R          0.55f
#define PLANE_HP         3
#define FALL_S           1.1f               /* a downed plane falls this long, then bursts on the ground */
#define REJOIN_S         4.0f
#define SAFE_S           2.0f               /* after rejoining, shots pass through for this long */
#define ENTER_S          1.0f               /* a rejoining plane flies in from behind the camera */
#define ROLL_S           0.6f               /* a barrel roll */
#define ROLL_WAIT_S      1.0f               /* the wait after one before the next */
#define LIVES_MAX        9

#define FLY_EASE         10.0f              /* how fast a plane's speed follows the stick, per second */
#define FIELD_X          0.86f              /* the share of the screen's half width a plane may fly to, */
#define FIELD_UP         0.55f              /* of its half height above the middle (under the score), */
#define FIELD_DOWN       0.62f              /* and below it */
#define FIELD_GROUND     1.2f               /* metres: the lowest a plane flies over the ground */

#define PICK_R           1.1f
#define PICK_SPEED       4.0f
#define PICK_EVERY       6u                 /* one enemy in this many drops a pickup */

#define GUARD_D          20.0f              /* the guardian holds this far ahead of the formation's middle */
#define GUARD_ENTER_S    2.5f
#define GUARD_CORE_HP    20
#define GUARD_PART_HP    6
#define GUARD_RING_R     2.5f
#define DOWN_FLY_S       1.0f               /* the guardian's pieces fly to the middle of the screen */
#define DOWN_CLEAR_S     6.0f               /* the level is clear this long after the core broke */
#define DOWN_GONE_S      2.4f               /* the scattered pieces are gone by then */
#define CLEAR_S          4.5f               /* the level clear's screen; the next level follows */
#define CLEAR_FADE_S     0.8f               /* the last part of it fades to black */
#define OVER_S           10.0f              /* seconds to continue */
#define OVER_WAIT_S      1.5f               /* the last plane's fall before GAME OVER */
#define RESULTS_S        9.0f
#define SCORES_S         10.0f
#define ENTRY_S          30.0f
#define SAVE_AFTER_S     0.2f               /* "SAVING" is on screen this long before the save stalls the frame */

#define ATTRACT_SEED     0x50aced5u         /* the attract mode's fixed seed */
#define BANNER_S         3.0f

/* points (formation-flight.md, the score table) */
#define PTS_DART         100u
#define PTS_SPINNER      150u
#define PTS_TURRET       200u
#define PTS_PART         250u
#define PTS_GUARDIAN     2000u
#define PTS_LIFE_LEFT    500u

/* ---- what is in the air ------------------------------------------------------------------------------------------- */

typedef struct enemy {
    int live;
    uint8_t kind, path, fire;
    float age;                              /* seconds since it appeared */
    float x0;                               /* its lane, metres */
    float d;                                /* metres ahead of the formation's middle (in the air) */
    float wz;                               /* its fixed world z (on the ground) */
    float pos[3], yaw, pitch, roll;
    float vx;                               /* sideways speed, for the bank */
    int hp;
    float flash;
    float fire_s;                           /* seconds before it may fire */
    unsigned fan;                           /* the fan's next aim, 0 .. 2 */
    uint32_t phase;                         /* its own small variety */
} enemy_t;

typedef struct shot {
    int live;
    int seat;                               /* the plane that fired it */
    float pos[3], vel[3];
    float age;
} shot_t;

typedef struct pickup {
    int live;
    unsigned what;                          /* PD_PICK_* */
    float d, x, y;                          /* metres ahead of the formation's middle, across, up */
    float age;
} pickup_t;

typedef struct guard_part {
    float pos[3];
    float yaw, roll;
    int hp;
    int broken;
    float flash;
    float fire_s;
    float from[3];                          /* where it was when the core broke */
    float vel[3];                           /* its scatter after the explosion */
} guard_part_t;

/* each seat's private part of the plane */
typedef struct seat {
    float box_v[2];                         /* the box position's speed */
    float bank;                             /* the smoothed bank, radians */
    float fire_cd;
    int shot_n;                             /* shots fired, for the autopilot's quieter sound */
    int roll_dir;                           /* +1 right, -1 left */
    float fall_s;                           /* seconds since it went down; FALL_S and over: it has burst */
    float fall_v;                           /* its speed down while it falls */
    float safe_s;                           /* seconds left in which shots pass through */
    float enter_s;                          /* seconds left of flying in from behind */
    int join_lock;                          /* the pad that joined still holds Start: holding it does not leave */
} seat_t;

static enemy_t enemy[PD_ENEMIES_MAX];
static shot_t shot[PD_SHOTS_MAX];
static shot_t eshot[PD_ESHOTS_MAX];
static pickup_t pick[PD_PICKUPS_MAX];
static guard_part_t guard[PD_GUARD_PARTS];
static seat_t seat[PD_PLAYERS];

static int guard_on;                        /* 1: the guardian is in the air */
static float guard_t;                       /* seconds since it appeared */
static int guard_scatter;                   /* 1: the explosion has happened, the pieces fly apart */
static float down_centre[3];                /* where the pieces meet, in the world */
static unsigned wave_at, wave_sent;         /* the script's row, and the enemies of it already sent */
static float wave_next_s;                   /* the level time at which the row's next enemy goes */
static unsigned kills, picks_made;
static float speed_now;                     /* the scroll's speed before a pause */
static float over_wait;                     /* seconds since the last plane a pad flies went down with no life left */
static unsigned run_players;                /* the most pads that flew in this run */
static float low_beep_s;                    /* the second low-lives beep, counting down; 0 when none waits */
static uint32_t rng = ATTRACT_SEED;
static int prev_state = -1;
static float prev_state_t;                 /* the paused state's clock, given back on resume */

/* the way out of the title or the attract mode: the screen goes down to black over CARD_OUT_S, then a run (or the
   attract mode) starts */
enum { LEAVE_NONE, LEAVE_GAME, LEAVE_ATTRACT };
static int leave_to = LEAVE_NONE;
static int leave_port = -1;                 /* the pad that pressed Start, for LEAVE_GAME */
static float leave_t;                       /* seconds since the way out began */
static float title_roll_at;                 /* the title's next barrel rolls, on its clock */

/* the shake from explosions near the camera */
#define SHAKES 4u
static struct { float strength, age, pos[3]; uint32_t seed; } shake[SHAKES];
static sh4der_shake_params_t shake_p;

/* the initials' entry */
static int entry_dir[2];                    /* the last step's direction, up-down and left-right */
static float entry_rep[2];                  /* seconds before the held direction repeats */
static char last_initials[3] = { 'A', 'A', 'A' };


/* ---- small helpers ------------------------------------------------------------------------------------------------ */

static uint32_t rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static float rnd01(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }

static float smooth(float u) {              /* an ease in and out, 0 .. 1 */
    u = sh4der_sat_(u);
    return u * u * (3.0f - 2.0f * u);
}

static float smoother(float u) {            /* a softer ease, no jerk at either end */
    u = sh4der_sat_(u);
    return u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
}

static float ssin(float a) { float s, c; sh4der_sincos_(a, &s, &c); return s; }
static float scos(float a) { float s, c; sh4der_sincos_(a, &s, &c); return c; }

static uint32_t pal(unsigned role) { return pd_worlds[pd_game.level < PD_LEVELS ? pd_game.level : 0u]->pal[role]; }

static float gy(void) { return pd_game.scroll.ground_y; }
static float zmid(void) { return -pd_game.scroll.dist; }

static float dist2(const float a[3], const float b[3]) {
    return sh4der_len3_(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

/* the pan of a sound from its place across the formation */
static float pan_of(float x) { return sh4der_clamp_(x * (1.0f / 6.0f), -1.0f, 1.0f); }

/* sound effects are a little quieter in the attract mode */
static void sfx(unsigned id, float x, float vol) {
    pd_sfx(id, pan_of(x), pd_game.attract ? vol * 0.6f : vol);
}

/* a buzz of the rumble pack for something the players did or met; none while the autopilot flies */
static void buzz(float strength, unsigned frames) {
    if (!pd_game.attract) sh4der_rumble_buzz(strength, frames);
}

static void set_state(int s) {
    pd_game.state = s;
    pd_game.state_t = 0.0f;
}

static void banner(int b, int who) {
    pd_view.banner = b;
    pd_view.banner_s = 0.0f;
    pd_view.banner_seat = who;
}

static void add_shake(float strength, const float pos[3]) {
    unsigned i, best = 0u;

    for (i = 1u; i < SHAKES; i++) if (shake[i].strength * (1.0f - shake[i].age) < shake[best].strength * (1.0f - shake[best].age)) best = i;
    shake[best].strength = strength;
    shake[best].age = 0.0f;
    memcpy(shake[best].pos, pos, sizeof shake[best].pos);
    shake[best].seed = rnd();
}

static int seat_of_pad(int port) {
    unsigned i;

    for (i = 0; i < PD_PLAYERS; i++) if (pd_game.plane[i].pad == port) return (int)i;
    return -1;
}

static int pad_seats(void) {                /* seats a pad flies */
    unsigned i;
    int n = 0;

    for (i = 0; i < PD_PLAYERS; i++) n += pd_game.plane[i].pad >= 0;
    return n;
}

/* ---- setting up ---------------------------------------------------------------------------------------------------- */

static void clear_air(void) {
    memset(enemy, 0, sizeof enemy);
    memset(shot, 0, sizeof shot);
    memset(eshot, 0, sizeof eshot);
    memset(pick, 0, sizeof pick);
    memset(guard, 0, sizeof guard);
    guard_on = 0;
    guard_t = 0.0f;
    guard_scatter = 0;
    pd_game.guard_hp = -1.0f;
    pd_view.guard_in = 0.0f;
}

/* every plane whole, in its corner */
static void planes_reset(void) {
    unsigned i;

    for (i = 0; i < PD_PLAYERS; i++) {
        pd_plane_t *p = &pd_game.plane[i];

        p->hp = PLANE_HP;
        p->up = 1;
        p->down_s = 0.0f;
        p->roll_s = 0.0f;
        p->flash = 0.0f;
        p->box[0] = p->box[1] = 0.0f;
        p->yaw = p->pitch = p->roll = 0.0f;
        seat[i].box_v[0] = seat[i].box_v[1] = 0.0f;
        seat[i].bank = 0.0f;
        seat[i].fire_cd = 0.1f * (float)i;
        seat[i].shot_n = 0;
        seat[i].roll_dir = 0;
        seat[i].fall_v = 0.0f;
        seat[i].fall_s = 0.0f;
        seat[i].safe_s = 0.0f;
        seat[i].enter_s = 0.0f;
        pd_view.rapid_s[i] = 0.0f;
        pd_view.roll_wait_s[i] = 0.0f;
        if (p->empty) { p->up = 0; seat[i].fall_s = FALL_S; }
    }
}

static void start_level(unsigned level) {
    pd_game.level = level;
    pd_game.t = 0.0f;
    pd_game.scroll.dist = 0.0f;
    pd_game.scroll.speed = pd_scripts[level].speed;
    clear_air();
    wave_at = wave_sent = 0u;
    wave_next_s = 0.0f;
    over_wait = 0.0f;
    banner(PD_BAN_LEVEL, -1);
    sfx(PD_SFX_LSTART, 0.0f, 0.8f);
}

/* a run: score, lives and every plane's count from zero, the first level */
static void start_run(int attract) {
    unsigned i;

    pd_game.attract = attract;
    pd_game.score = 0u;
    pd_game.run_t = 0.0f;
    pd_view.levels_cleared = 0u;
    pd_view.won = 0;
    pd_view.saving = pd_view.saved = 0;
    pd_game.entry_row = -1;
    kills = picks_made = 0u;
    low_beep_s = 0.0f;
    memset(shake, 0, sizeof shake);
    for (i = 0; i < PD_PLAYERS; i++) pd_game.plane[i].points = pd_game.plane[i].hits = 0u;
    pd_game.players = (unsigned)pad_seats();
    run_players = pd_game.players;
    for (i = 0; i < PD_PLAYERS; i++) pd_game.plane[i].empty = !attract && pd_game.plane[i].pad < 0;
    pd_game.lives = 3 + (int)pd_game.players;
    planes_reset();
    pd_fx_reset();                          /* the title's level stays loaded, so the effects start again here */
    start_level(PD_LEVEL_ICE);
    set_state(PD_ST_PLAY);
}

static void free_all_seats(void) {
    unsigned i;

    for (i = 0; i < PD_PLAYERS; i++) { pd_game.plane[i].pad = -1; pd_game.plane[i].empty = 0; }
    pd_game.players = 0u;
}

/* the title card over the live formation on the ice; the title song (a no-op when it already plays, as after the
   attract mode) */
static void go_title(void) {
    free_all_seats();
    pd_game.attract = 1;                    /* the planes fly for show behind the card */
    clear_air();
    planes_reset();
    if (pd_game.level != PD_LEVEL_ICE) { pd_game.level = PD_LEVEL_ICE; pd_game.t = 0.0f; pd_game.scroll.dist = 0.0f; }
    pd_game.scroll.speed = pd_scripts[PD_LEVEL_ICE].speed;
    pd_view.banner = PD_BAN_NONE;
    pd_view.title_n++;
    title_roll_at = 0.6f * TITLE_ROLL_S;
    if (leave_to != LEAVE_GAME) pd_music_play(PD_SONG_TITLE);   /* a Start on the way here has asked for the level's */
    set_state(PD_ST_TITLE);
}

static void go_attract(void) {
    rng = ATTRACT_SEED;
    free_all_seats();
    start_run(1);
    set_state(PD_ST_ATTRACT);
}

static int join(int port);
static void go_select(int port);

/* Start on the title, in the attract mode or on the table after a run: the screen and the title song go down together,
   and the level's song comes in as the run starts (pd_music_play retries a switch that has to wait). A Start while
   the card goes down toward the attract mode turns it into this, carrying on from the black reached. */
static void begin_game(int port) {
    if (leave_to == LEAVE_GAME) return;
    if (leave_to == LEAVE_NONE) leave_t = 0.0f;
    leave_to = LEAVE_GAME;
    leave_port = port;
    sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
    pd_music_play(PD_SONG_LEVEL);
}

/* the title left alone: the card goes down to black, then the attract mode (the title song plays on) */
static void begin_attract(void) {
    if (leave_to != LEAVE_NONE) return;
    leave_to = LEAVE_ATTRACT;
    leave_t = 0.0f;
}

/* one step of the way out; the run or the attract mode starts once the screen is black */
static void leave_step(float dt) {
    int port;

    if (leave_to == LEAVE_NONE) return;
    leave_t += dt;
    if (leave_t < CARD_OUT_S) return;
    port = leave_port;
    if (leave_to == LEAVE_ATTRACT) {
        leave_to = LEAVE_NONE;
        go_attract();
        return;
    }
    leave_to = LEAVE_NONE;
    leave_port = -1;
    go_select(port);
}

/* the end of a run: the initials when the score enters the table, else the table */
static void end_run(void) {
    unsigned i;
    int best = -1;
    uint32_t top = 0u;

    pd_game.entry_row = -1;
    if (!pd_game.attract && pd_game.score > 0u && pd_scores_rank(&pd_game.scores, pd_game.score) >= 0) {
        for (i = 0; i < PD_PLAYERS; i++)
            if (pd_game.plane[i].pad >= 0 && (best < 0 || pd_game.plane[i].points > top)) { best = (int)i; top = pd_game.plane[i].points; }
        pd_view.entry_seat = best;
        memcpy(pd_game.entry, last_initials, sizeof pd_game.entry);
        pd_game.entry_at = 0u;
        pd_view.entry_left_s = ENTRY_S;
        entry_dir[0] = entry_dir[1] = 0;
        set_state(PD_ST_INITIALS);
        return;
    }
    set_state(PD_ST_SCORES);
}

/* ---- the pads: joining, leaving, pausing ---------------------------------------------------------------------------- */

/* an empty seat's plane comes into the V: it flies in from behind the camera, whole */
static void seat_enter(unsigned s) {
    pd_plane_t *p = &pd_game.plane[s];

    p->empty = 0;
    p->up = 1;
    p->hp = PLANE_HP;
    p->down_s = 0.0f;
    p->roll_s = 0.0f;
    p->roll = p->pitch = 0.0f;
    p->box[0] = p->box[1] = 0.0f;
    seat[s].box_v[0] = seat[s].box_v[1] = 0.0f;
    seat[s].fall_s = 0.0f;
    seat[s].fall_v = 0.0f;
    seat[s].enter_s = ENTER_S;
    seat[s].safe_s = SAFE_S;
}

static int join(int port) {
    unsigned i;

    if (seat_of_pad(port) >= 0) return -1;
    for (i = 0; i < PD_PLAYERS; i++) {
        if (pd_game.plane[i].pad >= 0) continue;
        if (pd_game.plane[i].empty) seat_enter(i);
        pd_game.plane[i].pad = port;
        seat[i].join_lock = 1;
        pd_game.players++;
        if (pd_game.players > run_players) run_players = pd_game.players;
        if (pd_game.lives < LIVES_MAX) pd_game.lives++;
        banner(PD_BAN_JOIN, (int)i);
        sfx(PD_SFX_JOIN, pd_game.plane[i].pos[0], 0.8f);
        return (int)i;
    }
    return -1;
}

static void leave(unsigned s) {
    pd_game.plane[s].pad = -1;
    if (!pd_game.attract) {                 /* no autopilot takes it over: the plane is gone */
        pd_game.plane[s].empty = 1;
        pd_game.plane[s].up = 0;
        seat[s].fall_s = FALL_S;
    }
    if (pd_game.players) pd_game.players--;
    banner(PD_BAN_LEAVE, (int)s);
    sfx(PD_SFX_MBACK, pd_game.plane[s].pos[0], 0.7f);
}

/* joining and leaving during play; 1 when a seated pad asked for the pause */
static int pads_in_play(int *pauser) {
    unsigned port;
    int want_pause = 0;

    for (port = 0; port < PD_PLAYERS; port++) {
        const pd_input_t *in = &pd_pads.pad[port];
        const int s = seat_of_pad((int)port);

        if (s >= 0 && !(in->held & CONT_START)) seat[s].join_lock = 0;
        if (s >= 0 && !seat[s].join_lock && pd_pads.start_held[port] >= 2.0f) { leave((unsigned)s); continue; }
        if (!(in->hit & CONT_START)) continue;
        if (s < 0) (void)join((int)port);
        else if (!want_pause) { want_pause = 1; *pauser = s; }
    }
    return want_pause;
}

/* ---- the planes ---------------------------------------------------------------------------------------------------- */

/* the nearest thing the autopilot should know of: a shot or body about to hit it, else what to aim at, else a pickup */
static const float *threat_for(const pd_plane_t *p) {
    const float *best = NULL;
    float bd = 49.0f;                       /* 7 m: closer than this is something to dodge */
    unsigned i;

    for (i = 0; i < PD_ESHOTS_MAX; i++)
        if (eshot[i].live && eshot[i].pos[2] < p->pos[2] + 1.0f) {
            const float d = dist2(eshot[i].pos, p->pos);

            if (d < bd) { bd = d; best = eshot[i].pos; }
        }
    for (i = 0; i < PD_ENEMIES_MAX; i++)
        if (enemy[i].live && enemy[i].kind != PD_K_TURRET && enemy[i].d > -1.0f) {
            const float d = dist2(enemy[i].pos, p->pos);

            if (d < bd) { bd = d; best = enemy[i].pos; }
        }
    if (best) return best;
    bd = 1.0e9f;                            /* nothing close: the nearest target ahead */
    for (i = 0; i < PD_ENEMIES_MAX; i++)
        if (enemy[i].live && enemy[i].pos[2] < p->pos[2] - 3.0f && enemy[i].pos[2] > p->pos[2] - 40.0f) {
            const float dx = enemy[i].pos[0] - p->pos[0], d = dx * dx + 0.02f * dist2(enemy[i].pos, p->pos);

            if (d < bd) { bd = d; best = enemy[i].pos; }
        }
    if (guard_on && pd_game.state != PD_ST_GUARD_DOWN) {
        const int core_open = guard[1].broken && guard[2].broken && guard[3].broken && guard[4].broken && guard[5].broken;

        for (i = 0; i < PD_GUARD_PARTS; i++) {
            float dx, d;

            if (i == 0u ? !core_open : guard[i].broken) continue;
            dx = guard[i].pos[0] - p->pos[0];
            d = dx * dx + 0.02f * dist2(guard[i].pos, p->pos);
            if (d < bd) { bd = d; best = guard[i].pos; }
        }
    }
    if (best) return best;
    for (i = 0; i < PD_PICKUPS_MAX; i++)
        if (pick[i].live) {
            static float at[PD_PICKUPS_MAX][3];

            /* a point ahead on the pickup's line, so the autopilot lines up on it and never dodges it */
            at[i][0] = pick[i].x; at[i][1] = pick[i].y; at[i][2] = shz_fminf(zmid() - pick[i].d, p->pos[2] - 8.0f);
            return at[i];
        }
    return NULL;
}

static void fire(unsigned s) {
    pd_plane_t *p = &pd_game.plane[s];
    seat_t *st = &seat[s];
    unsigned i;

    for (i = 0; i < PD_SHOTS_MAX; i++) {
        shot_t *o = &shot[i];

        if (o->live) continue;
        o->live = 1;
        o->seat = (int)s;
        o->age = 0.0f;
        o->pos[0] = p->pos[0] + ((st->shot_n & 1) ? 0.32f : -0.32f);
        o->pos[1] = p->pos[1] - 0.05f;
        o->pos[2] = p->pos[2] - 0.7f;
        o->vel[0] = 0.0f;
        o->vel[1] = 0.0f;
        o->vel[2] = -(pd_game.scroll.speed + SHOT_SPEED);
        st->shot_n++;
        if (p->pad >= 0) sfx(PD_SFX_SHOT1 + s, p->pos[0], 0.45f);
        else if (st->shot_n % 3 == 0) sfx(PD_SFX_SHOT1 + s, p->pos[0], 0.22f);
        return;
    }
}

static void plane_hit(unsigned s) {
    pd_plane_t *p = &pd_game.plane[s];

    if (!p->up || p->roll_s > 0.0f || seat[s].safe_s > 0.0f || seat[s].enter_s > 0.0f) return;
    p->hp--;
    pd_fx_plane_hit(s, p->pos);             /* sparks and paper in its paint, and its hit flash (pd_fx_plane_flash) */
    if (p->pad >= 0) buzz(1.0f, p->hp > 0 ? 12u : 24u);   /* a hit, or the plane down */
    if (p->hp > 0) { sfx(PD_SFX_PHIT, p->pos[0], 0.8f); return; }
    p->up = 0;
    p->down_s = REJOIN_S;
    seat[s].fall_s = 0.0f;
    seat[s].fall_v = 0.0f;
    pd_fx_explosion(p->pos, 1.2f, pd_seat_paint[s]);
    add_shake(0.35f, p->pos);
    sfx(PD_SFX_PDOWN, p->pos[0], 0.9f);
}

/* where seat s's plane may fly, as moves from its seat's place, metres: what the chase camera (cam_chase) sees at that
   seat's depth, less a margin, kept under the score and over the ground */
static void plane_field(unsigned s, float lo[2], float hi[2]) {
    const float d = CAM_BACK - pd_seat_home[s][2];   /* the seat's depth from the eye */
    const float h = d * shz_tanf(0.5f * PD_FOVY), w = h * (640.0f / 480.0f);
    const float mid = CAM_UP - d * (CAM_UP + CAM_AT_DOWN) / (CAM_BACK + CAM_AT_AHEAD);   /* the view's middle at that depth */

    lo[0] = -FIELD_X * w - pd_seat_home[s][0];
    hi[0] = FIELD_X * w - pd_seat_home[s][0];
    lo[1] = shz_fmaxf(mid - FIELD_DOWN * h, FIELD_GROUND - PD_FLY_Y) - pd_seat_home[s][1];
    hi[1] = mid + FIELD_UP * h - pd_seat_home[s][1];
}

/* one plane's step: where the pad or the autopilot moves it on the screen, its bank, roll, gun, fall and return */
static void plane_step(unsigned s, float dt, int frozen_input) {
    pd_plane_t *p = &pd_game.plane[s];
    seat_t *st = &seat[s];
    pd_input_t in;
    float tx, ty, lo[2], hi[2], roll_add = 0.0f;
    unsigned k;

    if (p->empty) {                         /* no one flies this seat: it is not in the air */
        p->up = 0;
        p->down_s = 0.0f;
        st->fall_s = FALL_S;
        return;
    }
    if (p->pad >= 0 && pd_pads.present[p->pad] && !frozen_input) in = pd_pads.pad[p->pad];
    else pd_autopilot(s, pd_game.t, p, p->up ? threat_for(p) : NULL, &in);
    if (frozen_input) { in.held &= ~(unsigned)CONT_A; in.hit = 0u; }

    p->flash = shz_fmaxf(p->flash - 2.5f * dt, 0.0f);
    if (st->safe_s > 0.0f) {                /* a soft pulse while shots pass through, slower than three per second */
        st->safe_s = shz_fmaxf(st->safe_s - dt, 0.0f);
        p->flash = shz_fmaxf(p->flash, 0.3f + 0.25f * ssin(PD_TWO_PI * 2.0f * st->safe_s));
    }
    if (pd_view.rapid_s[s] > 0.0f) pd_view.rapid_s[s] = shz_fmaxf(pd_view.rapid_s[s] - dt, 0.0f);
    if (pd_view.roll_wait_s[s] > 0.0f) pd_view.roll_wait_s[s] = shz_fmaxf(pd_view.roll_wait_s[s] - dt, 0.0f);

    if (!p->up) {                           /* down: fall and burst, then wait to rejoin */
        if (st->fall_s < FALL_S) {
            st->fall_s += dt;
            st->fall_v += 9.0f * dt;
            p->pos[1] -= st->fall_v * dt;
            p->pos[2] += 0.4f * pd_game.scroll.speed * dt;   /* it drops behind the formation */
            p->roll += (s & 1u ? -7.0f : 7.0f) * dt;
            p->pitch = shz_fmaxf(p->pitch - 1.4f * dt, -1.1f);
            if (st->fall_s >= FALL_S || p->pos[1] < gy() + 0.3f) {
                st->fall_s = FALL_S;
                p->pos[1] = shz_fmaxf(p->pos[1], gy() + 0.3f);
                pd_fx_explosion(p->pos, 2.2f, pd_seat_paint[s]);
                add_shake(0.25f, p->pos);
            }
        }
        if (p->down_s > 0.0f) p->down_s = shz_fmaxf(p->down_s - dt, 0.0f);
        if (p->down_s <= 0.0f && st->fall_s >= FALL_S && pd_game.state != PD_ST_OVER) {
            if (p->pad >= 0 && !pd_game.attract) {
                if (pd_game.lives <= 0) return;   /* no life left: it stays down */
                pd_game.lives--;
                if (pd_game.lives == 1) { low_beep_s = 0.25f; sfx(PD_SFX_LOWLIFE, 0.0f, 0.8f); }
            }
            p->up = 1;
            p->hp = PLANE_HP;
            p->roll = p->pitch = 0.0f;
            p->box[0] = p->box[1] = 0.0f;
            st->box_v[0] = st->box_v[1] = 0.0f;
            st->enter_s = ENTER_S;
            st->safe_s = SAFE_S;
            sfx(PD_SFX_REJOIN, pd_seat_home[s][0], 0.8f);
        }
        return;
    }

    /* the stick sets the plane's speed; it eases toward it, and the plane stays where the stick leaves it */
    tx = sh4der_clamp_(in.sx, -1.0f, 1.0f);
    ty = sh4der_clamp_(in.sy, -1.0f, 1.0f);
    if (p->roll_s > 0.0f) tx = sh4der_clamp_(tx + 0.7f * (float)st->roll_dir, -1.0f, 1.0f);
    plane_field(s, lo, hi);
    for (k = 0; k < 2u; k++) {
        const float want = PD_FLY_SPEED * (k ? ty : tx);

        st->box_v[k] += (want - st->box_v[k]) * shz_fminf(1.0f, FLY_EASE * dt);
        p->box[k] += st->box_v[k] * dt;
        if (p->box[k] > hi[k]) { p->box[k] = hi[k]; if (st->box_v[k] > 0.0f) st->box_v[k] = 0.0f; }
        if (p->box[k] < lo[k]) { p->box[k] = lo[k]; if (st->box_v[k] < 0.0f) st->box_v[k] = 0.0f; }
    }

    /* the barrel roll: B, when the last one's wait is over */
    if ((in.hit & CONT_B) && p->roll_s <= 0.0f && pd_view.roll_wait_s[s] <= 0.0f) {
        st->roll_dir = in.sx > 0.2f ? 1 : in.sx < -0.2f ? -1 : (pd_seat_home[s][0] > 0.0f ? 1 : -1);
        p->roll_s = ROLL_S;
        pd_view.roll_wait_s[s] = ROLL_S + ROLL_WAIT_S;
        sfx(PD_SFX_ROLL, p->pos[0], 0.6f);
    }
    if (p->roll_s > 0.0f) {
        p->roll_s = shz_fmaxf(p->roll_s - dt, 0.0f);
        roll_add = -(float)st->roll_dir * PD_TWO_PI * smoother(1.0f - p->roll_s * (1.0f / ROLL_S));
        if (p->roll_s <= 0.0f) roll_add = 0.0f;
    }

    /* the pose: bank into the sideways speed, nose up into the climb, a little yaw into the turn (Ry yaw, Rx pitch,
       Rz roll: a positive yaw turns left, a positive pitch is nose up, a positive roll lifts the right wing) */
    st->bank += (sh4der_clamp_(-0.14f * st->box_v[0], -0.95f, 0.95f) - st->bank) * shz_fminf(1.0f, 8.0f * dt);
    p->roll = st->bank + roll_add + 0.05f * ssin(1.1f * pd_game.t + 1.3f * (float)s);
    p->pitch = sh4der_clamp_(0.07f * st->box_v[1], -0.35f, 0.35f) + 0.03f * ssin(0.8f * pd_game.t + (float)s);
    p->yaw = sh4der_clamp_(-0.035f * st->box_v[0], -0.3f, 0.3f);

    p->pos[0] = pd_seat_home[s][0] + p->box[0];
    p->pos[1] = gy() + PD_FLY_Y + pd_seat_home[s][1] + p->box[1] + 0.07f * ssin(1.3f * pd_game.t + 2.0f * (float)s);
    p->pos[2] = zmid() + pd_seat_home[s][2];
    if (st->enter_s > 0.0f) {               /* rejoining: in from behind and above the camera */
        const float e = 1.0f - smoother(1.0f - st->enter_s * (1.0f / ENTER_S));

        st->enter_s = shz_fmaxf(st->enter_s - dt, 0.0f);
        p->pos[2] += 16.0f * e;
        p->pos[1] += 3.0f * e;
        p->pitch -= 0.25f * e;
    }

    /* the gun */
    st->fire_cd -= dt;
    if ((in.held & CONT_A) && st->fire_cd <= 0.0f && st->enter_s <= 0.0f) {
        fire(s);
        st->fire_cd = pd_view.rapid_s[s] > 0.0f ? FIRE_GAP_RAPID : FIRE_GAP;
    }
    if (st->fire_cd < -1.0f) st->fire_cd = -1.0f;
}

/* ---- enemies ------------------------------------------------------------------------------------------------------- */

static float enemy_r(unsigned kind) {
    return kind == PD_K_DART ? 0.75f : kind == PD_K_SPINNER ? 0.85f : kind == PD_K_TURRET ? 1.0f
         : kind == PD_K_GUARD_CORE ? 1.3f : 0.95f;
}

static uint32_t enemy_points(unsigned kind) {
    return kind == PD_K_DART ? PTS_DART : kind == PD_K_SPINNER ? PTS_SPINNER : kind == PD_K_TURRET ? PTS_TURRET : PTS_PART;
}

static void spawn(const pd_wave_t *w, unsigned k) {
    unsigned i;

    for (i = 0; i < PD_ENEMIES_MAX; i++) {
        enemy_t *e = &enemy[i];

        if (e->live) continue;
        memset(e, 0, sizeof *e);
        e->live = 1;
        e->kind = w->kind;
        e->path = w->path;
        e->fire = w->fire;
        e->x0 = w->x * LANE_X;
        e->phase = rnd();
        e->hp = w->kind == PD_K_DART ? 1 : w->kind == PD_K_SPINNER ? 2 : 3;
        e->fire_s = 0.8f + 0.6f * rnd01();
        e->fan = k % 3u;
        e->d = SPAWN_D + 1.5f * (float)(k & 1u);
        if (w->path == PD_PATH_GROUND) {
            e->x0 += (k & 1u) ? 1.2f : -1.2f;
            e->wz = zmid() - SPAWN_D - 4.0f;
        }
        return;
    }
}

static void script_step(void) {
    const pd_script_t *sc = &pd_scripts[pd_game.level];

    while (wave_at < sc->n) {
        const pd_wave_t *w = &sc->wave[wave_at];

        if (pd_game.t < w->t) return;
        if (wave_sent == 0u) wave_next_s = w->t;
        if (pd_game.t < wave_next_s) return;
        spawn(w, wave_sent);
        wave_sent++;
        wave_next_s += w->gap_s;
        if (wave_sent >= w->count) { wave_at++; wave_sent = 0u; }
    }
}

static int nearest_plane(const float at[3]) {
    unsigned i;
    int best = -1;
    float bd = 1.0e9f;

    for (i = 0; i < PD_PLAYERS; i++) {
        const pd_plane_t *p = &pd_game.plane[i];
        float d;

        if (!p->up || seat[i].enter_s > 0.0f) continue;
        d = dist2(p->pos, at);
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}

/* one enemy shot from `from` toward the nearest plane, its aim moved `side` metres across */
static int enemy_fire(const float from[3], float side) {
    const int tgt = nearest_plane(from);
    float dir[3];
    unsigned i, k;

    if (tgt < 0) return 0;
    for (i = 0; i < PD_ESHOTS_MAX; i++) {
        shot_t *o = &eshot[i];

        if (o->live) continue;
        for (k = 0; k < 3u; k++) dir[k] = pd_game.plane[tgt].pos[k] - from[k];
        dir[0] += side;
        sh4der_norm3_(dir);
        o->live = 1;
        o->seat = -1;
        o->age = 0.0f;
        memcpy(o->pos, from, sizeof o->pos);
        for (k = 0; k < 3u; k++) o->vel[k] = ESHOT_SPEED * dir[k];
        o->vel[2] -= pd_game.scroll.speed;  /* it keeps up with the formation's own flight */
        sfx(PD_SFX_ESHOT, from[0], 0.45f);
        return 1;
    }
    return 0;
}

static void drop_pickup(const float at[3]) {
    static const uint8_t order[5] = { PD_PICK_REPAIR, PD_PICK_RAPID, PD_PICK_REPAIR, PD_PICK_RAPID, PD_PICK_LIFE };
    unsigned i;

    for (i = 0; i < PD_PICKUPS_MAX; i++) {
        if (pick[i].live) continue;
        pick[i].live = 1;
        pick[i].what = order[picks_made++ % 5u];
        pick[i].d = zmid() - at[2];
        pick[i].x = sh4der_clamp_(at[0], -4.5f, 4.5f);
        pick[i].y = gy() + PD_FLY_Y;
        pick[i].age = 0.0f;
        return;
    }
}

static void enemy_down(enemy_t *e, int by) {
    pd_fx_explosion(e->pos, e->kind == PD_K_TURRET ? 2.4f : 1.8f, pal(PD_PAL_ENEMY));
    add_shake(0.12f, e->pos);
    sfx(PD_SFX_EDOWN, e->pos[0], 0.7f);
    if (by >= 0) {
        const uint32_t pts = enemy_points(e->kind);

        pd_game.score += pts;
        pd_game.plane[by].points += pts;
        pd_game.plane[by].hits++;
        if (++kills % PICK_EVERY == 0u) drop_pickup(e->pos);
    }
    e->live = 0;
}

static void enemy_step(enemy_t *e, float dt) {
    const float spd = e->kind == PD_K_DART ? (e->path == PD_PATH_SWOOP ? 11.0f : 13.0f) : 8.5f;
    const float ph = (float)(e->phase & 1023u) * (PD_TWO_PI / 1024.0f);
    float x, y, vx = 0.0f;

    e->age += dt;
    e->flash = shz_fmaxf(e->flash - 3.0f * dt, 0.0f);
    if (e->path == PD_PATH_GROUND) {        /* fixed to the ground: the formation flies over it */
        e->d = zmid() - e->wz;
        e->pos[0] = e->x0;
        e->pos[1] = gy() + 0.5f;
        e->pos[2] = e->wz;
        {
            const int tgt = nearest_plane(e->pos);

            if (tgt >= 0) {
                const float want = shz_atan2f(-(pd_game.plane[tgt].pos[0] - e->pos[0]), -(pd_game.plane[tgt].pos[2] - e->pos[2]));
                float dy = want - e->yaw;

                while (dy > PD_PI) dy -= PD_TWO_PI;
                while (dy < -PD_PI) dy += PD_TWO_PI;
                e->yaw += sh4der_clamp_(dy, -2.5f * dt, 2.5f * dt);
            }
        }
        e->pitch = 0.0f;
        e->roll = 0.0f;
    } else {
        e->d -= spd * dt;
        switch (e->path) {
        case PD_PATH_WEAVE:
            x = e->x0 + 2.6f * ssin(1.7f * e->age + ph);
            vx = 2.6f * 1.7f * scos(1.7f * e->age + ph);
            y = PD_FLY_Y + 0.25f + 0.45f * ssin(2.1f * e->age + ph);
            break;
        case PD_PATH_SWOOP: {
            const float side = e->x0 < 0.0f ? -1.0f : 1.0f, u = sh4der_sat_(e->age * (1.0f / 3.2f)), ee = smooth(u);
            const float x_end = -side * 2.5f + 0.4f * e->x0;

            x = sh4der_lerp_(side * 12.0f, x_end, ee);
            vx = (u < 1.0f) ? (x_end - side * 12.0f) * 6.0f * u * (1.0f - u) * (1.0f / 3.2f) : 0.0f;
            y = PD_FLY_Y + 0.2f + 2.2f * (1.0f - ee);
            break;
        }
        default:
            x = e->x0;
            y = PD_FLY_Y + 0.2f + 0.15f * ssin(3.0f * e->age + ph);
            break;
        }
        e->vx = vx;
        e->pos[0] = x;
        e->pos[1] = gy() + y;
        e->pos[2] = zmid() - e->d;
        e->yaw = shz_atan2f(-vx, -spd);     /* its nose along its way, toward the camera */
        e->pitch = 0.0f;
        e->roll = sh4der_clamp_(0.18f * vx, -0.9f, 0.9f);
        if (e->kind == PD_K_SPINNER) { e->yaw += 4.5f * e->age; e->roll = 0.35f * ssin(2.0f * e->age + ph); }
    }

    /* firing: in front of the formation, at most once per second */
    e->fire_s -= dt;
    if (e->fire != PD_FIRE_NONE && e->fire_s <= 0.0f && e->d > 7.0f && e->d < 40.0f
        && (pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_ATTRACT)) {
        float from[3];
        const float side = e->fire == PD_FIRE_SPREAD ? 1.8f * ((float)e->fan - 1.0f) : 0.0f;

        memcpy(from, e->pos, sizeof from);
        if (e->kind == PD_K_TURRET) from[1] += 0.9f;
        if (enemy_fire(from, side)) e->fan = (e->fan + 1u) % 3u;
        e->fire_s = EFIRE_GAP + 0.6f * rnd01();
    }
    if (e->d < GONE_D || e->age > 20.0f) e->live = 0;
}

/* ---- the guardian -------------------------------------------------------------------------------------------------- */

static int guard_core_open(void) {
    unsigned i;

    for (i = 1u; i < PD_GUARD_PARTS; i++) if (!guard[i].broken) return 0;
    return 1;
}

static void guard_health(void) {
    unsigned i;
    int hp = 0;

    for (i = 0; i < PD_GUARD_PARTS; i++) hp += guard[i].broken ? 0 : guard[i].hp;
    pd_game.guard_hp = (float)hp * (1.0f / (float)(GUARD_CORE_HP + (PD_GUARD_PARTS - 1u) * GUARD_PART_HP));
}

static void guard_appear(void) {
    unsigned i;

    memset(guard, 0, sizeof guard);
    for (i = 0; i < PD_GUARD_PARTS; i++) {
        guard[i].hp = i ? GUARD_PART_HP : GUARD_CORE_HP;
        guard[i].fire_s = 1.5f + 0.45f * (float)i;
    }
    guard_on = 1;
    guard_t = 0.0f;
    guard_scatter = 0;
    guard_health();
    banner(PD_BAN_GUARDIAN, -1);
    sfx(PD_SFX_GAPPEAR, 0.0f, 0.9f);
    buzz(0.4f, 15u);
}

/* where every piece is while the guardian fights */
static void guard_place(float dt) {
    const float enter = smoother(guard_t * (1.0f / GUARD_ENTER_S));
    const float cx = 2.4f * ssin(0.45f * guard_t), cy = gy() + PD_FLY_Y + 0.9f + 0.3f * ssin(1.1f * guard_t) + 9.0f * (1.0f - enter);
    const float cz = zmid() - GUARD_D - 14.0f * (1.0f - enter);
    unsigned i;

    pd_view.guard_in = enter;
    for (i = 0; i < PD_GUARD_PARTS; i++) {
        guard_part_t *g = &guard[i];

        g->flash = shz_fmaxf(g->flash - 3.0f * dt, 0.0f);
        if (i == 0u) {
            g->pos[0] = cx; g->pos[1] = cy; g->pos[2] = cz;
            g->yaw = PD_PI + 0.25f * ssin(0.7f * guard_t);
            g->roll = 0.2f * ssin(0.9f * guard_t);
        } else {
            const float a = 0.6f * guard_t + PD_TWO_PI * (float)(i - 1u) * 0.2f;

            g->pos[0] = cx + GUARD_RING_R * scos(a);
            g->pos[1] = cy + 1.4f * ssin(a);
            g->pos[2] = cz + 0.6f * ssin(2.0f * a);
            g->yaw = PD_PI;
            g->roll = a;
        }
    }
}

static void guard_fight(float dt) {
    unsigned i;
    const int open = guard_core_open();

    guard_t += dt;
    guard_place(dt);
    if (guard_t < GUARD_ENTER_S) return;
    for (i = 0; i < PD_GUARD_PARTS; i++) {
        guard_part_t *g = &guard[i];

        if (g->broken || (i == 0u && !open)) continue;
        g->fire_s -= dt;
        if (g->fire_s <= 0.0f) {
            (void)enemy_fire(g->pos, i == 0u ? 0.0f : 0.8f * scos((float)i));
            g->fire_s = (i == 0u ? EFIRE_GAP : 1.6f) + 0.5f * rnd01();
        }
    }
}

static void guard_struck(unsigned i, int by) {
    guard_part_t *g = &guard[i];

    if (i == 0u && !guard_core_open()) { pd_fx_hit(g->pos); return; }   /* the core is shielded: a spark, no harm */
    g->flash = 1.0f;
    g->hp--;
    pd_fx_hit(g->pos);
    if (g->hp > 0) { sfx(PD_SFX_EHIT, g->pos[0], 0.4f); guard_health(); return; }
    g->broken = 1;
    if (by >= 0) { pd_game.plane[by].hits++; }
    if (i) {
        pd_game.score += PTS_PART;
        if (by >= 0) pd_game.plane[by].points += PTS_PART;
        pd_fx_explosion(g->pos, 1.6f, pal(PD_PAL_ENEMY));
        add_shake(0.2f, g->pos);
        sfx(PD_SFX_EDOWN, g->pos[0], 0.8f);
        buzz(0.5f, 8u);
        guard_health();
        return;
    }
    /* the core: the guardian goes down */
    pd_game.score += PTS_GUARDIAN;
    if (by >= 0) pd_game.plane[by].points += PTS_GUARDIAN;
    pd_game.guard_hp = 0.0f;
    {
        unsigned k;

        for (k = 0; k < PD_GUARD_PARTS; k++) memcpy(guard[k].from, guard[k].pos, sizeof guard[k].from);
    }
    set_state(PD_ST_GUARD_DOWN);
}

/* the guardian going down: one second to the middle of the screen, the explosion, the pieces flying apart */
static void guard_down_step(float dt) {
    const pd_cam_t *c = &pd_game.cam;
    const float t = pd_game.state_t;
    float scr[3];
    unsigned i, k;

    guard_t += dt;
    for (k = 0; k < 3u; k++) down_centre[k] = c->view.e[k] + 12.0f * c->view.f[k];
    if (pd_cam_point(c, down_centre, scr) > c->near) { pd_game.guard_screen[0] = scr[0]; pd_game.guard_screen[1] = scr[1]; }
    if (t < DOWN_FLY_S) {
        const float e = smoother(t * (1.0f / DOWN_FLY_S));

        for (i = 0; i < PD_GUARD_PARTS; i++) {
            guard_part_t *g = &guard[i];
            const float a = PD_TWO_PI * (float)i / (float)PD_GUARD_PARTS, spread = i ? 1.2f * (1.0f - 0.6f * e) : 0.0f;

            for (k = 0; k < 3u; k++) g->pos[k] = sh4der_lerp_(g->from[k], down_centre[k], e);
            g->pos[0] += spread * scos(a) * e;
            g->pos[1] += spread * ssin(a) * e;
            g->roll += (3.0f + 9.0f * e) * dt;
            g->yaw += 2.0f * e * dt;
            g->flash = 0.6f * e;
        }
        return;
    }
    if (!guard_scatter) {                   /* one second: it explodes */
        guard_scatter = 1;
        pd_fx_explosion(down_centre, 7.0f, pal(PD_PAL_ACCENT));
        for (i = 0; i < PD_GUARD_PARTS; i++) {
            guard_part_t *g = &guard[i];
            const float a = PD_TWO_PI * ((float)i + 0.3f * rnd01()) / (float)PD_GUARD_PARTS;

            g->vel[0] = 11.0f * scos(a);
            g->vel[1] = 11.0f * ssin(a) + 3.0f;
            g->vel[2] = -4.0f + 8.0f * rnd01();
            if (i) pd_fx_explosion(g->pos, 2.0f, pal(PD_PAL_ENEMY));
        }
        pd_fx_guardian_down(pd_game.guard_screen[0], pd_game.guard_screen[1]);
        add_shake(1.0f, down_centre);
        sfx(PD_SFX_GDOWN, 0.0f, 1.0f);
        buzz(1.0f, 30u);
    }
    for (i = 0; i < PD_GUARD_PARTS; i++) {
        guard_part_t *g = &guard[i];

        for (k = 0; k < 3u; k++) g->pos[k] += g->vel[k] * dt;
        g->vel[1] -= 6.0f * dt;
        g->roll += 8.0f * dt;
        g->yaw += 5.0f * dt;
        g->flash = shz_fmaxf(g->flash - 1.5f * dt, 0.0f);
    }
    if (t >= DOWN_GONE_S) guard_on = 0;
}

/* ---- shots, hits and pickups --------------------------------------------------------------------------------------- */

static void shots_step(float dt) {
    unsigned i, j, k;
    const int guard_hittable = guard_on && pd_game.state != PD_ST_GUARD_DOWN && guard_t >= GUARD_ENTER_S * 0.6f;

    for (i = 0; i < PD_SHOTS_MAX; i++) {
        shot_t *o = &shot[i];

        if (!o->live) continue;
        o->age += dt;
        for (k = 0; k < 3u; k++) o->pos[k] += o->vel[k] * dt;
        if (o->age > SHOT_LIFE) { o->live = 0; continue; }
        for (j = 0; j < PD_ENEMIES_MAX && o->live; j++) {
            enemy_t *e = &enemy[j];
            const float r = enemy_r(e->kind) + SHOT_R;

            if (!e->live) continue;
            if (e->kind == PD_K_TURRET ? sh4der_len2_(o->pos[0] - e->pos[0], o->pos[2] - e->pos[2]) > r * r
                                       : dist2(o->pos, e->pos) > r * r) continue;
            o->live = 0;
            e->flash = 1.0f;
            pd_fx_hit(o->pos);
            if (--e->hp <= 0) enemy_down(e, o->seat);
            else sfx(PD_SFX_EHIT, e->pos[0], 0.4f);
        }
        if (!o->live || !guard_hittable) continue;
        for (j = 0; j < PD_GUARD_PARTS; j++) {
            const float r = enemy_r(j ? PD_K_GUARD_PART : PD_K_GUARD_CORE) + SHOT_R;

            if (guard[j].broken || dist2(o->pos, guard[j].pos) > r * r) continue;
            o->live = 0;
            guard_struck(j, o->seat);
            break;
        }
    }

    for (i = 0; i < PD_ESHOTS_MAX; i++) {
        shot_t *o = &eshot[i];

        if (!o->live) continue;
        o->age += dt;
        for (k = 0; k < 3u; k++) o->pos[k] += o->vel[k] * dt;
        if (o->age > ESHOT_LIFE || o->pos[2] > zmid() - GONE_D || o->pos[1] < gy()) { o->live = 0; continue; }
        for (j = 0; j < PD_PLAYERS; j++) {
            const pd_plane_t *p = &pd_game.plane[j];
            const float r = PLANE_R + ESHOT_R;

            if (!p->up || dist2(o->pos, p->pos) > r * r) continue;
            if (p->roll_s > 0.0f || seat[j].safe_s > 0.0f) continue;   /* it passes through */
            o->live = 0;
            plane_hit(j);
            break;
        }
    }

    /* a plane flying into an enemy: both are struck */
    for (j = 0; j < PD_PLAYERS; j++) {
        const pd_plane_t *p = &pd_game.plane[j];

        if (!p->up) continue;
        for (i = 0; i < PD_ENEMIES_MAX; i++) {
            enemy_t *e = &enemy[i];
            const float r = PLANE_R + enemy_r(e->kind) * 0.8f;

            if (!e->live || e->kind == PD_K_TURRET || dist2(p->pos, e->pos) > r * r) continue;
            if (p->roll_s > 0.0f || seat[j].safe_s > 0.0f || seat[j].enter_s > 0.0f) continue;
            plane_hit(j);
            enemy_down(e, -1);
        }
    }
}

static void pickups_step(float dt) {
    unsigned i, j;

    for (i = 0; i < PD_PICKUPS_MAX; i++) {
        pickup_t *k = &pick[i];
        float at[3];

        if (!k->live) continue;
        k->age += dt;
        k->d -= PICK_SPEED * dt;
        if (k->d < GONE_D) { k->live = 0; continue; }
        at[0] = k->x;
        at[1] = k->y + 0.25f * ssin(3.0f * k->age);
        at[2] = zmid() - k->d;
        for (j = 0; j < PD_PLAYERS; j++) {
            pd_plane_t *p = &pd_game.plane[j];

            if (!p->up || dist2(at, p->pos) > PICK_R * PICK_R) continue;
            k->live = 0;
            if (k->what == PD_PICK_REPAIR) p->hp = PLANE_HP;
            else if (k->what == PD_PICK_RAPID) pd_view.rapid_s[j] = RAPID_S;
            else if (pd_game.lives < LIVES_MAX) pd_game.lives++;
            p->flash = 0.7f;
            sfx(PD_SFX_PICKUP, p->pos[0], 0.8f);
            if (p->pad >= 0) buzz(0.4f, 6u);
            break;
        }
    }
}

/* ---- the camera ---------------------------------------------------------------------------------------------------- */

static void cam_set(const float eye[3], const float at[3], float roll) {
    pd_cam_t *c = &pd_game.cam;
    sh4der_shake_t sum;
    unsigned i, k;

    sh4der_shake_zero(&sum);
    for (i = 0; i < SHAKES; i++)
        if (shake[i].strength > 0.0f)
            (void)sh4der_shake_add_at(&shake_p, shake[i].strength, shake[i].age, shz_sqrtf(dist2(shake[i].pos, eye)), shake[i].seed, &sum);
    memcpy(c->eye, eye, sizeof c->eye);
    memcpy(c->target, at, sizeof c->target);
    /* the shake moves eye and target together, in the last frame's camera axes */
    for (k = 0; k < 3u; k++) {
        const float d = sum.offset[0] * c->view.r[k] + sum.offset[1] * c->view.u[k] + sum.offset[2] * c->view.f[k];

        c->eye[k] += d;
        c->target[k] += d;
    }
    roll += sum.roll;
    c->up[0] = ssin(roll);
    c->up[1] = scos(roll);
    c->up[2] = 0.0f;
    c->fovy = PD_FOVY;
    c->near = PD_NEAR;
    pd_cam_build(c);
}

/* straight behind and above the middle of the way, on every level: it does not follow the planes sideways or lean */
static void cam_chase(void) {
    float eye[3], at[3];

    eye[0] = 0.0f;  eye[1] = gy() + PD_FLY_Y + CAM_UP;      eye[2] = zmid() + CAM_BACK;
    at[0] = 0.0f;   at[1] = gy() + PD_FLY_Y - CAM_AT_DOWN;  at[2] = zmid() - CAM_AT_AHEAD;
    cam_set(eye, at, 0.0f);
}

/* behind the title card: a slow sweep that goes on as long as the card holds, from behind the V, high, round to its
   left front quarter, low, and back; u 0 is the chase camera's place, u 1 the low front quarter */
static void cam_title(float dt) {
    const float t = pd_game.state_t;
    const float u = 0.5f - 0.5f * scos(PD_TWO_PI * t * (1.0f / TITLE_LAP_S));
    const float ang = 2.3f * u, r = sh4der_lerp_(CAM_BACK - 0.8f, 8.5f, u), h = sh4der_lerp_(CAM_UP, 0.9f, u);
    const float cy = gy() + PD_FLY_Y, cz = zmid() + 0.8f;
    float eye[3], at[3];

    (void)dt;
    eye[0] = -r * ssin(ang) * 0.85f;
    eye[1] = cy + h;
    eye[2] = cz + r * scos(ang);
    at[0] = 0.0f;
    at[1] = cy + sh4der_lerp_(-CAM_AT_DOWN, 0.3f, u);
    at[2] = cz + sh4der_lerp_(-CAM_AT_AHEAD - 0.8f, 0.0f, u);
    cam_set(eye, at, 0.05f * ssin(PD_TWO_PI * 0.07f * t));
}

/* ---- the states ---------------------------------------------------------------------------------------------------- */

/* ---- the plane choice ---- */

static int sel_dir[PD_PLAYERS];             /* the stick's last side on each port, for one step per push */
static int sel_vdir[PD_PLAYERS];            /* and its last up or down */

/* 1 when a pad other than `port` has taken the plane at `at` */
static int sel_taken(int at, unsigned port) {
    unsigned q;

    for (q = 0; q < PD_PLAYERS; q++)
        if (q != port && pd_view.sel_on[q] && pd_view.sel_locked[q] && pd_view.sel_at[q] == at) return 1;
    return 0;
}

static int sel_hovered(int at, unsigned port) {
    unsigned q;

    for (q = 0; q < PD_PLAYERS; q++) if (q != port && pd_view.sel_on[q] && !pd_view.sel_menu[q] && pd_view.sel_at[q] == at) return 1;
    return 0;
}

static int card_of_seat(unsigned s) {
    int k;

    for (k = 0; k < (int)PD_PLAYERS; k++) if (pd_seat_left_to_right[k] == s) return k;
    return 0;
}

/* a pad joins the choice, its cursor on the first plane no other pad is on (the inner pair first) */
static void sel_join(unsigned port) {
    unsigned s, pass;

    pd_view.sel_on[port] = 1;
    pd_view.sel_locked[port] = 0;
    pd_view.sel_menu[port] = 0;
    pd_view.sel_at[port] = card_of_seat(0u);
    sel_dir[port] = sel_vdir[port] = 0;
    for (pass = 0; pass < 2u; pass++)
        for (s = 0; s < PD_PLAYERS; s++) {
            const int at = card_of_seat(s);

            if (sel_taken(at, port) || (pass == 0u && sel_hovered(at, port))) continue;
            pd_view.sel_at[port] = at;
            pass = 2u;
            break;
        }
    sfx(PD_SFX_JOIN, 0.0f, 0.8f);
}

/* one step left or right per push of the stick or the D-pad (they arrive merged in sx) */
static int sel_axis(unsigned port, const pd_input_t *in) {
    const int side = in->sx > 0.5f ? 1 : in->sx < -0.5f ? -1 : 0;
    const int d = side != sel_dir[port] ? side : 0;

    sel_dir[port] = side;
    return d;
}

/* the same for up (1) and down (-1): between the cards and MAIN MENU */
static int sel_vaxis(unsigned port, const pd_input_t *in) {
    const int side = in->sy > 0.5f ? 1 : in->sy < -0.5f ? -1 : 0;
    const int d = side != sel_vdir[port] ? side : 0;

    sel_vdir[port] = side;
    return d;
}

/* the title's Start, once the screen is black: the plane choice over the live formation, the pad that pressed in it */
static void go_select(int port) {
    unsigned p;

    free_all_seats();
    clear_air();
    planes_reset();
    pd_game.attract = 1;                    /* the four planes fly for show behind the cards */
    for (p = 0; p < PD_PLAYERS; p++) pd_view.sel_on[p] = pd_view.sel_locked[p] = pd_view.sel_menu[p] = 0;
    pd_view.sel_go_s = -1.0f;
    pd_view.banner = PD_BAN_NONE;
    set_state(PD_ST_SELECT);
    if (port >= 0 && port < (int)PD_PLAYERS) sel_join((unsigned)port);
}

/* every pad that joined took a plane: the run, with those planes only */
static void select_begin_run(void) {
    unsigned p;

    free_all_seats();
    for (p = 0; p < PD_PLAYERS; p++) {
        if (!pd_view.sel_on[p] || !pd_view.sel_locked[p]) continue;
        {
            const unsigned s = pd_seat_left_to_right[pd_view.sel_at[p]];

            pd_game.plane[s].pad = (int)p;
            seat[s].join_lock = 1;          /* a Start still held from the choice neither pauses nor leaves */
        }
    }
    start_run(0);
}

static void select_step(float dt) {
    unsigned port, i;
    int joined = 0, ready = 1, go_now = 0;

    pd_game.t += dt;
    pd_game.scroll.dist += pd_game.scroll.speed * dt;
    for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, 1);
    for (port = 0; port < PD_PLAYERS; port++) {
        const pd_input_t *in = &pd_pads.pad[port];

        if (!pd_view.sel_on[port]) {
            if (in->hit & CONT_START) sel_join(port);
            continue;
        }
        if (pd_view.sel_locked[port]) {
            if (in->hit & CONT_B) { pd_view.sel_locked[port] = 0; sfx(PD_SFX_MBACK, 0.0f, 0.7f); }
            else if (in->hit & CONT_START) go_now = 1;
            continue;
        }
        {
            const int d = sel_axis(port, in), v = sel_vaxis(port, in);
            int at = pd_view.sel_at[port], k;

            if (pd_view.sel_menu[port]) {   /* on MAIN MENU: A or Start goes back to the disc's menu */
                if (in->hit & (CONT_A | CONT_START)) {
                    pd_game.quit = 1;
                    sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
                } else if (in->hit & CONT_B) {
                    pd_view.sel_on[port] = pd_view.sel_menu[port] = 0;
                    sfx(PD_SFX_MBACK, 0.0f, 0.7f);
                } else if (v > 0) {
                    pd_view.sel_menu[port] = 0;
                    sfx(PD_SFX_MMOVE, 0.0f, 0.6f);
                }
                continue;
            }
            if (v < 0 && pd_game.menu_ok) {
                pd_view.sel_menu[port] = 1;
                sfx(PD_SFX_MMOVE, 0.0f, 0.6f);
                continue;
            }
            if (d) {
                for (k = 0; k < (int)PD_PLAYERS - 1; k++) {
                    at = (at + d + (int)PD_PLAYERS) % (int)PD_PLAYERS;
                    if (!sel_taken(at, port)) break;
                }
                if (at != pd_view.sel_at[port]) { pd_view.sel_at[port] = at; sfx(PD_SFX_MMOVE, 0.0f, 0.6f); }
            }
            if ((in->hit & (CONT_A | CONT_START)) && !sel_taken(pd_view.sel_at[port], port)) {
                pd_view.sel_locked[port] = 1;
                sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
            } else if (in->hit & CONT_B) {
                pd_view.sel_on[port] = 0;
                sfx(PD_SFX_MBACK, 0.0f, 0.7f);
            }
        }
    }
    for (port = 0; port < PD_PLAYERS; port++) {
        joined += pd_view.sel_on[port];
        if (pd_view.sel_on[port] && !pd_view.sel_locked[port]) ready = 0;
    }
    if (!joined) { go_title(); return; }   /* the last pad backed out */
    if (!ready) { pd_view.sel_go_s = -1.0f; return; }
    if (pd_view.sel_go_s < 0.0f) pd_view.sel_go_s = 0.0f;
    else pd_view.sel_go_s += dt;
    if (go_now && pd_view.sel_go_s < SELECT_GO_S - SELECT_OUT_S) pd_view.sel_go_s = SELECT_GO_S - SELECT_OUT_S;
    if (pd_view.sel_go_s >= SELECT_GO_S) select_begin_run();
}

static int any_start(int *port) {
    unsigned p;

    for (p = 0; p < PD_PLAYERS; p++) if (pd_pads.pad[p].hit & CONT_START) { *port = (int)p; return 1; }
    return 0;
}

/* the air and the formation for one step of a level being flown (play, attract, the guardian, the clear, game over) */
static void fly(float dt, int input_frozen) {
    const pd_script_t *sc = &pd_scripts[pd_game.level];
    const int fighting = pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_ATTRACT;
    float target_speed = sc->speed;
    unsigned i;
    int alive = 0;

    pd_game.t += dt;
    if (fighting) script_step();
    for (i = 0; i < PD_ENEMIES_MAX; i++) if (enemy[i].live) { enemy_step(&enemy[i], dt); alive += enemy[i].live && enemy[i].kind != PD_K_TURRET; }
    if (fighting && !guard_on && wave_at >= sc->n && pd_game.t >= sc->guard_t && (alive == 0 || pd_game.t >= sc->guard_t + 6.0f))
        guard_appear();
    if (guard_on && pd_game.state != PD_ST_GUARD_DOWN) guard_fight(dt);
    else if (guard_on) guard_down_step(dt);
    if (guard_on || pd_game.state == PD_ST_GUARD_DOWN) target_speed = 0.0f;
    if (pd_game.state == PD_ST_CLEAR && pd_game.state_t > 2.0f) target_speed = sc->speed * 2.5f;   /* off to the next */
    pd_game.scroll.speed += (target_speed - pd_game.scroll.speed) * shz_fminf(1.0f, 1.1f * dt);
    pd_game.scroll.dist += pd_game.scroll.speed * dt;

    for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, input_frozen);
    shots_step(dt);
    pickups_step(dt);
    if (low_beep_s > 0.0f && (low_beep_s -= dt) <= 0.0f) sfx(PD_SFX_LOWLIFE, 0.0f, 0.8f);
}

/* the results page: what is still in the air is gone */
static void go_results(int won) {
    clear_air();
    planes_reset();                         /* the whole V flies on behind the page */
    pd_view.won = won;
    set_state(PD_ST_RESULTS);
}

/* the level's guardian is down and the clear's time is up: the next level, or the results */
static void next_level(void) {
    if (pd_game.level + 1u < PD_LEVELS) {
        start_level(pd_game.level + 1u);
        set_state(pd_game.attract ? PD_ST_ATTRACT : PD_ST_PLAY);
        return;
    }
    go_results(1);
}

/* a pad's letter step for the initials: a press moves at once, a hold repeats */
static int entry_axis(unsigned axis, float v, float dt) {
    const int dir = v > 0.5f ? 1 : v < -0.5f ? -1 : 0;

    if (dir != entry_dir[axis]) { entry_dir[axis] = dir; entry_rep[axis] = 0.4f; return dir; }
    if (!dir) return 0;
    entry_rep[axis] -= dt;
    if (entry_rep[axis] > 0.0f) return 0;
    entry_rep[axis] = 0.12f;
    return dir;
}

static void initials_step(float dt) {
    int port = pd_view.entry_seat >= 0 ? pd_game.plane[pd_view.entry_seat].pad : -1;
    unsigned p;
    int step, done = 0;

    if (port < 0)                           /* the best player left: any pad may enter the letters */
        for (p = 0; p < PD_PLAYERS && port < 0; p++) if (pd_pads.present[p]) port = (int)p;
    pd_view.entry_left_s -= dt;
    if (port >= 0) {
        const pd_input_t *in = &pd_pads.pad[port];
        char *c = &pd_game.entry[pd_game.entry_at];

        step = entry_axis(0u, in->sy, dt);
        if (step) {
            *c = (char)(*c + step);
            if (*c > 'Z') *c = 'A';
            if (*c < 'A') *c = 'Z';
            sfx(PD_SFX_MMOVE, 0.0f, 0.5f);
        }
        step = entry_axis(1u, in->sx, dt);
        if (step > 0 && pd_game.entry_at < 2u) { pd_game.entry_at++; sfx(PD_SFX_MMOVE, 0.0f, 0.5f); }
        if (step < 0 && pd_game.entry_at > 0u) { pd_game.entry_at--; sfx(PD_SFX_MBACK, 0.0f, 0.5f); }
        if (in->hit & (CONT_A | CONT_START)) done = 1;
    }
    if (pd_view.entry_left_s <= 0.0f) done = 1;
    if (!done) return;
    sfx(PD_SFX_MSELECT, 0.0f, 0.7f);
    memcpy(last_initials, pd_game.entry, sizeof last_initials);
    pd_game.entry_row = pd_scores_insert(&pd_game.scores, pd_game.entry, pd_game.score, run_players ? run_players : 1u,
                                         pd_view.levels_cleared);
    pd_view.saving = pd_game.entry_row >= 0;
    pd_view.saved = 0;
    set_state(PD_ST_SCORES);
}

/* ---- the interface --------------------------------------------------------------------------------------------- */

void pd_play_init(void) {
    unsigned i;

    memset(&pd_game, 0, sizeof pd_game);
    memset(&pd_view, 0, sizeof pd_view);
    memset(seat, 0, sizeof seat);
    memset(shake, 0, sizeof shake);
    sh4der_shake_init(&shake_p);
    shake_p.offset = 0.14f;
    shake_p.time_s = 0.9f;
    shake_p.roll = 0.025f;
    pd_scores_load(&pd_game.scores);
    pd_game.level = PD_LEVEL_ICE;
    pd_game.lives = 3;
    pd_game.guard_hp = -1.0f;
    pd_game.entry_row = -1;
    pd_view.pause_seat = -1;
    pd_view.entry_seat = -1;
    pd_view.fade = 1.0f;
    for (i = 0; i < PD_PLAYERS; i++) pd_game.plane[i].pad = -1;
    planes_reset();
    pd_game.scroll.speed = pd_scripts[PD_LEVEL_ICE].speed;
    pd_game.attract = 1;
    pd_game.state = PD_ST_BOOT;
    for (i = 0; i < PD_PLAYERS; i++) plane_step(i, PD_DT, 1);
    cam_title(PD_DT);
}

void pd_play_step(float dt) {
    const pd_world_t *w = pd_world_now();
    int port = -1, pauser = -1;
    unsigned i;

    pd_game.state_t += dt;
    pd_game.scroll.ground_y = w ? w->ground_y : 0.0f;
    pd_view.banner_s += dt;
    if (pd_view.banner != PD_BAN_NONE && pd_view.banner_s > BANNER_S) pd_view.banner = PD_BAN_NONE;
    for (i = 0; i < SHAKES; i++) if (shake[i].strength > 0.0f && (shake[i].age += dt) > shake_p.time_s) shake[i].strength = 0.0f;
    if (pd_game.state != PD_ST_PAUSE) pd_game.run_t += dt;

    /* the title, the attract mode and every screen of it: Start goes down to black with the title song, then a run */
    if (pd_game.attract && pd_game.state != PD_ST_BOOT && pd_game.state != PD_ST_SELECT && any_start(&port)) begin_game(port);
    leave_step(dt);

    switch (pd_game.state) {
    case PD_ST_BOOT:
        pd_game.t += dt;
        pd_game.scroll.dist += pd_game.scroll.speed * dt;
        for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, 1);
        if (pd_game.state_t > 0.5f) go_title();
        break;

    case PD_ST_TITLE:
        pd_game.t += dt;
        pd_game.scroll.speed = pd_scripts[PD_LEVEL_ICE].speed;
        pd_game.scroll.dist += pd_game.scroll.speed * dt;
        for (i = 0; i < PD_PLAYERS; i++) {
            /* now and then each plane rolls away from the middle, one after another */
            const float at = title_roll_at + 0.22f * (float)i;

            if (leave_to == LEAVE_NONE && pd_game.state_t >= at && pd_game.state_t - dt < at) {
                pd_game.plane[i].roll_s = ROLL_S;
                seat[i].roll_dir = pd_seat_home[i][0] > 0.0f ? 1 : -1;
                sfx(PD_SFX_ROLL, pd_seat_home[i][0], 0.25f);
            }
            plane_step(i, dt, 1);
        }
        if (pd_game.state_t >= title_roll_at + 1.0f) title_roll_at += TITLE_ROLL_S;
        if (shz_fminf(pd_pads.idle_s, pd_game.state_t) >= IDLE_S) begin_attract();
        break;

    case PD_ST_PLAY:
    case PD_ST_ATTRACT:
    case PD_ST_GUARD_DOWN:
    case PD_ST_CLEAR:
        if (!pd_game.attract && pads_in_play(&pauser)) {
            pd_view.pause_seat = pauser;
            pd_view.pause_at = 0;
            speed_now = pd_game.scroll.speed;
            prev_state = pd_game.state;
            prev_state_t = pd_game.state_t;
            set_state(PD_ST_PAUSE);
            sfx(PD_SFX_MSELECT, 0.0f, 0.6f);
            break;
        }
        if (!pd_game.attract && pad_seats() == 0) { go_title(); break; }   /* every player left */
        fly(dt, 0);
        if (pd_game.state == PD_ST_GUARD_DOWN && pd_game.state_t >= DOWN_CLEAR_S) {
            guard_on = 0;
            pd_game.guard_hp = -1.0f;
            pd_view.clear_lives = pd_game.lives;
            pd_view.clear_bonus = PTS_LIFE_LEFT * (uint32_t)(pd_game.lives > 0 ? pd_game.lives : 0);
            pd_game.score += pd_view.clear_bonus;
            pd_view.levels_cleared++;
            set_state(PD_ST_CLEAR);
            sfx(PD_SFX_LCLEAR, 0.0f, 0.9f);
            buzz(0.3f, 10u);
        } else if (pd_game.state == PD_ST_CLEAR && pd_game.state_t >= CLEAR_S) {
            next_level();
        }
        if (!pd_game.attract && (pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_GUARD_DOWN)) {
            int flying = 0;

            for (i = 0; i < PD_PLAYERS; i++) flying |= pd_game.plane[i].pad >= 0 && pd_game.plane[i].up;
            over_wait = (!flying && pd_game.lives <= 0) ? over_wait + dt : 0.0f;
            if (over_wait >= OVER_WAIT_S) {
                pd_view.over_left_s = OVER_S;
                set_state(PD_ST_OVER);
                sfx(PD_SFX_GOVER, 0.0f, 0.9f);
                buzz(0.7f, 20u);
            }
        }
        break;

    case PD_ST_SELECT:
        select_step(dt);
        break;

    case PD_ST_PAUSE: {
        const unsigned ps = pd_view.pause_seat >= 0 ? (unsigned)pd_view.pause_seat : 0u;
        const int pport = pd_game.plane[ps].pad;
        const int items = pd_game.menu_ok ? 3 : 2;   /* EXIT TO MENU only when the disc's menu started the game */
        int resume = 0, pick = -1;

        for (port = 0; port < (int)PD_PLAYERS; port++) {
            const int s = seat_of_pad(port);

            if (!(pd_pads.pad[port].hit & CONT_START)) continue;
            if (s < 0) (void)join(port);
            resume = 1;
        }
        if (pport >= 0) {                   /* the pad that paused works the menu: up and down, A picks, B resumes */
            const pd_input_t *in = &pd_pads.pad[pport];
            const int v = sel_vaxis((unsigned)pport, in);

            if (v) {
                pd_view.pause_at = (pd_view.pause_at + (v < 0 ? 1 : items - 1)) % items;
                sfx(PD_SFX_MMOVE, 0.0f, 0.6f);
            }
            if (in->hit & CONT_A) pick = pd_view.pause_at;
            if (in->hit & CONT_B) resume = 1;
        }
        if (pick == 0) resume = 1;
        if (pick == 1) {                    /* EXIT TO TITLE: the run ends, the title card comes back */
            pd_view.pause_seat = -1;
            sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
            go_title();
            break;
        }
        if (pick == 2) {                    /* EXIT TO MENU: pd_main.c goes back to the disc's menu */
            sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
            pd_game.quit = 1;
            break;
        }
        if (pport >= 0 && pd_pads.start_held[pport] >= 2.0f && !seat[ps].join_lock) { leave(ps); resume = 1; }
        if (pport >= 0 && !(pd_pads.pad[pport].held & CONT_START)) seat[ps].join_lock = 0;
        if (resume) {
            pd_game.scroll.speed = speed_now;
            set_state(prev_state >= 0 ? prev_state : PD_ST_PLAY);
            pd_game.state_t = prev_state_t;
            pd_view.pause_seat = -1;
            sfx(PD_SFX_MBACK, 0.0f, 0.6f);
            if (pad_seats() == 0) go_title();
        }
        break;
    }

    case PD_ST_OVER:
        fly(dt, 1);
        pd_view.over_left_s -= dt;
        if (any_start(&port)) {
            if (seat_of_pad(port) < 0) (void)join(port);
            pd_game.lives = 3 + (int)pd_game.players;
            planes_reset();
            start_level(pd_game.level);
            set_state(PD_ST_PLAY);
            sfx(PD_SFX_MSELECT, 0.0f, 0.8f);
        } else if (pd_view.over_left_s <= 0.0f) {
            go_results(0);
        }
        break;

    case PD_ST_RESULTS:
        pd_game.t += dt;
        pd_game.scroll.dist += pd_game.scroll.speed * dt;
        for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, 1);
        shots_step(dt);
        if (pd_game.state_t >= RESULTS_S) end_run();
        else if (!pd_game.attract && pd_game.state_t > 2.0f)
            for (port = 0; port < (int)PD_PLAYERS; port++) if (pd_pads.pad[port].hit & (CONT_A | CONT_START)) { end_run(); break; }
        break;

    case PD_ST_INITIALS:
        pd_game.t += dt;
        pd_game.scroll.dist += pd_game.scroll.speed * dt;
        for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, 1);
        initials_step(dt);
        break;

    case PD_ST_SCORES:
        pd_game.t += dt;
        pd_game.scroll.dist += pd_game.scroll.speed * dt;
        for (i = 0; i < PD_PLAYERS; i++) plane_step(i, dt, 1);
        if (pd_view.saving && pd_game.state_t >= SAVE_AFTER_S) {
            (void)pd_scores_save(&pd_game.scores);   /* the frame may stall while the card is written */
            pd_view.saving = 0;
            pd_view.saved = 1;
            pd_game.state_t = 0.0f;         /* the table stays its full time after the save */
            break;
        }
        if (pd_view.saving) break;
        if (!pd_game.attract && any_start(&port)) begin_game(port);   /* another run, the way the title starts one */
        if (pd_game.state_t >= SCORES_S) go_title();
        break;

    default:
        break;
    }

    /* the camera */
    if (pd_game.state == PD_ST_TITLE || pd_game.state == PD_ST_BOOT) cam_title(dt);
    else if (pd_game.state != PD_ST_PAUSE) cam_chase();
    if (pd_game.state != PD_ST_TITLE && pd_game.state != PD_ST_BOOT) {
        pd_cam_t *c = &pd_game.cam;
        float scr[3];

        if (guard_on && pd_game.state != PD_ST_GUARD_DOWN && pd_cam_point(c, guard[0].pos, scr) > c->near) {
            pd_game.guard_screen[0] = scr[0];
            pd_game.guard_screen[1] = scr[1];
        }
    }

    /* the black over the world, and how much of the title card shows: the boot, the card coming up, a level's start,
       the clear's end, the table's end, the way out of the title or the attract mode */
    {
        float f = 0.0f, card = 0.0f;

        if (pd_game.state == PD_ST_BOOT) f = 1.0f;
        if (pd_game.state == PD_ST_TITLE) {
            card = sh4der_sat_(pd_game.state_t * (1.0f / CARD_IN_S));
            f = 1.0f - card;
        }
        if ((pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_ATTRACT) && pd_game.t < FADE_IN_S)
            f = shz_fmaxf(f, 1.0f - pd_game.t * (1.0f / FADE_IN_S));
        if (pd_game.state == PD_ST_CLEAR && pd_game.state_t > CLEAR_S - CLEAR_FADE_S)
            f = shz_fmaxf(f, sh4der_sat_((pd_game.state_t - (CLEAR_S - CLEAR_FADE_S)) * (1.0f / CLEAR_FADE_S)));
        if (pd_game.state == PD_ST_SELECT) {
            f = shz_fmaxf(f, 1.0f - pd_game.state_t * (1.0f / SELECT_IN_S));
            if (pd_view.sel_go_s > SELECT_GO_S - SELECT_OUT_S)
                f = shz_fmaxf(f, sh4der_sat_((pd_view.sel_go_s - (SELECT_GO_S - SELECT_OUT_S)) * (1.0f / SELECT_OUT_S)));
        }
        if (pd_game.state == PD_ST_SCORES && !pd_view.saving && pd_game.state_t > SCORES_S - CLEAR_FADE_S)
            f = shz_fmaxf(f, sh4der_sat_((pd_game.state_t - (SCORES_S - CLEAR_FADE_S)) * (1.0f / CLEAR_FADE_S)));
        if (leave_to != LEAVE_NONE) {
            const float out = sh4der_sat_(leave_t * (1.0f / CARD_OUT_S));

            f = shz_fmaxf(f, out);
            card *= 1.0f - out;
        }
        pd_view.fade = f;
        pd_view.card = card;
    }
}

void pd_play_submit(void) {
    const uint32_t enemy_rgb = pal(PD_PAL_ENEMY), accent = pal(PD_PAL_ACCENT), deep = pal(PD_PAL_DEEP);
    unsigned i;

    pd_curve_frame(&pd_game.cam, pd_game.scroll.ground_y);   /* this frame's bend, before anything is placed */
    pd_models_begin(&pd_game.cam);
    pd_shadow_begin();

    for (i = 0; i < PD_PLAYERS; i++) {
        const pd_plane_t *p = &pd_game.plane[i];
        const float hit = pd_fx_plane_flash(i);   /* a hit: the paint itself lights up, held off for a moment after */

        if (!p->up && seat[i].fall_s >= FALL_S) continue;
        (void)pd_models_add(PD_K_PLANE, p->pos, p->yaw, p->pitch, p->roll, pd_fx_flash_paint(pd_seat_paint[i], hit),
                            shz_fmaxf(p->flash, 0.6f * hit));
        (void)pd_shadow_cast(PD_SLOT_PLANES, PD_K_PLANE, p->pos, p->yaw, p->pitch, p->roll);
    }

    if (guard_on)
        for (i = 0; i < PD_GUARD_PARTS; i++) {
            const guard_part_t *g = &guard[i];
            const unsigned kind = i ? PD_K_GUARD_PART : PD_K_GUARD_CORE;
            const uint32_t paint = (g->broken && i && pd_game.state != PD_ST_GUARD_DOWN) ? deep : i ? enemy_rgb : accent;

            (void)pd_models_add(kind, g->pos, g->yaw, 0.0f, g->roll, paint, g->flash);
            (void)pd_shadow_cast(PD_SLOT_ENEMIES, kind, g->pos, g->yaw, 0.0f, g->roll);
        }

    for (i = 0; i < PD_ENEMIES_MAX; i++) {
        const enemy_t *e = &enemy[i];

        if (!e->live) continue;
        (void)pd_models_add(e->kind, e->pos, e->yaw, e->pitch, e->roll, e->kind == PD_K_SPINNER ? accent : enemy_rgb, e->flash);
        (void)pd_shadow_cast(PD_SLOT_ENEMIES, e->kind, e->pos, e->yaw, e->pitch, e->roll);
    }

    for (i = 0; i < PD_PICKUPS_MAX; i++) {
        const pickup_t *k = &pick[i];
        static const uint32_t paint[PD_PICKS] = { 0x7cff4fu, 0xffd23bu, 0xff3b6bu };   /* repair, rapid fire, a life */
        float at[3];

        if (!k->live) continue;
        at[0] = k->x;
        at[1] = k->y + 0.25f * ssin(3.0f * k->age);
        at[2] = zmid() - k->d;
        (void)pd_models_add(PD_K_PICKUP, at, 2.2f * k->age, 0.0f, 0.3f * ssin(2.0f * k->age), paint[k->what], 0.25f + 0.2f * ssin(4.0f * k->age));
        (void)pd_shadow_cast(PD_SLOT_PICKUPS, PD_K_PICKUP, at, 2.2f * k->age, 0.0f, 0.0f);
    }

    for (i = 0; i < PD_SHOTS_MAX; i++) {
        const shot_t *o = &shot[i];

        if (!o->live) continue;
        {
            const float back = shz_fminf(BOLT_TAIL_M, (SHOT_SPEED + pd_game.scroll.speed) * o->age);
            const float tail[3] = { o->pos[0], o->pos[1], o->pos[2] + back };

            (void)pd_models_bolt(o->pos, tail, pd_seat_paint[o->seat]);
        }
        (void)pd_shadow_cast(PD_SLOT_SHOTS, PD_K_SHOT, o->pos, 0.0f, 0.0f, 0.0f);
    }

    for (i = 0; i < PD_ESHOTS_MAX; i++) {
        const shot_t *o = &eshot[i];

        if (!o->live) continue;
        (void)pd_models_add(PD_K_ESHOT, o->pos, 0.0f, 0.0f, 0.0f, enemy_rgb, 0.3f + 0.3f * ssin(18.0f * o->age));
    }
}

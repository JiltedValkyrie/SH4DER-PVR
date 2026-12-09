/* SH4DER-PVR demo: the PVR hacks disc's shared frame, as the scene files see it

   demo/pvrhacks/ph_frame.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The frame (pvrhacks.c) owns the PVR's set-up, the text, the overlay, the clock, the pad, the menu, PLAY ALL and the
   result pages. Each scene is its own file and fills one ph_scene_t; the frame calls it. Dreamcast only.

   The frame also plays the disc's music the whole time and starts THE PAPER DANCERS. A scene never calls the sound
   driver (no snd_shutdown, no snd_stream_shutdown) and never includes sh4der_suite.h: its mails must be in the binary
   once, in pvrhacks.c.

   A scene opens and ends its scenes through ph_scene_begin (or ph_scene_begin_rtt) and ph_scene_finish, so the TA's
   error events are counted by when they arrive; it draws ph_overlay last in its translucent list, and waits for the PVR
   through ph_wait_idle, so the wait is kept out of the SH-4's time. */

#ifndef PH_FRAME_H
#define PH_FRAME_H

#include <kos.h>
#include "sh4der_sqsend.h"
#include "ph_common.h"

#define PH_LINE        64u                  /* characters in a text row */
#define PH_CHECKS_MAX  4u                   /* check squares a scene shows */

/* a cue of PLAY ALL: four numbers the scene reads, and the caption's two lines. A cue starts when A is pressed on the one
   before it; the first starts with the scene. */
typedef struct { uint8_t a, b, c, d; const char *cap[2]; } ph_cue_t;

/* how a frame is drawn: in PLAY ALL, in free play, or for the check (the check's own colours, no overlay) */
enum { PH_MODE_PLAY, PH_MODE_FREE, PH_MODE_CHECK };

typedef struct {
    const char *name;                       /* the menu's name, "1 BONE FENCE" */
    const char *line;                       /* a one-line summary; the menu shows menu_line[] in pvrhacks.c instead */
    const char *keys;                       /* the scene's own keys (a second line, the frame's, follows) */
    const ph_cue_t *cue;                    /* PLAY ALL's script */
    unsigned ncue;
    int  (*init)(void);                     /* after pvr_init: textures and headers; 0 when the scene cannot run */
    void (*fini)(void);                     /* before pvr_shutdown, the PVR idle */
    void (*enter)(int mode);                /* its state to the start, for PH_MODE_PLAY or PH_MODE_FREE */
    void (*leave)(void);
    void (*cue_to)(const ph_cue_t *now, const ph_cue_t *before);   /* before is NULL on the first cue */
    void (*key)(unsigned hit);              /* free play: the keys the frame does not take */
    void (*hud)(char *route, char *line, char *dials);              /* three rows of PH_LINE + 1 */
    void (*frame)(float t, float dt, int mode);
    void (*check)(void);                    /* fills ph_ui's check squares */
    void (*report)(void);                   /* its result page lines, through ph_say */
} ph_scene_t;

typedef struct {
    int times, bare;                        /* the times line on; nothing over the picture */
    unsigned check_done, check_n, check_pass[PH_CHECKS_MAX];
} ph_ui_t;

extern ph_ui_t ph_ui;
extern int ph_tech;                         /* the technical breakdowns are on: the times, dials, check squares and thumbnails show */
extern pvr_poly_hdr_t ph_hdr_blend, ph_hdr_add, ph_hdr_invert;

void ph_rect(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z, uint32_t argb);
void ph_band(float x, float half, uint32_t rgb, float peak);
void ph_send(const pvr_poly_hdr_t *hdr, const ph_poly_t *poly, unsigned npoly, const ksma_sqsend_rec_t *v, unsigned pass);
void ph_overlay(void);
void ph_scene_begin(void);
int  ph_scene_begin_rtt(pvr_ptr_t target, unsigned w, unsigned h, unsigned stride);
void ph_scene_finish(void);
void ph_wait_idle(void);
void ph_wait_render_done(void);
void ph_frame_wait(void);
void ph_dma_us(uint32_t us);
void ph_say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

extern const ph_scene_t ph_scene_fence, ph_scene_squadron, ph_scene_blocks, ph_scene_floes, ph_scene_lava, ph_scene_rain, ph_scene_negative,
    ph_scene_fog, ph_scene_clamp, ph_scene_mip, ph_scene_box, ph_scene_divide, ph_scene_bio;

#endif /* PH_FRAME_H */

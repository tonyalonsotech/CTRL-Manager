/* mgr_live.h: the C face of the PRESETS page's live picture (mgr_live.cpp) for src/manager.c. One handle an instance: its place in the
 * process-wide overlay, which finds the page by its marker strips and paints the picture into the display's buffer (overlay.h). */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct mgr_live mgr_live_t;
mgr_live_t *mgr_live_create(void *engine);        /* not the audio thread; NULL: out of memory */
void mgr_live_destroy(mgr_live_t *l);             /* before the engine's own parts go, its lock not held */
int mgr_live_instance(const mgr_live_t *l);       /* 0..63, what the marker strips show; -1 none */
int mgr_live_shown(const mgr_live_t *l);          /* 1 while this instance's page is on the screen (never waits) */
int mgr_live_open(const mgr_live_t *l);           /* (1.7.6) 1 while any page of this instance is on the screen (never waits) */
/* manager.c's: the picture's version (never waits), and the picture; bare: the page with nothing in it, as MPC's own page shows it */
unsigned mgr_page_version(void *engine);
void mgr_page_draw(void *engine, uint32_t *px, int stride);
void mgr_page_bare(uint32_t *px, int stride);
#ifdef __cplusplus
}
#endif

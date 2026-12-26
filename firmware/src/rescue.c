/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 26, a user's report: a red screen while the sequencer ran, a restart, the song gone): the music
 * through a crash. The autosave is written only while everything is still (a flash write silences the sound), and is not
 * restored after a crash, so what was being played was lost. The crash screen (main.c fm1_fault) now packs the music
 * (OWS1, ow_song.c) into memory the restart does not clear (.noinit: the four old project slots, which our song store
 * leaves unused), and the next start puts it back, stopped, as a song not saved yet. Flash is not touched in the crash.
 * A record is used once: what crashed again would not come back a second time. Packing that itself faults restarts at
 * once (fm1_irq.h in_fault), nothing kept. A song over ~15 KB does not fit: not kept */
#if FM1SK_UI && FM1SK_SONG
#define RSC_MAGIC 0x43534552u                      /* "RESC" */
#define RSC_HDR 16u
typedef struct { uint32_t magic, len, sum, inv; } rsc_hdr_t;
_Static_assert(sizeof(rsc_hdr_t) == RSC_HDR, "the rescue record's header");
static uint8_t *rsc_mem(void) { return proj_slot[0].raw; }
static uint32_t rsc_sum(const uint8_t *b, uint32_t n)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
/* in the crash, after its screen (no interrupts, no sound): 1 = kept */
static int rescue_keep(void)
{
    rsc_hdr_t h = {0, 0, 0, 0};
    uint8_t *m = rsc_mem();
    memcpy(m, &h, sizeof h);
    h.len = ows_capture(m + RSC_HDR, sizeof proj_slot - RSC_HDR);
    if (!h.len)
        return 0;
    h.magic = RSC_MAGIC;
    h.sum = rsc_sum(m + RSC_HDR, h.len);
    h.inv = ~h.len;
    memcpy(m, &h, sizeof h);
    return 1;
}
/* the start after it (main.c, in the autosave's place): 1 = the music is back */
static int rescue_boot(int crashed)
{
    rsc_hdr_t h;
    uint8_t *m = rsc_mem();
    memcpy(&h, m, sizeof h);
    if (h.magic != RSC_MAGIC)
        return 0;
    memset(m, 0, RSC_HDR);                          /* (once) */
    if (!crashed || h.inv != ~h.len || !h.len || h.len > sizeof proj_slot - RSC_HDR ||
        rsc_sum(m + RSC_HDR, h.len) != h.sum || ows_restore(m + RSC_HDR, h.len))
        return 0;
    proj_kept = ~autosave_sig();                    /* (not saved anywhere: a load asks first) */
    ui_message("SONG RESCUED: SAVE IT");
    return 1;
}
#else
static int rescue_keep(void) { return 0; }
static int rescue_boot(int crashed) { (void)crashed; return 0; }
#endif

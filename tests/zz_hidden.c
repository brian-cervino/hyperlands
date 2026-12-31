/* Hyperlands (Dec 21): which of a library sound's settings no FM-1 page reaches (scratch: planning the preset editor) */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
static int16_t P[OW_NLIST + 1][P_COUNT];
int main(void)
{
    uint32_t q, e, id, pg, e2, k, i;
    static uint8_t reach[NENGINES][P_COUNT], vary[NENGINES][P_COUNT];
    static int16_t first[NENGINES][P_COUNT], lo[NENGINES][P_COUNT], hi[NENGINES][P_COUNT];
    static int nsnd[NENGINES];
    const char *lb;
    ui_power_on(); song.sel = 0; press(B_HOME); frames(16);
    for (q = 0; q < OW_NLIST; q++) {
        track_t *t = TSEL;
        e = OW_LIST[q][1] % NENGINES;
        if (t->eng_req != e) select_engine(e);
        apply_preset(OW_LIST[q][2]);
        frames(2);
        for (i = 0; i < P_COUNT; i++) {
            if (!nsnd[e]) first[e][i] = lo[e][i] = hi[e][i] = t->p[i];
            if (t->p[i] < lo[e][i]) lo[e][i] = t->p[i];
            if (t->p[i] > hi[e][i]) hi[e][i] = t->p[i];
            else if (t->p[i] != first[e][i]) vary[e][i] = 1;
        }
        nsnd[e]++;
        for (pg = OP_HOME; pg < OP_N; pg++)
            for (e2 = 0; e2 < 2; e2++)
                for (k = 0; k < 4; k++) {
                    op.pg = (uint8_t)pg; op.edit2 = (uint8_t)e2;
                    id = ow_pg_id(k, &lb);
                    if (id < P_COUNT) reach[e][id] = 1;
                    if (id == OP_DEST || id == OP_DEPTH) reach[e][P_LD_PIT] = reach[e][P_LD_FLT] = reach[e][P_LD_AMP] = 1;
                    if (id == OP_INS) reach[e][P_IMIX] = 1;
                    if (id == OP_CMIX) reach[e][P_SLRATE] = 1;
                }
        op.pg = OP_HOME; op.edit2 = 0;
    }
    for (e = 0; e < NENGINES; e++) {
        if (!nsnd[e]) continue;
        printf("\n%s (%d sounds): hidden and set differently by its sounds:", ENGINES[e]->name, nsnd[e]);
        for (i = 0; i < P_COUNT; i++)
            if (vary[e][i] && !reach[e][i]) {
                track_t tt = *TSEL; tt.eng_req = (uint8_t)e;
                printf(" %s(%u:%d..%d)", track_desc(&tt, i)->label, i, lo[e][i], hi[e][i]);
            }
        printf("\n   reachable:");
        for (i = 0; i < P_COUNT; i++) if (reach[e][i]) printf(" %u", i);
        printf("\n");
    }
    return 0;
}

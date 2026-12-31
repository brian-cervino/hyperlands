/* FM-1 SK (Dec 3): JUNO, the Juno-106 of FM-106 (PatttF/fm-106, GPL-3.0): its voice (fm106/: the DCO, the VCF,
 * the ADSR and the HPF, copied unchanged) as a Felucca engine, the way Guru-600 brought the Prophet-600 in.
 * One voice: the DCO (saw, pulse, sub, noise on one phase), the 4-pole OTA ladder (the measured Juno-106 V4
 * profile), the VCA's hardware law and slews, one ADSR for both (the Juno's own law: ENV page's ATK DEC SUS REL are
 * its sliders, 0..127), then per part the HPF (BOOST, FLAT, 236 Hz, 754 Hz). Not taken: FM-106's chorus (the
 * track's CHORUS send stands in), its arp, sequencer, effects and voice allocation (the host's).
 * The host's LFO is the Juno's (its PIT / FLT / SHP destinations: LFO > DCO, LFO > VCF, PWM by LFO), GLIDE and
 * UNISON the host's VOICE page.
 *
 * Parameters: EDIT 1 (DCO) WAVE, PWM, SUB, NOISE; EDIT 2 (VCF) CUT, RES, ENV, HPF. The rest in the track parameters
 * only the retired DIGITAL used (as P600 does): KBD (P_FM1_ATK, 0..127), ENV POL (P_FM1_DEC: 0 +, 1 -), VCA GATE
 * (P_FM1_REL: 0 ENV, 1 GATE), RANGE (P_FM2_ATK: 0 8', 1 16', 2 4'). Velocity as FM-106's sequencer steps: under 96
 * quieter, over 100 brighter and louder (an accent). */
/* SPDX-License-Identifier: GPL-3.0-only */

#define FM106_RAM_FUNC
#define FM106_HOT_DATA
#define FM106_POOL_DATA
#include "fm106/fm106_tables.h"
#include "fm106/fm106_osc.h"
#include "fm106/fm106_vcf.h"
#include "fm106/fm106_adsr.h"

enum { JU_WAVE, JU_PWM, JU_SUB, JU_NOISE, JU_CUT, JU_RES, JU_ENV, JU_HPF };
#define JU_KBD P_FM1_ATK
#define JU_POL P_FM1_DEC
#define JU_GATE P_FM1_REL
#define JU_RANGE P_FM2_ATK

static const char *const N_JU_WAVE[] = {"SAW", "PULSE", "BOTH", "OFF"};
static const char *const N_JU_HPF[] = {"BOOST", "FLAT", "236", "754"};

typedef struct {
    fm106_dco_t dco;
    fm106_vcf_t vcf;
    fm106_adsr_t adsr;
    float dco_dc, vcf_dc;
    int32_t vca_slew, vcf_slew;
    uint8_t gate;
} juv_t;
typedef struct { juv_t v[NVOICE]; fm106_hpf_t hpf; } jumem_t;
ENG_MEM_FITS("JUNO", sizeof(jumem_t));
static jumem_t *jumem_of(const track_t *t) { return (jumem_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }
static juv_t *juv_of(const track_t *t, const voice_t *v) { return &jumem_of(t)->v[(uint32_t)(v - t->v) % NVOICE]; }

static void ju_note_on(track_t *t, voice_t *v)
{
    juv_t *j = juv_of(t, v);
    const int16_t *p = t->p;
    if (j->adsr.stage == FM106_ENV_IDLE || !v->active) {    /* a fresh voice: (FM-106 note_on, not a retrigger) */
        uint32_t vi = (uint32_t)(v - t->v);
        fm106_dco_init(&j->dco, vi);
        fm106_vcf_init(&j->vcf);
        fm106_adsr_init(&j->adsr);
        j->dco_dc = j->vcf_dc = 0.0f;
        j->vca_slew = j->vcf_slew = 0;
    }
    fm106_adsr_params(&j->adsr, (uint8_t)p[P_ATK], (uint8_t)p[P_DEC], (uint8_t)p[P_SUS], (uint8_t)p[P_REL]);
    fm106_adsr_gate_on(&j->adsr);
    j->gate = 1;
}

static int ju_done(track_t *t, voice_t *v)
{
    juv_t *j = juv_of(t, v);
    return j->adsr.stage == FM106_ENV_IDLE && !v->gate && j->vca_slew <= 10;
}

static SK_HOT void ju_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    juv_t *j = juv_of(t, v);
    uint32_t i, wave = (uint32_t)p[P_E0 + JU_WAVE] & 3u, range = (uint32_t)p[JU_RANGE];
    uint8_t res = (uint8_t)clamp(p[P_E0 + JU_RES], 0, 127);
    uint8_t envmod = (uint8_t)(clamp(p[P_E0 + JU_ENV], 0, 127) << 1);
    uint8_t kbd = (uint8_t)(clamp(p[JU_KBD], 0, 127) << 1);
    uint8_t envpol = p[JU_POL] ? 0u : 1u, vgate = p[JU_GATE] != 0;
    uint16_t pitch88 = (uint16_t)((uint32_t)clamp(m->pitch16 >> 4, 0, 127) << 8);
    int32_t cut = (p[P_E0 + JU_CUT] << 7) + (m->cutoff >> 1);   /* (the host's LFO > FLT and the matrix: 1 step 128) */
    int32_t pw = p[P_E0 + JU_PWM] + (m->shape >> 8) - 64;   /* (LFO > SHP: the Juno's PWM by LFO) */
    float vca_norm = 1.0f / 32768.0f;
    uint32_t inc = m->inc, binc;
    float inv;
    uint16_t dac = (uint16_t)j->vcf_slew;
    if (v->vel < 96u) {                                    /* (FM-106's sequencer dynamics) */
        vca_norm = (0.25f + 0.75f * ((float)v->vel * (1.0f / 96.0f))) * (1.0f / 32768.0f);
    } else if (v->vel > 100u) {
        float a = (float)(v->vel - 100u) * (1.0f / 27.0f);
        cut += (int32_t)(a * 900.0f);
        vca_norm = (1.0f + 0.16f * a) * (1.0f / 32768.0f);
    }
    cut = clamp(cut, 0, 0x3FFF);
    pw = clamp(pw, 0, 105);
    if (range == 1u)
        inc >>= 1;
    else if (range == 2u)
        inc <<= 1;
    binc = inc < 2u ? 0u : inc;
    inv = binc ? 1.0f / (float)binc : 0.0f;
    j->dco.saw_on = wave == 0u || wave == 2u;
    j->dco.pulse_on = wave == 1u || wave == 2u;
    j->dco.sub_on = p[P_E0 + JU_SUB] > 0;
    j->dco.sub_level = (uint8_t)clamp(p[P_E0 + JU_SUB], 0, 127);
    j->dco.noise_level = (uint8_t)clamp(p[P_E0 + JU_NOISE], 0, 127);
    fm106_adsr_params(&j->adsr, (uint8_t)p[P_ATK], (uint8_t)p[P_DEC], (uint8_t)p[P_SUS], (uint8_t)p[P_REL]);
    if (!v->gate && j->gate) {
        fm106_adsr_gate_off(&j->adsr);
        j->gate = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t env = fm106_adsr_process(&j->adsr), s;
        uint32_t vi = (uint32_t)env >> 7;
        int32_t target = vgate ? (j->gate ? 32767 : 0) : (int32_t)FM106_VCA_HW[vi > 255u ? 255u : vi];
        j->vca_slew += ((target - j->vca_slew) * 1064) >> 15;   /* (the VCA's RC slew, 687 us) */
        s = fm106_dco_process_fast(&j->dco, inc, binc, inv, (uint8_t)pw, 1u, 0, env);
        s = fm106_dc_block(s, &j->dco_dc);
        if (!(i & 3u)) {                                   /* the cutoff CV every 4th sample (11 kHz), slewed */
            uint16_t d = fm106_calc_vcf_freq((uint16_t)cut, 0, 0, envmod, kbd, 0, 0, envpol, (uint16_t)(env >> 1), pitch88);
            if (!j->vcf_slew)
                j->vcf_slew = d;
            else
                j->vcf_slew += ((int32_t)d - j->vcf_slew) * 5227 >> 15;
            dac = (uint16_t)j->vcf_slew;
        }
        s = fm106_vcf_process(&j->vcf, s, dac, res);
        s = fm106_dc_block(s, &j->vcf_dc);
        s = (int32_t)((float)s * ((float)j->vca_slew * vca_norm));
        out[i] += (voice_amp(soft_knee(s, 24000), m, i) * 6) >> 5;   /* (-14.5 dB: the library's level, SYNTH 2's) */
    }
}

/* the HPF over the part (FM-106: after the voices, before its chorus) */
static OW_RF uint32_t ju_post(track_t *t, int32_t *out, uint32_t n)
{
    fm106_hpf_t *h = &jumem_of(t)->hpf;
    uint32_t i;
    for (i = 0; i < NVOICE && !t->v[i].active; i++)
        ;
    if (i == NVOICE && h->dc_state < 1.0f && h->dc_state > -1.0f && h->hp_state < 1.0f && h->hp_state > -1.0f &&
        h->bb_s1 < 1.0f && h->bb_s1 > -1.0f && h->bb_s2 < 1.0f && h->bb_s2 > -1.0f) {
        h->dc_state = h->hp_state = h->bb_s1 = h->bb_s2 = 0.0f;   /* (Dec 7) silent and settled: nothing to filter (the
                                                                 * idle mix: 4 silent JUNO tracks were ~180 instructions a
                                                                 * sample, 3 % of the chip) */
        return 0;
    }
    h->mode = (uint8_t)((uint32_t)t->p[P_E0 + JU_HPF] & 3u);
    for (i = 0; i < n; i++)
        out[i] = fm106_hpf_process(h, out[i]);
    return 0;
}

static OW_RF void ju_render_far(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    SK_FAR(ju_render)(t, v, out, n, m);
}

#include STYLE_LIB_JUNO                /* (the library's programs: tools/trim_banks.py from juno_bank.h) */

/* a Juno program's rest into p (FM-106 fm106_load_preset's mapping onto the track) */
static void juno_preset(int16_t *p, uint32_t pi)
{
    const juno_ext_t *x = &JUNO_EXT[pi < JUNO_NLIB ? pi : 0u];
    p[JU_KBD] = x->kbd;
    p[JU_POL] = x->pol;
    p[JU_GATE] = x->gate;
    p[JU_RANGE] = x->range;
    p[P_LRATE] = x->lrate;
    p[P_LWAVE] = 1;                                    /* TRI, the Juno's */
    p[P_LFADE] = x->lfade;
    p[P_LD_PIT] = x->lpit;
    p[P_LD_FLT] = x->lflt;
    p[P_LD_SHP] = x->lshp;
    p[P_ED_FLT] = 0;                                   /* the VCF has its own envelope amount */
    p[P_SGAIN] = pi < JUNO_NLIB ? JUNO_LIBGAIN[pi] : 0; /* (FM-1 SK: its level in the library's balance) */
    p[P_SPRD] = pi < JUNO_NLIB ? JUNO_LIBSPRD[pi] : 0;  /* (.. its stereo spread, Dec 20) */
    if (x->mono) {
        p[P_VOICE] = V_UNISON;
        p[P_DETUNE] = 6;
    }
}

static const engine_t ENG_JUNO = {
    .name = "JUNO",
    .page_title = {"DCO", "VCF"},
    .edit = {
        {"WAVE", F_ENUM, 0, 3, 0, N_JU_WAVE, 0},
        {"PWM", F_PCT, 0, 105, 0, 0, 0},
        {"SUB", F_PCT, 0, 127, 0, 0, 0},
        {"NOISE", F_PCT, 0, 127, 0, 0, 0},
        {"CUT", F_PCT, 0, 127, 80, 0, 0},
        {"RES", F_PCT, 0, 127, 0, 0, 0},
        {"ENV", F_PCT, 0, 127, 30, 0, 0},
        {"HPF", F_ENUM, 0, 3, 1, N_JU_HPF, 0},
    },
    .presets = JUNO_PRESETS,
    .npresets = JUNO_NLIB,
    .note_on = ju_note_on,
    .render = ju_render_far,
    .knob = {P_E0 + JU_CUT, P_E0 + JU_RES, P_E0 + JU_ENV, P_E0 + JU_PWM},
    .poly = 6,
    .ownenv = 1,
    .done = ju_done,
    .mem = sizeof(jumem_t),
    .post = ju_post,
};

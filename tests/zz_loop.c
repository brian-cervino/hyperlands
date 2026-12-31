/* a 16-step loop: a drum pattern on track 0, SUPERSAW PAD on track 1 playing a note every 16th (each held a 16th, its
 * 2 s release ringing on): the output's clipped samples, its largest sample-to-sample jumps, the voices taken over */
#define main hostsim_main
#include "hostsim.c"
#undef main
int main(int argc, char **argv)
{
    int drums = argc < 2 || argv[1][0] != 's', synth = argc < 2 || argv[1][0] != 'd';
    static int32_t o[2 * CTL];
    track_t *d = &trk[0], *s = &trk[1];
    uint32_t b, i, step = 0, pos = 0, len = FS * 60 / 124 / 4, clip = 0, big = 0, nb = 8u * FS / CTL;
    int32_t prev = 0, maxj = 0, pk = 0, lmax = LIM_T;
    uint32_t lim_blocks = 0;
    int chord = getenv("CHORD") != 0;
    static const uint8_t NOTES[16] = {57, 64, 69, 72, 60, 67, 71, 76, 55, 62, 67, 71, 59, 66, 69, 74};
    static const uint8_t KICK[16] = {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,1,0}, SN[16] = {0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,1};
    host_tracks_init();
    host_preset(d, ENGI_DRUM, getenv("KIT") ? (uint32_t)atoi(getenv("KIT")) : 5u);   /* (a kit: KIT=n) */
    host_preset(s, 13, 0);             /* SYNTH: SUPERSAW PAD */
    for (b = 0; b < nb; b++) {
        if (chord) {                   /* (CHORD=1: a held 4-note SUPERSAW chord, nothing else) */
            if (b == 0) { trk_note_on(s, 57, 100); trk_note_on(s, 60, 100); trk_note_on(s, 64, 100); trk_note_on(s, 69, 100); }
        } else if (pos == 0) {
            if (step && synth) trk_note_off(s, NOTES[(step - 1) % 16]);
            if (synth) trk_note_on(s, NOTES[step % 16], 100);
            if (drums && KICK[step % 16]) trk_note_on(d, 36, 110);
            if (drums && SN[step % 16]) trk_note_on(d, 38, 110);
            if (drums) trk_note_on(d, 42, 80);
            step++;
        }
        pos += CTL;
        if (pos >= len) pos = 0;
        mix_block(o, CTL);
        if (lim_env > LIM_T) lim_blocks++;
        if (lim_env > lmax) lmax = lim_env;
        for (i = 0; i < CTL; i++) {
            int32_t v = o[2 * i], j = abs(v - prev);
            if (abs(v) >= 32767) clip++;
            if (abs(v) > pk) pk = abs(v);
            if (j > maxj) maxj = j;
            if (j > 12000) big++;
            if (j > 6000 && getenv("WHERE")) printf("  step %u at %.3f s\n", j, (b * CTL + i) / (double)FS);
            prev = v;
        }
    }
    printf("8 s of the loop: peak %d (of 32767), %u samples at full scale, largest step %d, %u steps over 12000\n", pk, clip, maxj, big);
    printf("  the limiter: turning it down %.0f %% of the time, by up to %.1f dB\n", 100.0 * lim_blocks / nb,
           20.0 * log10((double)lmax / LIM_T));
    return 0;
}

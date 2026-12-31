"""Hyperlands' overview video: its words on the beat (tools/make_video.py renders them over the firmware's recording,
tests/zz_video.c), and the end card's line. The colours and the site's address come from the renderer."""

END_LINE = "Free firmware for the M-VAVE FM-1"


def cues(ev, TX, MUT, VI, BL, GR, OR, URL):
    P, B = ev["play_at"], ev["bar_len"]
    b = lambda n: P + n * B
    return [
        (b(0) + 0.2, b(4), [(b(0) + 0.2, "FM-1 firmware", 104, TX), (b(1), "built for", 104, TX),
                            (b(1) + B / 2, "industrial, EBM,", 104, TX), (b(2) + B / 2, "and synthpop.", 104, OR)]),
        (b(4), b(6), [(b(4), "Program", 112, TX), (b(4) + B / 2, "the drums.", 112, GR)]),
        (b(6), b(8), [(b(6), "Or start from", 84, MUT), (b(6) + B / 4, "a genre-inspired", 84, MUT),
                      (b(6) + B / 4, "pattern.", 84, MUT)]),
        (b(8), b(10), [(b(8), "200", 260, OR), (b(8) + B / 2, "sounds for dark", 84, TX),
                       (b(8) + B / 2, "electronic music.", 84, TX)]),
        (b(12), b(14), [(b(12), "Bring your music", 112, TX), (b(12) + B / 2, "to life.", 112, BL)]),
        (b(14) - 0.12, b(18), [(ev["bend"], "15 circuit", 112, TX), (ev["bend"], "bends.", 112, VI),
                               (b(14), "Stutter.", 72, MUT), (b(15), "Reverse.", 72, MUT), (b(16), "Bit rot.", 72, MUT),
                               (b(17), "Shuffle.", 72, MUT)]),
        (b(18), b(22), [(b(18), "Play it live.", 112, TX), (ev["mutes"], "Mute.", 96, OR), (ev["sweep"], "Sweep.", 96, BL),
                        (ev["fill"], "Fill.", 96, GR)]),
        (b(22), b(24), [(b(22), "Build songs", 112, TX), (b(22) + B / 2, "from sections.", 112, VI)]),
        (b(24), b(28), [(b(24), "Arrange them.", 112, TX), (b(26), "Chain them", 112, TX), (b(26), "into a set.", 112, VI)]),
        (b(28), b(30), [(b(28), "Install it from", 84, TX), (b(28), "your browser.", 84, TX), (b(28) + B / 2, URL, 52, OR, 52)]),
        (ev["song_play"] + 6 * B, ev["stop"], [(ev["song_play"] + 6 * B, "Welcome to", 112, TX),
                                               (ev["song_play"] + 6 * B + B / 2, "Hyperlands.", 112, OR)]),
    ]

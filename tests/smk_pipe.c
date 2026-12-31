/* SPDX-License-Identifier: GPL-3.0-only
 * An SMK-37 on a pipe, for web/test_smk37.mjs: the real update code (felucca-bsp's chip/ota.c as the app has it, and
 * with -DLOADER the real loader, loader/ldr_core.c with this keyboard's windows) on a 1 MiB file as its memory. MIDI's
 * SysEx frames come in on stdin and go out on stdout. A write outside what each may touch ends it with 9.
 *   smk_pipe FLASH      exits 0 when the update's step is done (the keyboard restarts), 3 when the host went
 * Built with -DSMK_MODEL='"SMK-37 Pro"' -DWHO='"SMK-37 Pro_920"': who it says it is. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>
#define FELUCCA_OTA_DRYRUN 0
#define FL_MAP_ONLY 1
#ifdef LOADER
#define LDR_MODEL SMK_MODEL
#include "../firmware/bsp-smk37/loader/ldr_smk37.h"
#include "../firmware/bsp-smk37/boards/smk37/fm1_flash.h"
#else
#define FELUCCA_ID WHO
#include "../firmware/bsp-smk37/boards/smk37/fm1_flash.h"
#define OTA_BOARD_FL_LEN 0x9D000u
#define OTA_BOARD_RT_OFF 0x4060u
#define OTA_BOARD_RT_LEN 0xC0u
#define OTA_BOARD_USR_LO FL_PROT2_LO
#define OTA_BOARD_USR_LEN (FL_PROT2_HI - FL_PROT2_LO)
#define OTA_REC_NAME "ota-" SMK_MODEL "_016"
#endif
static uint8_t *nor, in_buf[8192], frame[8192];
static uint32_t in_len, frame_full, frame_len, ota_req, eof, done;
static void port_poll(void)
{
    fd_set r;
    struct timeval tv = {0, 0};
    uint8_t b[4096];
    ssize_t n, i;
    FD_ZERO(&r);
    FD_SET(0, &r);
    if (eof || select(1, &r, 0, 0, &tv) <= 0)
        return;
    n = read(0, b, sizeof b);
    if (n <= 0) { eof = 1; return; }
    for (i = 0; i < n; i++) {
        if (b[i] == 0xF0) in_len = 0;
        if (in_len < sizeof in_buf) in_buf[in_len++] = b[i];
        if (b[i] == 0xF7 && in_buf[0] == 0xF0) {
            if (in_len == 6 && in_buf[1] == 0x22 && in_buf[2] == 0x24 && in_buf[3] == 0x35 && in_buf[4] == 0x7F)
                ota_req = 1;
            else if (!frame_full && in_len > 2) {
                memcpy(frame, in_buf + 1, in_len - 2);
                frame_len = in_len - 2;
                frame_full = 1;
            }
            in_len = 0;
        }
    }
}
static int ota_wire_send(const uint8_t *p, uint32_t n)
{
    if (fwrite(p, 1, n, stdout) != n) return -1;
    fflush(stdout);
    return 0;
}
static int ota_frame_get(const uint8_t **p, uint32_t *n) { port_poll(); if (!frame_full) return 0; *p = frame; *n = frame_len; return 1; }
static void ota_frame_done(void) { frame_full = 0; }
static uint32_t ota_now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
static void ota_idle(void) { if (eof) exit(3); port_poll(); usleep(100); }
static void ota_show(uint32_t s, int32_t c) { (void)s; (void)c; }
static void ota_commit(const uint8_t *p) { (void)p; done = 1; }
static int ota_fread(uint32_t off, void *p, uint32_t n) { memcpy(p, nor + off, n); return 0; }
static void outside(const char *w, uint32_t off) { fprintf(stderr, "%s outside at %#x\n", w, off); exit(9); }
static void prog(uint32_t off, const void *p, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) nor[off + i] &= ((const uint8_t *)p)[i]; }
#ifdef LOADER
static int ota_erase(uint32_t off) { (void)off; return -1; }
static int ota_prog(uint32_t off, const void *p, uint32_t n) { (void)off; (void)p; (void)n; return -1; }
#else
static int ota_erase(uint32_t off) { if (off < FL_OTA_LO || off >= FL_OTA_LO + 0x5000u || (off & 0xFFFu)) outside("erase", off); memset(nor + off, 0xFF, 0x1000); return 0; }
static int ota_prog(uint32_t off, const void *p, uint32_t n) { if (off < FL_OTA_LO || off + n > FL_OTA_LO + 0x5000u) outside("write", off); prog(off, p, n); return 0; }
#endif
#include "../firmware/bsp-smk37/chip/ota.c"
#ifdef LOADER
static int ldr_fread(uint32_t off, void *p, uint32_t n) { memcpy(p, nor + off, n); return 0; }
static int ldr_erase(uint32_t off) { if (off < 0x4000u || off >= 0xC0000u || (off & 0xFFFu)) outside("erase", off); memset(nor + off, 0xFF, 0x1000); return 0; }
static int ldr_prog(uint32_t off, const void *p, uint32_t n) { if (off < 0x4000u || off + n > 0xC0000u) outside("write", off); prog(off, p, n); return 0; }
static void ldr_record_clear(void) {}
static void ldr_progress(uint32_t d, uint32_t t) { (void)d; (void)t; port_poll(); }
static void ldr_res_window(uint32_t lo, uint32_t hi) { if (lo != hi) outside("window", lo); }
#include "../firmware/bsp-smk37/loader/ldr_core.c"
#endif
int main(int argc, char **argv)
{
    int fd = argc > 1 ? open(argv[1], O_RDWR) : -1;
    if (fd < 0 || (nor = mmap(0, 0x100000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) == MAP_FAILED)
        return 2;
    for (;;) {
        port_poll();
        if (eof) return 3;
        ota_service();
        if (ota_req) {
            int rc;
            ota_req = 0;
#ifdef LOADER
            rc = ldr_session();
            done = rc == 0;
#else
            rc = ota_session();
#endif
            fprintf(stderr, "session %d\n", rc);
            if (done) return 0;
        }
        usleep(200);
    }
}

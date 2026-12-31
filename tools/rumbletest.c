/* Checks the pad's two motor methods in runtime/mem.c: the old one (N2O: 42h with 73h 01h) and the DualShock one after 43h/4Dh.
   No game, disc or gamepad needed. From the repository root:
     mkdir -p build && gcc -O1 -I runtime -I gen tools/rumbletest.c -o build/rumbletest && build/rumbletest */
#include <stdio.h>
#include "mem.c"

/* the rest of the machine: mem.c needs it to link, the pad code never calls it */
CPU cpu; u32 i_stat, i_mask; int g_ws_kq, gpu_2d, gpu_back, gpu_back_sprites;
int gpu_3d; int g_gte_prec_live; void gte_prec_tidy(void) { }
void irq_raise(int n) { (void)n; } void sched_kick(void) { } void gte_sxy_clear(void) { }
void event_at(int ev, u64 when) { (void)ev; (void)when; } void event_cancel(int ev) { (void)ev; }
void gpu_write_gp0(u32 v) { (void)v; } void gpu_write_gp1(u32 v) { (void)v; } u32 gpu_read(void) { return 0; } u32 gpu_stat(void) { return 0; }
u8 cd_read_reg(u32 r) { (void)r; return 0; } void cd_write_reg(u32 r, u8 v) { (void)r; (void)v; }
u32 cd_dma_read(u8 *dst, u32 n) { (void)dst; (void)n; return 0; }
u16 spu_read(u32 a) { (void)a; return 0; } void spu_write(u32 a, u16 v) { (void)a; (void)v; }
void spu_dma_write(const u8 *src, u32 n) { (void)src; (void)n; } void spu_dma_read(u8 *dst, u32 n) { (void)dst; (void)n; }
void mdec_write(u32 a, u32 v) { (void)a; (void)v; } u32 mdec_read(u32 a) { (void)a; return 0; } int mdec_dma_ready(int ch) { (void)ch; return 0; }
void mdec_dma_in(u32 a, u32 n) { (void)a; (void)n; } void mdec_dma_out(u32 a, u32 n) { (void)a; (void)n; }

static int got_small, got_large, fails;
int host_pad_connected(int port) { return port == 0; }
void host_pad_read(int port, u16 *b, u8 ax[4]) { (void)port; *b = 0xffff; memset(ax, 0x80, 4); }
void host_pad_rumble(int port, int small_on, int large) { (void)port; got_small = small_on; got_large = large; }

static void send(const char *hex) {   /* one transfer, then /JOY released */
    int more, v, n;
    for (; sscanf(hex, "%x%n", &v, &n) == 1; hex += n) sio_exchange((u8)v, &more);
    pads[0].pos = 0;
}
static void check(const char *what, const char *hex, int small_on, int large) {
    send(hex);
    int ok = got_small == small_on && got_large == large;
    printf("%-44s %s (small %d large %d)\n", what, ok ? "ok" : "FAIL", got_small, got_large);
    fails += !ok;
}

int main(void) {
    check("old: N2O's motor on", "01 42 01 73 01", 1, 0);
    check("old: N2O's motor off", "01 42 01 73 00", 0, 0);
    check("old: 40h FFh is on", "01 42 00 40 ff", 1, 0);
    check("old: a plain read is off", "01 42 00 00 00", 0, 0);
    check("old: 80h is not the motor byte", "01 42 00 80 01", 0, 0);
    check("old: C0h is not the motor byte", "01 42 00 c0 01", 0, 0);
    g_dualshock = 0;
    check("dualshock = 0: no motors", "01 42 01 73 01", 0, 0);
    g_dualshock = 1;
    check("old: on, then the game changes method", "01 42 01 73 01", 1, 0);
    send("01 43 00 01 00"); send("01 43 00 00 00 00 00 00 00");
    check("... the motor is off", "01 42 00 00 00", 0, 0);
    send("01 43 00 01 00"); send("01 4d 00 00 01 ff ff ff ff"); send("01 43 00 00 00 00 00 00 00");
    check("new: small and large", "01 42 00 01 80", 1, 0x80);
    check("new: the old bytes set only what is mapped", "01 42 00 40 00", 0, 0);
    send("01 43 00 01 00"); send("01 4d 00 ff ff ff ff ff ff"); send("01 43 00 00 00 00 00 00 00");
    check("new, nothing mapped: the old way stays off", "01 42 01 73 01", 0, 0);
    printf(fails ? "%d FAILED\n" : "all motor checks passed\n", fails);
    return fails != 0;
}

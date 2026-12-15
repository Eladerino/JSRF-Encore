/* Run with: python tests/clock_floor/run.py
 *
 * The clock floor raises a handheld domain that reads below stock back to
 * stock, never touches one that reads at or above it or could not be read,
 * and stands down for the boot when something pulls a rate down a 4th time
 * inside 60 s.
 */
static int fails;

static void check(int ok, const char *what)
{
    if (!ok) fails++;
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

int main(void)
{
    static const u32 stock[3] = { 1020000000u, 384000000u, 1331200000u };
    const u64 s = 19200000u;          /* armGetSystemTickFreq on Switch */
    const u64 minute = 60 * s;
    ClockFloor f = { { 0, 0, 0 }, 0, 0 };
    u32 lottery[3] = { 1020000000u, 307200000u, 1331200000u };
    u32 at_stock[3] = { 1020000000u, 384000000u, 1331200000u };
    u32 boosted[3] = { 1785000000u, 460800000u, 1600000000u };
    u32 unreadable[3] = { 0, 0, 0 };
    u32 all_low[3] = { 612000000u, 76800000u, 665600000u };
    ClockFloor g = { { 0, 0, 0 }, 0, 0 };
    int i, m;

    check(clock_floor_decide(&f, at_stock, stock, 1 * s, minute) == 0, "at stock: nothing to do");
    check(clock_floor_decide(&f, boosted, stock, 2 * s, minute) == 0, "boosted or overclocked: never lowered");
    check(clock_floor_decide(&f, unreadable, stock, 3 * s, minute) == 0, "unreadable: untouched");
    check(clock_floor_decide(&f, lottery, stock, 4 * s, minute) == 2 && f.applies == 1,
          "GPU 307 draw: only the GPU is raised");
    check(clock_floor_decide(&f, all_low, stock, 5 * s, minute) == 7, "all three below: all three raised");

    /* The 307 lottery once at boot, then a correction every few minutes,
     * never trips the guard. */
    for (i = 0; i < 10; i++)
        m = clock_floor_decide(&g, lottery, stock, (u64)(i * 180) * s, minute);
    check(m == 2 && !g.stood_down, "an apply every 3 minutes keeps going");

    /* Something (sys-clk set under stock, say) pulls the GPU down every 2 s. */
    {
        ClockFloor t = { { 0, 0, 0 }, 0, 0 };
        int r[5];
        for (i = 0; i < 5; i++) r[i] = clock_floor_decide(&t, lottery, stock, (u64)(i * 2) * s, minute);
        check(r[0] == 2 && r[1] == 2 && r[2] == 2, "the first three pulls are corrected");
        check(r[3] == -1 && t.stood_down, "the 4th inside 60 s stands the floor down");
        check(r[4] == 0, "and it stays down for the boot");
    }

    /* A lower clock_watch override is the floor, so it is not undone. */
    {
        static const u32 test_floor[3] = { 1020000000u, 307200000u, 1331200000u };
        ClockFloor t = { { 0, 0, 0 }, 0, 0 };
        check(clock_floor_decide(&t, lottery, test_floor, s, minute) == 0,
              "a deliberate clock_gpu=307 run is left at 307");
    }

    printf("%s\n", fails ? "clock_floor: FAILED" : "clock_floor: all passed");
    return fails != 0;
}

import sys
# Add an automatic day/night thread to ak_rtsp_stream.c.
# Day/night is decided from the ISP luminance index (ak_vpss_get_cur_lumi, high = dark). The day and night
# ISP profiles give very different indexes for the same scene (~10x), so every decision is confirmed by a
# probe on ONE scale: IR-cut filter out, night profile, IR LEDs off for ~2.5 s.
#   day  : index > DN_D2N for 3 s -> probe; night if probe > DN_NIGHT, otherwise back to day
#   night: probe when the IR-lit index stays below DN_BRIGHTER % of its baseline for DN_BRIGHT_SEC s (dawn,
#          light switched on), or every DN_PROBE_MAX s as a fallback;
#          day if probe < DN_N2D. At most one probe every DN_PROBE s, 30 s minimum per state.
# Thresholds come from the environment (video.sh sources /conf/daynight.conf). On a switch: IR-cut pulse
# (GPIO 17/18), IR LEDs (GPIO 56), ISP day/night profile (ak_vi_switch_mode). Mode: /tmp/daynight.mode =
# auto | day | night (default auto). State in /tmp/daynight.state, luminance trace in /tmp/daynight.log.
# DN=0 in the environment disables it.
p = sys.argv[1]
s = open(p, encoding='latin-1').read()

func = r'''
/* ---- automatic day/night (added by anyka-ak3918ev300l-decloud) ---- */
struct dn_threshold {             /* = struct ak_auto_day_night_threshold of the vendor SDK */
    int day_to_night_lum, night_to_day_lum;
    int night_cnt[5], day_cnt[10];
    int lock_time, quick_switch_mode, day2night_sleep_time, night2day_sleep_time;
};
int ak_vpss_set_auto_day_night_param(int dev, void *param);
int ak_vpss_get_auto_day_night_level(int dev, int pre_ir_level, int *new_ir_level);
int ak_vpss_get_cur_lumi(int dev, int *lumi);

#define DN_IRCUT_NIGHT 17   /* pulse = filter out (night) */
#define DN_IRCUT_DAY   18   /* pulse = filter in (day) */
#define DN_IR_LED      56   /* 1 = IR LEDs on */

static void dn_write(const char *path, const char *val)
{
    FILE *f = fopen(path, "w");
    if (f) { fputs(val, f); fclose(f); }
}
static void dn_gpio(int g, int v)
{
    char p[64];
    snprintf(p, sizeof(p), "/sys/class/gpio/gpio%d/value", g);
    dn_write(p, v ? "1" : "0");
}
static void dn_gpio_out(int g)
{
    char p[64], n[8];
    snprintf(p, sizeof(p), "/sys/class/gpio/gpio%d", g);
    if (access(p, F_OK) != 0) { snprintf(n, sizeof(n), "%d", g); dn_write("/sys/class/gpio/export", n); }
    snprintf(p, sizeof(p), "/sys/class/gpio/gpio%d/direction", g);
    dn_write(p, "low");
}
/* night: filter out + ISP night profile; ir: IR LEDs on/off (off = probe on the night scale) */
static void dn_set(int night, int ir)
{
    if (night) {
        ak_vi_switch_mode(VIDEO_DEV0, VI_MODE_NIGHTTIME);
        dn_gpio(DN_IR_LED, ir);
        dn_gpio(DN_IRCUT_DAY, 0); dn_gpio(DN_IRCUT_NIGHT, 1);
        ak_sleep_ms(150);
        dn_gpio(DN_IRCUT_NIGHT, 0);
    } else {
        dn_gpio(DN_IRCUT_NIGHT, 0); dn_gpio(DN_IRCUT_DAY, 1);
        ak_sleep_ms(150);
        dn_gpio(DN_IRCUT_DAY, 0);
        dn_gpio(DN_IR_LED, 0);
        ak_vi_switch_mode(VIDEO_DEV0, VI_MODE_DAY_OUTDOOR);
    }
}
static void dn_apply(int night)
{
    dn_set(night, night);
    dn_write("/tmp/daynight.state", night ? "night\n" : "day\n");
    printf("DAYNIGHT: -> %s\n", night ? "night" : "day");
}
static int dn_env(const char *name, int def)
{
    const char *v = getenv(name);
    return v && *v ? atoi(v) : def;
}
static int dn_lumi(void)
{
    int l = -1;
    ak_vpss_get_cur_lumi(VIDEO_DEV0, &l);
    return l;
}
/* Ambient light on ONE scale whatever the current state: filter out, night ISP profile, IR LEDs off.
 * The day profile index is ~10x the night one for the same scene, so day and night readings
 * cannot be compared with each other. The caller restores the state afterwards. */
static int dn_probe(int cur)
{
    if (cur == 1) dn_gpio(DN_IR_LED, 0); else dn_set(1, 0);
    /* wait for the auto exposure to settle: a fixed 2.5 s left the reading biased towards the state it
     * started from (same scene: ~1300 from night, ~2800 from day). Stable = within 5 % over 1 s, max 8 s. */
    ak_sleep_ms(1500);
    int prev = dn_lumi(), l = prev;
    for (int t = 1500; t < 8000; t += 500) {
        ak_sleep_ms(500);
        l = dn_lumi();
        if (t >= 2500 && l >= 0 && prev >= 0 && abs(l - prev) * 20 <= prev) break;
        if (t % 1000 == 0) prev = l;
    }
    return l;
}
static void *daynight_th(void *arg)
{
    (void)arg;
    ak_thread_set_name("daynight_th");
    dn_gpio_out(DN_IRCUT_NIGHT); dn_gpio_out(DN_IRCUT_DAY); dn_gpio_out(DN_IR_LED);

    /* DN_D2N   : day profile index above which night is suspected (then confirmed by a probe)
     * DN_NIGHT : probe (night scale, IR off) above which it is night
     * DN_N2D   : probe below which it is day (DN_N2D < DN_NIGHT = hysteresis)
     * DN_PROBE : minimum seconds between two probes
     * DN_PROBE_MAX : at night, probe at least this often even if the IR-lit scene does not change
     * DN_BRIGHTER  : at night, probe early when the IR-lit index stays below this % of its baseline...
     * DN_BRIGHT_SEC: ...for this many seconds (ignores people, car lights, noise) */
    int d2n = dn_env("DN_D2N", 3584), n2d = dn_env("DN_N2D", 1536), nlvl = dn_env("DN_NIGHT", 2560);
    int probe = dn_env("DN_PROBE", 300), probe_max = dn_env("DN_PROBE_MAX", 10800);
    int brighter = dn_env("DN_BRIGHTER", 75), bright_sec = dn_env("DN_BRIGHT_SEC", 120), bright_cnt = 0;
    if (nlvl < n2d) nlvl = n2d;
    printf("DAYNIGHT: d2n=%d night=%d n2d=%d probe=%d/%d brighter=%d%% for %d s\n", d2n, nlvl, n2d, probe, probe_max,
           brighter, bright_sec);

    int cur = -1, cnt = 0, tick = 0, last_sw = -1000, last_probe = -100000, settle = 0, ir_base = -1;
    ak_sleep_ms(20000);               /* let the AE settle before the first decision (5 s read garbage) */
    for (;;) {
        char mode[16] = "auto";
        FILE *f = fopen("/tmp/daynight.mode", "r");
        if (f) { if (!fgets(mode, sizeof(mode), f)) strcpy(mode, "auto"); fclose(f); }
        int lumi = dn_lumi();
        if (!strncmp(mode, "day", 3) || !strncmp(mode, "night", 5)) {
            int want = mode[0] == 'n';
            if (want != cur) { dn_apply(want); cur = want; last_sw = settle = tick; ir_base = -1; }
            cnt = 0;
        } else if (cur < 0) {
            int l2 = dn_probe(0);
            int night = l2 > (n2d + nlvl) / 2;
            printf("DAYNIGHT: start probe lumi=%d\n", l2);
            dn_apply(night); cur = night; last_sw = settle = last_probe = tick; ir_base = -1;
        } else if (cur == 0) {
            /* day: a high index only means "maybe night" -> confirm on the night scale */
            cnt = lumi > d2n ? cnt + 1 : 0;
            if (cnt >= 3 && tick - last_sw >= 30 && tick - last_probe >= probe) {
                int l2 = dn_probe(0);
                printf("DAYNIGHT: day lumi=%d, probe lumi=%d (night if > %d)\n", lumi, l2, nlvl);
                last_probe = tick; cnt = 0;
                if (l2 > nlvl) { dn_apply(1); cur = 1; last_sw = settle = tick; ir_base = -1; }
                else dn_set(0, 0);
            }
        } else {
            /* night: the IR LEDs light the scene, so only a probe (IR off) tells real daylight.
             * Probe when the IR-lit index drops (scene brighter), or every DN_PROBE_MAX s. */
            if (tick - settle >= 20) {
                if (ir_base < 0 || lumi > ir_base) ir_base = lumi;
            }
            bright_cnt = (ir_base > 0 && lumi >= 0 && lumi * 100 < ir_base * brighter) ? bright_cnt + 1 : 0;
            int early = bright_cnt >= bright_sec;
            if (tick - last_sw >= 30 && tick - last_probe >= probe && (early || tick - last_probe >= probe_max)) {
                int l2 = dn_probe(1);
                printf("DAYNIGHT: night lumi=%d base=%d, probe lumi=%d (day if < %d)\n", lumi, ir_base, l2, n2d);
                last_probe = settle = tick; ir_base = -1; bright_cnt = 0;
                if (l2 >= 0 && l2 < n2d) { dn_apply(0); cur = 0; last_sw = tick; }
                else dn_gpio(DN_IR_LED, 1);
            }
        }
        if (++tick % 2 == 0) {
            char line[96];
            snprintf(line, sizeof(line), "mode=%s state=%s lumi=%d\n", strtok(mode, "\r\n") ? mode : "auto",
                     cur ? "night" : "day", dn_lumi());
            dn_write("/tmp/daynight.log", line);
        }
        ak_sleep_ms(1000);
    }
    return NULL;
}
'''

anchor_main = 'int main(int argc, char **argv)'
assert s.count(anchor_main) == 1, ("main", s.count(anchor_main))
s = s.replace(anchor_main, func + '\n' + anchor_main, 1)

anchor_start = '    signal (SIGPIPE, SIG_IGN);\n'
assert s.count(anchor_start) == 1, ("sigpipe", s.count(anchor_start))
s = s.replace(anchor_start, anchor_start +
    '    if (!getenv("DN") || atoi(getenv("DN")) != 0) {\n'
    '        ak_pthread_t dn_tid;\n'
    '        ak_thread_create(&dn_tid, daynight_th, NULL, ANYKA_THREAD_MIN_STACK_SIZE, 19);\n'
    '    }\n', 1)

open(p, 'w', encoding='latin-1').write(s)
print("patch daynight OK")

#include "monitor.h"
#include "monitor_cmd.h"
#include "bm/runtime.h"
#include "upload.h"
#include "update.h"
#include "b3dpi.h"
#include "home.h"
#include "input.h"
#include "script/repl.h"
#include "script/luavm.h"
#include "fs/fat.h"
#include "sysinfo.h"
#include "syskeys.h"
#include "testpattern.h"
#include "nes_ppu.h"
#include "sotn_game.h"
#include "drivers/fb.h"
#include "gfx/console.h"
#include "drivers/timer.h"
#include "drivers/uart.h"
#include "drivers/watchdog.h"
#include "lib/crc32.h"
#include "lib/printf.h"
#include "monitor_fs.h"
#include "usb/hid.h"
#include "usb/usb.h"
#include "usb/smsc95xx.h"
#include "carts.h"
#include "shell_menu.h"
#include "shell_code.h"
#include "shell_sdk.h"
#include "config.h"
#include "bt/bt.h"
#include "wifi/wifi.h"
#include "net/net.h"
#include "net/wifi_auto.h"
#include "net/http.h"
#include "net/netxfer.h"
#include "net/netcon.h"
#include "netfetch.h"
#include "bm/bm.h"
#include "pager.h"
#include "bm3d_tech.h"
#include "reports.h"
#include "bmz_install.h"
#include "bm/bmz.h"
#include "audio/audio.h"
#include "crumbs.h"
#include "drivers/watchdog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * The Monitor is a table of commands (monitor_cmd.h). A row has the word,
 * its arguments, one line of help and its handler. The help and the Tab
 * completion come from the table: to add a command, add one row to
 * `commands` below.
 *
 * The bm shell (monitor_run) shows a menu (shell_menu.c). from_key is 1
 * while a handler runs for an item of that menu. Then it may ask (prompt
 * for an address, wait for a second key) and show its pages; in a line
 * it takes its words from the arguments and never waits.
 */
static int from_key;
static int want_exit;                   /* the 'exit' command: leave the bm: prompt */

#define MON_FOCUS "the monitor (bm shell: Enter an item, ':' a line, Esc the menu)"

#define CMD(f) static int f(int argc __attribute__((unused)), char **argv __attribute__((unused)))

static const mcmd_t *cmd_table(void);

static void __attribute__((noinline)) trigger_undef(void)
{
    __asm__ volatile(".word 0xe7f000f0");       /* permanently undefined */
}

static void __attribute__((noinline)) trigger_dabt(void)
{
    uint32_t sctlr;
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(sctlr));
    sctlr |= 1u << 1;                           /* A: alignment checking */
    __asm__ volatile("mcr p15, 0, %0, c1, c0, 0" : : "r"(sctlr));
    volatile uint32_t *p = (volatile uint32_t *)0x8001;
    (void)*p;
}

static void __attribute__((noinline)) trigger_pabt(void)
{
    __asm__ volatile("bkpt #0x33");
}

static void __attribute__((noinline)) trigger_swi(void)
{
    __asm__ volatile("svc #0x42");
}

/* 'G' and "net get": a GET, to try the network from the monitor (M19). With an address
 * it does not ask; without one it asks (Enter: the last one) */
static int net_get_test(const char *given)
{
    static char url[256] = "https://example.com/";
    if (given && *given) {
        snprintf(url, sizeof url, "%s%s", strstr(given, "://") ? "" : "https://", given);
    } else {
        kprintf("address (Enter: %s): ", url);
        char line[240];
        int n = input_read_line(line, sizeof line, 0);
        if (n < 0)
            return 0;
        if (n > 0)
            snprintf(url, sizeof url, "%s%s", strstr(line, "://") ? "" : "https://", line);
    }
    uint32_t t0 = timer_ticks();
    uint8_t *data;
    size_t len;
    http_info_t info;
    int st = http_get_buffer(url, NULL, 8u << 20, &data, &len, &info);
    uint32_t ms = (timer_ticks() - t0) / 1000;
    int ret = 0;
    if (st < 0) {
        kprintf("\x1b[91mget: %s\x1b[0m\n", info.error);
        ret = -1;
    } else {
        kprintf("get: %d, %lu bytes in %lu ms (%lu KB/s), %s\n", st, (unsigned long)len, ms,
                ms ? (unsigned long)(len * 1000 / 1024 / ms) : 0, info.type[0] ? info.type : "no type");
        if (strcmp(info.url, url) != 0)
            kprintf("     from %s\n", info.url);
        if (info.error[0])
            kprintf("     %s\n", info.error);
        size_t show = len < 300 ? len : 300;
        for (size_t i = 0; i < show; i++) {
            char c = (char)data[i];
            kprintf("%c", (c == '\n' || (c >= 32 && c < 127)) ? c : '.');
        }
        if (show)
            kprintf("%s\n", len > show ? "..." : "");
    }
    kprintf("net: time %s\n", net_time_text());
    free(data);
    return ret;
}

/* ---------------------------------------------------------------- handlers */

CMD(c_help)
{
    static char text[9216];
    static const char head[] =
        "commands (games: arrows/wasd, space = A, Esc their menu; Ctrl+Esc or q leaves):\n"
        "  At the bm shell menu Enter runs an item and ':' takes one line. The first\n"
        "  item opens the bm: prompt (Tab completes, Up repeats, exit or Esc leaves).\n"
        "  'help NAME' tells more about one command.\n";
    static const char foot[] =
        ":  a line of commands, ';' between them, run one after the other:\n"
        "       :bench 3d tests=match,quad_tex profiles=GPU,FS2; report send\n"
        "       quotes keep spaces: wifi join \"my net\" \"a password\"\n"
        "     crc: the CRC32 of the page on screen\n"
        "       (crc: WxH bpp=D pitch=P crc32=0x........)\n"
        "     (from the menu too: the ':' takes the line to the monitor; from the PC\n"
        "     core/tools/bm_net.py IP --line \"...\" or easy_install.sh line \"...\")\n"
        "     from the PC: core/tools/bm_net.py IP (console, --send/--play a cart, --kernel)\n";
    if (argc > 1) {
        if (!mcmd_help_one(cmd_table(), argc - 1, argv + 1, text, sizeof text)) {
            char sug[96];
            kprintf("help: no command '%s'", argv[1]);
            if (mcmd_suggest(cmd_table(), argv[1], sug, sizeof sug))
                kprintf("; did you mean: %s", sug);
            kprintf("\n");
            return -1;
        }
    } else {
        mcmd_help_all(cmd_table(), head, foot, text, sizeof text);
    }
    pager_show(text);
    return 0;
}

CMD(c_menu) { carts_menu(console_framebuffer()); return 0; }
/* code [FILE]: Shell Code editor/compiler/runner (vim-like, .b .c .lua .txt) */
CMD(c_code)
{
    const char *path = (argc > 1) ? argv[1] : NULL;
    return shell_code_open(path);
}
CMD(c_sdk) { (void)argc; (void)argv; return shell_sdk_open(); }
/* lua: no word, the REPL; lua -e CODE, one chunk; lua FILE, a script of the SD card */
CMD(c_lua)
{
    if (argc < 2) {
        repl_run();
        return 0;
    }
    if (!luavm_init())
        return 1;                               /* (the state is made on first use) */
    if (!strcmp(argv[1], "-e")) {
        if (argc < 3) {
            kprintf("lua -e needs the code\n");
            return 1;
        }
        char code[512];
        code[0] = 0;
        for (int i = 2; i < argc; i++) {
            strncat(code, argv[i], sizeof code - strlen(code) - 1);
            strncat(code, " ", sizeof code - strlen(code) - 1);
        }
        return luavm_run(code, strlen(code), "=lua") != 0;
    }
    char path[128];
    fat_entry_t e;
    uint8_t *data = NULL;
    size_t len = 0;
    if (mfs_path(argv[1], path, sizeof path) != 0 || fat_find(path, &e) != 0 || e.is_dir) {
        kprintf("lua: %s: not a file\n", argv[1]);
        return 1;
    }
    if (fat_load(&e, &data, &len) != 0) {
        kprintf("lua: %s: %s\n", path, fat_error());
        return 1;
    }
    int r = luavm_run((const char *)data, len, path);
    free(data);
    return r != 0;
}
CMD(c_upload) { upload_and_play(console_framebuffer()); return 0; }
CMD(c_carts_list) { carts_list(); return 0; }
CMD(c_carts_rescan) { carts_init(); carts_list(); return 0; }

/* sys info: a box with the main facts from the bm shell menu; the full list for a typed line (the PC tools, the tests) */
CMD(c_info)
{
    if (!from_key) {
        sysinfo_print();
        return 0;
    }
    char label[12][14], value[12][40];
    const int n = sysinfo_summary(label, value, 12);
    shell_info_draw("System info", (const char (*)[14])label, (const char (*)[40])value, n);
    kprintf("\n-- press a key to go back --\n");
    input_getc_home();
    return 0;
}
/* sys bm3d: the techniques of the V3D driver (docs/reference/bm3d-techniques.txt), in the pager */
CMD(c_bm3d)
{
    pager_show(bm3d_tech_text);
    return 0;
}
CMD(c_heap) { sysinfo_print_heap(); return 0; }
CMD(c_clear) { console_clear(); return 0; }
CMD(c_dmesg) { pager_show(klog_text()); return 0; }
CMD(c_usb) { usb_init(); usb_print(); return 0; }
CMD(c_input) { usb_live_test(5); input_live_test(10); return 0; }
CMD(c_audio) { audio_test(); return 0; }

CMD(c_layout)
{
    if (argc > 1 && strcmp(argv[1], "it") && strcmp(argv[1], "us")) {
        kprintf("layout: it or us\n");
        return -1;
    }
    hid_set_layout(argc > 1 ? argv[1] : hid_layout()[0] == 'i' ? "us" : "it");
    kprintf("keyboard layout: %s\n", hid_layout());
    config_save();
    return 0;
}

CMD(c_via_ram)
{
    if (argc > 1 && strcmp(argv[1], "on") && strcmp(argv[1], "off")) {
        kprintf("via-ram: on or off\n");
        return -1;
    }
    bm_set_via_ram(argc > 1 ? !strcmp(argv[1], "on") : !bm_via_ram());
    kprintf(".bm carts draw %s\n", bm_via_ram() ? "via a RAM buffer" : "directly on screen");
    config_save();
    return 0;
}

CMD(c_pattern)
{
    framebuffer_t *fb = console_framebuffer();
    console_suspend(1);
    draw_test_pattern(fb);
    kprintf("test pattern shown, press any key\n");
    input_getc();
    console_suspend(0);
    return 0;
}

CMD(c_nesppu)
{
    framebuffer_t *fb = console_framebuffer();
    kprintf("nesppu demo running (a/d move, w/space jump, q/Esc exit)\n");
    console_suspend(1);
    nes_ppu_demo(fb);
    console_suspend(0);
    return 0;
}

CMD(c_sotn)
{
    framebuffer_t *fb = console_framebuffer();
    kprintf("sotn ARM32 slice running (Arrows/WASD move, Space/Z jump, X/J slash, LShift/K backdash, q/Esc exit)\n");
    console_suspend(1);
    sotn_demo(fb);
    console_suspend(0);
    return 0;
}

/* X: two keys, so that a stray key never halts the console. In a line: the kind as a word */
CMD(c_crash)
{
    char t;
    if (argc > 1) {
        static const char *const kinds[] = { "undef", "dabt", "pabt", "svc", "freeze", "freeze-irq" };
        static const char letters[] = "uabsfg";
        t = 0;
        for (int i = 0; i < 6; i++)
            if (!strcmp(argv[1], kinds[i]) || (argv[1][1] == 0 && argv[1][0] == letters[i]))
                t = letters[i];
        if (!t) {
            kprintf("crash: undef, dabt, pabt, svc, freeze or freeze-irq\n");
            return -1;
        }
    } else {
        kprintf("crash test: u undefined insn, a data abort, b prefetch abort, "
                "s SVC,\n  f freeze (the watchdog restarts the Pi in 3 s),\n"
                "  g freeze with IRQs on (the guard restarts it in about 23 s); other keys cancel\n");
        t = input_getc();
    }
    if (t == 'u') trigger_undef();
    else if (t == 'a') trigger_dabt();
    else if (t == 'b') trigger_pabt();
    else if (t == 's') trigger_swi();
    else if (t == 'f') {
        crumb("freeze test (X f)", NULL);
        __asm__ volatile("cpsid i" ::: "memory");
        for (;;)
            ;
    }
    else if (t == 'g') {
        crumb("freeze test (X g, IRQs on)", NULL);
        for (;;)
            ;
    }
    else kprintf("cancelled\n");
    return 0;
}

CMD(c_reboot)
{
    kprintf("rebooting...\n");
    crumbs_restart(0);
}

CMD(c_bt_pad) { bt_scan(8); return 0; }
CMD(c_bt_kbd) { bt_pair_keyboard(15); return 0; }
CMD(c_bt_mouse) { bt_pair_mouse(10); return 0; }

CMD(c_bt_forget)
{
    int yes = argc > 1 && !strcmp(argv[1], "yes");
    if (!yes) {
        kprintf("forget all Bluetooth pads, the keyboard and the mouse (keys removed from\n"
                "bm/config.txt)? y = yes\n");
        input_flush();                          /* only a key pressed after the question */
        char k = input_getc();
        yes = k == 'y' || k == 'Y';
    }
    if (yes) {
        int n = bt_forget_all();
        kprintf("bt: %d device%s forgotten; pair again with 'bt pair pad' (DS4: Share + PS),\n"
                "    'bt pair kbd' or 'bt pair mouse'\n", n, n == 1 ? "" : "s");
    } else {
        kprintf("cancelled\n");
    }
    return 0;
}

/* W: start the radio, scan, join the saved network (or ask which) and start the stack */
static int wifi_flow(int save)
{
    wifi_auto_stop();                           /* a try of the menu's left paused: not two at once */
    if (wifi_start() == 0 && wifi_scan() > 0 && wifi_connect() == 0) {
        if (save)
            config_save();
        if (net_start(&net_wifi) == 0)
            net_wait_ip(15000);
        return 0;
    }
    return -1;
}

CMD(c_wifi)
{
    wifi_flow(0);
    return 0;
}

CMD(c_wifi_list)
{
    wifi_auto_stop();
    if (wifi_start() != 0)
        return -1;
    return wifi_scan() < 0 ? -1 : 0;
}

/* wifi join NAME [PASSWORD]: the network is saved in bm/config.txt once it is joined. A
 * network that is not in range makes wifi_connect ask for a number, as W does. */
CMD(c_wifi_join)
{
    char old[3][128];
    const char *const keys[3] = { "wifi_ssid", "wifi_psk", "wifi_security" };
    int had[3];

    if (argc < 2) {
        kprintf("wifi join NAME [PASSWORD]\n");
        return -1;
    }
    for (int i = 0; i < 3; i++) {
        const char *v = config_get(keys[i]);
        had[i] = v != NULL;
        snprintf(old[i], sizeof old[i], "%s", v ? v : "");
    }
    config_set("wifi_ssid", argv[1]);
    config_set("wifi_psk", argc > 2 ? argv[2] : "");
    config_unset("wifi_security");
    if (wifi_flow(1) == 0)
        return 0;
    for (int i = 0; i < 3; i++) {               /* not joined: the network saved before stays */
        if (had[i])
            config_set(keys[i], old[i]);
        else
            config_unset(keys[i]);
    }
    return -1;
}

CMD(c_wifi_forget)
{
    config_unset("wifi_ssid");
    config_unset("wifi_psk");
    config_unset("wifi_security");
    config_save();
    kprintf("wifi: the saved network is forgotten (bm/config.txt)\n");
    return 0;
}

CMD(c_net_status)
{
    kprintf("net: wifi %s, ethernet %s, IP %s, time %s\n",
            wifi_linked() ? "linked" : wifi_up() ? "up, not joined" : "off",
            eth_present() ? "present" : "none", net_ip_text(), net_time_text());
    return 0;
}

CMD(c_net_eth)
{
    eth_diag();
    if (eth_present())
        kprintf("net: IP %s, time %s\n", net_ip_text(), net_time_text());
    return 0;
}

CMD(c_net_get) { return net_get_test(argc > 1 ? argv[1] : NULL); }

/* "net fetch": a .bm, .bme, .bmk or .bmm from the web onto the card (core/src/kernel/netfetch.h). The bytes come into
 * memory, are checked as a cartridge (bm_parse_any, a resource file refused) or, for a .bmk and a .bmm, as the
 * resource file of that kind, then written: a file that is
 * there is replaced only with the word "replace" (a line never waits for a key). github_token goes only to
 * raw.githubusercontent.com, and then no redirect leaves that host. */
typedef struct {
    uint8_t *data;
    size_t len, cap, shown;
    int too_big;
} fetch_buf_t;

static int fetch_sink(void *ctx, const uint8_t *d, size_t n)
{
    fetch_buf_t *b = ctx;
    if (b->len + n > FETCH_MAX) {
        b->too_big = 1;
        return 1;
    }
    if (b->len + n > b->cap) {
        size_t c = b->cap ? b->cap : 256u << 10;
        while (c < b->len + n)
            c *= 2;
        uint8_t *q = realloc(b->data, c);
        if (!q)
            return 1;
        b->data = q;
        b->cap = c;
    }
    memcpy(b->data + b->len, d, n);
    b->len += n;
    if (b->len - b->shown >= (1u << 20)) {
        b->shown = b->len;
        kprintf("\rfetch: %lu KB", (unsigned long)(b->len >> 10));
    }
    return 0;
}

static int fetch_gh_only(void *ctx, const char *url, char *err, size_t en)
{
    (void)ctx;
    static const char want[] = "https://" FETCH_GH_HOST "/";
    if (strncmp(url, want, sizeof want - 1)) {
        snprintf(err, en, "a redirect away from " FETCH_GH_HOST " refused (the token goes nowhere else)");
        return 1;
    }
    return 0;
}

CMD(c_net_fetch)
{
    int replace = argc > 2 && !strcmp(argv[argc - 1], "replace");
    const int words = argc - replace;
    fetch_plan_t p;
    char err[200];
    if (words < 2 || words > 3 || fetch_plan(argv[1], words == 3 ? argv[2] : NULL, &p, err, sizeof err)) {
        kprintf("fetch: %s\n", words < 2 ? "net fetch URL [NAME] [replace]  (URL: https://... or gh:OWNER/REPO/PATH[@BRANCH])" : err);
        return 1;
    }
    fat_entry_t e;
    const int there = fat_find(p.path, &e) == 0;
    if (there && !replace) {
        kprintf("fetch: %s is there already: add the word replace to write over it\n", p.path);
        return 1;
    }
    if (!net_ip()) {
        kprintf("fetch: no network (net status)\n");
        return 1;
    }
    const char *tok = p.github ? config_get("github_token") : NULL;
    char headers[200] = "";
    if (tok && *tok)
        snprintf(headers, sizeof headers, "Authorization: Bearer %s\r\n", tok);
    http_req_t q;
    memset(&q, 0, sizeof q);
    q.headers = headers[0] ? headers : NULL;
    q.same_scheme = 1;
    q.timeout_ms = 30000;
    if (headers[0])
        q.before = fetch_gh_only;
    fetch_buf_t b = { 0 };
    http_info_t info;
    kprintf("fetch: %s\n", p.url);
    const uint32_t t0 = timer_ticks();
    const int st = http_request(p.url, &q, fetch_sink, &b, &info);
    for (volatile char *c = headers; *c; c++)
        *c = 0;
    const uint32_t ms = (timer_ticks() - t0) / 1000;
    if (b.shown)
        kprintf("\n");
    int r = 1;
    if (st < 0 || b.too_big) {
        kprintf("fetch: %s\n", b.too_big ? "over 64 MB" : info.error);
    } else if (st != 200) {
        kprintf("fetch: HTTP %d%s\n", st, st == 404 && p.github && !(tok && *tok)
                ? " (a private repository needs github_token in bm/config.txt)" : "");
    } else {
        bm_cart_t c;
        if (b.len < BM_HEADER_SIZE) {
            kprintf("fetch: %lu bytes: not a cartridge, nothing written\n", (unsigned long)b.len);
        } else if (p.res
                       ? (!bm_is_res(b.data) || bm_parse_any(b.data, b.len, &c, err, sizeof err) ||
                          c.kind != (p.res == FETCH_KIT ? BM_RES_KIT : BM_RES_MODEL))
                       : (bm_is_res(b.data) || bm_parse_any(b.data, b.len, &c, err, sizeof err))) {
            kprintf("fetch: not a %s (%s): nothing written\n",
                    p.res == FETCH_KIT ? "map kit" : p.res == FETCH_MODEL ? "model file" : "cartridge",
                    p.res == FETCH_KIT ? "a .bmk is a map kit file" : p.res == FETCH_MODEL ? "a .bmm is a model file"
                    : bm_is_res(b.data) ? "a resource file" : err);
        } else {
            fat_mkdirs(p.dir);
            const int w = there ? fat_replace(p.path, b.data, b.len) : fat_write_file(p.dir, p.name, b.data, b.len);
            if (w) {
                kprintf("fetch: %s: %s\n", p.path, fat_error());
            } else {
                kprintf("fetch: %s, %lu KB in %lu ms%s\n", p.path, (unsigned long)(b.len >> 10), (unsigned long)ms,
                        there ? " (replaced)" : "");
                carts_init();                   /* the menu lists it */
                r = 0;
            }
        }
    }
    free(b.data);
    return r;
}

/* j: the 3D Bench with its pages. In a line: all or a part (tests=a,b profiles=P), no waiting on pages */
CMD(c_bench_3d)
{
    static char tests[160], profiles[160];
    const char *t = NULL, *p = NULL;

    if (from_key) {
        bm_bench3d(console_framebuffer());
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "tests=", 6)) {
            snprintf(tests, sizeof tests, "%s", argv[i] + 6);
            t = tests;
        } else if (!strncmp(argv[i], "profiles=", 9)) {
            snprintf(profiles, sizeof profiles, "%s", argv[i] + 9);
            p = profiles;
        } else {
            kprintf("b3d: '%s' is not tests=... or profiles=... (left out)\n", argv[i]);
        }
    }
    if (bm_bench3d_part(console_framebuffer(), t, p, 1) != 0) {
        kprintf("b3d: stopped; the rest of the line is not run\n");
        return -1;
    }
    return 0;
}


CMD(c_report_send)
{
    const int left = reports_send_pending();
    kprintf("%s; %d waiting on the SD card\n", reports_last(), left);
    return 0;
}

CMD(c_report_log)
{
    reports_text("log", klog_text(), strlen(klog_text()));
    return 0;
}

CMD(c_update) { update_monitor(); return 0; }

CMD(c_bmz)
{
    int failed;
    const int done = bmz_install_all(&failed);
    kprintf("bmz: %d extracted, %d failed (the files wait in %s)\n", done, failed, BMZ_DIR);
    return failed ? 1 : 0;
}

/* the keys of bm/config.txt that Tab completes after "set" (docs/spec/config-keys.toml; a key
 * that is not here is set all the same) */
static const char *const set_keys[] = {
    "assist_lang=", "battery_icon=", "battery_log=","bm_scale=", "bm_smooth=", "confirm=", "controls=", "dev=",
    "dma_zclear=", "draw=", "game_buttons=", "game_intro=", "gpu3d=", "gpu3d_2d=", "gpu3d_aa=",
    "gpu3d_attr=", "gpu3d_etc1=", "gpu3d_filter=", "gpu3d_fs2=", "gpu3d_later=", "gpu3d_merge=", "gpu3d_mip=",
    "gpu3d_qpu=", "gpu3d_queue=", "gpu3d_sort=", "gpu3d_tex16=", "gpu3d_vs=", "gpu3d_wc=", "layout=", "lock_screen=",
    "mali3d=", "mali_noshadow=", "market_delay=", "menu_scale=", "mouse=", "name=", "perf=",
    "prompts=", "r3d_fast=", "r3d_impostor=", "report_upload=",
    "session_report=", "sound=", "sound_depth=", "v3d_clock=", "volume=",
    "web_max_kib=", "wifi_boot=",
};

static const char *cand_set(int i)
{
    return i >= 0 && i < (int)(sizeof set_keys / sizeof set_keys[0]) ? set_keys[i] : NULL;
}

static const char *cand_help(int i)
{
    for (const mcmd_t *r = cmd_table(); r->name; r++)
        if (i-- == 0)
            return r->name;
    return NULL;
}

/* key=value ... until a restart (save keeps it); no words: the settings as they are */
CMD(c_set)
{
    if (argc < 2) {
        static char list[2048];
        config_list(list, sizeof list);
        kprintf("%s", list);
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        char *w = argv[i];
        char *eq = strchr(w, '=');
        if (eq && eq > w) {
            *eq = 0;
            config_set(w, eq + 1);
            kprintf("set %s=%s (until a restart; save keeps it)\n", w, eq + 1);
        } else {
            kprintf("set: '%s' is not key=value\n", w);
            return -1;
        }
    }
    return 0;
}

CMD(c_save)
{
    config_save();
    kprintf("bm/config.txt saved\n");
    return 0;
}

/* a game by name, after the set of its flags (overbit_bench=...) */
CMD(c_play)
{
    char name[96];
    int n = 0;
    for (int i = 1; i < argc; i++)
        n += snprintf(name + n, sizeof name - (size_t)n, "%s%s", i > 1 ? " " : "", argv[i]);
    if (argc < 2 || carts_play_title(console_framebuffer(), name) != 0) {
        kprintf("play: no game or tool '%s' on this console\n", argc < 2 ? "" : name);
        return -1;
    }
    return 0;
}

CMD(c_err)
{
    const char *e = bm_last_error();
    if (e && *e)
        kprintf("err: %s\n", e);
    else
        kprintf("err: none\n");
    char title[64];
    if (bm_suspended(title, sizeof title) && title[0])
        kprintf("running: %s\n", title);
    else
        kprintf("running: menu\n");
    return 0;
}

/* the CRC32 of the page on screen (zlib.crc32 of its bytes): a golden to keep from the
 * same Pi, compared by the PC (R-NET7) */
CMD(c_crc)
{
    const framebuffer_t *f = console_framebuffer();
    const uint8_t *page = f->mem + (size_t)f->shown * f->height * f->pitch;
    kprintf("crc: %lux%lu bpp=%lu pitch=%lu crc32=0x%08lx\n", (unsigned long)f->width,
            (unsigned long)f->height, (unsigned long)f->depth, (unsigned long)f->pitch,
            (unsigned long)crc32(page, f->height * f->pitch));
    return 0;
}

/* the VPM micro-benchmark of the V3D (core/src/gpu/qpu_bench.c; the Pi only: weak elsewhere) */
extern int qpu_vpm_bench(uint32_t (*us)(void), char *line, size_t n) __attribute__((weak));
static uint32_t mon_us(void) { return timer_ticks(); }
CMD(c_bench_vpm)
{
    (void)argc; (void)argv;
    if (!qpu_vpm_bench) {
        kprintf("vpm bench: no V3D on this console\n");
        return 1;
    }
    char line[320];
    const int r = qpu_vpm_bench(mon_us, line, sizeof line);
    kprintf("%s\n", line);
    return r ? 1 : 0;
}

CMD(c_ls) { return mfs_ls(argc, argv); }
CMD(c_cd) { return mfs_cd(argc, argv); }
CMD(c_pwd) { return mfs_pwd(argc, argv); }
CMD(c_cat) { return mfs_cat(argc, argv); }
CMD(c_cp) { return mfs_cp(argc, argv); }
CMD(c_rm) { return mfs_rm(argc, argv); }
CMD(c_mkdir) { return mfs_mkdir(argc, argv); }

CMD(c_exit)
{
    want_exit = 1;
    return 0;
}

/* ------------------------------------------------------------------ table */

static const mcmd_t carts_sub[] = {
    { .name = "list", .help = "list the cartridges", .fn = c_carts_list },
    { .name = "rescan", .help = "re-read the SD card", .fn = c_carts_rescan },
    { NULL }
};

static const mcmd_t sys_sub[] = {
    { .name = "info", .help = "system information", .fn = c_info },
    { .name = "bm3d", .help = "the techniques of the bm3D drivers, V3D and Mali (pager)", .fn = c_bm3d },
    { .name = "heap", .help = "heap usage", .fn = c_heap },
    { .name = "clear", .help = "clear the screen", .fn = c_clear },
    { .name = "dmesg", .help = "everything printed since boot (pager)", .fn = c_dmesg },
    { .name = "usb", .help = "USB: scan the port and the hub", .fn = c_usb },
    { .name = "input", .help = "input test: USB, then each player (10 s)", .fn = c_input },
    { .name = "layout", .args = "[it|us]", .help = "keyboard layout (no word: the other one)", .fn = c_layout },
    { .name = "via-ram", .args = "[on|off]", .help = ".bm drawing: via RAM / direct", .fn = c_via_ram },
    { .name = "audio", .help = "HDMI sound status and a test tune", .fn = c_audio },
    { .name = "test-pattern", .help = "HDMI test pattern (any key returns)", .fn = c_pattern },
    { .name = "crash", .args = "[KIND]", .help = "crash test: undef dabt pabt svc freeze ...", .fn = c_crash },
    { .name = "reboot", .help = "reboot (the chainloader asks for a kernel)", .fn = c_reboot },
    { NULL }
};

static const mcmd_t bt_pair_sub[] = {
    { .name = "pad", .help = "pair a controller (DS4: Share + PS)", .fn = c_bt_pad },
    { .name = "kbd", .help = "pair a LE keyboard (hold Easy-Switch)", .fn = c_bt_kbd },
    { .name = "mouse", .help = "pair a mouse (LE or classic, no code)", .fn = c_bt_mouse },
    { NULL }
};

static const mcmd_t bt_sub[] = {
    { .name = "pair", .help = "pair a device", .sub = bt_pair_sub },
    { .name = "forget", .args = "[yes]", .help = "forget all pads, keyboard, mouse", .fn = c_bt_forget },
    { NULL }
};

static const mcmd_t wifi_sub[] = {
    { .name = "list", .help = "start the radio, list the networks", .fn = c_wifi_list },
    { .name = "join", .args = "NAME [PASSWORD]", .help = "join a network, save it", .fn = c_wifi_join },
    { .name = "forget", .help = "forget the saved network", .fn = c_wifi_forget },
    { NULL }
};

static const mcmd_t net_sub[] = {
    { .name = "status", .help = "WiFi, Ethernet, IP address, time", .fn = c_net_status },
    { .name = "eth", .help = "Ethernet (Pi 1 B / B+): link, counters", .fn = c_net_eth },
    { .name = "get", .args = "URL", .help = "get a web address: status, size, speed", .fn = c_net_get },
    { .name = "fetch", .args = "URL [NAME] [replace]", .help = "a .bm/.bme/.bmk/.bmm from https or gh: to the card", .fn = c_net_fetch },
    { NULL }
};

static const mcmd_t bench_sub[] = {
    { .name = "3d", .args = "[tests=A,B profiles=P]", .help = "3D Bench, bars and a saved report", .fn = c_bench_3d },
    { .name = "vpm", .help = "V3D micro-benchmark: QPU job, gathers, VPM stores, ARM slowdown", .fn = c_bench_vpm },
    { NULL }
};

static const mcmd_t report_sub[] = {
    { .name = "send", .help = "send the reports in bm/reports", .fn = c_report_send },
    { .name = "log", .help = "the log since boot as a report", .fn = c_report_log },
    { NULL }
};

static const mcmd_t commands[] = {
    { .name = "help", .args = "[COMMAND]", .help = "this list, or one command", .fn = c_help, .cand = cand_help },
    { .name = "menu", .help = "cartridge menu, or PS on a pad", .fn = c_menu },
    { .name = "code", .args = "[FILE]", .help = "Shell Code editor/compiler/runner (.b, .c, .lua)", .fn = c_code, .path = 1 },
    { .name = "sdk", .help = "Shell SDK: make NES, SNES and bm cartridges", .fn = c_sdk },
    { .name = "nesppu", .help = "Native NES PPU & ARMv6 ASM test", .fn = c_nesppu },
    { .name = "sotn", .help = "Native Castlevania SOTN (ARM32) forest + entrance", .fn = c_sotn },
    { .name = "carts", .help = "the cartridges (SD: / and /bm)", .sub = carts_sub },
    { .name = "lua", .args = "[FILE | -e CODE]", .help = "Lua REPL (Esc, Ctrl-D, exit() return)", .fn = c_lua, .path = 1 },
    { .name = "upload", .help = "receive a cartridge over serial, play it", .fn = c_upload },
    { .name = "sys", .help = "the system", .sub = sys_sub },
    { .name = "bt", .help = "Bluetooth", .sub = bt_sub },
    { .name = "wifi", .help = "start, scan, join (saved in config.txt)", .fn = c_wifi, .sub = wifi_sub },
    { .name = "net", .help = "the network", .sub = net_sub },
    { .name = "bench", .help = "benchmarks", .sub = bench_sub },
    { .name = "report", .help = "the reports of the tests", .sub = report_sub },
    { .name = "update", .help = "update from GitHub (asks first)", .fn = c_update },
    { .name = "bmz", .help = "extract the .bmz files of /bmz into their folders", .fn = c_bmz },
    { .name = "set", .args = "[KEY=VALUE ...]", .help = "bm/config.txt keys until a restart", .fn = c_set, .cand = cand_set },
    { .name = "save", .help = "write bm/config.txt", .fn = c_save },
    { .name = "play", .args = "NAME", .help = "play a game, or open a tool (editor, code, sound, ...)", .fn = c_play },
    { .name = "err", .help = "the last runtime error, the game running", .fn = c_err },
    { .name = "crc", .help = "CRC32 of the page on screen", .fn = c_crc },
    { .name = "ls", .args = "[PATH]", .help = "list a folder of the SD card", .fn = c_ls, .path = 1 },
    { .name = "cd", .args = "[PATH]", .help = "go to a folder (no path: the root)", .fn = c_cd, .path = 1 },
    { .name = "pwd", .help = "the current folder", .fn = c_pwd },
    { .name = "cat", .args = "FILE", .help = "show a text file (the first 16 KB)", .fn = c_cat, .path = 1 },
    { .name = "cp", .args = "FILE TO", .help = "copy a file (a new name is 16.3)", .fn = c_cp, .path = 1 },
    { .name = "rm", .args = "FILE", .help = "remove a file", .fn = c_rm, .path = 1 },
    { .name = "mkdir", .args = "PATH", .help = "make a folder (16.3 names)", .fn = c_mkdir, .path = 1 },
    { .name = "exit", .help = "leave the bm: prompt (back to the shell menu)", .fn = c_exit },
    /* the words of before: same syntax, same output */
    { .name = "b3d", .alias = "bench 3d" },
    { .name = "vpm", .alias = "bench vpm" },
    { .name = "vim", .alias = "code" },
    { .name = "ed", .alias = "code" },
    { .name = "shell_code", .alias = "code" },
    { .name = "log", .alias = "report log" },
    { .name = "send", .alias = "report send" },
    { .name = "reboot", .alias = "sys reboot" },
    { .name = "get", .alias = "net get" },
    { NULL }
};

static const mcmd_t *cmd_table(void)
{
    return commands;
}

/* --------------------------------------------------------------- the line */

static medit_t ed;                      /* one editor: the history lasts until the reboot */
static int ed_ready;

static void con_out(const char *s)
{
    kprintf("%s", s);
}

/* a key from the keyboard, the serial line or the network console, as the editor reads it.
 * An ESC with nothing behind it for 100 ms is the Esc key (a terminal's arrow keys send the
 * rest at once); the USB keyboard gives its arrows as HID_KEY_*. */
#define EK_HOME (-2)                    /* the PS button */
#define EK_PLAY (-3)                    /* a cartridge arrived over the network */

static int edit_key(void)
{
    int c;
    if (medit_in_escape(&ed)) {
        uint32_t t0 = timer_ticks();
        while ((c = input_key()) < 0)
            if (timer_ticks() - t0 > 100000)
                return MEDIT_K_ESC;
    } else {
        c = input_getc_home();
    }
    if (c == INPUT_HOME)
        return EK_HOME;
    if (c == INPUT_NET_PLAY)
        return EK_PLAY;
    switch (c) {
    case HID_KEY_UP: return MEDIT_K_UP;
    case HID_KEY_DOWN: return MEDIT_K_DOWN;
    case HID_KEY_LEFT: return MEDIT_K_LEFT;
    case HID_KEY_RIGHT: return MEDIT_K_RIGHT;
    case HID_KEY_HOME: return MEDIT_K_HOME;
    case HID_KEY_END: return MEDIT_K_END;
    case HID_KEY_DEL: return MEDIT_K_DEL;
    default: return c < 0x80 ? c : 0;
    }
}

static void net_play(void)              /* bm_net.py --play */
{
    uint8_t *buf;
    size_t len;
    if (netxfer_take_play(&buf, &len)) {
        carts_play_buffer(console_framebuffer(), buf, len);
        free(buf);
    }
}

/* One edited line after the prompt: MEDIT_LINE (the text is in the editor), MEDIT_CANCEL,
 * MEDIT_EXIT, or EK_HOME */
static int edit_read(const char *prompt)
{
    if (!ed_ready) {
        medit_init(&ed, commands, con_out);
        ed_ready = 1;
    }
    medit_begin(&ed, prompt, 1);
    hid_text_mode(1);                           /* a USB keyboard's arrows, Home, End, Del as keys */
    for (;;) {
        int k = edit_key();
        if (k == EK_HOME) {
            kprintf("\n");
            hid_text_mode(0);
            return EK_HOME;
        }
        if (k == EK_PLAY) {
            hid_text_mode(0);
            net_play();
            hid_text_mode(1);
            medit_redraw(&ed);
            continue;
        }
        int r = medit_feed(&ed, k);
        if (r != MEDIT_NONE) {
            hid_text_mode(0);
            return r;
        }
    }
}

/* ':' a line of commands for the tests (2026-10-05: one string sent to the user instead of
 * many settings): ';' between commands; each says what it does, a word not known stops the
 * line. quiet: at the bm: prompt, where the line is on the screen already */
static int quiet_line;

static void line_before(int argc, char **argv)
{
    if (quiet_line)
        return;
    kprintf("\x1b[96m:");
    for (int i = 0; i < argc; i++)
        kprintf(" %s", argv[i]);
    kprintf("\x1b[0m\n");
}

static void line_error(const char *msg)
{
    kprintf("%s\n", msg);
}

static int line_run(const char *text, int quiet)
{
    char line[MEDIT_LINE_MAX];                  /* not static: a Lua script (bm.sh) runs a line inside a line */
    static const mcmd_hooks_t hooks = { line_before, line_error };
    snprintf(line, sizeof line, "%s", text);
    crumb("monitor line", line);
    quiet_line = quiet;
    int r = mcmd_run_line(commands, line, &hooks);
    quiet_line = 0;
    return r;
}

/* bm.sh in the shell's Lua: one line, what it printed in out */
static int monitor_sh(const char *text, char *out, size_t cap)
{
    klog_capture(out, cap);
    int r = line_run(text, 1);
    klog_capture(NULL, 0);
    return r;
}

/* the bm: prompt: lines until 'exit', Esc or Ctrl-D. 1 if the PS button asked for the menu */
static int prompt_mode(void)
{
    int home = 0;
    want_exit = 0;
    kprintf("the bm: prompt: 'help' lists the commands; Tab completes, Up repeats, 'exit' or Esc leaves\n");
    for (;;) {
        console_suspend(0);                     /* (a stopped test left it hidden: bm_video_leave) */
        netcon_focus(MON_FOCUS, "bm: ");
        crumb("monitor, waiting for a line", NULL);
        int r = edit_read("bm: ");
        if (r == EK_HOME) {
            home = 1;
            break;
        }
        if (r == MEDIT_EXIT)
            break;
        if (r == MEDIT_CANCEL || !medit_text(&ed)[strspn(medit_text(&ed), " \t")])
            continue;
        line_run(medit_text(&ed), 1);
        if (want_exit)
            break;
    }
    want_exit = 0;
    netcon_focus(MON_FOCUS, "> ");
    return home;
}

/* ':' */
static int line_commands(void)
{
    int r = edit_read(":");
    if (r == EK_HOME)
        return 1;
    if (r != MEDIT_LINE)
        return 0;
    if (!medit_text(&ed)[strspn(medit_text(&ed), " \t")])
        return prompt_mode();                   /* ':' and Enter: the prompt stays */
    line_run(medit_text(&ed), 0);
    want_exit = 0;                              /* 'exit' in a one-shot line: nothing to leave */
    kprintf("the line is done\n");
    return 0;
}

/* a key of the bm shell: the keyboard, the serial line or the network console. The terminal's arrow keys
 * come as ESC [ A; an ESC that nothing follows for 100 ms is the Esc key (as in edit_key). */
static int shell_key(const smenu_t *m)
{
    int c;
    hid_text_mode(1);                           /* a USB keyboard's arrows as keys */
    if (smenu_in_escape(m)) {
        uint32_t t0 = timer_ticks();
        while ((c = input_key()) < 0)
            if (timer_ticks() - t0 > 100000) {
                hid_text_mode(0);
                return MEDIT_K_ESC;
            }
    } else {
        c = input_getc_home();
    }
    hid_text_mode(0);
    if (c == INPUT_HOME)
        return EK_HOME;
    if (c == INPUT_NET_PLAY)
        return EK_PLAY;
    switch (c) {
    case HID_KEY_UP: return MEDIT_K_UP;
    case HID_KEY_DOWN: return MEDIT_K_DOWN;
    default: return c < 0x80 ? c : 0;
    }
}

/* Enter on an item: Command line (no line) is the bm: prompt, the others run a line of commands. 1 if the
 * PS button asked for the cartridge menu. */
static int shell_run_item(const smenu_item_t *it)
{
    if (!it->line)
        return prompt_mode();
    console_clear();
    from_key = 1;                               /* the item may ask and show pages */
    line_run(it->line, 1);
    from_key = 0;
    want_exit = 0;
    if (it->wait) {
        kprintf("\n-- press a key to go back --\n");
        input_getc_home();
    }
    return 0;
}

/* ---- the file list under the menu: the folders and files of a folder of the SD card ---- */

#define FL_MAX 96
static char fl_dir[160] = "/";
static shell_file_t fl[FL_MAX];

static int fl_lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* ".." first, then the folders, then the files; by name, case ignored */
static int fl_cmp(const void *a, const void *b)
{
    const shell_file_t *x = a, *y = b;
    const int ux = !strcmp(x->name, ".."), uy = !strcmp(y->name, "..");
    if (ux != uy)
        return uy - ux;
    if (x->is_dir != y->is_dir)
        return y->is_dir - x->is_dir;
    const char *p = x->name, *q = y->name;
    while (*p && fl_lower(*p) == fl_lower(*q))
        p++, q++;
    return fl_lower(*p) - fl_lower(*q);
}

/* Reads fl_dir into fl and gives the rows to the menu. keep: the row to select ("" or NULL: keep m's row). */
static void fl_load(smenu_t *m, const char *keep)
{
    const int was = m->filesel, was_in = m->in_files;
    int n = 0;
    if (strcmp(fl_dir, "/")) {
        snprintf(fl[n].name, sizeof fl[n].name, "..");
        fl[n++].is_dir = 1;
    }
    fat_dir_t d;
    fat_entry_t e;
    if (fat_opendir(&d, fl_dir) == 0)
        while (n < FL_MAX && fat_readdir(&d, &e)) {
            if (e.name[0] == '.')
                continue;
            snprintf(fl[n].name, sizeof fl[n].name, "%s", e.name);
            fl[n].size = e.size;
            fl[n++].is_dir = e.is_dir;
        }
    qsort(fl, (size_t)n, sizeof fl[0], fl_cmp);
    smenu_set_files(m, n);
    m->in_files = was_in && n > 0;
    if (keep && *keep) {
        for (int i = 0; i < n; i++)
            if (!strcmp(fl[i].name, keep))
                m->filesel = i;
    } else if (!keep) {
        m->filesel = was < n ? was : n - 1;     /* back from a game or the editor: the same row */
        if (m->filesel < 0)
            m->filesel = 0;
    }
}

/* 1 if the first 512 bytes of the file have no zero byte (an empty file is text) */
static int fl_is_text(const char *path)
{
    fat_entry_t e;
    uint8_t head[512];
    if (fat_find(path, &e) != 0 || fat_read_head(&e, head) != 0)
        return 0;
    const uint32_t n = e.size < sizeof head ? e.size : (uint32_t)sizeof head;
    for (uint32_t i = 0; i < n; i++)
        if (!head[i])
            return 0;
    return 1;
}

/* The folder above fl_dir; the folder it leaves is the row to select. */
static void fl_parent(smenu_t *m)
{
    if (!strcmp(fl_dir, "/"))
        return;
    char *slash = strrchr(fl_dir, '/');
    char child[SHELL_FILE_NAME];
    snprintf(child, sizeof child, "%s", slash + 1);
    if (slash == fl_dir)
        slash[1] = 0;
    else
        *slash = 0;
    fl_load(m, child);
}

/* Enter on a row: a folder opens in the list; a cartridge (.bm, .b16) plays; a NES or SNES ROM starts
 * its emulator cartridge; a text file opens in Shell Code; any other file gets a line on the screen. */
static void fl_open(smenu_t *m)
{
    const shell_file_t *f = &fl[m->filesel];
    const int kind = shell_file_kind(f);
    if (kind == SHELL_KIND_UP) {
        fl_parent(m);
        return;
    }
    char path[sizeof fl_dir + SHELL_FILE_NAME + 1];
    snprintf(path, sizeof path, "%s%s%s", fl_dir, strcmp(fl_dir, "/") ? "/" : "", f->name);
    if (f->is_dir) {
        if (strlen(path) >= sizeof fl_dir)
            return;
        snprintf(fl_dir, sizeof fl_dir, "%s", path);
        fl_load(m, "");
        m->filesel = 0;
        return;
    }
    console_clear();
    from_key = 1;
    if (kind == SHELL_KIND_CART) {
        kprintf("play %s\n", path);
        if (carts_play_path(console_framebuffer(), path) != 0) {
            kprintf("cannot read %s: %s\n-- press a key to go back --\n", path, fat_error());
            input_getc_home();
        }
    } else if (kind == SHELL_KIND_NES || kind == SHELL_KIND_SNES) {
        const int snes = kind == SHELL_KIND_SNES;
        kprintf("rom %s\n", path);
        if (carts_play_rom(console_framebuffer(), path, snes) != 0) {
            kprintf("%s is not installed: get it from Market > Apps\n-- press a key to go back --\n",
                    snes ? "bm SNES" : "bm NES");
            input_getc_home();
        }
    } else if (fl_is_text(path)) {
        kprintf("code %s\n", path);
        shell_code_open(path);
    } else {
        kprintf("%s: no app opens this file (not a cartridge, not text)\n-- press a key to go back --\n", path);
        input_getc_home();
    }
    from_key = 0;
    want_exit = 0;
    fl_load(m, NULL);
}

void monitor_run(void)
{
    bm_set_sh(monitor_sh);
    smenu_t m;
    int n;
    const smenu_item_t *items = shell_menu_items(&n);
    smenu_init(&m, items, n);
    fl_load(&m, "");
    m.sel = 1;                                  /* Command line: Enter on the serial line opens the prompt, as before */
    kprintf("\nbm shell: Enter runs the selected item (Command line opens the bm: prompt), ':' takes a line, "
            "Esc the cartridge menu\n");

    int redraw = 1;
    for (;;) {
        console_suspend(0);                     /* (a stopped test left it hidden: bm_video_leave) */
        if (redraw) {
            shell_menu_draw(&m, fl_dir, fl);
            redraw = 0;
        }
        netcon_focus(MON_FOCUS, "> ");
        kprintf("> ");
        console_write("\r\x1b[K");               /* the marker is for the serial line: the screen shows none */
        crumb("monitor, waiting for a key", NULL);
        const int c = shell_key(&m);
        if (c == EK_PLAY) {
            kprintf("\n");
            net_play();
            redraw = 1;
            continue;
        }
        const int act = c == EK_HOME ? SMENU_LEAVE : smenu_feed(&m, c);   /* PS on a controller: the menu */
        if (c == ':')
            kprintf(":");
        if (act != SMENU_NONE || c == '\r' || c == '\n')
            kprintf("\n");
        crumb("monitor key", NULL);

        switch (act) {
        case SMENU_MOVE:
            redraw = 1;
            break;
        case SMENU_RUN:
            if (shell_run_item(smenu_current(&m)))
                carts_menu(console_framebuffer());      /* the PS button */
            fl_load(&m, NULL);                          /* the item may have changed the card */
            redraw = 1;
            break;
        case SMENU_FILE:
            fl_open(&m);
            redraw = 1;
            break;
        case SMENU_PARENT:
            fl_parent(&m);
            redraw = 1;
            break;
        case SMENU_LINE:
            if (line_commands())
                carts_menu(console_framebuffer());
            break;
        case SMENU_LEAVE:
            carts_menu(console_framebuffer());
            fl_load(&m, NULL);
            redraw = 1;
            break;
        default:
            kprintf("\r");                      /* a key that does nothing: the marker stays */
        }
    }
}

// clock.c - unilang 128x64 monochrome alarm clock
//
// Keys: UP/DOWN select row, LEFT/RIGHT change value, A toggles ON/OFF rows
//       START opens settings (START or B closes and saves)
//       While ringing: A = snooze, B = discard
//       SELECT switches between the clock and the pomodoro timer
//       Pomodoro: START run/pause, A skip phase, B reset phase, UP opens its settings
//                 (UP/DOWN select row, LEFT/RIGHT change value, START or B closes and saves)
//
// Save file (.uls): alarm, settings, and the clock time at the last save.
// WiFi: if isflagsupported(15, 1), the clock fetches UTC unix time over plain
// HTTP at boot. TZ_ADD is the seconds to add to UTC for your zone
// (UTC-5 = 68400, UTC+1 = 3600). If the fetch fails, the saved time is kept.

#define M_CLOCK    0
#define M_SETTINGS 1
#define M_RINGING  2
#define M_POMO     3
#define M_PSET     4

#define NSTARS 24
#define NROWS  12
#define CFG_LEN 13
#define P_ROWS  5

#define TZ_ADD 0          // seconds added to UTC (use 86400 - offset for west of UTC)

// 7-seg bits: a=1 b=2 c=4 d=8 e=16 f=32 g=64
const uint8_t SEG[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
const uint8_t SNOOZE_VALS[4] = {5, 9, 10, 15};
const uint8_t KEY_UNIX[8] = {117, 110, 105, 120, 116, 105, 109, 101}; // "unixtime"

// ---- state ----
uint32_t mode = M_CLOCK;
uint32_t sel = 0;
uint32_t prevkeys = 0;
uint32_t frame = 0;

uint32_t base_secs = 43200;   // time of day (secs) at base_ms, default 12:00
uint32_t base_ms = 0;

// opt bits: 0 alarm on, 1 repeat daily, 2 24h, 3 twinkle,
//           4 shooting star, 5 rising beep, 6 invert pulse
uint32_t opt = 121;
uint32_t alarm_h = 7;
uint32_t alarm_m = 30;
uint32_t snooze_idx = 1;

uint32_t fired = 0;
uint32_t snoozing = 0;
uint32_t snooze_end = 0;
uint32_t ring_start = 0;
uint32_t last_beep = 0;
uint32_t beep_due = 0;

uint32_t sx[NSTARS];
uint32_t sy[NSTARS];
uint32_t sl[NSTARS];   // layer 0 far (slowest), 1 mid, 2 near (fastest)

uint32_t shoot_on = 0;
uint32_t shoot_x = 0;
uint32_t shoot_y = 0;

uint8_t cfg[CFG_LEN];  // [0] alarm h, [1] alarm m, [2] opt, [3] snooze, [4..7] clock secs (big-endian)
                       // [8] work min, [9] short min, [10] long min, [11] rounds, [12] auto next

// ---- pomodoro state ----
uint32_t view = M_CLOCK;   // screen to return to after the alarm rings
uint32_t p_work = 25;
uint32_t p_short = 5;
uint32_t p_long = 15;
uint32_t p_rounds = 4;
uint32_t p_auto = 1;       // start the next phase automatically
uint32_t p_phase = 0;      // 0 work, 1 short break, 2 long break
uint32_t p_round = 0;      // work sessions finished in this cycle
uint32_t p_run = 0;
uint32_t p_fresh = 1;      // phase not started yet (uses the live setting length)
uint32_t p_end = 0;        // gettime() when the phase ends (while running)
uint32_t p_left = 0;       // ms left (while paused)
uint32_t p_psel = 0;
uint32_t p_beeps = 0;
uint32_t p_beep_t = 0;
uint32_t p_bfreq = 880;

// ---- WiFi time sync state ----
char sync_url[] = "http://worldtimeapi.org/api/timezone/Etc/UTC";
char sync_path[] = "";
char sync_hdr[] = "";
uint8_t resp[512];
uint32_t resp_len = 0;
uint32_t sync_handle = 0;
uint32_t sync_state = 0;   // 0 idle, 1 waiting for response, 2 done
uint32_t sync_t0 = 0;

// ---- time ----
uint32_t cur_secs() {
    uint32_t el = (gettime() - base_ms) / 1000;
    return (base_secs + el) % 86400;
}

void set_clock(uint32_t s) {
    base_secs = s;
    base_ms = gettime();
}

uint32_t disp_hour(uint32_t h) {
    if (opt & 4) return h;
    uint32_t t = h % 12;
    if (t == 0) return 12;
    return t;
}

// does resp[at..at+7] equal "unixtime"?
uint32_t match_key(uint32_t at) {
    uint32_t k = 0;
    while (k < 8) {
        if (resp[at + k] != KEY_UNIX[k]) return 0;
        k++;
    }
    return 1;
}

// find "unixtime":<digits> in the response body and return the number
uint32_t parse_unixtime(uint32_t n) {
    uint32_t i = 0;
    while (i + 8 < n) {
        if (match_key(i)) {
            uint32_t j = i + 8;
            while (j < n && resp[j] != ':') j++;
            j++;
            while (j < n && resp[j] == ' ') j++;
            uint32_t v = 0;
            while (j < n && resp[j] >= '0' && resp[j] <= '9') {
                v = v * 10 + (resp[j] - '0');
                j++;
            }
            return v;
        }
        i++;
    }
    return 0;
}

// Start a non-blocking HTTP GET. Returns 1 if the request was started.
uint32_t start_sync() {
    sync_handle = netopen(NET_HTTP, 0, 0, sync_url, 0);
    if (sync_handle == 0xffffffff) return 0;
    if (!nethttp(sync_handle, NET_HTTP_GET, sync_path, sync_hdr, NULL, 0)) {
        netclose(sync_handle);
        return 0;
    }
    sync_t0 = gettime();
    resp_len = 0;
    sync_state = 1;
    return 1;
}

// Called every frame. Reads the response as it arrives and sets the clock.
void poll_sync(uint32_t now) {
    if (sync_state != 1) return;

    uint32_t st = nethttpstatus(sync_handle);
    if (st) {
        while (netavail(sync_handle) && resp_len < 511) {
            uint32_t got = netrecv(sync_handle, resp + resp_len, 511 - resp_len);
            if (got == 0) break;
            resp_len = resp_len + got;
        }
        uint32_t done = (netstatus(sync_handle) == NET_CLOSED) || resp_len >= 511;
        if (done) {
            uint32_t unix = 0;
            if (st == 200) unix = parse_unixtime(resp_len);
            netclose(sync_handle);
            sync_state = 2;
            if (unix > 1700000000) set_clock((unix + TZ_ADD) % 86400);
        }
        return;
    }

    // no status yet: give up after 8 seconds or if the connection dropped
    if (now - sync_t0 > 8000 || netstatus(sync_handle) == NET_CLOSED) {
        netclose(sync_handle);
        sync_state = 2;
    }
}

// ---- drawing helpers ----
// Segments are 1 px thick and 4 px long. A 6x11 digit has W = 4 + 2*1, H = 2*4 + 3*1.
void seg_digit(uint32_t d, uint32_t x, uint32_t y, uint32_t W, uint32_t H, uint32_t t, uint32_t c) {
    uint32_t s = SEG[d];
    uint32_t M = (H - t) / 2;
    uint32_t vt = M - t;
    uint32_t vb = H - M - 2 * t;
    uint32_t hw = W - 2 * t;
    if (s & 1)  fillrect(x + t, y, hw, t, c);
    if (s & 2)  fillrect(x + W - t, y + t, t, vt, c);
    if (s & 4)  fillrect(x + W - t, y + M + t, t, vb, c);
    if (s & 8)  fillrect(x + t, y + H - t, hw, t, c);
    if (s & 16) fillrect(x, y + M + t, t, vb, c);
    if (s & 32) fillrect(x, y + t, t, vt, c);
    if (s & 64) fillrect(x + t, y + M, hw, t, c);
}

void draw_hm(uint32_t h, uint32_t m, uint32_t x0, uint32_t y, uint32_t big, uint32_t c, uint32_t blink) {
    uint32_t W = 6; uint32_t H = 10; uint32_t t = 2; uint32_t P = 8; uint32_t G = 3;
    if (big) { W = 20; H = 34; t = 4; P = 26; G = 9; }
    uint32_t cx = x0 + 2 * P + (P - W) / 2;
    if ((opt & 4) || h >= 10) seg_digit(h / 10, x0, y, W, H, t, c);
    seg_digit(h % 10, x0 + P, y, W, H, t, c);
    if (blink) {
        fillrect(cx, y + H / 3, t, t, c);
        fillrect(cx, y + (2 * H) / 3, t, t, c);
    }
    seg_digit(m / 10, cx + G, y, W, H, t, c);
    seg_digit(m % 10, cx + G + P, y, W, H, t, c);
}

void draw_two(uint32_t n, uint32_t x, uint32_t y, uint32_t c) {
    seg_digit(n / 10, x, y, 5, 7, 1, c);
    seg_digit(n % 10, x + 6, y, 5, 7, 1, c);
}

// ---- stars (slow parallax) ----
void init_stars() {
    uint32_t i = 0;
    while (i < NSTARS) {
        sx[i] = rand(0, 128);
        sy[i] = rand(0, 64);
        sl[i] = rand(0, 3);
        i++;
    }
}

// A star moves 1 px every (10 - 3*layer) frames: layer 0 = 10, 1 = 7, 2 = 4.
void move_stars() {
    uint32_t i = 0;
    while (i < NSTARS) {
        uint32_t period = 10 - 3 * sl[i];
        if (frame % period == 0) {
            if (sx[i] == 0) {
                sx[i] = 127;
                sy[i] = rand(0, 64);
                sl[i] = rand(0, 3);
            } else {
                sx[i] = sx[i] - 1;
            }
        }
        i++;
    }
}

void draw_stars(uint32_t night, uint32_t twinkle, uint32_t fg) {
    uint32_t n = NSTARS;
    if (night) n = NSTARS / 2;   // auto-dim at night
    uint32_t i = 0;
    while (i < n) {
        uint32_t show = 1;
        // far stars (layer 0) are dimmer: skip them on odd frames
        if (sl[i] == 0 && (frame & 1)) show = 0;
        if (twinkle && ((frame + i * 5) % 16) == 0) show = 0;
        if (show) setpixel(sx[i], sy[i], fg);
        i++;
    }
}

void shoot_update(uint32_t fg) {
    if (shoot_on == 0) {
        if (rand(0, 250) == 0) {
            shoot_on = 1;
            shoot_x = 120;
            shoot_y = rand(3, 20);
        }
    } else {
        drawline(shoot_x, shoot_y, shoot_x + 8, shoot_y - 3, fg);
        if (shoot_x < 5 || shoot_y > 60) {
            shoot_on = 0;
        } else {
            shoot_x = shoot_x - 4;
            shoot_y = shoot_y + 1;
        }
    }
}

// ---- clock screen ----
void draw_clock(uint32_t secs, uint32_t fg, uint32_t now) {
    uint32_t h = secs / 3600;
    draw_hm(disp_hour(h), (secs / 60) % 60, 8, 6, 1, fg, frame % 30 < 20);

    if (snoozing) {
        uint32_t rem = (snooze_end - now) / 1000;
        uint32_t ts = (secs + rem) % 86400;
        drawstring("ZZZ", 2, 45, fg);
        draw_hm(disp_hour(ts / 3600), (ts / 60) % 60, 24, 45, 0, fg, 1);
    } else {
        // seconds: 6x11 digits with 4 px, 1 px thick segments, bottom-right corner
        uint32_t s = secs % 60;
        seg_digit(s / 10, 112, 51, 6, 11, 1, fg);
        seg_digit(s % 10, 120, 51, 6, 11, 1, fg);
    }

    if (mode == M_RINGING) drawstring("A:SNZ B:OFF", 2, 56, fg);
}

// ---- settings screen ----
void row_label(uint32_t idx, uint32_t x, uint32_t y, uint32_t c) {
    if (idx == 0) drawstring("CLOCK HR", x, y, c);
    else if (idx == 1) drawstring("CLOCK MIN", x, y, c);
    else if (idx == 2) drawstring("ALARM HR", x, y, c);
    else if (idx == 3) drawstring("ALARM MIN", x, y, c);
    else if (idx == 4) drawstring("ALARM", x, y, c);
    else if (idx == 5) drawstring("REPEAT", x, y, c);
    else if (idx == 6) drawstring("24H", x, y, c);
    else if (idx == 7) drawstring("TWINKLE", x, y, c);
    else if (idx == 8) drawstring("SHOOTING", x, y, c);
    else if (idx == 9) drawstring("RISING", x, y, c);
    else if (idx == 10) drawstring("PULSE", x, y, c);
    else drawstring("SNOOZE MIN", x, y, c);
}

void row_value(uint32_t idx, uint32_t x, uint32_t y, uint32_t c) {
    uint32_t s = cur_secs();
    if (idx == 0) draw_two(s / 3600, x, y, c);
    else if (idx == 1) draw_two((s / 60) % 60, x, y, c);
    else if (idx == 2) draw_two(alarm_h, x, y, c);
    else if (idx == 3) draw_two(alarm_m, x, y, c);
    else if (idx == 11) draw_two(SNOOZE_VALS[snooze_idx], x, y, c);
    else {
        uint32_t on = (opt >> (idx - 4)) & 1;
        if (on) drawstring("ON", x, y, c);
        else drawstring("OFF", x, y, c);
    }
}

void draw_settings(uint32_t fg, uint32_t bg) {
    uint32_t top = 0;
    if (sel > 6) top = sel - 6;
    uint32_t r = 0;
    while (r < 7) {
        uint32_t idx = top + r;
        if (idx < NROWS) {
            uint32_t y = r * 9;
            uint32_t c = fg;
            if (idx == sel) {
                fillrect(0, y, 128, 9, fg);
                c = bg;
            }
            row_label(idx, 2, y + 1, c);
            row_value(idx, 92, y + 1, c);
        }
        r++;
    }
}

void adjust(uint32_t dir) {
    uint32_t s = cur_secs();
    uint32_t h = s / 3600;
    uint32_t m = (s / 60) % 60;
    uint32_t sc = s % 60;
    if (sel == 0) {
        h = dir ? (h + 1) % 24 : (h + 23) % 24;
        set_clock(h * 3600 + m * 60 + sc);
    } else if (sel == 1) {
        m = dir ? (m + 1) % 60 : (m + 59) % 60;
        set_clock(h * 3600 + m * 60 + sc);
    } else if (sel == 2) {
        alarm_h = dir ? (alarm_h + 1) % 24 : (alarm_h + 23) % 24;
    } else if (sel == 3) {
        alarm_m = dir ? (alarm_m + 1) % 60 : (alarm_m + 59) % 60;
    } else if (sel == 11) {
        snooze_idx = (snooze_idx + 1) % 4;
    }
}

void toggle(uint32_t bit) {
    opt = opt ^ (1 << bit);
}

// ---- pomodoro ----
uint32_t p_len(uint32_t phase) {
    if (phase == 0) return p_work * 60000;
    if (phase == 1) return p_short * 60000;
    return p_long * 60000;
}

uint32_t p_rem(uint32_t now) {
    if (p_run) {
        if (now >= p_end) return 0;
        return p_end - now;
    }
    if (p_fresh) return p_len(p_phase);
    return p_left;
}

void p_start(uint32_t now) {
    p_end = now + p_rem(now);
    p_run = 1;
    p_fresh = 0;
}

void p_pause(uint32_t now) {
    p_left = p_rem(now);
    p_run = 0;
}

void p_next(uint32_t now) {
    if (p_phase == 0) {
        p_round = p_round + 1;
        if (p_round >= p_rounds) p_phase = 2;
        else p_phase = 1;
    } else {
        if (p_phase == 2) p_round = 0;
        p_phase = 0;
    }
    p_run = 0;
    p_fresh = 1;
    if (p_auto) p_start(now);
}

uint32_t p_step(uint32_t v, uint32_t dir, uint32_t lo, uint32_t hi) {
    if (dir) {
        if (v >= hi) return lo;
        return v + 1;
    }
    if (v <= lo) return hi;
    return v - 1;
}

void p_adjust(uint32_t dir) {
    if (p_psel == 0) p_work = p_step(p_work, dir, 1, 99);
    else if (p_psel == 1) p_short = p_step(p_short, dir, 1, 30);
    else if (p_psel == 2) p_long = p_step(p_long, dir, 1, 60);
    else if (p_psel == 3) p_rounds = p_step(p_rounds, dir, 2, 8);
    else p_auto = p_auto ^ 1;
}

// big MM:SS, same geometry as the big clock digits
void draw_timer(uint32_t m, uint32_t s, uint32_t y, uint32_t c, uint32_t blink) {
    seg_digit(m / 10, 8, y, 20, 34, 4, c);
    seg_digit(m % 10, 34, y, 20, 34, 4, c);
    if (blink) {
        fillrect(63, y + 11, 4, 4, c);
        fillrect(63, y + 22, 4, 4, c);
    }
    seg_digit(s / 10, 72, y, 20, 34, 4, c);
    seg_digit(s % 10, 98, y, 20, 34, 4, c);
}

void draw_pomo(uint32_t secs, uint32_t now, uint32_t fg, uint32_t bg) {
    // small real-time clock, top right
    draw_hm(disp_hour(secs / 3600), (secs / 60) % 60, 92, 1, 0, fg, frame % 30 < 20);

    if (p_phase == 0) drawstring("WORK", 2, 1, fg);
    else if (p_phase == 1) drawstring("BREAK", 2, 1, fg);
    else drawstring("LONG BREAK", 2, 1, fg);

    // one box per round, filled when done
    uint32_t i = 0;
    while (i < p_rounds) {
        uint32_t x = 2 + i * 7;
        fillrect(x, 9, 5, 4, fg);
        if (i >= p_round) fillrect(x + 1, 10, 3, 2, bg);
        i++;
    }

    uint32_t total = p_len(p_phase);
    uint32_t r = p_rem(now);
    if (r > total) r = total;
    uint32_t t = (r + 999) / 1000;
    uint32_t blink = 1;
    if (p_run) blink = frame % 30 < 20;
    draw_timer(t / 60, t % 60, 15, fg, blink);

    // progress bar
    uint32_t w = (total - r) * 120 / total;
    fillrect(3, 51, 122, 5, fg);
    fillrect(4, 52, 120, 3, bg);
    if (w) fillrect(4, 52, w, 3, fg);

    if (p_run) drawstring("ST:PAUSE A:SKIP", 2, 57, fg);
    else drawstring("ST:RUN A:SKIP", 2, 57, fg);
}

void p_label(uint32_t idx, uint32_t x, uint32_t y, uint32_t c) {
    if (idx == 0) drawstring("WORK MIN", x, y, c);
    else if (idx == 1) drawstring("SHORT MIN", x, y, c);
    else if (idx == 2) drawstring("LONG MIN", x, y, c);
    else if (idx == 3) drawstring("ROUNDS", x, y, c);
    else drawstring("AUTO NEXT", x, y, c);
}

void draw_pset(uint32_t fg, uint32_t bg) {
    uint32_t r = 0;
    while (r < P_ROWS) {
        uint32_t y = r * 9;
        uint32_t c = fg;
        if (r == p_psel) {
            fillrect(0, y, 128, 9, fg);
            c = bg;
        }
        p_label(r, 2, y + 1, c);
        if (r == 0) draw_two(p_work, 92, y + 1, c);
        else if (r == 1) draw_two(p_short, 92, y + 1, c);
        else if (r == 2) draw_two(p_long, 92, y + 1, c);
        else if (r == 3) draw_two(p_rounds, 92, y + 1, c);
        else if (p_auto) drawstring("ON", 92, y + 1, c);
        else drawstring("OFF", 92, y + 1, c);
        r++;
    }
}

// ---- save file ----
void save_cfg() {
    uint32_t s = cur_secs();
    cfg[0] = alarm_h;
    cfg[1] = alarm_m;
    cfg[2] = opt;
    cfg[3] = snooze_idx;
    cfg[4] = (s >> 24) & 255;
    cfg[5] = (s >> 16) & 255;
    cfg[6] = (s >> 8) & 255;
    cfg[7] = s & 255;
    cfg[8] = p_work;
    cfg[9] = p_short;
    cfg[10] = p_long;
    cfg[11] = p_rounds;
    cfg[12] = p_auto;
    save(cfg, CFG_LEN);
}

void load_cfg() {
    uint32_t ok = load(cfg, CFG_LEN);
    if (!ok) ok = load(cfg, 8);   // older 8-byte save file
    if (ok) {
        alarm_h = cfg[0];
        alarm_m = cfg[1];
        opt = cfg[2];
        snooze_idx = cfg[3];
        uint32_t s = ((uint32_t)cfg[4] << 24) | ((uint32_t)cfg[5] << 16) | ((uint32_t)cfg[6] << 8) | cfg[7];
        set_clock(s % 86400);   // time as of the last save
        if (cfg[8] >= 1 && cfg[8] <= 99) p_work = cfg[8];
        if (cfg[9] >= 1 && cfg[9] <= 30) p_short = cfg[9];
        if (cfg[10] >= 1 && cfg[10] <= 60) p_long = cfg[10];
        if (cfg[11] >= 2 && cfg[11] <= 8) p_rounds = cfg[11];
        if (cfg[8] != 0) p_auto = cfg[12] & 1;
    }
}

// ---- main ----
uint32_t main() {
    flag(0, 6);   // mono 128x64
    flag(1, 1);   // keyboard
    flag(2, 1);   // audio beep

    init_stars();
    load_cfg();

    // WiFi time sync, only if the host has networking
    if (isflagsupported(15, 1)) {
        start_sync();
    }

    while (1) {
        uint32_t now = gettime();
        uint32_t keys = getkey();
        uint32_t pressed = keys & ~prevkeys;
        prevkeys = keys;

        poll_sync(now);

        uint32_t secs = cur_secs();
        uint32_t nowmin = secs / 60;
        uint32_t almin = alarm_h * 60 + alarm_m;
        uint32_t night = 0;
        if (secs / 3600 < 6) night = 1;
        if (nowmin != almin) fired = 0;

        // pomodoro keeps running in the background, whatever screen is shown
        if (p_run && now >= p_end) {
            p_bfreq = 660;
            if (p_phase == 0) p_bfreq = 880;   // work done: higher beep
            p_beeps = 3;
            p_beep_t = now - 300;
            p_next(p_end);
        }
        if (p_beeps && mode != M_RINGING && now - p_beep_t >= 300) {
            beep(p_bfreq, 150);
            p_beep_t = now;
            p_beeps = p_beeps - 1;
        }

        if (mode == M_SETTINGS) {
            if (pressed & (KEY_B | KEY_START)) {
                mode = M_CLOCK;
                save_cfg();
            }
            if (pressed & KEY_UP) sel = (sel + NROWS - 1) % NROWS;
            if (pressed & KEY_DOWN) sel = (sel + 1) % NROWS;
            if (sel >= 4 && sel <= 10) {
                if (pressed & (KEY_LEFT | KEY_RIGHT | KEY_A)) toggle(sel - 4);
            } else {
                if (pressed & KEY_LEFT) adjust(0);
                if (pressed & KEY_RIGHT) adjust(1);
            }
        } else if (mode == M_PSET) {
            if (pressed & (KEY_B | KEY_START)) {
                mode = M_POMO;
                save_cfg();
            }
            if (pressed & KEY_UP) p_psel = (p_psel + P_ROWS - 1) % P_ROWS;
            if (pressed & KEY_DOWN) p_psel = (p_psel + 1) % P_ROWS;
            if (pressed & KEY_LEFT) p_adjust(0);
            if (pressed & KEY_RIGHT) p_adjust(1);
            if (p_psel == 4 && (pressed & KEY_A)) p_adjust(1);
        } else if (mode == M_CLOCK || mode == M_POMO) {
            if (pressed & KEY_SELECT) {
                if (mode == M_CLOCK) mode = M_POMO;
                else mode = M_CLOCK;
                view = mode;
            } else if (mode == M_CLOCK) {
                if (pressed & KEY_START) {
                    mode = M_SETTINGS;
                    sel = 0;
                }
            } else {
                if (pressed & KEY_START) {
                    if (p_run) p_pause(now);
                    else p_start(now);
                }
                if (pressed & KEY_A) p_next(now);
                if (pressed & KEY_B) {
                    p_run = 0;
                    p_fresh = 1;
                }
                if (pressed & KEY_UP) {
                    mode = M_PSET;
                    p_psel = 0;
                }
            }
            if ((opt & 1) && fired == 0 && nowmin == almin) {
                fired = 1;
                mode = M_RINGING;
                ring_start = now;
                beep_due = 1;
            }
            if (snoozing && now >= snooze_end) {
                snoozing = 0;
                mode = M_RINGING;
                ring_start = now;
                beep_due = 1;
            }
        } else {
            // ringing
            uint32_t el = (now - ring_start) / 1000;
            uint32_t r = el;
            if (r > 26) r = 26;
            uint32_t period = 900;
            uint32_t freq = 880;
            if (opt & 32) {
                period = 900 - 25 * r;
                freq = 500 + 35 * r;
            }
            if (beep_due || now - last_beep >= period) {
                beep(freq, 150);
                last_beep = now;
                beep_due = 0;
            }
            if (pressed & KEY_A) {
                snoozing = 1;
                snooze_end = now + SNOOZE_VALS[snooze_idx] * 60000;
                mode = view;
            } else if (pressed & KEY_B) {
                snoozing = 0;
                if ((opt & 2) == 0) opt = opt & 254;   // one-shot alarm turns off
                mode = view;
            } else if (el >= 60) {
                snoozing = 1;                           // auto-snooze after 1 min
                snooze_end = now + SNOOZE_VALS[snooze_idx] * 60000;
                mode = view;
            }
        }

        // ---- draw ----
        uint32_t inv = 0;
        if (mode == M_RINGING && (opt & 64) && ((frame / 8) & 1)) inv = 1;
        uint32_t fg = 1;
        uint32_t bg = 0;
        if (inv) {
            fg = 0;
            bg = 1;
        }
        fillscreen(bg);

        if (mode != M_POMO && mode != M_PSET) {
            move_stars();
            if (opt & 16) shoot_update(fg);
            draw_stars(night, opt & 8, fg);
        }

        if (mode == M_SETTINGS) {
            draw_settings(fg, bg);
        } else if (mode == M_PSET) {
            draw_pset(fg, bg);
        } else if (mode == M_POMO) {
            draw_pomo(secs, now, fg, bg);
        } else {
            draw_clock(secs, fg, now);
        }

        refreshscreen();
        frame = frame + 1;
        sleep(33);
    }
    return 0;
}

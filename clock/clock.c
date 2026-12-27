// clock.c - unilang 128x64 monochrome alarm clock, pomodoro and stopwatch
//
// SELECT: clock -> pomodoro -> stopwatch
// Clock:      START opens the settings menu
// Menus:      UP/DOWN row, A open/toggle, LEFT/RIGHT change, B back, START save and exit
// Alarms:     A edits (or adds), LEFT/RIGHT turns an alarm on/off
// Ringing:    A = snooze, B = stop
// Pomodoro:   START run/pause, A skip, B reset phase, UP settings
// Stopwatch:  START run/pause, A lap, B reset
//
// Network: if isflagsupported(15, 1), UTC time and date are fetched over NTP
// at boot and from SETTINGS > TIMEZONE AND SYNC.

#define M_CLOCK 0
#define M_SET 1
#define M_RINGING 2
#define M_POMO 3
#define M_PSET 4
#define M_SW 5

// settings pages
#define PG_MENU 0
#define PG_TIME 1
#define PG_SYNC 2
#define PG_DISPLAY 3
#define PG_ALARMS 4
#define PG_EDIT 5

// opt bits
#define O_24H 1
#define O_TWINKLE 2
#define O_SHOOT 4
#define O_RISING 8
#define O_PULSE 16

#define NALARMS 16
#define REP_ONCE 0
#define REP_DAILY 1
#define REP_DAYS 2

#define NSTARS 24
#define P_ROWS 5
#define CFG_LEN 82
#define CFG_MAGIC 0xC2

// 7-seg bits: a=1 b=2 c=4 d=8 e=16 f=32 g=64
const uint8_t SEG[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
const uint8_t SNOOZE_VALS[4] = {5, 9, 10, 15};
const char DAY_NAMES[] = "MONTUEWEDTHUFRISATSUN";
const char MONTH_NAMES[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
const char DAY_LETTERS[] = "MTWTFSS";

// ---- state ----
uint32_t mode = M_CLOCK;
uint32_t view = M_CLOCK; // screen to return to after the alarm rings
uint32_t prevkeys = 0;
uint32_t frame = 0;

uint32_t base_secs = 43200; // time of day at base_ms
uint32_t base_day = 20454;  // days since 1970-01-01 (20454 = 2026-01-01)
uint32_t base_ms = 0;
uint32_t now_secs = 43200;
uint32_t now_day = 20454;
uint32_t d_year = 2026;
uint32_t d_month = 1;
uint32_t d_mday = 1;

uint32_t opt = 30;
uint32_t snooze_idx = 1;
int8_t timezone_halfhours = 0; // -24 (-12:00) to +28 (+14:00)

uint8_t al_h[NALARMS];
uint8_t al_m[NALARMS];
uint8_t al_on[NALARMS];
uint8_t al_rep[NALARMS];
uint8_t al_days[NALARMS]; // bit 0 = Monday
uint32_t al_n = 0;

uint32_t page = PG_MENU;
uint32_t row = 0;
uint32_t menu_row = 0;
uint32_t edit_i = 0;
uint32_t day_cur = 0;

uint32_t last_min = 0;
uint32_t snoozing = 0;
uint32_t snooze_end = 0;
uint32_t ring_start = 0;
uint32_t last_beep = 0;
uint32_t beep_due = 0;

uint32_t sx[NSTARS];
uint32_t sy[NSTARS];
uint32_t sl[NSTARS];

uint32_t shoot_on = 0;
uint32_t shoot_x = 0;
uint32_t shoot_y = 0;

uint8_t cfg[CFG_LEN];

// ---- pomodoro ----
uint32_t p_work = 25;
uint32_t p_short = 5;
uint32_t p_long = 15;
uint32_t p_rounds = 4;
uint32_t p_auto = 1;
uint32_t p_phase = 0; // 0 work, 1 short break, 2 long break
uint32_t p_round = 0;
uint32_t p_run = 0;
uint32_t p_fresh = 1;
uint32_t p_end = 0;
uint32_t p_left = 0;
uint32_t p_psel = 0;
uint32_t p_beeps = 0;
uint32_t p_beep_t = 0;
uint32_t p_bfreq = 880;
uint32_t p_done = 0; // finished work sessions, saved

// ---- stopwatch ----
uint32_t sw_run = 0;
uint32_t sw_acc = 0;
uint32_t sw_t0 = 0;
uint32_t sw_lap = 0;

// ---- NTP ----
char ntp_host[] = "pool.ntp.org";
uint8_t ntp_packet[48];
uint32_t sync_handle = 0;
uint32_t sync_state = 0; // 0 idle, 1 waiting, 2 ok, 3 failed
uint32_t sync_t0 = 0;

// ---- date and time ----
uint32_t year_len(uint32_t y)
{
    if (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))
        return 366;
    return 365;
}

uint32_t month_len(uint32_t m, uint32_t y)
{
    if (m == 2)
        return year_len(y) - 337;
    if (m == 4 || m == 6 || m == 9 || m == 11)
        return 30;
    return 31;
}

// recompute now_secs, now_day and the calendar date
void update_time()
{
    uint32_t el = (gettime() - base_ms) / 1000;
    uint32_t t = base_secs + el;
    now_secs = t % 86400;
    uint32_t day = base_day + t / 86400;
    now_day = day;
    uint32_t y = 1970;
    while (day >= year_len(y))
    {
        day -= year_len(y);
        y++;
    }
    uint32_t m = 1;
    while (day >= month_len(m, y))
    {
        day -= month_len(m, y);
        m++;
    }
    d_year = y;
    d_month = m;
    d_mday = day + 1;
}

uint32_t date_to_days(uint32_t y, uint32_t m, uint32_t d)
{
    uint32_t days = d - 1;
    uint32_t i = 1970;
    while (i < y)
    {
        days += year_len(i);
        i++;
    }
    i = 1;
    while (i < m)
    {
        days += month_len(i, y);
        i++;
    }
    return days;
}

// set date and time without firing alarms for the minute we land on
void set_clock(uint32_t day, uint32_t secs)
{
    base_day = day;
    base_secs = secs;
    base_ms = gettime();
    update_time();
    last_min = now_day * 1440 + now_secs / 60;
}

uint32_t disp_hour(uint32_t h)
{
    if (opt & O_24H)
        return h;
    uint32_t t = h % 12;
    if (t == 0)
        return 12;
    return t;
}

// ---- NTP ----
void start_sync()
{
    if (!isflagsupported(15, 1) || sync_state == 1)
        return;
    sync_state = 3;
    sync_handle = netopen(NET_UDP, 0, 123, ntp_host, 0);
    if (sync_handle == 0xffffffff)
        return;
    memset(ntp_packet, 0, 48);
    ntp_packet[0] = 0x1b; // version 3, client mode
    if (netsend(sync_handle, ntp_packet, 48) != 48)
    {
        netclose(sync_handle);
        return;
    }
    sync_t0 = gettime();
    sync_state = 1;
}

void poll_sync(uint32_t now)
{
    if (sync_state != 1)
        return;
    if (netavail(sync_handle) >= 48)
    {
        sync_state = 3;
        uint32_t got = netrecv(sync_handle, ntp_packet, 48);
        uint32_t stratum = ntp_packet[1];
        uint64_t ntp_seconds = ((uint64_t)ntp_packet[40] << 24) |
                               ((uint64_t)ntp_packet[41] << 16) |
                               ((uint64_t)ntp_packet[42] << 8) |
                               (uint64_t)ntp_packet[43];
        if (got == 48 && (ntp_packet[0] & 7) == 4 && stratum > 0 && stratum <= 15 && ntp_seconds >= 2208988800ULL)
        {
            int64_t local = (int64_t)(ntp_seconds - 2208988800ULL) + (int32_t)timezone_halfhours * 1800;
            set_clock((uint32_t)(local / 86400), (uint32_t)(local % 86400));
            sync_state = 2;
        }
        netclose(sync_handle);
    }
    else if (now - sync_t0 > 8000)
    {
        netclose(sync_handle);
        sync_state = 3;
    }
}

// ---- drawing helpers ----
void seg_digit(uint32_t d, uint32_t x, uint32_t y, uint32_t W, uint32_t H, uint32_t t, uint32_t c)
{
    uint32_t s = SEG[d];
    uint32_t M = (H - t) / 2;
    uint32_t vt = M - t;
    uint32_t vb = H - M - 2 * t;
    uint32_t hw = W - 2 * t;
    if (s & 1)
        fillrect(x + t, y, hw, t, c);
    if (s & 2)
        fillrect(x + W - t, y + t, t, vt, c);
    if (s & 4)
        fillrect(x + W - t, y + M + t, t, vb, c);
    if (s & 8)
        fillrect(x + t, y + H - t, hw, t, c);
    if (s & 16)
        fillrect(x, y + M + t, t, vb, c);
    if (s & 32)
        fillrect(x, y + t, t, vt, c);
    if (s & 64)
        fillrect(x + t, y + M, hw, t, c);
}

// size: 0 small (2 px), 1 big, 2 tiny (1 px thick, 2 px long)
void draw_hm(uint32_t h, uint32_t m, uint32_t x0, uint32_t y, uint32_t size, uint32_t c, uint32_t blink)
{
    uint32_t W = 6;
    uint32_t H = 10;
    uint32_t t = 2;
    uint32_t P = 8;
    uint32_t G = 3;
    if (size == 1)
    {
        W = 20;
        H = 34;
        t = 4;
        P = 26;
        G = 9;
    }
    else if (size == 2)
    {
        W = 4;
        H = 7;
        t = 1;
        P = 5;
        G = 2;
    }
    uint32_t cx = x0 + 2 * P + (P - W) / 2;
    if ((opt & O_24H) || h >= 10)
        seg_digit(h / 10, x0, y, W, H, t, c);
    seg_digit(h % 10, x0 + P, y, W, H, t, c);
    if (blink)
    {
        fillrect(cx, y + H / 3, t, t, c);
        fillrect(cx, y + (2 * H) / 3, t, t, c);
    }
    seg_digit(m / 10, cx + G, y, W, H, t, c);
    seg_digit(m % 10, cx + G + P, y, W, H, t, c);
}

void draw_two(uint32_t n, uint32_t x, uint32_t y, uint32_t c)
{
    seg_digit(n / 10, x, y, 5, 7, 1, c);
    seg_digit(n % 10, x + 6, y, 5, 7, 1, c);
}

// 3 letters out of a packed name table
void draw_name(uint32_t table, uint32_t i, uint32_t x, uint32_t y, uint32_t c)
{
    uint32_t k = 0;
    while (k < 3)
    {
        if (table)
            drawchar(MONTH_NAMES[i * 3 + k], x + k * 4, y, c);
        else
            drawchar(DAY_NAMES[i * 3 + k], x + k * 4, y, c);
        k++;
    }
}

// ---- stars ----
void init_stars()
{
    uint32_t i = 0;
    while (i < NSTARS)
    {
        sx[i] = rand(0, 128);
        sy[i] = rand(0, 64);
        sl[i] = rand(0, 3);
        i++;
    }
}

void draw_sky(uint32_t fg)
{
    uint32_t n = NSTARS;
    if (now_secs < 21600)
        n = NSTARS / 2; // auto-dim at night
    uint32_t i = 0;
    while (i < NSTARS)
    {
        if (frame % (10 - 3 * sl[i]) == 0)
        {
            if (sx[i] == 0)
            {
                sx[i] = 127;
                sy[i] = rand(0, 64);
                sl[i] = rand(0, 3);
            }
            else
                sx[i] = sx[i] - 1;
        }
        uint32_t show = i < n;
        if (sl[i] == 0 && (frame & 1))
            show = 0;
        if ((opt & O_TWINKLE) && ((frame + i * 5) % 16) == 0)
            show = 0;
        if (show)
            setpixel(sx[i], sy[i], fg);
        i++;
    }
    if (!(opt & O_SHOOT))
        return;
    if (shoot_on == 0)
    {
        if (rand(0, 250) == 0)
        {
            shoot_on = 1;
            shoot_x = 120;
            shoot_y = rand(3, 20);
        }
    }
    else
    {
        drawline(shoot_x, shoot_y, shoot_x + 8, shoot_y - 3, fg);
        if (shoot_x < 5)
            shoot_on = 0;
        else
        {
            shoot_x = shoot_x - 4;
            shoot_y = shoot_y + 1;
        }
    }
}

// ---- clock screen ----
void draw_clock(uint32_t fg, uint32_t now)
{
    draw_hm(disp_hour(now_secs / 3600), (now_secs / 60) % 60, 8, 4, 1, fg, frame % 30 < 20);

    // date, bottom left: FRI, 13 NOV 2026
    draw_name(0, (now_day + 3) % 7, 1, 56, fg);
    drawchar(',', 13, 56, fg);
    drawchar('0' + d_mday / 10, 21, 56, fg);
    drawchar('0' + d_mday % 10, 25, 56, fg);
    draw_name(1, d_month - 1, 33, 56, fg);
    drawchar('0' + d_year / 1000, 49, 56, fg);
    drawchar('0' + (d_year / 100) % 10, 53, 56, fg);
    drawchar('0' + (d_year / 10) % 10, 57, 56, fg);
    drawchar('0' + d_year % 10, 61, 56, fg);

    // seconds, bottom right
    seg_digit((now_secs % 60) / 10, 112, 51, 6, 11, 1, fg);
    seg_digit(now_secs % 10, 120, 51, 6, 11, 1, fg);

    if (mode == M_RINGING)
        drawstring("A:SNOOZE  B:STOP", 32, 44, fg);
    else if (snoozing)
    {
        uint32_t ts = (now_secs + (snooze_end - now) / 1000) % 86400;
        drawstring("ZZZ", 2, 45, fg);
        draw_hm(disp_hour(ts / 3600), (ts / 60) % 60, 24, 43, 0, fg, 1);
    }
}

// ---- settings ----
uint32_t page_first(uint32_t p)
{
    if (p == PG_SYNC)
        return 5;
    if (p == PG_DISPLAY)
        return 7;
    return 0;
}

uint32_t page_rows()
{
    if (page == PG_MENU)
        return 4;
    if (page == PG_TIME)
        return 5;
    if (page == PG_SYNC)
        return 2;
    if (page == PG_DISPLAY || page == PG_EDIT)
        return 6;
    if (al_n < NALARMS)
        return al_n + 1; // last row adds an alarm
    return al_n;
}

void draw_timezone(uint32_t x, uint32_t y, uint32_t c)
{
    int32_t offset = timezone_halfhours;
    if (offset < 0)
    {
        drawchar('-', x, y, c);
        offset = -offset;
    }
    else
        drawchar('+', x, y, c);
    draw_two((uint32_t)offset / 2, x + 8, y, c);
    drawchar(':', x + 21, y, c);
    draw_two(((uint32_t)offset & 1) * 30, x + 26, y, c);
}

void draw_item(uint32_t id, uint32_t y, uint32_t c)
{
    if (id == 0)
    {
        drawstring("HOUR", 3, y, c);
        draw_two(now_secs / 3600, 100, y, c);
    }
    else if (id == 1)
    {
        drawstring("MINUTE", 3, y, c);
        draw_two((now_secs / 60) % 60, 100, y, c);
    }
    else if (id == 2)
    {
        drawstring("DAY", 3, y, c);
        draw_two(d_mday, 100, y, c);
    }
    else if (id == 3)
    {
        drawstring("MONTH", 3, y, c);
        draw_name(1, d_month - 1, 100, y, c);
    }
    else if (id == 4)
    {
        drawstring("YEAR", 3, y, c);
        draw_two(d_year / 100, 88, y, c);
        draw_two(d_year % 100, 100, y, c);
    }
    else if (id == 5)
    {
        drawstring("UTC OFFSET", 3, y, c);
        draw_timezone(86, y, c);
    }
    else if (id == 6)
    {
        drawstring("SYNC NOW", 3, y, c);
        if (!isflagsupported(15, 1))
            drawstring("NO NET", 96, y, c);
        else if (sync_state == 1)
            drawstring("WAIT", 96, y, c);
        else if (sync_state == 2)
            drawstring("OK", 96, y, c);
        else if (sync_state == 3)
            drawstring("FAIL", 96, y, c);
        else
            drawstring("A", 96, y, c);
    }
    else if (id == 12)
    {
        drawstring("SNOOZE MIN", 3, y, c);
        draw_two(SNOOZE_VALS[snooze_idx], 100, y, c);
    }
    else
    {
        uint32_t bit = O_24H;
        if (id == 7)
            drawstring("24H", 3, y, c);
        else if (id == 8)
        {
            drawstring("TWINKLE", 3, y, c);
            bit = O_TWINKLE;
        }
        else if (id == 9)
        {
            drawstring("SHOOTING STAR", 3, y, c);
            bit = O_SHOOT;
        }
        else if (id == 10)
        {
            drawstring("ALARM FLASH", 3, y, c);
            bit = O_PULSE;
        }
        else
        {
            drawstring("RISING BEEP", 3, y, c);
            bit = O_RISING;
        }
        if (opt & bit)
            drawstring("ON", 100, y, c);
        else
            drawstring("OFF", 100, y, c);
    }
}

void draw_alarm_row(uint32_t i, uint32_t y, uint32_t c)
{
    if (i >= al_n)
    {
        drawstring("+ ADD ALARM", 3, y, c);
        return;
    }
    draw_two(al_h[i], 3, y, c);
    drawchar(':', 15, y, c);
    draw_two(al_m[i], 19, y, c);
    if (al_rep[i] == REP_ONCE)
        drawstring("ONCE", 40, y, c);
    else if (al_rep[i] == REP_DAILY)
        drawstring("DAILY", 40, y, c);
    else
    {
        uint32_t d = 0;
        while (d < 7)
        {
            if (al_days[i] & (1 << d))
                drawchar(DAY_LETTERS[d], 40 + d * 6, y, c);
            else
                drawchar('-', 40 + d * 6, y, c);
            d++;
        }
    }
    if (al_on[i])
        drawstring("ON", 108, y, c);
    else
        drawstring("OFF", 108, y, c);
}

void draw_edit_row(uint32_t r, uint32_t y, uint32_t c)
{
    uint32_t i = edit_i;
    if (r == 0)
    {
        drawstring("HOUR", 3, y, c);
        draw_two(al_h[i], 100, y, c);
    }
    else if (r == 1)
    {
        drawstring("MINUTE", 3, y, c);
        draw_two(al_m[i], 100, y, c);
    }
    else if (r == 2)
    {
        drawstring("REPEAT", 3, y, c);
        if (al_rep[i] == REP_ONCE)
            drawstring("ONCE", 100, y, c);
        else if (al_rep[i] == REP_DAILY)
            drawstring("DAILY", 100, y, c);
        else
            drawstring("DAYS", 100, y, c);
    }
    else if (r == 3)
    {
        drawstring("DAYS", 3, y, c);
        uint32_t d = 0;
        while (d < 7)
        {
            uint32_t x = 56 + d * 10;
            uint32_t dc = c;
            if (al_days[i] & (1 << d))
            {
                fillrect(x - 2, y - 1, 8, 8, c);
                dc = c ^ 1;
            }
            drawchar(DAY_LETTERS[d], x, y, dc);
            if (row == 3 && d == day_cur)
                fillrect(x - 2, y + 7, 8, 1, c);
            d++;
        }
    }
    else if (r == 4)
    {
        drawstring("ENABLED", 3, y, c);
        if (al_on[i])
            drawstring("ON", 100, y, c);
        else
            drawstring("OFF", 100, y, c);
    }
    else
        drawstring("DELETE", 3, y, c);
}

void draw_settings(uint32_t fg, uint32_t bg)
{
    fillrect(0, 0, 128, 9, fg);
    if (page == PG_MENU)
        drawstring("SETTINGS", 3, 1, bg);
    else if (page == PG_TIME)
        drawstring("TIME AND DATE", 3, 1, bg);
    else if (page == PG_SYNC)
        drawstring("TIMEZONE AND SYNC", 3, 1, bg);
    else if (page == PG_DISPLAY)
        drawstring("DISPLAY AND SOUND", 3, 1, bg);
    else if (page == PG_ALARMS)
    {
        drawstring("ALARMS", 3, 1, bg);
        draw_two(al_n, 100, 1, bg);
        drawstring("/16", 112, 1, bg);
    }
    else
        drawstring("EDIT ALARM", 3, 1, bg);

    uint32_t rows = page_rows();
    uint32_t top = 0;
    if (row > 5)
        top = row - 5;
    uint32_t r = 0;
    while (r < 6 && top + r < rows)
    {
        uint32_t idx = top + r;
        uint32_t y = 10 + r * 9;
        uint32_t c = fg;
        if (idx == row)
        {
            fillrect(0, y, 128, 9, fg);
            c = bg;
        }
        if (page == PG_MENU)
        {
            if (idx == 0)
                drawstring("ALARMS", 3, y + 1, c);
            else if (idx == 1)
                drawstring("TIME AND DATE", 3, y + 1, c);
            else if (idx == 2)
                drawstring("TIMEZONE AND SYNC", 3, y + 1, c);
            else
                drawstring("DISPLAY AND SOUND", 3, y + 1, c);
            drawchar('>', 120, y + 1, c);
        }
        else if (page == PG_ALARMS)
            draw_alarm_row(idx, y + 1, c);
        else if (page == PG_EDIT)
            draw_edit_row(idx, y + 1, c);
        else
            draw_item(page_first(page) + idx, y + 1, c);
        r++;
    }
}

uint32_t p_step(uint32_t v, uint32_t dir, uint32_t lo, uint32_t hi)
{
    if (dir)
    {
        if (v >= hi)
            return lo;
        return v + 1;
    }
    if (v <= lo)
        return hi;
    return v - 1;
}

void adjust_item(uint32_t id, uint32_t dir)
{
    uint32_t h = now_secs / 3600;
    uint32_t m = (now_secs / 60) % 60;
    uint32_t sc = now_secs % 60;
    uint32_t y = d_year;
    uint32_t mo = d_month;
    uint32_t d = d_mday;
    if (id <= 4)
    {
        if (id == 0)
            h = p_step(h, dir, 0, 23);
        else if (id == 1)
            m = p_step(m, dir, 0, 59);
        else if (id == 2)
            d = p_step(d, dir, 1, month_len(mo, y));
        else if (id == 3)
            mo = p_step(mo, dir, 1, 12);
        else
            y = p_step(y, dir, 2024, 2099);
        if (d > month_len(mo, y))
            d = month_len(mo, y);
        set_clock(date_to_days(y, mo, d), h * 3600 + m * 60 + sc);
    }
    else if (id == 5)
    {
        int32_t old_tz = timezone_halfhours;
        if (dir)
        {
            if (timezone_halfhours >= 28)
                timezone_halfhours = -24;
            else
                timezone_halfhours++;
        }
        else
        {
            if (timezone_halfhours <= -24)
                timezone_halfhours = 28;
            else
                timezone_halfhours--;
        }
        // +2 days keeps the value positive, then take 2 days back off the date
        uint32_t t = (uint32_t)(172800 + (int32_t)now_secs + (timezone_halfhours - old_tz) * 1800);
        set_clock(now_day + t / 86400 - 2, t % 86400);
    }
    else if (id == 7)
        opt = opt ^ O_24H;
    else if (id == 8)
        opt = opt ^ O_TWINKLE;
    else if (id == 9)
        opt = opt ^ O_SHOOT;
    else if (id == 10)
        opt = opt ^ O_PULSE;
    else if (id == 11)
        opt = opt ^ O_RISING;
    else if (id == 12)
        snooze_idx = p_step(snooze_idx, dir, 0, 3);
}

void delete_alarm(uint32_t i)
{
    while (i + 1 < al_n)
    {
        al_h[i] = al_h[i + 1];
        al_m[i] = al_m[i + 1];
        al_on[i] = al_on[i + 1];
        al_rep[i] = al_rep[i + 1];
        al_days[i] = al_days[i + 1];
        i++;
    }
    al_n--;
}

// ---- save file ----
void save_cfg()
{
    cfg[0] = CFG_MAGIC;
    cfg[1] = opt;
    cfg[2] = snooze_idx;
    cfg[3] = (uint8_t)timezone_halfhours;
    cfg[4] = (now_secs >> 24) & 255;
    cfg[5] = (now_secs >> 16) & 255;
    cfg[6] = (now_secs >> 8) & 255;
    cfg[7] = now_secs & 255;
    cfg[8] = (now_day >> 8) & 255;
    cfg[9] = now_day & 255;
    cfg[10] = p_work;
    cfg[11] = p_short;
    cfg[12] = p_long;
    cfg[13] = p_rounds;
    cfg[14] = p_auto;
    cfg[15] = (p_done >> 8) & 255;
    cfg[16] = p_done & 255;
    cfg[17] = al_n;
    uint32_t i = 0;
    while (i < NALARMS)
    {
        cfg[18 + i * 4] = al_h[i];
        cfg[19 + i * 4] = al_m[i];
        cfg[20 + i * 4] = al_on[i] | (al_rep[i] << 1);
        cfg[21 + i * 4] = al_days[i];
        i++;
    }
    save(cfg, CFG_LEN);
}

void load_cfg()
{
    if (load(cfg, CFG_LEN) && cfg[0] == CFG_MAGIC)
    {
        opt = cfg[1];
        snooze_idx = cfg[2] & 3;
        timezone_halfhours = (int8_t)cfg[3];
        uint32_t s = ((uint32_t)cfg[4] << 24) | ((uint32_t)cfg[5] << 16) | ((uint32_t)cfg[6] << 8) | cfg[7];
        set_clock(((uint32_t)cfg[8] << 8) | cfg[9], s % 86400);
        p_work = cfg[10];
        p_short = cfg[11];
        p_long = cfg[12];
        p_rounds = cfg[13];
        p_auto = cfg[14] & 1;
        p_done = ((uint32_t)cfg[15] << 8) | cfg[16];
        al_n = min(cfg[17], NALARMS);
        uint32_t i = 0;
        while (i < NALARMS)
        {
            al_h[i] = cfg[18 + i * 4];
            al_m[i] = cfg[19 + i * 4];
            al_on[i] = cfg[20 + i * 4] & 1;
            al_rep[i] = cfg[20 + i * 4] >> 1;
            al_days[i] = cfg[21 + i * 4];
            i++;
        }
        return;
    }
    // older save formats: keep the alarm, options and time
    uint32_t has_tz = load(cfg, 14);
    uint32_t ok = has_tz;
    if (!ok)
        ok = load(cfg, 13);
    if (!ok)
        ok = load(cfg, 8);
    if (!ok)
        return;
    al_n = 1;
    al_h[0] = cfg[0];
    al_m[0] = cfg[1];
    al_on[0] = cfg[2] & 1;
    al_rep[0] = (cfg[2] >> 1) & 1;
    al_days[0] = 31;
    opt = cfg[2] >> 2;
    snooze_idx = cfg[3] & 3;
    if (has_tz)
        timezone_halfhours = (int8_t)cfg[13];
    uint32_t s = ((uint32_t)cfg[4] << 24) | ((uint32_t)cfg[5] << 16) | ((uint32_t)cfg[6] << 8) | cfg[7];
    set_clock(base_day, s % 86400);
}

// ---- pomodoro ----
uint32_t p_len(uint32_t phase)
{
    if (phase == 0)
        return p_work * 60000;
    if (phase == 1)
        return p_short * 60000;
    return p_long * 60000;
}

uint32_t p_rem(uint32_t now)
{
    if (p_run)
    {
        if (now >= p_end)
            return 0;
        return p_end - now;
    }
    if (p_fresh)
        return p_len(p_phase);
    return p_left;
}

void p_next(uint32_t now)
{
    if (p_phase == 0)
    {
        p_round = p_round + 1;
        if (p_round >= p_rounds)
            p_phase = 2;
        else
            p_phase = 1;
    }
    else
    {
        if (p_phase == 2)
            p_round = 0;
        p_phase = 0;
    }
    p_run = 0;
    p_fresh = 1;
    if (p_auto)
    {
        p_end = now + p_len(p_phase);
        p_run = 1;
        p_fresh = 0;
    }
}

// big MM:SS
void draw_timer(uint32_t m, uint32_t s, uint32_t y, uint32_t c, uint32_t blink)
{
    seg_digit(m / 10, 8, y, 20, 34, 4, c);
    seg_digit(m % 10, 34, y, 20, 34, 4, c);
    if (blink)
    {
        fillrect(63, y + 11, 4, 4, c);
        fillrect(63, y + 22, 4, 4, c);
    }
    seg_digit(s / 10, 72, y, 20, 34, 4, c);
    seg_digit(s % 10, 98, y, 20, 34, 4, c);
}

void draw_pomo(uint32_t now, uint32_t fg, uint32_t bg)
{
    draw_hm(disp_hour(now_secs / 3600), (now_secs / 60) % 60, 105, 1, 2, fg, frame % 30 < 20);

    if (p_phase == 0)
        drawstring("WORK", 2, 1, fg);
    else if (p_phase == 1)
        drawstring("BREAK", 2, 1, fg);
    else
        drawstring("LONG BREAK", 2, 1, fg);

    uint32_t i = 0;
    while (i < p_rounds)
    {
        uint32_t x = 2 + i * 7;
        fillrect(x, 9, 5, 4, fg);
        if (i >= p_round)
            fillrect(x + 1, 10, 3, 2, bg);
        i++;
    }
    drawstring("DONE", 84, 9, fg);
    drawnum(p_done, 104, 9, fg);

    uint32_t total = p_len(p_phase);
    uint32_t r = p_rem(now);
    if (r > total)
        r = total;
    uint32_t t = (r + 999) / 1000;
    uint32_t blink = 1;
    if (p_run)
        blink = frame % 30 < 20;
    draw_timer(t / 60, t % 60, 15, fg, blink);

    uint32_t w = (total - r) / (total / 120);
    fillrect(3, 51, 122, 5, fg);
    fillrect(4, 52, 120, 3, bg);
    if (w)
        fillrect(4, 52, min(w, 120), 3, fg);

    if (p_run)
        drawstring("ST:PAUSE A:SKIP", 2, 57, fg);
    else
        drawstring("ST:RUN A:SKIP", 2, 57, fg);
}

void draw_pset(uint32_t fg, uint32_t bg)
{
    fillrect(0, 0, 128, 9, fg);
    drawstring("POMODORO", 3, 1, bg);
    uint32_t r = 0;
    while (r < P_ROWS)
    {
        uint32_t y = 10 + r * 9;
        uint32_t c = fg;
        if (r == p_psel)
        {
            fillrect(0, y, 128, 9, fg);
            c = bg;
        }
        uint32_t v = p_work;
        if (r == 0)
            drawstring("WORK MIN", 3, y + 1, c);
        else if (r == 1)
        {
            drawstring("SHORT MIN", 3, y + 1, c);
            v = p_short;
        }
        else if (r == 2)
        {
            drawstring("LONG MIN", 3, y + 1, c);
            v = p_long;
        }
        else if (r == 3)
        {
            drawstring("ROUNDS", 3, y + 1, c);
            v = p_rounds;
        }
        else
            drawstring("AUTO NEXT", 3, y + 1, c);
        if (r < 4)
            draw_two(v, 100, y + 1, c);
        else if (p_auto)
            drawstring("ON", 100, y + 1, c);
        else
            drawstring("OFF", 100, y + 1, c);
        r++;
    }
}

// ---- stopwatch ----
void draw_stopwatch(uint32_t now, uint32_t fg)
{
    uint32_t el = sw_acc;
    if (sw_run)
        el = sw_acc + (now - sw_t0);
    drawstring("STOPWATCH", 2, 1, fg);
    draw_hm(disp_hour(now_secs / 3600), (now_secs / 60) % 60, 105, 1, 2, fg, frame % 30 < 20);
    draw_timer((el / 60000) % 100, (el / 1000) % 60, 11, fg, 1);
    draw_two((el / 10) % 100, 108, 49, fg);
    if (sw_lap)
    {
        drawstring("LAP", 2, 50, fg);
        draw_two((sw_lap / 60000) % 100, 18, 49, fg);
        drawchar(':', 30, 49, fg);
        draw_two((sw_lap / 1000) % 60, 34, 49, fg);
        drawchar('.', 46, 49, fg);
        draw_two((sw_lap / 10) % 100, 50, 49, fg);
    }
    drawstring("ST:RUN A:LAP B:RESET", 2, 58, fg);
}

// ---- input ----
void settings_input(uint32_t pressed)
{
    if (pressed & KEY_START)
    {
        mode = M_CLOCK;
        save_cfg();
        return;
    }
    if (pressed & KEY_B)
    {
        if (page == PG_MENU)
            mode = M_CLOCK;
        else if (page == PG_EDIT)
        {
            page = PG_ALARMS;
            row = edit_i;
        }
        else
        {
            page = PG_MENU;
            row = menu_row;
        }
        save_cfg();
        return;
    }
    uint32_t rows = page_rows();
    if (pressed & KEY_UP)
        row = (row + rows - 1) % rows;
    if (pressed & KEY_DOWN)
        row = (row + 1) % rows;
    if (!(pressed & (KEY_LEFT | KEY_RIGHT | KEY_A)))
        return;
    uint32_t dir = (pressed & KEY_LEFT) == 0;

    if (page == PG_MENU)
    {
        if (pressed & KEY_A)
        {
            menu_row = row;
            if (row == 0)
                page = PG_ALARMS;
            else if (row == 1)
                page = PG_TIME;
            else if (row == 2)
                page = PG_SYNC;
            else
                page = PG_DISPLAY;
            row = 0;
        }
    }
    else if (page == PG_ALARMS)
    {
        if (pressed & KEY_A)
        {
            if (row >= al_n)
            {
                al_h[al_n] = 7;
                al_m[al_n] = 0;
                al_on[al_n] = 1;
                al_rep[al_n] = REP_ONCE;
                al_days[al_n] = 31;
                al_n++;
            }
            edit_i = row;
            page = PG_EDIT;
            row = 0;
        }
        else if (row < al_n)
            al_on[row] = al_on[row] ^ 1;
    }
    else if (page == PG_EDIT)
    {
        if (row == 0)
            al_h[edit_i] = p_step(al_h[edit_i], dir, 0, 23);
        else if (row == 1)
            al_m[edit_i] = p_step(al_m[edit_i], dir, 0, 59);
        else if (row == 2)
            al_rep[edit_i] = p_step(al_rep[edit_i], dir, 0, 2);
        else if (row == 3)
        {
            if (pressed & KEY_A)
            {
                al_days[edit_i] = al_days[edit_i] ^ (1 << day_cur);
                al_rep[edit_i] = REP_DAYS;
            }
            else
                day_cur = p_step(day_cur, dir, 0, 6);
        }
        else if (row == 4)
            al_on[edit_i] = al_on[edit_i] ^ 1;
        else if (pressed & KEY_A)
        {
            delete_alarm(edit_i);
            page = PG_ALARMS;
            row = 0;
        }
    }
    else
    {
        uint32_t id = page_first(page) + row;
        if (id == 6)
        {
            if (pressed & KEY_A)
                start_sync();
        }
        else
            adjust_item(id, dir);
    }
}

void ring(uint32_t now)
{
    if (mode != M_RINGING)
        view = mode;
    mode = M_RINGING;
    ring_start = now;
    beep_due = 1;
}

// runs on every screen
void check_alarms(uint32_t now)
{
    uint32_t stamp = now_day * 1440 + now_secs / 60;
    uint32_t hit = 0;
    if (stamp != last_min)
    {
        last_min = stamp;
        uint32_t wd = (now_day + 3) % 7; // 0 = Monday
        uint32_t used_once = 0;
        uint32_t i = 0;
        while (i < al_n)
        {
            if (al_on[i] && al_h[i] * 60 + al_m[i] == now_secs / 60 &&
                (al_rep[i] != REP_DAYS || (al_days[i] & (1 << wd))))
            {
                hit = 1;
                if (al_rep[i] == REP_ONCE)
                {
                    al_on[i] = 0;
                    used_once = 1;
                }
            }
            i++;
        }
        if (used_once)
            save_cfg();
    }
    if (snoozing && now >= snooze_end)
    {
        snoozing = 0;
        hit = 1;
    }
    if (hit)
        ring(now);
}

// ---- main ----
uint32_t main()
{
    flag(0, 6); // mono 128x64
    flag(1, 1); // keyboard
    flag(2, 1); // audio beep

    init_stars();
    set_clock(base_day, base_secs);
    load_cfg();
    last_min = 0; // let an alarm set for the boot minute ring
    start_sync();

    while (1)
    {
        uint32_t now = gettime();
        uint32_t keys = getkey();
        uint32_t pressed = keys & ~prevkeys;
        prevkeys = keys;

        update_time();
        poll_sync(now);

        if (p_run && now >= p_end)
        {
            p_bfreq = 660;
            if (p_phase == 0)
            {
                p_bfreq = 880;
                p_done = p_done + 1;
            }
            p_beeps = 3;
            p_beep_t = now - 300;
            p_next(p_end);
            save_cfg();
        }
        if (p_beeps && mode != M_RINGING && now - p_beep_t >= 300)
        {
            beep(p_bfreq, 150);
            p_beep_t = now;
            p_beeps = p_beeps - 1;
        }

        if (mode == M_RINGING)
        {
            uint32_t el = (now - ring_start) / 1000;
            uint32_t period = 900;
            uint32_t freq = 880;
            if (opt & O_RISING)
            {
                period = 900 - 25 * min(el, 26);
                freq = 500 + 35 * min(el, 26);
            }
            if (beep_due || now - last_beep >= period)
            {
                beep(freq, 150);
                last_beep = now;
                beep_due = 0;
            }
            if ((pressed & KEY_A) || el >= 60) // auto-snooze after 1 min
            {
                snoozing = 1;
                snooze_end = now + SNOOZE_VALS[snooze_idx] * 60000;
                mode = view;
            }
            else if (pressed & KEY_B)
            {
                snoozing = 0;
                mode = view;
            }
        }
        else if (mode == M_SET)
            settings_input(pressed);
        else if (mode == M_PSET)
        {
            if (pressed & (KEY_B | KEY_START))
            {
                mode = M_POMO;
                save_cfg();
            }
            if (pressed & KEY_UP)
                p_psel = (p_psel + P_ROWS - 1) % P_ROWS;
            if (pressed & KEY_DOWN)
                p_psel = (p_psel + 1) % P_ROWS;
            if (pressed & (KEY_LEFT | KEY_RIGHT | KEY_A))
            {
                uint32_t dir = (pressed & KEY_LEFT) == 0;
                if (p_psel == 0)
                    p_work = p_step(p_work, dir, 1, 99);
                else if (p_psel == 1)
                    p_short = p_step(p_short, dir, 1, 30);
                else if (p_psel == 2)
                    p_long = p_step(p_long, dir, 1, 60);
                else if (p_psel == 3)
                    p_rounds = p_step(p_rounds, dir, 2, 8);
                else
                    p_auto = p_auto ^ 1;
            }
        }
        else if (pressed & KEY_SELECT)
        {
            if (mode == M_CLOCK)
                mode = M_POMO;
            else if (mode == M_POMO)
                mode = M_SW;
            else
                mode = M_CLOCK;
        }
        else if (mode == M_CLOCK)
        {
            if (pressed & KEY_START)
            {
                mode = M_SET;
                page = PG_MENU;
                row = 0;
            }
        }
        else if (mode == M_POMO)
        {
            if (pressed & KEY_START)
            {
                if (p_run)
                {
                    p_left = p_rem(now);
                    p_run = 0;
                }
                else
                {
                    p_end = now + p_rem(now);
                    p_run = 1;
                    p_fresh = 0;
                }
            }
            if (pressed & KEY_A)
                p_next(now);
            if (pressed & KEY_B)
            {
                p_run = 0;
                p_fresh = 1;
            }
            if (pressed & KEY_UP)
            {
                mode = M_PSET;
                p_psel = 0;
            }
        }
        else
        {
            if (pressed & KEY_START)
            {
                if (sw_run)
                    sw_acc = sw_acc + (now - sw_t0);
                else
                    sw_t0 = now;
                sw_run = sw_run ^ 1;
            }
            if ((pressed & KEY_A) && sw_run)
                sw_lap = sw_acc + (now - sw_t0);
            if (pressed & KEY_B)
            {
                sw_run = 0;
                sw_acc = 0;
                sw_lap = 0;
            }
        }

        check_alarms(now);

        // ---- draw ----
        uint32_t fg = 1;
        if (mode == M_RINGING && (opt & O_PULSE) && ((frame / 8) & 1))
            fg = 0;
        uint32_t bg = fg ^ 1;
        fillscreen(bg);

        if (mode == M_SET)
            draw_settings(fg, bg);
        else if (mode == M_PSET)
            draw_pset(fg, bg);
        else if (mode == M_POMO)
            draw_pomo(now, fg, bg);
        else if (mode == M_SW)
            draw_stopwatch(now, fg);
        else
        {
            draw_sky(fg);
            draw_clock(fg, now);
        }

        refreshscreen();
        frame = frame + 1;
        sleep(33);
    }
    return 0;
}

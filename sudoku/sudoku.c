#define CELL 7
#define UNDO_MAX 64
#define MAGIC 0x53554431

#define MENU 0
#define LEVELS 1
#define PLAY 2
#define PAUSE 3
#define WIN 4

typedef struct
{
    uint32_t magic;
    uint32_t best[3]; // seconds, 0 = none
    uint32_t elapsed; // ms
    uint16_t mistakes;
    uint8_t level;
    uint8_t active;
    uint8_t cursor;
    uint8_t board[81];
    uint8_t solution[81];
    uint8_t given[81];
    uint16_t notes[81];
    uint8_t ucount;
    uint8_t ucell[UNDO_MAX];
    uint8_t uval[UNDO_MAX];
    uint16_t unotes[UNDO_MAX];
} Save;

Save s;

uint8_t state = MENU;
uint8_t sel = 0;
bool notemode = false;
uint8_t pick = 1;   // note digit
bool logged = false; // current cell already has an undo entry
bool edited = false; // current cell value changed, not judged yet
bool newbest = false;

// generator
uint8_t g[81];
uint8_t bits[512];
uint16_t rowm[9];
uint16_t colm[9];
uint16_t boxm[9];
uint8_t scell[81];
uint16_t scand[81];
uint8_t order[81];

void invertrect(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
    for (uint8_t i = 0; i < w; i++)
        for (uint8_t j = 0; j < h; j++)
            setpixel(x + i, y + j, !getpixel(x + i, y + j));
}

void draw_num(uint32_t n, int x, int y)
{
    int digits = 1;
    for (uint32_t t = n; t >= 10; t /= 10)
        digits++;
    for (int i = digits - 1; i >= 0; i--)
    {
        drawchar('0' + n % 10, x + i * 4, y, 1);
        n /= 10;
    }
}

void draw_time(uint32_t sec, int x, int y)
{
    uint32_t m = sec / 60;
    if (m > 99)
        m = 99;
    drawchar('0' + m / 10, x, y, 1);
    drawchar('0' + m % 10, x + 4, y, 1);
    drawchar(':', x + 8, y, 1);
    drawchar('0' + sec % 60 / 10, x + 12, y, 1);
    drawchar('0' + sec % 10, x + 16, y, 1);
}

void draw_level(uint8_t level, int x, int y)
{
    if (level == 0)
        drawstring("EASY", x, y, 1);
    else if (level == 1)
        drawstring("MEDIUM", x, y, 1);
    else
        drawstring("HARD", x, y, 1);
}

// Iterative backtracking over g[]. Returns the number of solutions, up to limit.
// fill = true: random order, leaves the first solution in g[].
// fill = false: g[] is restored before returning.
uint8_t solve(uint8_t limit, bool fill)
{
    uint8_t depth = 0;
    uint8_t found = 0;

    for (uint8_t i = 0; i < 9; i++)
        rowm[i] = colm[i] = boxm[i] = 0;
    for (uint8_t i = 0; i < 81; i++)
    {
        if (!g[i])
            continue;
        uint16_t b = 1 << (g[i] - 1);
        rowm[i / 9] |= b;
        colm[i % 9] |= b;
        boxm[i / 27 * 3 + i % 9 / 3] |= b;
    }

    while (true)
    {
        // pick the empty cell with the fewest candidates
        uint8_t best = 81;
        uint8_t bestn = 10;
        uint16_t bestm = 0;
        for (uint8_t i = 0; i < 81; i++)
        {
            if (g[i])
                continue;
            uint16_t m = 511 & ~(rowm[i / 9] | colm[i % 9] | boxm[i / 27 * 3 + i % 9 / 3]);
            if (bits[m] < bestn)
            {
                best = i;
                bestn = bits[m];
                bestm = m;
                if (bestn < 2)
                    break;
            }
        }

        if (best == 81)
        {
            found++;
            if (found >= limit)
                break;
        }
        else
        {
            scell[depth] = best;
            scand[depth] = bestm;
            depth++;
        }

        // place the next candidate, backtracking as needed
        while (depth)
        {
            uint8_t c = scell[depth - 1];
            uint8_t r = c / 9;
            uint8_t col = c % 9;
            uint8_t box = r / 3 * 3 + col / 3;
            if (g[c])
            {
                uint16_t old = 1 << (g[c] - 1);
                rowm[r] &= ~old;
                colm[col] &= ~old;
                boxm[box] &= ~old;
                g[c] = 0;
            }
            uint16_t m = scand[depth - 1];
            if (!m)
            {
                depth--;
                continue;
            }
            uint8_t skip = fill ? rand(0, bits[m]) : 0;
            uint8_t d = 0;
            while (true)
            {
                if (m & (1 << d))
                {
                    if (!skip)
                        break;
                    skip--;
                }
                d++;
            }
            uint16_t b = 1 << d;
            scand[depth - 1] = m & ~b;
            g[c] = d + 1;
            rowm[r] |= b;
            colm[col] |= b;
            boxm[box] |= b;
            break;
        }
        if (!depth)
            break;
    }

    if (!fill)
        while (depth)
            g[scell[--depth]] = 0;
    return found;
}

void draw_generating(uint8_t done)
{
    drawstring("GENERATING...", 38, 22, 1);
    drawrect(22, 34, 85, 6, 1);
    fillrect(24, 36, done, 2, 1);
    refreshscreen();
}

void generate(uint8_t level)
{
    uint8_t target = level == 0 ? 40 : level == 1 ? 32 : 26; // givens
    uint8_t givens = 81;

    draw_generating(0);
    memset(g, 0, 81);
    solve(1, true);
    memcpy(s.solution, g, 81);

    for (uint8_t i = 0; i < 81; i++)
        order[i] = i;
    for (uint8_t i = 80; i > 0; i--)
    {
        uint8_t j = rand(0, i + 1);
        uint8_t t = order[i];
        order[i] = order[j];
        order[j] = t;
    }

    for (uint8_t i = 0; i < 81 && givens > target; i++)
    {
        uint8_t c = order[i];
        uint8_t v = g[c];
        g[c] = 0;
        if (solve(2, false) == 1)
            givens--;
        else
            g[c] = v;
        draw_generating(i + 1);
    }

    memcpy(s.board, g, 81);
    for (uint8_t i = 0; i < 81; i++)
    {
        s.given[i] = g[i] != 0;
        s.notes[i] = 0;
    }
    s.level = level;
    s.elapsed = 0;
    s.mistakes = 0;
    s.cursor = 40;
    s.ucount = 0;
    s.active = 1;
}

void save_game(void)
{
    save(&s, sizeof(s));
}

// count a mistake once the player is done cycling a cell
void judge(void)
{
    uint8_t c = s.cursor;
    if (edited && s.board[c] && s.board[c] != s.solution[c])
        s.mistakes++;
    edited = false;
    logged = false;
}

void push_undo(void)
{
    if (logged)
        return;
    if (s.ucount == UNDO_MAX)
    {
        memcpy(s.ucell, s.ucell + 1, UNDO_MAX - 1);
        memcpy(s.uval, s.uval + 1, UNDO_MAX - 1);
        memcpy(s.unotes, s.unotes + 1, (UNDO_MAX - 1) * 2);
        s.ucount--;
    }
    s.ucell[s.ucount] = s.cursor;
    s.uval[s.ucount] = s.board[s.cursor];
    s.unotes[s.ucount] = s.notes[s.cursor];
    s.ucount++;
    logged = true;
}

void undo(void)
{
    judge();
    if (!s.ucount)
        return;
    s.ucount--;
    s.cursor = s.ucell[s.ucount];
    s.board[s.cursor] = s.uval[s.ucount];
    s.notes[s.cursor] = s.unotes[s.ucount];
}

bool conflict(uint8_t c)
{
    uint8_t v = s.board[c];
    if (!v)
        return false;
    for (uint8_t i = 0; i < 81; i++)
    {
        if (i == c || s.board[i] != v)
            continue;
        if (i / 9 == c / 9 || i % 9 == c % 9 || (i / 27 == c / 27 && i % 9 / 3 == c % 9 / 3))
            return true;
    }
    return false;
}

void check_win(void)
{
    for (uint8_t i = 0; i < 81; i++)
        if (s.board[i] != s.solution[i])
            return;
    uint32_t sec = s.elapsed / 1000;
    newbest = !s.best[s.level] || sec < s.best[s.level];
    if (newbest)
        s.best[s.level] = sec;
    s.active = 0;
    state = WIN;
    beep(880, 200);
}

void play_input(uint8_t pressed, uint8_t move)
{
    if (pressed & KEY_START)
    {
        judge();
        save_game();
        state = PAUSE;
        sel = 0;
        return;
    }

    if (move)
    {
        judge();
        uint8_t x = s.cursor % 9;
        uint8_t y = s.cursor / 9;
        if (move & KEY_UP)
            y = (y + 8) % 9;
        if (move & KEY_DOWN)
            y = (y + 1) % 9;
        if (move & KEY_LEFT)
            x = (x + 8) % 9;
        if (move & KEY_RIGHT)
            x = (x + 1) % 9;
        s.cursor = y * 9 + x;
    }

    if (pressed & KEY_SELECT)
        notemode = !notemode;

    uint8_t c = s.cursor;
    if (s.given[c] || !(pressed & (KEY_A | KEY_B)))
        return;

    if (notemode)
    {
        if (pressed & KEY_A)
            pick = pick % 9 + 1;
        else if (!s.board[c])
        {
            push_undo();
            s.notes[c] ^= 1 << (pick - 1);
            save_game();
        }
        return;
    }

    push_undo();
    if (pressed & KEY_A)
        s.board[c] = (s.board[c] + 1) % 10;
    else
        s.board[c] = (s.board[c] + 9) % 10;
    edited = true;
    check_win();
    save_game();
}

void draw_board(void)
{
    bool blink = gettime() % 800 < 400;

    for (uint8_t i = 0; i < 10; i++)
    {
        if (i % 3 == 0)
        {
            fillrect(i * CELL, 0, 1, 64, 1);
            fillrect(0, i * CELL, 64, 1, 1);
        }
        else
        {
            for (uint8_t p = 0; p < 64; p += 2)
            {
                setpixel(i * CELL, p, 1);
                setpixel(p, i * CELL, 1);
            }
        }
    }

    for (uint8_t c = 0; c < 81; c++)
    {
        uint8_t x = c % 9 * CELL;
        uint8_t y = c / 9 * CELL;
        if (s.board[c])
        {
            drawchar('0' + s.board[c], x + 2, y + 1, 1);
            if (s.given[c])
                invertrect(x + 1, y + 1, CELL - 1, CELL - 1);
        }
        else
        {
            for (uint8_t n = 0; n < 9; n++)
                if (s.notes[c] & (1 << n))
                    setpixel(x + 1 + n % 3 * 2, y + 1 + n / 3 * 2, 1);
        }

        bool inv = blink && conflict(c);
        if (c == s.cursor)
            inv = !inv;
        if (inv)
            invertrect(x + 1, y + 1, CELL - 1, CELL - 1);
    }
}

void draw_panel(void)
{
    draw_level(s.level, 68, 0);
    drawstring("TIME", 68, 10, 1);
    draw_time(s.elapsed / 1000, 92, 10);
    drawstring("ERR", 68, 18, 1);
    draw_num(s.mistakes, 92, 18);

    if (notemode)
    {
        drawstring("NOTES ON", 68, 30, 1);
        drawstring("PICK", 68, 38, 1);
        drawchar('0' + pick, 92, 38, 1);
    }
    else
        drawstring("NOTES OFF", 68, 30, 1);

    // notes of the selected cell
    if (!s.board[s.cursor])
    {
        uint8_t x = 68;
        for (uint8_t n = 0; n < 9; n++)
            if (s.notes[s.cursor] & (1 << n))
            {
                drawchar('1' + n, x, 50, 1);
                x += 6;
            }
    }
}

void draw_screen(void)
{
    if (state == MENU)
    {
        drawstring("SUDOKU", 52, 6, 1);
        if (s.active)
            drawstring("CONTINUE", 48, 26, 1);
        else
            drawstring("(NO SAVE)", 46, 26, 1);
        drawstring("NEW GAME", 48, 36, 1);
        drawchar('>', 38, 26 + sel * 10, 1);
    }
    else if (state == LEVELS)
    {
        drawstring("LEVEL", 30, 4, 1);
        drawstring("BEST", 80, 4, 1);
        for (uint8_t i = 0; i < 3; i++)
        {
            draw_level(i, 30, 20 + i * 10);
            if (s.best[i])
                draw_time(s.best[i], 80, 20 + i * 10);
            else
                drawstring("--:--", 80, 20 + i * 10, 1);
        }
        drawchar('>', 20, 20 + sel * 10, 1);
        drawstring("B: BACK", 50, 56, 1);
    }
    else if (state == PLAY)
    {
        draw_board();
        draw_panel();
    }
    else if (state == PAUSE)
    {
        drawstring("PAUSED", 52, 6, 1);
        drawstring("RESUME", 52, 24, 1);
        drawstring("UNDO", 52, 34, 1);
        draw_num(s.ucount, 72, 34);
        drawstring("MENU", 52, 44, 1);
        drawchar('>', 42, 24 + sel * 10, 1);
    }
    else
    {
        drawstring("YOU WIN!", 48, 4, 1);
        draw_level(s.level, 52, 14);
        drawstring("TIME", 40, 26, 1);
        draw_time(s.elapsed / 1000, 68, 26);
        drawstring("BEST", 40, 34, 1);
        draw_time(s.best[s.level], 68, 34);
        drawstring("ERR", 40, 42, 1);
        draw_num(s.mistakes, 68, 42);
        if (newbest)
            drawstring("NEW BEST!", 46, 54, 1);
    }
    refreshscreen();
}

int main(void)
{
    if (!isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64) || !isflagsupported(FLAG_KEYBOARD, 1))
    {
        printf("Needs 128x64 mono graphics and a NES keyboard.\n");
        return 1;
    }
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    if (isflagsupported(FLAG_AUDIO, AUDIO_BEEP))
        flag(FLAG_AUDIO, AUDIO_BEEP);

    for (uint16_t i = 1; i < 512; i++)
        bits[i] = bits[i >> 1] + (i & 1);

    if (!load(&s, sizeof(s)) || s.magic != MAGIC)
    {
        memset(&s, 0, sizeof(s));
        s.magic = MAGIC;
    }
    sel = s.active ? 0 : 1;

    uint8_t prev = 0;
    uint32_t last = gettime();
    uint32_t repeat_at = 0;
    uint32_t saved_at = last;

    while (true)
    {
        uint32_t now = gettime();
        uint8_t keys = getkey();
        uint8_t pressed = keys & ~prev;
        prev = keys;

        if (state == PLAY)
            s.elapsed += now - last;
        last = now;

        // d-pad with repeat
        uint8_t move = pressed & KEY_DPAD;
        if (move)
            repeat_at = now + 300;
        else if ((keys & KEY_DPAD) && now >= repeat_at)
        {
            move = keys & KEY_DPAD;
            repeat_at = now + 100;
        }

        if (state == PLAY)
        {
            play_input(pressed, move);
            if (now - saved_at >= 5000)
            {
                save_game();
                saved_at = now;
            }
        }
        else if (state == MENU)
        {
            if (move & (KEY_UP | KEY_DOWN))
                sel = !sel;
            if (pressed & (KEY_A | KEY_START))
            {
                if (sel == 1)
                {
                    state = LEVELS;
                    sel = 0;
                }
                else if (s.active)
                {
                    state = PLAY;
                    logged = false;
                    edited = false;
                }
            }
        }
        else if (state == LEVELS)
        {
            if (move & KEY_UP)
                sel = (sel + 2) % 3;
            if (move & KEY_DOWN)
                sel = (sel + 1) % 3;
            if (pressed & KEY_B)
            {
                state = MENU;
                sel = 1;
            }
            else if (pressed & (KEY_A | KEY_START))
            {
                srand(now);
                generate(sel);
                save_game();
                notemode = false;
                logged = false;
                edited = false;
                state = PLAY;
                last = gettime(); // don't count generation time
                prev = getkey();
            }
        }
        else if (state == PAUSE)
        {
            if (move & KEY_UP)
                sel = (sel + 2) % 3;
            if (move & KEY_DOWN)
                sel = (sel + 1) % 3;
            if (pressed & (KEY_START | KEY_B))
                state = PLAY;
            else if (pressed & KEY_A)
            {
                if (sel == 1)
                {
                    undo();
                    save_game();
                }
                if (sel == 2)
                {
                    state = MENU;
                    sel = 0;
                }
                else
                    state = PLAY;
            }
        }
        else if (pressed & (KEY_A | KEY_START))
        {
            state = MENU;
            sel = 1;
        }

        draw_screen();
        sleep(33);
    }
    return 0;
}

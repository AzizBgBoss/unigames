#define GRID 4
#define CELL 16
#define ANIM_FRAMES 6

typedef struct
{
    uint8_t from;
    uint8_t to;
    uint8_t value; // exponent: 1 = 2, 2 = 4 ...
} Slide;

uint8_t board[16];
uint8_t next_board[16];
uint8_t merged[16];
Slide slides[16];
uint8_t slide_count;
uint8_t anim; // frames left in the slide
uint8_t pop;  // frames left in the merge/spawn effect
uint8_t spawned;
uint32_t score;
uint32_t best;
bool game_over;
bool won;

void add_tile(void)
{
    uint8_t empty = 0;
    for (uint8_t i = 0; i < 16; i++)
        if (!board[i])
            empty++;
    if (!empty)
        return;
    uint8_t pick = rand(0, empty);
    for (uint8_t i = 0; i < 16; i++)
    {
        if (board[i])
            continue;
        if (pick == 0)
        {
            board[i] = rand(0, 10) == 0 ? 2 : 1;
            spawned = i;
            return;
        }
        pick--;
    }
}

bool can_move(void)
{
    for (uint8_t i = 0; i < 16; i++)
    {
        if (!board[i])
            return true;
        if (i % 4 < 3 && board[i] == board[i + 1])
            return true;
        if (i < 12 && board[i] == board[i + 4])
            return true;
    }
    return false;
}

void reset_game(void)
{
    memset(board, 0, 16);
    memset(merged, 0, 16);
    score = 0;
    anim = 0;
    pop = 0;
    game_over = false;
    won = false;
    add_tile();
    add_tile();
}

// index of the k-th cell of a line, counted from the wall we slide into
uint8_t cell_at(uint8_t dir, uint8_t line, uint8_t k)
{
    if (dir == 0)
        return k * 4 + line;
    if (dir == 1)
        return (3 - k) * 4 + line;
    if (dir == 2)
        return line * 4 + k;
    return line * 4 + 3 - k;
}

void move_board(uint8_t dir)
{
    bool moved = false;
    memset(next_board, 0, 16);
    memset(merged, 0, 16);
    slide_count = 0;
    for (uint8_t line = 0; line < 4; line++)
    {
        uint8_t target = 0;
        bool open = false; // last placed tile can still merge
        for (uint8_t k = 0; k < 4; k++)
        {
            uint8_t from = cell_at(dir, line, k);
            uint8_t v = board[from];
            if (!v)
                continue;
            uint8_t to;
            if (open && next_board[cell_at(dir, line, target - 1)] == v)
            {
                to = cell_at(dir, line, target - 1);
                next_board[to] = v + 1;
                merged[to] = 1;
                open = false;
                score += 1 << (v + 1);
                if (v + 1 == 11)
                    won = true;
            }
            else
            {
                to = cell_at(dir, line, target);
                next_board[to] = v;
                target++;
                open = true;
            }
            if (to != from)
                moved = true;
            slides[slide_count].from = from;
            slides[slide_count].to = to;
            slides[slide_count].value = v;
            slide_count++;
        }
    }
    if (!moved)
        return;
    if (score > best)
    {
        best = score;
        save(&best, 4);
    }
    anim = ANIM_FRAMES;
    beep(300, 20);
}

void handle_input(uint8_t keys, uint8_t pressed)
{
    if (anim || game_over)
        return;
    if (pressed & KEY_UP)
        move_board(0);
    else if (pressed & KEY_DOWN)
        move_board(1);
    else if (pressed & KEY_LEFT)
        move_board(2);
    else if (pressed & KEY_RIGHT)
        move_board(3);
}

void update_game(void)
{
    if (pop)
        pop--;
    if (!anim)
        return;
    anim--;
    if (anim)
        return;
    for (uint8_t i = 0; i < 16; i++)
        board[i] = next_board[i];
    add_tile();
    pop = 4;
    game_over = !can_move();
}

void draw_tile(int x, int y, uint8_t value, int grow)
{
    uint32_t n = 1 << value;
    bool solid = value >= 7;
    int size = 15 + grow * 2;
    x -= grow;
    y -= grow;
    fillrect(x, y, size, size, solid);
    if (!solid)
        drawrect(x, y, size, size, 1);
    x += grow;
    y += grow;
    int digits = n < 10 ? 1 : n < 100 ? 2 : n < 1000 ? 3 : 4;
    int tx = x + 8 - digits * 2;
    for (int i = digits - 1; i >= 0; i--)
    {
        drawchar('0' + n % 10, tx + i * 4, y + 5, !solid);
        n /= 10;
    }
}

void draw_game(void)
{
    fillscreen(0);
    for (uint8_t i = 0; i < 16; i++)
        setpixel(i % 4 * CELL + 7, i / 4 * CELL + 7, 1);

    if (anim)
    {
        int t = ANIM_FRAMES - anim + 1;
        int ease = t * (2 * ANIM_FRAMES - t); // ease out
        for (uint8_t i = 0; i < slide_count; i++)
        {
            int fx = slides[i].from % 4 * CELL;
            int fy = slides[i].from / 4 * CELL;
            int dx = slides[i].to % 4 * CELL - fx;
            int dy = slides[i].to / 4 * CELL - fy;
            draw_tile(fx + dx * ease / (ANIM_FRAMES * ANIM_FRAMES), fy + dy * ease / (ANIM_FRAMES * ANIM_FRAMES), slides[i].value, 0);
        }
    }
    else
    {
        for (uint8_t i = 0; i < 16; i++)
        {
            if (!board[i])
                continue;
            int grow = 0;
            if (pop && merged[i])
                grow = pop > 2 ? 1 : 0;
            if (pop > 2 && i == spawned)
                grow = -3;
            draw_tile(i % 4 * CELL, i / 4 * CELL, board[i], grow);
        }
    }

    drawstring("2048", 88, 2, 1);
    drawstring("SCORE", 72, 14, 1);
    drawnum(score, 72, 21, 1);
    drawstring("BEST", 72, 32, 1);
    drawnum(best, 72, 39, 1);
    if (game_over)
        drawstring("GAME OVER", 72, 50, 1);
    else if (won)
        drawstring("YOU WIN!", 72, 50, 1);
    if (game_over)
        drawstring("START", 72, 57, 1);
    refreshscreen();
}

int main(void)
{
    srand(gettime());
    printf("2048\n");

    if (isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64))
    {
        flag(FLAG_GRAPHICS, GFX_MONO_128X64);
        printf("Starting graphics...\n");
    }
    else
    {
        printf("128x64@1 graphics unsupported, exiting.\n");
        return 1;
    }

    if (isflagsupported(1, 1))
    {
        flag(1, 1);
        printf("Starting keyboard...\n");
    }
    else
    {
        printf("NES keyboard unsupported, exiting.\n");
        return 1;
    }

    if (isflagsupported(FLAG_AUDIO, 1))
        flag(FLAG_AUDIO, 1);

    load(&best, 4);
    reset_game();
    uint8_t prev_keys = 0;
    while (true)
    {
        uint8_t keys = getkey();
        uint8_t pressed = keys & ~prev_keys;
        prev_keys = keys;

        if (pressed & KEY_START)
            reset_game();
        else
            handle_input(keys, pressed);

        update_game();
        draw_game();
        sleep(33);
    }

    return 0;
}

#include "sprites.h"

#define COLS 8
#define ROWS 4
#define SHIP_Y 56
#define BOMBS 3
#define CORALS 3
#define CORAL_W 14
#define CORAL_H 5
#define CORAL_Y 48

typedef struct
{
    int x;
    int y;
    bool active;
} Shot;

uint8_t alive[ROWS * COLS];
uint8_t coral[CORALS * CORAL_W * CORAL_H];
Shot torpedo;
Shot bombs[BOMBS];
int ship_x;
int swarm_x;
int swarm_y;
int swarm_dir;
int remaining;
int timer;
int frame;
int whale_x;
int lives;
int wave;
bool game_over;
uint32_t score;
uint32_t best;

void new_wave(void)
{
    for (int i = 0; i < ROWS * COLS; i++)
        alive[i] = 1;
    remaining = ROWS * COLS;
    swarm_x = 8;
    swarm_y = 8 + min(wave, 4) * 2;
    swarm_dir = 1;
    timer = 0;
    torpedo.active = false;
    for (int i = 0; i < BOMBS; i++)
        bombs[i].active = false;
}

void reset_game(void)
{
    ship_x = 60;
    lives = 3;
    wave = 0;
    score = 0;
    frame = 0;
    whale_x = -20;
    game_over = false;
    for (int i = 0; i < CORALS * CORAL_W * CORAL_H; i++)
    {
        int x = i % CORAL_W;
        int y = i / CORAL_W % CORAL_H;
        coral[i] = !(y == 0 && (x < 2 || x > 11)) && !(y > 2 && x > 4 && x < 9);
    }
    new_wave();
}

void handle_input(uint8_t keys, uint8_t pressed)
{
    if (game_over)
        return;
    if ((keys & KEY_LEFT) && ship_x > 0)
        ship_x -= 2;
    if ((keys & KEY_RIGHT) && ship_x < 120)
        ship_x += 2;
    if ((keys & KEY_A) && !torpedo.active)
    {
        torpedo.x = ship_x + 3;
        torpedo.y = SHIP_Y - 2;
        torpedo.active = true;
        beep(900, 20);
    }
}

// removes a chunk of coral around a hit, returns true if something was there
bool hit_coral(int px, int py)
{
    if (py < CORAL_Y || py >= CORAL_Y + CORAL_H)
        return false;
    for (int c = 0; c < CORALS; c++)
    {
        int x = px - (17 + c * 40);
        int y = py - CORAL_Y;
        if (x < 0 || x >= CORAL_W || !coral[(c * CORAL_H + y) * CORAL_W + x])
            continue;
        for (int i = max(x - 1, 0); i <= min(x + 1, CORAL_W - 1); i++)
            coral[(c * CORAL_H + y) * CORAL_W + i] = 0;
        return true;
    }
    return false;
}

void end_game(void)
{
    game_over = true;
    if (score > best)
    {
        best = score;
        save(&best, 4);
    }
}

void move_swarm(void)
{
    int left = 200;
    int right = 0;
    int low = 0;
    for (int i = 0; i < ROWS * COLS; i++)
    {
        if (!alive[i])
            continue;
        int x = swarm_x + i % COLS * 12;
        left = min(left, x);
        right = max(right, x + 8);
        low = max(low, swarm_y + i / COLS * 8 + 6);
    }
    if ((swarm_dir > 0 && right >= 126) || (swarm_dir < 0 && left <= 2))
    {
        swarm_dir = -swarm_dir;
        swarm_y += 3;
    }
    else
        swarm_x += swarm_dir * 2;
    beep(90 + frame % 4 * 15, 30);
    if (low >= SHIP_Y)
        end_game();
}

void drop_bomb(void)
{
    int col = rand(0, COLS);
    for (int r = ROWS - 1; r >= 0; r--)
    {
        if (!alive[r * COLS + col])
            continue;
        for (int i = 0; i < BOMBS; i++)
        {
            if (bombs[i].active)
                continue;
            bombs[i].x = swarm_x + col * 12 + 4;
            bombs[i].y = swarm_y + r * 8 + 6;
            bombs[i].active = true;
            return;
        }
        return;
    }
}

void update_torpedo(void)
{
    if (!torpedo.active)
        return;
    for (int step = 0; step < 4 && torpedo.active; step++)
    {
        torpedo.y--;
        if (torpedo.y < 0 || hit_coral(torpedo.x, torpedo.y))
            torpedo.active = false;
        else if (torpedo.y < 7 && torpedo.x >= whale_x && torpedo.x < whale_x + 16)
        {
            score += 100;
            whale_x = -20;
            torpedo.active = false;
            beep(1500, 150);
        }
        else
        {
            int x = torpedo.x - swarm_x;
            int y = torpedo.y - swarm_y;
            if (x >= 0 && y >= 0 && x < COLS * 12 && y < ROWS * 8 && x % 12 < 8 && y % 8 < 6 && alive[y / 8 * COLS + x / 12])
            {
                alive[y / 8 * COLS + x / 12] = 0;
                remaining--;
                score += (ROWS - y / 8) * 10;
                torpedo.active = false;
                beep(400, 40);
            }
        }
    }
}

void update_game(void)
{
    if (game_over)
        return;
    frame++;
    if (++timer >= 2 + remaining / 3)
    {
        timer = 0;
        move_swarm();
    }
    if (rand(0, max(30 - wave * 3, 10)) == 0)
        drop_bomb();
    if (whale_x > -20)
        whale_x = whale_x > 128 ? -20 : whale_x + 1;
    else if (rand(0, 500) == 0)
        whale_x = -16;

    update_torpedo();

    for (int i = 0; i < BOMBS; i++)
    {
        if (!bombs[i].active)
            continue;
        bombs[i].y++;
        if (bombs[i].y >= 64 || hit_coral(bombs[i].x, bombs[i].y))
            bombs[i].active = false;
        else if (bombs[i].y >= SHIP_Y + 2 && bombs[i].x >= ship_x && bombs[i].x < ship_x + 8)
        {
            bombs[i].active = false;
            beep(100, 300);
            if (--lives <= 0)
                end_game();
        }
    }
    if (remaining == 0)
    {
        wave++;
        new_wave();
    }
}

void draw_game(void)
{
    fillscreen(0);
    if (whale_x > -20)
        blit(whale_x, 0, 16, 6, whale, 0, 0, 16, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    else
    {
        drawnum(score, 1, 0, 1);
        for (int i = 0; i < lives; i++)
            fillrect(124 - i * 5, 1, 3, 3, 1);
    }

    for (int i = 0; i < ROWS * COLS; i++)
    {
        if (!alive[i])
            continue;
        int x = swarm_x + i % COLS * 12;
        int y = swarm_y + i / COLS * 8;
        if (frame / 8 % 2)
            blit(x, y, 8, 6, jelly1, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
        else
            blit(x, y, 8, 6, jelly2, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    }
    for (int i = 0; i < CORALS * CORAL_W * CORAL_H; i++)
        if (coral[i])
            setpixel(17 + i / (CORAL_W * CORAL_H) * 40 + i % CORAL_W, CORAL_Y + i / CORAL_W % CORAL_H, 1);

    blit(ship_x, SHIP_Y, 8, 7, sub, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    if (torpedo.active)
        fillrect(torpedo.x, torpedo.y, 1, 3, 1);
    for (int i = 0; i < BOMBS; i++)
        if (bombs[i].active)
            fillrect(bombs[i].x, bombs[i].y, 2, 2, 1);

    if (game_over)
    {
        fillrect(32, 24, 64, 20, 0);
        drawrect(32, 24, 64, 20, 1);
        drawstring("GAME OVER", 46, 27, 1);
        drawstring("BEST", 46, 35, 1);
        drawnum(best, 68, 35, 1);
    }
    refreshscreen();
}

int main(void)
{
    srand(gettime());
    printf("reef\n");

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

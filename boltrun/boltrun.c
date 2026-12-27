#include "sprites.h"

#define GROUND 56
#define BOT_X 12
#define OBSTACLES 3
#define FP 16

typedef struct
{
    int x;
    uint8_t type; // 0 crate, 1 crate stack, 2 drone
} Obstacle;

Obstacle obstacles[OBSTACLES];
int height; // above the ground, fixed point
int velocity;
int speed;
int frame;
bool ducking;
bool game_over;
uint32_t score;
uint32_t best;

void place_obstacle(int i)
{
    int far = 128;
    for (int j = 0; j < OBSTACLES; j++)
        if (j != i && obstacles[j].x > far)
            far = obstacles[j].x;
    obstacles[i].x = far + rand(60, 110);
    obstacles[i].type = score > 150 ? rand(0, 3) : rand(0, 2);
}

void reset_game(void)
{
    height = 0;
    velocity = 0;
    speed = 2 * FP;
    frame = 0;
    score = 0;
    ducking = false;
    game_over = false;
    for (int i = 0; i < OBSTACLES; i++)
        obstacles[i].x = 0;
    for (int i = 0; i < OBSTACLES; i++)
        place_obstacle(i);
}

void handle_input(uint8_t keys, uint8_t pressed)
{
    if (game_over)
        return;
    ducking = (keys & KEY_DOWN) && height == 0;
    if ((pressed & (KEY_A | KEY_UP)) && height == 0)
    {
        velocity = 68;
        beep(700, 30);
    }
    // letting go early cuts the jump short, DOWN drops fast
    if (!(keys & (KEY_A | KEY_UP)) && velocity > 30)
        velocity = 30;
    if ((keys & KEY_DOWN) && height > 0)
        velocity -= 6;
}

void update_game(void)
{
    if (game_over)
        return;
    frame++;
    if (frame % 3 == 0)
    {
        score++;
        if (score % 100 == 0)
            beep(1200, 80);
    }
    speed = 2 * FP + min(score / 25, 2 * FP);

    velocity -= 6;
    height += velocity;
    if (height <= 0)
    {
        height = 0;
        velocity = 0;
    }

    int top = GROUND - height / FP - (ducking ? 7 : 12);
    int bottom = GROUND - height / FP;
    for (int i = 0; i < OBSTACLES; i++)
    {
        obstacles[i].x -= speed / FP + (frame % FP < speed % FP ? 1 : 0);
        int ox = obstacles[i].x;
        int oy = obstacles[i].type == 0 ? GROUND - 8 : obstacles[i].type == 1 ? GROUND - 16 : GROUND - 14;
        int oh = obstacles[i].type == 0 ? 8 : obstacles[i].type == 1 ? 16 : 5;
        if (ox < BOT_X + 7 && ox + 7 > BOT_X + 1 && top < oy + oh && bottom > oy + 1)
        {
            game_over = true;
            beep(120, 300);
            if (score > best)
            {
                best = score;
                save(&best, 4);
            }
        }
        if (ox < -8)
            place_obstacle(i);
    }
}

void draw_game(void)
{
    fillscreen(0);
    drawstring("HI", 68, 1, 1);
    drawnum(best, 80, 1, 1);
    drawnum(score, 106, 1, 1);

    fillrect(0, GROUND, 128, 1, 1);
    for (int i = 0; i < 8; i++)
        setpixel((i * 37 + 1024 - frame * 2 % 128) % 128, GROUND + 2 + i % 3 * 2, 1);

    int y = GROUND - height / FP;
    if (ducking)
        blit(BOT_X, y - 7, 8, 7, bot_duck, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    else if (frame / 4 % 2)
        blit(BOT_X, y - 12, 8, 12, bot_run1, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    else
        blit(BOT_X, y - 12, 8, 12, bot_run2, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);

    for (int i = 0; i < OBSTACLES; i++)
    {
        int x = obstacles[i].x;
        if (obstacles[i].type < 2)
        {
            blit(x, GROUND - 8, 8, 8, crate, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
            if (obstacles[i].type == 1)
                blit(x, GROUND - 16, 8, 8, crate, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
        }
        else if (frame / 3 % 2)
            blit(x, GROUND - 14, 8, 5, drone1, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
        else
            blit(x, GROUND - 14, 8, 5, drone2, 0, 0, 8, BLIT_1BPP | BLIT_TRANSPARENT, 0, 0);
    }

    if (game_over)
    {
        drawstring("GAME OVER", 46, 18, 1);
        drawstring("START TO RETRY", 36, 27, 1);
    }
    refreshscreen();
}

int main(void)
{
    srand(gettime());
    printf("boltrun\n");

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

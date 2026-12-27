#define COLS 10
#define ROWS 5
#define BRICK_W 12
#define BRICK_H 5
#define BRICKS_X 4
#define BRICKS_Y 9
#define PADDLE_Y 60
#define PADDLE_W 20
#define BALL 2
#define FP 256 // fixed point: 256 = 1 pixel
#define STEPS 8

typedef struct
{
    int x;
    int y;
    int vx;
    int vy;
    bool stuck;
} Ball;

Ball ball;
uint8_t bricks[ROWS * COLS];
int paddle_x;
int paddle_v;
int bricks_left;
int lives;
int level;
uint32_t score;
uint32_t best;

void new_ball(void)
{
    ball.stuck = true;
    paddle_v = 0;
}

void load_level(void)
{
    bricks_left = 0;
    for (int i = 0; i < ROWS * COLS; i++)
    {
        int r = i / COLS;
        int c = i % COLS;
        uint8_t hp = r < level % 3 ? 2 : 1;
        if (level % 3 == 2 && (r + c) % 4 == 0)
            hp = 0; // gaps
        bricks[i] = hp;
        if (hp)
            bricks_left++;
    }
    new_ball();
}

void reset_game(void)
{
    score = 0;
    lives = 3;
    level = 1;
    paddle_x = (128 - PADDLE_W) / 2;
    load_level();
}

void handle_input(uint8_t keys, uint8_t pressed)
{
    // paddle accelerates and brakes, so it has momentum to put spin on the ball
    if (keys & KEY_LEFT)
        paddle_v = max(paddle_v - 160, -768);
    else if (keys & KEY_RIGHT)
        paddle_v = min(paddle_v + 160, 768);
    else
        paddle_v = paddle_v / 2;

    if ((pressed & KEY_A) && ball.stuck && lives > 0)
    {
        ball.stuck = false;
        ball.vx = paddle_v / 3 + (rand(0, 2) ? 96 : -96);
        ball.vy = -(320 + level * 24);
    }
}

// hits the brick under this pixel, if any
bool hit_brick(int px, int py)
{
    if (px < BRICKS_X || py < BRICKS_Y)
        return false;
    int c = (px - BRICKS_X) / BRICK_W;
    int r = (py - BRICKS_Y) / BRICK_H;
    if (c >= COLS || r >= ROWS || !bricks[r * COLS + c])
        return false;
    bricks[r * COLS + c]--;
    score += 10;
    if (!bricks[r * COLS + c])
        bricks_left--;
    beep(600 + (ROWS - r) * 80, 25);
    return true;
}

bool touches_brick(void)
{
    int x = ball.x / FP;
    int y = ball.y / FP;
    return hit_brick(x, y) || hit_brick(x + 1, y) || hit_brick(x, y + 1) || hit_brick(x + 1, y + 1);
}

int clamp(int v, int min, int max)
{
    if (v > max)
        return max;
    if (v < min)
        return min;
    return v;
}

// one small step, one axis at a time, so the bounce side is always right
void step_ball(void)
{
    ball.x += ball.vx / STEPS;
    if (ball.x < 0 || ball.x > (128 - BALL) * FP)
    {
        ball.x = ball.x < 0 ? 0 : (128 - BALL) * FP;
        ball.vx = -ball.vx;
        beep(220, 15);
    }
    else if (touches_brick())
    {
        ball.x -= ball.vx / STEPS;
        ball.vx = -ball.vx;
    }

    ball.y += ball.vy / STEPS;
    if (ball.y < 7 * FP)
    {
        ball.y = 7 * FP;
        ball.vy = -ball.vy;
        beep(220, 15);
    }
    else if (touches_brick())
    {
        ball.y -= ball.vy / STEPS;
        ball.vy = -ball.vy;
    }

    int bx = ball.x / FP;
    int by = ball.y / FP;
    if (ball.vy > 0 && by + BALL >= PADDLE_Y && by <= PADDLE_Y + 1 && bx + BALL > paddle_x && bx < paddle_x + PADDLE_W)
    {
        // angle comes from where it hits, plus a bit of the paddle's speed
        int offset = (ball.x + FP) - (paddle_x + PADDLE_W / 2) * FP;
        int speed = 320 + level * 24;
        ball.vx = offset * 36 / FP + paddle_v / 3;
        ball.vx = clamp(ball.vx, -speed, speed); // something is wrong with max(min(ball.vx, speed), -speed) so lets avoid it
        ball.vy = -(speed + 80 - abs(ball.vx) / 2);
        ball.y = (PADDLE_Y - BALL) * FP;
        beep(330, 30);
    }
}

void update_game(void)
{
    if (lives <= 0)
        return;
    paddle_x += paddle_v / FP;
    if (paddle_x < 0 || paddle_x > 128 - PADDLE_W)
    {
        paddle_x = paddle_x < 0 ? 0 : 128 - PADDLE_W;
        paddle_v = 0;
    }
    if (ball.stuck)
    {
        ball.x = (paddle_x + PADDLE_W / 2 - 1) * FP;
        ball.y = (PADDLE_Y - BALL) * FP;
        return;
    }
    for (int i = 0; i < STEPS && !ball.stuck; i++)
    {
        step_ball();
        if (ball.y >= 64 * FP)
        {
            lives--;
            beep(110, 300);
            new_ball();
            if (lives <= 0 && score > best)
            {
                best = score;
                save(&best, 4);
            }
        }
    }
    if (bricks_left == 0)
    {
        level++;
        load_level();
    }
}

void draw_game(void)
{
    fillscreen(0);
    drawnum(score, 1, 0, 1);
    drawstring("LV", 56, 0, 1);
    drawnum(level, 68, 0, 1);
    for (int i = 0; i < lives; i++)
        fillrect(124 - i * 5, 1, 3, 3, 1);

    for (int i = 0; i < ROWS * COLS; i++)
    {
        int x = BRICKS_X + i % COLS * BRICK_W;
        int y = BRICKS_Y + i / COLS * BRICK_H;
        if (bricks[i] == 2)
            fillrect(x, y, BRICK_W - 1, BRICK_H - 1, 1);
        else if (bricks[i] == 1)
            drawrect(x, y, BRICK_W - 1, BRICK_H - 1, 1);
    }
    fillrect(paddle_x, PADDLE_Y, PADDLE_W, 3, 1);
    if (lives > 0)
        fillrect(ball.x / FP, ball.y / FP, BALL, BALL, 1);
    else
    {
        drawstring("GAME OVER", 46, 38, 1);
        drawstring("BEST", 46, 46, 1);
        drawnum(best, 68, 46, 1);
    }
    refreshscreen();
}

int main(void)
{
    srand(gettime());
    printf("breakout\n");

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

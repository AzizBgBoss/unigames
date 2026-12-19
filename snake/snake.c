#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define CELL_SIZE 4
#define ARENA_X 0
#define ARENA_Y 7
#define ARENA_WIDTH SCREEN_WIDTH
#define ARENA_HEIGHT (SCREEN_HEIGHT - ARENA_Y)
#define GRID_WIDTH (ARENA_WIDTH / CELL_SIZE)
#define GRID_HEIGHT (ARENA_HEIGHT / CELL_SIZE)
#define MAX_SNAKE_LENGTH (GRID_WIDTH * GRID_HEIGHT)
#define START_LENGTH 5
#define FRAME_DELAY 120

#define DIR_UP 0
#define DIR_RIGHT 1
#define DIR_DOWN 2
#define DIR_LEFT 3

typedef struct
{
    uint8_t x;
    uint8_t y;
} Point;

Point snake[MAX_SNAKE_LENGTH];
uint16_t snake_length;
uint8_t food_x;
uint8_t food_y;
uint8_t direction;
uint16_t score;
bool game_over;

bool snake_at(uint8_t x, uint8_t y)
{
    for (uint16_t i = 0; i < snake_length; i++)
        if (snake[i].x == x && snake[i].y == y)
            return true;
    return false;
}

void place_food(void)
{
    do
    {
        food_x = rand(0, GRID_WIDTH);
        food_y = rand(0, GRID_HEIGHT);
    } while (snake_at(food_x, food_y));
}

void reset_game(void)
{
    snake_length = START_LENGTH;
    snake[0].x = GRID_WIDTH / 2;
    snake[0].y = GRID_HEIGHT / 2;
    for (uint8_t i = 1; i < START_LENGTH; i++)
    {
        snake[i].x = snake[0].x - i;
        snake[i].y = snake[0].y;
    }
    direction = DIR_RIGHT;
    score = 0;
    game_over = false;
    place_food();
}

void handle_input(uint8_t keys)
{
    if ((keys & KEY_UP) && direction != DIR_DOWN)
        direction = DIR_UP;
    else if ((keys & KEY_RIGHT) && direction != DIR_LEFT)
        direction = DIR_RIGHT;
    else if ((keys & KEY_DOWN) && direction != DIR_UP)
        direction = DIR_DOWN;
    else if ((keys & KEY_LEFT) && direction != DIR_RIGHT)
        direction = DIR_LEFT;
}

void move_snake(void)
{
    int next_x = snake[0].x;
    int next_y = snake[0].y;

    if (direction == DIR_UP)
        next_y--;
    else if (direction == DIR_RIGHT)
        next_x++;
    else if (direction == DIR_DOWN)
        next_y++;
    else
        next_x--;

    if (next_x < 0 || next_x >= GRID_WIDTH || next_y < 0 || next_y >= GRID_HEIGHT)
    {
        game_over = true;
        return;
    }

    bool eating = next_x == food_x && next_y == food_y;
    uint16_t body_length = snake_length - (eating ? 0 : 1);
    for (uint16_t i = 0; i < body_length; i++)
    {
        if (snake[i].x == next_x && snake[i].y == next_y)
        {
            game_over = true;
            return;
        }
    }

    if (eating)
    {
        if (snake_length == MAX_SNAKE_LENGTH)
        {
            game_over = true;
            return;
        }
        snake_length++;
        score++;
    }

    for (uint16_t i = snake_length - 1; i > 0; i--)
        snake[i] = snake[i - 1];
    snake[0].x = next_x;
    snake[0].y = next_y;

    if (eating)
        place_food();
}

void draw_game(void)
{
    fillrect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 0);
    drawstring("SCORE", 2, 1, 1);
    drawnum(score, 38, 1, 1);

    drawrect(0, ARENA_Y, ARENA_WIDTH, ARENA_HEIGHT, 1);
    fillrect(food_x * CELL_SIZE + 1, ARENA_Y + food_y * CELL_SIZE + 1, CELL_SIZE - 2, CELL_SIZE - 2, 1);

    for (uint16_t i = 0; i < snake_length; i++)
    {
        Point part = snake[i];
        int x = part.x * CELL_SIZE;
        int y = ARENA_Y + part.y * CELL_SIZE;
        fillrect(x + 1, y + 1, CELL_SIZE - 2, CELL_SIZE - 2, 1);

        if (i > 0)
        {

            if (i < snake_length - 1)
            {
                Point previous = snake[i - 1];
                Point next = snake[i + 1];
                bool from_left = previous.x < part.x;
                bool from_right = previous.x > part.x;
                bool from_up = previous.y < part.y;
                bool from_down = previous.y > part.y;
                bool to_left = next.x < part.x;
                bool to_right = next.x > part.x;
                bool to_up = next.y < part.y;
                bool to_down = next.y > part.y;
                uint8_t corner[4][4] = {{0}};

                if ((from_left && to_up) || (to_left && from_up))
                {
                    uint8_t pattern[4][4] = {
                        {0, 1, 1, 0},
                        {1, 1, 1, 0},
                        {1, 1, 1, 0},
                        {0, 0, 0, 0}};
                    memcpy(corner, pattern, sizeof(corner));
                }
                else if ((from_right && to_up) || (to_right && from_up))
                {
                    uint8_t pattern[4][4] = {
                        {0, 1, 1, 0},
                        {0, 1, 1, 1},
                        {0, 1, 1, 1},
                        {0, 0, 0, 0}};
                    memcpy(corner, pattern, sizeof(corner));
                }
                else if ((from_left && to_down) || (to_left && from_down))
                {
                    uint8_t pattern[4][4] = {
                        {0, 0, 0, 0},
                        {1, 1, 1, 0},
                        {1, 1, 1, 0},
                        {0, 1, 1, 0}};
                    memcpy(corner, pattern, sizeof(corner));
                }
                else if ((from_right && to_down) || (to_right && from_down))
                {
                    uint8_t pattern[4][4] = {
                        {0, 0, 0, 0},
                        {0, 1, 1, 1},
                        {0, 1, 1, 1},
                        {0, 1, 1, 0}};
                    memcpy(corner, pattern, sizeof(corner));
                }
                else
                {
                    if (previous.x != part.x)
                        fillrect(x, y + 1, CELL_SIZE, CELL_SIZE - 2, 1);
                    else if (previous.y != part.y)
                        fillrect(x + 1, y, CELL_SIZE - 2, CELL_SIZE, 1);
                }

                for (uint8_t py = 0; py < CELL_SIZE; py++)
                    for (uint8_t px = 0; px < CELL_SIZE; px++)
                        if (corner[py][px])
                            setpixel(x + px, y + py, 1);
            }
            else
            {
                Point previous = snake[i - 1];
                if (previous.x != part.x)
                    fillrect(x, y + 1, CELL_SIZE, CELL_SIZE - 2, 1);
                else if (previous.y != part.y)
                    fillrect(x + 1, y, CELL_SIZE - 2, CELL_SIZE, 1);
            }
        }
    }

    Point head = snake[0];
    uint8_t head_x = head.x * CELL_SIZE;
    uint8_t head_y = ARENA_Y + head.y * CELL_SIZE;
    fillrect(head_x, head_y, CELL_SIZE, CELL_SIZE, 1);
    if (direction == DIR_RIGHT || direction == DIR_LEFT)
    {
        uint8_t eye_x = direction == DIR_RIGHT ? head_x + 3 : head_x;
        setpixel(eye_x, head_y, 0);
        setpixel(eye_x, head_y + 3, 0);
    }
    else
    {
        uint8_t eye_y = direction == DIR_DOWN ? head_y + 3 : head_y;
        setpixel(head_x + 0, eye_y, 0);
        setpixel(head_x + 3, eye_y, 0);
    }

    if (game_over)
    {
        drawrect(32, 26, 64, 18, 1);
        drawstring("GAME OVER", 39, 28, 1);
        drawstring("START TO RETRY", 34, 36, 1);
    }

    refreshscreen();
}

uint8_t main(void)
{
    srand(gettime());
    printf("snake\n");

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

    reset_game();
    uint32_t last_move = gettime();
    while (true)
    {
        uint8_t keys = getkey();

        if (keys & KEY_START)
        {
            reset_game();
            last_move = gettime();
        }
        else if (!game_over)
            handle_input(keys);

        if (!game_over && gettime() - last_move >= FRAME_DELAY)
        {
            move_snake();
            last_move = gettime();
        }

        draw_game();
        sleep(10);
    }

    return 0;
}

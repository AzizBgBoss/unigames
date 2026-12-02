// Ported and improved by AzizBgBoss from https://www.hackster.io/PCBX_Official/building-a-tetris-game-with-arduino-and-oled-2d48e8

#include "song.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

const int blockPixelSize = 3;
const int gridWidth = 10;
const int gridHeight = SCREEN_HEIGHT / blockPixelSize - 1;

const int offsetX = (SCREEN_WIDTH - gridWidth * blockPixelSize) / 2;
const int offsetY = (SCREEN_HEIGHT - gridHeight * blockPixelSize) / 2;

// Tetris shapes in a 4x4 grid
const char shapes[7][4][4] = {
    // I
    {{0, 1, 0, 0},
     {0, 1, 0, 0},
     {0, 1, 0, 0},
     {0, 1, 0, 0}},
    // J
    {{0, 0, 0, 0},
     {1, 1, 1, 0},
     {0, 0, 1, 0},
     {0, 0, 0, 0}},
    // L
    {{0, 0, 0, 0},
     {1, 1, 1, 0},
     {1, 0, 0, 0},
     {0, 0, 0, 0}},
    // O
    {{0, 0, 0, 0},
     {0, 1, 1, 0},
     {0, 1, 1, 0},
     {0, 0, 0, 0}},
    // S
    {{0, 0, 0, 0},
     {0, 1, 1, 0},
     {1, 1, 0, 0},
     {0, 0, 0, 0}},
    // T
    {{0, 0, 0, 0},
     {1, 1, 1, 0},
     {0, 1, 0, 0},
     {0, 0, 0, 0}},
    // Z
    {{0, 0, 0, 0},
     {1, 1, 0, 0},
     {0, 1, 1, 0},
     {0, 0, 0, 0}}};

bool grid[gridHeight * gridWidth] = {false};

int currentX = 0;
int currentY = 0;
int currentShape = 0;
int rotation = 0;

uint64_t lastFallTime = 0;
long fallSpeed = 500;
uint32_t score = 0;
uint32_t highScore = 0;

uint64_t starttime = gettime();

int main()
{
    srand(gettime());
    printf("tetris\n");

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

    if (isflagsupported(FLAG_AUDIO, AUDIO_ENGINE))
    {
        flag(FLAG_AUDIO, AUDIO_ENGINE);
        if (midi_song_load())
        {
            music(0);
        }
    }

    resetgame();
    while (true)
    {
        if (isGameOver())
        {
            drawstring("Game Over", (SCREEN_WIDTH - 4 * 9) / 2, SCREEN_HEIGHT / 2 - 6);
            drawnum(score, (SCREEN_WIDTH - 4 * 9) / 2, SCREEN_HEIGHT / 2);
            refreshscreen();
            sleep(5000);
            resetgame();
        }

        handleInput(); // Handle user input

        if (gettime() - lastFallTime >= fallSpeed)
        {
            lastFallTime = gettime();
            moveShapeDown();
        }

        drawFrame();

        while (gettime() - starttime < (1000 / 30))
        {
            sleep(1);
        }
        starttime = gettime();
    }
}

void resetgame()
{
    score = 0;
    memset(grid, false, sizeof(grid));
    newShape();
}

void drawFrame()
{
    drawUI();
    drawGrid();
    drawShape(currentX, currentY, currentShape, rotation);
    refreshscreen();
}

void drawUI()
{
    drawstring("Score", 1, 1, 1);
    drawnum(score, 1, 7, 1);
    drawstring("HiScore", 1, 19, 1);
    drawnum(highScore, 1, 25, 1);
    drawstring("Level: ", 1, 37, 1);
    drawnum(score / 2000 + 1, 4 * 7 + 1, 37, 1);

    drawrect(offsetX - 2, offsetY - 2, gridWidth * blockPixelSize + 4, gridHeight * blockPixelSize + 4, 1);
}

void drawShape(int x, int y, int shape, int rot)
{
    char rotatedShape[4][4];

    rotateShape(shape, rot, rotatedShape);

    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            if (rotatedShape[i][j])
            {
                int gridX = x + j;
                int gridY = y + i;
                if (gridX >= 0 && gridX < gridWidth && gridY >= 0 && gridY < gridHeight)
                {
                    fillrect(offsetX + gridX * blockPixelSize, offsetY + gridY * blockPixelSize, blockPixelSize, blockPixelSize, 1);
                }
            }
        }
    }
}

void drawGrid()
{
    for (int y = 0; y < gridHeight; y++)
    {
        for (int x = 0; x < gridWidth; x++)
        {
            if (grid[y * gridWidth + x])
            {
                fillrect(offsetX + x * blockPixelSize, offsetY + y * blockPixelSize, blockPixelSize, blockPixelSize, 1);
            }
        }
    }
}

void moveShapeDown()
{
    if (!checkCollision(currentX, currentY + 1, currentShape, rotation))
    {
        currentY++;
    }
    else
    {
        fixShape();
        checkLines();
        newShape();
        score += 20; // Increment score for placing a shape
        if (score > highScore)
        {
            highScore = score;
        }
    }
}

bool checkCollision(int x, int y, int shape, int rot)
{
    char rotatedShape[4][4];
    rotateShape(shape, rot, rotatedShape);

    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            if (rotatedShape[i][j])
            {
                int gridX = x + j;
                int gridY = y + i;

                if (gridX < 0 || gridX >= gridWidth || gridY >= gridHeight ||
                    grid[gridY * gridWidth + gridX])
                {
                    return true;
                }
            }
        }
    }
    return false;
}

void fixShape()
{
    char rotatedShape[4][4];
    rotateShape(currentShape, rotation, rotatedShape);

    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            if (rotatedShape[i][j])
            {
                int gridX = currentX + j;
                int gridY = currentY + i;
                if (gridX >= 0 && gridX < gridWidth && gridY >= 0 && gridY < gridHeight)
                {
                    grid[gridY * gridWidth + gridX] = true;
                }
            }
        }
    }
}

void newShape()
{
    currentX = gridWidth / 2 - 2;
    currentY = 0;
    currentShape = rand(0, 7);
    rotation = 0;
}

void handleInput()
{
    uint8_t keys = getkey();
    // Handle user button input
    if (keys & KEY_LEFT)
    { // Left move
        if (!checkCollision(currentX - 1, currentY, currentShape, rotation))
        {
            currentX--;
        }
        sleep(50);
    }

    if (keys & KEY_RIGHT)
    { // Right move
        if (!checkCollision(currentX + 1, currentY, currentShape, rotation))
        {
            currentX++;
        }
        sleep(50);
    }

    fallSpeed = (keys & KEY_DOWN) ? 50 : (500 - (score / 2000) * 50); // Increase speed with score

    if (keys & KEY_A)
    { // Rotate
        int newRotation = (rotation + 1) % 4;
        if (!checkCollision(currentX, currentY, currentShape, newRotation))
        {
            rotation = newRotation;
        }
        sleep(500);
    }

    if (keys & KEY_B)
    { // Rotate
        int newRotation = (rotation + 4 - 1) % 4;
        if (!checkCollision(currentX, currentY, currentShape, newRotation))
        {
            rotation = newRotation;
        }
        sleep(500);
    }
}

void checkLines()
{
    int multiplier = 1;
    for (int y = gridHeight - 1; y >= 0; y--)
    {
        bool full = true;
        for (int x = 0; x < gridWidth; x++)
        {
            if (!grid[y * gridWidth + x])
            {
                full = false;
                break;
            }
        }
        if (full)
        {
            score += 100 * multiplier;
            multiplier++;
            if (score > highScore)
            {
                highScore = score;
            }

            for (int dy = y; dy > 0; dy--)
            {
                for (int x = 0; x < gridWidth; x++)
                {
                    grid[dy * gridWidth + x] = grid[(dy - 1) * gridWidth + x];
                }
            }
            for (int x = 0; x < gridWidth; x++)
            {
                grid[x] = false;
            }
            y++; // Recheck this line in the next iteration
        }
    }
}

bool isGameOver()
{
    for (int x = 0; x < gridWidth; x++)
    {
        if (grid[x])
        {
            return true;
        }
    }
    return false;
}

void rotateShape(int shape, int rot, char output[4][4])
{
    // Clear output shape array initially
    memset(output, 0, 16);

    // Perform rotations and store into output
    // Basic matrix rotation - 90 degrees clockwise:
    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            if (rot == 1)
            {
                output[i][j] = shapes[shape][3 - j][i];
            }
            else if (rot == 2)
            {
                output[i][j] = shapes[shape][3 - i][3 - j];
            }
            else if (rot == 3)
            {
                output[i][j] = shapes[shape][j][3 - i];
            }
            else
            {
                output[i][j] = shapes[shape][i][j];
            }
        }
    }
}

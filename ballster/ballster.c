#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

void project(int x, int y, int z, int *px, int *py)
{
    float coeff = z /10;
    px = SCREEN_WIDTH / 2 + x * coeff;
    py = SCREEN_HEIGHT / 2 + y * coeff;
}

void drawline3d(int x1, int y1, int z1, int x2, int y2, int z2, int color)
{
    int px1, py1, px2, py2;
    project(x1, y1, z1, &px1, &py1);
    project(x2, y2, z2, &px2, &py2);
    drawline(px1, py1, px2, py2, color);
}

int main() {
    srand(gettime());
    printf("ballster\n");

    if (isflagsupported(FLAG_GRAPHICS,
                        GFX_MONO_64X64))
    {
        flag(FLAG_GRAPHICS, GFX_MONO_64X64);
        printf("Starting graphics...\n");
    }
    else
    {
        printf("64x64@1 graphics unsupported, exiting.\n");
        return 1;
    }

    if (isflagsupported(1,
                        1))
    {
        flag(1, 1);
        printf("Starting keyboard...\n");
    }
    else
    {
        printf("NES keyboard unsupported, exiting.\n");
        return 1;
    }
    
    while (1) {
    drawline3d(1,0,0, 1,0,1, 1);
    refreshscreen();
    }
    
}
/* tools.c - sprite editor, tilemap editor, sound tester. 128x64 mono.
 * Edits name.rom, shared with asm.ulc: strings 0, sprites 4096, maps 4352. */
#define SPR_AT 4096
#define MAP_AT 4352

uint8_t spr[256];       /* 32 sprites, 8x8, 1bpp, MSB left */
uint8_t map[128];       /* one 16x8 map of sprite numbers */
uint8_t prev, held;
char name[9], path[14], entry[32];
char files[72];         /* 8 project names */

uint8_t key(void)
{
    while (1)
    {
        sleep(33);
        uint8_t n = getkey();
        uint8_t k = n & ~prev;
        if ((n & KEY_DPAD) && n == prev) { held++; if (held > 8) { held = 6; k = n & KEY_DPAD; } }
        else held = 0;
        prev = n;
        if (k) return k;
    }
    return 0;
}

void rom(uint8_t *data, uint32_t pos, uint32_t len, uint8_t wr)
{
    uint32_t h = fsopen(path, wr ? (FS_WRITE | FS_CREATE) : FS_READ);
    if (h == 0xffffffff) return;
    if (fsseek(h, pos, FS_SEEK_SET) == pos)
    {
        if (wr) fswrite(h, data, len); else fsread(h, data, len);
    }
    fsclose(h);
}

void tile(uint8_t t, uint8_t x, uint8_t y)
{
    for (uint8_t r = 0; r < 8; r++)
    {
        uint8_t bits = spr[t*8 + r];
        for (uint8_t c = 0; bits; c++) { if (bits & 128) setpixel(x + c, y + r, 1); bits <<= 1; }
    }
}

/* D-pad with wrap on a w*h grid */
uint8_t move(uint8_t p, uint8_t k, uint8_t w, uint8_t n)
{
    if (k & KEY_LEFT) p = p % w ? p - 1 : p + w - 1;
    if (k & KEY_RIGHT) p = p % w == w - 1 ? p - w + 1 : p + 1;
    if (k & KEY_UP) p = p >= w ? p - w : p + n - w;
    if (k & KEY_DOWN) p = p + w < n ? p + w : p + w - n;
    return p;
}

/* A toggle, Select next, Start previous, B save and back */
void sprite_edit(void)
{
    uint8_t id = 0, p = 0;
    while (1)
    {
        fillrect(0,0,128,64,0);
        for (uint8_t i = 0; i < 64; i++)
        {
            uint8_t x = (i % 8) * 7, y = (i / 8) * 7;
            if (spr[id*8 + i/8] & (128 >> (i % 8))) fillrect(x, y, 6, 6, 1);
            else setpixel(x + 3, y + 3, 1);
            if (i == p) { drawline(x, y+6, x+6, y+6, 1); drawline(x+6, y, x+6, y+6, 1); }
        }
        drawstring("Sprite", 64, 0, 1);
        drawnum(id, 96, 0, 1);
        tile(id, 64, 12);
        drawstring("A: pixel", 64, 30, 1);
        drawstring("Sel/St: +/-", 64, 38, 1);
        drawstring("B: save", 64, 46, 1);
        refreshscreen();
        uint8_t k = key();
        p = move(p, k, 8, 64);
        if (k & KEY_A) spr[id*8 + p/8] ^= 128 >> (p % 8);
        if (k & KEY_SELECT) id = (id + 1) & 31;
        if (k & KEY_START) id = (id + 31) & 31;
        if (k & KEY_B) { rom(spr, SPR_AT, 256, 1); return; }
    }
}

/* A place tile, Select/Start change tile, B save and back */
void map_edit(void)
{
    uint8_t id = 0, p = 0, t = 1, blink = 0;
    memset(map, 0, 128);
    rom(map, MAP_AT, 128, 0);
    while (1)
    {
        fillrect(0,0,128,64,0);
        for (uint8_t i = 0; i < 128; i++) tile(map[i] & 31, (i % 16) * 8, (i / 16) * 8);
        uint8_t x = (p % 16) * 8, y = (p / 16) * 8;
        fillrect(x, y, 8, 8, 0);
        tile(t, x, y);
        drawline(x, y+7, x+7, y+7, 1);
        /* status in the corner away from the cursor */
        uint8_t sy = y < 32 ? 57 : 0;
        fillrect(0, sy, 60, 7, 0);
        drawchar('M', 0, sy, 1); drawnum(id, 6, sy, 1);
        drawchar('T', 18, sy, 1); drawnum(t, 24, sy, 1);
        refreshscreen();
        uint8_t k = key();
        p = move(p, k, 16, 128);
        if (k & KEY_A) map[p] = t;
        if (k & KEY_SELECT) t = (t + 1) & 31;
        if (k & KEY_START) t = (t + 31) & 31;
        if (k & KEY_B)
        {
            rom(map, MAP_AT + id * 128, 128, 1);
            fillrect(0,0,128,64,0);
            drawstring("A: next map  B: menu", 0, 28, 1);
            refreshscreen();
            uint8_t c = 0;
            while (!(c & (KEY_A | KEY_B))) c = key();
            if (c & KEY_B) return;
            id = (id + 1) & 3;
            memset(map, 0, 128);
            rom(map, MAP_AT + id * 128, 128, 0);
        }
    }
}

/* Up/down frequency, left/right duration, A play, B back */
void sound_test(void)
{
    uint32_t f = 440, d = 100;
    while (1)
    {
        fillrect(0,0,128,64,0);
        drawstring("Frequency Hz", 0, 8, 1); drawnum(f, 80, 8, 1);
        drawstring("Duration ms", 0, 20, 1); drawnum(d, 80, 20, 1);
        drawstring("Up/Dn: freq  L/R: ms", 0, 40, 1);
        drawstring("A: play  B: back", 0, 50, 1);
        refreshscreen();
        uint8_t k = key();
        if ((k & KEY_UP) && f < 8000) f += 20;
        if ((k & KEY_DOWN) && f > 40) f -= 20;
        if ((k & KEY_RIGHT) && d < 2000) d += 50;
        if ((k & KEY_LEFT) && d > 50) d -= 50;
        if (k & KEY_A) beep(f, d);
        if (k & KEY_B) return;
    }
}

/* list of *.ula projects, or "demo" if none */
void choose_project(void)
{
    char dot[2];
    memcpy(dot, ".", 2);
    uint8_t n = 0, p = 0;
    uint32_t h = fsopendir(dot);
    while (h != 0xffffffff && n < 8)
    {
        uint32_t type = fsreaddir(h, entry, 32);
        if (!type || type == 0xffffffff) break;
        uint8_t len = 0;
        while (entry[len]) len++;
        if (type != 1 || len < 5 || len > 12 || entry[len-4] != '.' || entry[len-3] != 'u' || entry[len-2] != 'l' || entry[len-1] != 'a') continue;
        memcpy(&files[n*9], entry, len - 4);
        n++;
    }
    if (h != 0xffffffff) fsclose(h);
    if (!n) { memcpy(files, "demo", 5); n = 1; }
    while (1)
    {
        fillrect(0,0,128,64,0);
        for (uint8_t i = 0; i < n; i++)
        {
            for (uint8_t j = 0; j < 8 && files[i*9+j]; j++) drawchar(files[i*9+j], 8 + j*4, i*8, 1);
            if (i == p) drawchar('>', 0, i*8, 1);
        }
        refreshscreen();
        uint8_t k = key();
        if (k & KEY_UP) p = p ? p - 1 : n - 1;
        if (k & KEY_DOWN) p = p + 1 < n ? p + 1 : 0;
        if (k & KEY_A) break;
    }
    memcpy(name, &files[p*9], 9);
    uint8_t len = 0;
    while (len < 8 && name[len]) { path[len] = name[len]; len++; }
    memcpy(&path[len], ".rom", 5);
}

int main(void)
{
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    flag(FLAG_FILESYSTEM, 1);
    flag(FLAG_AUDIO, 1);
    choose_project();
    rom(spr, SPR_AT, 256, 0);
    uint8_t p = 0;
    while (1)
    {
        fillrect(0,0,128,64,0);
        drawstring("Sprite editor", 8, 8, 1);
        drawstring("Tilemap editor", 8, 20, 1);
        drawstring("Sound tester", 8, 32, 1);
        drawchar('>', 0, 8 + p * 12, 1);
        refreshscreen();
        uint8_t k = key();
        if (k & KEY_UP) p = p ? p - 1 : 2;
        if (k & KEY_DOWN) p = p < 2 ? p + 1 : 0;
        if (k & KEY_A) { if (p == 0) sprite_edit(); else if (p == 1) map_edit(); else sound_test(); }
        if (k & KEY_B) return 0;
    }
    return 0;
}

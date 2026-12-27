/* 3DS InputRedirection client (protocol from TuxSH/InputRedirectionClient-Qt), 128x64 mono. */
#define TARGETS 29
#define TOUCH_FIRST 25
#define TOUCHES 4
#define ROW_IP 0
#define ROW_GO 1
#define ROW_MAP 2
#define ROW_CONFIG 3
#define ROWS_TOTAL 4
#define VISIBLE 8
#define ST_MENU 0
#define ST_IP 1
#define ST_CAPTURE 2
#define ST_SEND 3
#define ST_MAP 4
#define ST_CONFIG 5
#define ST_NAME 6
#define ST_TOUCH 7
#define HOLD_MS 500
#define CANCEL_MS 3000
#define MAX_CONFIGS 8
#define NAME_LEN 24
#define TOUCH_DATA (NAME_LEN + TARGETS)
#define CONFIG_SIZE (TOUCH_DATA + TOUCHES * 3)
#define HEADER 9
#define SAVE_SIZE (HEADER + MAX_CONFIGS * CONFIG_SIZE)
#define OLD_SIZE 31
#define V2_CONFIG 49
#define V2_SIZE (HEADER + MAX_CONFIGS * V2_CONFIG)
#define PORT 4950

/* 0-11 HID bits in protocol order, 12-13 ZL/ZR, 14-16 Home/Power/Long, 17-20 CPad, 21-24 CStick */
const char names[] = "A       B       SELECT  START   RIGHT   LEFT    UP      DOWN    R       L       X       Y       ZL      ZR      HOME    POWER   PWR LONGCPAD UP CPAD DN CPAD LF CPAD RT CSTK UP CSTK DN CSTK LF CSTK RT TOUCH 1 TOUCH 2 TOUCH 3 TOUCH 4 ";
const char keynames[] = "UP DN LF RT A  B  SEL STA";

uint8_t map[TARGETS], active[TARGETS], save_data[SAVE_SIZE];
uint8_t ip[4], digits[12], packet[20];
char host[16];
uint8_t state, selection, first, cursor, previous, repeat_count, wait_release, status;
uint8_t held, consumed;
uint8_t config_count, current, config_sel, map_sel, confirm;
uint8_t name_edit[NAME_LEN], name_len, name_new, key_row, key_col, shift_on;
uint32_t handle, held_since, idle_since, last_send;
int touch_x, touch_y;

void default_map(void)
{
    for (uint32_t i = 0; i < TARGETS; i++)
        map[i] = 0;
    map[0] = KEY_A;
    map[1] = KEY_B;
    map[2] = KEY_SELECT;
    map[3] = KEY_START;
    map[4] = KEY_RIGHT;
    map[5] = KEY_LEFT;
    map[6] = KEY_UP;
    map[7] = KEY_DOWN;
}

uint32_t config_base(uint8_t index)
{
    return HEADER + (uint32_t)index * CONFIG_SIZE;
}

void write_file(void)
{
    save_data[0] = 'I';
    save_data[1] = 'R';
    save_data[2] = 3;
    save_data[3] = config_count;
    save_data[4] = current;
    for (uint32_t i = 0; i < 4; i++)
        save_data[5 + i] = ip[i];
    status = save(save_data, SAVE_SIZE) ? 0 : 2;
}

/* stores the working map into the current config */
void save_config(void)
{
    for (uint32_t i = 0; i < TARGETS; i++)
        save_data[config_base(current) + NAME_LEN + i] = map[i];
    write_file();
}

void use_config(uint8_t index)
{
    current = index;
    for (uint32_t i = 0; i < TARGETS; i++)
        map[i] = save_data[config_base(index) + NAME_LEN + i];
}

/* each touch point is x low, x high, y; default is the screen center */
void default_touch(uint32_t base)
{
    for (uint32_t t = 0; t < TOUCHES; t++)
    {
        save_data[base + TOUCH_DATA + t * 3] = 160;
        save_data[base + TOUCH_DATA + t * 3 + 1] = 0;
        save_data[base + TOUCH_DATA + t * 3 + 2] = 120;
    }
}

void default_name(void)
{
    for (uint32_t i = 0; i < NAME_LEN; i++)
        name_edit[i] = i < 7 ? "CONFIG "[i] : 0;
    name_edit[7] = '1' + config_count;
    name_len = 8;
}

void add_config(void)
{
    uint32_t base = config_base(config_count);
    default_map();
    for (uint32_t i = 0; i < NAME_LEN; i++)
        save_data[base + i] = name_edit[i];
    for (uint32_t i = 0; i < TARGETS; i++)
        save_data[base + NAME_LEN + i] = map[i];
    default_touch(base);
    current = config_count;
    config_count++;
}

void load_config(void)
{
    if (load(save_data, SAVE_SIZE) && save_data[0] == 'I' && save_data[1] == 'R' && save_data[2] == 3)
    {
        config_count = save_data[3];
        for (uint32_t i = 0; i < 4; i++)
            ip[i] = save_data[5 + i];
        use_config(save_data[4]);
        return;
    }
    if (load(save_data, V2_SIZE) && save_data[0] == 'I' && save_data[1] == 'R' && save_data[2] == 2)
    {
        /* configs grew: move them up, last one first */
        for (int c = MAX_CONFIGS - 1; c >= 0; c--)
        {
            for (int j = V2_CONFIG - 1; j >= 0; j--)
                save_data[config_base(c) + j] = save_data[HEADER + c * V2_CONFIG + j];
            for (uint32_t j = V2_CONFIG; j < TOUCH_DATA; j++)
                save_data[config_base(c) + j] = 0;
            default_touch(config_base(c));
        }
        config_count = save_data[3];
        for (uint32_t i = 0; i < 4; i++)
            ip[i] = save_data[5 + i];
        use_config(save_data[4]);
        return;
    }
    uint8_t old = load(save_data, OLD_SIZE) && save_data[0] == 'I' && save_data[1] == 'R';
    ip[0] = 192;
    ip[1] = 168;
    ip[2] = 1;
    ip[3] = 2;
    default_map();
    if (old)
    {
        for (uint32_t i = 0; i < 4; i++)
            ip[i] = save_data[2 + i];
        for (uint32_t i = 0; i < TOUCH_FIRST; i++)
            map[i] = save_data[6 + i];
    }
    default_name();
    for (uint32_t i = 0; i < NAME_LEN; i++)
        save_data[HEADER + i] = name_edit[i];
    config_count = 1;
    current = 0;
    for (uint32_t i = 0; i < TARGETS; i++)
        save_data[HEADER + NAME_LEN + i] = map[i];
    default_touch(HEADER);
}

void duplicate_config(uint8_t index)
{
    for (uint32_t i = 0; i < CONFIG_SIZE; i++)
        save_data[config_base(config_count) + i] = save_data[config_base(index) + i];
    config_sel = config_count;
    config_count++;
    write_file();
}

void delete_config(uint8_t index)
{
    for (uint32_t i = config_base(index); i < config_base(config_count - 1); i++)
        save_data[i] = save_data[i + CONFIG_SIZE];
    config_count--;
    if (current > index || current >= config_count)
        current--;
    use_config(current);
    write_file();
}

void make_host(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        if (ip[i] >= 100)
            host[n++] = '0' + ip[i] / 100;
        if (ip[i] >= 10)
            host[n++] = '0' + (ip[i] / 10) % 10;
        host[n++] = '0' + ip[i] % 10;
        if (i < 3)
            host[n++] = '.';
    }
    host[n] = 0;
}

void draw_name(uint8_t target, uint32_t x, uint32_t y, uint8_t color)
{
    for (uint32_t i = 0; i < 8; i++)
        drawchar(names[target * 8 + i], x + i * 4, y, color);
}

void draw_combo(uint8_t mask, uint32_t x, uint32_t y, uint8_t color)
{
    if (!mask)
    {
        drawstring("-", x, y, color);
        return;
    }
    uint8_t any = 0;
    for (uint32_t k = 0; k < 8; k++)
    {
        if (!(mask & (1 << k)))
            continue;
        if (any && x < 125)
        {
            drawchar('+', x, y, color);
            x += 4;
        }
        for (uint32_t i = 0; i < 3; i++)
        {
            uint8_t ch = keynames[k * 3 + i];
            if (ch != ' ' && x < 125)
            {
                drawchar(ch, x, y, color);
                x += 4;
            }
        }
        any = 1;
    }
}

void draw_config_name(uint8_t index, uint32_t x, uint32_t y, uint8_t color)
{
    for (uint32_t i = 0; i < NAME_LEN && save_data[config_base(index) + i]; i++)
        drawchar(save_data[config_base(index) + i], x + i * 4, y, color);
}

void draw_footer(uint8_t screen)
{
    if (status == 1)
        drawstring("CONNECT FAILED", 0, 58, 1);
    else if (status == 2)
        drawstring("SAVE FAILED", 0, 58, 1);
    else if (screen == ST_MAP && map_sel >= TOUCH_FIRST)
        drawstring("A:SET B:CLEAR SEL:POSITION", 0, 58, 1);
    else if (screen == ST_MAP)
        drawstring("A:SET B:CLEAR SEL:BACK", 0, 58, 1);
    else if (screen == ST_CONFIG && confirm)
        drawstring("START AGAIN:DELETE", 0, 58, 1);
    else if (screen == ST_CONFIG)
        drawstring("A:USE <:DUP >:NAME ST:DEL", 0, 58, 1);
    else
        drawstring("A:OPEN START:CONNECT", 0, 58, 1);
}

void draw_menu(void)
{
    drawstring("3DS INPUT REDIRECT", 0, 0, 1);
    for (uint32_t index = 0; index < ROWS_TOTAL; index++)
    {
        uint32_t y = 10 + index * 8;
        uint8_t color = index == selection ? 0 : 1;
        if (index == selection)
            fillrect(0, y, 128, 6, 1);
        if (index == ROW_IP)
        {
            drawstring("IP:", 0, y, color);
            make_host();
            drawstring(host, 16, y, color);
        }
        else if (index == ROW_GO)
            drawstring("CONNECT", 0, y, color);
        else if (index == ROW_MAP)
            drawstring("MAP", 0, y, color);
        else
        {
            drawstring("CONFIG", 0, y, color);
            draw_config_name(current, 28, y, color);
        }
    }
    draw_footer(ST_MENU);
}

void draw_map(void)
{
    draw_config_name(current, 0, 0, 1);
    if (map_sel < first)
        first = map_sel;
    if (map_sel >= first + VISIBLE)
        first = map_sel - VISIBLE + 1;
    for (uint32_t r = 0; r < VISIBLE; r++)
    {
        uint32_t index = first + r;
        uint32_t y = 8 + r * 6;
        uint8_t color = index == map_sel ? 0 : 1;
        if (index == map_sel)
            fillrect(0, y, 128, 6, 1);
        draw_name(index, 0, y, color);
        draw_combo(map[index], 36, y, color);
    }
    draw_footer(ST_MAP);
}

void draw_configs(void)
{
    drawstring("CONFIGS          B:BACK", 0, 0, 1);
    for (uint32_t index = 0; index <= config_count && index < MAX_CONFIGS; index++)
    {
        uint32_t y = 8 + index * 6;
        uint8_t color = index == config_sel ? 0 : 1;
        if (index == config_sel)
            fillrect(0, y, 128, 6, 1);
        if (index == config_count)
            drawstring("NEW CONFIG", 8, y, color);
        else
        {
            if (index == current)
                drawchar('*', 0, y, color);
            draw_config_name(index, 8, y, color);
        }
    }
    draw_footer(ST_CONFIG);
}

uint8_t key_char(uint8_t row, uint8_t col)
{
    uint8_t ch;
    if (row == 0)
        ch = "1234567890"[col];
    else if (row == 1)
        ch = "QWERTYUIOP"[col];
    else if (row == 2)
        ch = "ASDFGHJKL "[col];
    else
        ch = "ZXCVBNM.-_"[col];
    if (shift_on && ch >= 'A' && ch <= 'Z')
        ch += 32;
    return ch;
}

void draw_name_editor(void)
{
    if (name_new)
        drawstring("NEW CONFIG", 0, 0, 1);
    else
        drawstring("RENAME CONFIG", 0, 0, 1);
    drawrect(0, 8, 128, 9, 1);
    for (uint32_t i = 0; i < name_len; i++)
        drawchar(name_edit[i], 2 + i * 4, 10, 1);
    if (name_len < NAME_LEN)
        drawchar('_', 2 + name_len * 4, 10, 1);
    for (uint32_t r = 0; r < 4; r++)
        for (uint32_t c = 0; c < 10; c++)
        {
            uint32_t x = 3 + c * 12;
            uint32_t y = 20 + r * 7;
            uint8_t selected = key_row == r && key_col == c;
            if (selected)
                fillrect(x - 1, y - 1, 7, 8, 1);
            drawchar(key_char(r, c), x, y, selected ? 0 : 1);
        }
    for (uint32_t c = 0; c < 4; c++)
    {
        uint32_t x = 4 + c * 32;
        uint8_t selected = key_row == 4 && key_col == c;
        if (selected)
            fillrect(x - 1, 48, 14, 8, 1);
        uint8_t color = selected ? 0 : 1;
        if (c == 0)
            drawstring("SHF", x, 49, color);
        else if (c == 1)
            drawstring("SPC", x, 49, color);
        else if (c == 2)
            drawstring("DEL", x, 49, color);
        else
            drawstring("OK", x, 49, color);
    }
    drawstring("B:DEL START:OK SEL:CANCEL", 0, 58, 1);
}

void open_name(uint8_t is_new)
{
    name_new = is_new;
    if (is_new)
        default_name();
    else
    {
        name_len = 0;
        for (uint32_t i = 0; i < NAME_LEN; i++)
        {
            name_edit[i] = save_data[config_base(config_sel) + i];
            if (name_edit[i])
                name_len++;
        }
    }
    key_row = 0;
    key_col = 0;
    state = ST_NAME;
}

void type_char(uint8_t ch)
{
    if (name_len < NAME_LEN)
        name_edit[name_len++] = ch;
}

void erase_char(void)
{
    if (name_len)
        name_edit[--name_len] = 0;
}

void accept_name(void)
{
    if (!name_len)
        return;
    if (name_new)
        add_config();
    else
        for (uint32_t i = 0; i < NAME_LEN; i++)
            save_data[config_base(config_sel) + i] = name_edit[i];
    write_file();
    state = ST_CONFIG;
}

void draw_ip(void)
{
    drawstring("3DS IP ADDRESS", 0, 0, 1);
    for (uint32_t i = 0; i < 12; i++)
    {
        uint32_t x = 34 + i * 4 + (i / 3) * 4;
        if (i == cursor)
            fillrect(x, 24, 4, 6, 1);
        drawchar('0' + digits[i], x, 24, i == cursor ? 0 : 1);
        if (i == 2 || i == 5 || i == 8)
            drawchar('.', x + 4, 24, 1);
    }
    drawstring("ARROWS:CHANGE  A:OK", 0, 58, 1);
}

void draw_capture(void)
{
    drawstring("MAP", 0, 0, 1);
    draw_name(map_sel, 16, 0, 1);
    drawstring("HOLD A COMBO FOR 0.5S", 0, 16, 1);
    if (held)
    {
        draw_combo(held, 0, 28, 1);
        uint32_t ms = (uint32_t)gettime() - held_since;
        if (ms > HOLD_MS)
            ms = HOLD_MS;
        drawrect(0, 40, 128, 6, 1);
        fillrect(0, 40, ms * 128 / HOLD_MS, 6, 1);
    }
    else
        drawstring("WAIT 3S TO CANCEL", 0, 58, 1);
}

void open_ip(void)
{
    for (uint32_t i = 0; i < 4; i++)
    {
        digits[i * 3] = ip[i] / 100;
        digits[i * 3 + 1] = (ip[i] / 10) % 10;
        digits[i * 3 + 2] = ip[i] % 10;
    }
    cursor = 0;
    state = ST_IP;
}

void close_ip(void)
{
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t value = digits[i * 3] * 100 + digits[i * 3 + 1] * 10 + digits[i * 3 + 2];
        ip[i] = value > 255 ? 255 : value;
    }
    save_config();
    state = ST_MENU;
}

void connect_3ds(void)
{
    make_host();
    handle = netopen(NET_UDP, 0, PORT, host, 0);
    if (handle == 0xffffffff)
    {
        status = 1;
        return;
    }
    consumed = 0;
    wait_release = 1;
    state = ST_SEND;
}

uint8_t bits(uint8_t mask)
{
    uint8_t n = 0;
    for (uint32_t k = 0; k < 8; k++)
        if (mask & (1 << k))
            n++;
    return n;
}

/* A longer combo wins over the shorter ones that share a button with it. */
void resolve(uint8_t keys)
{
    consumed &= keys;
    for (uint32_t i = 0; i < TARGETS; i++)
        active[i] = map[i] && (keys & map[i]) == map[i];
    for (uint32_t i = 0; i < TARGETS; i++)
    {
        if (!active[i])
            continue;
        uint8_t size = bits(map[i]);
        if (size < 2 && (map[i] & consumed))
            active[i] = 0;
        for (uint32_t j = 0; j < TARGETS && active[i]; j++)
            if (map[j] && (keys & map[j]) == map[j] && (map[j] & map[i]) && bits(map[j]) > size)
                active[i] = 0;
    }
    for (uint32_t i = 0; i < TARGETS; i++)
        if (active[i] && bits(map[i]) > 1)
            consumed |= map[i];
}

/* a is -2..2: the C-stick is rotated 45 degrees */
uint8_t cstick_axis(int a)
{
    if (a <= -2)
        return 0;
    if (a == -1)
        return 38;
    if (a == 1)
        return 217;
    if (a >= 2)
        return 255;
    return 128;
}

void set_touch(uint32_t px, uint32_t py)
{
    uint32_t x = px * 0xfff / 320;
    uint32_t y = py * 0xfff / 240;
    packet[4] = x & 255;
    packet[5] = (x >> 8) | ((y & 15) << 4);
    packet[6] = y >> 4;
    packet[7] = 1;
}

void build_packet(void)
{
    uint32_t pad = 0xfff;
    for (uint32_t i = 0; i < 12; i++)
        if (active[i])
            pad &= ~(1 << i);

    uint32_t cx = 0x800, cy = 0x800, circle = 0x7ff7ff;
    if (active[19])
        cx -= 0x5d0;
    if (active[20])
        cx += 0x5d0;
    if (active[17])
        cy += 0x5d0;
    if (active[18])
        cy -= 0x5d0;
    if (cx != 0x800 || cy != 0x800)
        circle = (cy << 12) | cx;

    int rx = 0, ry = 0;
    if (active[23])
        rx--;
    if (active[24])
        rx++;
    if (active[21])
        ry++;
    if (active[22])
        ry--;

    for (uint32_t i = 0; i < 20; i++)
        packet[i] = 0;
    packet[0] = pad & 255;
    packet[1] = pad >> 8;
    packet[7] = 2; /* touch screen not pressed: 0x02000000 */
    packet[8] = circle & 255;
    packet[9] = (circle >> 8) & 255;
    packet[10] = (circle >> 16) & 255;
    packet[12] = 0x81;
    packet[13] = (active[13] ? 2 : 0) + (active[12] ? 4 : 0);
    packet[14] = cstick_axis(rx + ry);
    packet[15] = cstick_axis(ry - rx);
    packet[16] = (active[14] ? 1 : 0) + (active[15] ? 2 : 0) + (active[16] ? 4 : 0);
    for (uint32_t t = 0; t < TOUCHES; t++)
        if (active[TOUCH_FIRST + t])
        {
            uint32_t at = config_base(current) + TOUCH_DATA + t * 3;
            set_touch(save_data[at] + save_data[at + 1] * 256, save_data[at + 2]);
            break;
        }
}

void open_touch(void)
{
    uint32_t at = config_base(current) + TOUCH_DATA + (map_sel - TOUCH_FIRST) * 3;
    touch_x = save_data[at] + save_data[at + 1] * 256;
    touch_y = save_data[at + 2];
    make_host();
    handle = netopen(NET_UDP, 0, PORT, host, 0);
    for (uint32_t i = 0; i < TARGETS; i++)
        active[i] = 0;
    wait_release = 1;
    state = ST_TOUCH;
}

void close_touch(uint8_t keep)
{
    if (keep)
    {
        uint32_t at = config_base(current) + TOUCH_DATA + (map_sel - TOUCH_FIRST) * 3;
        save_data[at] = touch_x & 255;
        save_data[at + 1] = touch_x >> 8;
        save_data[at + 2] = touch_y;
        write_file();
    }
    if (handle != 0xffffffff)
    {
        build_packet(); /* release the test tap */
        netsend(handle, packet, 20);
        netclose(handle);
    }
    wait_release = 1;
    state = ST_MAP;
}

/* 320x240 scaled by 4/15 to 85x64, info on the right */
void draw_touch(uint8_t testing)
{
    int x = touch_x * 4 / 15;
    int y = touch_y * 4 / 15;
    drawrect(0, 0, 86, 64, 1);
    fillrect(x - 3, y, 7, 1, 1);
    fillrect(x, y - 3, 1, 7, 1);
    draw_name(map_sel, 90, 0, 1);
    drawstring("X", 90, 10, 1);
    drawnum(touch_x, 98, 10);
    drawstring("Y", 90, 18, 1);
    drawnum(touch_y, 98, 18);
    drawstring("A:SAVE", 90, 34, 1);
    drawstring("B:BACK", 90, 42, 1);
    drawstring("SEL:TEST", 90, 50, 1);
    if (testing)
        drawstring("TAPPING", 90, 58, 1);
}

/* the docs have no drawcircle: an outline is two fillcircles */
void draw_round(uint32_t x, uint32_t y, uint32_t r, uint8_t on)
{
    fillcircle(x, y, r, 1);
    if (!on)
        fillcircle(x, y, r - 1, 0);
}

void draw_face(uint8_t ch, uint32_t x, uint32_t y, uint8_t on)
{
    draw_round(x, y, 5, on);
    drawchar(ch, x - 1, y - 2, on ? 0 : 1);
}

void draw_key(uint32_t x, uint32_t y, uint32_t w, uint8_t on)
{
    if (on)
        fillrect(x, y, w, 7, 1);
}

/* up is the first of 4 targets in up, down, left, right order */
void draw_stick(uint32_t x, uint32_t y, uint32_t r, uint32_t dot, uint32_t reach, uint8_t up)
{
    draw_round(x, y, r, 0);
    if (active[up])
        y -= reach;
    if (active[up + 1])
        y += reach;
    if (active[up + 2])
        x -= reach;
    if (active[up + 3])
        x += reach;
    fillcircle(x, y, dot, 1);
}

/* 3 pixel chevron: tip at x,y; dx,dy point from the tip toward the arms */
void draw_arrow(uint32_t x, uint32_t y, int dx, int dy, uint8_t on)
{
    uint8_t color = on ? 0 : 1;
    setpixel(x, y, color);
    setpixel(x + dx + dy, y + dy + dx, color);
    setpixel(x + dx - dy, y + dy - dx, color);
}

void draw_send(void)
{
    for (uint32_t t = 0; t < TOUCHES; t++)
        if (active[TOUCH_FIRST + t])
        {
            draw_name(TOUCH_FIRST + t, 50, 11, 1);
            break;
        }
    drawstring("CONNECTED TO", 0, 0, 1);
    drawstring(host, 52, 0, 1);

    draw_key(0, 8, 9, active[12]);
    drawstring("ZL", 1, 9, active[12] ? 0 : 1);
    draw_key(12, 8, 5, active[9]);
    drawstring("L", 13, 9, active[9] ? 0 : 1);
    draw_key(111, 8, 5, active[8]);
    drawstring("R", 112, 9, active[8] ? 0 : 1);
    draw_key(119, 8, 9, active[13]);
    drawstring("ZR", 120, 9, active[13] ? 0 : 1);

    draw_stick(16, 26, 9, 3, 5, 17);
    draw_stick(91, 45, 4, 1, 3, 21);

    draw_round(16, 42, 4, active[6]);
    draw_round(16, 56, 4, active[7]);
    draw_round(9, 49, 4, active[5]);
    draw_round(23, 49, 4, active[4]);
    draw_arrow(16, 41, 0, 1, active[6]);
    draw_arrow(16, 57, 0, -1, active[7]);
    draw_arrow(8, 49, 1, 0, active[5]);
    draw_arrow(24, 49, -1, 0, active[4]);

    draw_face('X', 108, 23, active[10]);
    draw_face('B', 108, 39, active[1]);
    draw_face('Y', 100, 31, active[11]);
    draw_face('A', 116, 31, active[0]);

    draw_key(54, 20, 17, active[14]);
    drawstring("HOME", 55, 21, active[14] ? 0 : 1);
    draw_key(56, 30, 13, active[15]);
    drawstring("PWR", 57, 31, active[15] ? 0 : 1);
    draw_key(46, 40, 33, active[16]);
    drawstring("PWR LONG", 47, 41, active[16] ? 0 : 1);
    draw_key(38, 56, 25, active[2]);
    drawstring("SELECT", 39, 57, active[2] ? 0 : 1);
    draw_key(68, 56, 21, active[3]);
    drawstring("START", 69, 57, active[3] ? 0 : 1);
}

int main(void)
{
    if (!isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64))
        return 1;
    if (!isflagsupported(FLAG_KEYBOARD, 1))
        return 2;
    if (!isflagsupported(FLAG_NETWORK, 1))
        return 3;
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    flag(FLAG_AUDIO, AUDIO_BEEP);
    load_config();

    while (1)
    {
        uint8_t keys = getkey();
        if (wait_release)
        {
            if (keys)
                keys = 0;
            else
                wait_release = 0;
        }
        uint8_t pressed = keys & ~previous;
        if ((keys & KEY_DPAD) && (keys & KEY_DPAD) == (previous & KEY_DPAD))
        {
            repeat_count++;
            if (repeat_count > 10 && (repeat_count & 3) == 0)
                pressed |= keys & KEY_DPAD;
        }
        else
            repeat_count = 0;
        previous = keys;

        if (state == ST_MENU)
        {
            if (pressed)
                status = 0;
            if (pressed & KEY_UP)
                selection = selection ? selection - 1 : ROWS_TOTAL - 1;
            if (pressed & KEY_DOWN)
                selection = selection + 1 < ROWS_TOTAL ? selection + 1 : 0;
            if (pressed & KEY_A)
            {
                if (selection == ROW_IP)
                    open_ip();
                else if (selection == ROW_GO)
                    connect_3ds();
                else if (selection == ROW_MAP)
                {
                    map_sel = 0;
                    first = 0;
                    state = ST_MAP;
                }
                else
                {
                    config_sel = current;
                    confirm = 0;
                    state = ST_CONFIG;
                }
            }
            if (pressed & KEY_START)
                connect_3ds();
        }
        else if (state == ST_MAP)
        {
            if (pressed)
                status = 0;
            if (pressed & KEY_UP)
                map_sel = map_sel ? map_sel - 1 : TARGETS - 1;
            if (pressed & KEY_DOWN)
                map_sel = map_sel + 1 < TARGETS ? map_sel + 1 : 0;
            if (pressed & KEY_A)
            {
                state = ST_CAPTURE;
                held = 0;
                wait_release = 1;
                idle_since = gettime();
            }
            if (pressed & KEY_B)
            {
                map[map_sel] = 0;
                save_config();
            }
            if (pressed & KEY_SELECT)
            {
                if (map_sel >= TOUCH_FIRST)
                    open_touch();
                else
                    state = ST_MENU;
            }
        }
        else if (state == ST_TOUCH)
        {
            /* 1 pixel per tap, faster when held */
            int step = repeat_count > 10 ? 4 : ((pressed & KEY_DPAD) ? 1 : 0);
            if (keys & KEY_LEFT)
                touch_x -= step;
            if (keys & KEY_RIGHT)
                touch_x += step;
            if (keys & KEY_UP)
                touch_y -= step;
            if (keys & KEY_DOWN)
                touch_y += step;
            if (touch_x < 0)
                touch_x = 0;
            if (touch_x > 319)
                touch_x = 319;
            if (touch_y < 0)
                touch_y = 0;
            if (touch_y > 239)
                touch_y = 239;
            if (pressed & KEY_A)
                close_touch(1);
            else if (pressed & KEY_B)
                close_touch(0);
            else if (handle != 0xffffffff && (uint32_t)gettime() - last_send >= 50)
            {
                build_packet();
                if (keys & KEY_SELECT)
                    set_touch(touch_x, touch_y);
                netsend(handle, packet, 20);
                last_send = gettime();
            }
        }
        else if (state == ST_CONFIG)
        {
            uint8_t total = config_count < MAX_CONFIGS ? config_count + 1 : config_count;
            if (pressed)
                status = 0;
            if (pressed & ~KEY_START)
                confirm = 0;
            if (pressed & KEY_UP)
                config_sel = config_sel ? config_sel - 1 : total - 1;
            if (pressed & KEY_DOWN)
                config_sel = config_sel + 1 < total ? config_sel + 1 : 0;
            if (pressed & KEY_A)
            {
                if (config_sel == config_count)
                    open_name(1);
                else
                {
                    use_config(config_sel);
                    write_file();
                    state = ST_MENU;
                }
            }
            else if (config_sel < config_count)
            {
                if (pressed & KEY_RIGHT)
                    open_name(0);
                else if ((pressed & KEY_LEFT) && config_count < MAX_CONFIGS)
                    duplicate_config(config_sel);
                else if ((pressed & KEY_START) && config_count > 1)
                {
                    if (confirm)
                    {
                        delete_config(config_sel);
                        confirm = 0;
                    }
                    else
                        confirm = 1;
                }
            }
            if (pressed & KEY_B)
                state = ST_MENU;
        }
        else if (state == ST_NAME)
        {
            uint8_t last = key_row < 4 ? 9 : 3;
            if (pressed & KEY_LEFT)
                key_col = key_col ? key_col - 1 : last;
            if (pressed & KEY_RIGHT)
                key_col = key_col < last ? key_col + 1 : 0;
            if (pressed & KEY_UP)
                key_row = key_row ? key_row - 1 : 4;
            if (pressed & KEY_DOWN)
                key_row = key_row < 4 ? key_row + 1 : 0;
            if (key_row == 4 && key_col > 3)
                key_col = 3;
            if (pressed & KEY_B)
                erase_char();
            if (pressed & KEY_SELECT)
                state = ST_CONFIG;
            else if (pressed & KEY_START)
                accept_name();
            else if (pressed & KEY_A)
            {
                if (key_row < 4)
                    type_char(key_char(key_row, key_col));
                else if (key_col == 0)
                    shift_on = !shift_on;
                else if (key_col == 1)
                    type_char(' ');
                else if (key_col == 2)
                    erase_char();
                else
                    accept_name();
            }
        }
        else if (state == ST_IP)
        {
            if ((pressed & KEY_LEFT) && cursor)
                cursor--;
            if ((pressed & KEY_RIGHT) && cursor < 11)
                cursor++;
            if (pressed & KEY_UP)
                digits[cursor] = (digits[cursor] + 1) % 10;
            if (pressed & KEY_DOWN)
                digits[cursor] = (digits[cursor] + 9) % 10;
            if (pressed & (KEY_A | KEY_START))
                close_ip();
        }
        else if (state == ST_CAPTURE)
        {
            if (keys != held)
            {
                held = keys;
                held_since = gettime();
                idle_since = gettime();
            }
            else if (held && (uint32_t)gettime() - held_since >= HOLD_MS)
            {
                map[map_sel] = held;
                save_config();
                state = ST_MAP;
                wait_release = 1;
                beep(800, 100);
            }
            else if (!held && !wait_release && (uint32_t)gettime() - idle_since >= CANCEL_MS)
                state = ST_MAP;
        }
        else
        {
            /* No way back to the menu on purpose: every button goes to the 3DS. */
            resolve(keys);
            build_packet();
            if (pressed || (uint32_t)gettime() - last_send >= 50)
            {
                netsend(handle, packet, 20);
                last_send = gettime();
            }
        }

        if (state == ST_MENU)
            draw_menu();
        else if (state == ST_IP)
            draw_ip();
        else if (state == ST_CAPTURE)
            draw_capture();
        else if (state == ST_MAP)
            draw_map();
        else if (state == ST_TOUCH)
            draw_touch(keys & KEY_SELECT);
        else if (state == ST_CONFIG)
            draw_configs();
        else if (state == ST_NAME)
            draw_name_editor();
        else
            draw_send();
        refreshscreen();
        sleep(16);
    }
    return 0;
}

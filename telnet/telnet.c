/* Minimal mono Telnet client: 32x10 screen, Telnet negotiation and ANSI subset. */
#define COLS 32
#define ROWS 10
#define ST_EDIT 0
#define ST_CONNECTING 1
#define ST_TERM 2
#define MACRO_MAX_COUNT 8
#define MACRO_MAX_LEN 128
#define MACRO_LENGTHS_OFFSET 4
#define MACRO_DATA_OFFSET (MACRO_LENGTHS_OFFSET + MACRO_MAX_COUNT)
#define MACRO_LEGACY_SIZE (MACRO_DATA_OFFSET + MACRO_MAX_COUNT * MACRO_MAX_LEN)
#define CONNECTIONS_OFFSET MACRO_LEGACY_SIZE
#define CONNECTION_MAX_COUNT 8
#define CONNECTION_MAX_LEN 32
#define MACRO_SAVE_SIZE (CONNECTIONS_OFFSET + 1 + CONNECTION_MAX_COUNT * CONNECTION_MAX_LEN)
#define MACRO_SCREEN_KEYBOARD 0
#define MACRO_SCREEN_LIST 1
#define MACRO_SCREEN_EDIT 2
#define MACRO_STATUS_NONE 0
#define MACRO_STATUS_FULL 1
#define MACRO_STATUS_SAVE_FAILED 2
#define MACRO_STATUS_TX_FULL 3
#define TS_DATA 0
#define TS_IAC 1
#define TS_OPTION 2
#define TS_SB 3
#define TS_SB_IAC 4
#define ESC_NORMAL 0
#define ESC_START 1
#define ESC_CSI 2
#define ESC_CHARSET 3
#define ESC_OSC 4
#define ESC_OSC_ESC 5
#define ESC_STRING 6
#define ESC_STRING_ESC 7
#define SB_LINES 30
#define MACRO_STATUS_CONFIRM 4

uint8_t grid[COLS * ROWS];
uint8_t inverse[COLS * ROWS], inverse_mode;
uint8_t cursor_x, cursor_y, saved_x, saved_y;
uint8_t state, dirty, closed, previous, repeat_count;
uint8_t host_len, edit_pos, error_code;
uint8_t key_row, key_col, overlay, shift_on, ctrl_on, alt_on, symbol_page;
char host_text[32], host_name[33];
uint32_t remote_port, handle, connect_started;
uint8_t rx[128], tx[512];
uint32_t tx_len;
uint8_t macro_save[MACRO_SAVE_SIZE], macro_edit[MACRO_MAX_LEN];
uint8_t macro_count, macro_screen, macro_selection, macro_edit_len, macro_status;
uint8_t connection_count, connection_selection, connection_edit, connection_confirm;

uint8_t tel_state, tel_cmd, esc_state, csi_count;
uint32_t csi_params[4];
uint32_t csi_value;
uint8_t csi_have, csi_private, sb_len, sb_data[24];
uint8_t naws_sent, ttype_sent, naws_enabled, ttype_enabled;
uint8_t sb[SB_LINES * COLS], alt_save[COLS * ROWS];
uint8_t sb_count, sb_head, sb_view, sb_mode, alt_screen, alt_x, alt_y;
uint8_t no_wrap, cursor_hidden, local_echo, server_echo;
uint8_t macro_play, macro_play_index, macro_edit_index, macro_waiting;
uint32_t macro_pos, macro_wait_ms, macro_wait_started, render_len;
char render_buf[256];

void open_connection(void);

void sb_push(void)
{
    if (alt_screen)
        return;
    uint32_t base = (uint32_t)sb_head * COLS;
    for (uint32_t i = 0; i < COLS; i++)
        sb[base + i] = grid[i] + (inverse[i] ? 128 : 0);
    sb_head++;
    if (sb_head >= SB_LINES)
        sb_head = 0;
    if (sb_count < SB_LINES)
        sb_count++;
    if (sb_view && sb_view < sb_count)
        sb_view++;
}

void scroll_up(void)
{
    sb_push();
    for (uint32_t i = 0; i < COLS * (ROWS - 1); i++)
    {
        grid[i] = grid[i + COLS];
        inverse[i] = inverse[i + COLS];
    }
    for (uint32_t i = COLS * (ROWS - 1); i < COLS * ROWS; i++)
    {
        grid[i] = 0;
        inverse[i] = 0;
    }
}

void scroll_down(void)
{
    for (int i = COLS * (ROWS - 1); i >= COLS; i--)
    {
        grid[i] = grid[i - COLS];
        inverse[i] = inverse[i - COLS];
    }
    for (uint32_t i = 0; i < COLS; i++)
    {
        grid[i] = 0;
        inverse[i] = 0;
    }
}

void insert_lines(uint8_t count)
{
    if (count > ROWS - cursor_y)
        count = ROWS - cursor_y;
    for (int row = ROWS - 1; row >= cursor_y + count; row--)
        for (uint32_t col = 0; col < COLS; col++)
        {
            grid[row * COLS + col] = grid[(row - count) * COLS + col];
            inverse[row * COLS + col] = inverse[(row - count) * COLS + col];
        }
    for (uint32_t row = cursor_y; row < cursor_y + count; row++)
        for (uint32_t col = 0; col < COLS; col++)
        {
            grid[row * COLS + col] = 0;
            inverse[row * COLS + col] = 0;
        }
}

void delete_lines(uint8_t count)
{
    if (count > ROWS - cursor_y)
        count = ROWS - cursor_y;
    for (uint32_t row = cursor_y; row + count < ROWS; row++)
        for (uint32_t col = 0; col < COLS; col++)
        {
            grid[row * COLS + col] = grid[(row + count) * COLS + col];
            inverse[row * COLS + col] = inverse[(row + count) * COLS + col];
        }
    for (uint32_t row = ROWS - count; row < ROWS; row++)
        for (uint32_t col = 0; col < COLS; col++)
        {
            grid[row * COLS + col] = 0;
            inverse[row * COLS + col] = 0;
        }
}

void clear_grid(void)
{
    for (uint32_t i = 0; i < COLS * ROWS; i++)
    {
        grid[i] = 0;
        inverse[i] = 0;
    }
    cursor_x = 0;
    cursor_y = 0;
    dirty = 1;
}

void line_feed(void)
{
    if (cursor_y + 1 >= ROWS)
        scroll_up();
    else
        cursor_y++;
    dirty = 1;
}

void put_printable(uint8_t ch)
{
    if (ch < 32)
        return;
    if (ch > 126)
        ch = '?';
    if (cursor_x >= COLS)
    {
        if (no_wrap)
            cursor_x = COLS - 1;
        else
        {
            cursor_x = 0;
            line_feed();
        }
    }
    grid[cursor_y * COLS + cursor_x] = ch;
    inverse[cursor_y * COLS + cursor_x] = inverse_mode;
    cursor_x++;
    dirty = 1;
}

uint8_t param(uint8_t n, uint8_t fallback)
{
    if (n >= csi_count || csi_params[n] == 0)
        return fallback;
    return csi_params[n] > 255 ? 255 : csi_params[n];
}

void erase_line(uint8_t mode)
{
    uint32_t a = cursor_y * COLS;
    uint32_t from = 0, to = COLS;
    if (mode == 0)
        from = cursor_x;
    else if (mode == 1)
        to = cursor_x + 1;
    for (uint32_t i = from; i < to; i++)
    {
        grid[a + i] = 0;
        inverse[a + i] = 0;
    }
    dirty = 1;
}

void erase_display(uint8_t mode)
{
    if (mode == 2 || mode == 3)
    {
        for (uint32_t i = 0; i < COLS * ROWS; i++)
        {
            grid[i] = 0;
            inverse[i] = 0;
        }
        dirty = 1;
    }
    else if (mode == 0)
    {
        for (uint32_t i = cursor_y * COLS + cursor_x; i < COLS * ROWS; i++)
        {
            grid[i] = 0;
            inverse[i] = 0;
        }
        dirty = 1;
    }
    else if (mode == 1)
    {
        uint32_t end = (uint32_t)cursor_y * COLS + cursor_x + 1;
        for (uint32_t i = 0; i < end; i++)
        {
            grid[i] = 0;
            inverse[i] = 0;
        }
        dirty = 1;
    }
}

void csi_execute(uint8_t final)
{
    uint8_t n = param(0, 1);
    if (final == 'A')
        cursor_y = cursor_y > n ? cursor_y - n : 0;
    else if (final == 'B')
    {
        cursor_y += n;
        if (cursor_y >= ROWS)
            cursor_y = ROWS - 1;
    }
    else if (final == 'C')
    {
        cursor_x += n;
        if (cursor_x >= COLS)
            cursor_x = COLS - 1;
    }
    else if (final == 'D')
        cursor_x = cursor_x > n ? cursor_x - n : 0;
    else if (final == 'E')
    {
        cursor_y += n;
        if (cursor_y >= ROWS)
            cursor_y = ROWS - 1;
        cursor_x = 0;
    }
    else if (final == 'F')
    {
        cursor_y = cursor_y > n ? cursor_y - n : 0;
        cursor_x = 0;
    }
    else if (final == 'G' || final == '`')
    {
        n = param(0, 1);
        cursor_x = n > COLS ? COLS - 1 : n - 1;
    }
    else if (final == 'd')
    {
        n = param(0, 1);
        cursor_y = n > ROWS ? ROWS - 1 : n - 1;
    }
    else if (final == 'H' || final == 'f')
    {
        n = param(0, 1);
        cursor_y = n > ROWS ? ROWS - 1 : n - 1;
        n = param(1, 1);
        cursor_x = n > COLS ? COLS - 1 : n - 1;
    }
    else if (final == 'J')
        erase_display(param(0, 0));
    else if (final == 'K')
        erase_line(param(0, 0));
    else if (final == 'X')
    {
        for (uint32_t i = 0; i < n && cursor_x + i < COLS; i++)
        {
            grid[cursor_y * COLS + cursor_x + i] = 0;
            inverse[cursor_y * COLS + cursor_x + i] = 0;
        }
        dirty = 1;
    }
    else if (final == '@')
    {
        if (n > COLS)
            n = COLS;
        for (int i = COLS - 1; i >= cursor_x + n; i--)
        {
            grid[cursor_y * COLS + i] = grid[cursor_y * COLS + i - n];
            inverse[cursor_y * COLS + i] = inverse[cursor_y * COLS + i - n];
        }
        for (uint32_t i = cursor_x; i < COLS && i < cursor_x + n; i++)
        {
            grid[cursor_y * COLS + i] = 0;
            inverse[cursor_y * COLS + i] = 0;
        }
        dirty = 1;
    }
    else if (final == 'P')
    {
        for (uint32_t i = cursor_x; i < COLS; i++)
        {
            grid[cursor_y * COLS + i] = (i + n < COLS) ? grid[cursor_y * COLS + i + n] : 0;
            inverse[cursor_y * COLS + i] = (i + n < COLS) ? inverse[cursor_y * COLS + i + n] : 0;
        }
        dirty = 1;
    }
    else if (final == 'L')
    {
        insert_lines(n);
        dirty = 1;
    }
    else if (final == 'M')
    {
        delete_lines(n);
        dirty = 1;
    }
    else if (final == 'S')
    {
        for (uint32_t i = 0; i < n; i++)
            scroll_up();
        dirty = 1;
    }
    else if (final == 'T')
    {
        for (uint32_t i = 0; i < n; i++)
            scroll_down();
        dirty = 1;
    }
    else if (final == 's')
    {
        saved_x = cursor_x;
        saved_y = cursor_y;
    }
    else if (final == 'u')
    {
        cursor_x = saved_x;
        cursor_y = saved_y;
    }
    else if (final == 'm')
    {
        for (uint32_t i = 0; i < csi_count; i++)
        {
            if (csi_params[i] == 0 || csi_params[i] == 27)
                inverse_mode = 0;
            else if (csi_params[i] == 7)
                inverse_mode = 1;
        }
    }
    /* Other SGR styles and colors have no monochrome equivalent. */
    dirty = 1;
}

void alt_screen_set(uint8_t on)
{
    if (on == alt_screen)
        return;
    sb_mode = 0;
    sb_view = 0;
    if (on)
    {
        for (uint32_t i = 0; i < COLS * ROWS; i++)
        {
            alt_save[i] = grid[i] + (inverse[i] ? 128 : 0);
            grid[i] = 0;
            inverse[i] = 0;
        }
        alt_x = cursor_x;
        alt_y = cursor_y;
        cursor_x = 0;
        cursor_y = 0;
    }
    else
    {
        for (uint32_t i = 0; i < COLS * ROWS; i++)
        {
            grid[i] = alt_save[i] & 127;
            inverse[i] = alt_save[i] >= 128 ? 1 : 0;
        }
        cursor_x = alt_x;
        cursor_y = alt_y;
    }
    alt_screen = on;
    dirty = 1;
}

void private_mode(uint32_t mode, uint8_t on)
{
    if (mode == 25)
        cursor_hidden = on ? 0 : 1;
    else if (mode == 7)
        no_wrap = on ? 0 : 1;
    else if (mode == 47 || mode == 1047 || mode == 1049)
        alt_screen_set(on);
}

void term_byte(uint8_t ch)
{
    if (ch == 7)
    {
        beep(400, 50);
        return;
    }
    if (esc_state == ESC_CHARSET)
    {
        esc_state = ESC_NORMAL;
        return;
    }
    if (esc_state == ESC_OSC)
    {
        if (ch == 7)
            esc_state = ESC_NORMAL;
        else if (ch == 27)
            esc_state = ESC_OSC_ESC;
        return;
    }
    if (esc_state == ESC_OSC_ESC)
    {
        esc_state = ch == '\\' ? ESC_NORMAL : ESC_OSC;
        return;
    }
    if (esc_state == ESC_STRING)
    {
        if (ch == 27)
            esc_state = ESC_STRING_ESC;
        return;
    }
    if (esc_state == ESC_STRING_ESC)
    {
        esc_state = ch == '\\' ? ESC_NORMAL : ESC_STRING;
        return;
    }
    if (esc_state == ESC_START)
    {
        if (ch == '[')
        {
            esc_state = ESC_CSI;
            csi_count = 1;
            csi_value = 0;
            csi_have = 0;
            csi_private = 0;
            for (uint32_t i = 0; i < 4; i++)
                csi_params[i] = 0;
        }
        else if (ch == ']')
            esc_state = ESC_OSC;
        else if (ch == 'P' || ch == '^' || ch == '_')
            esc_state = ESC_STRING;
        else if (ch == '(' || ch == ')')
            esc_state = ESC_CHARSET;
        else
        {
            if (ch == '7')
            {
                saved_x = cursor_x;
                saved_y = cursor_y;
            }
            if (ch == '8')
            {
                cursor_x = saved_x;
                cursor_y = saved_y;
                dirty = 1;
            }
            if (ch == 'D')
                line_feed();
            if (ch == 'M')
            {
                if (cursor_y)
                    cursor_y--;
                else
                    scroll_down();
                dirty = 1;
            }
            if (ch == 'E')
            {
                cursor_x = 0;
                line_feed();
            }
            if (ch == 'c')
            {
                clear_grid();
                inverse_mode = 0;
                saved_x = 0;
                saved_y = 0;
            }
            esc_state = ESC_NORMAL;
        }
        return;
    }
    if (esc_state == ESC_CSI)
    {
        if (ch == '?' && csi_count == 1 && !csi_have)
        {
            csi_private = 1;
            return;
        }
        if (ch >= '0' && ch <= '9')
        {
            if (csi_value < 10000)
                csi_value = csi_value * 10 + ch - '0';
            csi_have = 1;
            return;
        }
        if (ch == ';')
        {
            if (csi_count <= 4)
                csi_params[csi_count - 1] = csi_have ? csi_value : 0;
            if (csi_count < 4)
                csi_count++;
            csi_value = 0;
            csi_have = 0;
            return;
        }
        if (ch >= 0x40 && ch <= 0x7e)
        {
            if (csi_count <= 4)
                csi_params[csi_count - 1] = csi_have ? csi_value : 0;
            if (csi_private)
            {
                if (ch == 'h' || ch == 'l')
                    for (uint32_t i = 0; i < csi_count; i++)
                        private_mode(csi_params[i], ch == 'h' ? 1 : 0);
            }
            else
                csi_execute(ch);
            esc_state = ESC_NORMAL;
        }
        else if (ch == 27)
            esc_state = ESC_START;
        return;
    }
    if (ch == 27)
    {
        esc_state = ESC_START;
        return;
    }
    if (ch == 13)
    {
        cursor_x = 0;
        dirty = 1;
        return;
    }
    if (ch == 10 || ch == 11 || ch == 12)
    {
        line_feed();
        return;
    }
    if (ch == 8 || ch == 127)
    {
        if (cursor_x)
            cursor_x--;
        dirty = 1;
        return;
    }
    if (ch == 9)
    {
        cursor_x = (cursor_x + 8) & 248;
        if (cursor_x >= COLS)
            cursor_x = COLS - 1;
        return;
    }
    put_printable(ch);
}

void queue_negotiation(uint8_t cmd, uint8_t opt)
{
    if (tx_len + 3 <= 512)
    {
        tx[tx_len++] = 255;
        tx[tx_len++] = cmd;
        tx[tx_len++] = opt;
    }
}

void handle_tel_option(uint8_t cmd, uint8_t opt)
{
    /* DO asks us for a local option; WILL announces a remote option. */
    if (cmd == 253)
    {
        if (opt == 24)
        {
            if (!ttype_enabled)
                queue_negotiation(251, opt);
            ttype_enabled = 1;
        }
        else if (opt == 31)
        {
            if (!naws_enabled)
                queue_negotiation(251, opt);
            naws_enabled = 1;
        }
        else
            queue_negotiation(252, opt);
    }
    else if (cmd == 251)
    {
        if (opt == 1)
            server_echo = 1;
        if (opt == 1 || opt == 3)
            queue_negotiation(253, opt);
        else
            queue_negotiation(254, opt);
    }
    else if (cmd == 252)
    {
        if (opt == 1)
            server_echo = 0;
    }
    else if (cmd == 254)
    {
        if (opt == 24)
        {
            ttype_enabled = 0;
            ttype_sent = 0;
        }
        if (opt == 31)
        {
            naws_enabled = 0;
            naws_sent = 0;
        }
    }
    /* WONT and DONT need no response. */
}

void parse_telnet(uint8_t ch)
{
    if (tel_state == TS_IAC)
    {
        if (ch == 255)
        {
            tel_state = TS_DATA;
            put_printable(255);
            return;
        }
        if (ch == 251 || ch == 252 || ch == 253 || ch == 254)
        {
            tel_cmd = ch;
            tel_state = TS_OPTION;
            return;
        }
        if (ch == 250)
        {
            tel_state = TS_SB;
            sb_len = 0;
            return;
        }
        tel_state = TS_DATA;
        return;
    }
    if (tel_state == TS_OPTION)
    {
        handle_tel_option(tel_cmd, ch);
        tel_state = TS_DATA;
        return;
    }
    if (tel_state == TS_SB)
    {
        if (ch == 255)
            tel_state = TS_SB_IAC;
        else if (sb_len < 23)
            sb_data[sb_len++] = ch;
        return;
    }
    if (tel_state == TS_SB_IAC)
    {
        if (ch == 240)
        {
            /* Respond to TTYPE SEND with terminal type VT100. */
            if (ttype_enabled && sb_len >= 2 && sb_data[0] == 24 && sb_data[1] == 1 && !ttype_sent)
            {
                uint8_t reply[11] = {255, 250, 24, 0, 'V', 'T', '1', '0', '0', 255, 240};
                for (uint32_t i = 0; i < 11 && tx_len < 501; i++)
                    tx[tx_len++] = reply[i];
                ttype_sent = 1;
            }
            tel_state = TS_DATA;
        }
        else
        {
            if (sb_len < 23)
                sb_data[sb_len++] = ch;
            tel_state = TS_SB;
        }
        return;
    }
    if (ch == 255)
    {
        tel_state = TS_IAC;
        return;
    }
    term_byte(ch);
}

void flush_tx(void)
{
    if (tx_len)
    {
        uint32_t sent = netsend(handle, tx, tx_len);
        if (sent != 0xffffffff && sent < tx_len)
        {
            for (uint32_t i = 0; i < tx_len - sent; i++)
                tx[i] = tx[i + sent];
            tx_len -= sent;
        }
        else
            tx_len = 0;
    }
}

void enqueue(uint8_t value)
{
    if (value == 13)
    {
        if (tx_len + 2 <= 512)
        {
            tx[tx_len++] = 13;
            tx[tx_len++] = 0;
        }
        return;
    }
    if (tx_len < 512)
        tx[tx_len++] = value;
}

void echo_local(uint8_t ch)
{
    if (!local_echo || server_echo)
        return;
    if (ch == 13)
    {
        term_byte(13);
        term_byte(10);
    }
    else if (ch == 8 || ch == 127)
    {
        term_byte(8);
        term_byte(' ');
        term_byte(8);
    }
    else if (ch >= 32 && ch < 127)
        term_byte(ch);
}

void draw_editor(void)
{
    fillrect(0, 0, 128, 64, 0);
    if (connection_edit == 1)
        drawstring("ADD CONNECTION", 0, 0, 1);
    else if (connection_edit == 2)
        drawstring("EDIT CONNECTION", 0, 0, 1);
    else
        drawstring("TELNET ADDRESS", 0, 0, 1);
    drawrect(0, 8, 128, 9, 1);
    uint32_t left = edit_pos > 29 ? edit_pos - 29 : 0;
    for (uint32_t i = left; i < host_len && i < left + 30; i++)
    {
        uint32_t x = 2 + (i - left) * 4;
        if (i == edit_pos)
            fillrect(x, 10, 4, 6, 1);
        drawchar(host_text[i], x, 10, i == edit_pos ? 0 : 1);
    }
    if (host_len < CONNECTION_MAX_LEN && host_len - left < 30)
        drawchar('_', 2 + (host_len - left) * 4, 10, 1);
    if (error_code == 1)
        drawstring("BAD ADDRESS/PORT", 0, 19, 1);
    else if (error_code == 2)
        drawstring("CONNECT FAILED", 0, 19, 1);
    else if (error_code == 3)
        drawstring("TIMEOUT", 0, 19, 1);
    else if (error_code == 4)
        drawstring("SAVE FAILED", 0, 19, 1);
    else if (connection_edit)
        drawstring("A:TYPE START:SAVE", 0, 19, 1);
    else
        drawstring("ARROWS:MOVE START:GO", 0, 19, 1);
    for (uint32_t r = 0; r < 4; r++)
        for (uint32_t c = 0; c < 10; c++)
        {
            uint32_t x = 3 + c * 12;
            uint32_t y = 27 + r * 7;
            if (key_row == r && key_col == c)
                fillrect(x - 1, y - 1, 7, 8, 1);
            uint8_t ch = editor_key(r, c);
            if (ch != ' ')
                drawchar(ch, x, y, (key_row == r && key_col == c) ? 0 : 1);
        }
    for (uint32_t c = 0; c < 6; c++)
    {
        uint32_t x = c * 20;
        uint8_t selected = key_row == 4 && key_col == c;
        if (selected)
            fillrect(x, 56, 18, 8, 1);
        uint8_t color = selected ? 0 : 1;
        if (c == 0)
            drawstring("SHF", x, 57, color);
        else if (c == 4)
            drawstring("SPC", x + 2, 57, color);
        else if (c == 5)
            drawstring("DEL", x + 2, 57, color);
        else
            drawchar(c == 1 ? '.' : c == 2 ? '-'
                                           : ':',
                     x + 7, 57, color);
    }
}

void show_connection(uint8_t index)
{
    uint32_t base = CONNECTIONS_OFFSET + 1 + (uint32_t)index * CONNECTION_MAX_LEN;
    host_len = 0;
    while (host_len < CONNECTION_MAX_LEN && macro_save[base + host_len])
    {
        host_text[host_len] = macro_save[base + host_len];
        host_len++;
    }
    edit_pos = host_len;
}

void reset_macros(void)
{
    for (uint32_t i = 0; i < MACRO_SAVE_SIZE; i++)
        macro_save[i] = 0;
    macro_save[0] = 'T';
    macro_save[1] = 'M';
    macro_save[2] = 2;
    macro_save[3] = 0;
    macro_count = 0;
}

void macro_append(uint8_t ch)
{
    uint32_t needed = alt_on ? 2 : 1;
    if (macro_edit_len + needed > MACRO_MAX_LEN)
    {
        macro_status = MACRO_STATUS_FULL;
        dirty = 1;
        return;
    }
    if (alt_on)
        macro_edit[macro_edit_len++] = 27;
    macro_edit[macro_edit_len++] = ch;
    macro_status = MACRO_STATUS_NONE;
    dirty = 1;
}

uint8_t last_is_wait(void)
{
    uint32_t i = 0, last = 0xffffffff;
    while (i < macro_edit_len)
    {
        if (macro_edit[i] == 255)
        {
            last = i;
            i += 2;
        }
        else
            i++;
    }
    if (last != 0xffffffff && last + 2 == macro_edit_len)
        return 1;
    return 0;
}

void macro_wait_append(void)
{
    if (last_is_wait())
    {
        uint32_t steps = macro_edit[macro_edit_len - 1] + 5;
        macro_edit[macro_edit_len - 1] = steps > 255 ? 255 : steps;
    }
    else if (macro_edit_len + 2 > MACRO_MAX_LEN)
    {
        macro_status = MACRO_STATUS_FULL;
        dirty = 1;
        return;
    }
    else
    {
        macro_edit[macro_edit_len++] = 255;
        macro_edit[macro_edit_len++] = 5;
    }
    macro_status = MACRO_STATUS_NONE;
    dirty = 1;
}

uint8_t macro_byte(uint32_t index, uint8_t from_edit, uint32_t i)
{
    if (from_edit)
        return macro_edit[i];
    return macro_save[MACRO_DATA_OFFSET + index * MACRO_MAX_LEN + i];
}

void render_put(uint8_t ch)
{
    if (render_len < sizeof(render_buf))
        render_buf[render_len++] = ch;
}

void render_macro(uint32_t index, uint8_t from_edit, uint32_t length)
{
    render_len = 0;
    for (uint32_t i = 0; i < length; i++)
    {
        uint8_t b = macro_byte(index, from_edit, i);
        if (b == 255 && i + 1 < length)
        {
            i++;
            uint32_t steps = macro_byte(index, from_edit, i);
            render_put('<');
            render_put('w');
            if (steps >= 100)
                render_put('0' + steps / 100);
            if (steps >= 10)
                render_put('0' + (steps / 10) % 10);
            render_put('0' + steps % 10);
            render_put('0');
            render_put('0');
            render_put('>');
        }
        else if (b == 13)
            render_put('>');
        else if (b >= 32 && b <= 126)
            render_put(b);
        else
            render_put('?');
    }
}

void load_macro_edit(uint8_t index)
{
    macro_edit_len = macro_save[MACRO_LENGTHS_OFFSET + index];
    for (uint32_t i = 0; i < macro_edit_len; i++)
        macro_edit[i] = macro_save[MACRO_DATA_OFFSET + (uint32_t)index * MACRO_MAX_LEN + i];
}

void load_macros(void)
{
    uint8_t loaded_new = load(macro_save, MACRO_SAVE_SIZE);
    if (!loaded_new)
    {
        for (uint32_t i = 0; i < MACRO_SAVE_SIZE; i++) macro_save[i] = 0;
        if (load(macro_save, MACRO_LEGACY_SIZE) && macro_save[0] == 'T' && macro_save[1] == 'M' && macro_save[2] == 1)
        {
            macro_save[2] = 2;
            macro_save[CONNECTIONS_OFFSET] = 0;
            macro_count = macro_save[3];
            connection_count = 0;
            save(macro_save, MACRO_SAVE_SIZE);
            return;
        }
    }
    if (macro_save[0] != 'T' || macro_save[1] != 'M' || macro_save[2] != 2 ||
        macro_save[3] > MACRO_MAX_COUNT)
    {
        reset_macros();
        return;
    }
    macro_count = macro_save[3];
    connection_count = macro_save[CONNECTIONS_OFFSET];
    if (connection_count > CONNECTION_MAX_COUNT)
    {
        reset_macros();
        connection_count = 0;
        return;
    }
    for (uint32_t i = 0; i < macro_count; i++)
        if (macro_save[MACRO_LENGTHS_OFFSET + i] > MACRO_MAX_LEN)
        {
            reset_macros();
            return;
        }
}

void save_macro(void)
{
    uint32_t slot = macro_edit_index == 255 ? macro_count : macro_edit_index;
    if (slot >= MACRO_MAX_COUNT)
    {
        macro_status = MACRO_STATUS_FULL;
        return;
    }
    macro_play = 0;
    macro_save[MACRO_LENGTHS_OFFSET + slot] = macro_edit_len;
    uint32_t data_at = MACRO_DATA_OFFSET + slot * MACRO_MAX_LEN;
    for (uint32_t i = 0; i < macro_edit_len; i++)
        macro_save[data_at + i] = macro_edit[i];
    if (slot == macro_count)
        macro_save[3] = macro_count + 1;
    if (save(macro_save, MACRO_SAVE_SIZE))
    {
        if (slot == macro_count)
            macro_count++;
        macro_selection = slot;
        macro_screen = MACRO_SCREEN_LIST;
        macro_status = MACRO_STATUS_NONE;
    }
    else
    {
        load_macros();
        macro_status = MACRO_STATUS_SAVE_FAILED;
    }
    dirty = 1;
}

void delete_macro(uint8_t index)
{
    macro_play = 0;
    for (uint32_t i = index; i + 1 < macro_count; i++)
    {
        macro_save[MACRO_LENGTHS_OFFSET + i] = macro_save[MACRO_LENGTHS_OFFSET + i + 1];
        for (uint32_t j = 0; j < MACRO_MAX_LEN; j++)
            macro_save[MACRO_DATA_OFFSET + i * MACRO_MAX_LEN + j] = macro_save[MACRO_DATA_OFFSET + (i + 1) * MACRO_MAX_LEN + j];
    }
    macro_save[MACRO_LENGTHS_OFFSET + macro_count - 1] = 0;
    macro_count--;
    macro_save[3] = macro_count;
    macro_status = MACRO_STATUS_NONE;
    if (!save(macro_save, MACRO_SAVE_SIZE))
    {
        load_macros();
        macro_status = MACRO_STATUS_SAVE_FAILED;
    }
}

void macro_step(void)
{
    if (!macro_play)
        return;
    uint32_t length = macro_save[MACRO_LENGTHS_OFFSET + macro_play_index];
    if (macro_waiting)
    {
        if ((uint32_t)gettime() - macro_wait_started < macro_wait_ms)
            return;
        macro_waiting = 0;
    }
    while (macro_pos < length)
    {
        uint8_t b = macro_byte(macro_play_index, 0, macro_pos);
        if (b == 255)
        {
            if (macro_pos + 1 < length)
            {
                macro_wait_ms = (uint32_t)macro_byte(macro_play_index, 0, macro_pos + 1) * 100;
                macro_wait_started = gettime();
                macro_pos += 2;
                macro_waiting = 1;
                return;
            }
            macro_pos++;
            continue;
        }
        if (tx_len + 2 > sizeof(tx))
            return;
        enqueue(b);
        macro_pos++;
    }
    macro_play = 0;
}

void execute_macro(uint8_t index)
{
    macro_play = 1;
    macro_play_index = index;
    macro_pos = 0;
    macro_waiting = 0;
    overlay = 0;
    macro_screen = MACRO_SCREEN_KEYBOARD;
    macro_status = MACRO_STATUS_NONE;
}

void draw_macro_list(void)
{
    fillrect(0, 0, 128, 64, 0);
    drawstring("MACROS", 0, 0, 1);
    if (macro_count == MACRO_MAX_COUNT)
        drawstring("FULL", 28, 0, 1);
    drawstring("A:RUN B:BACK", 80, 0, 1);
    uint32_t total = macro_count + (macro_count < MACRO_MAX_COUNT ? 1 : 0);
    uint32_t first = macro_selection > 7 ? macro_selection - 7 : 0;
    for (uint32_t row = 0; row < 8 && first + row < total; row++)
    {
        uint32_t index = first + row;
        uint32_t y = 8 + row * 6;
        uint8_t selected = index == macro_selection;
        uint8_t color = selected ? 0 : 1;
        if (selected)
            fillrect(0, y, 128, 6, 1);
        if (index == macro_count)
        {
            drawstring("Add macro", 0, y, color);
            continue;
        }
        uint32_t text_x;
        if (index >= 10)
        {
            drawchar('0' + index / 10, 0, y, color);
            drawchar('0' + index % 10, 4, y, color);
            drawchar(':', 8, y, color);
            text_x = 12;
        }
        else
        {
            drawchar('0' + index, 0, y, color);
            drawchar(':', 4, y, color);
            text_x = 8;
        }
        render_macro(index, 0, macro_save[MACRO_LENGTHS_OFFSET + index]);
        uint32_t shown = 0;
        while (shown < render_len &&
               text_x + shown * 4 < 128)
        {
            drawchar(render_buf[shown], text_x + shown * 4, y, color);
            shown++;
        }
        if (!shown)
            drawstring("(empty)", text_x, y, color);
    }
    if (macro_status == MACRO_STATUS_CONFIRM)
        drawstring("START AGAIN:DELETE", 0, 58, 1);
    else if (macro_status == MACRO_STATUS_SAVE_FAILED)
        drawstring("SAVE FAILED", 0, 58, 1);
    else
        drawstring("R:EDIT START:DEL", 0, 58, 1);
}

void draw_connections(void)
{
    fillrect(0, 0, 128, 64, 0);
    drawstring("CONNECTIONS", 0, 0, 1);
    drawstring("A:GO B:EDIT", 72, 0, 1);
    uint32_t total = connection_count < CONNECTION_MAX_COUNT ? connection_count + 1 : connection_count;
    uint32_t first = connection_selection > 7 ? connection_selection - 7 : 0;
    for (uint32_t row = 0; row < 8 && first + row < total; row++)
    {
        uint32_t index = first + row;
        uint32_t y = 8 + row * 6;
        uint8_t color = index == connection_selection ? 0 : 1;
        if (index == connection_selection) fillrect(0, y, 128, 6, 1);
        if (index == connection_count)
        {
            drawstring("Add connection", 0, y, color);
            continue;
        }
        drawchar('0' + index + 1, 0, y, color);
        drawchar(':', 4, y, color);
        uint32_t base = CONNECTIONS_OFFSET + 1 + index * CONNECTION_MAX_LEN;
        for (uint32_t c = 0; c < CONNECTION_MAX_LEN && c * 4 + 8 < 128; c++)
        {
            uint8_t ch = macro_save[base + c];
            if (!ch) break;
            drawchar(ch >= 32 && ch <= 126 ? ch : '?', 8 + c * 4, y, color);
        }
    }
    if (error_code == 1)
        drawstring("BAD ADDRESS/PORT", 0, 58, 1);
    else if (error_code == 2)
        drawstring("CONNECT FAILED", 0, 58, 1);
    else if (error_code == 3)
        drawstring("TIMEOUT", 0, 58, 1);
    else if (error_code == 4)
        drawstring("SAVE FAILED", 0, 58, 1);
    else if (connection_confirm)
        drawstring("START AGAIN:DELETE", 0, 58, 1);
    else
        drawstring("START:DELETE", 0, 58, 1);
}

void delete_connection(uint8_t index)
{
    for (uint32_t i = index; i + 1 < connection_count; i++)
        for (uint32_t j = 0; j < CONNECTION_MAX_LEN; j++)
            macro_save[CONNECTIONS_OFFSET + 1 + i * CONNECTION_MAX_LEN + j] = macro_save[CONNECTIONS_OFFSET + 1 + (i + 1) * CONNECTION_MAX_LEN + j];
    for (uint32_t j = 0; j < CONNECTION_MAX_LEN; j++)
        macro_save[CONNECTIONS_OFFSET + 1 + (connection_count - 1) * CONNECTION_MAX_LEN + j] = 0;
    connection_count--;
    macro_save[CONNECTIONS_OFFSET] = connection_count;
    if (!save(macro_save, MACRO_SAVE_SIZE))
    {
        load_macros();
        error_code = 4;
    }
}

void save_connection(void)
{
    if (!host_len)
    {
        error_code = 1;
        dirty = 1;
        return;
    }
    uint32_t slot = connection_edit == 1 ? connection_count : connection_selection;
    if (slot >= CONNECTION_MAX_COUNT) return;
    uint8_t old_count = connection_count;
    for (uint32_t i = 0; i < CONNECTION_MAX_LEN; i++)
        macro_save[CONNECTIONS_OFFSET + 1 + slot * CONNECTION_MAX_LEN + i] = i < host_len ? host_text[i] : 0;
    if (connection_edit == 1) connection_count++;
    macro_save[CONNECTIONS_OFFSET] = connection_count;
    macro_save[2] = 2;
    if (save(macro_save, MACRO_SAVE_SIZE))
    {
        connection_edit = 0;
        state = ST_EDIT;
        open_connection();
    }
    else
    {
        connection_count = old_count;
        macro_save[CONNECTIONS_OFFSET] = old_count;
        error_code = 4;
    }
}

void draw_keyboard(uint8_t editing)
{
    for (uint32_t r = 0; r < 4; r++)
        for (uint32_t c = 0; c < 10; c++)
        {
            uint32_t x = 4 + c * 12;
            uint32_t y = editing ? 14 + r * 7 : 9 + r * 7;
            uint8_t ch = overlay_char(r, c);
            uint8_t selected = key_row == r && key_col == c;
            if (selected)
                fillrect(x, y, 8, 7, 1);
            if (ch >= 32 && ch != ' ')
                drawchar(ch, x + 2, y, selected ? 0 : 1);
            else if (selected)
                drawchar('_', x + 2, y, 0);
        }
    for (uint32_t i = 0; i < (editing ? 18 : 20); i++)
    {
        uint32_t x = (i % 9) * 14;
        uint32_t y = editing ? 43 + (i / 9) * 10 : 38 + (i / 9) * 9;
        uint8_t active = (i == 0 && shift_on) || (i == 1 && ctrl_on) ||
                         (i == 2 && alt_on) || (i == 3 && symbol_page) ||
                         (i == 19 && local_echo);
        uint8_t selected = key_row >= 4 && key_col == (i % 9) && key_row - 4 == i / 9;
        if (selected || active)
            fillrect(x, y, 13, 8, 1);
        uint8_t color = selected || active ? 0 : 1;
        switch (i)
        {
        case 0:
            drawstring("SHF", x + 1, y + 1, color);
            break;
        case 1:
            drawstring("CTL", x + 1, y + 1, color);
            break;
        case 2:
            drawstring("ALT", x + 1, y + 1, color);
            break;
        case 3:
            drawstring("SYM", x + 1, y + 1, color);
            break;
        case 4:
            drawstring("SPC", x + 1, y + 1, color);
            break;
        case 5:
            drawstring("TAB", x + 1, y + 1, color);
            break;
        case 6:
            drawstring("ESC", x + 1, y + 1, color);
            break;
        case 7:
            drawstring("BSP", x + 1, y + 1, color);
            break;
        case 8:
            drawstring("ENT", x + 1, y + 1, color);
            break;
        case 9:
            drawstring("HOME", x, y + 1, color);
            break;
        case 10:
            drawstring("END", x + 1, y + 1, color);
            break;
        case 11:
            drawstring("PGUP", x, y + 1, color);
            break;
        case 12:
            drawstring("PGDN", x, y + 1, color);
            break;
        case 13:
            drawstring("F1", x + 1, y + 1, color);
            break;
        case 14:
            drawstring("F2", x + 1, y + 1, color);
            break;
        case 15:
            drawstring("F3", x + 1, y + 1, color);
            break;
        case 16:
            drawstring("F4", x + 1, y + 1, color);
            break;
        case 17:
            if (editing)
                drawstring("WAIT", x, y + 1, color);
            else
                drawstring("MAC", x, y + 1, color);
            break;
        case 18:
            drawstring("SCR", x + 1, y + 1, color);
            break;
        case 19:
            drawstring("ECH", x + 1, y + 1, color);
            break;
        }
    }
}

void send_nav_key(uint8_t key)
{
    enqueue(27); enqueue('[');
    if (key == 9) { enqueue('H'); }
    else if (key == 10) { enqueue('F'); }
    else if (key == 11) { enqueue('5'); enqueue('~'); }
    else if (key == 12) { enqueue('6'); enqueue('~'); }
    else if (key >= 13 && key <= 16) { enqueue('O'); enqueue('P' + key - 13); }
}

uint8_t last_col(void)
{
    if (key_row < 4)
        return 9;
    if (key_row == 6)
        return 1;
    return 8;
}

void select_bottom_button(uint8_t col, uint8_t row, uint8_t editing_macro)
{
    if (!row)
    {
        if (col == 0) shift_on = !shift_on;
        else if (col == 1) ctrl_on = !ctrl_on;
        else if (col == 2) alt_on = !alt_on;
        else if (col == 3) symbol_page = !symbol_page;
        else if (col == 4) { if (editing_macro) macro_append(' '); else send_data(' '); }
        else if (col == 5) { if (editing_macro) macro_append(9); else send_data(9); }
        else if (col == 6) { if (editing_macro) macro_append(27); else send_data(27); }
        else if (col == 7) { if (editing_macro) macro_append(8); else send_data(8); }
        else if (col == 8) { if (editing_macro) macro_append(13); else send_data(13); }
    }
    else if (row == 2)
    {
        if (col == 0)
        {
            overlay = 0;
            sb_mode = 1;
            sb_view = 0;
        }
        else if (col == 1)
            local_echo = !local_echo;
    }
    else
    {
        if (col <= 3)
        {
            uint8_t seq[4] = {27, '[', 0, 0};
            if (col == 0) seq[2] = 'H';
            else if (col == 1) seq[2] = 'F';
            else { seq[2] = col == 2 ? '5' : '6'; seq[3] = '~'; }
            if (editing_macro) { macro_append(seq[0]); macro_append(seq[1]); macro_append(seq[2]); if (seq[3]) macro_append(seq[3]); }
            else { enqueue(seq[0]); enqueue(seq[1]); enqueue(seq[2]); if (seq[3]) enqueue(seq[3]); }
        }
        else if (col <= 7)
        {
            if (editing_macro) { macro_append(27); macro_append('O'); macro_append('P' + col - 4); }
            else send_nav_key(13 + col - 4);
        }
        else if (col == 8)
        {
            if (!editing_macro)
            {
                macro_selection = 0;
                macro_status = MACRO_STATUS_NONE;
                macro_screen = MACRO_SCREEN_LIST;
            }
            else
                macro_wait_append();
        }
    }
    dirty = 1;
}

void draw_macro_editor(void)
{
    fillrect(0, 0, 128, 64, 0);
    if (macro_status == MACRO_STATUS_FULL)
        drawstring("MACRO FULL", 0, 0, 1);
    else if (macro_status == MACRO_STATUS_SAVE_FAILED)
        drawstring("SAVE FAILED", 0, 0, 1);
    else if (macro_edit_index == 255)
        drawstring("NEW MACRO", 0, 0, 1);
    else
        drawstring("EDIT MACRO", 0, 0, 1);
    drawstring("START:SAVE", 80, 0, 1);
    render_macro(0, 1, macro_edit_len);
    uint32_t first = render_len > 32 ? render_len - 32 : 0;
    for (uint32_t i = first; i < render_len; i++)
        drawchar(render_buf[i], (i - first) * 4, 6, 1);
    draw_keyboard(1);
}

void draw_scrollback(void)
{
    uint32_t oldest = (sb_head + SB_LINES - sb_count) % SB_LINES;
    fillrect(0, 0, 128, 64, 0);
    for (uint32_t r = 0; r < ROWS; r++)
    {
        uint32_t line = sb_count + r - sb_view;
        for (uint32_t c = 0; c < COLS; c++)
        {
            uint8_t ch, inv = 0;
            if (line < sb_count)
            {
                ch = sb[((oldest + line) % SB_LINES) * COLS + c];
                if (ch >= 128)
                {
                    ch -= 128;
                    inv = 1;
                }
            }
            else
            {
                ch = grid[(line - sb_count) * COLS + c];
                inv = inverse[(line - sb_count) * COLS + c];
            }
            if (!ch)
                continue;
            if (inv)
                fillrect(c * 4, r * 6, 4, 6, 1);
            drawchar(ch, c * 4, r * 6, inv ? 0 : 1);
        }
    }
    fillrect(104, 0, 24, 6, 1);
    drawchar('S', 106, 0, 0);
    drawchar('B', 110, 0, 0);
    drawchar('-', 114, 0, 0);
    drawchar('0' + sb_view / 10, 118, 0, 0);
    drawchar('0' + sb_view % 10, 122, 0, 0);
}

void draw_terminal(void)
{
    if (sb_mode)
    {
        draw_scrollback();
        return;
    }
    fillrect(0, 0, 128, 64, 0);
    for (uint32_t r = 0; r < ROWS; r++)
        for (uint32_t c = 0; c < COLS; c++)
            if (grid[r * COLS + c])
            {
                if (inverse[r * COLS + c])
                {
                    fillrect(c * 4, r * 6, 4, 6, 1);
                    drawchar(grid[r * COLS + c], c * 4, r * 6, 0);
                }
                else
                    drawchar(grid[r * COLS + c], c * 4, r * 6, 1);
            }
    if (!cursor_hidden)
    {
        uint32_t x = cursor_x < COLS ? cursor_x : COLS - 1;
        fillrect(x * 4, cursor_y * 6, 4, 6, 1);
        if (grid[cursor_y * COLS + x])
            drawchar(grid[cursor_y * COLS + x], x * 4, cursor_y * 6, inverse[cursor_y * COLS + x] ? 1 : 0);
    }
    if (ctrl_on)
        fillrect(124, 61, 3, 3, 1);
    if (alt_on)
        fillrect(118, 61, 3, 3, 1);
    if (overlay)
    {
        if (macro_screen == MACRO_SCREEN_LIST)
            draw_macro_list();
        else if (macro_screen == MACRO_SCREEN_EDIT)
            draw_macro_editor();
        else
        {
            fillrect(0, 0, 128, 64, 0);
            drawstring("SELECT:RETURN", 0, 0, 3);
            if (symbol_page)
                drawstring("SYMBOLS", 84, 0, 3);
            draw_keyboard(0);
        }
    }
}

void open_connection(void)
{
    uint32_t colon = 0xffffffff;
    for (uint32_t i = 0; i < host_len; i++)
        if (host_text[i] == ':')
            colon = i;
    uint32_t name_len = host_len;
    remote_port = 23;
    if (colon != 0xffffffff)
    {
        name_len = colon;
        remote_port = 0;
        if (colon + 1 >= host_len)
        {
            error_code = 1;
            dirty = 1;
            return;
        }
        for (uint32_t i = colon + 1; i < host_len; i++)
        {
            if (host_text[i] < '0' || host_text[i] > '9')
            {
                error_code = 1;
                dirty = 1;
                return;
            }
            remote_port = remote_port * 10 + host_text[i] - '0';
            if (remote_port > 65535)
            {
                error_code = 1;
                dirty = 1;
                return;
            }
        }
        if (!remote_port)
        {
            error_code = 1;
            dirty = 1;
            return;
        }
    }
    if (!name_len || name_len >= sizeof(host_name))
    {
        error_code = 1;
        dirty = 1;
        return;
    }
    for (uint32_t i = 0; i < name_len; i++)
        host_name[i] = host_text[i];
    host_name[name_len] = 0;
    handle = netopen(NET_TCP, 0, remote_port, host_name, 0);
    if (handle == 0xffffffff)
    {
        error_code = 2;
        dirty = 1;
        return;
    }
    connect_started = gettime();
    state = ST_CONNECTING;
}

uint8_t editor_key(uint8_t row, uint8_t col)
{
    if (row == 0)
        return "1234567890"[col];
    if (row == 1)
        return "QWERTYUIOP"[col];
    if (row == 2)
        return "ASDFGHJKL "[col];
    if (row == 3)
        return "ZXCVBNM.-:"[col];
    return 0;
}

void add_editor(uint8_t ch)
{
    if (host_len < CONNECTION_MAX_LEN)
    {
        for (uint32_t i = host_len; i > edit_pos; i--)
            host_text[i] = host_text[i - 1];
        host_text[edit_pos++] = ch;
        host_len++;
    }
    error_code = 0;
    dirty = 1;
}

void send_data(uint8_t ch)
{
    if (ch == 255)
    {
        enqueue(255);
        enqueue(255);
    }
    else if (ctrl_on)
    {
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 1;
        else if (ch == ' ' || ch == '@') ch = 0;
        else if (ch == '[') ch = 27;
        else if (ch == '\\') ch = 28;
        else if (ch == ']') ch = 29;
        else if (ch == '^') ch = 30;
        else if (ch == '_') ch = 31;
        else if (ch == '?') ch = 127;
        enqueue(ch);
    }
    else if (alt_on)
    {
        enqueue(27);
        enqueue(ch);
    }
    else
    {
        enqueue(ch);
        echo_local(ch);
    }
}

void send_arrow(uint8_t final)
{
    enqueue(27);
    enqueue('[');
    if (ctrl_on || alt_on)
    {
        enqueue('1');
        enqueue(';');
        enqueue('1' + (alt_on ? 2 : 0) + (ctrl_on ? 4 : 0));
    }
    enqueue(final);
}

void send_control_key(uint8_t key)
{
    if (key == KEY_UP)
        send_arrow('A');
    else if (key == KEY_DOWN)
        send_arrow('B');
    else if (key == KEY_RIGHT)
        send_arrow('C');
    else if (key == KEY_LEFT)
        send_arrow('D');
    else if (key == KEY_A)
    {
        enqueue(13);
        echo_local(13);
    }
    else if (key == KEY_B)
        enqueue(27);
    else if (key == KEY_SELECT)
    {
        overlay = !overlay;
        dirty = 1;
    }
}

uint8_t overlay_char(uint8_t row, uint8_t col)
{
    uint8_t ch = 0;
    if (!symbol_page)
    {
        if (row == 0)
            ch = shift_on ? "!@#$%^&*()"[col] : "1234567890"[col];
        else if (row == 1)
            ch = "QWERTYUIOP"[col];
        else if (row == 2)
            ch = "ASDFGHJKL "[col];
        else if (row == 3)
            ch = "ZXCVBNM   "[col];
    }
    else
    {
        if (row == 0)
            ch = "!@#$%^&*()"[col];
        else if (row == 1)
            ch = "[]{}<>?/\\ "[col];
        else if (row == 2)
            ch = ";:'\"=+-_  "[col];
        else if (row == 3)
            ch = "`~.,|%    "[col];
    }
    if (ch >= 'a' && ch <= 'z' && shift_on)
        ch -= 32;
    if (ch >= 'A' && ch <= 'Z' && !shift_on)
        ch += 32;
    return ch;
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
    flag(FLAG_NETWORK, 1);
    load_macros();
    connection_selection = 0;
    state = ST_EDIT;
    dirty = 1;

    while (1)
    {
        uint8_t keys = getkey();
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

        if (state == ST_EDIT)
        {
            if (!connection_edit)
            {
                uint32_t total = connection_count < CONNECTION_MAX_COUNT ? connection_count + 1 : connection_count;
                if (pressed)
                    error_code = 0;
                if (pressed & ~KEY_START)
                    connection_confirm = 0;
                if ((pressed & KEY_START) && connection_selection < connection_count)
                {
                    if (connection_confirm)
                    {
                        delete_connection(connection_selection);
                        connection_confirm = 0;
                    }
                    else
                        connection_confirm = 1;
                }
                if ((pressed & KEY_UP) && connection_selection) connection_selection--;
                if ((pressed & KEY_DOWN) && connection_selection + 1 < total) connection_selection++;
                if (pressed & KEY_B)
                {
                    if (connection_selection < connection_count)
                    {
                        show_connection(connection_selection);
                        connection_edit = 2;
                    }
                }
                if (pressed & KEY_A)
                {
                    if (connection_selection < connection_count)
                    {
                        show_connection(connection_selection);
                        open_connection();
                    }
                    else if (connection_count < CONNECTION_MAX_COUNT)
                    {
                        host_len = 0; edit_pos = 0; connection_edit = 1; error_code = 0;
                        key_row = 0; key_col = 0;
                    }
                }
                dirty = 1;
                if (connection_edit)
                    draw_editor();
                else
                    draw_connections();
                refreshscreen();
                dirty = 0;
                sleep(16);
                continue;
            }
            if (pressed & KEY_LEFT)
            {
                key_col = key_col ? key_col - 1 : (key_row == 4 ? 5 : 9);
                dirty = 1;
            }
            if (pressed & KEY_RIGHT)
            {
                key_col = key_col < (key_row == 4 ? 5 : 9) ? key_col + 1 : 0;
                dirty = 1;
            }
            if (pressed & KEY_UP)
            {
                key_row = key_row ? key_row - 1 : 4;
                if (key_row == 4 && key_col > 5) key_col = 5;
                else if (key_row < 4 && key_col > 9) key_col = 9;
                dirty = 1;
            }
            if (pressed & KEY_DOWN)
            {
                key_row = key_row < 4 ? key_row + 1 : 0;
                if (key_row == 4 && key_col > 5) key_col = 5;
                dirty = 1;
            }
            if (key_row == 4 && key_col > 5) key_col = 5;
            if (pressed & KEY_A)
            {
                if (key_row < 4)
                {
                    uint8_t ch = editor_key(key_row, key_col);
                    if (key_row == 1)
                        ch = "QWERTYUIOP"[key_col];
                    else if (key_row == 2)
                        ch = "ASDFGHJKL "[key_col];
                    else if (key_row == 3)
                        ch = "ZXCVBNM.-:"[key_col];
                    if (key_row == 0 && shift_on)
                        ch = "!@#$%^&*()"[key_col];
                    if (key_row > 0 && key_row < 4 && !shift_on && ch >= 'A' && ch <= 'Z')
                        ch += 32;
                    add_editor(ch);
                }
                else if (key_col == 0)
                {
                    shift_on = !shift_on;
                    dirty = 1;
                }
                else if (key_col == 1)
                    add_editor('.');
                else if (key_col == 2)
                    add_editor('-');
                else if (key_col == 3)
                    add_editor(':');
                else if (key_col == 4)
                    add_editor(' ');
                else if (edit_pos)
                {
                    edit_pos--;
                    for (uint32_t i = edit_pos; i + 1 < host_len; i++)
                        host_text[i] = host_text[i + 1];
                    host_len--;
                    dirty = 1;
                }
            }
            if (pressed & KEY_B)
            {
                if (edit_pos)
                {
                    edit_pos--;
                    for (uint32_t i = edit_pos; i + 1 < host_len; i++)
                        host_text[i] = host_text[i + 1];
                    host_len--;
                }
                dirty = 1;
            }
            if (pressed & KEY_START)
            {
                if (connection_edit == 1) save_connection();
                else if (connection_edit == 2) save_connection();
            }
            if (pressed & KEY_SELECT)
            {
                if (connection_edit) { connection_edit = 0; error_code = 0; }
            }
            if (dirty)
            {
                draw_editor();
                refreshscreen();
                dirty = 0;
            }
        }
        else if (state == ST_CONNECTING)
        {
            uint32_t status = netstatus(handle);
            if (pressed & (KEY_START | KEY_B))
            {
                netclose(handle);
                state = ST_EDIT;
                dirty = 1;
            }
            else if (status == NET_CONNECTED)
            {
                clear_grid();
                state = ST_TERM;
                closed = 0;
                tel_state = TS_DATA;
                esc_state = ESC_NORMAL;
                naws_sent = 0;
                ttype_sent = 0;
                naws_enabled = 0;
                ttype_enabled = 0;
                server_echo = 0;
                no_wrap = 0;
                cursor_hidden = 0;
                alt_screen = 0;
                inverse_mode = 0;
                sb_count = 0;
                sb_head = 0;
                sb_view = 0;
                sb_mode = 0;
                macro_play = 0;
                tx_len = 0;
                dirty = 1;
            }
            else if (status == NET_CLOSED || (uint32_t)gettime() - connect_started > 10000)
            {
                netclose(handle);
                error_code = status == NET_CLOSED ? 2 : 3;
                state = ST_EDIT;
                dirty = 1;
            }
            if (state == ST_CONNECTING)
            {
                fillrect(0, 0, 128, 64, 0);
                drawstring("CONNECTING...", 0, 0, 1);
                drawstring("B:CANCEL", 0, 8, 1);
                refreshscreen();
            }
        }
        else
        {
            /* NAWS (32x10) is sent once after connection. */
            if (naws_enabled && !naws_sent)
            {
                enqueue(255);
                enqueue(250);
                enqueue(31);
                enqueue(0);
                enqueue(32);
                enqueue(0);
                enqueue(10);
                enqueue(255);
                enqueue(240);
                naws_sent = 1;
            }
            uint32_t available = netavail(handle);
            if (available > sizeof(rx))
                available = sizeof(rx);
            if (available)
            {
                uint32_t count = netrecv(handle, rx, available);
                if (count != 0xffffffff)
                    for (uint32_t i = 0; i < count; i++)
                        parse_telnet(rx[i]);
            }
            macro_step();
            flush_tx();

            if (netstatus(handle) == NET_CLOSED && netavail(handle) == 0 && !closed)
            {
                closed = 1;
                macro_play = 0;
                for (uint32_t i = 0; i < 16; i++)
                    put_printable("[closed] A:retry"[i]);
            }

            if (sb_mode)
            {
                if (pressed & KEY_UP)
                {
                    if (sb_view < sb_count)
                        sb_view++;
                    dirty = 1;
                }
                if (pressed & KEY_DOWN)
                {
                    if (sb_view)
                        sb_view--;
                    dirty = 1;
                }
                if (pressed & KEY_LEFT)
                {
                    sb_view = sb_view + ROWS < sb_count ? sb_view + ROWS : sb_count;
                    dirty = 1;
                }
                if (pressed & KEY_RIGHT)
                {
                    sb_view = sb_view > ROWS ? sb_view - ROWS : 0;
                    dirty = 1;
                }
                if (pressed & (KEY_A | KEY_B | KEY_START | KEY_SELECT))
                {
                    sb_mode = 0;
                    sb_view = 0;
                    dirty = 1;
                }
            }
            else if (overlay)
            {
                if (macro_screen == MACRO_SCREEN_LIST)
                {
                    uint32_t total = macro_count + (macro_count < MACRO_MAX_COUNT ? 1 : 0);
                    if ((pressed & ~KEY_START) && macro_status == MACRO_STATUS_CONFIRM)
                        macro_status = MACRO_STATUS_NONE;
                    if (pressed & KEY_UP)
                    {
                        if (macro_selection)
                            macro_selection--;
                        dirty = 1;
                    }
                    if (pressed & KEY_DOWN)
                    {
                        if (macro_selection + 1 < total)
                            macro_selection++;
                        dirty = 1;
                    }
                    if (pressed & KEY_RIGHT)
                    {
                        if (macro_selection < macro_count)
                        {
                            load_macro_edit(macro_selection);
                            macro_edit_index = macro_selection;
                            macro_status = MACRO_STATUS_NONE;
                            macro_screen = MACRO_SCREEN_EDIT;
                            key_row = 0;
                            key_col = 0;
                        }
                        dirty = 1;
                    }
                    if (pressed & KEY_START)
                    {
                        if (macro_selection < macro_count)
                        {
                            if (macro_status == MACRO_STATUS_CONFIRM)
                                delete_macro(macro_selection);
                            else
                                macro_status = MACRO_STATUS_CONFIRM;
                        }
                        dirty = 1;
                    }
                    if (pressed & KEY_B)
                    {
                        macro_screen = MACRO_SCREEN_KEYBOARD;
                        macro_status = MACRO_STATUS_NONE;
                        key_row = 4;
                        key_col = 8;
                        dirty = 1;
                    }
                    if (pressed & KEY_SELECT)
                    {
                        overlay = 0;
                        macro_screen = MACRO_SCREEN_KEYBOARD;
                        dirty = 1;
                    }
                    if (pressed & KEY_A)
                    {
                        if (macro_selection < macro_count)
                            execute_macro(macro_selection);
                        else if (macro_count < MACRO_MAX_COUNT)
                        {
                            macro_edit_index = 255;
                            macro_edit_len = 0;
                            macro_status = MACRO_STATUS_NONE;
                            macro_screen = MACRO_SCREEN_EDIT;
                            key_row = 0;
                            key_col = 0;
                        }
                        dirty = 1;
                    }
                }
                else if (macro_screen == MACRO_SCREEN_EDIT)
                {
                    if (pressed & KEY_LEFT)
                    {
                        key_col = key_col ? key_col - 1 : (key_row < 4 ? 9 : 8);
                        dirty = 1;
                    }
                    if (pressed & KEY_RIGHT)
                    {
                        key_col = key_col < (key_row < 4 ? 9 : 8) ? key_col + 1 : 0;
                        dirty = 1;
                    }
                    if (pressed & KEY_UP)
                    {
                        key_row = key_row ? key_row - 1 : 5;
                        if (key_row < 4 && key_col > 9) key_col = 9;
                        dirty = 1;
                    }
                    if (pressed & KEY_DOWN)
                    {
                        key_row = key_row < 5 ? key_row + 1 : 0;
                        if (key_row >= 4 && key_col > 8) key_col = 8;
                        dirty = 1;
                    }
                    if (pressed & KEY_B)
                    {
                        if (macro_edit_len)
                            macro_edit_len -= last_is_wait() ? 2 : 1;
                        macro_status = MACRO_STATUS_NONE;
                        dirty = 1;
                    }
                    if (pressed & KEY_SELECT)
                    {
                        macro_screen = MACRO_SCREEN_LIST;
                        macro_status = MACRO_STATUS_NONE;
                        dirty = 1;
                    }
                    if (pressed & KEY_START)
                        save_macro();
                    if (pressed & KEY_A)
                    {
                        if (key_row < 4)
                        {
                            uint8_t ch = overlay_char(key_row, key_col);
                            if (ch)
                                macro_append(ch);
                        }
                        else
                            select_bottom_button(key_col, key_row - 4, 1);
                        dirty = 1;
                    }
                }
                else
                {
                    if (pressed & KEY_SELECT)
                    {
                        overlay = 0;
                        dirty = 1;
                    }
                    if (pressed & KEY_LEFT)
                    {
                        key_col = key_col ? key_col - 1 : last_col();
                        dirty = 1;
                    }
                    if (pressed & KEY_RIGHT)
                    {
                        key_col = key_col < last_col() ? key_col + 1 : 0;
                        dirty = 1;
                    }
                    if (pressed & KEY_UP)
                    {
                        key_row = key_row ? key_row - 1 : 6;
                        if (key_col > last_col()) key_col = last_col();
                        dirty = 1;
                    }
                    if (pressed & KEY_DOWN)
                    {
                        key_row = key_row < 6 ? key_row + 1 : 0;
                        if (key_col > last_col()) key_col = last_col();
                        dirty = 1;
                    }
                    if (pressed & KEY_B)
                        enqueue(27);
                    if (pressed & KEY_A)
                    {
                        if (key_row < 4)
                        {
                            uint8_t ch = overlay_char(key_row, key_col);
                            if (ch)
                                send_data(ch);
                        }
                        else
                            select_bottom_button(key_col, key_row - 4, 0);
                        dirty = 1;
                    }
                    if (pressed & KEY_START)
                    {
                        netclose(handle);
                        state = ST_EDIT;
                        error_code = 0;
                        overlay = 0;
                        draw_connections();
                        refreshscreen();
                        dirty = 0;
                    }
                }
            }
            else
            {
                if (pressed & KEY_SELECT)
                {
                    overlay = 1;
                    key_row = 0;
                    key_col = 0;
                    dirty = 1;
                }
                if (pressed & KEY_UP)
                    send_control_key(KEY_UP);
                if (pressed & KEY_DOWN)
                    send_control_key(KEY_DOWN);
                if (pressed & KEY_LEFT)
                    send_control_key(KEY_LEFT);
                if (pressed & KEY_RIGHT)
                    send_control_key(KEY_RIGHT);
                if (pressed & KEY_A)
                {
                    if (closed)
                    {
                        netclose(handle);
                        state = ST_EDIT;
                        open_connection();
                    }
                    else
                        send_control_key(KEY_A);
                }
                if (pressed & KEY_B)
                    send_control_key(KEY_B);
                if (pressed & KEY_START)
                {
                    netclose(handle);
                    state = ST_EDIT;
                    error_code = 0;
                    draw_connections();
                    refreshscreen();
                    dirty = 0;
                }
            }
            flush_tx();
            if (dirty)
            {
                draw_terminal();
                refreshscreen();
                dirty = 0;
            }
        }
        sleep(16);
    }
    return 0;
}

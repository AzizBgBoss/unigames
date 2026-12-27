/*
 * File manager with text and hex editors, 128x64 mono.
 * List: A open, B up, Left/Right page, Select actions.
 * Editors work on a temp copy (name.tm~) until you save.
 */
#define NAME_CAP 64
#define PATH_CAP 256
#define ROWS 8
#define MAX_ENTRIES 128
#define IO_SIZE 1024
#define LINE_CAP 128
#define VIEW_COLS 32

#define M_TEXT 0
#define M_HEX 1
#define M_NEW_FILE 2
#define M_NEW_DIR 3
#define M_RENAME 4
#define M_COPY 5
#define M_MOVE 6
#define M_DELETE 7
#define M_PASTE_HERE 8
#define M_INSERT_LINE 9
#define M_DELETE_LINE 10
#define M_SAVE 11
#define M_SAVE_EXIT 12
#define M_EXIT 13
#define M_COPY_BYTE 14
#define M_PASTE_BYTE 15
#define M_INSERT_BYTE 16
#define M_DELETE_BYTE 17

/* messages above the fslasterror() range */
#define E_TEMP 20
#define E_LONG 21
#define E_BINARY 22
#define E_NAME 23
#define E_FOLDER_COPY 24

char cur[PATH_CAP], full[PATH_CAP], dst[PATH_CAP], clip[PATH_CAP];
char work[PATH_CAP], work2[PATH_CAP];
char found[PATH_CAP];
char names[ROWS * NAME_CAP];
uint8_t types[ROWS];
char kb[LINE_CAP], ins[LINE_CAP + 2];
char view[ROWS * VIEW_COLS];
uint8_t io[IO_SIZE], hexbuf[64], stat_out[4], menu_items[8];
uint8_t kb_len, previous, repeat_count, err, clip_move, dirty, byte_clip;
uint32_t total, sel, sel_start, sel_end, sel_next, line_total;
uint8_t truncated;

uint8_t poll_key(void)
{
    uint8_t keys = getkey();
    uint8_t pressed = keys & ~previous;
    if ((keys & KEY_DPAD) && keys == previous)
    {
        repeat_count++;
        if (repeat_count > 15)
        {
            repeat_count = 12;
            pressed = keys & KEY_DPAD;
        }
    }
    else
        repeat_count = 0;
    previous = keys;
    sleep(16);
    return pressed;
}

uint8_t wait_key(void)
{
    uint8_t pressed = 0;
    while (!pressed)
        pressed = poll_key();
    return pressed;
}

uint8_t fail(void)
{
    err = fslasterror();
    return 0;
}

void show_error(void)
{
    fillrect(0, 0, 128, 64, 0);
    drawstring("ERROR", 0, 0, 1);
    if (err == FS_ERR_INVALID_HANDLE)
        drawstring("Invalid file handle", 0, 16, 1);
    else if (err == FS_ERR_BAD_ARGUMENT)
        drawstring("Bad name or argument", 0, 16, 1);
    else if (err == FS_ERR_NOT_FOUND)
        drawstring("File or folder not found", 0, 16, 1);
    else if (err == FS_ERR_EXISTS)
        drawstring("Name already exists", 0, 16, 1);
    else if (err == FS_ERR_LIMIT)
        drawstring("Too big or too many open", 0, 16, 1);
    else if (err == FS_ERR_IO)
        drawstring("Read/write failed", 0, 16, 1);
    else if (err == FS_ERR_UNSUPPORTED)
        drawstring("Filesystem unsupported", 0, 16, 1);
    else if (err == FS_ERR_NOT_EMPTY)
        drawstring("Folder is not empty", 0, 16, 1);
    else if (err == FS_ERR_WRONG_TYPE)
        drawstring("Wrong type (file/folder)", 0, 16, 1);
    else if (err == E_TEMP)
    {
        drawstring("Temp file already exists", 0, 16, 1);
        drawstring("Check the .tm~/.tm2 file", 0, 24, 1);
    }
    else if (err == E_LONG)
        drawstring("Path or line too long", 0, 16, 1);
    else if (err == E_BINARY)
        drawstring("Not plain text, use hex", 0, 16, 1);
    else if (err == E_NAME)
        drawstring("Invalid name", 0, 16, 1);
    else if (err == E_FOLDER_COPY)
        drawstring("Folders can't be copied", 0, 16, 1);
    else
        drawstring("Unknown error", 0, 16, 1);
    drawstring("A/B: OK", 0, 56, 1);
    refreshscreen();
    while (!(wait_key() & (KEY_A | KEY_B)))
    {
    }
}

void error(uint8_t code)
{
    err = code;
    show_error();
}

uint32_t str_len(char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

void str_copy(char *to, char *from)
{
    uint32_t i = 0;
    while (from[i])
    {
        to[i] = from[i];
        i++;
    }
    to[i] = 0;
}

uint8_t join(char *out, char *dir, char *name)
{
    uint32_t a = str_len(dir);
    uint32_t b = str_len(name);
    if (a + b + 2 > PATH_CAP)
        return 0;
    str_copy(out, dir);
    if (a && out[a - 1] != '/')
        out[a++] = '/';
    str_copy(&out[a], name);
    return 1;
}

uint8_t exists(char *path)
{
    return fsstat(path, stat_out) != 0xffffffff;
}

/* ---- widgets ---- */

void menu_label(uint8_t id, uint8_t y, uint8_t color)
{
    if (id == M_TEXT)
        drawstring("Text editor", 4, y, color);
    else if (id == M_HEX)
        drawstring("Hex editor", 4, y, color);
    else if (id == M_NEW_FILE)
        drawstring("New file", 4, y, color);
    else if (id == M_NEW_DIR)
        drawstring("New folder", 4, y, color);
    else if (id == M_RENAME)
        drawstring("Rename", 4, y, color);
    else if (id == M_COPY)
        drawstring("Copy", 4, y, color);
    else if (id == M_MOVE)
        drawstring("Move", 4, y, color);
    else if (id == M_DELETE)
        drawstring("Delete", 4, y, color);
    else if (id == M_PASTE_HERE)
        drawstring("Paste here", 4, y, color);
    else if (id == M_INSERT_LINE)
        drawstring("Insert line above", 4, y, color);
    else if (id == M_DELETE_LINE)
        drawstring("Delete line", 4, y, color);
    else if (id == M_SAVE)
        drawstring("Save", 4, y, color);
    else if (id == M_SAVE_EXIT)
        drawstring("Save and exit", 4, y, color);
    else if (id == M_EXIT)
        drawstring("Exit", 4, y, color);
    else if (id == M_COPY_BYTE)
        drawstring("Copy byte", 4, y, color);
    else if (id == M_PASTE_BYTE)
        drawstring("Paste byte", 4, y, color);
    else if (id == M_INSERT_BYTE)
        drawstring("Insert 00", 4, y, color);
    else if (id == M_DELETE_BYTE)
        drawstring("Delete byte", 4, y, color);
}

/* returns the chosen id, or 255 on B */
uint8_t menu(uint8_t count)
{
    uint8_t at = 0;
    while (1)
    {
        fillrect(0, 0, 128, 64, 0);
        for (uint32_t i = 0; i < count; i++)
        {
            if (i == at)
                fillrect(0, i * 8, 128, 7, 1);
            menu_label(menu_items[i], i * 8 + 1, i != at);
        }
        refreshscreen();
        uint8_t k = wait_key();
        if (k & KEY_UP)
            at = at ? at - 1 : count - 1;
        if (k & KEY_DOWN)
            at = at + 1 < count ? at + 1 : 0;
        if (k & KEY_A)
            return menu_items[at];
        if (k & (KEY_B | KEY_SELECT))
            return 255;
    }
    return 255;
}

uint8_t confirm(uint8_t discard)
{
    fillrect(0, 0, 128, 64, 0);
    if (discard)
        drawstring("Discard changes?", 0, 16, 1);
    else
        drawstring("Delete this item?", 0, 16, 1);
    drawstring("A: YES    B: NO", 0, 40, 1);
    refreshscreen();
    while (1)
    {
        uint8_t k = wait_key();
        if (k & KEY_A)
            return 1;
        if (k & KEY_B)
            return 0;
    }
    return 0;
}

uint8_t key_char(uint8_t r, uint8_t c, uint8_t sym, uint8_t shift)
{
    uint8_t ch;
    if (sym)
    {
        if (r == 0)
            ch = "!@#$%^&*()"[c];
        else if (r == 1)
            ch = "[]{}<>?/\\|"[c];
        else if (r == 2)
            ch = ";:'\"=+-_~`"[c];
        else
            ch = ",.        "[c];
        return ch;
    }
    if (r == 0)
        ch = "1234567890"[c];
    else if (r == 1)
        ch = "qwertyuiop"[c];
    else if (r == 2)
        ch = "asdfghjkl;"[c];
    else
        ch = "zxcvbnm,._"[c];
    if (shift && ch >= 'a' && ch <= 'z')
        ch -= 32;
    return ch;
}

/* edits kb[]; Start = OK, Select = cancel */
uint8_t keyboard(uint8_t max)
{
    uint8_t row = 0, col = 0, shift = 0, sym = 0;
    uint8_t pos;
    kb_len = str_len(kb);
    pos = kb_len;
    while (1)
    {
        fillrect(0, 0, 128, 64, 0);
        drawstring("START:OK SEL:CANCEL B:DEL", 0, 0, 1);
        uint32_t first = pos > 30 ? pos - 30 : 0;
        for (uint32_t i = first; i <= kb_len && i < first + 32; i++)
        {
            uint8_t ch = i < kb_len ? kb[i] : ' ';
            if (ch < 32)
                ch = ' ';
            if (i == pos)
                fillrect((i - first) * 4, 9, 4, 7, 1);
            drawchar(ch, (i - first) * 4, 10, i != pos);
        }
        for (uint32_t r = 0; r < 4; r++)
            for (uint32_t c = 0; c < 10; c++)
            {
                uint8_t on = r == row && c == col;
                if (on)
                    fillrect(5 + c * 12, 20 + r * 8, 8, 8, 1);
                drawchar(key_char(r, c, sym, shift), 7 + c * 12, 21 + r * 8, !on);
            }
        if (row == 4)
            fillrect(col * 21, 55, 20, 8, 1);
        drawstring("SHF", 4, 56, !(row == 4 && col == 0));
        drawstring("SYM", 25, 56, !(row == 4 && col == 1));
        drawstring("SPC", 46, 56, !(row == 4 && col == 2));
        drawstring("<", 73, 56, !(row == 4 && col == 3));
        drawstring(">", 94, 56, !(row == 4 && col == 4));
        drawstring("DEL", 109, 56, !(row == 4 && col == 5));
        refreshscreen();

        uint8_t k = wait_key();
        uint8_t type = 0, del = 0;
        uint8_t last = row == 4 ? 5 : 9;
        if (k & KEY_LEFT)
            col = col ? col - 1 : last;
        if (k & KEY_RIGHT)
            col = col < last ? col + 1 : 0;
        if (k & KEY_UP)
            row = row ? row - 1 : 4;
        if (k & KEY_DOWN)
            row = row < 4 ? row + 1 : 0;
        if (row == 4 && col > 5)
            col = 5;
        if (k & KEY_B)
            del = 1;
        if (k & KEY_A)
        {
            if (row < 4)
                type = key_char(row, col, sym, shift);
            else if (col == 0)
                shift = !shift;
            else if (col == 1)
                sym = !sym;
            else if (col == 2)
                type = ' ';
            else if (col == 3 && pos)
                pos--;
            else if (col == 4 && pos < kb_len)
                pos++;
            else if (col == 5)
                del = 1;
        }
        if (type && kb_len < max)
        {
            for (uint32_t i = kb_len; i > pos; i--)
                kb[i] = kb[i - 1];
            kb[pos++] = type;
            kb[++kb_len] = 0;
        }
        if (del && pos)
        {
            pos--;
            for (uint32_t i = pos; i < kb_len; i++)
                kb[i] = kb[i + 1];
            kb_len--;
        }
        if (k & KEY_START)
            return 1;
        if (k & KEY_SELECT)
            return 0;
    }
    return 0;
}

/* ---- file operations ---- */

uint8_t write_all(uint32_t h, uint8_t *data, uint32_t len)
{
    uint32_t done = 0;
    while (done < len)
    {
        uint32_t n = fswrite(h, data + done, len - done);
        if (n == 0xffffffff)
            return fail();
        if (!n)
        {
            err = FS_ERR_IO;
            return 0;
        }
        done += n;
    }
    return 1;
}

/* copies up to len bytes, stops at end of file */
uint8_t copy_bytes(uint32_t in, uint32_t out, uint32_t len)
{
    while (len)
    {
        uint32_t want = len < IO_SIZE ? len : IO_SIZE;
        uint32_t n = fsread(in, io, want);
        if (n == 0xffffffff)
            return fail();
        if (!n)
            break;
        if (!write_all(out, io, n))
            return 0;
        len -= n;
    }
    return 1;
}

uint8_t copy_file(char *from, char *to)
{
    if (exists(to))
    {
        err = FS_ERR_EXISTS;
        return 0;
    }
    uint32_t in = fsopen(from, FS_READ);
    if (in == 0xffffffff)
        return fail();
    uint32_t out = fsopen(to, FS_WRITE | FS_CREATE);
    if (out == 0xffffffff)
    {
        fail();
        fsclose(in);
        return 0;
    }
    uint8_t ok = copy_bytes(in, out, 0x7fffffff);
    fsclose(in);
    if (fsclose(out) == 0xffffffff && ok)
        ok = fail();
    if (!ok)
        fsdelete(to);
    return ok;
}

/* replace `removed` bytes at `at` in the work file with `len` bytes of data */
uint8_t splice(uint32_t at, uint32_t removed, uint8_t *data, uint32_t len)
{
    uint32_t in = fsopen(work, FS_READ);
    if (in == 0xffffffff)
        return fail();
    uint32_t out = fsopen(work2, FS_WRITE | FS_CREATE | FS_TRUNC);
    if (out == 0xffffffff)
    {
        fail();
        fsclose(in);
        return 0;
    }
    uint8_t ok = copy_bytes(in, out, at);
    if (ok)
        ok = write_all(out, data, len);
    if (ok && fsseek(in, at + removed, FS_SEEK_SET) == 0xffffffff)
        ok = fail();
    if (ok)
        ok = copy_bytes(in, out, 0x7fffffff);
    fsclose(in);
    if (fsclose(out) == 0xffffffff && ok)
        ok = fail();
    if (ok && fsdelete(work) == 0xffffffff)
        ok = fail();
    if (ok && fsrename(work2, work) == 0xffffffff)
        return fail();
    if (!ok)
    {
        fsdelete(work2);
        return 0;
    }
    dirty = 1;
    line_total = 0xffffffff;
    return 1;
}

uint32_t work_size(void)
{
    uint32_t h = fsopen(work, FS_READ);
    if (h == 0xffffffff)
        return 0;
    uint32_t size = fssize(h);
    fsclose(h);
    return size;
}

uint32_t work_read(uint32_t at, uint8_t *out, uint32_t len)
{
    uint32_t h = fsopen(work, FS_READ);
    if (h == 0xffffffff)
        return 0;
    fsseek(h, at, FS_SEEK_SET);
    uint32_t n = fsread(h, out, len);
    fsclose(h);
    return n == 0xffffffff ? 0 : n;
}

uint8_t open_work(void)
{
    uint32_t n = str_len(full);
    if (n + 5 > PATH_CAP)
    {
        err = E_LONG;
        return 0;
    }
    str_copy(work, full);
    str_copy(work2, full);
    char suffix[5] = ".tm~";
    str_copy(&work[n], suffix);
    str_copy(&work2[n], suffix);
    work2[n + 3] = '2';
    if (exists(work) || exists(work2))
    {
        err = E_TEMP;
        return 0;
    }
    dirty = 0;
    return copy_file(full, work);
}

/* swaps the work copy into place, keeping the original until it worked */
uint8_t save_work(void)
{
    if (!dirty)
        return 1;
    if (fsrename(full, work2) == 0xffffffff)
        return fail();
    if (fsrename(work, full) == 0xffffffff)
    {
        fail();
        fsrename(work2, full);
        return 0;
    }
    fsdelete(work2);
    dirty = 0;
    return copy_file(full, work);
}

/* returns 1 when the editor should close */
uint8_t editor_common(uint8_t choice)
{
    if (choice == M_SAVE || choice == M_SAVE_EXIT)
    {
        if (!save_work())
        {
            show_error();
            return 0;
        }
        return choice == M_SAVE_EXIT;
    }
    if (choice == M_EXIT)
        return !dirty || confirm(1);
    return 0;
}

/* ---- text editor ---- */

/* fills view[] from line `top` and finds the bounds of line `sel` */
void scan_lines(uint32_t top)
{
    memset(view, 0, sizeof(view));
    uint32_t h = fsopen(work, FS_READ);
    if (h == 0xffffffff)
    {
        fail();
        show_error();
        return;
    }
    uint32_t pos = 0, start = 0, line = 0, col = 0;
    uint8_t prev = 0;
    while (line_total == 0xffffffff || line < top + ROWS)
    {
        uint32_t n = fsread(h, io, 256);
        if (!n || n == 0xffffffff)
            break;
        for (uint32_t i = 0; i < n; i++)
        {
            uint8_t ch = io[i];
            if (ch == '\n')
            {
                if (line == sel)
                {
                    sel_start = start;
                    sel_end = prev == '\r' ? pos - 1 : pos;
                    sel_next = pos + 1;
                }
                line++;
                start = pos + 1;
                col = 0;
            }
            else if (line >= top && line < top + ROWS && col < VIEW_COLS && ch != '\r')
            {
                view[(line - top) * VIEW_COLS + col] = ch < 32 || ch > 126 ? '.' : ch;
                col++;
            }
            prev = ch;
            pos++;
        }
    }
    fsclose(h);
    if (line_total == 0xffffffff)
    {
        if (pos > start)
        {
            if (line == sel)
            {
                sel_start = start;
                sel_end = pos;
                sel_next = pos;
            }
            line++;
        }
        line_total = line;
    }
    else if (sel + 1 == line_total && line + 1 == line_total)
    {
        sel_start = start;
        sel_end = pos;
        sel_next = pos;
    }
}

/* loads the selected line into kb[] */
uint8_t load_line(void)
{
    uint32_t len = sel_end - sel_start;
    if (len >= LINE_CAP)
    {
        error(E_LONG);
        return 0;
    }
    if (work_read(sel_start, kb, len) != len)
    {
        error(FS_ERR_IO);
        return 0;
    }
    kb[len] = 0;
    for (uint32_t i = 0; i < len; i++)
    {
        uint8_t ch = kb[i];
        if ((ch < 32 && ch != '\t') || ch > 126)
        {
            error(E_BINARY);
            return 0;
        }
    }
    return 1;
}

/* asks for a new line and inserts it at byte `at` */
void new_line(uint32_t at)
{
    kb[0] = 0;
    if (!keyboard(LINE_CAP - 1))
        return;
    uint32_t n = 0;
    if (at && at == work_size())
    {
        uint8_t last = 0;
        work_read(at - 1, &last, 1);
        if (last != '\n')
            ins[n++] = '\n';
    }
    for (uint32_t i = 0; i < kb_len; i++)
        ins[n++] = kb[i];
    ins[n++] = '\n';
    if (!splice(at, 0, ins, n))
        show_error();
}

void text_editor(void)
{
    uint32_t top = 0;
    sel = 0;
    line_total = 0xffffffff;
    while (1)
    {
        if (sel < top)
            top = sel;
        if (sel >= top + 7)
            top = sel - 6;
        scan_lines(top);
        fillrect(0, 0, 128, 64, 0);
        drawstring("TEXT  START:MENU", 0, 0, 1);
        if (dirty)
            drawchar('*', 68, 0, 1);
        drawnum(sel + 1, 96, 0, 1);
        for (uint32_t r = 0; r < 7 && top + r <= line_total; r++)
        {
            uint8_t y = 8 + r * 8;
            uint8_t on = top + r == sel;
            if (on)
                fillrect(0, y, 128, 7, 1);
            if (top + r == line_total)
                drawstring("+ Add line", 0, y, !on);
            else
                for (uint32_t c = 0; c < VIEW_COLS && view[r * VIEW_COLS + c]; c++)
                    drawchar(view[r * VIEW_COLS + c], c * 4, y, !on);
        }
        refreshscreen();

        uint8_t k = wait_key();
        if ((k & KEY_UP) && sel)
            sel--;
        if ((k & KEY_DOWN) && sel < line_total)
            sel++;
        if (k & KEY_LEFT)
            sel = sel > 7 ? sel - 7 : 0;
        if (k & KEY_RIGHT)
            sel = sel + 7 < line_total ? sel + 7 : line_total;
        if (k & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN))
            continue;
        if (k & KEY_A)
        {
            if (sel == line_total)
                new_line(work_size());
            else if (load_line() && keyboard(LINE_CAP - 1))
            {
                if (!splice(sel_start, sel_end - sel_start, kb, kb_len))
                    show_error();
            }
        }
        if ((k & KEY_B) && editor_common(M_EXIT))
            break;
        if (k & KEY_START)
        {
            uint8_t n = 0;
            if (sel < line_total)
            {
                menu_items[n++] = M_INSERT_LINE;
                menu_items[n++] = M_DELETE_LINE;
            }
            menu_items[n++] = M_SAVE;
            menu_items[n++] = M_SAVE_EXIT;
            menu_items[n++] = M_EXIT;
            uint8_t choice = menu(n);
            if (choice == M_INSERT_LINE)
                new_line(sel_start);
            else if (choice == M_DELETE_LINE)
            {
                if (!splice(sel_start, sel_next - sel_start, io, 0))
                    show_error();
            }
            else if (editor_common(choice))
                break;
        }
    }
}

/* ---- hex editor ---- */

uint8_t hex_digit(uint8_t v)
{
    return v < 10 ? '0' + v : 'A' + v - 10;
}

void draw_hex(uint32_t top, uint32_t at, uint32_t size, uint8_t hide)
{
    fillrect(0, 0, 128, 64, 0);
    for (uint32_t i = 0; i < 6; i++)
        drawchar(hex_digit((at >> (20 - i * 4)) & 15), i * 4, 0, 1);
    if (dirty)
        drawchar('*', 28, 0, 1);
    drawstring("START:MENU", 88, 0, 1);
    fillrect(83, 8, 1, 56, 1);
    for (uint32_t i = 0; i < 64 && top + i <= size; i++)
    {
        uint8_t x = (i % 8) * 10;
        uint8_t ax = 88 + (i % 8) * 4;
        uint8_t y = 8 + (i / 8) * 7;
        uint8_t on = top + i == at && !hide;
        if (on)
        {
            fillrect(x, y, 9, 7, 1);
            fillrect(ax, y, 4, 7, 1);
        }
        if (top + i == size)
        {
            drawstring("++", x, y, !on);
            continue;
        }
        uint8_t b = hexbuf[i];
        drawchar(hex_digit(b >> 4), x + 1, y + 1, !on);
        drawchar(hex_digit(b & 15), x + 4 + 1, y + 1, !on);
        drawchar(b >= 32 && b <= 126 ? b : '.', ax, y, !on);
    }
    refreshscreen();
}

void put_byte(uint32_t at, uint8_t value)
{
    uint32_t h = fsopen(work, FS_WRITE);
    if (h == 0xffffffff)
    {
        fail();
        show_error();
        return;
    }
    if (fsseek(h, at, FS_SEEK_SET) == 0xffffffff || fswrite(h, &value, 1) != 1)
    {
        fail();
        show_error();
    }
    else
        dirty = 1;
    fsclose(h);
}

void hex_editor(void)
{
    uint32_t at = 0, top = 0;
    while (1)
    {
        uint32_t size = work_size();
        if (at > size)
            at = size;
        if (at < top)
            top = at & ~7;
        if (at >= top + 64)
            top = (at & ~7) - 56;
        work_read(top, hexbuf, 64);
        draw_hex(top, at, size, 0);

        uint8_t k = wait_key();
        if ((k & KEY_LEFT) && at)
            at--;
        if ((k & KEY_RIGHT) && at < size)
            at++;
        if (k & KEY_UP)
            at = at >= 8 ? at - 8 : at;
        if (k & KEY_DOWN)
            at = at + 8 < size ? at + 8 : size;
        if (k & KEY_A)
        {
            uint32_t i = at - top;
            uint8_t old = at < size ? hexbuf[i] : 0;
            uint8_t value = old;
            if (at == size)
            {
                hexbuf[i] = 0;
                size++;
            }
            while (1)
            {
                hexbuf[i] = value;
                draw_hex(top, at, size, (gettime() / 250) & 1);
                uint8_t p = poll_key();
                uint8_t high = value >> 4;
                uint8_t low = value & 15;
                if (p & KEY_RIGHT)
                    high++;
                if (p & KEY_LEFT)
                    high--;
                if (p & KEY_UP)
                    low++;
                if (p & KEY_DOWN)
                    low--;
                value = ((high & 15) << 4) | (low & 15);
                if (p & (KEY_A | KEY_B))
                    break;
            }
            if (value != old || at == work_size())
                put_byte(at, value);
        }
        if ((k & KEY_B) && editor_common(M_EXIT))
            break;
        if (k & KEY_START)
        {
            uint8_t n = 0;
            menu_items[n++] = M_COPY_BYTE;
            menu_items[n++] = M_PASTE_BYTE;
            menu_items[n++] = M_INSERT_BYTE;
            menu_items[n++] = M_DELETE_BYTE;
            menu_items[n++] = M_SAVE;
            menu_items[n++] = M_SAVE_EXIT;
            menu_items[n++] = M_EXIT;
            uint8_t choice = menu(n);
            if (choice == M_COPY_BYTE && at < size)
                byte_clip = hexbuf[at - top];
            else if (choice == M_PASTE_BYTE)
                put_byte(at, byte_clip);
            else if (choice == M_INSERT_BYTE)
            {
                uint8_t zero = 0;
                if (!splice(at, 0, &zero, 1))
                    show_error();
            }
            else if (choice == M_DELETE_BYTE && at < size)
            {
                if (!splice(at, 1, io, 0))
                    show_error();
            }
            else if (editor_common(choice))
                break;
        }
    }
}

/* ---- browser ---- */

/* counts entries (folders first) and caches the names of one page */
void load_page(uint32_t page)
{
    memset(names, 0, sizeof(names));
    total = 0;
    truncated = 0;
    for (uint8_t want = FS_TYPE_DIR; want; want = want == FS_TYPE_DIR ? FS_TYPE_FILE : 0)
    {
        uint32_t h = fsopendir(cur);
        if (h == 0xffffffff)
        {
            fail();
            show_error();
            return;
        }
        while (1)
        {
            uint32_t type = fsreaddir(h, found, PATH_CAP);
            if (type == 0xffffffff)
            {
                fail();
                show_error();
                break;
            }
            if (!type)
                break;
            if (type != want || (found[0] == '.' && (!found[1] || (found[1] == '.' && !found[2]))))
                continue;
            if (str_len(found) >= NAME_CAP || total >= MAX_ENTRIES)
            {
                truncated = 1;
                continue;
            }
            if (total / ROWS == page)
            {
                str_copy(&names[(total % ROWS) * NAME_CAP], found);
                types[total % ROWS] = type;
            }
            total++;
        }
        fsclose(h);
    }
}

void draw_list(void)
{
    fillrect(0, 0, 128, 64, 0);
    uint32_t n = str_len(cur);
    uint32_t first = n > 30 ? n - 30 : 0;
    if (!n)
        drawchar('.', 0, 0, 1);
    for (uint32_t i = first; i < n; i++)
        drawchar(cur[i], (i - first) * 4, 0, 1);
    if (truncated)
        drawchar('!', 124, 0, 1);
    if (!total)
        drawstring("(empty)", 0, 8, 1);
    uint32_t base = sel - sel % ROWS;
    for (uint32_t r = 0; r < ROWS && base + r < total; r++)
    {
        uint8_t y = 8 + r * 7;
        uint8_t on = base + r == sel;
        if (on)
            fillrect(0, y, 128, 7, 1);
        uint32_t c = 0;
        while (c < 31 && names[r * NAME_CAP + c])
        {
            drawchar(names[r * NAME_CAP + c], c * 4, y + 1, !on);
            c++;
        }
        if (types[r] == FS_TYPE_DIR)
            drawchar('/', c * 4, y + 1, !on);
    }
    refreshscreen();
}

void go_up(void)
{
    uint32_t n = str_len(cur);
    uint32_t slash = n;
    while (slash && cur[slash - 1] != '/')
        slash--;
    /* empty or already ending in "..": go one more level up */
    if (!n || (n - slash == 2 && cur[slash] == '.' && cur[slash + 1] == '.'))
    {
        if (n + 4 > PATH_CAP)
            return;
        if (n)
            cur[n++] = '/';
        cur[n++] = '.';
        cur[n++] = '.';
        cur[n] = 0;
    }
    else if (slash > 1)
        cur[slash - 1] = 0;
    else
        cur[slash] = 0;
}

uint8_t ask_name(void)
{
    if (!keyboard(NAME_CAP - 1))
        return 0;
    uint8_t bad = !kb_len || (kb[0] == '.' && (!kb[1] || (kb[1] == '.' && !kb[2])));
    for (uint32_t i = 0; i < kb_len; i++)
        if (kb[i] == '/' || kb[i] == '\\')
            bad = 1;
    if (bad)
    {
        error(E_NAME);
        return 0;
    }
    if (!join(dst, cur, kb))
    {
        error(E_LONG);
        return 0;
    }
    return 1;
}

void create(uint8_t folder)
{
    kb[0] = 0;
    if (!ask_name())
        return;
    if (exists(dst))
    {
        error(FS_ERR_EXISTS);
        return;
    }
    if (folder)
    {
        if (fsmkdir(dst) == 0xffffffff)
        {
            fail();
            show_error();
        }
        return;
    }
    uint32_t h = fsopen(dst, FS_WRITE | FS_CREATE);
    if (h == 0xffffffff)
    {
        fail();
        show_error();
        return;
    }
    fsclose(h);
}

void paste(void)
{
    uint32_t slash = str_len(clip);
    while (slash && clip[slash - 1] != '/')
        slash--;
    if (!join(dst, cur, &clip[slash]))
    {
        error(E_LONG);
        return;
    }
    if (exists(dst))
    {
        error(FS_ERR_EXISTS);
        return;
    }
    fillrect(0, 0, 128, 64, 0);
    drawstring("Working...", 0, 28, 1);
    refreshscreen();
    if (!clip_move)
    {
        if (!copy_file(clip, dst))
            show_error();
        return;
    }
    if (fsrename(clip, dst) != 0xffffffff)
    {
        clip[0] = 0;
        return;
    }
    fail();
    /* a file on another drive can't be renamed: copy then delete */
    if (err != FS_ERR_IO || fsstat(clip, stat_out) != FS_TYPE_FILE)
    {
        show_error();
        return;
    }
    if (!copy_file(clip, dst))
        show_error();
    else if (fsdelete(clip) == 0xffffffff)
    {
        fail();
        show_error();
    }
    else
        clip[0] = 0;
}

void actions(void)
{
    uint8_t n = 0;
    uint8_t r = sel % ROWS;
    if (clip[0])
        menu_items[n++] = M_PASTE_HERE;
    menu_items[n++] = M_NEW_FILE;
    menu_items[n++] = M_NEW_DIR;
    if (total)
    {
        menu_items[n++] = M_RENAME;
        menu_items[n++] = M_COPY;
        menu_items[n++] = M_MOVE;
        menu_items[n++] = M_DELETE;
    }
    uint8_t choice = menu(n);
    if (choice == 255)
        return;
    if (choice == M_PASTE_HERE)
        paste();
    else if (choice == M_NEW_FILE || choice == M_NEW_DIR)
        create(choice == M_NEW_DIR);
    else if (!join(full, cur, &names[r * NAME_CAP]))
        error(E_LONG);
    else if (choice == M_RENAME)
    {
        str_copy(kb, &names[r * NAME_CAP]);
        if (ask_name() && fsrename(full, dst) == 0xffffffff)
        {
            fail();
            show_error();
        }
    }
    else if (choice == M_COPY && types[r] == FS_TYPE_DIR)
        error(E_FOLDER_COPY);
    else if (choice == M_COPY || choice == M_MOVE)
    {
        str_copy(clip, full);
        clip_move = choice == M_MOVE;
    }
    else if (choice == M_DELETE && confirm(0))
    {
        uint32_t result;
        if (types[r] == FS_TYPE_DIR)
            result = fsrmdir(full);
        else
            result = fsdelete(full);
        if (result == 0xffffffff)
        {
            fail();
            show_error();
        }
    }
}

void open_selected(void)
{
    uint8_t r = sel % ROWS;
    if (!join(full, cur, &names[r * NAME_CAP]))
    {
        error(E_LONG);
        return;
    }
    if (types[r] == FS_TYPE_DIR)
    {
        str_copy(cur, full);
        sel = 0;
        return;
    }
    menu_items[0] = M_TEXT;
    menu_items[1] = M_HEX;
    uint8_t choice = menu(2);
    if (choice == 255)
        return;
    if (!open_work())
    {
        show_error();
        return;
    }
    uint32_t keep = sel;
    if (choice == M_TEXT)
        text_editor();
    else
        hex_editor();
    fsdelete(work);
    sel = keep;
}

int main(void)
{
    if (!isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64))
        return 1;
    if (!isflagsupported(FLAG_KEYBOARD, 1))
        return 2;
    if (!isflagsupported(FLAG_FILESYSTEM, 1))
        return 3;
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    flag(FLAG_FILESYSTEM, 1);

    bool reload = true;
    uint32_t oldrow = 67;

    while (1)
    {
        if (reload)
        {
            load_page(sel / ROWS);
            if (sel && sel >= total)
            {
                sel = total ? total - 1 : 0;
                load_page(sel / ROWS);
            };
            reload = false;
        }
        draw_list();
        uint8_t k = wait_key();
        if ((k & KEY_UP) && sel)
            sel--;
        if ((k & KEY_DOWN) && sel + 1 < total)
            sel++;
        if (k & KEY_LEFT)
            sel = sel >= ROWS ? sel - ROWS : 0;
        if ((k & KEY_RIGHT) && total)
            sel = sel + ROWS < total ? sel + ROWS : total - 1;

        if ((sel / ROWS) != oldrow)
        {
            reload = true;
            oldrow = sel / ROWS;
        }

        if ((k & KEY_A) && total)
        {
            open_selected();
            reload = true;
        }
        if (k & KEY_B)
        {
            go_up();
            sel = 0;
            reload = true;
        }
        if (k & KEY_SELECT)
        {
            actions();
            reload = true;
        }
    }
    return 0;
}

/* asm.c - structured assembler for .ulc, 128x64 mono.
 * Editor: A edit, B delete, Select docs, Start menu, Left/Right page.
 * Files: .ula source, .str string text, .ulc output, undo.tmp history. */
#include "tables.h"
#define MAXL 65000    /* lines live in lines.tmp, not in RAM */
#define NONE 0xffff   /* "no line" */
#define CN 32         /* lines cached in RAM */
#define IDN 240       /* most labels (and picker entries) */
#define STRN 64       /* String slots: the .rom sprites start right after them */
#define ROWS 7
#define PAY 23
#define LSIZE 24
#define SLOT 64
#define UNDOS 16
#define REC 27
#define UREC (REC + SLOT)

#define COMMENT 253
#define STRING 254
#define LABEL 255
#define CAT_STRING 13
#define CAT_COMMENT 14
#define CAT_RECENT 15

#define K_CAT 0
#define K_CMD 1
#define K_REF 2
#define K_UI 3
#define K_FILE 4
#define K_REG 5
#define K_PARAM 6
#define K_ASCII 7

/* ui_at indices: messages 0..14, menu 15..24 */

#define SETSTR (NCMD-3)
#define SETSPR (NCMD-2)
#define SETMAP (NCMD-1)
#define SPR_AT 4096
#define MAP_AT 4352
#define MENU_N 16
#define CALC 255
#define CHAIN 128
#define OP_INS 1
#define OP_DEL 2
#define OP_SET 3
#define OP_SWAP 4

struct Line { uint8_t cmd; uint8_t p[PAY]; };
uint8_t cache[CN*LSIZE];
uint16_t cbase, cn, ck_line;   /* cache window; pc checkpoint for drawing */
uint32_t ck_pc;
char lpath[10];
uint16_t count, edit_line, err_line, mark = NONE;
uint8_t prev, held, dirty, cur_op, slen, vis, cy, ink = 1, toast, ttl, chain;
uint8_t lastreg[8];
char regname[96];   /* 16 names of 6 chars */
uint8_t pstart;
uint32_t calc;
uint8_t sess[20];   /* 0xA5, name, cursor, 8 favorites (op+1) */
uint8_t rec2[REC];
char path2[14];
uint8_t und_n[2], und_head[2], nrec, argn = 255, seqn, quick = 255, layer, catsel;
uint8_t seq[6];
uint32_t cx;
uint8_t recent[6];
uint16_t ids[IDN];
uint32_t out_h;
uint8_t out_n, out_ok;
uint8_t io[SLOT];
char sbuf[145];   /* text being typed, or the file list */
char name[9], path[14], tmp[9];
uint8_t rec[REC];

/* ---- drawing: everything goes through ch(), so vis=0 measures ---- */
void ch(uint8_t c) { if (vis) drawchar(c, cx, cy, ink); cx += 4; }
void at(uint32_t x, uint8_t y) { cx = x; cy = y; }
void txt(uint32_t i) { while (blob[i]) { ch(blob[i]); i++; } }
void ui(uint8_t id) { txt(ui_at[id]); }
void cat_name(uint8_t c) { for (uint8_t i = 0; i < 9 && cats[c*9 + i]; i++) ch(cats[c*9 + i]); }

void num(uint32_t v, uint8_t base, uint8_t pad)
{
    uint8_t d[32];
    uint8_t n = 0;
    while (v || n < pad || !n) { d[n++] = v % base; v /= base; }
    while (n) { n--; ch(d[n] < 10 ? '0' + d[n] : 'A' + d[n] - 10); }
}
void counter(uint16_t a, uint16_t b) { at(100,1); num(a,10,1); ch('/'); num(b,10,1); }

uint8_t key(void)
{
    while (1)
    {
        sleep(33);
        uint8_t n = getkey();
        if (n & ~prev) { sleep(10); n &= getkey(); }
        uint8_t k = n & ~prev;
        if ((n & KEY_DPAD) && n == prev)
        {
            held++;
            if (held > 10) { held = 8; k = n & KEY_DPAD; }
        }
        else held = 0;
        prev = n;
        if (k) return k;
        if (ttl && !--ttl) return 0;   /* redraw to remove the toast */
    }
    return 0;
}

/* name of the parameter being edited */
void param_name(uint8_t c, uint8_t j)
{
    uint32_t i = cmds[c].pn;
    while (j) { if (blob[i] == ',') j--; i++; }
    while (blob[i] && blob[i] != ',') { ch(blob[i]); i++; }
}
uint8_t block(uint8_t *data, uint32_t pos, uint32_t len, uint8_t wr);
void message(uint8_t id) { toast = id; ttl = 45; }

void show_toast(void)
{
    if (!ttl) return;
    fillrect(0,55,128,9,1);
    ink = 0; at(2,57); if (toast == CALC) { ch('='); num(calc,10,1); ch(' '); ch('0'); ch('x'); num(calc,16,1); } else ui(toast); ink = 1;
    vis = 1;
}

/* ---- lines: fixed 24-byte slots in lines.tmp, read through cache[] ---- */
/* own path buffer, so a line access never disturbs path[] */
uint8_t lio(uint8_t *data, uint16_t line, uint16_t n, uint8_t wr)
{
    memcpy(lpath, "lines.tmp", 10);
    uint32_t h = fsopen(lpath, wr ? (FS_WRITE | FS_CREATE) : FS_READ);
    if (h == 0xffffffff) return 0;
    uint32_t pos = (uint32_t)line * LSIZE, len = (uint32_t)n * LSIZE;
    uint8_t ok = fsseek(h, pos, FS_SEEK_SET) == pos;
    uint32_t done = 0;
    while (ok && done < len)
    {
        uint32_t got = wr ? fswrite(h, data + done, len - done) : fsread(h, data + done, len - done);
        if (got == 0xffffffff || !got) ok = 0; else done += got;
    }
    fsclose(h);
    return ok;
}
/* pointer to line i (i < count) inside the cache */
uint8_t *lp(uint16_t i)
{
    if (!cn || i < cbase || i >= cbase + cn)
    {
        cbase = i - i % CN;
        cn = count - cbase < CN ? count - cbase : CN;
        if (!lio(cache, cbase, cn, 0)) { memset(cache, 0, CN*LSIZE); cn = 0; return cache; }
    }
    return &cache[(i - cbase) * LSIZE];
}
uint8_t cmd_of(uint16_t i) { if (i >= count) return 0; uint8_t *p = lp(i); return p[0]; }
/* parameter byte j of line i */
uint8_t pb(uint16_t i, uint8_t j) { if (i >= count) return 0; uint8_t *p = lp(i); return p[1+j]; }
void get_line(uint16_t i, struct Line *l)
{
    memset(l, 0, LSIZE);
    if (i < count) memcpy(l, lp(i), LSIZE);
}
void changed(void) { cn = 0; ck_line = 0; ck_pc = 0; }
void set_line(uint16_t i, struct Line *l)
{
    if (!lio((uint8_t *)l, i, 1, 1)) message(8);
    changed();
}
uint8_t ins_line(uint16_t i, struct Line *l)
{
    if (count >= MAXL) return 0;
    uint16_t e = count;
    while (e > i)
    {
        uint16_t m = e - i < CN ? e - i : CN;
        e -= m;
        if (!lio(cache, e, m, 0) || !lio(cache, e + 1, m, 1)) { changed(); return 0; }
    }
    if (!lio((uint8_t *)l, i, 1, 1)) { changed(); return 0; }
    count++;
    changed();
    return 1;
}
void remove_line(uint16_t i)
{
    uint16_t a = i;
    while (a + 1 < count)
    {
        uint16_t m = count - a - 1 < CN ? count - a - 1 : CN;
        if (!lio(cache, a + 1, m, 0) || !lio(cache, a, m, 1)) { message(8); break; }
        a += m;
    }
    count--;
    changed();
}
uint8_t pack_len(struct Line *l)
{
    uint8_t *b = (uint8_t *)l;
    uint8_t n = LSIZE;
    while (n > 1 && !b[n-1]) n--;
    return n;
}

/* ---- arguments ---- */
uint8_t arg_type(uint8_t c, uint8_t j) { return blob[cmds[c].args + j]; }
uint8_t arg_count(uint8_t c) { uint8_t n = 0; while (arg_type(c,n)) n++; return n; }
uint8_t width(struct Line *l, uint8_t j, uint8_t off)
{
    uint8_t t = arg_type(l->cmd, j);
    if (t == 'r' || t == 'b' || t == 'S') return 1;
    if (t == 's') return l->p[off] + 1;
    return 4;
}
uint8_t offset(struct Line *l, uint8_t j)
{
    uint8_t off = 0;
    for (uint8_t i = 0; i < j; i++) off += width(l, i, off);
    return off;
}
uint32_t get_arg(struct Line *l, uint8_t j)
{
    uint8_t off = offset(l,j);
    uint8_t w = width(l,j,off);
    uint32_t v = 0;
    for (uint8_t i = 0; i < w; i++) v = (v << 8) | l->p[off+i];
    return v;
}
void set_arg(struct Line *l, uint8_t j, uint32_t v)
{
    uint8_t off = offset(l,j);
    uint8_t w = width(l,j,off);
    while (w) { w--; l->p[off+w] = v; v >>= 8; }
}
uint16_t find(uint8_t kind, uint8_t id)
{
    for (uint16_t i = 0; i < count; i++) if (cmd_of(i) == kind && pb(i,0) == id) return i;
    return NONE;
}
/* label name (or L<id>), or S<id> "preview" */
void ref_name(uint8_t kind, uint8_t id)
{
    uint16_t i = find(kind,id);
    if (kind == LABEL)
    {
        if (i != NONE && pb(i,1)) for (uint8_t j = 1; j < 9 && pb(i,j); j++) ch(pb(i,j));
        else { ch('L'); num(id,10,1); }
    }
    else
    {
        ch('S'); num(id,10,1);
        if (i != NONE) { ch(' '); for (uint8_t j = 2; j < 10 && pb(i,j); j++) ch(pb(i,j)); }
    }
}
void reg_name(uint8_t r)
{
    if (r < 16 && regname[r*6]) { for (uint8_t i = 0; i < 6 && regname[r*6+i]; i++) ch(regname[r*6+i]); }
    else { ch('r'); num(r,10,1); }
}
void draw_value(struct Line *l, uint8_t j)
{
    uint8_t t = arg_type(l->cmd, j);
    if (t == 's')
    {
        uint8_t off = offset(l,j);
        ch('"');
        for (uint8_t i = 0; i < l->p[off]; i++) ch(l->p[off+1+i]);
        ch('"');
        return;
    }
    uint32_t v = get_arg(l,j);
    if (t == 't') ref_name(LABEL,v);
    else if (t == 'S') ref_name(STRING,v);
    else if (t == 'r') reg_name(v);
    else num(v,16,1);
}

/* ---- docs ---- */
uint32_t doc_base;
void ext_docs(void) { memcpy(path, "docs.bin", 9); }
/* one byte of docs.bin through a 64-byte window in io[] */
uint8_t doc_at(uint32_t pos)
{
    if ((pos & 0xffffffc0) != doc_base)
    {
        doc_base = pos & 0xffffffc0;
        ext_docs();
        memset(io, 0, SLOT);
        block(io, doc_base, SLOT, 0);
    }
    return io[pos & 63];
}
void pager(uint32_t start, uint8_t title, uint8_t iscat)
{
    uint8_t page = 0;
    ext_docs();
    uint32_t h = fsopen(path, FS_READ);
    if (h == 0xffffffff) { message(U_NODOCS); return; }
    fsclose(h);
    doc_base = 0xffffffff;
    while (1)
    {
        uint32_t i = start;
        uint8_t pages = 0;
        fillrect(0,0,128,64,0);
        at(0,0);
        if (iscat) cat_name(title); else txt(cmds[title].name);
        while (doc_at(i))
        {
            for (uint8_t row = 0; row < 6 && doc_at(i); row++)
            {
                uint32_t n = 0, space = 0;
                while (n < 32 && doc_at(i+n)) { if (doc_at(i+n) == ' ') space = n; n++; }
                if (doc_at(i+n) && doc_at(i+n) != ' ' && space) n = space;
                at(0, 9 + row*8);
                if (pages == page) for (uint32_t j = 0; j < n; j++) ch(doc_at(i+j));
                i += n;
                while (doc_at(i) == ' ') i++;
            }
            pages++;
        }
        counter(page+1,pages);
        refreshscreen();
        uint8_t k = key();
        if ((k & (KEY_RIGHT|KEY_DOWN|KEY_A)) && page + 1 < pages) page++;
        if ((k & (KEY_LEFT|KEY_UP)) && page) page--;
        if (k & (KEY_B|KEY_SELECT)) return;
    }
}
/* in place: \n \t \\ \" \(65) \(0x41); returns new length */
uint8_t unesc(uint8_t *b, uint8_t n)
{
    uint8_t r = 0, w = 0;
    while (r < n)
    {
        uint8_t c = b[r++];
        if (c == '\\' && r < n)
        {
            c = b[r++];
            if (c == 'n') c = 10;
            else if (c == 't') { b[w++] = ' '; c = ' '; }
            else if (c == '(')
            {
                uint8_t base = 10, v = 0;
                if (r + 1 < n && b[r] == '0' && b[r+1] == 'x') { base = 16; r += 2; }
                while (r < n && b[r] != ')')
                {
                    uint8_t d = b[r++];
                    if (d >= 'a') d -= 'a' - 10; else if (d >= 'A') d -= 'A' - 10; else d -= '0';
                    v = v * base + d;
                }
                r++;
                c = v;
            }
        }
        b[w++] = c;
    }
    return w;
}
/* combo number i: 0..3 = U D L R, then UU, UD... */
void code(uint8_t i)
{
    uint8_t d[6];
    uint8_t n = 0;
    uint32_t v = i + 1;
    while (v) { v--; d[n++] = v % 4; v /= 4; }
    while (n) { n--; uint8_t x = d[n]; ch(x == 0 ? 'U' : (x == 1 ? 'D' : (x == 2 ? 'L' : 'R'))); }
}
uint8_t letter(uint8_t x) { return x == 0 ? 'U' : (x == 1 ? 'D' : (x == 2 ? 'L' : 'R')); }
/* while Start is held: D-pad goes to seq[], returns A/B if pressed */
uint8_t read_seq(void)
{
    uint8_t btn = 0, last = KEY_START;
    seqn = 0;
    while (1)
    {
        sleep(33);
        uint8_t k = getkey();
        uint8_t fresh = k & ~last;
        last = k;
        btn |= fresh & (KEY_A | KEY_B | KEY_SELECT);
        if (!(k & KEY_START)) break;
        uint8_t d = fresh & KEY_DPAD;
        if (d && seqn < 6) seq[seqn++] = d & KEY_UP ? 0 : (d & KEY_DOWN ? 1 : (d & KEY_LEFT ? 2 : 3));
        if (d)
        {
            fillrect(0,56,128,8,0);
            at(0,56); ui(U_START);
            for (uint8_t i = 0; i < seqn; i++) ch(letter(seq[i]));
            refreshscreen();
        }
    }
    prev = getkey();
    return btn;
}
/* item index typed as a combo, 255 if nothing */
uint32_t seq_index(void)
{
    uint32_t v = 0;
    for (uint8_t i = 0; i < seqn; i++) v = v * 4 + seq[i] + 1;
    return v ? v - 1 : 255;
}
void show_doc(uint8_t c) { pager(cmds[c].doc, c, 0); }
void cat_doc(uint8_t c) { pager(cat_doc_at[c], c, 1); }

uint8_t keyboard(uint8_t max);

/* ---- grid picker: index, or 255 on B. base = first ui id for K_UI ---- */
void draw_item(uint8_t kind, uint8_t i, uint8_t base)
{
    uint16_t id = ids[i];
    if (kind == K_CAT) cat_name(i);
    if (kind == K_CMD) txt(cmds[id].name);
    if (kind == K_REF) ref_name(cmd_of(id), pb(id,0));
    if (kind == K_REG) reg_name(i);
    if (kind == K_UI) ui(base + i);
    if (kind == K_FILE) for (uint8_t j = 0; j < 8 && sbuf[i*9+j]; j++) ch(sbuf[i*9+j]);
    if (kind == K_PARAM)
    {
        if (id == 8) ui(U_CHANGE);
        else
        {
            struct Line pl;
            get_line(edit_line, &pl);
            num(id+1,10,1); ch(' '); param_name(pl.cmd, id); ch(':'); draw_value(&pl, id);
        }
    }
}

uint8_t pick(uint8_t n, uint8_t kind, uint8_t base, uint8_t step, uint8_t total)
{
    uint8_t p = pstart < n ? pstart : 0;
    pstart = 0;
    uint8_t cols = 2;
    if (kind == K_REG) cols = 4;
    if (kind == K_CAT || kind == K_UI || kind == K_FILE) cols = 3;
    if (kind == K_CMD)
    {
        cols = 3;
        for (uint8_t i = 0; i < n; i++)
        {
            uint8_t len = 0;
            while (blob[cmds[ids[i]].name + len]) len++;
            if (len > 9) cols = 2;
        }
    }
    if (kind == K_PARAM) cols = 1;
    uint8_t rows = kind == K_CAT || kind == K_CMD ? 6 : 7;
    uint8_t w = 128 / cols;
    while (1)
    {
        fillrect(0,0,128,64,0);
        if (total) counter(step,total);
        at(0,0);
        if (argn != 255) { param_name(cur_op,argn); ch(' '); }
        if (kind == K_UI && base == U_NO) ui(U_UNSAVED);
        uint8_t row = p / cols;
        uint8_t top = row < rows ? 0 : row - rows + 1;
        for (uint8_t i = top*cols; i < n && i < (top+rows)*cols; i++)
        {
            at((i % cols) * w, 8 + (i / cols - top) * 8);
            if (i == p) { fillrect(cx, cy-1, w, 8, 1); ink = 0; }
            cx += 2;
            draw_item(kind, i, base);
            ink = 1;
        }
        if (rows == 6) { at(0,56); ui(U_START); if (kind == K_CMD && catsel < NCAT) { code(catsel); ch(' '); } code(p); }
        if (kind == K_REG) { at(0,56); ui(U_REGHINT); }
        show_toast();
        if (kind == K_UI && base == U_MENU) { at(0,56); ui(U_START); ui(U_COMBO + p); }
        refreshscreen();
        uint8_t k = key();
        if ((k & KEY_START) && rows == 6)
        {
            read_seq();
            uint32_t v = seq_index();
            if (v < n) return v;
            continue;
        }
        if ((k & KEY_START) && kind == K_REG)
        {
            uint8_t keep = argn;
            argn = 255;
            slen = 0;
            while (slen < 6 && regname[p*6+slen]) { sbuf[slen] = regname[p*6+slen]; slen++; }
            if (keyboard(6))
            {
                for (uint8_t i = 0; i < 6; i++) regname[p*6+i] = i < slen ? sbuf[i] : 0;
                dirty = 1;
            }
            argn = keep;
        }
        if (k & KEY_LEFT) p = p ? p - 1 : n - 1;
        if (k & KEY_RIGHT) p = p + 1 < n ? p + 1 : 0;
        if (k & KEY_UP)
        {
            if (p >= cols) p -= cols;
            else while (p + cols < n) p += cols;
        }
        if (k & KEY_DOWN) p = p + cols < n ? p + cols : p % cols;
        if (k & KEY_SELECT)
        {
            if (kind == K_CMD) show_doc(ids[p]);
            if (kind == K_CAT) cat_doc(p);
            if (kind == K_PARAM || kind == K_REG || kind == K_REF) show_doc(cur_op);
        }
        if (k & KEY_A) return p;
        if (k & KEY_B) return 255;
    }
    return 255;
}

/* AZERTY keyboard, telnet.c style; shift lasts one key. Edits sbuf/slen */
uint8_t keyboard(uint8_t max)
{
    uint8_t row = 1, col = 0, shift = 0, pos = slen;
    layer = 0;
    while (1)
    {
        fillrect(0,0,128,64,0);
        at(0,0);
        if (argn != 255) { param_name(cur_op,argn); ch(':'); }
        counter(slen,max);
        at(0,8);
        for (uint8_t i = pos > 30 ? pos - 30 : 0; i <= slen && cx < 126; i++)
        {
            if (i == pos) fillrect(cx, 15, 3, 1, 1);
            if (i < slen) ch(sbuf[i]); else ch(' ');
        }
        uint32_t keys = ui_at[U_LAYER + (layer ? 2 : shift)];
        for (uint8_t i = 0; i < 40; i++)
        {
            uint8_t x = 4 + (i % 10) * 12, y = 17 + (i / 10) * 8;
            uint8_t on = row * 10 + col == i;
            if (on) fillrect(x,y-1,8,7,1);
            drawchar(blob[keys+i], x+2, y, on ? 0 : 1);
        }
        for (uint8_t i = 0; i < 5; i++)
        {
            uint8_t x = i * 26;
            uint8_t on = (row == 4 && col == i) || (i == 0 && shift) || (i == 1 && layer);
            if (on) fillrect(x,52,24,9,1);
            uint32_t a = ui_at[U_BUTTON + i];
            for (uint8_t j = 0; blob[a+j]; j++) drawchar(blob[a+j], x+2+j*4, 54, on ? 0 : 1);
        }
        refreshscreen();
        uint8_t k = key();
        uint8_t cols = row == 4 ? 5 : 10;
        if (k & KEY_LEFT) col = col ? col - 1 : cols - 1;
        if (k & KEY_RIGHT) col = col + 1 < cols ? col + 1 : 0;
        if (k & (KEY_UP|KEY_DOWN))
        {
            uint8_t was = row;
            row = (row + (k & KEY_UP ? 4 : 1)) % 5;
            if (row == 4) col /= 2;
            else if (was == 4) col *= 2;
        }
        if (k & KEY_SELECT) shift = !shift;
        uint8_t add = 0, del = 0;
        if (k & KEY_A)
        {
            if (row < 4) { add = blob[keys + row*10 + col]; shift = 0; }
            else if (col == 0) shift = !shift;
            else if (col == 1) layer = !layer;
            else if (col == 2) add = ' ';
            else if (col == 3) del = 1;
            else return 1;
        }
        if (k & KEY_B)
        {
            uint8_t moved = 0, last = KEY_B;
            while (getkey() & KEY_B)
            {
                uint8_t now = getkey(), fresh = now & ~last;
                last = now;
                if (fresh & KEY_LEFT) { moved = 1; if (pos) pos--; }
                if (fresh & KEY_RIGHT) { moved = 1; if (pos < slen) pos++; }
                if (fresh & KEY_DPAD)
                {
                    fillrect(0,8,128,8,0);
                    at(0,8);
                    for (uint8_t i = pos > 30 ? pos - 30 : 0; i < slen && cx < 126; i++) { if (i == pos) fillrect(cx, 15, 3, 1, 1); ch(sbuf[i]); }
                    if (pos == slen) fillrect(cx, 15, 3, 1, 1);
                    refreshscreen();
                }
                sleep(33);
            }
            prev = getkey();
            if (!moved) { if (!slen) return 0; del = 1; }
        }
        if (add && slen < max)
        {
            for (uint8_t i = slen; i > pos; i--) sbuf[i] = sbuf[i-1];
            sbuf[pos++] = add; slen++;
        }
        if (del && pos)
        {
            for (uint8_t i = pos; i < slen; i++) sbuf[i-1] = sbuf[i];
            pos--; slen--;
        }
        if (k & KEY_START) return 1;
    }
    return 0;
}

uint8_t long_press(uint8_t button);
uint8_t number(uint32_t *v, uint8_t isbyte, uint8_t step_no, uint8_t total)
{
    uint8_t pos = 0, mode = 0;
    uint32_t x = *v;
    uint32_t max = isbyte ? 255 : 0xffffffff;
    while (1)
    {
        uint8_t base = 16;
        uint8_t digits = isbyte ? 2 : 8;
        if (mode == 1) { base = 10; digits = isbyte ? 3 : 10; }
        if (mode == 2) { base = 2; digits = isbyte ? 8 : 32; }
        if (pos >= digits) pos = digits - 1;
        fillrect(0,0,128,64,0);
        counter(step_no,total);
        at(0,0); if (argn != 255) param_name(cur_op,argn);
        at(0,10); ui(U_HEX + mode);
        at(0,24); num(x,base,digits);
        drawchar('^',pos*4,32,1);
        at(0,56); ui(U_HINT);
        refreshscreen();
        uint8_t k = key();
        uint32_t st = 1;
        for (uint8_t i = pos + 1; i < digits; i++) st *= base;
        uint32_t d = (x / st) % base;
        if (k & KEY_UP) { if (d + 1 < base && max - x >= st) x += st; else x -= st * d; }
        if (k & KEY_DOWN)
        {
            if (d) x -= st;
            else for (uint8_t i = 1; i < base && max - x >= st; i++) x += st;
        }
        if ((k & KEY_LEFT) && pos) pos--;
        if ((k & KEY_RIGHT) && pos + 1 < digits) pos++;
        if (k & KEY_START) show_doc(cur_op);
        if (k & KEY_SELECT)
        {
            if (long_press(KEY_SELECT)) x = calc > max ? max : calc;
            else { mode = mode < 2 ? mode + 1 : 0; pos = 0; }
        }
        if (k & KEY_A) { *v = x; return 1; }
        if (k & KEY_B) return 0;
    }
    return 0;
}

/* ---- files ---- */
void ext_path(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t n = 0;
    while (n < 8 && name[n]) { path[n] = name[n]; n++; }
    path[n++] = '.'; path[n++] = a; path[n++] = b; path[n++] = c; path[n] = 0;
}
void make_path(uint8_t b, uint8_t c)
{
    uint8_t n = 0;
    while (n < 8 && name[n]) { path[n] = name[n]; n++; }
    path[n++] = '.'; path[n++] = b == 't' ? 's' : 'u'; path[n++] = b; path[n++] = c; path[n] = 0;
    if (b == 't') path[n-3] = 's';
}
void src_path(void) { make_path('l','a'); }
void bin_path(void) { make_path('l','c'); }
void str_path(void) { make_path('t','r'); }
void rom_path(void) { ext_path('r','o','m'); }
void work_path(void) { memset(path,0,14); path[0]='w'; path[1]='o'; path[2]='r'; path[3]='k'; path[4]='.'; path[5]='t'; path[6]='m'; path[7]='p'; }
void undo_path(void) { memset(path,0,14); path[0]='u'; path[1]='n'; path[2]='d'; path[3]='o'; path[4]='.'; path[5]='t'; path[6]='m'; path[7]='p'; }

uint8_t write_all(uint32_t h, uint8_t *data, uint32_t len)
{
    uint32_t done = 0;
    while (done < len)
    {
        uint32_t n = fswrite(h, data + done, len - done);
        if (n == 0xffffffff || !n) return 0;
        done += n;
    }
    return 1;
}
/* one fsread can return less than asked (2048 bytes at most), so loop */
uint8_t read_all(uint32_t h, uint8_t *data, uint32_t len)
{
    uint32_t done = 0;
    while (done < len)
    {
        uint32_t n = fsread(h, data + done, len - done);
        if (n == 0xffffffff || !n) return 0;
        done += n;
    }
    return 1;
}
/* read or write len bytes at a position of the file in path */
uint8_t block(uint8_t *data, uint32_t pos, uint32_t len, uint8_t wr)
{
    uint32_t h = fsopen(path, wr ? (FS_WRITE | FS_CREATE) : FS_READ);
    if (h == 0xffffffff) return 0;
    uint8_t ok = fsseek(h, pos, FS_SEEK_SET) == pos;
    if (ok)
    {
        if (wr) ok = write_all(h, data, len);
        else ok = fsread(h, data, len) == len;
    }
    fsclose(h);
    return ok;
}

/* copy the slots in use between work.tmp and name.str; unused ones are zeroed */
uint8_t copy_strings(uint8_t to_work)
{
    if (to_work) work_path(); else rom_path();
    uint32_t h = fsopen(path, to_work ? (FS_WRITE | FS_CREATE | FS_TRUNC) : (FS_WRITE | FS_CREATE));
    if (h == 0xffffffff) return 0;
    uint8_t ok = 1;
    if (to_work)
    {
        rom_path();
        uint32_t r = fsopen(path, FS_READ);
        if (r == 0xffffffff) str_path(); else fsclose(r);
    }
    else work_path();
    /* one pass over the program to see which slots are in use */
    uint8_t has[STRN];
    memset(has, 0, STRN);
    for (uint16_t i = 0; i < count; i++)
        if (cmd_of(i) == STRING) { uint8_t n = pb(i,0); if (n < STRN) has[n] = 1; }
    for (uint8_t id = 0; id < STRN; id++)
    {
        memset(io, 0, SLOT);
        if (has[id]) block(io, id * SLOT, SLOT, 0);
        if (!write_all(h, io, SLOT)) ok = 0;
    }
    fsclose(h);
    return ok;
}
/* text in sbuf goes into the line's slot */
void put_string(struct Line *l)
{
    memset(io, 0, SLOT);
    memcpy(io, sbuf, l->p[1]);
    work_path();
    if (!block(io, l->p[0] * SLOT, SLOT, 1)) message(8);
}

/* ---- undo: ring of 16 records in undo.tmp ---- */
void ring_path(uint8_t r) { undo_path(); if (r) path[0] = 'r'; }
void hist(uint8_t r, uint8_t op, uint16_t i)
{
    rec[0] = op | chain; rec[1] = i; rec[2] = i >> 8;
    struct Line hl;
    get_line(i, &hl);
    memcpy(&rec[3], &hl, LSIZE);
    memset(io, 0, SLOT);
    if (hl.cmd == STRING) { work_path(); block(io, hl.p[0] * SLOT, SLOT, 0); }
    ring_path(r);
    if (!block(rec, und_head[r] * UREC, REC, 1) || !block(io, und_head[r] * UREC + REC, SLOT, 1)) return;
    und_head[r] = (und_head[r] + 1) % UNDOS;
    if (und_n[r] < UNDOS) und_n[r]++;
}
void log_op(uint8_t op, uint16_t i) { hist(0, op, i); und_n[1] = 0; dirty = 1; }
void forget(void) { und_n[0] = 0; und_n[1] = 0; }
void swap(uint16_t i)
{
    struct Line a, b;
    get_line(i, &a);
    get_line(i+1, &b);
    set_line(i, &b);
    set_line(i+1, &a);
}
/* r=0 undo, r=1 redo */
uint16_t undo(uint16_t cur, uint8_t r)
{
    if (!und_n[r]) { message(11); return cur; }
    uint8_t more = 1;
    chain = 0;
    while (more && und_n[r])
    {
        uint8_t h = (und_head[r] + UNDOS - 1) % UNDOS;
        ring_path(r);
        if (!block(rec2, h * UREC, REC, 0)) { message(10); break; }
        und_head[r] = h; und_n[r]--;
        uint16_t i = rec2[1] | ((uint16_t)rec2[2] << 8);
        uint8_t op = rec2[0] & 127;
        more = rec2[0] & CHAIN;
        hist(1 - r, op == OP_INS ? OP_DEL : (op == OP_DEL ? OP_INS : op), i);
        chain = CHAIN;
        if (op == OP_INS) remove_line(i);
        if (op == OP_DEL || op == OP_SET)
        {
            struct Line ul;
            memcpy(&ul, &rec2[3], LSIZE);
            if (op == OP_DEL) ins_line(i, &ul);
            else set_line(i, &ul);
            if (ul.cmd == STRING)
            {
                ring_path(r);
                if (block(io, h * UREC + REC, SLOT, 0)) { work_path(); block(io, ul.p[0] * SLOT, SLOT, 1); }
            }
        }
        if (op == OP_SWAP) swap(i);
        cur = i;
    }
    chain = 0;
    dirty = 1;
    return cur > count ? count : cur;
}

/* does line k point at label/string id? */
uint8_t refers(uint16_t k, uint8_t kind, uint8_t id)
{
    uint8_t c = cmd_of(k);
    if (c >= COMMENT) return 0;
    struct Line l;
    get_line(k, &l);
    for (uint8_t j = 0; arg_type(c,j); j++)
        if (arg_type(c,j) == (kind == LABEL ? 't' : 'S') && get_arg(&l,j) == id) return 1;
    return 0;
}
/* label/string: next line using it. instruction: the label/string it uses */
uint16_t jump_ref(uint16_t i)
{
    struct Line l;
    get_line(i, &l);
    uint8_t c = l.cmd;
    if (c == LABEL || c == STRING)
    {
        uint16_t k = i;
        for (uint16_t n = 1; n < count; n++)
        {
            k = k + 1 < count ? k + 1 : 0;
            if (refers(k, c, l.p[0])) return k;
        }
    }
    else if (c < NCMD) for (uint8_t j = 0; arg_type(c,j); j++)
    {
        uint8_t t = arg_type(c,j);
        if (t == 't' || t == 'S')
        {
            uint16_t k = find(t == 't' ? LABEL : STRING, get_arg(&l,j));
            if (k != NONE) return k;
        }
    }
    return i;
}
/* delete lines lo..hi as one undo step, asking first if something outside uses them */
uint8_t delete_lines(uint16_t lo, uint16_t hi)
{
    uint8_t used = 0;
    for (uint16_t i = lo; i <= hi; i++)
        if (cmd_of(i) == LABEL || cmd_of(i) == STRING)
            for (uint16_t k = 0; k < count; k++)
                if ((k < lo || k > hi) && refers(k, cmd_of(i), pb(i,0))) used = 1;
    if (used)
    {
        fillrect(0,0,128,64,0);
        at(0,28); ui(U_USED);
        refreshscreen();
        uint8_t k = 0;
        while (!(k & (KEY_A|KEY_B))) k = key();
        if (k & KEY_B) return 0;
    }
    chain = 0;
    for (uint16_t n = hi - lo + 1; n; n--) { log_op(OP_DEL,lo); remove_line(lo); chain = CHAIN; }
    chain = 0;
    return 1;
}
/* move lines lo..hi one step (dir 0 up, 1 down) */
uint8_t move_block(uint16_t lo, uint16_t hi, uint8_t down)
{
    if (down ? hi + 1 >= count : !lo) return 0;
    chain = 0;
    for (uint16_t n = 0; n <= hi - lo; n++)
    {
        uint16_t i = down ? hi - n : lo - 1 + n;
        log_op(OP_SWAP,i); swap(i);
        chain = CHAIN;
    }
    chain = 0;
    return 1;
}
/* copy lines below themselves; labels and strings are skipped (unique IDs) */
void copy_block(uint16_t lo, uint16_t hi)
{
    uint16_t to = hi + 1;
    chain = 0;
    for (uint16_t i = lo; i <= hi; i++)
    {
        if (cmd_of(i) == LABEL || cmd_of(i) == STRING) continue;
        struct Line l;
        get_line(i, &l);
        if (!ins_line(to, &l)) { message(3); break; }
        log_op(OP_INS,to);
        to++;
        chain = CHAIN;
    }
    chain = 0;
}
/* true if the button stays down for ~0.4s */
uint8_t long_press(uint8_t button)
{
    uint8_t n = 0;
    while (n < 12 && (getkey() & button)) { sleep(33); n++; }
    prev = getkey();
    return n == 12;
}

/* keeps the line's ID; the caller stores sbuf with put_string() after logging */
uint8_t edit_string(struct Line *l, uint8_t fresh)
{
    uint8_t id = l->p[0];
    if (fresh)
    {
        id = 0;
        while (id < STRN && find(STRING,id) != NONE) id++;
        if (id == STRN) { message(12); return 0; }
    }
    slen = 0;
    if (!fresh && l->p[1])
    {
        work_path();
        if (block(io, l->p[0] * SLOT, l->p[1], 0)) { slen = l->p[1]; memcpy(sbuf, io, slen); }
    }
    if (!keyboard(64)) return 0;
    memset(l->p, 0, PAY);
    l->p[0] = id;
    l->p[1] = slen;
    for (uint8_t i = 0; i < slen && i < 8; i++) l->p[2+i] = sbuf[i];
    return 1;
}

/* label name or comment text stored inside the line */
uint8_t edit_inline(struct Line *l, uint8_t from, uint8_t max)
{
    slen = 0;
    while (slen < max && l->p[from+slen]) { sbuf[slen] = l->p[from+slen]; slen++; }
    if (!keyboard(max)) return 0;
    for (uint8_t i = 0; i < max; i++) l->p[from+i] = i < slen ? sbuf[i] : 0;
    return 1;
}

uint8_t arg_input(struct Line *l, uint8_t j)
{
    uint8_t n = 0;
    uint8_t total = arg_count(l->cmd);
    uint8_t t = arg_type(l->cmd, j);
    cur_op = l->cmd;
    if (t == 's')
    {
        uint8_t off = offset(l,j);
        slen = l->p[off];
        for (uint8_t i = 0; i < slen; i++) sbuf[i] = l->p[off+1+i];
        if (!keyboard(16)) return 0;
        l->p[off] = slen;
        for (uint8_t i = 0; i < slen; i++) l->p[off+1+i] = sbuf[i];
    }
    else if (t == 'r')
    {
        pstart = lastreg[j];
        uint8_t r = pick(16,K_REG,0,j+1,total);
        if (r == 255) return 0;
        lastreg[j] = r;
        set_arg(l,j,r);
    }
    else if (t == 't' || t == 'S')
    {
        uint8_t kind = t == 't' ? LABEL : STRING;
        for (uint16_t i = 0; i < count && n < IDN; i++) if (cmd_of(i) == kind) ids[n++] = i;
        if (!n) { message(t == 't' ? 0 : 4); return 0; }
        uint8_t s = pick(n,K_REF,0,j+1,total);
        if (s == 255) return 0;
        set_arg(l,j,pb(ids[s],0));
    }
    else
    {
        uint32_t v = get_arg(l,j);
        if (!number(&v, t == 'b', j+1, total)) return 0;
        set_arg(l,j,v);
    }
    return 1;
}

uint8_t edit_arg(struct Line *l, uint8_t j)
{
    cur_op = l->cmd;
    argn = j;
    uint8_t ok = arg_input(l,j);
    argn = 255;
    return ok;
}

void use_recent(uint8_t c)
{
    uint8_t i = 0;
    while (i < nrec && recent[i] != c) i++;
    if (i == nrec && nrec < 6) nrec++;
    if (i > 5) i = 5;
    while (i) { recent[i] = recent[i-1]; i--; }
    recent[0] = c;
}

uint8_t build(struct Line *l)
{
    while (1)
    {
        if (quick != 255)
        {
            memset(l, 0, LSIZE);
            l->cmd = quick;
            quick = 255;
            uint8_t total = arg_count(l->cmd);
            for (uint8_t j = 0; j < total; j++) if (!edit_arg(l,j)) return 0;
            use_recent(l->cmd);
            return 1;
        }
        uint8_t cat = pick(NCAT,K_CAT,0,0,0);
        if (cat == 255) return 0;
        memset(l, 0, LSIZE);
        if (!cat)
        {
            l->cmd = LABEL;
            while (l->p[0] < IDN && find(LABEL,l->p[0]) != NONE) l->p[0]++;
            if (l->p[0] == IDN) { message(3); return 0; }
            return edit_inline(l,1,8);
        }
        if (cat == CAT_STRING) { l->cmd = STRING; return edit_string(l,1); }
        if (cat == CAT_COMMENT) { l->cmd = COMMENT; return edit_inline(l,0,22); }
        uint8_t n = 0;
        if (cat == CAT_RECENT) { n = nrec; for (uint8_t i = 0; i < 6; i++) ids[i] = recent[i]; if (!n) { message(14); continue; } }
        else for (uint8_t i = 0; i < NCMD; i++) if (cmds[i].cat == cat) ids[n++] = i;
        catsel = cat;
        uint8_t s = pick(n,K_CMD,0,0,0);
        if (s == 255) continue;
        l->cmd = ids[s];
        uint8_t total = arg_count(l->cmd);
        for (uint8_t j = 0; j < total; j++) if (!edit_arg(l,j)) return 0;
        use_recent(l->cmd);
        return 1;
    }
    return 0;
}

void edit(uint16_t i)
{
    struct Line l;
    edit_line = i;
    while (1)
    {
        get_line(i, &l);
        uint8_t c = l.cmd;
        if (c >= COMMENT)
        {
            uint8_t ok;
            if (c == STRING) ok = edit_string(&l,0);
            else if (c == LABEL) ok = edit_inline(&l,1,8);
            else ok = edit_inline(&l,0,22);
            if (ok)
            {
                log_op(OP_SET,i); set_line(i,&l); if (c == STRING) put_string(&l);
            }
            return;
        }
        uint8_t n = arg_count(c);
        for (uint8_t j = 0; j < n; j++) ids[j] = j;
        ids[n] = 8;
        cur_op = c;
        uint8_t s = pick(n+1,K_PARAM,0,0,0);
        if (s == 255) return;
        if (s == n) { if (!build(&l)) continue; }
        else if (!edit_arg(&l, s)) continue;
        log_op(OP_SET,i);
        set_line(i,&l);
        if (l.cmd == STRING) put_string(&l);
        if (l.cmd >= COMMENT) return;
    }
}

uint8_t insert(uint16_t i)
{
    struct Line l;
    if (count >= MAXL) { message(3); return 0; }
    if (!build(&l)) return 0;
    if (!ins_line(i,&l)) { message(3); return 0; }
    log_op(OP_INS,i);
    if (l.cmd == STRING) put_string(&l);
    return 1;
}

/* ---- assemble ---- */
uint32_t size_of(struct Line *l)
{
    if (l->cmd >= COMMENT) return 0;
    if (l->cmd == SETSPR || l->cmd == SETMAP) return 6;
    uint32_t s = 1;
    uint8_t off = 0;
    for (uint8_t j = 0; arg_type(l->cmd,j); j++)
    {
        uint8_t t = arg_type(l->cmd,j);
        uint8_t w = width(l,j,off);
        if (t == 's') { memcpy(sbuf, &l->p[off+1], w-1); s += unesc(sbuf, w-1) + 2; }
        else if (t == 'S') s = 12;   /* setstr = two setreg */
        else s += w;
        off += w;
    }
    return s;
}
/* offsets are worked out when needed instead of kept in tables */
uint32_t label_at(uint8_t id)
{
    uint32_t pc = 0;
    for (uint16_t i = 0; i < count; i++)
    {
        if (cmd_of(i) == LABEL && pb(i,0) == id) break;
        struct Line l;
        get_line(i, &l);
        pc += size_of(&l);
    }
    return pc;
}
/* unescaped String line i, left in sbuf */
uint8_t str_load(uint16_t i)
{
    work_path();
    uint8_t len = pb(i,1);
    if (!len || !block(sbuf, pb(i,0) * SLOT, len, 0)) return 0;
    return unesc(sbuf, len);
}

/* output goes straight to the file through io[] */
void flush(void)
{
    if (out_n && !write_all(out_h, io, out_n)) out_ok = 0;
    out_n = 0;
}
void emit(uint8_t b)
{
    io[out_n++] = b;
    if (out_n == SLOT) flush();
}
void emit_n(uint8_t *p, uint8_t n) { for (uint8_t i = 0; i < n; i++) emit(p[i]); }
void emit32(uint32_t v) { emit(v >> 24); emit(v >> 16); emit(v >> 8); emit(v); }

/* 1 ok; 0 with err_line set (NONE = empty, 0xfffe = write error) */
uint8_t assemble(void)
{
    /* check everything first so a bad program leaves the old .ulc alone */
    err_line = NONE;
    uint32_t code = 0;
    uint8_t nspr = 0, nmap = 0;
    for (uint16_t i = 0; i < count; i++)
    {
        struct Line l;
        get_line(i, &l);
        uint8_t c = l.cmd;
        code += size_of(&l);
        if (c >= COMMENT) continue;
        if (c == SETSPR && l.p[1] < 32 && l.p[1] >= nspr) nspr = l.p[1] + 1;
        if (c == SETMAP && l.p[1] < 4 && l.p[1] >= nmap) nmap = l.p[1] + 1;
        for (uint8_t j = 0; arg_type(c,j); j++)
        {
            uint8_t t = arg_type(c,j);
            if ((t == 't' && find(LABEL, get_arg(&l,j)) == NONE) ||
                (t == 'S' && find(STRING, get_arg(&l,j)) == NONE)) { err_line = i; return 0; }
        }
    }
    if (!code) return 0;
    bin_path();
    out_h = fsopen(path, FS_WRITE | FS_CREATE | FS_TRUNC);
    err_line = 0xfffe;
    if (out_h == 0xffffffff) return 0;
    out_n = 0; out_ok = 1;
    uint32_t data = code;
    for (uint16_t i = 0; i < count; i++) if (cmd_of(i) == STRING) data += str_load(i);
    for (uint16_t i = 0; i < count; i++)
    {
        struct Line l;
        get_line(i, &l);
        uint8_t c = l.cmd;
        if (c >= COMMENT) continue;
        if (c == SETSTR)
        {
            uint32_t where = code;
            uint16_t k = 0;
            while (!(cmd_of(k) == STRING && pb(k,0) == l.p[2]))
            {
                if (cmd_of(k) == STRING) where += str_load(k);
                k++;
            }
            emit(0x40); emit(l.p[0]); emit32(where);
            emit(0x40); emit(l.p[1]); emit32(str_load(k));
            continue;
        }
        if (c == SETSPR || c == SETMAP)
        {
            uint32_t where = data + l.p[1] * 8;
            if (c == SETMAP) where = data + nspr * 8 + l.p[1] * 128;
            emit(0x40); emit(l.p[0]); emit32(where);
            continue;
        }
        emit(cmds[c].op);
        uint8_t off = 0;
        for (uint8_t j = 0; arg_type(c,j); j++)
        {
            uint8_t t = arg_type(c,j);
            uint8_t w = width(&l,j,off);
            if (t == 't') emit32(label_at(get_arg(&l,j)));
            else if (t == 's')
            {
                memcpy(sbuf, &l.p[off+1], w-1);
                uint8_t len = unesc(sbuf, w-1);
                emit(0); emit(len); emit_n(sbuf, len);
            }
            else emit_n(&l.p[off], w);
            off += w;
        }
    }
    for (uint16_t i = 0; i < count; i++)
        if (cmd_of(i) == STRING) { uint8_t len = str_load(i); emit_n(sbuf, len); }
    rom_path();
    for (uint8_t i = 0; i < nspr + nmap; i++)
    {
        uint8_t len = i < nspr ? 8 : 128;
        uint32_t from = i < nspr ? SPR_AT + i * 8 : MAP_AT + (i - nspr) * 128;
        memset(sbuf, 0, len);
        block(sbuf, from, len, 0);
        emit_n(sbuf, len);
    }
    flush();
    fsclose(out_h);
    return out_ok;
}

/* .ula: count low, 0xA4, count high, lines as [size][cmd][params], 96 bytes of register names */
uint8_t save_source(void)
{
    src_path();
    /* never overwrite a file in the old format: convert it first */
    if (block(io, 0, 2, 0) && (io[1] == 0xA2 || io[1] == 0xA3)) { message(10); return 0; }
    out_h = fsopen(path, FS_WRITE | FS_CREATE | FS_TRUNC);
    uint8_t ok = 0;
    if (out_h != 0xffffffff)
    {
        out_n = 0; out_ok = 1;
        emit(count); emit(0xA4); emit(count >> 8);
        for (uint16_t i = 0; i < count; i++)
        {
            struct Line l;
            get_line(i, &l);
            uint8_t len = pack_len(&l);
            emit(len); emit_n((uint8_t *)&l, len);
        }
        emit_n((uint8_t *)regname, 96);
        flush();
        fsclose(out_h);
        ok = out_ok;
    }
    if (ok) ok = copy_strings(0);
    if (ok) dirty = 0; else message(2);
    return ok;
}
uint8_t load_source(void)
{
    src_path();
    if (!block(io, 0, 3, 0) || io[1] != 0xA4) return 0;
    uint16_t n = io[0] | ((uint16_t)io[2] << 8);
    if (n > MAXL) return 0;
    uint32_t h = fsopen(path, FS_READ);
    if (h == 0xffffffff) return 0;
    uint32_t size = fsseek(h, 0, FS_SEEK_END);
    /* check every record before replacing the program */
    uint32_t p = 3;
    uint8_t ok = 1;
    for (uint16_t i = 0; ok && i < n; i++)
    {
        ok = fsseek(h, p, FS_SEEK_SET) == p && fsread(h, io, 1) == 1 && io[0] && io[0] <= LSIZE;
        p += io[0] + 1;
    }
    if (ok) ok = p + 96 == size && fsseek(h, 3, FS_SEEK_SET) == 3;
    if (!ok) { fsclose(h); return 0; }
    uint16_t at_ = 0, k = 0;
    for (uint16_t i = 0; ok && i < n; i++)
    {
        ok = read_all(h, io, 1) && read_all(h, &io[1], io[0]);
        memset(&cache[k * LSIZE], 0, LSIZE);
        if (ok) memcpy(&cache[k * LSIZE], &io[1], io[0]);
        k++;
        if (ok && (k == CN || i + 1 == n)) { ok = lio(cache, at_, k, 1); at_ += k; k = 0; }
    }
    if (ok) ok = read_all(h, (uint8_t *)regname, 96);
    fsclose(h);
    count = ok ? n : 0;
    changed();
    forget();
    if (!ok) return 0;
    dirty = 0;
    copy_strings(1);
    return 1;
}

uint8_t discard_ok(void);
/* type a file name into name[]; 0 if cancelled or invalid */
uint8_t ask_name(void)
{
    slen = 0;
    while (slen < 8 && name[slen]) { sbuf[slen] = name[slen]; slen++; }
    if (!keyboard(8) || !slen) return 0;
    for (uint8_t i = 0; i < slen; i++)
    {
        char c = sbuf[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) { message(13); return 0; }
    }
    memset(name, 0, 9);
    memcpy(name, sbuf, slen);
    return 1;
}
void new_file(void)
{
    if (!ask_name()) return;
    count = 0; changed(); forget(); dirty = 1;
    memset(regname, 0, 96);
    copy_strings(1);
}

void save_session(uint16_t cur)
{
    sess[0] = 0xA5;
    memcpy(&sess[1], name, 9);
    sess[10] = cur; sess[19] = cur >> 8;
    save(sess, 20);
}
void toggle_fav(uint8_t c)
{
    uint8_t free = 255;
    for (uint8_t i = 11; i < 19; i++)
    {
        if (sess[i] == c + 1) { sess[i] = 0; return; }
        if (!sess[i]) free = i;
    }
    if (free != 255) sess[free] = c + 1;
}
/* rename or delete name.ula/.rom/.ulc; name[] holds the old one, to may be 0 */
uint8_t file_each(uint8_t rename)
{
    uint8_t ok = 0;
    char old[9];
    memcpy(old, name, 9);
    for (uint8_t k = 0; k < 3; k++)
    {
        memcpy(name, old, 9);
        if (k == 0) src_path(); else if (k == 1) rom_path(); else bin_path();
        uint32_t r;
        if (rename)
        {
            memcpy(path2, path, 14);
            memcpy(name, tmp, 9);
            if (k == 0) src_path(); else if (k == 1) rom_path(); else bin_path();
            r = fsrename(path2, path);
        }
        else r = fsdelete(path);
        if (!k && r != 0xffffffff && r) ok = 1;
        if (!k && !r) ok = 1;
    }
    memcpy(name, old, 9);
    return ok;
}
/* returns 1 if another program was loaded */
uint8_t files_menu(void)
{
    memcpy(path, ".", 2);
    uint32_t h = fsopendir(path);
    uint8_t nf = 0;
    memset(sbuf, 0, 144);
    if (h != 0xffffffff)
    {
        while (nf < 16)
        {
            uint32_t type = fsreaddir(h, io, 32);
            if (!type || type == 0xffffffff) break;
            uint8_t n = 0;
            while (io[n]) n++;
            if (type != 1 || n < 5 || n > 12 || io[n-4] != '.' || io[n-3] != 'u' || io[n-2] != 'l' || io[n-1] != 'a') continue;
            memcpy(&sbuf[nf*9], io, n - 4);
            nf++;
        }
        fsclose(h);
    }
    if (!nf) { message(9); return 0; }
    uint8_t s = pick(nf,K_FILE,0,0,0);
    if (s == 255) return 0;
    char cur_name[9], sel[9];
    memcpy(cur_name, name, 9);
    memcpy(sel, &sbuf[s*9], 9);
    uint8_t act = pick(3,K_UI,U_FILEOP,0,0);
    uint8_t mine = 1;
    for (uint8_t i = 0; i < 9; i++) { if (sel[i] != cur_name[i]) mine = 0; if (!sel[i]) break; }
    if (act == 0 && discard_ok())
    {
        memcpy(name, sel, 9);
        if (load_source()) return 1;
        message(10);
    }
    if (act == 1)
    {
        memcpy(name, sel, 9);
        if (ask_name())
        {
            memcpy(tmp, name, 9);
            memcpy(name, sel, 9);
            if (!file_each(1)) message(U_NORENAME);
            else if (mine) memcpy(cur_name, tmp, 9);
        }
    }
    if (act == 2)
    {
        fillrect(0,0,128,64,0);
        at(0,28); ui(U_DELFILE);
        refreshscreen();
        uint8_t k = 0;
        while (!(k & (KEY_A|KEY_B))) k = key();
        if (k & KEY_A) { memcpy(name, sel, 9); file_each(0); if (mine) dirty = 1; }
    }
    memcpy(name, cur_name, 9);
    return 0;
}
/* left to right with * and / binding tighter than + and -; accepts 0x.. */
uint32_t eval(void)
{
    uint32_t total = 0, term = 0;
    uint8_t i = 0, mul = 0, minus = 0;
    while (i < slen)
    {
        uint32_t v = 0;
        uint8_t base = 10;
        if (sbuf[i] == '0' && sbuf[i+1] == 'x' && i + 1 < slen) { base = 16; i += 2; }
        while (i < slen)
        {
            uint8_t d = sbuf[i];
            if (d >= '0' && d <= '9') d -= '0';
            else if (base == 16 && d >= 'a' && d <= 'f') d -= 'a' - 10;
            else if (base == 16 && d >= 'A' && d <= 'F') d -= 'A' - 10;
            else break;
            v = v * base + d;
            i++;
        }
        if (mul == 1) term *= v; else if (mul == 2) term = v ? term / v : 0; else term = v;
        uint8_t op = i < slen ? sbuf[i++] : '+';
        if (op == '*') mul = 1;
        else if (op == '/') mul = 2;
        else
        {
            if (minus) total -= term; else total += term;
            minus = op == '-';
            mul = 0;
        }
    }
    return total;
}

uint8_t discard_ok(void)
{
    if (!dirty) return 1;
    return pick(2,K_UI,U_NO,0,0) == 1;
}

/* ---- editor view: long lines wrap to more rows ---- */
uint8_t layout(uint16_t i, uint32_t pc, uint8_t y, uint8_t show)
{
    uint8_t rows = 1;
    vis = show;
    if (i == count) { at(24,y); ui(U_NEW); }
    else
    {
        struct Line l;
        get_line(i, &l);
        uint8_t c = l.cmd;
        at(3,y);
        num(pc,16,3);
        cx = c == LABEL ? 18 : 24;
        if (c == LABEL) { ref_name(LABEL,l.p[0]); ch(':'); }
        else if (c == STRING) { ref_name(STRING,l.p[0]); if (l.p[1] > 8) { ch('.'); ch('.'); } }
        else if (c == COMMENT) { ch(';'); for (uint8_t j = 0; j < 22 && l.p[j]; j++) ch(l.p[j]); }
        else
        {
            txt(cmds[c].name);
            cx += 4;
            for (uint8_t j = 0; arg_type(c,j); j++)
            {
                uint32_t x = cx;
                vis = 0;
                draw_value(&l, j);
                uint32_t w = cx - x;
                cx = x;
                vis = show;
                if (x + w > 126 && x > 24) { cx = 24; cy += 8; rows++; }
                draw_value(&l, j);
                cx += 4;
            }
        }
    }
    vis = 1;
    return rows;
}

uint16_t top;
/* bytecode offset of a line, walking from the last one asked for */
uint32_t pc_of(uint16_t line)
{
    struct Line l;
    if (line < ck_line / 2) { ck_line = 0; ck_pc = 0; }
    while (ck_line < line) { get_line(ck_line, &l); ck_pc += size_of(&l); ck_line++; }
    while (ck_line > line) { ck_line--; get_line(ck_line, &l); ck_pc -= size_of(&l); }
    return ck_pc;
}
void draw_editor(uint16_t cur)
{
    if (cur < top) top = cur;
    if (cur - top >= ROWS) top = cur - ROWS + 1;
    while (top < cur)
    {
        uint8_t used = 0;
        for (uint16_t i = top; i <= cur; i++) used += layout(i,0,0,0);
        if (used <= ROWS) break;
        top++;
    }
    uint16_t lo = mark < cur ? mark : cur, hi = mark < cur ? cur : mark;
    fillrect(0,0,128,64,0);
    fillrect(0,0,128,7,1);
    ink = 0;
    at(2,1);
    for (uint8_t i = 0; i < 8 && name[i]; i++) ch(name[i]);
    if (dirty) ch('*');
    counter(cur+1,count);
    ink = 1;
    uint32_t pc = pc_of(top);
    uint8_t row = 0;
    for (uint16_t i = top; i <= count && row < ROWS; i++)
    {
        {
            uint8_t y = 9 + row*8;
            uint8_t rows = layout(i,pc,0,0);
            if (i == cur) { fillrect(0, y-1, 126, rows*8 - 1, 1); ink = 0; }
            else if (i < count && cmd_of(i) == LABEL) fillrect(18, y-1, 108, 1, 1);
            if (mark != NONE && i >= lo && i <= hi && i < count && i != cur) fillrect(0, y, 2, 7, 1);
            layout(i, pc, y, 1);
            ink = 1;
            row += rows;
        }
        if (i < count) { struct Line l; get_line(i, &l); pc += size_of(&l); }
    }
    if (count >= ROWS) fillrect(127, 8 + (uint32_t)56 * top / ((uint32_t)count+1), 1, 56 * ROWS / ((uint32_t)count+1) + 1, 1);
    show_toast();
    refreshscreen();
}

int main(void)
{
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    flag(FLAG_FILESYSTEM, 1);
    vis = 1;
    memcpy(name, "demo", 5);
    uint16_t cur = 0;
    if (load(sess, 20) && sess[0] == 0xA5) { memcpy(name, &sess[1], 9); cur = sess[10] | ((uint16_t)sess[19] << 8); }
    else memset(sess, 0, 20);
    if (!load_source()) cur = 0;
    if (cur > count) cur = count;
    while (1)
    {
        draw_editor(cur);
        uint8_t k = key();
        /* block limits: the marked range, or just the cursor line */
        uint16_t lo = cur, hi = cur;
        if (mark != NONE) { if (mark < cur) lo = mark; else hi = mark; }
        if (hi >= count) hi = count - 1;
        if (k & KEY_START)
        {
            uint8_t btn = read_seq();
            uint8_t s = 255;
            if (btn & KEY_A)
            {
                if (!nrec) { message(14); continue; }
                for (uint8_t i = 0; i < 6; i++) ids[i] = recent[i];
                catsel = NCAT;
                uint8_t r = pick(nrec,K_CMD,0,0,0);
                if (r != 255) { quick = ids[r]; if (insert(cur)) cur++; quick = 255; }
                continue;
            }
            if (btn & KEY_B) { if (insert(cur)) cur++; continue; }
            if (btn & KEY_SELECT)
            {
                uint8_t n = 0;
                for (uint8_t i = 11; i < 19; i++) if (sess[i]) ids[n++] = sess[i] - 1;
                if (!n) { message(U_NOFAV); continue; }
                catsel = NCAT;
                uint8_t r = pick(n,K_CMD,0,0,0);
                if (r != 255) { quick = ids[r]; if (insert(cur)) cur++; quick = 255; }
                continue;
            }
            if (!seqn) s = pick(MENU_N,K_UI,U_MENU,0,0);
            else for (uint8_t i = 0; i < MENU_N; i++)
            {
                uint32_t a = ui_at[U_COMBO + i];
                uint8_t j = 0;
                while (j < seqn && blob[a+j] == letter(seq[j])) j++;
                if (j == seqn && !blob[a+j]) s = i;
            }
            if (s == 0)
            {
                save_source();   /* autosave */
                if (assemble()) message(7);
                else if (err_line == NONE) message(6);
                else if (err_line == 0xfffe) message(8);
                else { cur = err_line; message(5); }
            }
            if (s == 1) insert(cur);
            if (s == 2 || s == 12) { cur = undo(cur, s == 12); mark = NONE; }
            if (s == 13)
            {
                uint8_t n = 0;
                for (uint16_t i = 0; i < count && n < IDN; i++) if (cmd_of(i) == LABEL) ids[n++] = i;
                if (!n) message(U_NOLABEL);
                else { uint8_t r = pick(n,K_REF,0,0,0); if (r != 255) cur = ids[r]; }
            }
            if (s == 14)
            {
                slen = 0;
                if (keyboard(64)) { calc = eval(); message(CALC); }
            }
            if (s == 15 && cur < count && cmd_of(cur) < NCMD) { toggle_fav(cmd_of(cur)); save_session(cur); }
            if (s == 3 && save_source()) { message(1); save_session(cur); }
            if (s == 4 && ask_name() && save_source()) message(1);
            if (s == 10 && discard_ok()) { new_file(); cur = 0; top = 0; mark = NONE; }
            if (s == 5 && files_menu()) { cur = 0; top = 0; mark = NONE; save_session(0); }
            if (s >= 6 && s <= 8 && lo < count)
            {
                uint16_t n = hi - lo + 1;
                if (n > UNDOS) message(U_BIG);
                else if (s == 6)
                {
                    if (count + n > MAXL) message(3);
                    else { copy_block(lo,hi); mark = NONE; cur = hi + 1; }
                }
                else if (move_block(lo,hi,s == 8))
                {
                    if (s == 7) { cur--; if (mark != NONE) mark--; }
                    else { cur++; if (mark != NONE) mark++; }
                }
            }
            if (s == 11)
            {
                if (mark != NONE) mark = NONE;
                else if (cur < count) { mark = cur; message(U_MARKED); }
            }
            if (s == 9 && discard_ok()) { save_session(cur); return 0; }
            continue;
        }
        if (k & KEY_UP) cur = cur ? cur - 1 : count;
        if (k & KEY_DOWN) cur = cur < count ? cur + 1 : 0;
        if (k & KEY_LEFT) cur = !cur ? count : (cur > ROWS ? cur - ROWS : 0);
        if (k & KEY_RIGHT) cur = cur == count ? 0 : (cur + ROWS < count ? cur + ROWS : count);
        if (k & KEY_A)
        {
            mark = NONE;
            if (cur == count) { if (insert(cur)) cur++; }
            else if (long_press(KEY_A)) insert(cur);
            else edit(cur);
        }
        if ((k & KEY_B) && lo < count)
        {
            if (hi - lo >= UNDOS) message(U_BIG);
            else if (delete_lines(lo,hi)) { cur = lo; mark = NONE; }
        }
        if ((k & KEY_SELECT) && cur < count)
        {
            if (long_press(KEY_SELECT)) { cur = jump_ref(cur); continue; }
            uint8_t c = cmd_of(cur);
            if (c < NCMD) show_doc(c);
            else cat_doc(c == LABEL ? 0 : (c == STRING ? CAT_STRING : CAT_COMMENT));
        }
    }
    return 0;
}

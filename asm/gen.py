# Single source for every opcode: op|name|category|args|doc  ->  tables.h
# args: r register, n u32, b u8, s text (max 16), t label
CATS = "Label Data Math Logic Compare Memory Flow Float Graphics Audio Files Network System String Comment Recent".split()
NET = " No net: dst=FFFFFFFF."
FS = " Needs flag 3=1. Fail: FFFFFFFF."
CC = "cond: 0 ==, 1 !=, 2 <, 3 >, 4 <=, 5 >= (unsigned), 6 <, 7 >, 8 <=, 9 >= (signed)."
SPEC = f"""
40|setreg|1|rn|dst=value. 32-bit.
41|movreg|1|rr|dst, src. Copies all 64 bits.
3C|setreg64|1|rnn|dst, high 32 bits, low 32 bits.
48|addreg|2|rrr|dst(3rd)=a+b. Wraps at 2^32.
49|subreg|2|rrr|dst=a-b. Wraps at 2^32.
4A|mulreg|2|rrr|dst=a*b. Wraps at 2^32.
4B|divreg|2|rrr|Unsigned a/b into dst. b=0: dst unchanged.
4C|modreg|2|rrr|Unsigned a%b into dst. b=0: dst unchanged.
4D|addregv|2|rnr|src, value, dst. dst=src+value.
4E|subregv|2|rnr|src, value, dst. dst=src-value.
4F|mulregv|2|rnr|src, value, dst. dst=src*value.
6D|sdivreg|2|rrr|Signed a/b. b=0: unchanged. INT_MIN/-1=INT_MIN.
6E|smodreg|2|rrr|Signed a%b. b=0: unchanged. INT_MIN%-1=0.
33|minreg|2|rrrb|a, b, dst, signed (0 no, else yes).
34|maxreg|2|rrrb|a, b, dst, signed (0 no, else yes).
35|absreg|2|rr|src, dst. 32-bit two's complement absolute.
36|mul64|2|rrrrb|a, b, high, low, signed (0 no, else yes).
30|alu64|2|brrr|sel, a, b, dst. sel: 1 add, 2 sub, 3 mul, 4 udiv, 5 urem, 6 sdiv, 7 srem, 8 and, 9 or, 10 xor, 11 not, 12 neg, 13 shl, 14 shr, 15 sar, 16 eq, 17 ne, 18 <, 19 >, 20 <=, 21 >= (unsigned), 22 eq, 23 ne, 24 <, 25 >, 26 <=, 27 >= (signed), 28 sext8, 29 sext16, 30 sext32, 31 zext32. Shift>=64 gives 0 (sar: sign). Div by 0: dst unchanged.
55|notreg|3|rr|src, dst. Bitwise NOT.
56|orreg|3|rrr|a, b, dst. OR.
57|andreg|3|rrr|a, b, dst. AND.
58|norreg|3|rrr|a, b, dst. NOR.
59|nandreg|3|rrr|a, b, dst. NAND.
5A|xorreg|3|rrr|a, b, dst. XOR.
5B|xnorreg|3|rrr|a, b, dst. XNOR.
75|andregv|3|rnr|src, value, dst. AND.
76|orregv|3|rnr|src, value, dst. OR.
77|xorregv|3|rnr|src, value, dst. XOR.
5C|shlreg|3|rrr|a, amount, dst. Left shift. Amount>=32 gives 0.
5D|shrreg|3|rrr|a, amount, dst. Logical right. >=32 gives 0.
6F|sshrreg|3|rrr|a, amount, dst. Arithmetic right. >=32 gives sign bits.
78|shlregv|3|rbr|src, amount, dst. Left. >=32 gives 0.
79|shrregv|3|rbr|src, amount, dst. Logical right. >=32 gives 0.
7A|sshrregv|3|rbr|src, amount, dst. Arithmetic right. >=32 gives sign bits.
50|compreg|4|rrr|a, b, dst: 0 equal, 1 a>b, 2 a<b (unsigned).
66|eqreg|4|rrr|dst=1 if a==b else 0.
67|neqreg|4|rrr|dst=1 if a!=b else 0.
68|ltreg|4|rrr|dst=1 if a<b, unsigned.
69|gtreg|4|rrr|dst=1 if a>b, unsigned.
6A|lereg|4|rrr|dst=1 if a<=b, unsigned.
6B|gereg|4|rrr|dst=1 if a>=b, unsigned.
71|sltreg|4|rrr|dst=1 if a<b, signed.
72|sgtreg|4|rrr|dst=1 if a>b, signed.
73|slereg|4|rrr|dst=1 if a<=b, signed.
74|sgereg|4|rrr|dst=1 if a>=b, signed.
7B|cmpregv|4|rnrb|src, value, dst, cond. {CC}
03|setbyte|5|nb|addr, value. Store one byte.
04|write|5|ns|addr, text. Copy text to RAM (no null). Escapes: \\n \\t \\\\ \\(byte).
42|loadreg8|5|rn|dst, addr. Zero-extends.
43|loadreg16|5|rn|dst, addr. Big-endian, zero-extends.
44|loadreg32|5|rn|dst, addr. Big-endian.
3D|loadreg64|5|rn|dst, addr. 8 bytes big-endian.
45|storereg8|5|rn|src, addr. Low 8 bits.
46|storereg16|5|rn|src, addr. Low 16 bits, big-endian.
47|storereg32|5|rn|src, addr. 32 bits, big-endian.
3E|storereg64|5|rn|src, addr. All 64 bits.
60|loadregi8|5|rr|addr reg, dst.
61|loadregi16|5|rr|addr reg, dst.
62|loadregi32|5|rr|addr reg, dst.
3F|loadregi64|5|rr|addr reg, dst.
63|storeregi8|5|rr|addr reg, value reg.
64|storeregi16|5|rr|addr reg, value reg.
65|storeregi32|5|rr|addr reg, value reg.
7E|storeregi64|5|rr|addr reg, value reg.
2D|memcpy|5|rrrb|dst, src, length regs, source: 0 RAM, 1 ROM. RAM overlap is safe.
2E|memset|5|rrr|dst, value, length regs.
14|romread8|5|rr|offset reg, dst. Reads program ROM.
15|romread16|5|rr|offset reg, dst. Big-endian.
16|romread32|5|rr|offset reg, dst. Big-endian.
23|romread64|5|rrr|offset reg, high, low.
39|pushr|5|r|Push to value stack. Overflow faults. Size: 64 per docs, 1024 per unilang.h.
3A|popr|5|r|Pop value stack. Underflow faults.
0F|setpc|6|t|Jump to label.
51|ifreg|6|rt|reg, label. Jump if not zero.
52|ifnotreg|6|rt|reg, label. Jump if zero.
7C|jcmp|6|rrbt|a, b, cond, label. {CC}
7D|jcmpv|6|rnbt|a, value, cond, label. {CC}
10|subroutine|6|t|Call label. Return stack is bounded (16 by default).
53|ifsubreg|6|rt|reg, label. Call if not zero.
54|ifnotsubreg|6|rt|reg, label. Call if zero.
11|return|6||Return from call. Underflow faults.
37|jmpreg|6|r|Jump to ROM offset in reg. Bad target faults.
38|callreg|6|r|Call ROM offset in reg. Bounded stack.
12|sleep|6|n|Wait ms. Needs host callback.
00|nop|6||Do nothing.
FF|exit|6||Halt. r0 is the exit code.
21|floatop|7|bbrrr|op, format, left, right, dst. Regs hold RAM addresses. format: 7 f32, 8 f64. op: 1 add, 2 sub, 3 mul, 4 div, 5 neg, 6 ==, 7 !=, 8 <, 9 >, 10 <=, 11 >=, 12 sin, 13 cos, 14 sqrt, 15 atan2(left,right). Compares store 32-bit 0/1.
22|floatcast|7|bbrr|src fmt, dst fmt, src, dst (RAM addr regs). fmt: 1 s8, 2 u8, 3 s16, 4 u16, 5 s32, 6 u32, 7 f32, 8 f64 (9 s64, 10 u64 are for outfmt).
13|refreshscreen|8||Show frame, then clear screen.
17|setpixel|8|rrr|x, y, color.
18|getpixel|8|rrr|x, y, dst. Needs host readback.
24|fillrect|8|rrrrr|x, y, width, height, color. Clipped.
32|drawrect|8|rrrrr|x, y, width, height, color. Outline.
25|drawline|8|rrrrr|x0, y0, x1, y1, color.
31|fillcircle|8|rrrr|x, y, radius, color. Negative radius draws nothing.
2F|fillscreen|8|r|Fill screen with color.
27|setpalette|8|rr|index, rgb555. Used by graphics modes 3, 5, 8, 10.
1F|drawstring|8|rrrrrbrr|x, y, color, addr, length, source (0 RAM, 1 ROM), out x, out y. 4x6 font.
26|blit|8|n|RAM addr of 11 u32 words: x, y, w, h, source, sx, sy, stride, flags, palette, transparent. flags: 1 flip X, 2 flip Y, 4 4bpp, 8 palette (256 bytes), 16 transparent, 32 RAM source, 64 1bpp, 128 2bpp. 1bpp beats 2bpp beats 4bpp.
80|tilemap|8|n|RAM addr of 12 u32 words: map, map w, map h, sheet, stride, scroll x, scroll y, tile w, tile h, flags, palette, transparent. flags: blit flags (1 2 4 8 16 32 64 128) plus 256 map in RAM. Cells round up to 8px.
2A|beep|9|rr|frequency Hz, duration ms. Needs flag 2 >= 1.
2B|audio_command|9|brrr|cmd, a, b, result. cmd: 1 sfx, 2 music, 3 stop, 4 pause, 5 resume, 6 volume, 7 status, 8 pcmstop, 9 pcmvolume, 10 pcmstatus, 11 pcmfree. 8-11 need audio mode 3 else FFFFFFFF.
2C|audio_load|9|rrrrbr|kind (0 sfx 68B, 1 music 4B), index, addr, length, source (0 RAM, 1 ROM), result. 64 slots each.
81|pcm_play|9|rrrrrr|addr (ROM), len, rate, volume 0-255, flags (1 loop), result: voice 0-7 or 255. Mode 3.
82|pcm_stream|9|rrrr|rate, volume, flags (use 0), result: voice or 255. Mode 3.
83|pcm_write|9|rrrr|voice, RAM addr, len, result: bytes taken (0 full, FFFFFFFF fail).
84|pcm_alloc|9|rr|bytes, result 1 ok, 0 if bytes=0, already allocated or no memory. Mode 3.
85|pcm_unalloc|9|r|Free stream buffer. result 1 if there was one else 0.
A1|fs_open|10|rrr|path, mode, dst handle 0-7. mode bits: 1 read, 2 write, 4 append, 8 create, 16 truncate.{FS}
A2|fs_read|10|rrrr|handle, addr, len (max 2048), dst: bytes read, 0 at end.{FS}
A3|fs_write|10|rrrr|handle, addr, len (max 2048), dst: bytes written.{FS}
A4|fs_seek|10|rrrr|handle, signed offset, whence (0 set, 1 cur, 2 end), dst position.{FS}
A5|fs_size|10|rr|handle, dst size.{FS}
A6|fs_close|10|rr|handle, dst (0 ok). Files and dirs.{FS}
A7|fs_delete|10|rr|path, dst. Files only.{FS}
A8|fs_rename|10|rrr|from, to, dst. Fails if target exists.{FS}
A9|fs_mkdir|10|rr|path, dst.{FS}
AA|fs_rmdir|10|rr|path, dst. Empty folders only.{FS}
AB|fs_stat|10|rrr|path, out addr (4 byte size), dst: 1 file, 2 dir.{FS}
AC|fs_opendir|10|rr|path, dst handle. 8 slots shared with files.{FS}
AD|fs_readdir|10|rrrr|handle, name addr, capacity, dst: 1 file, 2 dir, 0 end.{FS}
AE|fs_lasterror|10|r|0 none, 1 bad handle, 2 bad arg, 3 not found, 4 exists, 5 limit, 6 IO, 7 unsupported, 8 not empty, 9 wrong type. Paths < 256 chars.
90|net_open|11|rrrrrr|kind (1 TCP, 2 UDP, 3 HTTP), local port (0 auto), remote port, host addr (0 none), flags (1 listen, 2 broadcast, 4 TLS), dst handle. 8 handles.{NET}
91|net_status|11|rr|handle, dst: 0 closed, 1 listening, 2 connecting, 3 connected, 4 ready.{NET}
92|net_send|11|rrrr|handle, addr, length (max 2048), dst count. May be partial.{NET}
93|net_recv|11|rrrr|handle, addr, capacity, dst count. Never waits.{NET}
94|net_accept|11|rr|listener, dst peer or fail.{NET}
95|net_close|11|rr|handle, dst 1 ok.{NET}
96|net_option|11|rrrr|handle, option, value, dst 1 ok. option: 1 timeout ms, 2 TCP_NODELAY, 3 frame size (0 off), 4 HTTP headers (unsupported), 5 UDP broadcast.{NET}
97|net_avail|11|rr|handle, dst buffered bytes.{NET}
98|net_localip|11|rr|addr for text, dst 1 ok.{NET}
99|net_peer|11|rrrr|handle, host addr, port addr (2 bytes), dst 1 ok.{NET}
9A|net_lasterror|11|r|0 none, 1 bad handle, 2 bad kind, 3 no buffer, 4 timeout, 5 IO, 6 unsupported, 7 limit.
9B|net_http|11|rrrrrrr|handle, method (1 GET, 2 POST), path, headers (max 512), body, length (max 2048), dst.{NET}
9C|net_http_status|11|rr|handle, dst: 0 pending or no status, else HTTP code.{NET}
9D|net_discovery|11|rrrrr|flags (1 listen, 2 announce, 0 stop), port, game id, name addr (max 31), dst. UDP 45678.{NET}
9E|net_disc_count|11|r|Number of live LAN sessions.{NET}
9F|net_disc_get|11|rrrrrr|index, name addr, host addr, port addr, game id addr, dst.{NET}
A0|net_localport|11|rr|handle, dst actual local port.{NET}
01|flag|12|bb|flag, value. Flag 0 graphics: 0 off, 1 mono 64x64, 2 gray4 64x64, 3 pal4 64x64, 4 RGB332 64x64, 5 pal256 64x64, 6 mono 128x64, 7 gray4 128x64, 8 pal4 128x64, 9 RGB332 128x64, 10 pal256 128x64, 11 RGB555 128x128, 12 RGB555 256x128. Flag 1 keyboard: 0 off, 1 on. Flag 2 audio: 0 off, 1 beep, 2 sfx+music, 3 also PCM. Flag 3 files: 0 off, 1 on. Flag 15 network: query only.
02|isflagsup|12|bbr|flag, value, dst: 1 if host supports. Value 0 always is. Flags: 0 graphics, 1 keyboard, 2 audio, 3 files, 15 network.
1C|getflag|12|br|flag, dst. Flags: 0 graphics, 1 keyboard, 2 audio, 3 files.
19|getkeyboard|12|r|Bits: 1 up, 2 down, 4 left, 8 right, 16 A, 32 B, 64 Select, 128 Start. Needs flag 1=1.
1A|gettime|12|r|Elapsed ms, full 64 bits.
1B|getmemsize|12|r|VM RAM size in bytes.
1D|randreg|12|rrr|min, max, dst. Range [min,max). Does nothing if max<=min.
1E|srandreg|12|r|Seed the random generator.
28|save|12|rrr|addr, length, result 1 ok. Host persistence.
29|load|12|rrr|addr, length, result 1 ok.
05|outc|12|n|Print byte at RAM addr as a character.
06|out|12|n|Print byte at RAM addr as a number.
07|input|12|nn|max chars, addr. Optional host callback.
08|print|12|s|Print text and newline.
09|printn|12|s|Print text, no newline.
0A|printv|12|nn|length, addr. Print RAM text and newline.
0B|printvn|12|nn|length, addr. No newline.
6C|outreg|12|r|Print unsigned 32-bit.
70|outregsigned|12|r|Print signed 32-bit.
5E|outreg64|12|r|Print unsigned 64-bit.
5F|outregsigned64|12|r|Print signed 64-bit.
3B|outfmt|12|nbbbbb|addr, format (1-10, see floatcast), conversion ASCII of diuoxXcfFeEgG, width 0-99, precision 0-99 or FF none, flags: 1 left, 2 plus, 4 space, 8 alt, 16 zero pad.
20|numtostr|12|rnr|value reg, addr, out length reg. Decimal text.
7F|numtostr64|12|rnr|value reg, addr, out length reg. 64-bit.
0C|cur|12||Debug: print instruction address.
0D|memory|12||Debug: dump RAM.
0E|flags|12||Debug: dump flags.
40|setstr|1|rrS|addr reg, length reg, string. Loads a String's ROM offset and length. Use drawstring with source 1. Strings sit after the code, so end with exit.
40|setspr|1|rb|reg, sprite 0-31. Loads the ROM offset of an 8x8 1bpp sprite (8 bytes) made in tools.ulc. End with exit.
40|setmap|1|rb|reg, map 0-3. Loads the ROM offset of a 16x8 tile map (128 bytes). Tiles are sprite numbers. End with exit.
"""
CATDOC = ["A named spot you can jump to.","Set and copy registers.","Integer arithmetic.","Bit operations and shifts.","Compare registers.",
 "RAM, ROM and stack.","Jumps, calls, sleep, exit.","Float math on RAM values.","Drawing.","Tones, music, PCM.","Host filesystem.","TCP, UDP, HTTP, LAN.","Flags, keys, time, printing.","Text stored in the .str file and appended to the .ulc. Use setstr to load it. Max 64 chars. Escapes: \\n newline, \\t two spaces, \\\\ backslash, \\\" quote, \\(65) or \\(0x41) any byte.","A note. Not assembled.","Your last 6 instructions."]
G = {
 "dst,value":"setreg", "dst,src":"movreg", "dst,hi,lo":"setreg64", "a,b,dst":"addreg subreg mulreg divreg modreg sdivreg smodreg orreg andreg norreg nandreg xorreg xnorreg compreg eqreg neqreg ltreg gtreg lereg gereg sltreg sgtreg slereg sgereg",
 "src,value,dst":"addregv subregv mulregv andregv orregv xorregv", "a,b,dst,signed":"minreg maxreg", "src,dst":"absreg notreg", "a,b,hi,lo,signed":"mul64", "sel,a,b,dst":"alu64",
 "a,amount,dst":"shlreg shrreg sshrreg", "src,amount,dst":"shlregv shrregv sshrregv", "src,value,dst,cond":"cmpregv",
 "addr,value":"setbyte", "addr,text":"write", "dst,addr":"loadreg8 loadreg16 loadreg32 loadreg64", "src,addr":"storereg8 storereg16 storereg32 storereg64",
 "addr,dst":"loadregi8 loadregi16 loadregi32 loadregi64 net_localip", "addr,value":"setbyte storeregi8 storeregi16 storeregi32 storeregi64",
 "dst,src,len,source":"memcpy", "dst,value,len":"memset", "off,dst":"romread8 romread16 romread32", "off,hi,lo":"romread64", "reg":"pushr popr jmpreg callreg",
 "label":"setpc subroutine", "reg,label":"ifreg ifnotreg ifsubreg ifnotsubreg", "a,b,cond,label":"jcmp", "a,value,cond,label":"jcmpv", "ms":"sleep",
 "op,fmt,left,right,dst":"floatop", "sfmt,dfmt,src,dst":"floatcast", "x,y,color":"setpixel", "x,y,dst":"getpixel", "x,y,w,h,color":"fillrect drawrect",
 "x0,y0,x1,y1,color":"drawline", "x,y,radius,color":"fillcircle", "color":"fillscreen", "index,rgb":"setpalette", "x,y,color,addr,len,source,outx,outy":"drawstring", "desc":"blit tilemap",
 "freq,ms":"beep", "cmd,a,b,result":"audio_command", "kind,index,addr,len,source,result":"audio_load", "addr,len,rate,vol,flags,voice":"pcm_play", "rate,vol,flags,voice":"pcm_stream",
 "voice,addr,len,taken":"pcm_write", "bytes,result":"pcm_alloc", "result":"pcm_unalloc",
 "path,mode,dst":"fs_open", "handle,addr,len,dst":"fs_read fs_write net_send net_recv", "handle,off,whence,dst":"fs_seek", "handle,dst":"fs_size fs_close fs_readdir net_status net_close net_avail net_http_status net_localport",
 "path,dst":"fs_delete fs_mkdir fs_rmdir fs_opendir", "from,to,dst":"fs_rename", "path,outaddr,dst":"fs_stat", "handle,name,cap,dst":"fs_readdir", "dst":"fs_lasterror net_lasterror getmemsize gettime getkeyboard",
 "kind,lport,rport,host,flags,dst":"net_open", "listener,dst":"net_accept", "handle,option,value,dst":"net_option", "handle,host,port,dst":"net_peer",
 "handle,method,path,headers,body,len,dst":"net_http", "flags,port,game,name,dst":"net_discovery", "count":"net_disc_count", "index,name,host,port,game,dst":"net_disc_get",
 "flag,value":"flag", "flag,value,dst":"isflagsup", "flag,dst":"getflag", "min,max,dst":"randreg", "seed":"srandreg", "addr,len,result":"save load", "addr":"outc out", "max,addr":"input",
 "text":"print printn", "len,addr":"printv printvn", "value":"outreg outregsigned outreg64 outregsigned64", "addr,fmt,conv,width,prec,flags":"outfmt", "value,addr,outlen":"numtostr numtostr64",
 "areg,lreg,string":"setstr", "reg,sprite":"setspr", "reg,map":"setmap"}
PN = {n: k for k, v in G.items() for n in v.split()}
PN["fs_readdir"] = "handle,name,cap,dst"; PN["setbyte"] = "addr,value"
rows = [l.split('|') for l in SPEC.strip().splitlines()]
blob = bytearray(); seen = {}; docs = bytearray()
def put_doc(t):   # docs live in docs.bin, not in the .ulc
    at = len(docs); docs.extend(t.encode() + b'\0'); return at
def put(t):
    if t not in seen: seen[t] = len(blob); blob.extend(t.encode() + b'\0')
    return seen[t]
for op, n, cat, a, d in rows:
    assert (len(PN.get(n, "").split(",")) if n in PN else 0) == len(a), (n, a, PN.get(n))
cmds = [f"{{0x{op},{cat},{put(n)},{put(a)},{put_doc(d)},{put(PN.get(n, ''))}}}" for op, n, cat, a, d in rows]
cd = [put_doc(t) for t in CATDOC]
open('docs.bin', 'wb').write(docs + bytes(64))
UI = ["Add a label first","Saved","Save failed","Program full","Add a String first","Missing label or string","Program is empty","Assembled .ulc","Write failed","No .ula files","Bad or unreadable file","Nothing to undo","No more string slots","Bad file name","Nothing recent",
 "Assemble","Insert","Undo","Save","Save as","Files","Duplicate","Move up","Move down","Exit","New","Mark","Redo","Outline","Math","Favorite",
 "Change op","No","Yes, discard","Unsaved changes!","Hex","Dec","Bin","Select:base Start:docs","+ new line","U","R","L","D","DD","UU","RR","LU","LD","LRLR","LL","UD","RL","UL","UR","DL","Start+","1234567890azertyuiopqsdfghjklmwxcvbn,.\\_",
 "!@#$%^&*()AZERTYUIOPQSDFGHJKLMWXCVBN;:\"'",
 "1234567890[]{}<>?/\\|;:'\"=+-_`~!@#$%^&*()",
 "SHIFT","SYM","SPACE","DEL","OK","Still used! A:delete B:keep","Block is max 16 lines","Marked: move, then menu","Start: name register","Open","Rename","Delete","No favorites","No labels","Delete file? A:yes B:no","Rename failed","docs.bin missing"]
ui = [put(t) for t in UI]
UID = {k: UI.index(v) for k, v in dict(MENU="Assemble", CHANGE="Change op", NO="No", UNSAVED="Unsaved changes!", HEX="Hex", HINT="Select:base Start:docs", NEW="+ new line", COMBO="U", START="Start+", BUTTON="SHIFT", USED="Still used! A:delete B:keep", BIG="Block is max 16 lines", MARKED="Marked: move, then menu", REGHINT="Start: name register", FILEOP="Open", NOFAV="No favorites", NOLABEL="No labels", DELFILE="Delete file? A:yes B:no", NORENAME="Rename failed", NODOCS="docs.bin missing").items()}
UID["LAYER"] = UID["BUTTON"] - 3
chars = lambda t: ",".join(str(ord(c)) for c in t)
with open('tables.h', 'w') as f:
    f.write(f"#define NCMD {len(rows)}\n#define NCAT {len(CATS)}\n")
    f.write("struct Cmd { uint8_t op; uint8_t cat; uint16_t name; uint16_t args; uint16_t doc; uint16_t pn; };\n")
    f.write(f"const struct Cmd cmds[NCMD] = {{{','.join(cmds)}}};\n")
    f.write(f"const uint8_t cats[{len(CATS)*9}] = {{{chars(''.join(c.ljust(9, chr(0)) for c in CATS))}}};\n")
    f.write(f"const uint16_t cat_doc_at[NCAT] = {{{','.join(map(str, cd))}}};\n")
    f.write("".join(f"#define U_{k} {v}\n" for k, v in UID.items()))
    f.write(f"const uint16_t ui_at[{len(ui)}] = {{{','.join(map(str, ui))}}};\n")
    f.write(f"const uint8_t blob[{len(blob)}] = {{{','.join(map(str, blob))}}};\n")
print(len(rows), "opcodes,", len(blob), "bytes of text")

if __name__ == '__main__':  # cross-check against compiler.py
    import re
    src = open('../../unilang/compiler.py').read()
    ref = {int(m[1], 16): m[2] for m in re.finditer(r'"\w+":\s*\(0x([0-9A-Fa-f]+),\s*\[([^\]]*)\]', src)}
    mine = {int(r[0], 16) for r in rows}
    print("missing:", [hex(o) for o in ref if o not in mine], "extra:", [hex(o) for o in mine if o not in ref])
    for r in rows:
        o = int(r[0], 16)
        if o in ref and 's' not in r[3] and 'S' not in r[3]:
            want = [x.strip() for x in ref[o].split(',') if x.strip()]
            got = [str({'r':1,'b':1,'n':4,'t':4}[c]) for c in r[3]]
            if [w for w in want] != got and sum(int(w) for w in want if w.isdigit()) != sum(map(int, got)): print("size?", r[1], want, got)

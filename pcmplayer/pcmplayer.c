/*
 * Small HTTP PCM music player.
 * Hosts are saved with Unilang save()/load() in the program's .uls data.
 */
#include "icons.h"

#define HOST_LIMIT 8
#define HOST_LEN 96
#define TITLE_LEN 64
#define STREAM_URL_LEN 192
#define SONG_LIMIT 8
#define SEARCH_LEN 24
#define PCM_BUFFER_SIZE (1024 * 8)
#define CHUNK_SIZE 256
#define STREAM_START_BUFFER 1024
#define STREAM_STALL_TIMEOUT_MS 3000
#define PLAYBACK_REDRAW_MS 50

#define SCREEN_MENU 0
#define SCREEN_HOST_EDIT 1
#define SCREEN_SONGS 2
#define SCREEN_PLAYING 3
#define SCREEN_MESSAGE 4

typedef struct
{
    char url[HOST_LEN];
} Host;

typedef struct
{
    char title[TITLE_LEN];
    char stream_url[STREAM_URL_LEN];
    uint32_t total_pcm_bytes;
    uint32_t bytes_fed;
} Song;

typedef struct
{
    uint8_t magic0, magic1, version, count;
    Host hosts[HOST_LIMIT];
} HostStore;

Song songs[SONG_LIMIT];
HostStore host_store;
char edit_text[HOST_LEN];
char line_buffer[STREAM_URL_LEN];
char page_url[HOST_LEN + 24 + 80];
char search_text[SEARCH_LEN];
uint8_t search_mode;
char empty_path[1];
char empty_headers[1];
uint8_t chunk[CHUNK_SIZE];

uint8_t host_selection, song_count, song_selection;
uint8_t screen, previous_keys, edit_length, edit_position;
uint8_t key_row, key_col, symbol_mode, message_code;
uint16_t page_number;
uint32_t voice, http_handle, volume;
uint32_t line_length, line_number;
uint8_t line_overflow, paused;
uint32_t last_move;
uint32_t last_stream_data, last_playback_draw;
uint8_t pcm_allocated;

void draw_menu(void);
void draw_editor(void);
void draw_songs(void);
void draw_message(uint8_t code);
void enter_host(uint8_t index);
uint8_t fetch_page(void);
void begin_playback(void);
void stop_playback(void);

uint8_t key_char(uint8_t row, uint8_t col)
{
    if (!symbol_mode)
    {
        if (row == 0)
            return "1234567890"[col];
        if (row == 1)
            return "qwertyuiop"[col];
        if (row == 2)
            return "asdfghjkl:"[col];
        return "zxcvbnm.- "[col];
    }
    if (row == 0)
        return "!@#$%^&*()"[col];
    if (row == 1)
        return "[]{}<>?/\\ "[col];
    if (row == 2)
        return ";:'\"=+-_  "[col];
    return "`~.,|%    "[col];
}

void append_edit(uint8_t ch)
{
    if (ch == ' ' && !(search_mode && !symbol_mode))
        return;
    edit_position = edit_length;
    if (edit_length + 1 < HOST_LEN)
    {
        for (uint32_t i = edit_length; i > edit_position; i--)
            edit_text[i] = edit_text[i - 1];
        edit_text[edit_position++] = ch;
        edit_length++;
        edit_text[edit_length] = 0;
    }
}

void delete_edit(void)
{
    if (!edit_length)
        return;
    edit_position = edit_length - 1;
    for (uint32_t i = edit_position; i < edit_length; i++)
        edit_text[i] = edit_text[i + 1];
    edit_length--;
}

void draw_editor(void)
{
    fillrect(0, 0, 128, 64, 0);
    if (search_mode)
        drawstring("SEARCH SONGS", 0, 0, 1);
    else
        drawstring("ADD MUSIC HOST", 0, 0, 1);
    drawrect(0, 8, 128, 9, 1);
    uint32_t first = edit_position > 30 ? edit_position - 30 : 0;
    for (uint32_t i = first; i < edit_length && i < first + 31; i++)
    {
        uint32_t x = 2 + (i - first) * 4;
        if (i == edit_position)
            fillrect(x, 10, 4, 6, 1);
        drawchar(edit_text[i], x, 10, i == edit_position ? 0 : 1);
    }
    if (edit_position == edit_length && edit_length - first < 31)
        drawchar('_', 2 + (edit_length - first) * 4, 10, 1);
    drawstring("ARROWS:KEY A:TYPE", 0, 19, 1);
    drawstring("B:DEL SEL:SYM START:OK", 0, 26, 1);
    for (uint32_t r = 0; r < 4; r++)
        for (uint32_t c = 0; c < 10; c++)
        {
            uint32_t x = 4 + c * 12;
            uint32_t y = 35 + r * 6;
            uint8_t selected = key_row == r && key_col == c;
            uint8_t ch = key_char(r, c);
            if (selected)
                fillrect(x, y, 8, 6, 1);
            if (ch != ' ')
                drawchar(ch, x + 2, y, selected ? 0 : 1);
        }
    refreshscreen();
}

void draw_menu(void)
{
    fillrect(0, 0, 128, 64, 0);
    drawstring("MUSIC HOSTS  A:OPEN", 0, 0, 1);
    uint32_t total = host_store.count < HOST_LIMIT ? host_store.count + 1 : host_store.count;
    for (uint32_t i = 0; i < total && i < 8; i++)
    {
        uint32_t y = 8 + i * 6;
        uint8_t color = i == host_selection ? 0 : 1;
        if (i == host_selection)
            fillrect(0, y, 128, 6, 1);
        if (i == host_store.count)
        {
            drawstring("+ Add host", 2, y, color);
            continue;
        }
        drawchar('1' + i, 2, y, color);
        drawchar(':', 6, y, color);
        for (uint32_t c = 0; c < 29 && host_store.hosts[i].url[c]; c++)
            drawchar(host_store.hosts[i].url[c], 12 + c * 4, y, color);
    }
    drawstring("UP/DN SELECT B:DEL", 0, 58, 1);
    refreshscreen();
}

void draw_songs(void)
{
    fillrect(0, 0, 128, 64, 0);
    drawstring("SONGS", 0, 0, 1);
    drawstring("PAGE", 44, 0, 1);
    drawnum(page_number, 64, 0, 1);
    drawstring("SEL:FIND", 96, 0, 1);
    for (uint32_t i = 0; i < SONG_LIMIT; i++)
    {
        uint32_t y = 7 + i * 7;
        uint8_t selected = i == song_selection && i < song_count;
        uint8_t color = selected ? 0 : 1;
        if (selected)
            fillrect(0, y, 128, 7, 1);
        uint16_t offset = ((gettime() - last_move) < 3000 || !selected) ? 0 : ((gettime() - last_move - 3000) / 100) % (TITLE_LEN * 4);
        if (i < song_count)
        {
            for (uint32_t c = 0; c < TITLE_LEN && songs[i].title[c]; c++)
                drawchar(songs[i].title[c], c * 4 - offset, y + 1, color);
        }
    }
    refreshscreen();
}

void draw_message(uint8_t code)
{
    fillrect(0, 0, 128, 64, 0);
    if (code == 1)
        drawstring("CONNECTING...", 0, 8, 1);
    else if (code == 2)
        drawstring("HTTP REQUEST FAILED", 0, 8, 1);
    else if (code == 3)
        drawstring("BAD HTTP STATUS", 0, 8, 1);
    else if (code == 4)
        drawstring("NO SONGS ON PAGE", 0, 8, 1);
    else if (code == 5)
        drawstring("STREAM FAILED", 0, 8, 1);
    else if (code == 6)
        drawstring("SAVE FAILED", 0, 8, 1);
    else if (code == 7)
        drawstring("BAD HOST URL", 0, 8, 1);
    drawstring("PRESS A", 0, 24, 1);
    refreshscreen();
}

uint8_t save_hosts(void)
{
    host_store.magic0 = 'P';
    host_store.magic1 = 'M';
    host_store.version = 1;
    for (uint32_t h = host_store.count; h < HOST_LIMIT; h++)
        for (uint32_t i = 0; i < HOST_LEN; i++)
            host_store.hosts[h].url[i] = 0;
    return save(&host_store, sizeof(host_store));
}

void load_hosts(void)
{
    for (uint32_t h = 0; h < HOST_LIMIT; h++)
        for (uint32_t i = 0; i < HOST_LEN; i++)
            host_store.hosts[h].url[i] = 0;
    host_store.count = 0;
    if (!load(&host_store, sizeof(host_store)))
        return;
    if (host_store.magic0 != 'P' || host_store.magic1 != 'M' ||
        host_store.version != 1 || host_store.count > HOST_LIMIT)
    {
        host_store.count = 0;
        return;
    }
    for (uint32_t h = 0; h < host_store.count; h++)
    {
        host_store.hosts[h].url[HOST_LEN - 1] = 0;
    }
}

void enter_host(uint8_t index)
{
    for (uint32_t i = 0; i < HOST_LEN; i++)
        edit_text[i] = 0;
    edit_length = 0;
    edit_position = 0;
    symbol_mode = 0;
    key_row = 0;
    key_col = 0;
    if (index < host_store.count)
    {
        for (uint32_t i = 0; i + 1 < HOST_LEN && host_store.hosts[index].url[i]; i++)
            edit_text[i] = host_store.hosts[index].url[i];
        while (edit_length + 1 < HOST_LEN && edit_text[edit_length])
            edit_length++;
        edit_position = edit_length;
    }
    screen = SCREEN_HOST_EDIT;
}

uint8_t build_page_url(void)
{
    uint32_t length = 0;
    while (host_store.hosts[host_selection].url[length] && length + 1 < sizeof(page_url))
    {
        page_url[length] = host_store.hosts[host_selection].url[length];
        length++;
    }
    while (length && page_url[length - 1] == '/')
        length--;
    page_url[length] = 0;
    if (!length)
        return 0;
    if (page_url[0] == 'h' && page_url[1] == 't' && page_url[2] == 't' &&
        page_url[3] == 'p' && page_url[4] == ':' && page_url[5] == '/' && page_url[6] == '/')
    {
        /* Already has an HTTP scheme. */
    }
    else if (page_url[0] == 'h' && page_url[1] == 't' && page_url[2] == 't' &&
             page_url[3] == 'p' && page_url[4] == 's' && page_url[5] == ':' &&
             page_url[6] == '/' && page_url[7] == '/')
    {
        /* Already has an HTTPS scheme. */
    }
    else
    {
        char old[HOST_LEN + 24];
        for (uint32_t i = 0; i <= length; i++)
            old[i] = page_url[i];
        uint32_t prefix = 7;
        if (length + prefix + 1 >= sizeof(page_url))
            return 0;
        page_url[0] = 'h';
        page_url[1] = 't';
        page_url[2] = 't';
        page_url[3] = 'p';
        page_url[4] = ':';
        page_url[5] = '/';
        page_url[6] = '/';
        for (uint32_t i = 0; i <= length; i++)
            page_url[prefix + i] = old[i];
        length += prefix;
    }
    char digits[5];
    uint32_t digit_count = 0;
    uint32_t number = page_number;
    do
    {
        digits[digit_count++] = (char)('0' + number % 10);
        number /= 10;
    } while (number && digit_count < 5);
    if (length + digit_count + 3 >= sizeof(page_url))
        return 0;
    page_url[length++] = '/';
    while (digit_count)
        page_url[length++] = digits[--digit_count];
    page_url[length++] = '/';
    if (search_text[0])
    {
        page_url[length++] = '?';
        page_url[length++] = 'q';
        page_url[length++] = '=';
        for (uint32_t i = 0; search_text[i] && length + 4 < sizeof(page_url); i++)
        {
            uint8_t ch = search_text[i];
            if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))
                page_url[length++] = ch;
            else if (ch == ' ')
                page_url[length++] = '+';
            else
            {
                uint8_t hi = ch >> 4;
                uint8_t lo = ch & 15;
                page_url[length++] = '%';
                page_url[length++] = hi < 10 ? '0' + hi : 'A' + hi - 10;
                page_url[length++] = lo < 10 ? '0' + lo : 'A' + lo - 10;
            }
        }
    }
    page_url[length] = 0;
    return 1;
}

void clear_songs(void)
{
    song_count = 0;
    song_selection = 0;
    line_length = 0;
    line_number = 0;
    line_overflow = 0;
    for (uint32_t i = 0; i < SONG_LIMIT; i++)
    {
        for (uint32_t j = 0; j < TITLE_LEN; j++)
            songs[i].title[j] = 0;
        for (uint32_t j = 0; j < STREAM_URL_LEN; j++)
            songs[i].stream_url[j] = 0;
        songs[i].total_pcm_bytes = 0;
        songs[i].bytes_fed = 0;
    }
}

void accept_playlist_line(void)
{
    line_buffer[line_length] = 0;
    uint32_t field = line_number % 3;
    if (field == 0)
    {
        if (song_count < SONG_LIMIT)
        {
            uint32_t i = 0;
            while (i + 1 < TITLE_LEN && i < line_length)
            {
                songs[song_count].title[i] = line_buffer[i];
                i++;
            }
            songs[song_count].title[i] = 0;
        }
    }
    else if (field == 1 && song_count < SONG_LIMIT)
    {
        uint32_t i = 0;
        while (i + 1 < STREAM_URL_LEN && i < line_length)
        {
            songs[song_count].stream_url[i] = line_buffer[i];
            i++;
        }
        songs[song_count].stream_url[i] = 0;
    }
    else if (song_count < SONG_LIMIT)
    {
        uint32_t size = 0;
        uint8_t valid = line_length != 0;
        for (uint32_t i = 0; i < line_length; i++)
        {
            uint8_t ch = line_buffer[i];
            if (ch < '0' || ch > '9')
            {
                valid = 0;
                break;
            }
            uint32_t digit = ch - '0';
            if (size > (0xffffffff - digit) / 10)
                size = 0xffffffff;
            else
                size = size * 10 + digit;
        }
        songs[song_count].total_pcm_bytes = valid ? size : 0;
        if (songs[song_count].stream_url[0])
            song_count++;
    }
    line_number++;
    line_length = 0;
    line_overflow = 0;
}

uint8_t fetch_page(void)
{
    clear_songs();
    if (!build_page_url())
        return 0;
    http_handle = netopen(NET_HTTP, 0, 0, page_url, 0);
    if (http_handle == 0xffffffff)
        return 0;
    if (!nethttp(http_handle, NET_HTTP_GET, empty_path, empty_headers, chunk, 0))
    {
        netclose(http_handle);
        http_handle = 0xffffffff;
        return 0;
    }
    draw_message(1);
    uint32_t status = 0;
    uint32_t waited = 0;
    while (!status && waited < 10000)
    {
        status = nethttpstatus(http_handle);
        if (netstatus(http_handle) == NET_CLOSED)
            break;
        if (!status)
        {
            sleep(1);
            waited++;
        }
    }
    if (status != 200)
    {
        netclose(http_handle);
        http_handle = 0xffffffff;
        return 0;
    }
    while (netstatus(http_handle) != NET_CLOSED || netavail(http_handle))
    {
        uint32_t available = netavail(http_handle);
        if (available > sizeof(chunk))
            available = sizeof(chunk);
        if (!available)
        {
            sleep(1);
            continue;
        }
        uint32_t got = netrecv(http_handle, chunk, available);
        if (!got || got == 0xffffffff)
            break;
        for (uint32_t i = 0; i < got; i++)
        {
            uint8_t ch = chunk[i];
            if (ch == '\r')
                continue;
            if (ch == '\n')
                accept_playlist_line();
            else if (line_length + 1 < STREAM_URL_LEN)
                line_buffer[line_length++] = ch;
            else
                line_overflow = 1;
        }
    }
    if (line_length)
        accept_playlist_line();
    netclose(http_handle);
    http_handle = 0xffffffff;
    return 1;
}

void close_http(void)
{
    if (http_handle != 0xffffffff)
        netclose(http_handle);
    http_handle = 0xffffffff;
}

void stop_playback(void)
{
    if (paused)
    {
        audioresume();
        paused = 0;
    }
    if (pcm_allocated && voice != 255)
        pcmstop(voice);
    voice = 255;
    close_http();
    if (pcm_allocated)
    {
        pcmunalloc();
        pcm_allocated = 0;
    }
}

void begin_playback(void)
{
    if (song_selection >= song_count)
        return;
    stop_playback();
    http_handle = netopen(NET_HTTP, 0, 0, songs[song_selection].stream_url, 0);
    if (http_handle == 0xffffffff)
    {
        message_code = 5;
        screen = SCREEN_MESSAGE;
        return;
    }
    if (!nethttp(http_handle, NET_HTTP_GET, empty_path, empty_headers, chunk, 0))
    {
        netclose(http_handle);
        http_handle = 0xffffffff;
        message_code = 5;
        screen = SCREEN_MESSAGE;
        return;
    }
    draw_message(1);
    uint32_t status = 0;
    uint32_t waited = 0;
    while (!status && waited < 10000)
    {
        status = nethttpstatus(http_handle);
        if (netstatus(http_handle) == NET_CLOSED)
            break;
        if (!status)
        {
            sleep(1);
            waited++;
        }
    }
    if (status != 200)
    {
        close_http();
        message_code = 5;
        screen = SCREEN_MESSAGE;
        return;
    }
    uint32_t prebuffer_waited = 0;
    while (netavail(http_handle) < STREAM_START_BUFFER &&
           netstatus(http_handle) != NET_CLOSED && prebuffer_waited < 5000)
    {
        sleep(4);
        prebuffer_waited += 4;
    }
    if (netavail(http_handle) == 0 || !pcmalloc(PCM_BUFFER_SIZE))
    {
        close_http();
        message_code = 5;
        screen = SCREEN_MESSAGE;
        return;
    }
    pcm_allocated = 1;
    voice = pcmstream(32000, volume, 0);
    if (voice == 255)
    {
        close_http();
        pcmunalloc();
        pcm_allocated = 0;
        message_code = 5;
        screen = SCREEN_MESSAGE;
        return;
    }
    paused = 0;
    songs[song_selection].bytes_fed = 0;
    last_stream_data = (uint32_t)gettime();
    last_playback_draw = last_stream_data;
    screen = SCREEN_PLAYING;
    draw_songs();
}

void draw_playback(void)
{
    uint32_t progress = 0;
    uint32_t total = songs[song_selection].total_pcm_bytes;
    uint32_t queued = PCM_BUFFER_SIZE - pcmfree(voice);
    uint32_t played = songs[song_selection].bytes_fed > queued
                          ? songs[song_selection].bytes_fed - queued
                          : 0;
    if (total)
    {
        if (played >= total)
            progress = 124;
        else
            progress = (uint32_t)((uint64_t)played * 124 / total);
    }
    fillrect(0, 0, 128, 64, 0);
    drawrect(0, 6, 128, 8, 1);
    if (progress)
        fillrect(2, 8, progress, 4, 1);
    drawstring("UP/DOWN: VOL, B: EXIT, A: PAUSE", 0, 15, 1);
    int16_t offset = (gettime() / 100) % (TITLE_LEN * 4) - TITLE_LEN * 2;
    for (uint32_t c = 0; c < 31 && songs[song_selection].title[c]; c++)
        drawchar(songs[song_selection].title[c], c * 4 - offset, 0, 1);

    blit(128 / 2 - 24 / 2, 64 / 2 - 24 / 2 + 10, 24, 24, paused ? play_button : pause_button, 0, 0, 24, BLIT_1BPP, 0, 0);
    blit(0, 64 - 8, 8, 8, volume_button, 0, 0, 8, BLIT_1BPP, 0, 0);
    drawnum(volume, 8, 64 - 6 - 1, 1);
    refreshscreen();
}

int main(void)
{
    if (!isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64))
        return 1;
    if (!isflagsupported(FLAG_KEYBOARD, 1))
        return 2;
    if (!isflagsupported(FLAG_NETWORK, 1))
        return 3;
    if (!isflagsupported(FLAG_AUDIO, AUDIO_PCM))
        return 4;
    flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    flag(FLAG_KEYBOARD, 1);
    flag(FLAG_NETWORK, 1);
    flag(FLAG_AUDIO, AUDIO_PCM);
    load_hosts();
    screen = SCREEN_MENU;
    host_selection = 0;
    page_number = 0;
    volume = 200;
    voice = 255;
    http_handle = 0xffffffff;
    draw_menu();

    while (1)
    {
        uint8_t keys = getkey();
        uint8_t pressed = keys & ~previous_keys;

        if (screen == SCREEN_MENU)
        {
            uint8_t total = host_store.count < HOST_LIMIT ? host_store.count + 1 : host_store.count;
            if ((pressed & KEY_UP) && host_selection)
                host_selection--;
            if ((pressed & KEY_DOWN) && host_selection + 1 < total)
                host_selection++;
            if (pressed & KEY_B)
            {
                if (host_selection < host_store.count)
                {
                    for (uint32_t i = host_selection; i + 1 < host_store.count; i++)
                        for (uint32_t j = 0; j < HOST_LEN; j++)
                            host_store.hosts[i].url[j] = host_store.hosts[i + 1].url[j];
                    host_store.count--;
                    for (uint32_t j = 0; j < HOST_LEN; j++)
                        host_store.hosts[host_store.count].url[j] = 0;
                    if (!save_hosts())
                    {
                        message_code = 6;
                        screen = SCREEN_MESSAGE;
                    }
                    if (host_selection >= host_store.count && host_selection)
                        host_selection--;
                }
            }
            if (pressed & KEY_A)
            {
                if (host_selection == host_store.count && host_store.count < HOST_LIMIT)
                    enter_host(host_store.count);
                else if (host_selection < host_store.count)
                {
                    search_text[0] = 0;
                    page_number = 0;
                    last_move = gettime();
                    screen = SCREEN_SONGS;
                    if (!fetch_page())
                    {
                        message_code = 2;
                        screen = SCREEN_MESSAGE;
                    }
                    else if (!song_count)
                    {
                        message_code = 4;
                        screen = SCREEN_MESSAGE;
                    }
                }
            }
            if (screen == SCREEN_MENU)
                draw_menu();
        }
        else if (screen == SCREEN_HOST_EDIT)
        {
            if (pressed & KEY_LEFT)
            {
                if (key_col)
                    key_col--;
                else
                    key_col = 9;
            }
            if (pressed & KEY_RIGHT)
            {
                if (key_col < 9)
                    key_col++;
                else
                    key_col = 0;
            }
            if (pressed & KEY_UP)
            {
                key_row = key_row ? key_row - 1 : 3;
            }
            if (pressed & KEY_DOWN)
            {
                key_row = key_row < 3 ? key_row + 1 : 0;
            }
            if (pressed & KEY_SELECT)
                symbol_mode = !symbol_mode;
            if (pressed & KEY_A)
                append_edit(key_char(key_row, key_col));
            if (pressed & KEY_B)
                delete_edit();
            if ((pressed & KEY_START) && search_mode)
            {
                for (uint32_t i = 0; i < SEARCH_LEN; i++)
                    search_text[i] = 0;
                for (uint32_t i = 0; i < edit_length && i + 1 < SEARCH_LEN; i++)
                    search_text[i] = edit_text[i];
                search_mode = 0;
                page_number = 0;
                last_move = gettime();
                screen = SCREEN_SONGS;
                if (!fetch_page())
                {
                    message_code = 2;
                    screen = SCREEN_MESSAGE;
                }
            }
            else if (pressed & KEY_START)
            {
                if (edit_length && host_store.count < HOST_LIMIT)
                {
                    uint8_t index = host_store.count;
                    for (uint32_t i = 0; i < HOST_LEN; i++)
                        host_store.hosts[index].url[i] = edit_text[i];
                    host_store.count++;
                    if (save_hosts())
                    {
                        search_text[0] = 0;
                        host_selection = index;
                        page_number = 0;
                        last_move = gettime();
                        screen = SCREEN_SONGS;
                        if (!fetch_page())
                        {
                            message_code = 2;
                            screen = SCREEN_MESSAGE;
                        }
                        else if (!song_count)
                        {
                            message_code = 4;
                            screen = SCREEN_MESSAGE;
                        }
                    }
                    else
                    {
                        host_store.count--;
                        message_code = 6;
                        screen = SCREEN_MESSAGE;
                    }
                }
                else if (!edit_length)
                    screen = SCREEN_MENU;
            }
            if (screen == SCREEN_HOST_EDIT)
                draw_editor();
        }
        else if (screen == SCREEN_SONGS)
        {
            if ((pressed & KEY_UP) && song_selection)
                song_selection--;
            if ((pressed & KEY_DOWN) && song_selection + 1 < song_count)
                song_selection++;
            if (pressed & KEY_LEFT)
                page_number--;
            if (pressed & KEY_RIGHT)
                page_number++;
            if (pressed & KEY_UP || pressed & KEY_DOWN || pressed & KEY_LEFT || pressed & KEY_RIGHT)
                last_move = gettime();
            if (pressed & (KEY_LEFT | KEY_RIGHT))
            {
                if (!fetch_page())
                {
                    message_code = 2;
                    screen = SCREEN_MESSAGE;
                }
                else if (!song_count)
                {
                    message_code = 4;
                    screen = SCREEN_MESSAGE;
                }
            }
            if (pressed & KEY_A)
                begin_playback();
            if (pressed & KEY_SELECT)
            {
                enter_host(HOST_LIMIT);
                for (uint32_t i = 0; i + 1 < SEARCH_LEN && search_text[i]; i++)
                    edit_text[i] = search_text[i];
                while (edit_length + 1 < HOST_LEN && edit_text[edit_length])
                    edit_length++;
                edit_position = edit_length;
                search_mode = 1;
            }
            if (pressed & KEY_B)
                screen = SCREEN_MENU;
            if (screen == SCREEN_SONGS)
                draw_songs();
        }
        else if (screen == SCREEN_PLAYING)
        {
            if (pressed & KEY_A)
            {
                if (paused)
                {
                    audioresume();
                    paused = 0;
                }
                else
                {
                    audiopause();
                    paused = 1;
                }
            }
            if (pressed & KEY_UP)
            {
                volume = volume + 8 > 255 ? 255 : volume + 8;
                pcmvolume(voice, volume);
            }
            if (pressed & KEY_DOWN)
            {
                volume = volume > 8 ? volume - 8 : 0;
                pcmvolume(voice, volume);
            }
            if (pressed & KEY_B)
            {
                stop_playback();
                screen = SCREEN_MENU;
                draw_menu();
            }
            if (screen == SCREEN_PLAYING)
            {
                /* Refill the audio ring independently of the slower UI redraw. */
                for (uint32_t pump = 0; pump < PCM_BUFFER_SIZE / sizeof(chunk); pump++)
                {
                    uint32_t avail = netavail(http_handle);
                    uint32_t room = pcmfree(voice);
                    uint32_t n = avail;
                    if (n > sizeof(chunk))
                        n = sizeof(chunk);
                    if (n > room)
                        n = room;
                    if (!n)
                        break;
                    uint32_t got = netrecv(http_handle, chunk, n);
                    if (!got || got == 0xffffffff)
                        break;
                    last_stream_data = (uint32_t)gettime();
                    uint32_t written = pcmwrite(voice, chunk, got);
                    if (written != 0xffffffff)
                        songs[song_selection].bytes_fed += written;
                }
                if (netstatus(http_handle) == NET_CLOSED && !netavail(http_handle) &&
                    pcmfree(voice) == PCM_BUFFER_SIZE)
                {
                    stop_playback();
                    screen = SCREEN_SONGS;
                }
                else if (!paused && netstatus(http_handle) != NET_CLOSED &&
                         !netavail(http_handle) &&
                         (uint32_t)gettime() - last_stream_data > STREAM_STALL_TIMEOUT_MS)
                {
                    stop_playback();
                    message_code = 5;
                    screen = SCREEN_MESSAGE;
                }
                if (screen == SCREEN_PLAYING &&
                    (uint32_t)gettime() - last_playback_draw >= PLAYBACK_REDRAW_MS)
                {
                    draw_playback();
                    last_playback_draw = (uint32_t)gettime();
                }
            }
        }
        else if (screen == SCREEN_MESSAGE)
        {
            if (pressed & KEY_A)
            {
                if (message_code == 5 && http_handle != 0xffffffff)
                    stop_playback();
                screen = SCREEN_MENU;
                draw_menu();
            }
            else
                draw_message(message_code);
        }

        previous_keys = keys;
        if (screen == SCREEN_PLAYING)
            sleep(4);
        else
            sleep(16);
    }
    return 0;
}

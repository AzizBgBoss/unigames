// kartster: tiny mode7-like demo for unilang (128x64 mono, NES keyboard)
// LEFT/RIGHT steer, A accelerate, B brake / reverse

#include "data.h"
#include "maps.h"

#define HORIZON 20
#define MAX_RIVALS 7
#define TARGET_FPS 30
#define FRAME_TIME (1000 / TARGET_FPS)
#define STEP_UNITS 50
#define MAX_STEPS 4
#define PHYSICS_SCALE 0.25f // scale the former 15 FPS movement rates to 60 Hz
#define MAX_SPEED (0.65f * PHYSICS_SCALE)
#define SPEED_KMH_SCALE (99.0f / (MAX_SPEED * (75.0f / 50.0f)))
#define MAX_REVERSE (-0.22f * PHYSICS_SCALE)
#define MAX_GRASS_SPEED (MAX_SPEED * 0.45f)
#define TURBO_SPEED_BONUS (0.6f * PHYSICS_SCALE)
#define MAX_TURBO_TIME 180
#define FLOOR_BLOCK_SIZE 2.0f
#define FLOOR_SCALE 2
#define FLOOR_FP_SHIFT 16
#define FLOOR_FP_ONE (1 << FLOOR_FP_SHIFT)
#define FLOOR_TILE_Q16 131072
#define FLOOR_HALF_WIDTH 64
#define FLOOR_FOCAL_LENGTH 40
#define ANGLE_STEPS 1024
#define ANGLE_MASK (ANGLE_STEPS - 1)
#define ANGLE_QUARTER (ANGLE_STEPS / 4)
#define ANGLE_QUARTER_SHIFT 8
#define ANGLE_UNITS_PER_RAD 162.97466f
#define MAX_RENDER_BLOCKS 5.0f
#define MAX_RENDER_DEPTH (FLOOR_BLOCK_SIZE * MAX_RENDER_BLOCKS)
#define MAX_MAP_WIDTH 64
#define MAX_MAP_HEIGHT 64
#define MAX_MAP_CELLS (MAX_MAP_WIDTH * MAX_MAP_HEIGHT)
#define PLAYER_RADIUS 0.4f
#define BUMP_COOLDOWN_STEPS 12
#define CAM_BACK 1.0f // render camera sits this far behind the kart, which is the pivot

enum Tile
{
    TILE_GRASS = 0,
    TILE_ROAD_HORIZONTAL = 1,
    TILE_WALL = 2,
    TILE_INNER_WALL = 3,
    TILE_ROAD_VERTICAL = 4,
    TILE_ROAD_L_NE = 5,
    TILE_ROAD_L_ES = 6,
    TILE_ROAD_L_SW = 7,
    TILE_ROAD_L_WN = 8,
    TILE_FINISH = 9
};

enum LuckyItemId
{
    ITEM_NONE = 0,
    ITEM_TURBO_3 = 1,
    ITEM_TURBO_2 = 2,
    ITEM_TURBO_1 = 3
};

enum ItemUseId
{
    ITEM_USE_TURBO_3,
    ITEM_USE_TURBO_2,
    ITEM_USE_TURBO_1
};

typedef struct
{
    const uint8_t *bmp;
    uint8_t chance;
    enum ItemUseId on_use_id;
    const char name[16];
} LuckyItem;

typedef struct
{
    float x;
    float z;
    uint8_t available;
    uint64_t respawn_at;
} LuckyBlock;

const LuckyItem lucky_items[3] = {
    {turbo_3_bmp, 10, ITEM_USE_TURBO_3, "3 TURBOs"},
    {turbo_2_bmp, 25, ITEM_USE_TURBO_2, "2 TURBOs"},
    {turbo_bmp, 65, ITEM_USE_TURBO_1, "TURBO"}};

LuckyBlock lucky_blocks[MAP_MAX_LUCKY_BLOCKS];
uint8_t lucky_block_count = 0;

typedef struct
{
    float x;
    float z;
    float speed;
    float progress;
    float depth;
    float lateral;
    uint16_t checkpoints_passed;
    uint8_t next_checkpoint;
    uint8_t finished;
} Rival;

#define MAX_SCENE_SPRITES (MAX_RIVALS + MAP_MAX_LUCKY_BLOCKS)

enum SceneSpriteType
{
    SCENE_LUCKY_BLOCK,
    SCENE_RIVAL
};

typedef struct
{
    float depth;
    float lateral;
    uint8_t type;
    uint8_t index;
} SceneSprite;

uint8_t track_map[MAX_MAP_CELLS];
uint8_t map_width = 20;
uint8_t map_height = 20;
uint8_t selected_map = 0;
uint8_t rival_count = 4;
uint8_t total_laps = 3;
uint8_t checkpoint_count = 0;
MapObject active_map_objects[MAP_MAX_OBJECTS];
uint8_t active_map_object_count = 0;
uint16_t checkpoints_passed = 0;
MapGate active_checkpoints[MAP_MAX_CHECKPOINTS];
MapGate active_finish_line;
MapRoutePoint active_route[MAP_MAX_ROUTE_POINTS];
uint8_t active_route_count = 0;
uint8_t selected_cc = 50;
float cc_speed_scale = 1.0f;
float track_lap_length = 88.0f;
float track_start_x = 9.0f;
float track_start_z = 9.0f;
uint16_t track_start_angle = 0;
float camx = 9.0f;
float camz = 9.0f;
uint16_t angle_index = 0;
float speed = 0.0f;
uint8_t bump_cooldown = 0;
float turn_vel = 0.0f;
float turn_acc = 0.0f;
uint8_t lap = 0;
uint8_t next_cp = 0;
uint8_t finished = 0;
uint8_t final_pos = 0;
uint8_t held_item = ITEM_NONE;
uint16_t turbo_timer = 0;
uint8_t previous_keys = 0;
uint32_t race_ms = 0;
uint32_t lap_start_ms = 0;
uint32_t best_lap_ms = 0;

Rival rivals[MAX_RIVALS];
SceneSprite scene_sprites[MAX_SCENE_SPRITES];
float sine_quarter[ANGLE_QUARTER + 1];
// 4x4 cell pattern per tile type, bit = row * 4 + col. Edit these to restyle the floor.
// order: grass, road H, wall, inner wall, road V, L_NE, L_ES, L_SW, L_WN, finish line
const uint16_t floor_mask[10] = {0x0505, 0x0050, 0xFFFF, 0xA5A5, 0x0202, 0x0C44, 0x4C00, 0x4700, 0x0744, 0x0A50};
float floor_depth_f[64];
float floor_step_f[64];
const uint8_t cc_options[3] = {25, 50, 75};

void load_map(uint8_t map_id)
{
    if (map_id >= MAP_COUNT)
        map_id = 0;
    selected_map = map_id;
    map_width = maps[map_id].width;
    map_height = maps[map_id].height;
    total_laps = maps[map_id].laps;
    checkpoint_count = maps[map_id].checkpoint_count;
    active_map_object_count = maps[map_id].object_count;
    active_route_count = maps[map_id].route_point_count;
    lucky_block_count = maps[map_id].lucky_block_count;
    for (int i = 0; i < MAX_MAP_CELLS; i++)
        track_map[i] = TILE_GRASS;
    for (int i = 0; i < map_width * map_height; i++)
        track_map[i] = maps[map_id].tiles[i];

    track_start_x = maps[map_id].start_x;
    track_start_z = maps[map_id].start_z;
    track_start_angle = maps[map_id].start_angle;
    track_lap_length = maps[map_id].route_length;
    for (int i = 0; i < active_route_count; i++)
    {
        active_route[i].x = maps[map_id].route[i].x;
        active_route[i].z = maps[map_id].route[i].z;
        active_route[i].progress = maps[map_id].route[i].progress;
    }
    active_finish_line.x1 = maps[map_id].finish_x1;
    active_finish_line.z1 = maps[map_id].finish_z1;
    active_finish_line.x2 = maps[map_id].finish_x2;
    active_finish_line.z2 = maps[map_id].finish_z2;
    active_finish_line.route_progress = 0.0f;
    for (int i = 0; i < checkpoint_count; i++)
    {
        active_checkpoints[i].x1 = maps[map_id].checkpoints[i].x1;
        active_checkpoints[i].z1 = maps[map_id].checkpoints[i].z1;
        active_checkpoints[i].x2 = maps[map_id].checkpoints[i].x2;
        active_checkpoints[i].z2 = maps[map_id].checkpoints[i].z2;
        active_checkpoints[i].route_progress = maps[map_id].checkpoints[i].route_progress;
    }
    for (int i = 0; i < lucky_block_count; i++)
    {
        lucky_blocks[i].x = maps[map_id].lucky_blocks[i].x;
        lucky_blocks[i].z = maps[map_id].lucky_blocks[i].z;
        lucky_blocks[i].available = 1;
        lucky_blocks[i].respawn_at = 0;
    }
    for (int i = lucky_block_count; i < MAP_MAX_LUCKY_BLOCKS; i++)
    {
        lucky_blocks[i].x = 0.0f;
        lucky_blocks[i].z = 0.0f;
        lucky_blocks[i].available = 0;
        lucky_blocks[i].respawn_at = 0;
    }
    for (int i = 0; i < active_map_object_count; i++)
    {
        active_map_objects[i].x = maps[map_id].objects[i].x;
        active_map_objects[i].z = maps[map_id].objects[i].z;
        active_map_objects[i].flags = maps[map_id].objects[i].flags;
        active_map_objects[i].angle = maps[map_id].objects[i].angle;
        active_map_objects[i].is_solid = maps[map_id].objects[i].is_solid;
        active_map_objects[i].size = maps[map_id].objects[i].size;
        active_map_objects[i].width = maps[map_id].objects[i].width;
        active_map_objects[i].height = maps[map_id].objects[i].height;
        active_map_objects[i].bmp = maps[map_id].objects[i].bmp;
        active_map_objects[i].scaled_offsets = maps[map_id].objects[i].scaled_offsets;
    }
    for (int i = active_map_object_count; i < MAP_MAX_OBJECTS; i++)
    {
        active_map_objects[i].x = 0.0f;
        active_map_objects[i].z = 0.0f;
        active_map_objects[i].flags = 0;
        active_map_objects[i].angle = 0;
        active_map_objects[i].is_solid = 0;
        active_map_objects[i].size = 1.0f;
        active_map_objects[i].width = 16;
        active_map_objects[i].height = 16;
        active_map_objects[i].bmp = 0;
        active_map_objects[i].scaled_offsets = 0;
    }

    camx = track_start_x;
    camz = track_start_z;
    angle_index = track_start_angle;
    speed = 0.0f;
    lap = 0;
    next_cp = 0;
    checkpoints_passed = 0;
    finished = 0;
    final_pos = 0;
    held_item = ITEM_NONE;
    turbo_timer = 0;
    bump_cooldown = 0;
    turn_vel = 0.0f;
    turn_acc = 0.0f;
    race_ms = 0;
    lap_start_ms = 0;
    best_lap_ms = 0;
}

void draw_title_background()
{
    blit(0, 0, 128, 64, title_bmp, 0, 0, 128, BLIT_1BPP, 0, 0);
}

uint8_t choose_cc_screen()
{
    uint8_t cc_index = selected_cc == 25 ? 0 : selected_cc == 75 ? 2
                                                                 : 1;
    uint8_t previous = KEY_A | KEY_B;
    while (true)
    {
        uint8_t keys = getkey();
        if ((keys & KEY_B) && !(previous & KEY_B))
            return 0;
        if ((keys & KEY_UP) && !(previous & KEY_UP))
            cc_index = cc_index == 0 ? 2 : cc_index - 1;
        if ((keys & KEY_DOWN) && !(previous & KEY_DOWN))
            cc_index = (cc_index + 1) % 3;

        draw_title_background();
        drawstring("SELECT CC", 65, 32);
        for (int i = 0; i < 3; i++)
        {
            int y = 38 + i * 7;
            if (i == cc_index)
                drawchar('>', 61, y);
            drawnum(cc_options[i], 68, y);
            drawstring("CC", 86, y);
        }
        drawstring("A NEXT B BACK", 128 - 4 * 13, 58);
        refreshscreen();

        if ((keys & KEY_A) && !(previous & KEY_A))
        {
            selected_cc = cc_options[cc_index];
            cc_speed_scale = (float)selected_cc / 50.0f;
            return 1;
        }
        previous = keys;
        sleep(FRAME_TIME);
    }
}

uint8_t choose_map_screen()
{
    uint8_t map_choice = selected_map;
    uint8_t previous = KEY_A | KEY_B;
    while (true)
    {
        uint8_t keys = getkey();
        if ((keys & KEY_B) && !(previous & KEY_B))
            return 0;
        if ((keys & KEY_UP) && !(previous & KEY_UP))
            map_choice = map_choice == 0 ? MAP_COUNT - 1 : map_choice - 1;
        if ((keys & KEY_DOWN) && !(previous & KEY_DOWN))
            map_choice = (map_choice + 1) % MAP_COUNT;

        draw_title_background();
        drawstring("SELECT MAP", 65, 32);
        for (int i = 0; i < MAP_COUNT; i++)
        {
            int x = 64 + (i / 2) * 32;
            int y = 39 + (i % 2) * 10;
            if (i == map_choice)
                drawchar('>', x - 7, y);
            drawchar('1' + i, x, y);
            drawstring(maps[i].name, x + 8, y);
        }
        drawstring("A START B BACK", 128 - 4 * 14, 58);
        refreshscreen();

        if ((keys & KEY_A) && !(previous & KEY_A))
        {
            selected_map = map_choice;
            return 1;
        }
        previous = keys;
        sleep(FRAME_TIME);
    }
}

uint8_t choose_rival_count_screen()
{
    uint8_t rival_choice = rival_count;
    uint8_t previous = KEY_A | KEY_B;
    while (true)
    {
        uint8_t keys = getkey();
        if ((keys & KEY_B) && !(previous & KEY_B))
            return 0;
        if ((keys & KEY_LEFT) && !(previous & KEY_LEFT))
            rival_choice = rival_choice == 0 ? MAX_RIVALS : rival_choice - 1;
        if ((keys & KEY_RIGHT) && !(previous & KEY_RIGHT))
            rival_choice = (rival_choice + 1) % (MAX_RIVALS + 1);

        draw_title_background();
        drawstring("SELECT RIVALS", 65, 32);
        drawchar('<', 77, 44);
        drawchar('0' + rival_choice, 92, 44);
        drawchar('>', 107, 44);
        drawstring("A START B BACK", 128 - 4 * 14, 58);
        refreshscreen();

        if ((keys & KEY_A) && !(previous & KEY_A))
        {
            rival_count = rival_choice;
            return 1;
        }
        previous = keys;
        sleep(FRAME_TIME);
    }
}

void show_options_placeholder()
{
    while (true)
    {
        uint8_t keys = getkey();
        draw_title_background();
        drawstring("OPTIONS", 68, 34);
        drawstring("COMING SOON", 59, 43);
        drawstring("B BACK", 128 - 4 * 6, 54);
        refreshscreen();
        if (keys & KEY_B)
            return;
        sleep(FRAME_TIME);
    }
}

void show_credits()
{
    while (true)
    {
        uint8_t keys = getkey();
        fillrect(0, 0, 128, 64, 0);
        drawstring("Kartster: a kart racing game\nfor UNILANG interpreters.\n\nMade by AzizBgBoss.\n\nGITHUB.COM/AZIZBGBOSS/UNIGAMES", 2, 4);
        drawstring("PRESS B TO RETURN", 128 - 4 * 17, 58);
        refreshscreen();
        if (keys & KEY_B)
            return;
        sleep(FRAME_TIME);
    }
}

void choose_race_settings()
{
    uint8_t menu_choice = 0;
    uint8_t previous = 0;
    while (true)
    {
        uint8_t keys = getkey();
        if ((keys & KEY_UP) && !(previous & KEY_UP))
            menu_choice = menu_choice == 0 ? 2 : menu_choice - 1;
        if ((keys & KEY_DOWN) && !(previous & KEY_DOWN))
            menu_choice = (menu_choice + 1) % 3;
        uint8_t confirm = (keys & KEY_A) && !(previous & KEY_A);
        previous = keys;

        draw_title_background();
        if (menu_choice == 0)
            drawchar('>', 61, 34);
        drawstring("START", 68, 34);
        if (menu_choice == 1)
            drawchar('>', 61, 42);
        drawstring("OPTIONS", 68, 42);
        if (menu_choice == 2)
            drawchar('>', 61, 50);
        drawstring("CREDITS", 68, 50);
        drawstring("A SELECT", 128 - 4 * 8, 58);
        refreshscreen();

        if (confirm)
        {
            if (menu_choice == 0)
            {
                while (choose_cc_screen())
                {
                    while (choose_map_screen())
                    {
                        if (choose_rival_count_screen())
                        {
                            previous_keys = 0;
                            return;
                        }
                    }
                }
            }
            else if (menu_choice == 1)
                show_options_placeholder();
            else
                show_credits();
        }
        sleep(FRAME_TIME);
    }
}

uint8_t tile_at_world(float x, float z)
{
    if (x < 0.0f || z < 0.0f)
        return TILE_WALL;
    int tx = (int)(x / FLOOR_BLOCK_SIZE);
    int tz = (int)(z / FLOOR_BLOCK_SIZE);
    if (tx >= map_width || tz >= map_height)
        return TILE_WALL;
    return track_map[tz * map_width + tx];
}

uint8_t is_wall(uint8_t tile)
{
    return tile == TILE_WALL || tile == TILE_INNER_WALL;
}

void precompute_angle_table()
{
    for (int i = 0; i <= ANGLE_QUARTER; i++)
    {
        float radians = (6.28318530718f * i) / ANGLE_STEPS;
        sine_quarter[i] = sin(radians);
    }
}

float angle_sine(int angle)
{
    int index = angle & ANGLE_MASK;
    int quadrant = index >> ANGLE_QUARTER_SHIFT;
    int offset = index & (ANGLE_QUARTER - 1);
    if (quadrant == 0)
        return sine_quarter[offset];
    if (quadrant == 1)
        return sine_quarter[ANGLE_QUARTER - offset];
    if (quadrant == 2)
        return -sine_quarter[offset];
    return -sine_quarter[ANGLE_QUARTER - offset];
}

void precompute_floor_tables()
{
    for (int y = HORIZON + 1; y < 64; y++)
    {
        int row_depth = y - HORIZON;
        floor_depth_f[y] = FLOOR_FOCAL_LENGTH / (float)row_depth;
        floor_step_f[y] = floor_depth_f[y] / 48.0f;
    }
}

uint8_t player_hits_wall(float x, float z)
{
    return is_wall(tile_at_world(x - PLAYER_RADIUS, z - PLAYER_RADIUS)) ||
           is_wall(tile_at_world(x + PLAYER_RADIUS, z - PLAYER_RADIUS)) ||
           is_wall(tile_at_world(x - PLAYER_RADIUS, z + PLAYER_RADIUS)) ||
           is_wall(tile_at_world(x + PLAYER_RADIUS, z + PLAYER_RADIUS));
}

uint8_t player_hits_solid_object(float x, float z)
{
    for (int i = 0; i < active_map_object_count; i++)
    {
        MapObject *object = &active_map_objects[i];
        if (object->is_solid)
        {
            float dx = x - object->x;
            float dz = z - object->z;
            float radius = PLAYER_RADIUS + object->size * 0.25f;
            if (dx * dx + dz * dz < radius * radius)
                return 1;
        }
    }
    return 0;
}

void update_rival_position(Rival *rival)
{
    if (rival->progress >= track_lap_length)
    {
        rival->x = active_route[active_route_count - 1].x;
        rival->z = active_route[active_route_count - 1].z;
        return;
    }

    for (int i = 0; i < active_route_count - 1; i++)
    {
        if (rival->progress <= active_route[i + 1].progress)
        {
            float span = active_route[i + 1].progress - active_route[i].progress;
            float amount = (rival->progress - active_route[i].progress) / span;
            rival->x = active_route[i].x +
                       (active_route[i + 1].x - active_route[i].x) * amount;
            rival->z = active_route[i].z +
                       (active_route[i + 1].z - active_route[i].z) * amount;
            return;
        }
    }
}

void initialize_rival_checkpoints(Rival *rival)
{
    rival->next_checkpoint = 0;
    rival->checkpoints_passed = 0;
    rival->finished = 0;
    while (rival->next_checkpoint < checkpoint_count &&
           rival->progress >= active_checkpoints[rival->next_checkpoint].route_progress)
    {
        rival->next_checkpoint++;
        rival->checkpoints_passed++;
    }
}

void activate_turbo(uint16_t duration)
{
    speed += TURBO_SPEED_BONUS * cc_speed_scale;
    turbo_timer += duration;
    if (turbo_timer > MAX_TURBO_TIME)
        turbo_timer = MAX_TURBO_TIME;
}

void use_turbo_3()
{
    activate_turbo(90);
    held_item = ITEM_TURBO_2;
}

void use_turbo_2()
{
    activate_turbo(60);
    held_item = ITEM_TURBO_1;
}

void use_turbo_1()
{
    activate_turbo(30);
    held_item = ITEM_NONE;
}

uint8_t roll_lucky_item()
{
    int roll = rand(0, 100);
    int cumulative = 0;
    for (int i = 0; i < 3; i++)
    {
        cumulative += lucky_items[i].chance;
        if (roll < cumulative)
            return i + 1;
    }
    return ITEM_TURBO_1;
}

void use_held_item()
{
    if (held_item == ITEM_NONE)
        return;
    enum ItemUseId callback = lucky_items[held_item - 1].on_use_id;
    if (callback == ITEM_USE_TURBO_3)
        use_turbo_3();
    else if (callback == ITEM_USE_TURBO_2)
        use_turbo_2();
    else
        use_turbo_1();
}

void check_lucky_block_pickups()
{
    float dx;
    float dz;

    if (held_item != ITEM_NONE)
        return;
    for (int i = 0; i < lucky_block_count; i++)
    {
        if (lucky_blocks[i].available)
        {
            dx = camx - lucky_blocks[i].x;
            dz = camz - lucky_blocks[i].z;
            if (dx * dx + dz * dz < 1.0f)
            {
                held_item = roll_lucky_item();
                lucky_blocks[i].available = 0;
                lucky_blocks[i].respawn_at = gettime() + 5000;
                return;
            }
        }
    }
}

void update_lucky_blocks(uint64_t now)
{
    for (int i = 0; i < lucky_block_count; i++)
    {
        if (!lucky_blocks[i].available && now >= lucky_blocks[i].respawn_at)
        {
            lucky_blocks[i].available = 1;
            lucky_blocks[i].respawn_at = 0;
        }
    }
}

void update_rival_view(Rival *rival, float s, float c)
{
    float dx = rival->x - camx;
    float dz = rival->z - camz;
    rival->depth = dx * s + dz * c + CAM_BACK;
    rival->lateral = dx * c - dz * s;
}

void draw_time(int x, int y, uint32_t ms)
{
    uint32_t sec = ms / 1000;
    uint32_t s60 = sec % 60;
    drawnum(sec / 60, x, y);
    drawchar(':', x + 6, y);
    if (s60 < 10)
        drawchar('0', x + 12, y);
    drawnum(s60, x + (s60 < 10 ? 18 : 12), y);
    drawchar('.', x + 24, y);
    drawnum((ms / 100) % 10, x + 30, y);
}

uint8_t crossed_gate(MapGate *gate, float px, float pz, float x, float z)
{
    float gate_dx = gate->x2 - gate->x1;
    float gate_dz = gate->z2 - gate->z1;
    float before = gate_dx * (pz - gate->z1) - gate_dz * (px - gate->x1);
    float after = gate_dx * (z - gate->z1) - gate_dz * (x - gate->x1);
    if (before >= 0.0f || after < 0.0f)
        return 0;

    float amount = before / (before - after);
    float cross_x = px + (x - px) * amount;
    float cross_z = pz + (z - pz) * amount;
    float gate_length_squared = gate_dx * gate_dx + gate_dz * gate_dz;
    float along_gate = ((cross_x - gate->x1) * gate_dx +
                        (cross_z - gate->z1) * gate_dz) /
                       gate_length_squared;
    return along_gate >= 0.0f && along_gate <= 1.0f;
}

void check_rival_lines(Rival *rival, float px, float pz)
{
    if (rival->next_checkpoint < checkpoint_count &&
        crossed_gate(&active_checkpoints[rival->next_checkpoint], px, pz, rival->x, rival->z))
    {
        rival->next_checkpoint++;
        rival->checkpoints_passed++;
    }
    if (crossed_gate(&active_finish_line, px, pz, rival->x, rival->z) &&
        rival->next_checkpoint == checkpoint_count)
    {
        rival->checkpoints_passed++;
        if (total_laps == 0)
            rival->finished = 1;
        else
            rival->next_checkpoint = 0;
    }
}

// Checkpoints must be crossed in order and in the driving direction.
void check_lines(float px, float pz)
{
    if (finished)
        return;
    if (next_cp < checkpoint_count &&
        crossed_gate(&active_checkpoints[next_cp], px, pz, camx, camz))
    {
        next_cp++;
        checkpoints_passed++;
    }
    if (crossed_gate(&active_finish_line, px, pz, camx, camz) &&
        next_cp == checkpoint_count)
    {
        checkpoints_passed++;
        next_cp = 0;
        if (total_laps == 0)
        {
            finished = 1;
            return;
        }
        uint32_t lap_ms = race_ms - lap_start_ms;
        if (best_lap_ms == 0 || lap_ms < best_lap_ms)
            best_lap_ms = lap_ms;
        lap++;
        if (lap >= total_laps)
            finished = 1;
        lap_start_ms = race_ms;
    }
}

void physics_step(uint8_t keys)
{
    float dx;
    float dz;

    if (bump_cooldown > 0)
        bump_cooldown--;

    uint8_t on_grass = tile_at_world(camx, camz) == TILE_GRASS;
    uint8_t turbo_active = turbo_timer > 0;
    if (keys & KEY_A)
        speed += 0.005f * PHYSICS_SCALE * cc_speed_scale;
    else if (keys & KEY_B)
        speed -= 0.007f * PHYSICS_SCALE * cc_speed_scale;
    else if (speed > 0.01f * PHYSICS_SCALE)
        speed -= 0.003f * PHYSICS_SCALE;
    else if (speed < -0.005f * PHYSICS_SCALE)
        speed += 0.008f * PHYSICS_SCALE;
    else
        speed = 0.0f;
    float speed_limit = (on_grass ? MAX_GRASS_SPEED : MAX_SPEED) * cc_speed_scale;
    if (turbo_active)
    {
        speed_limit += TURBO_SPEED_BONUS * cc_speed_scale;
        turbo_timer--;
    }
    float reverse_limit = (on_grass ? -MAX_GRASS_SPEED : MAX_REVERSE) * cc_speed_scale;
    if (speed > speed_limit)
    {
        if (turbo_active)
            speed = speed_limit;
        else
        {
            speed -= 0.007f * PHYSICS_SCALE;
            if (speed < speed_limit)
                speed = speed_limit;
        }
    }
    if (speed < reverse_limit)
        speed = reverse_limit;

    float speed_ratio = (speed < 0.0f ? -speed : speed) / (MAX_SPEED * cc_speed_scale);
    if (speed_ratio > 1.0f)
        speed_ratio = 1.0f;
    float turn = speed == 0.0f ? 0.0f : 0.12f * PHYSICS_SCALE * (1.0f - 0.5f * speed_ratio);
    if (speed < 0.0f)
        turn = -turn;
    float turn_target = 0.0f;
    if (keys & KEY_LEFT)
        turn_target -= turn;
    if (keys & KEY_RIGHT)
        turn_target += turn;
    turn_vel += (turn_target - turn_vel) * 0.25f;
    turn_acc += turn_vel * ANGLE_UNITS_PER_RAD;
    int turn_steps = (int)turn_acc;
    turn_acc -= turn_steps;
    angle_index = (angle_index + turn_steps) & ANGLE_MASK;

    float s = angle_sine(angle_index);
    float c = angle_sine(angle_index + ANGLE_QUARTER);
    float prev_x = camx;
    float prev_z = camz;
    float next_x = camx + s * speed;
    float next_z = camz + c * speed;
    uint8_t hit_wall = 0;
    if (player_hits_wall(next_x, camz) || player_hits_solid_object(next_x, camz))
        hit_wall = 1;
    else
        camx = next_x;
    if (player_hits_wall(camx, next_z) || player_hits_solid_object(camx, next_z))
        hit_wall = 1;
    else
        camz = next_z;
    if (hit_wall)
        speed *= 0.85f;
    check_lucky_block_pickups();
    check_lines(prev_x, prev_z);

    for (int i = 0; i < rival_count; i++)
    {
        float prev_x = rivals[i].x;
        float prev_z = rivals[i].z;
        if (total_laps == 0)
        {
            if (!rivals[i].finished && rivals[i].progress < track_lap_length)
            {
                rivals[i].progress += rivals[i].speed;
                if (rivals[i].progress > track_lap_length)
                    rivals[i].progress = track_lap_length;
            }
        }
        else
        {
            rivals[i].progress += rivals[i].speed;
            if (rivals[i].progress >= track_lap_length)
                rivals[i].progress -= track_lap_length;
        }
        update_rival_position(&rivals[i]);
        check_rival_lines(&rivals[i], prev_x, prev_z);
        update_rival_view(&rivals[i], s, c);

        dx = rivals[i].x - camx;
        dz = rivals[i].z - camz;
        if (!rivals[i].finished && bump_cooldown == 0 &&
            dx * dx + dz * dz < 4.0f * PLAYER_RADIUS * PLAYER_RADIUS)
        {
            speed = speed >= 0.0f ? -MAX_SPEED * 0.4f * cc_speed_scale : MAX_SPEED * 0.4f * cc_speed_scale;
            rivals[i].progress -= 1.5f;
            if (total_laps == 0)
            {
                if (rivals[i].progress < 0.0f)
                    rivals[i].progress = 0.0f;
            }
            else if (rivals[i].progress < 0.0f)
                rivals[i].progress += track_lap_length;
            update_rival_position(&rivals[i]);
            update_rival_view(&rivals[i], s, c);
            bump_cooldown = BUMP_COOLDOWN_STEPS;
        }
    }
}

void blit_bmp(int16_t x, int16_t y, uint8_t w, uint8_t h, const uint8_t *data, uint8_t flags)
{
    blit(x, y, w, h, data, 0, 0, w, BLIT_2BPP | BLIT_TRANSPARENT | flags, 0, 3);
}

void draw_lucky_block(float lateral, float depth, uint8_t frame)
{
    if (depth <= 0.0f || depth > MAX_RENDER_DEPTH)
        return;
    float projection_depth = depth < 1.0f ? 1.0f : depth;
    int size = (int)(48.0f / projection_depth);
    if (size > 16)
        size = 16;
    if (size < 1)
        return;
    int center_x = 64 + (int)(lateral * 48.0f / projection_depth);
    int bottom_y = HORIZON + (int)(40.0f / projection_depth);
    int left = center_x - size / 2;
    int top = bottom_y - size;
    int bytes_per_row = (size + 3) / 4;
    int sprite_offset = lucky_scaled_offsets[size] + frame * size * bytes_per_row;
    blit_bmp(left, top, size, size, lucky_scaled_bmp + sprite_offset, 0);
}

void draw_item_icon(uint8_t item, int x, int y)
{
    blit_bmp(x, y, 8, 8, lucky_items[item - 1].bmp, 0);
}

void draw_item_hud()
{
    int x = 2;
    int y = 8;
    fillrect(x + 1, y, 10, 1, 1);
    fillrect(x + 1, y + 11, 10, 1, 1);
    fillrect(x, y + 1, 1, 10, 1);
    fillrect(x + 11, y + 1, 1, 10, 1);
    fillrect(x + 1, y + 1, 10, 10, 0);
    if (held_item == ITEM_NONE)
        drawstring("EMPTY", x + 14, y + 3);
    else
    {
        draw_item_icon(held_item, x + 2, y + 2);
        drawstring(lucky_items[held_item - 1].name, x + 14, y + 3);
    }
}

// draw a kart at camera-space position (lx, zc), picking the prerendered size for its distance
// kind: 0 straight, 1 turning left, 2 turning right (left sprite flipped)
void draw_kart(float lx, float zc, int kind)
{
    if (zc <= 0.0f || zc > MAX_RENDER_DEPTH)
        return;
    float projection_depth = zc < 1.0f ? 1.0f : zc;
    int n = (int)(48.0f / projection_depth);
    if (n > 16)
        n = 16;
    if (n < 1)
        return;
    int sx = 64 + (int)(lx * 48.0f / projection_depth);
    int sy = HORIZON + (int)(40.0f / projection_depth);
    if (sy > 63)
        sy = 63;
    int x0 = sx - n / 2;
    int y0 = sy - n;
    if (x0 + n <= 0 || x0 >= 128 || y0 < 0)
        return;
    if (kind == 0)
        blit_bmp(x0, y0, n, n, kart_bmp + kart_off[16 - n], 0);
    else if (kind == 1)
        blit_bmp(x0, y0, n, n, kart_left_bmp + kart_off[16 - n], 0);
    else
        blit_bmp(x0, y0, n, n, kart_left_bmp + kart_off[16 - n], BLIT_FLIP_X);
}

uint8_t map_object_facing_camera(MapObject *object)
{
    if (object->angle >= ANGLE_STEPS)
        return 1;

    float to_camera_x = camx - object->x;
    float to_camera_z = camz - object->z;
    float face_x = angle_sine(object->angle);
    float face_z = angle_sine(object->angle + ANGLE_QUARTER);
    float facing_dot = to_camera_x * face_x + to_camera_z * face_z;
    return facing_dot > 0.0f &&
           facing_dot * facing_dot >=
               0.5f * (to_camera_x * to_camera_x + to_camera_z * to_camera_z);
}

void draw_map_object(MapObject *object, float lateral, float depth)
{
    if (depth <= 0.0f || depth > MAX_RENDER_DEPTH ||
        !map_object_facing_camera(object))
        return;
    float projection_depth = depth < 1.0f ? 1.0f : depth;
    int width = (int)(48.0f * object->size / projection_depth);
    if (width > 16)
        width = 16;
    if (width < 1)
        return;
    int height = (width * object->height + object->width / 2) / object->width;
    int center_x = 64 + (int)(lateral * 48.0f / projection_depth);
    int bottom_y = HORIZON + (int)(40.0f / projection_depth);
    int left = center_x - width / 2;
    int top = bottom_y - height;
    if (left + width <= 0 || left >= 128 || bottom_y < 0 || top >= 64)
        return;
    blit_bmp(left, top, width, height,
             object->bmp + romread((uint32_t)object->scaled_offsets + width * 2, 2), object->flags);
}

uint8_t main()
{
    if (isflagsupported(FLAG_GRAPHICS, GFX_MONO_128X64))
        flag(FLAG_GRAPHICS, GFX_MONO_128X64);
    else
    {
        printf("128x64@1 graphics unsupported, exiting.\n");
        return 1;
    }

    if (isflagsupported(1, 1))
        flag(1, 1);
    else
    {
        printf("NES keyboard unsupported, exiting.\n");
        return 1;
    }

    srand(gettime());
    precompute_floor_tables();
    precompute_angle_table();

race_menu:
    choose_race_settings();
    load_map(selected_map);
    for (int i = 0; i < rival_count; i++)
    {
        rivals[i].speed = (0.16f + i * 0.09f) * PHYSICS_SCALE * cc_speed_scale;
        rivals[i].progress = (i + 1) * track_lap_length / (rival_count + 1);
        update_rival_position(&rivals[i]);
        initialize_rival_checkpoints(&rivals[i]);
    }

    uint64_t last_time = gettime();
    uint64_t frame_time = last_time;
    uint32_t time_acc = 0;
    uint64_t race_start = last_time;
    uint64_t finish_time = 0;
    uint8_t finish_wait_started = 0;
    uint8_t return_to_menu = 0;

    while (true)
    {
        uint64_t now = gettime();
        time_acc += (now - last_time) * 3;
        last_time = now;
        update_lucky_blocks(now);
        if (!finished)
            race_ms = (uint32_t)(now - race_start);

        uint8_t keys = getkey();
        if (keys & KEY_START)
            return_to_menu = 1;
        if ((keys & KEY_UP) && !(previous_keys & KEY_UP))
            use_held_item();
        previous_keys = keys;

        uint8_t steps = 0;
        while (time_acc >= STEP_UNITS && steps < MAX_STEPS)
        {
            physics_step(keys);
            time_acc -= STEP_UNITS;
            steps++;
        }
        if (time_acc >= STEP_UNITS)
            time_acc = 0;

        if (finished)
        {
            if (!finish_wait_started)
            {
                finish_time = now;
                finish_wait_started = 1;
            }
            else if (now - finish_time >= 5000)
                return_to_menu = 1;
        }

        float s = angle_sine(angle_index);
        float c = angle_sine(angle_index + ANGLE_QUARTER);
        for (int i = 0; i < rival_count; i++)
            update_rival_view(&rivals[i], s, c);

        for (int y = HORIZON + 2; y < 64; y += FLOOR_SCALE)
        {
            float z = floor_depth_f[y];
            float k = floor_step_f[y];
            float dx = c * k;
            float dz = -s * k;
            // +128 keeps coords positive so (int) acts as floor; cells are 0.5 units, offset 256
            float wx = camx + s * (z - CAM_BACK) - dx * FLOOR_HALF_WIDTH + 128.0f;
            float wz = camz + c * (z - CAM_BACK) - dz * FLOOR_HALF_WIDTH + 128.0f;
            int tx = (int)(wx * 2.0f);
            int tz = (int)(wz * 2.0f);
            int sx = dx > 0.0f ? 1 : -1;
            int sz = dz > 0.0f ? 1 : -1;
            float adx = dx > 0.0f ? dx : -dx;
            float adz = dz > 0.0f ? dz : -dz;
            float fx = wx - tx * 0.5f;
            float fz = wz - tz * 0.5f;
            float tdx = adx > 0.0001f ? 0.5f / adx : 100000.0f;
            float tdz = adz > 0.0001f ? 0.5f / adz : 100000.0f;
            float tmx = adx > 0.0001f ? (sx > 0 ? 0.5f - fx : fx) / adx : 100000.0f;
            float tmz = adz > 0.0001f ? (sz > 0 ? 0.5f - fz : fz) / adz : 100000.0f;
            int draw_h = FLOOR_SCALE;
            if (y + draw_h > 64)
                draw_h = 64 - y;
            int x0 = 0;
            int run_start = -1;
            while (x0 < 128)
            {
                float tn = tmx < tmz ? tmx : tmz;
                int x1 = tn >= 128.0f ? 128 : (int)tn;
                if (x1 > x0)
                {
                    int cu = tx - 256;
                    int cv = tz - 256;
                    uint8_t on = 1;
                    if (cu >= 0 && cv >= 0 && (cu >> 2) < map_width && (cv >> 2) < map_height)
                        on = (floor_mask[track_map[(cv >> 2) * map_width + (cu >> 2)]] >>
                              (((cv & 3) << 2) | (cu & 3))) &
                             1;
                    if (on)
                    {
                        if (run_start < 0)
                            run_start = x0;
                    }
                    else if (run_start >= 0)
                    {
                        fillrect(run_start, y, x0 - run_start, draw_h, 1);
                        run_start = -1;
                    }
                    x0 = x1;
                }
                if (tmx < tmz)
                {
                    tx += sx;
                    tmx += tdx;
                }
                else
                {
                    tz += sz;
                    tmz += tdz;
                }
            }
            if (run_start >= 0)
                fillrect(run_start, y, 128 - run_start, draw_h, 1);
        }

        uint8_t lucky_frame = (now / 125) % 6;
        uint8_t scene_sprite_count = 0;
        for (int i = 0; i < lucky_block_count; i++)
        {
            if (lucky_blocks[i].available)
            {
                float dx = lucky_blocks[i].x - camx;
                float dz = lucky_blocks[i].z - camz;
                float depth = dx * s + dz * c + CAM_BACK;
                float lateral = dx * c - dz * s;
                if (depth > 0.0f && depth <= MAX_RENDER_DEPTH)
                {
                    scene_sprites[scene_sprite_count].depth = depth;
                    scene_sprites[scene_sprite_count].lateral = lateral;
                    scene_sprites[scene_sprite_count].type = SCENE_LUCKY_BLOCK;
                    scene_sprites[scene_sprite_count++].index = i;
                }
            }
        }

        for (int i = 0; i < rival_count; i++)
        {
            if (rivals[i].depth > 0.0f && rivals[i].depth <= MAX_RENDER_DEPTH)
            {
                scene_sprites[scene_sprite_count].depth = rivals[i].depth;
                scene_sprites[scene_sprite_count].lateral = rivals[i].lateral;
                scene_sprites[scene_sprite_count].type = SCENE_RIVAL;
                scene_sprites[scene_sprite_count++].index = i;
            }
        }

        for (int pass = 0; pass < scene_sprite_count; pass++)
        {
            int far = pass;
            for (int i = pass + 1; i < scene_sprite_count; i++)
            {
                if (scene_sprites[i].depth > scene_sprites[far].depth)
                    far = i;
            }
            if (far != pass)
            {
                float swap_depth = scene_sprites[pass].depth;
                float swap_lateral = scene_sprites[pass].lateral;
                uint8_t swap_type = scene_sprites[pass].type;
                uint8_t swap_index = scene_sprites[pass].index;
                scene_sprites[pass].depth = scene_sprites[far].depth;
                scene_sprites[pass].lateral = scene_sprites[far].lateral;
                scene_sprites[pass].type = scene_sprites[far].type;
                scene_sprites[pass].index = scene_sprites[far].index;
                scene_sprites[far].depth = swap_depth;
                scene_sprites[far].lateral = swap_lateral;
                scene_sprites[far].type = swap_type;
                scene_sprites[far].index = swap_index;
            }

            uint8_t sprite_type = scene_sprites[pass].type;
            uint8_t sprite_index = scene_sprites[pass].index;
            float sprite_depth = scene_sprites[pass].depth;
            float sprite_lateral = scene_sprites[pass].lateral;
            if (sprite_type == SCENE_LUCKY_BLOCK)
                draw_lucky_block(sprite_lateral, sprite_depth, lucky_frame);
            else
            {
                int rival_kind = 0;
                float side = rivals[sprite_index].x - camx;
                if (side < -0.5f)
                    rival_kind = 2;
                else if (side > 0.5f)
                    rival_kind = 1;
                draw_kart(sprite_lateral, sprite_depth, rival_kind);
            }
        }

        for (int i = 0; i < active_map_object_count; i++)
        {
            float dx = active_map_objects[i].x - camx;
            float dz = active_map_objects[i].z - camz;
            float depth = dx * s + dz * c + CAM_BACK;
            float lateral = dx * c - dz * s;
            draw_map_object(&active_map_objects[i], lateral, depth);
        }

        // player kart (fixed at bottom center), side sprite while steering
        if ((keys & KEY_LEFT) && speed != 0.0f)
            blit_bmp(56, 47, 16, 16, player_left_bmp, 0);
        else if ((keys & KEY_RIGHT) && speed != 0.0f)
            blit_bmp(56, 47, 16, 16, player_left_bmp, BLIT_FLIP_X);
        else
            blit_bmp(56, 47, 16, 16, player_bmp, 0);

        // HUD: position from completed checkpoints, lap, total time, best lap
        int pos = 1;
        for (int i = 0; i < rival_count; i++)
        {
            if (rivals[i].checkpoints_passed > checkpoints_passed)
                pos++;
        }
        if (finished)
        {
            if (final_pos == 0)
                final_pos = pos;
            pos = final_pos;
        }
        drawchar('P', 0, 0);
        drawnum(pos, 6, 0);
        drawchar('/', 12, 0);
        drawnum(rival_count + 1, 18, 0);
        int speed_kmh = (int)((speed < 0.0f ? -speed : speed) * SPEED_KMH_SCALE + 0.5f);
        if (total_laps > 0)
        {
            drawchar('L', 60, 0);
            drawnum(lap < total_laps ? lap + 1 : total_laps, 66, 0);
            drawchar('/', 72, 0);
            drawnum(total_laps, 78, 0);
        }
        draw_time(92, 0, race_ms);
        if (best_lap_ms > 0)
        {
            drawchar('B', 84, 7);
            draw_time(92, 7, best_lap_ms);
        }
        drawchar('0' + (speed_kmh / 100) % 10, 128 - 4 * 7 - 1, 14);
        drawchar('0' + (speed_kmh / 10) % 10, 128 - 4 * 6 - 1, 14);
        drawchar('0' + speed_kmh % 10, 128 - 4 * 5 - 1, 14);
        drawstring("km/h", 128 - 4 * 4, 14);
        draw_item_hud();
        if (finished)
        {
            fillrect(47, 11, 40, 8, 0);
            drawstring("FINISH", 49, 12);
        }
        if (finished)
        {
            fillrect(35, 20, 70, 8, 0);
            drawstring("START: MENU", 37, 21);
        }

        refreshscreen(); // update the display and it automatically clears the buffer for the next frame

        if (return_to_menu)
            break;

        while (gettime() - frame_time < FRAME_TIME)
            sleep(1);

        frame_time += FRAME_TIME;
        if (gettime() - frame_time > FRAME_TIME * 5)
            frame_time = gettime();
    }
    goto race_menu;
}

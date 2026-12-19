#ifndef KARTSTER_MAPS_H
#define KARTSTER_MAPS_H

#define MAP_MAX_LUCKY_BLOCKS 8
#define MAP_MAX_CHECKPOINTS 8
#define MAP_MAX_ROUTE_POINTS 32
#define MAP_MAX_OBJECTS 8
#define MAP_OBJECT_ALL_DIRECTIONS 1024

typedef struct
{
    float x1;
    float z1;
    float x2;
    float z2;
    float route_progress;
} MapGate;

typedef struct
{
    float x;
    float z;
} MapLuckyBlock;

typedef struct
{
    float x;
    float z;
    uint8_t flags;
    uint16_t angle; // Face normal in angle steps; the sentinel enables all-side visibility.
    uint8_t is_solid;
    float size; // World-space width multiplier.
    uint8_t width;
    uint8_t height;
    const uint8_t *bmp;
    const uint16_t *scaled_offsets;
} MapObject;

typedef struct
{
    float x;
    float z;
    float progress;
} MapRoutePoint;

typedef struct
{
    const char name[7];
    const uint8_t *tiles;
    uint8_t width;
    uint8_t height;
    uint8_t laps;
    float start_x;
    float start_z;
    uint16_t start_angle;
    const MapRoutePoint *route;
    uint8_t route_point_count;
    float route_length;
    float finish_x1;
    float finish_z1;
    float finish_x2;
    float finish_z2;
    const MapLuckyBlock *lucky_blocks;
    uint8_t lucky_block_count;
    const MapGate *checkpoints;
    uint8_t checkpoint_count;
    const MapObject *objects;
    uint8_t object_count;
} MapDefinition;

#define MAP_ONE_WIDTH 20
#define MAP_ONE_HEIGHT 20

const uint8_t map_one[MAP_ONE_WIDTH * MAP_ONE_HEIGHT] = {
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 0, 0, 6, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 7, 0, 0, 2,
    2, 0, 0, 4, 6, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 7, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 6, 1, 1, 1, 1, 1, 1, 1, 1, 7, 4, 4, 0, 0, 2,
    2, 0, 0, 9, 9, 9, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 4, 5, 1, 1, 1, 1, 1, 1, 1, 1, 8, 4, 4, 0, 0, 2,
    2, 0, 0, 4, 5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 8, 4, 0, 0, 2,
    2, 0, 0, 5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 8, 0, 0, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2
};

const MapLuckyBlock map_one_lucky_blocks[] = {
    {23.0f, 31.0f},
    {27.0f, 31.0f},
    {29.0f, 31.0f}
};
#define MAP_ONE_LUCKY_BLOCK_COUNT (sizeof(map_one_lucky_blocks) / sizeof(map_one_lucky_blocks[0]))

const MapGate map_one_checkpoints[] = {
    {0.0f, 20.0f, 20.0f, 20.0f, 11.0f},
    {20.0f, 40.0f, 20.0f, 20.0f, 33.0f},
    {40.0f, 20.0f, 20.0f, 20.0f, 55.0f},
    {20.0f, 0.0f, 20.0f, 20.0f, 77.0f}
};
#define MAP_ONE_CHECKPOINT_COUNT (sizeof(map_one_checkpoints) / sizeof(map_one_checkpoints[0]))

const MapRoutePoint map_one_route[] = {
    {9.0f, 9.0f, 0.0f},
    {9.0f, 31.0f, 22.0f},
    {31.0f, 31.0f, 44.0f},
    {31.0f, 9.0f, 66.0f},
    {9.0f, 9.0f, 88.0f}
};
#define MAP_ONE_ROUTE_POINT_COUNT (sizeof(map_one_route) / sizeof(map_one_route[0]))

const MapObject map_one_objects[] = {
    // x, z, flags, angle, is_solid, size, width, height, bmp, scaled_offsets
    {0.0f, 0.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets},
    {5.0f, 15.0f, 0, 512, 1, 1.0f, 16, 16, sign_scaled_bmp, sign_scaled_offsets},
    {35.0f, 11.0f, 0, 0, 1, 1.0f, 16, 16, sign_scaled_bmp, sign_scaled_offsets},
    {5.0f, 13.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets},
    {35.0f, 13.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets},
    {3.0f, 35.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets}
};
#define MAP_ONE_OBJECT_COUNT (sizeof(map_one_objects) / sizeof(map_one_objects[0]))

#define MAP_LONG_WIDTH 6
#define MAP_LONG_HEIGHT 16

const uint8_t map_long[MAP_LONG_WIDTH * MAP_LONG_HEIGHT] = {
    2, 2, 2, 2, 2, 2, 2, 6, 1, 1, 7, 2,
    2, 9, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 4, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 4, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 4, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 4, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 4, 3, 3, 4, 2, 2, 4, 3, 3, 4, 2,
    2, 5, 1, 1, 8, 2, 2, 2, 2, 2, 2, 2
};

const MapLuckyBlock map_long_lucky_blocks[] = {
    {5.0f, 29.0f},
    {7.0f, 29.0f},
    {9.0f, 29.0f}
};
#define MAP_LONG_LUCKY_BLOCK_COUNT (sizeof(map_long_lucky_blocks) / sizeof(map_long_lucky_blocks[0]))

const MapGate map_long_checkpoints[] = {
    {0.0f, 16.0f, 6.0f, 16.0f, 9.0f},
    {6.0f, 32.0f, 6.0f, 16.0f, 25.0f},
    {12.0f, 16.0f, 6.0f, 16.0f, 41.0f},
    {6.0f, 0.0f, 6.0f, 16.0f, 57.0f}
};
#define MAP_LONG_CHECKPOINT_COUNT (sizeof(map_long_checkpoints) / sizeof(map_long_checkpoints[0]))

const MapRoutePoint map_long_route[] = {
    {3.0f, 7.0f, 0.0f},
    {3.0f, 29.0f, 22.0f},
    {9.0f, 29.0f, 28.0f},
    {9.0f, 3.0f, 54.0f},
    {3.0f, 3.0f, 60.0f},
    {3.0f, 7.0f, 64.0f}
};
#define MAP_LONG_ROUTE_POINT_COUNT (sizeof(map_long_route) / sizeof(map_long_route[0]))

const MapObject map_long_objects[] = {
    {1.0f, 12.0f, 0, 512, 1, 1.0f, 16, 16, sign_scaled_bmp, sign_scaled_offsets},
    {10.0f, 12.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets}
};
#define MAP_LONG_OBJECT_COUNT (sizeof(map_long_objects) / sizeof(map_long_objects[0]))

#define MAP_N_WIDTH 20
#define MAP_N_HEIGHT 20

const uint8_t map_n[MAP_N_WIDTH * MAP_N_HEIGHT] = {
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 6, 1, 1, 1, 1, 1, 1, 4, 7, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 1, 1, 1, 1, 1, 1, 1, 4, 4, 4, 0, 0, 0, 0, 9, 9, 9, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 1, 1, 1, 1, 1, 1, 4, 4, 4, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 5, 1, 1, 1, 1, 1, 4, 8, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2
};

const MapGate map_n_checkpoints[] = {
    {18.0f, 21.0f, 24.0f, 21.0f, 62.0f},
    {29.0f, 38.0f, 29.0f, 32.0f, 84.0f}
};
#define MAP_N_CHECKPOINT_COUNT (sizeof(map_n_checkpoints) / sizeof(map_n_checkpoints[0]))

const MapRoutePoint map_n_route[] = {
    {5.0f, 35.0f, 0.0f},
    {5.0f, 5.0f, 30.0f},
    {21.0f, 5.0f, 46.0f},
    {21.0f, 35.0f, 76.0f},
    {35.0f, 35.0f, 90.0f},
    {35.0f, 5.0f, 120.0f}
};
#define MAP_N_ROUTE_POINT_COUNT (sizeof(map_n_route) / sizeof(map_n_route[0]))

const MapObject map_n_objects[] = {
    {9.0f, 29.0f, BLIT_FLIP_X, 0, 1, 1.0f, 16, 16, sign_scaled_bmp, sign_scaled_offsets},
    {1.0f, 29.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets},
    {9.0f, 25.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets}
};
#define MAP_N_OBJECT_COUNT (sizeof(map_n_objects) / sizeof(map_n_objects[0]))

#define MAP_FIGURE8_WIDTH 20
#define MAP_FIGURE8_HEIGHT 20

const uint8_t map_figure8[MAP_FIGURE8_WIDTH * MAP_FIGURE8_HEIGHT] = {
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 6, 4, 1, 1, 1, 1, 1, 1, 7, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 1, 1, 1, 1, 1, 1, 1, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 4, 4, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 2,
    2, 4, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2,
    2, 4, 5, 1, 1, 1, 1, 1, 1, 4, 4, 4, 1, 1, 1, 1, 4, 6, 4, 2,
    2, 0, 1, 1, 1, 1, 1, 1, 1, 9, 9, 9, 1, 1, 1, 1, 4, 4, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 4, 0, 0, 0, 0, 4, 4, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 4, 1, 1, 1, 1, 1, 1, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 4, 1, 1, 1, 1, 1, 8, 4, 2,
    2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2
};

const MapGate map_figure8_checkpoints[] = {
    {24.0f, 13.0f, 18.0f, 13.0f, 8.0f},
    {32.0f, 29.0f, 38.0f, 29.0f, 86.0f}
};
#define MAP_FIGURE8_CHECKPOINT_COUNT (sizeof(map_figure8_checkpoints) / sizeof(map_figure8_checkpoints[0]))

const MapRoutePoint map_figure8_route[] = {
    {21.0f, 21.0f, 0.0f},
    {21.0f, 5.0f, 16.0f},
    {5.0f, 5.0f, 32.0f},
    {5.0f, 21.0f, 48.0f},
    {21.0f, 21.0f, 64.0f},
    {35.0f, 21.0f, 78.0f},
    {35.0f, 35.0f, 92.0f},
    {21.0f, 35.0f, 106.0f},
    {21.0f, 21.0f, 120.0f}
};
#define MAP_FIGURE8_ROUTE_POINT_COUNT (sizeof(map_figure8_route) / sizeof(map_figure8_route[0]))

const MapObject map_figure8_objects[] = {
    {25.0f, 17.0f, 0, 0, 1, 1.0f, 16, 16, sign_scaled_bmp, sign_scaled_offsets},
    {17.0f, 17.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets},
    {25.0f, 13.0f, 0, MAP_OBJECT_ALL_DIRECTIONS, 1, 1.5f, 16, 24, tree_scaled_bmp, tree_scaled_offsets}
};
#define MAP_FIGURE8_OBJECT_COUNT (sizeof(map_figure8_objects) / sizeof(map_figure8_objects[0]))

const MapDefinition maps[] = {
    {
        "O RING",
        map_one,
        MAP_ONE_WIDTH,
        MAP_ONE_HEIGHT,
        3,
        9.0f,
        9.0f,
        0,
        map_one_route,
        MAP_ONE_ROUTE_POINT_COUNT,
        88.0f,
        0.0f,
        13.0f,
        20.0f,
        13.0f,
        map_one_lucky_blocks,
        MAP_ONE_LUCKY_BLOCK_COUNT,
        map_one_checkpoints,
        MAP_ONE_CHECKPOINT_COUNT,
        map_one_objects,
        MAP_ONE_OBJECT_COUNT
    },
    {
        "LONG",
        map_long,
        MAP_LONG_WIDTH,
        MAP_LONG_HEIGHT,
        1,
        3.0f,
        7.0f,
        0,
        map_long_route,
        MAP_LONG_ROUTE_POINT_COUNT,
        64.0f,
        0.0f,
        5.0f,
        6.0f,
        5.0f,
        map_long_lucky_blocks,
        MAP_LONG_LUCKY_BLOCK_COUNT,
        map_long_checkpoints,
        MAP_LONG_CHECKPOINT_COUNT,
        map_long_objects,
        MAP_LONG_OBJECT_COUNT
    },
    {
        "N RUN",
        map_n,
        MAP_N_WIDTH,
        MAP_N_HEIGHT,
        0,
        5.0f,
        35.0f,
        512,
        map_n_route,
        MAP_N_ROUTE_POINT_COUNT,
        120.0f,
        38.0f,
        7.0f,
        32.0f,
        7.0f,
        0,
        0,
        map_n_checkpoints,
        MAP_N_CHECKPOINT_COUNT,
        map_n_objects,
        MAP_N_OBJECT_COUNT
    },
    {
        "FIG 8",
        map_figure8,
        MAP_FIGURE8_WIDTH,
        MAP_FIGURE8_HEIGHT,
        2,
        21.0f,
        21.0f,
        512,
        map_figure8_route,
        MAP_FIGURE8_ROUTE_POINT_COUNT,
        120.0f,
        24.0f,
        23.0f,
        18.0f,
        23.0f,
        0,
        0,
        map_figure8_checkpoints,
        MAP_FIGURE8_CHECKPOINT_COUNT,
        map_figure8_objects,
        MAP_FIGURE8_OBJECT_COUNT
    }
};

#define MAP_COUNT (sizeof(maps) / sizeof(MapDefinition))

#endif

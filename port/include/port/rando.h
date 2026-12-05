#ifndef PORT_RANDO_H
#define PORT_RANDO_H

#include <PR/ultratypes.h>

/* The seed block: what web/src/game/rando/compile.ts makes of a DK64-Randomizer .lanky seed, handed to the C side by
 * port_rando_buffer / port_rando_commit (browser) or --rando (headless). Little-endian. A RandoHeader, then
 * chunkCount chunks, each a RandoChunk and `size` bytes padded to 4.
 * The SHA-256 of the whole block is the seed's identity (save binding, quicksave build id), so RANDO_FORMAT must change
 * with anything that changes what a seed means to the game: the same .lanky then gets a new fingerprint. */

#define RANDO_MAGIC 0x31524B57u /* "WKR1" */
#define RANDO_FORMAT 2
#define RANDO_MAX_SIZE 0x20000
#define RANDO_MAX_LOCATIONS 2048

typedef struct {
    u32 magic;
    u16 format;
    u16 chunkCount;
    u32 size; /* whole block */
    u8 hash[5]; /* the seed's display hash digits 0..9 */
    u8 pad[3];
} RandoHeader;

typedef struct {
    u16 tag;
    u16 count; /* records */
    u32 size;  /* bytes after this header, before padding */
} RandoChunk;

enum {
    RANDO_CHUNK_GAME = 1,      /* one RandoGame */
    RANDO_CHUNK_START = 2,     /* RandoItem[]: given on a new file */
    RANDO_CHUNK_LOCATIONS = 3, /* RandoLocation[] */
    RANDO_CHUNK_EXITS = 4,     /* RandoExit[]: loading zones the level order sends elsewhere */
    RANDO_CHUNK_ENEMIES = 5,   /* RandoEnemy[], sorted by (map, spawner): the enemy rando's enemies */
    RANDO_CHUNK_KASPLATS = 6,  /* RandoKasplat[]: every kasplat the kasplat rando places */
    RANDO_CHUNK_HINTS = 7,     /* count x {u16 offset, u16 length}, then the texts: the Wrinkly hints by text index */
    RANDO_CHUNK_WIPES = 8,      /* count x {u8 map, u8 RANDO_WIPE_*}, by map: the game's own CBs / coins removed */
    RANDO_CHUNK_PLACEMENTS = 9, /* RandoPlacement[], by map: the CB and coin rando's bananas and coins */
    RANDO_CHUNK_BALLOONS = 10,  /* RandoBalloon[]: the CB rando's balloons */
};

#define RANDO_WIPE_CBS 0x1   /* colored bananas and balloons */
#define RANDO_WIPE_COINS 0x2 /* banana coins */

enum {
    RANDO_PLACE_CB = 0,    /* a colored banana */
    RANDO_PLACE_BUNCH = 1, /* a bunch of five */
    RANDO_PLACE_COIN = 2,  /* a banana coin */
};

typedef struct {
    u8 map;
    u8 kind; /* RANDO_PLACE_* */
    u8 kong;
    u8 pad;
    f32 x, y, z, scale;
} RandoPlacement;

#define RANDO_BALLOON_POINTS 12
typedef struct {
    u8 map;
    u8 kong;
    u8 speed;
    u8 points; /* of path */
    s16 spawnX, spawnY, spawnZ;
    s16 pad;
    s16 path[RANDO_BALLOON_POINTS][3];
} RandoBalloon;

/* A kasplat: its kong, at a spot of the randomizer's KasplatLocationList (one of the game's own kasplats' when
 * vanilla, else a new spawner patrolling the bounds rectangle) */
typedef struct {
    u8 map;
    u8 kong;
    u8 vanilla;
    u8 scale; /* setup scale, 0x32 = 1 */
    s16 x, y, z;
    s16 xMin, xMax, zMin, zMax;
    u16 pad;
} RandoKasplat;

/* The enemy at spawner `spawner` (SpawnNode.id) of `map`: the randomizer's Enemies value (a spawn entry index) */
typedef struct {
    u8 map;
    u8 spawner;
    u8 enemy;
    u8 speed; /* chase speed (with RANDO_ENEMY_SPEEDS) */
} RandoEnemy;

/* RandoGame.enemyFlags */
#define RANDO_ENEMY_SPEEDS 0x1 /* enemy_speed_rando */
#define RANDO_ENEMY_SIZES 0x2  /* randomize_enemy_sizes */

/* A loading zone of `container` that leads to (fromMap, fromExit) leads to (toMap, toExit) instead */
typedef struct {
    u8 container;
    u8 fromMap;
    u8 fromExit;
    u8 toMap;
    u8 toExit;
    u8 pad[3];
} RandoExit;

/* RandoGame.features */
#define RANDO_F_ITEMS 0x1u        /* item shuffle */
#define RANDO_F_MOVES 0x2u        /* moves and shop slots shuffled */
#define RANDO_F_KONGS 0x4u        /* kong items */
#define RANDO_F_LEVEL_ORDER 0x8u  /* lobby entrances shuffled */
#define RANDO_F_ENEMIES 0x10u
#define RANDO_F_KASPLATS 0x20u
#define RANDO_F_CBS 0x40u
#define RANDO_F_COINS 0x80u
#define RANDO_F_HINTS 0x100u
#define RANDO_F_BOSSES 0x200u     /* the level bosses shuffled between the levels */

typedef struct {
    u32 features;
    u8 startingKong;  /* 0..4 */
    u8 startingKongs; /* bit per kong owned on a new file */
    u8 keysAtStart;   /* bit per key (level 0..7) owned and turned in on a new file */
    u8 enemyFlags;    /* RANDO_ENEMY_* */
    u16 blockers[8];  /* B. Locker GB counts per lobby (gWorldGoldenBananaGoals) */
    u16 troff[8];     /* Troff 'n' Scoff CB counts per level (gWorldBananaDeliveryGoals) */
    u32 shuffled;     /* RANDO_SHUF_*: vanilla item types whose locations the seed moved items between */
    u8 slamPrices[3];    /* progressive moves' shop prices by the level held: slam 0..2 */
    u8 beltPrices[2];    /* belt 0..1 */
    u8 upgradePrices[3]; /* instrument upgrades 0..2 */
    u8 bossMaps[7];      /* the boss behind each level's portal, Japes .. Castle (gWorldBossMaps) */
    u8 bossKongs[7];     /* the kong each portal admits (gWorldRequiredKongs) */
    u16 pad2;
} RandoGame;

/* RandoGame.shuffled: what a file holds of a shuffled type comes from the seed's locations; of the others, from their
 * vanilla flags (the locations keep their own item) */
#define RANDO_SHUF_GB (1u << 0)
#define RANDO_SHUF_BLUEPRINT (1u << 1)
#define RANDO_SHUF_KEY (1u << 2)
#define RANDO_SHUF_CROWN (1u << 3)
#define RANDO_SHUF_MEDAL (1u << 4)
#define RANDO_SHUF_RAINBOW (1u << 5)
#define RANDO_SHUF_NINTENDO (1u << 6)
#define RANDO_SHUF_RAREWARE (1u << 7)

/* An item: base-hack's item packet {requirement_item, level, kong} (randomizer/Patching/ItemRando.py
 * getItemPatchingData). type is RANDO_ITEM_*. */
typedef struct {
    u8 type;
    u8 level; /* KEY: level 0..7; MOVE: RANDO_MOVE_*; JUNK: kind */
    u8 kong;  /* BLUEPRINT/KONG/kong-bound MOVE: 0..4; COMPANYCOIN: 0 Nintendo, 1 Rareware; flag MOVE: RANDO_FLAGMOVE_* */
    u8 pad;
} RandoItem;

enum {
    RANDO_ITEM_NONE = 0,
    RANDO_ITEM_KONG = 1,
    RANDO_ITEM_MOVE = 2,
    RANDO_ITEM_GB = 3,
    RANDO_ITEM_BLUEPRINT = 4,
    RANDO_ITEM_FAIRY = 5,
    RANDO_ITEM_KEY = 6,
    RANDO_ITEM_CROWN = 7,
    RANDO_ITEM_COMPANYCOIN = 8,
    RANDO_ITEM_MEDAL = 9,
    RANDO_ITEM_BEAN = 10,
    RANDO_ITEM_PEARL = 11,
    RANDO_ITEM_RAINBOW = 12,
    RANDO_ITEM_JUNK = 18,
};

enum {
    RANDO_MOVE_SPECIAL = 0, /* 0..2: kong's special move 1..3 */
    RANDO_MOVE_SLAM = 3,
    RANDO_MOVE_GUN = 4,
    RANDO_MOVE_HOMING = 5,
    RANDO_MOVE_SNIPER = 6,
    RANDO_MOVE_BELT = 7,
    RANDO_MOVE_INSTRUMENT = 8,
    RANDO_MOVE_UPGRADE = 9,
    RANDO_MOVE_FLAG = 10,
    RANDO_MOVE_CLIMBING = 11,
    RANDO_MOVE_CAMERA_SHOCKWAVE = 12,
    RANDO_MOVE_CANNONS = 13,
};

enum {
    RANDO_FLAGMOVE_DIVE = 0,
    RANDO_FLAGMOVE_ORANGES = 1,
    RANDO_FLAGMOVE_BARRELS = 2,
    RANDO_FLAGMOVE_VINES = 3,
    RANDO_FLAGMOVE_CAMERA = 4,
    RANDO_FLAGMOVE_SHOCKWAVE = 5,
};

/* RandoLocation.kind */
enum {
    RANDO_LOC_OBJECT = 0, /* a setup (model-2) object: map + objectId */
    RANDO_LOC_FLAG = 1,   /* a reward the game spawns or awards under `flag` (actors, medals, cutscenes) */
    RANDO_LOC_SHOP = 2,   /* a shop slot: objectId is its placement index, vendor * 40 + kong * 8 + level (vendor 0
                           * Cranky, 1 Funky, 2 Candy; level 7 Isles); a slot every kong shares has a record each */
};

/* A place that holds an item: checked once its vanilla flag is set (the game's own collection sets it), a shop slot
 * once bought (its bit in the save's seed area) */
typedef struct {
    s16 flag;     /* permanent flag of the location (the vanilla item's flag there); -1 for a shop slot */
    u8 kind;      /* RANDO_LOC_* */
    u8 oldType;   /* the randomizer's Types value of the vanilla item here */
    u8 map;       /* RANDO_LOC_OBJECT */
    u8 oldKong;   /* kong of the vanilla item (5: any) */
    u16 objectId; /* RANDO_LOC_OBJECT: the setup entry's map object id; RANDO_LOC_SHOP: placement index */
    RandoItem item;
    u16 location; /* the randomizer's Locations value (traces, debugging) */
    u16 price;    /* RANDO_LOC_SHOP: coins (progressive moves cost RandoGame's tier price instead) */
} RandoLocation;

/* What a file holds of the shuffled items: the new-file items plus the item at every checked location (derived, not
 * stored: port/src/rando.c portRandoInventory). Golden bananas are not here: they stay the game's per-kong, per-world
 * counters, which receiving one adds to. */
typedef struct {
    u8 blueprints[5]; /* per kong */
    u8 keys;          /* bit per key, level 0..7 */
    u8 crowns;
    u8 medals;
    u8 rainbowCoins;
    u8 companyCoins;  /* bit 0 Nintendo, bit 1 Rareware */
    u8 fairies;
    u8 pearls;
    u8 bean;
    u8 kongs;         /* bit per kong */
    u8 special[5];    /* per kong: bit per special move 1..3 */
    u8 slam;          /* progressive slam level */
    u8 belt;          /* ammo belt level */
    u8 upgrades;      /* instrument upgrades */
    u8 guns;          /* bit per kong */
    u8 instruments;   /* bit per kong */
    u8 homing;
    u8 sniper;
    u8 flagMoves;     /* bit per RANDO_FLAGMOVE_* */
    u8 climbing;
    u8 cannons;
    u16 goldenBananas; /* golden banana items received at locations (the counters hold the rest) */
    u16 junk;
} RandoInventory;

#endif

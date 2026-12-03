/* DK64-Randomizer seeds: the seed block (port/include/port/rando.h) and what the game asks of it.
 * The page compiles a .lanky into the block (web/src/game/rando/) and hands it over before callMain:
 * port_rando_buffer(size) returns where to write it, port_rando_commit(size, fingerprint) checks and parses it.
 * The headless runner reads a compiled block with --rando <file> (tools/rando.mjs compiles one).
 * The block lives in this file's .bss, part of every quicksave snapshot; the keep range below holds this session's
 * block across a quickload as well (quicksaves are tied to the seed by the page's build id anyway). */
#include "port_internal.h"
#include <emscripten.h>
#include <stdlib.h>
#include <string.h>

static u8 sBlob[RANDO_MAX_SIZE] __attribute__((aligned(8)));

/* parsed view of sBlob (pointers into it; rebuilt on commit, kept as they are by a quickload) */
typedef struct {
    u32 size;
    u32 fingerprint[4]; /* first 16 bytes of the block's SHA-256, big-endian words */
    const RandoGame *game;
    const RandoItem *start;
    u32 startCount;
    const RandoLocation *locs;
    u32 locCount;
    const RandoExit *exits;
    u32 exitCount;
    const RandoEnemy *enemies;
    u32 enemyCount;
    const RandoKasplat *kasplats;
    u32 kasplatCount;
    const u16 *hints; /* offset, length per hint, then the texts */
    u32 hintCount;
    const u8 *wipes; /* map, RANDO_WIPE_* */
    u32 wipeCount;
    const RandoPlacement *placements;
    u32 placementCount;
    const RandoBalloon *balloons;
    u32 balloonCount;
    u16 byFlag[RANDO_MAX_LOCATIONS];   /* location indices sorted by flag */
    u16 byObject[RANDO_MAX_LOCATIONS]; /* RANDO_LOC_OBJECT indices sorted by (map, objectId) */
    u32 objectCount;
} RandoState;

static RandoState sRando;

const RandoGame *gRandoGame; /* NULL: no seed (vanilla) */

static void fixObjectFlags(void);

void portRandoQsRanges(QsSink *out) {
    QS_KEEP(out, sBlob);
    QS_KEEP(out, sRando);
    QS_KEEP(out, gRandoGame);
}

static int flagOrder(const void *a, const void *b) {
    const RandoLocation *x = &sRando.locs[*(const u16 *)a], *y = &sRando.locs[*(const u16 *)b];
    return x->flag - y->flag;
}

static u32 objectKey(const RandoLocation *l) {
    return ((u32)l->map << 16) | l->objectId;
}

static int objectOrder(const void *a, const void *b) {
    u32 x = objectKey(&sRando.locs[*(const u16 *)a]), y = objectKey(&sRando.locs[*(const u16 *)b]);
    return x < y ? -1 : x > y;
}

/* 0 with a log line when the block is malformed */
static int parse(u32 size) {
    const RandoHeader *h = (const RandoHeader *)sBlob;
    u32 off = sizeof(RandoHeader), i;
    memset(&sRando, 0, sizeof sRando);
    gRandoGame = NULL;
    if (size < sizeof(RandoHeader) || h->magic != RANDO_MAGIC || h->size != size) {
        portLog("PORT: rando: not a seed block");
        return 0;
    }
    if (h->format != RANDO_FORMAT) {
        portLog("PORT: rando: seed block format %u, this build reads %u", h->format, RANDO_FORMAT);
        return 0;
    }
    for (i = 0; i < h->chunkCount; i++) {
        const RandoChunk *c = (const RandoChunk *)(sBlob + off);
        const u8 *data = sBlob + off + sizeof(RandoChunk);
        if (off + sizeof(RandoChunk) > size || off + sizeof(RandoChunk) + c->size > size) {
            portLog("PORT: rando: chunk %u overruns the block", i);
            return 0;
        }
        switch (c->tag) {
        case RANDO_CHUNK_GAME:
            if (c->size < sizeof(RandoGame)) {
                return 0;
            }
            sRando.game = (const RandoGame *)data;
            break;
        case RANDO_CHUNK_START:
            if (c->size != c->count * sizeof(RandoItem)) {
                return 0;
            }
            sRando.start = (const RandoItem *)data;
            sRando.startCount = c->count;
            break;
        case RANDO_CHUNK_EXITS:
            if (c->size != c->count * sizeof(RandoExit)) {
                return 0;
            }
            sRando.exits = (const RandoExit *)data;
            sRando.exitCount = c->count;
            break;
        case RANDO_CHUNK_ENEMIES:
            if (c->size != c->count * sizeof(RandoEnemy)) {
                return 0;
            }
            sRando.enemies = (const RandoEnemy *)data;
            sRando.enemyCount = c->count;
            break;
        case RANDO_CHUNK_KASPLATS:
            if (c->size != c->count * sizeof(RandoKasplat)) {
                return 0;
            }
            sRando.kasplats = (const RandoKasplat *)data;
            sRando.kasplatCount = c->count;
            break;
        case RANDO_CHUNK_HINTS: {
            u32 h;
            const u16 *t = (const u16 *)data;
            if (c->size < c->count * 4) {
                return 0;
            }
            for (h = 0; h < c->count; h++) {
                if (c->count * 4 + t[h * 2] + t[h * 2 + 1] > c->size) {
                    return 0;
                }
            }
            sRando.hints = t;
            sRando.hintCount = c->count;
            break;
        }
        case RANDO_CHUNK_WIPES:
            if (c->size != c->count * 2) {
                return 0;
            }
            sRando.wipes = data;
            sRando.wipeCount = c->count;
            break;
        case RANDO_CHUNK_PLACEMENTS:
            if (c->size != c->count * sizeof(RandoPlacement)) {
                return 0;
            }
            sRando.placements = (const RandoPlacement *)data;
            sRando.placementCount = c->count;
            break;
        case RANDO_CHUNK_BALLOONS:
            if (c->size != c->count * sizeof(RandoBalloon)) {
                return 0;
            }
            sRando.balloons = (const RandoBalloon *)data;
            sRando.balloonCount = c->count;
            {
                u32 b;
                for (b = 0; b < c->count; b++) {
                    if (sRando.balloons[b].points == 0 || sRando.balloons[b].points > RANDO_BALLOON_POINTS ||
                        sRando.balloons[b].kong > 4) {
                        return 0;
                    }
                }
            }
            break;
        case RANDO_CHUNK_LOCATIONS:
            if (c->size != c->count * sizeof(RandoLocation) || c->count > RANDO_MAX_LOCATIONS) {
                portLog("PORT: rando: bad location table");
                return 0;
            }
            sRando.locs = (const RandoLocation *)data;
            sRando.locCount = c->count;
            break;
        default:
            break; /* unknown chunks: a newer compiler's extras the format version would have flagged */
        }
        off += sizeof(RandoChunk) + ((c->size + 3) & ~3u);
    }
    if (sRando.game == NULL) {
        portLog("PORT: rando: no game chunk");
        return 0;
    }
    fixObjectFlags();
    for (i = 0; i < sRando.locCount; i++) {
        sRando.byFlag[i] = i;
        if (sRando.locs[i].kind == RANDO_LOC_OBJECT) {
            sRando.byObject[sRando.objectCount++] = i;
        }
    }
    qsort(sRando.byFlag, sRando.locCount, sizeof(u16), flagOrder);
    qsort(sRando.byObject, sRando.objectCount, sizeof(u16), objectOrder);
    sRando.size = size;
    return 1;
}

static void activate(void) {
    gRandoGame = sRando.game;
    portLog("PORT: rando: seed %d%d%d%d%d, %u locations, features 0x%x", ((const RandoHeader *)sBlob)->hash[0],
            ((const RandoHeader *)sBlob)->hash[1], ((const RandoHeader *)sBlob)->hash[2],
            ((const RandoHeader *)sBlob)->hash[3], ((const RandoHeader *)sBlob)->hash[4], sRando.locCount,
            gRandoGame->features);
}

/* web/src/game/rando/play.ts: where to write a block of `size` bytes; NULL if too large */
EMSCRIPTEN_KEEPALIVE u8 *port_rando_buffer(u32 size) {
    return size <= sizeof sBlob ? sBlob : NULL;
}

/* checks and adopts the block written to port_rando_buffer; fp0..fp3: the first 16 bytes of its SHA-256 (the save
 * binding). Before callMain only. 1 on success. */
EMSCRIPTEN_KEEPALIVE s32 port_rando_commit(u32 size, u32 fp0, u32 fp1, u32 fp2, u32 fp3) {
    if (size > sizeof sBlob || !parse(size)) {
        return 0;
    }
    sRando.fingerprint[0] = fp0;
    sRando.fingerprint[1] = fp1;
    sRando.fingerprint[2] = fp2;
    sRando.fingerprint[3] = fp3;
    activate();
    return 1;
}

#ifdef PORT_HEADLESS
EM_JS(int, port_node_read_rando, (u8 *dst, u32 cap, u32 *fp), {
    var fs = require('fs');
    var crypto = require('crypto');
    var data;
    try {
        data = new Uint8Array(fs.readFileSync(UTF8ToString(Module.portRandoPath)));
    } catch (e) {
        console.log('PORT: cannot read seed block: ' + e.message);
        return -1;
    }
    if (data.length > cap) {
        return -1;
    }
    HEAPU8.set(data, dst);
    var sha = crypto.createHash('sha256').update(data).digest();
    for (var i = 0; i < 4; i++) {
        HEAPU32[(fp >> 2) + i] = sha.readUInt32BE(i * 4);
    }
    return data.length;
});

/* --rando <file>: a compiled seed block */
int portRandoLoadFile(const char *path) {
    u32 fp[4];
    int n;
    EM_ASM({ Module.portRandoPath = $0; }, path);
    n = port_node_read_rando(sBlob, sizeof sBlob, fp);
    if (n < 0 || !parse((u32)n)) {
        return 0;
    }
    memcpy(sRando.fingerprint, fp, sizeof fp);
    activate();
    return 1;
}

static s32 sPokeFlag = -1;
static s32 sPokeSpawn;
static s32 sPokeCoins;
static s32 sPokeWarpMap = -1;
static s32 sPokeWarpExit;

/* --rando-poke: a seed location's reward for the game thread to give (src/global/450_main_loop.c) */
void portRandoPoke(s32 flag, s32 spawn) {
    sPokeFlag = flag;
    sPokeSpawn = spawn;
}

/* --rando-coins: coins for every kong (shop tests) */
void portRandoPokeCoins(s32 n) {
    sPokeCoins = n;
}

/* --rando-warp: a map transition (shop tests) */
void portRandoPokeWarp(s32 map, s32 exit) {
    sPokeWarpMap = map;
    sPokeWarpExit = exit;
}
#endif

s32 portRandoTakePokeWarp(s32 *exit) {
#ifdef PORT_HEADLESS
    s32 map = sPokeWarpMap;
    sPokeWarpMap = -1;
    *exit = sPokeWarpExit;
    return map;
#else
    *exit = 0;
    return -1;
#endif
}

s32 portRandoTakePokeCoins(void) {
#ifdef PORT_HEADLESS
    s32 n = sPokeCoins;
    sPokeCoins = 0;
    return n;
#else
    return 0;
#endif
}

s32 portRandoTakePoke(s32 *spawn) {
#ifdef PORT_HEADLESS
    s32 flag = sPokeFlag;
    sPokeFlag = -1;
    *spawn = sPokeSpawn;
    return flag;
#else
    *spawn = 0;
    return -1;
#endif
}

/* ---- queries (game code) ---- */

const RandoLocation *portRandoLocationByFlag(s32 flag) {
    s32 lo = 0, hi = (s32)sRando.locCount - 1;
    if (gRandoGame == NULL) {
        return NULL;
    }
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        const RandoLocation *l = &sRando.locs[sRando.byFlag[mid]];
        if (l->flag == flag) {
            return l;
        }
        if (l->flag < flag) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return NULL;
}

const RandoLocation *portRandoLocationByObject(s32 map, s32 objectId) {
    s32 lo = 0, hi = (s32)sRando.objectCount - 1;
    u32 key = ((u32)map << 16) | (u16)objectId;
    if (gRandoGame == NULL) {
        return NULL;
    }
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        const RandoLocation *l = &sRando.locs[sRando.byObject[mid]];
        u32 k = objectKey(l);
        if (k == key) {
            return l;
        }
        if (k < key) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return NULL;
}

/* a loading zone in `container` to (*map, *exit): where the seed's level order sends it; 1 when it changed them */
s32 portRandoExitRemap(s32 container, s32 *map, s32 *exit) {
    u32 i;
    if (gRandoGame == NULL) {
        return 0;
    }
    for (i = 0; i < sRando.exitCount; i++) {
        const RandoExit *e = &sRando.exits[i];
        if (e->container == container && e->fromMap == *map && e->fromExit == *exit) {
            PORT_TRACE(PORT_TRACE_MAP, "rando: zone in 0x%x to 0x%x/%d goes to 0x%x/%d", container, *map, *exit,
                       e->toMap, e->toExit);
            *map = e->toMap;
            *exit = e->toExit;
            return 1;
        }
    }
    return 0;
}

/* ---- the enemy rando ----
 * The randomizer's patcher writes each placed enemy into its spawner (randomizer/Patching/EnemyRando.py writeEnemy,
 * DK64-Randomizer 6.0.34); this does the same to the spawner record as the map's spawners are read (src/global/
 * 1295B0_spawn_nodes.c spawnNodeListInitFromMap). Offsets are the record's (SpawnNode); bytes 0xA-0xB stay in ROM byte
 * order. Where the patcher rolls (sizes, the walk speed) a hash of the seed and the spawner stands in. */
typedef struct {
    u8 known, aggro, minSpeed, maxSpeed, air, sizeCap, size;
} EnemyMeta;

/* randomizer/Lists/EnemyTypes.py EnemyMetaData: aggro, min/max speed, air, size cap, default size */
static const EnemyMeta kEnemyMeta[128] = {
    [0] = { 1, 1, 15, 150, 0, 0, 80 },     [3] = { 1, 6, 15, 150, 1, 0, 50 },     [4] = { 1, 1, 15, 100, 0, 0, 50 },
    [5] = { 1, 1, 15, 150, 1, 0, 70 },     [6] = { 1, 4, 15, 150, 0, 0, 50 },     [9] = { 1, 1, 15, 150, 0, 0, 50 },
    [10] = { 1, 1, 15, 100, 0, 0, 50 },    [16] = { 1, 4, 15, 150, 0, 0, 50 },    [27] = { 1, 1, 15, 150, 0, 0, 65 },
    [28] = { 1, 1, 15, 150, 1, 0, 70 },    [30] = { 1, 1, 15, 150, 0, 0, 65 },    [31] = { 1, 1, 15, 150, 0, 0, 65 },
    [32] = { 1, 6, 15, 150, 0, 0, 0 },     [33] = { 1, 1, 15, 150, 0, 0, 80 },    [34] = { 1, 1, 15, 100, 0, 0, 50 },
    [41] = { 1, 1, 15, 100, 0, 0, 50 },    [44] = { 1, 4, 15, 150, 0, 60, 45 },   [51] = { 1, 1, 15, 150, 0, 0, 50 },
    [56] = { 1, 1, 15, 150, 0, 0, 50 },    [58] = { 1, 1, 15, 150, 1, 50, 50 },   [59] = { 1, 1, 15, 150, 0, 0, 64 },
    [61] = { 1, 1, 15, 150, 0, 0, 0 },     [62] = { 1, 1, 15, 150, 0, 0, 0 },     [63] = { 1, 1, 15, 150, 0, 0, 0 },
    [64] = { 1, 1, 15, 150, 0, 0, 0 },     [65] = { 1, 1, 15, 150, 0, 0, 0 },     [70] = { 1, 1, 15, 150, 1, 0, 70 },
    [81] = { 1, 1, 15, 100, 0, 0, 50 },    [83] = { 1, 1, 15, 150, 1, 0, 50 },    [84] = { 1, 1, 15, 150, 0, 0, 60 },
    [85] = { 1, 1, 15, 150, 0, 100, 100 }, [86] = { 1, 1, 15, 150, 0, 110, 110 }, [87] = { 1, 1, 15, 150, 0, 0, 160 },
    [88] = { 1, 1, 15, 150, 0, 0, 70 },    [89] = { 1, 1, 15, 150, 0, 0, 80 },    [92] = { 1, 35, 100, 255, 0, 0, 50 },
    [95] = { 1, 1, 15, 150, 0, 0, 55 },    [99] = { 1, 1, 15, 150, 1, 0, 70 },    [100] = { 1, 4, 15, 150, 0, 0, 140 },
    [101] = { 1, 1, 15, 150, 0, 0, 50 },   [102] = { 1, 1, 15, 150, 0, 40, 50 },  [103] = { 1, 1, 15, 150, 0, 0, 50 },
    [110] = { 1, 1, 15, 150, 1, 0, 75 },
};

enum { /* Enemies values and maps (randomizer/Enums) writeEnemy special-cases */
    ENEMY_KLOBBER = 6, ENEMY_KABOOM = 16, ENEMY_KLAPTRAP_PURPLE = 30, ENEMY_KLAPTRAP_RED = 31, ENEMY_ROBO_KREMLING = 56,
    ENEMY_SHURI = 85, ENEMY_GIMPFISH = 86, ENEMY_SPIDER_SMALL = 95,
    MAP_JAPES_TINY_HIVE = 12, MAP_CAVES_TINY_IGLOO = 84, MAP_CAVES_DIDDY_LOWER_CABIN = 92, MAP_CAVES_DIDDY_UPPER_CABIN = 200,
};
static const u8 kNoSpeedMaps[] = { 78, 79, 131, 104, 136, 137 };                 /* banned_speed_maps */
static const u8 kNoSizeMaps[] = { 78, 79, 131, 104, 136, 137, 52, 92, 93, 211 }; /* banned_size_maps */
static const u8 kDifficultyMaps[] = { 53, 73, 155, 156, 159, 160, 161, 162, 158, 157 }; /* MAP_DIFFICULTY_ORDER */

static s32 inList(const u8 *list, u32 n, s32 map) {
    u32 i;
    for (i = 0; i < n; i++) {
        if (list[i] == map) {
            return 1;
        }
    }
    return 0;
}

/* lo..hi from the seed, the spawner and `salt` */
static s32 enemyRoll(s32 map, s32 spawner, s32 salt, s32 lo, s32 hi) {
    u32 h = sRando.fingerprint[0] ^ ((u32)map << 16) ^ ((u32)spawner << 8) ^ (u32)salt;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return hi <= lo ? lo : lo + (s32)(h % (u32)(hi - lo + 1));
}

/* the spawner record `n` (a SpawnNode's first 0x16 bytes) of `map` as the seed's enemy rando has it */
void portRandoEnemy(s32 map, u8 *n) {
    const RandoEnemy *e = NULL;
    const EnemyMeta *m;
    s32 lo = 0, hi = (s32)sRando.enemyCount - 1;
    s32 key = (map << 8) | n[0x13];
    u8 id;

    if (gRandoGame == NULL) {
        return;
    }
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        s32 k = (sRando.enemies[mid].map << 8) | sRando.enemies[mid].spawner;
        if (k == key) {
            e = &sRando.enemies[mid];
            break;
        }
        if (k < key) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    if (e == NULL) {
        return;
    }
    id = e->enemy;
    n[0] = id;
    m = id < 128 ? &kEnemyMeta[id] : NULL;
    if (m != NULL && m->known) {
        n[0x10] = m->aggro;
        if (id == ENEMY_ROBO_KREMLING) {
            n[0xB] = 0xC8;
        } else if (id == ENEMY_SPIDER_SMALL) {
            n[0x1] = 0;
            n[0xB] = 0;
            if (n[0x12] == 3) {
                n[0x12] = 0; /* no respawn animation where that is how they first appear */
            }
            n[0x14] = 0; /* nor respawning */
        } else if (id == ENEMY_KABOOM) {
            n[0xA] = 0; /* the time to its uh-oh: 140, a big-endian u16 */
            n[0xB] = 140;
        }
        if (m->size != 0 && !inList(kNoSizeMaps, sizeof kNoSizeMaps, map) && id != ENEMY_GIMPFISH && id != ENEMY_SHURI &&
            !inList(kDifficultyMaps, sizeof kDifficultyMaps, map) && (gRandoGame->enemyFlags & RANDO_ENEMY_SIZES)) {
            s32 scale = map == MAP_JAPES_TINY_HIVE ? (2 * m->size + m->size / 2 > 255 ? 255 : 2 * m->size + m->size / 2)
                                                   : m->size;
            s32 upper = map == MAP_CAVES_DIDDY_UPPER_CABIN ? scale : (scale + scale / 2 > 255 ? 255 : scale + scale / 2);
            n[0xF] = (u8)enemyRoll(map, n[0x13], 1, scale * 3 / 10, upper);
        }
        if (m->sizeCap > 0 && n[0xF] > m->sizeCap) {
            n[0xF] = m->sizeCap;
        }
        if ((id == ENEMY_KLAPTRAP_PURPLE || id == ENEMY_KLAPTRAP_RED) && map == MAP_CAVES_DIDDY_LOWER_CABIN) {
            n[0xF] = 75;
        }
        if ((gRandoGame->enemyFlags & RANDO_ENEMY_SPEEDS) && !inList(kNoSpeedMaps, sizeof kNoSpeedMaps, map) &&
            m->minSpeed > 0 && m->maxSpeed > 0) {
            s32 chase = e->speed >= m->minSpeed && e->speed <= m->maxSpeed ? e->speed
                                                                            : enemyRoll(map, n[0x13], 2, m->minSpeed, m->maxSpeed);
            n[0xD] = (u8)chase;
            n[0xC] = (u8)enemyRoll(map, n[0x13], 3, m->minSpeed, chase);
        }
        if (id == ENEMY_KLOBBER || id == ENEMY_KABOOM) {
            n[0xC] = n[0xC] * 6 / 10 > 1 ? n[0xC] * 6 / 10 : 1;
            n[0xD] = n[0xD] * 6 / 10 > 1 ? n[0xD] * 6 / 10 : 1;
        }
    }
    if (map == MAP_CAVES_TINY_IGLOO && n[0x13] == 2) {
        n[0x14] = 0; /* Tiny's 5-door igloo enemy: no respawning */
    }
}

/* ---- the kasplat rando ----
 * As the randomizer's patcher rewrites a map's spawners (randomizer/Patching/KasplatLocationRando.py): in the maps with
 * kasplats of the game's own, a kasplat at a seed spot takes the spot's kong and the others go; a kasplat at a new spot
 * gets a spawner of its own and a rectangular fence to patrol. The rewritten spawner data (native byte order, as
 * src/global/1295B0_spawn_nodes.c reads it) is a copy for spawnNodeListInitFromMap to read; the asset is untouched. */
#define KASPLAT_ENTRY 61 /* Enemies KasplatDK, + kong */
static const u8 kVanillaKasplatMaps[] = { 7, 33, 38, 24, 20, 26, 30, 48, 64, 72, 87, 151, 183, 164, 170, 193, 194, 175, 174 };

static s32 isKasplat(u8 entry) {
    return entry >= KASPLAT_ENTRY && entry < KASPLAT_ENTRY + 5;
}

/* the fence (zone) records' size from `p`, and their ids */
static u32 fenceSize(const s16 *p, u8 *usedIds) {
    const s16 *start = p;
    s16 points = *p++;
    s16 entries;
    p += points * 3;
    entries = *p++;
    p += entries * 5;
    if (usedIds != NULL && p[0] >= 0 && p[0] < 256) {
        usedIds[p[0]] = 1;
    }
    p += 2;
    return (u32)((const u8 *)p - (const u8 *)start);
}

void *portRandoSpawners(s32 map, void *data) {
    static u8 usedFences[256];
    static u8 usedSpawners[256];
    const RandoKasplat *add[32];
    u8 addFence[32];
    u32 adds = 0;
    u32 i;
    s32 j;
    s32 vanillaMap;
    const s16 *fenceSrc = NULL;
    const u8 *spawnerSrc = NULL;
    s16 fences = 0;
    s16 spawners = 0;
    u32 spawnerBytes = 0;
    s16 kept = 0;
    s32 next;
    u8 *out;
    u8 *o;
    s16 *spawnerCount;

    if (gRandoGame == NULL || sRando.kasplatCount == 0) {
        return NULL;
    }
    vanillaMap = inList(kVanillaKasplatMaps, sizeof kVanillaKasplatMaps, map);
    for (i = 0; i < sRando.kasplatCount && adds < 32; i++) {
        if (sRando.kasplats[i].map == map && !sRando.kasplats[i].vanilla) {
            add[adds++] = &sRando.kasplats[i];
        }
    }
    if (!vanillaMap && adds == 0) {
        return NULL;
    }
    /* the source: fences, then the spawners (0x16 bytes and a u16 per path point each) */
    memset(usedFences, 0, sizeof usedFences);
    memset(usedSpawners, 0, sizeof usedSpawners);
    if (data != NULL) {
        const s16 *p = data;
        fences = *p++;
        fenceSrc = p;
        for (j = 0; j < fences; j++) {
            p = (const s16 *)((const u8 *)p + fenceSize(p, usedFences));
        }
        spawners = *p++;
        spawnerSrc = (const u8 *)p;
        for (j = 0; j < spawners; j++) {
            usedSpawners[spawnerSrc[spawnerBytes + 0x13]] = 1;
            spawnerBytes += 0x16 + spawnerSrc[spawnerBytes + 0x11] * 2;
        }
    }
    out = malloc(((const u8 *)spawnerSrc - (const u8 *)fenceSrc) + spawnerBytes + 4 +
                 adds * (2 + 8 * 6 + 2 + 4 + 0x16));
    o = out;
    *(s16 *)o = fences + (s16)adds;
    o += 2;
    if (fences > 0) {
        u32 n = (u32)((spawnerSrc - 2) - (const u8 *)fenceSrc);
        memcpy(o, fenceSrc, n);
        o += n;
    }
    /* a fence per new kasplat: the bounds rectangle, its corners and the middles of its sides */
    next = 1;
    for (i = 0; i < adds; i++) {
        const RandoKasplat *k = add[i];
        const s16 corners[4][2] = { { k->xMin, k->zMin }, { k->xMax, k->zMin }, { k->xMax, k->zMax }, { k->xMin, k->zMax } };
        s16 *f = (s16 *)o;
        s32 c;
        while (next < 255 && usedFences[next]) {
            next++;
        }
        usedFences[next] = 1;
        addFence[i] = (u8)next;
        *f++ = 8;
        for (c = 0; c < 4; c++) {
            *f++ = corners[c][0];
            *f++ = 0;
            *f++ = corners[c][1];
            *f++ = (s16)((corners[c][0] + corners[(c + 1) % 4][0]) / 2);
            *f++ = 0;
            *f++ = (s16)((corners[c][1] + corners[(c + 1) % 4][1]) / 2);
        }
        *f++ = 0;    /* no entry points */
        *f++ = next; /* id */
        *f++ = 1;    /* floor query mode */
        o = (u8 *)f;
    }
    spawnerCount = (s16 *)o;
    o += 2;
    /* the spawners: a kasplat of the game's own stays where the seed has one (with its kong), or goes */
    for (j = 0, i = 0; j < spawners; j++) {
        const u8 *b = spawnerSrc + i;
        u32 n = 0x16 + b[0x11] * 2;
        s32 keep = 1;
        u8 entry = b[0];
        u32 k;
        if (vanillaMap && isKasplat(entry)) {
            keep = 0;
            for (k = 0; k < sRando.kasplatCount; k++) {
                const RandoKasplat *r = &sRando.kasplats[k];
                if (r->map == map && r->vanilla && r->x == *(const s16 *)(b + 4) && r->y == *(const s16 *)(b + 6) &&
                    r->z == *(const s16 *)(b + 8)) {
                    keep = 1;
                    entry = KASPLAT_ENTRY + r->kong;
                    break;
                }
            }
        }
        if (keep) {
            memcpy(o, b, n);
            o[0] = entry;
            o += n;
            kept++;
        }
        i += n;
    }
    /* a spawner per new kasplat, as the patcher writes it */
    next = 1;
    for (i = 0; i < adds; i++) {
        const RandoKasplat *k = add[i];
        while (next < 255 && usedSpawners[next]) {
            next++;
        }
        usedSpawners[next] = 1;
        memset(o, 0, 0x16);
        o[0x00] = KASPLAT_ENTRY + k->kong;
        o[0x01] = 0x7A;
        *(s16 *)(o + 0x04) = k->x;
        *(s16 *)(o + 0x06) = k->y;
        *(s16 *)(o + 0x08) = k->z;
        o[0x0C] = 0x23; /* idle speed */
        o[0x0D] = 0x3C; /* chase speed */
        o[0x0E] = addFence[i];
        o[0x0F] = k->scale;
        o[0x10] = 1;    /* initial control state */
        o[0x11] = 0;    /* no path */
        o[0x12] = 2;    /* initial spawn state */
        o[0x13] = (u8)next;
        o[0x14] = 0x1E; /* respawn timer */
        o += 0x16;
        kept++;
    }
    *spawnerCount = kept;
    PORT_TRACE(PORT_TRACE_MAP, "rando: map 0x%x spawners %d -> %d (%u kasplats added)", map, spawners, kept, adds);
    return out;
}

void portRandoSpawnersDone(void *rewritten) {
    free(rewritten);
}

/* the seed's Wrinkly text `index` (as src/global/9DD70 actorHintTextUpdate numbers them), NUL-terminated into out;
 * 0 when the seed has no hints */
s32 portRandoHint(s32 index, char *out, u32 size) {
    const u8 *text;
    u32 len;
    if (gRandoGame == NULL || index < 0 || (u32)index >= sRando.hintCount || size == 0) {
        return 0;
    }
    text = (const u8 *)(sRando.hints + sRando.hintCount * 2) + sRando.hints[index * 2];
    len = sRando.hints[index * 2 + 1];
    if (len >= size) {
        len = size - 1;
    }
    memcpy(out, text, len);
    out[len] = 0;
    return 1;
}

/* ---- the colored banana and coin rando ----
 * As the randomizer's patcher rewrites a map's setup (table 9) and paths (table 15) (randomizer/Patching/BananaPlacer.py
 * randomize_cbs, CoinPlacer.py randomize_coins): the colored bananas and balloons of the maps it wipes go, as do the
 * banana coins, and the seed's are appended, each with the lowest map object (actor, path) id still free. The rewrite
 * happens as the asset is loaded (port/src/endian/asset_swap.c), so every reader of the setup (the collectable counts,
 * the save's bit per object, the model slots, the grid) sees the same map; assetLoad allocates room for it
 * (portRandoAssetSize). */
static const u16 kCbSingles[5] = { 0xD, 0xA, 0x1E, 0x16, 0x1F };
static const u16 kCbBunches[5] = { 0x2B, 0x208, 0x205, 0x207, 0x206 };
static const u16 kCoins[5] = { 0x1D, 0x24, 0x23, 0x1C, 0x27 };
static const s16 kBalloonActors[5] = { 114, 91, 113, 112, 111 }; /* by kong; the setup stores type - 0x10 */
#define PATH_SLOTS 0x1A /* gPathTable's entries (src/global/127B00_path_playback.c) */

/* per map: the vanilla path ids (table 15) and those of them its balloons ride, as bits */
static const struct {
    u32 paths;
    u32 balloons;
} kMapPaths[216] = {
    [0] = { 0x1u, 0x1u },
    [1] = { 0x3u, 0x0u },
    [4] = { 0x1u, 0x1u },
    [5] = { 0x1u, 0x0u },
    [7] = { 0x3FFFFFu, 0x3F8F80u },
    [11] = { 0x1Fu, 0x0u },
    [12] = { 0x1u, 0x1u },
    [13] = { 0x1u, 0x1u },
    [14] = { 0x1u, 0x0u },
    [15] = { 0x1u, 0x0u },
    [16] = { 0x1Fu, 0x1Cu },
    [19] = { 0x1u, 0x0u },
    [20] = { 0xFu, 0xEu },
    [21] = { 0x1u, 0x1u },
    [23] = { 0x1u, 0x1u },
    [24] = { 0x3u, 0x3u },
    [26] = { 0x3FFFFFu, 0xFFFC0u },
    [27] = { 0x1u, 0x0u },
    [30] = { 0xFFFFFu, 0xFFDE0u },
    [31] = { 0x1u, 0x0u },
    [33] = { 0x1u, 0x0u },
    [34] = { 0x3Fu, 0x0u },
    [36] = { 0x1u, 0x1u },
    [38] = { 0x7Fu, 0x7Cu },
    [39] = { 0x1u, 0x0u },
    [45] = { 0x1u, 0x0u },
    [48] = { 0x7FFu, 0x1F0u },
    [49] = { 0x1u, 0x1u },
    [51] = { 0x1u, 0x0u },
    [52] = { 0x1u, 0x0u },
    [57] = { 0x1u, 0x1u },
    [58] = { 0x1u, 0x0u },
    [60] = { 0x1u, 0x0u },
    [61] = { 0x7u, 0x4u },
    [63] = { 0x1u, 0x0u },
    [64] = { 0x3u, 0x3u },
    [71] = { 0x7u, 0x2u },
    [72] = { 0x7FFFu, 0x717Cu },
    [76] = { 0x1u, 0x0u },
    [80] = { 0x3FFu, 0x0u },
    [82] = { 0x1u, 0x0u },
    [84] = { 0x3u, 0x2u },
    [85] = { 0x1u, 0x1u },
    [86] = { 0x1u, 0x1u },
    [87] = { 0x1u, 0x1u },
    [88] = { 0x1u, 0x1u },
    [89] = { 0x1u, 0x0u },
    [91] = { 0x1u, 0x0u },
    [92] = { 0x1u, 0x0u },
    [93] = { 0x3u, 0x2u },
    [94] = { 0x1u, 0x0u },
    [95] = { 0x3u, 0x2u },
    [98] = { 0x1u, 0x1u },
    [100] = { 0x3u, 0x2u },
    [105] = { 0x1u, 0x1u },
    [108] = { 0x1u, 0x1u },
    [111] = { 0x3u, 0x0u },
    [112] = { 0x7u, 0x6u },
    [113] = { 0x3u, 0x3u },
    [153] = { 0x7u, 0x0u },
    [163] = { 0x3Fu, 0x3Du },
    [164] = { 0x3u, 0x3u },
    [166] = { 0x3u, 0x2u },
    [183] = { 0x3u, 0x3u },
    [185] = { 0x1u, 0x0u },
    [198] = { 0x3FFFFu, 0x0u },
    [200] = { 0x1u, 0x0u },
    [202] = { 0x1Fu, 0x0u },
    [203] = { 0x1u, 0x0u },
    [207] = { 0x1u, 0x0u },
    [211] = { 0x1u, 0x0u },
};

static s32 isCb(u16 type) {
    s32 k;
    for (k = 0; k < 5; k++) {
        if (type == kCbSingles[k] || type == kCbBunches[k]) {
            return 1;
        }
    }
    return 0;
}

static s32 isCoin(u16 type) {
    s32 k;
    for (k = 0; k < 5; k++) {
        if (type == kCoins[k]) {
            return 1;
        }
    }
    return 0;
}

static s32 isBalloon(s16 storedType) {
    s32 k;
    for (k = 0; k < 5; k++) {
        if (storedType + 0x10 == kBalloonActors[k]) {
            return 1;
        }
    }
    return 0;
}

static u8 mapWipes(s32 map) {
    s32 lo = 0, hi = (s32)sRando.wipeCount - 1;
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        if (sRando.wipes[mid * 2] == map) {
            return sRando.wipes[mid * 2 + 1];
        }
        if (sRando.wipes[mid * 2] < map) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return 0;
}

/* the path id each of the map's new balloons rides, in the seed's order (0xFFFF: none free; it floats in place), the
 * same for the setup and the path table */
static u32 balloonPaths(s32 map, u16 *out, u32 max) {
    u32 used = map < 216 ? kMapPaths[map].paths : 0;
    u32 n = 0;
    u32 i;
    s32 next = 0;
    if (map < 216 && (mapWipes(map) & RANDO_WIPE_CBS)) {
        used &= ~kMapPaths[map].balloons;
    }
    for (i = 0; i < sRando.balloonCount && n < max; i++) {
        if (sRando.balloons[i].map != map) {
            continue;
        }
        while (next < PATH_SLOTS && (used >> next) & 1) {
            next++;
        }
        if (next < PATH_SLOTS) {
            used |= 1u << next;
            out[n++] = (u16)next;
        } else {
            out[n++] = 0xFFFF;
        }
    }
    return n;
}

static u32 mapPlacements(s32 map, u32 *first) {
    u32 i, n = 0;
    *first = 0;
    for (i = 0; i < sRando.placementCount; i++) {
        if (sRando.placements[i].map == map) {
            if (n == 0) {
                *first = i;
            }
            n++;
        }
    }
    return n;
}

static u32 mapBalloons(s32 map) {
    u32 i, n = 0;
    for (i = 0; i < sRando.balloonCount; i++) {
        n += sRando.balloons[i].map == map;
    }
    return n;
}

/* src/global/6AD90_collision.c assetLoad: room for the rewrite of a table 9 / 15 entry */
s32 portRandoAssetSize(s32 table, s32 index, s32 size) {
    u32 first, i;
    if (gRandoGame == NULL || index < 0 || index >= 216) {
        return size;
    }
    if (table == 9) {
        return size + (s32)(mapPlacements(index, &first) * 0x30 + mapBalloons(index) * 0x38);
    }
    if (table == 15) {
        for (i = 0; i < sRando.balloonCount; i++) {
            if (sRando.balloons[i].map == index) {
                size += 6 + sRando.balloons[i].points * 10;
            }
        }
    }
    return size;
}

static void rewriteSetup(s32 map, u8 *buf, u32 cap) {
    u8 *scratch;
    u8 wipe = mapWipes(map);
    u32 first, adds = mapPlacements(map, &first);
    u32 balloons = mapBalloons(map);
    u16 paths[64];
    u8 usedIds[0x800];
    u8 usedActors[0x800];
    s32 m2Count, csCount, actCount, i, pass;
    u8 *m2, *cs, *act, *o, *countAt;
    u32 n, kept;

    if (!wipe && adds == 0 && balloons == 0) {
        return;
    }
    m2Count = *(s32 *)buf;
    m2 = buf + 4;
    cs = m2 + m2Count * 0x30;
    csCount = *(s32 *)cs;
    act = cs + 4 + csCount * 0x24;
    actCount = *(s32 *)act;
    if ((u32)((act + 4 + actCount * 0x38) - buf) + adds * 0x30 + balloons * 0x38 > cap) {
        portAbort("PORT: rando: the setup of map %d has no room for its colored bananas and coins", map);
    }
    scratch = malloc((u32)(m2Count + adds) * 0x30 + (u32)csCount * 0x24 + (u32)(actCount + balloons) * 0x38 + 12);
    /* model-2 objects: the colored bananas' pass (wiping them, appending the seed's), then the coins' */
    o = scratch + 4;
    memcpy(o, m2, m2Count * 0x30);
    kept = m2Count;
    for (pass = 0; pass < 2; pass++) {
        u8 *r = scratch + 4;
        u8 *w = r;
        u32 k;
        u8 kind;
        memset(usedIds, 0, sizeof usedIds);
        for (k = 0; k < kept; k++, r += 0x30) {
            u16 type = *(u16 *)(r + 0x28);
            if ((pass == 0 && (wipe & RANDO_WIPE_CBS) && isCb(type)) ||
                (pass == 1 && (wipe & RANDO_WIPE_COINS) && isCoin(type))) {
                continue;
            }
            usedIds[*(u16 *)(r + 0x2A) & 0x7FF] = 1;
            if (w != r) {
                memmove(w, r, 0x30);
            }
            w += 0x30;
        }
        kept = (u32)(w - (scratch + 4)) / 0x30;
        {
            s32 next = 0;
            for (k = 0; k < adds; k++) {
                const RandoPlacement *p = &sRando.placements[first + k];
                u16 type;
                if ((pass == 0) != (p->kind != RANDO_PLACE_COIN)) {
                    continue;
                }
                kind = p->kind;
                type = kind == RANDO_PLACE_COIN ? kCoins[p->kong] : kind == RANDO_PLACE_BUNCH ? kCbBunches[p->kong]
                                                                                              : kCbSingles[p->kong];
                while (next < 0x7FF && usedIds[next]) {
                    next++;
                }
                usedIds[next] = 1;
                memset(w, 0, 0x30);
                ((f32 *)w)[0] = p->x;
                ((f32 *)w)[1] = p->y;
                ((f32 *)w)[2] = p->z;
                ((f32 *)w)[3] = p->scale;
                ((u32 *)w)[4] = 2;
                ((u32 *)w)[5] = 0x01C7FFFF;
                ((u32 *)w)[9] = 0x40400000; /* 3.0f */
                *(u16 *)(w + 0x28) = type;
                *(u16 *)(w + 0x2A) = (u16)next;
                w[0x2D] = 2; /* pad bytes 00 02, light 0, flags 1, as the patcher writes them */
                w[0x2F] = 1;
                w += 0x30;
                kept++;
            }
        }
    }
    *(s32 *)scratch = (s32)kept;
    o = scratch + 4 + kept * 0x30;
    /* the csVars records as they are */
    memcpy(o, cs, 4 + csCount * 0x24);
    o += 4 + csCount * 0x24;
    /* actors: the wiped maps' balloons go; the seed's are appended on their paths */
    countAt = o;
    o += 4;
    memset(usedActors, 0, sizeof usedActors);
    n = 0;
    for (i = 0; i < actCount; i++) {
        u8 *a = act + 4 + i * 0x38;
        if ((wipe & RANDO_WIPE_CBS) && isBalloon(*(s16 *)(a + 0x32))) {
            continue;
        }
        usedActors[*(u16 *)(a + 0x34) & 0x7FF] = 1;
        memcpy(o, a, 0x38);
        o += 0x38;
        n++;
    }
    if (balloons > 0) {
        u32 b = 0, k;
        s32 next = 0;
        balloonPaths(map, paths, 64);
        for (k = 0; k < sRando.balloonCount; k++) {
            const RandoBalloon *bl = &sRando.balloons[k];
            if (bl->map != map) {
                continue;
            }
            while (next < 0x7FF && usedActors[next]) {
                next++;
            }
            usedActors[next] = 1;
            memset(o, 0, 0x38);
            ((f32 *)o)[0] = bl->spawnX;
            ((f32 *)o)[1] = bl->spawnY;
            ((f32 *)o)[2] = bl->spawnZ;
            ((f32 *)o)[3] = 1.0f;
            ((u32 *)o)[4] = paths[b];
            ((u32 *)o)[5] = bl->speed;
            *(s16 *)(o + 0x32) = (s16)(kBalloonActors[bl->kong] - 0x10);
            *(s16 *)(o + 0x34) = (s16)next;
            o[0x36] = 0x6E;
            o[0x37] = 0x08;
            o += 0x38;
            n++;
            b++;
        }
    }
    *(s32 *)countAt = (s32)n;
    memcpy(buf, scratch, (u32)(o - scratch));
    free(scratch);
}

static void rewritePaths(s32 map, u8 *buf, u32 cap) {
    u8 *scratch;
    u16 paths[64];
    u32 balloons = mapBalloons(map);
    s16 count, kept = 0;
    u8 *r, *o;
    u32 b = 0, k;
    s32 i;
    u32 wipe = (map < 216 && (mapWipes(map) & RANDO_WIPE_CBS)) ? kMapPaths[map].balloons : 0;

    if (wipe == 0 && balloons == 0) {
        return;
    }
    count = *(s16 *)buf;
    r = buf + 2;
    scratch = malloc(cap);
    o = scratch + 2;
    for (i = 0; i < count; i++) {
        s16 id = ((s16 *)r)[0];
        u32 n = 6 + ((u16 *)r)[1] * 10;
        if (id < 0 || id >= 32 || !((wipe >> id) & 1)) {
            memcpy(o, r, n);
            o += n;
            kept++;
        }
        r += n;
    }
    balloonPaths(map, paths, 64);
    for (k = 0; k < sRando.balloonCount; k++) {
        const RandoBalloon *bl = &sRando.balloons[k];
        u32 p;
        if (bl->map != map) {
            continue;
        }
        if (paths[b++] == 0xFFFF) {
            continue;
        }
        ((s16 *)o)[0] = (s16)paths[b - 1];
        ((s16 *)o)[1] = bl->points;
        ((s16 *)o)[2] = 0;
        o += 6;
        for (p = 0; p < bl->points; p++) { /* s16 20, x, y, z, then u8 speed 1, 0 (the patcher's 20, x, y, z, 0x100) */
            ((s16 *)o)[0] = 20;
            ((s16 *)o)[1] = bl->path[p][0];
            ((s16 *)o)[2] = bl->path[p][1];
            ((s16 *)o)[3] = bl->path[p][2];
            o[8] = 1;
            o[9] = 0;
            o += 10;
        }
        kept++;
    }
    *(s16 *)scratch = kept;
    if ((u32)(o - scratch) > cap) {
        portAbort("PORT: rando: the paths of map %d have no room for its balloons", map);
    }
    memcpy(buf, scratch, (u32)(o - scratch));
    free(scratch);
}

/* port/src/endian/asset_swap.c portAssetSwap: an asset as the seed has it, after its byte-order fixup */
void portRandoAssetRewrite(s32 table, s32 index, void *buf, u32 size) {
    if (gRandoGame == NULL || buf == NULL || index < 0 || index >= 216 || (sRando.wipeCount == 0 && sRando.placementCount == 0)) {
        return;
    }
    if (table == 9) {
        rewriteSetup(index, buf, size);
    } else if (table == 15) {
        rewritePaths(index, buf, size);
    }
}

const RandoLocation *portRandoLocations(u32 *count) {
    *count = gRandoGame ? sRando.locCount : 0;
    return sRando.locs;
}

const RandoItem *portRandoStartItems(u32 *count) {
    *count = gRandoGame ? sRando.startCount : 0;
    return sRando.start;
}

const u32 *portRandoFingerprint(void) {
    return sRando.fingerprint;
}

const u8 *portRandoHash(void) {
    return ((const RandoHeader *)sBlob)->hash;
}

/* ---- the save's seed binding and the counters the EEPROM has no room for ----
 * A seed's save keeps them in the last RANDO_TAIL_SIZE bytes of the EEPROM image, past the game's own data (which ends
 * at the "7.2" signature, ~1780 bytes in; eepromSaveRecords zeroes the rest, except this tail while a seed runs):
 *   +0   "WKRS", u8 version 1, 3 bytes 0, then the first 16 bytes of the seed block's SHA-256
 *   +24  per file slot 0..2, RANDO_TAIL_SLOT bytes:
 *          +0  bit per shop slot bought (placement index 0..127)
 *          +16 bits 3.. of each golden banana count (KongInventory.goldenBananas, 3 bits in EEPROM field 3): a nibble
 *              per (kong, world), kong * 8 + world, low nibble first
 * The bytes sit in sEepromSlotBuffer like the flags do, so they are saved, reverted and quicksaved with them. */
#define RANDO_TAIL_SLOTS 3
#define RANDO_TAIL_SLOT 40
#define RANDO_TAIL_HEADER 24
#define RANDO_TAIL_SIZE (RANDO_TAIL_HEADER + RANDO_TAIL_SLOTS * RANDO_TAIL_SLOT)
#define RANDO_TAIL_START (0x800 - RANDO_TAIL_SIZE)

static const u8 kTailMagic[4] = { 'W', 'K', 'R', 'S' };

u32 portRandoEepromTailStart(void) {
    return gRandoGame ? RANDO_TAIL_START : 0x800;
}

static void tailHeader(u8 out[RANDO_TAIL_HEADER]) {
    s32 i;
    memset(out, 0, RANDO_TAIL_HEADER);
    memcpy(out, kTailMagic, 4);
    out[4] = 1;
    for (i = 0; i < 16; i++) {
        out[8 + i] = (u8)(sRando.fingerprint[i / 4] >> (24 - 8 * (i % 4)));
    }
}

/* after the EEPROM is read and validated: marks the image as this seed's (web/src/game/rando/play.ts checks the mark
 * before the game starts, so a different one here is a bug; refusing keeps it from being overwritten). usedEnd: the
 * first byte past the game's own data. 1 when it marked the image (the caller saves it at once). */
static u8 *sEeprom; /* the EEPROM image the seed area is in (sEepromSlotBuffer) */

s32 portRandoEepromBind(u8 *eeprom, u32 usedEnd) {
    u8 want[RANDO_TAIL_HEADER];
    if (gRandoGame == NULL) {
        return 0;
    }
    sEeprom = eeprom;
    if (usedEnd > RANDO_TAIL_START) {
        portAbort("PORT: rando: the EEPROM data (%u bytes) overlaps the seed's save area at %u", usedEnd,
                  RANDO_TAIL_START);
    }
    tailHeader(want);
    if (memcmp(eeprom + RANDO_TAIL_START, kTailMagic, 4) == 0) {
        if (memcmp(eeprom + RANDO_TAIL_START, want, RANDO_TAIL_HEADER) != 0) {
            portAbort("PORT: rando: this save belongs to another seed");
        }
        return 0;
    }
    memset(eeprom + RANDO_TAIL_START, 0, RANDO_TAIL_SIZE);
    memcpy(eeprom + RANDO_TAIL_START, want, RANDO_TAIL_HEADER);
    return 1;
}

static u8 *tailSlot(u8 *eeprom, s32 slot) {
    return (gRandoGame != NULL && slot >= 0 && slot < RANDO_TAIL_SLOTS)
               ? eeprom + RANDO_TAIL_START + RANDO_TAIL_HEADER + slot * RANDO_TAIL_SLOT
               : NULL;
}

/* eepromClearSlotData: a new or erased file starts with nothing bought */
void portRandoEepromClearSlot(u8 *eeprom, s32 slot) {
    u8 *s = tailSlot(eeprom, slot);
    if (s != NULL) {
        memset(s, 0, RANDO_TAIL_SLOT);
    }
}

/* golden banana count bits 3..6 of (kong, world 0..7) */
u32 portRandoGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world) {
    u8 *s = tailSlot(eeprom, slot);
    s32 n = kong * 8 + world;
    if (s == NULL || kong < 0 || kong > 4 || world < 0 || world > 7) {
        return 0;
    }
    return (s[16 + n / 2] >> ((n & 1) * 4)) & 0xF;
}

void portRandoSetGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world, u32 high) {
    u8 *s = tailSlot(eeprom, slot);
    s32 n = kong * 8 + world;
    if (s == NULL || kong < 0 || kong > 4 || world < 0 || world > 7) {
        return;
    }
    s[16 + n / 2] = (u8)((s[16 + n / 2] & ~(0xF << ((n & 1) * 4))) | ((high & 0xF) << ((n & 1) * 4)));
}

/* ---- the file's shuffled items, derived from the checked locations ---- */

u8 flagGet(s16 flag, u8 bank); /* src/global/135D30_flags.c; bank 0: the current file's permanent flags */

static RandoInventory sInv;
static s32 sInvValid;

/* a location flag changed, or another file's flags were loaded */
void portRandoInventoryDirty(void) {
    sInvValid = 0;
}

/* src/global/135D30_flags.c flagSet, bank 0, after the write: a location is checked when its flag goes 0 -> 1, and
 * that is when its item is given (exactly once, however the game set the flag: a pickup, a medal, a cutscene) */
void portRandoFlagSet(s32 flag, s32 was, s32 now) {
    const RandoLocation *l;
    if (was == now) {
        return;
    }
    sInvValid = 0; /* also the vanilla flags of the types the seed doesn't shuffle */
    if (now && (l = portRandoLocationByFlag(flag)) != NULL) {
        PORT_TRACE(PORT_TRACE_MAP, "rando: location %d (flag 0x%x) gives item %d/%d/%d", l->location, flag, l->item.type,
                   l->item.level, l->item.kong);
        gridRandoGive(0, &l->item);
    }
}

/* ---- what the game shows for an item ---- */

static const s16 kBlueprintModels[5] = { 0xDE, 0xE0, 0xE1, 0xDD, 0xDF };
static const s16 kBlueprintActors[5] = { 0x4E, 0x4B, 0x4D, 0x4F, 0x4C };

/* the model-2 (setup object) type that shows `it`, -1 when none does. Moves and kongs have no model of their own in the
 * game: they show as a golden banana (the page names what was received). */
s32 portRandoItemModel(const RandoItem *it) {
    switch (it->type) {
    case RANDO_ITEM_GB:
    case RANDO_ITEM_MOVE:
    case RANDO_ITEM_KONG:
        return 0x74;
    case RANDO_ITEM_BLUEPRINT:
        return kBlueprintModels[it->kong < 5 ? it->kong : 0];
    case RANDO_ITEM_KEY:
        return 0x13C;
    case RANDO_ITEM_CROWN:
        return 0x18D;
    case RANDO_ITEM_MEDAL:
        return 0x90;
    case RANDO_ITEM_RAINBOW:
        return 0xB7;
    case RANDO_ITEM_COMPANYCOIN:
        return it->kong ? 0x28F : 0x48;
    case RANDO_ITEM_JUNK:
        return 0x57;
    default:
        return -1;
    }
}

/* the pickup actor that shows `it` where the game spawns a reward actor; 0 when there is none (medals and company
 * coins have no actor: those rewards are given where the actor would appear) */
s32 portRandoItemActor(const RandoItem *it) {
    switch (it->type) {
    case RANDO_ITEM_GB:
    case RANDO_ITEM_MOVE:
    case RANDO_ITEM_KONG:
        return 0x2D;
    case RANDO_ITEM_BLUEPRINT:
        return kBlueprintActors[it->kong < 5 ? it->kong : 0];
    case RANDO_ITEM_KEY:
        return 0x48;
    case RANDO_ITEM_CROWN:
        return 0x56;
    case RANDO_ITEM_RAINBOW:
        return 0x8C;
    case RANDO_ITEM_JUNK:
        return 0x2F;
    default:
        return 0;
    }
}

/* a model's size at setup scale 1 relative to the others (base-hack lib_items.c item_scales) */
static f32 modelScale(s32 type) {
    switch (type) {
    case 0x13C:
        return 0.17f;
    case 0x90:
        return 0.22f;
    case 0xDD:
    case 0xDE:
    case 0xDF:
    case 0xE0:
    case 0xE1:
        return 2.0f;
    case 0x48:
    case 0x28F:
        return 0.4f;
    default:
        return 0.25f;
    }
}

/* src/global/36880_model_slot.c modelSlotsLoadMap: a setup object that is a seed location shows the location's item.
 * Company coin objects keep their model (their own scripts give them; the flag hook then gives the item). */
void portRandoObjectModel(s32 map, s32 objectId, s16 *modelType, f32 *scale) {
    const RandoLocation *l = portRandoLocationByObject(map, objectId);
    s32 type;
    if (l == NULL || *modelType == 0x48 || *modelType == 0x28F || (type = portRandoItemModel(&l->item)) < 0) {
        return;
    }
    *scale = *scale * modelScale(type) / modelScale(*modelType);
    *modelType = (s16)type;
}

s32 portRandoShuffled(u32 bit) {
    return gRandoGame != NULL && (gRandoGame->shuffled & bit) != 0;
}

/* the item type at the location of `flag`, -1 when it is no location */
s32 portRandoLocationItemType(s32 flag) {
    const RandoLocation *l = portRandoLocationByFlag(flag);
    return l != NULL ? l->item.type : -1;
}

/* LOC_OBJECT records name the object's flag as the randomizer has it; the game's own table (gMapObjectFlags) is the one
 * its pickups set, and the two disagree for two Helm medals: the game's wins. Before the indices are built. */
static void fixObjectFlags(void) {
    u32 i;
    for (i = 0; i < sRando.locCount; i++) {
        RandoLocation *l = (RandoLocation *)&sRando.locs[i];
        s32 f;
        if (l->kind == RANDO_LOC_OBJECT && (f = flagMapObjectLookup(l->map, l->objectId)) >= 0) {
            l->flag = (s16)f;
        }
    }
}

static void addItem(RandoInventory *inv, const RandoItem *it) {
    u32 k = it->kong < 5 ? it->kong : 0;
    switch (it->type) {
    case RANDO_ITEM_KONG:
        inv->kongs |= 1 << k;
        break;
    case RANDO_ITEM_GB:
        inv->goldenBananas++;
        break;
    case RANDO_ITEM_BLUEPRINT:
        inv->blueprints[k]++;
        break;
    case RANDO_ITEM_FAIRY:
        inv->fairies++;
        break;
    case RANDO_ITEM_KEY:
        inv->keys |= 1 << (it->level & 7);
        break;
    case RANDO_ITEM_CROWN:
        inv->crowns++;
        break;
    case RANDO_ITEM_COMPANYCOIN:
        inv->companyCoins |= it->kong ? 2 : 1;
        break;
    case RANDO_ITEM_MEDAL:
        inv->medals++;
        break;
    case RANDO_ITEM_BEAN:
        inv->bean = 1;
        break;
    case RANDO_ITEM_PEARL:
        inv->pearls++;
        break;
    case RANDO_ITEM_RAINBOW:
        inv->rainbowCoins++;
        break;
    case RANDO_ITEM_JUNK:
        inv->junk++;
        break;
    case RANDO_ITEM_MOVE:
        switch (it->level) {
        case RANDO_MOVE_SPECIAL:
        case RANDO_MOVE_SPECIAL + 1:
        case RANDO_MOVE_SPECIAL + 2:
            inv->special[k] |= 1 << (it->level - RANDO_MOVE_SPECIAL);
            break;
        case RANDO_MOVE_SLAM:
            inv->slam++;
            break;
        case RANDO_MOVE_GUN:
            inv->guns |= 1 << k;
            break;
        case RANDO_MOVE_HOMING:
            inv->homing = 1;
            break;
        case RANDO_MOVE_SNIPER:
            inv->sniper = 1;
            break;
        case RANDO_MOVE_BELT:
            inv->belt++;
            break;
        case RANDO_MOVE_INSTRUMENT:
            inv->instruments |= 1 << k;
            break;
        case RANDO_MOVE_UPGRADE:
            inv->upgrades++;
            break;
        case RANDO_MOVE_FLAG:
            inv->flagMoves |= 1 << (it->kong & 7);
            break;
        case RANDO_MOVE_CLIMBING:
            inv->climbing = 1;
            break;
        case RANDO_MOVE_CAMERA_SHOCKWAVE:
            inv->flagMoves |= (1 << RANDO_FLAGMOVE_CAMERA) | (1 << RANDO_FLAGMOVE_SHOCKWAVE);
            break;
        case RANDO_MOVE_CANNONS:
            inv->cannons = 1;
            break;
        }
        break;
    }
}

extern s16 gWorldClearedFlags[8]; /* src/global/3C10_map_transition.c: the key flags */

static s32 countFlags(s32 first, s32 n) {
    s32 c = 0;
    for (; n > 0; n--, first++) {
        c += flagGet(first, 0);
    }
    return c;
}

/* a type the seed doesn't shuffle: its locations hold their own item, so the vanilla flags say what the file has */
static void vanillaHoldings(RandoInventory *inv) {
    u32 shuf = gRandoGame->shuffled;
    s32 k, w;
    if (!(shuf & RANDO_SHUF_BLUEPRINT)) {
        for (k = 0; k < 5; k++) {
            for (w = 0; w < 8; w++) {
                inv->blueprints[k] += flagGet(0x1D5 + w * 5 + k, 0);
            }
        }
    }
    if (!(shuf & RANDO_SHUF_KEY)) {
        for (k = 0; k < 8; k++) {
            if (flagGet(gWorldClearedFlags[k], 0)) {
                inv->keys |= 1 << k;
            }
        }
    }
    if (!(shuf & RANDO_SHUF_CROWN)) {
        inv->crowns += countFlags(0x261, 10);
    }
    if (!(shuf & RANDO_SHUF_MEDAL)) {
        inv->medals += countFlags(0x225, 40);
    }
    if (!(shuf & RANDO_SHUF_RAINBOW)) {
        inv->rainbowCoins += countFlags(0x2A6, 16);
    }
    if (!(shuf & RANDO_SHUF_NINTENDO) && flagGet(0x84, 0)) {
        inv->companyCoins |= 1;
    }
    if (!(shuf & RANDO_SHUF_RAREWARE) && flagGet(0x17B, 0)) {
        inv->companyCoins |= 2;
    }
}
/* ---- shop slots (RANDO_LOC_SHOP): bought when the slot's bit in the current file's seed area is set ---- */

extern u8 gEepromCurrentSlot; /* src/global/104F0_eeprom.c */

static s32 shopBought(u32 placement) {
    const u8 *s = sEeprom != NULL ? tailSlot(sEeprom, gEepromCurrentSlot) : NULL;
    return s != NULL && placement < 128 && (s[placement / 8] >> (placement % 8)) & 1;
}

/* the seed's shop slot at `placement` that holds something and is not bought yet; NULL when none */
const RandoLocation *portRandoShopOffer(s32 placement) {
    u32 i;
    if (gRandoGame == NULL) {
        return NULL;
    }
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *l = &sRando.locs[i];
        if (l->kind == RANDO_LOC_SHOP && l->objectId == placement) {
            return (l->item.type != RANDO_ITEM_NONE && !shopBought(placement)) ? l : NULL;
        }
    }
    return NULL;
}

/* what the slot costs now: a progressive move the tier price of the level the file holds */
s32 portRandoShopPrice(const RandoLocation *l) {
    const RandoInventory *inv = portRandoInventory();
    if (l->item.type == RANDO_ITEM_MOVE) {
        switch (l->item.level) {
        case RANDO_MOVE_SLAM:
            return gRandoGame->slamPrices[inv->slam > 2 ? 2 : inv->slam];
        case RANDO_MOVE_BELT:
            return gRandoGame->beltPrices[inv->belt > 1 ? 1 : inv->belt];
        case RANDO_MOVE_UPGRADE:
            return gRandoGame->upgradePrices[inv->upgrades > 2 ? 2 : inv->upgrades];
        }
    }
    return l->price;
}

/* marks the slot bought (every kong's, when they share it) and gives its item */
void portRandoShopBuy(const RandoLocation *l) {
    u8 *s = sEeprom != NULL ? tailSlot(sEeprom, gEepromCurrentSlot) : NULL;
    u32 i;
    if (s == NULL) {
        return;
    }
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *o = &sRando.locs[i];
        if (o->kind == RANDO_LOC_SHOP && o->location == l->location && o->objectId < 128) {
            s[o->objectId / 8] |= 1 << (o->objectId % 8);
        }
    }
    sInvValid = 0;
    PORT_TRACE(PORT_TRACE_MAP, "rando: shop slot %d (location %d) gives item %d/%d/%d", l->objectId, l->location,
               l->item.type, l->item.level, l->item.kong);
    gridRandoGive(0, &l->item);
}

/* 1 when the location's item has been received */
s32 portRandoLocationChecked(const RandoLocation *l) {
    if (l->kind == RANDO_LOC_SHOP) {
        return shopBought(l->objectId);
    }
    return flagGet(l->flag, 0) != 0;
}

/* calls `fn` once per checked location (a location with records in several maps, or a shop slot every kong shares,
 * counts once) */
#define RANDO_MAX_LOCATION_ID 4096
static void forEachChecked(void (*fn)(const RandoLocation *, void *), void *arg) {
    static u8 seen[RANDO_MAX_LOCATION_ID / 8];
    u32 i;
    memset(seen, 0, sizeof seen);
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *l = &sRando.locs[i];
        u32 id = l->location % RANDO_MAX_LOCATION_ID;
        if (!((seen[id / 8] >> (id % 8)) & 1) && portRandoLocationChecked(l)) {
            seen[id / 8] |= 1 << (id % 8);
            fn(l, arg);
        }
    }
}

static void addChecked(const RandoLocation *l, void *inv) {
    addItem(inv, &l->item);
}

const RandoInventory *portRandoInventory(void) {
    u32 i;
    if (sInvValid) {
        return &sInv;
    }
    memset(&sInv, 0, sizeof sInv);
    if (gRandoGame != NULL) {
        for (i = 0; i < sRando.startCount; i++) {
            addItem(&sInv, &sRando.start[i]);
        }
        sInv.kongs |= gRandoGame->startingKongs;
        sInv.keys |= gRandoGame->keysAtStart;
        vanillaHoldings(&sInv);
        forEachChecked(addChecked, &sInv);
    }
    sInvValid = 1;
    return &sInv;
}

/* ---- an item's name (the shops' widget, the page's "received" notice) ---- */

static const char *const kKongNames[5] = { "Donkey Kong", "Diddy Kong", "Lanky Kong", "Tiny Kong", "Chunky Kong" };
static const char *const kSpecialNames[5][3] = {
    { "Baboon Blast", "Strong Kong", "Gorilla Grab" },
    { "Chimpy Charge", "Rocketbarrel Boost", "Simian Spring" },
    { "Orangstand", "Baboon Balloon", "Orangstand Sprint" },
    { "Mini Monkey", "Pony Tail Twirl", "Monkeyport" },
    { "Hunky Chunky", "Primate Punch", "Gorilla Gone" },
};
static const char *const kGunNames[5] = { "Coconut Shooter", "Peanut Popguns", "Grape Shooter", "Feather Bow",
                                          "Pineapple Launcher" };
static const char *const kInstrumentNames[5] = { "Bongo Blast", "Guitar Gazump", "Trombone Tremor", "Saxophone Slam",
                                                 "Triangle Trample" };
static const char *const kFlagMoveNames[6] = { "Diving", "Orange Throwing", "Barrel Throwing", "Vine Swinging",
                                               "Fairy Camera", "Shockwave" };
static const char *const kLevelNames[8] = { "Jungle Japes", "Angry Aztec", "Frantic Factory", "Gloomy Galleon",
                                            "Fungi Forest", "Crystal Caves", "Creepy Castle", "Hideout Helm" };

void portRandoItemName(const RandoItem *it, char *out, u32 size) {
    u32 k = it->kong < 5 ? it->kong : 0;
    switch (it->type) {
    case RANDO_ITEM_KONG:
        snprintf(out, size, "%s", kKongNames[k]);
        return;
    case RANDO_ITEM_GB:
        snprintf(out, size, "Golden Banana");
        return;
    case RANDO_ITEM_BLUEPRINT:
        snprintf(out, size, "%s's Blueprint", kKongNames[k]);
        return;
    case RANDO_ITEM_FAIRY:
        snprintf(out, size, "Banana Fairy");
        return;
    case RANDO_ITEM_KEY:
        snprintf(out, size, "Key %d (%s)", (it->level & 7) + 1, kLevelNames[it->level & 7]);
        return;
    case RANDO_ITEM_CROWN:
        snprintf(out, size, "Battle Crown");
        return;
    case RANDO_ITEM_COMPANYCOIN:
        snprintf(out, size, it->kong ? "Rareware Coin" : "Nintendo Coin");
        return;
    case RANDO_ITEM_MEDAL:
        snprintf(out, size, "Banana Medal");
        return;
    case RANDO_ITEM_BEAN:
        snprintf(out, size, "Bean");
        return;
    case RANDO_ITEM_PEARL:
        snprintf(out, size, "Pearl");
        return;
    case RANDO_ITEM_RAINBOW:
        snprintf(out, size, "Rainbow Coin");
        return;
    case RANDO_ITEM_JUNK:
        snprintf(out, size, "Junk Item");
        return;
    case RANDO_ITEM_MOVE:
        switch (it->level) {
        case RANDO_MOVE_SPECIAL:
        case RANDO_MOVE_SPECIAL + 1:
        case RANDO_MOVE_SPECIAL + 2:
            snprintf(out, size, "%s", kSpecialNames[k][it->level - RANDO_MOVE_SPECIAL]);
            return;
        case RANDO_MOVE_SLAM:
            snprintf(out, size, "Progressive Slam");
            return;
        case RANDO_MOVE_GUN:
            snprintf(out, size, "%s", kGunNames[k]);
            return;
        case RANDO_MOVE_HOMING:
            snprintf(out, size, "Homing Ammo");
            return;
        case RANDO_MOVE_SNIPER:
            snprintf(out, size, "Sniper Scope");
            return;
        case RANDO_MOVE_BELT:
            snprintf(out, size, "Ammo Belt");
            return;
        case RANDO_MOVE_INSTRUMENT:
            snprintf(out, size, "%s", kInstrumentNames[k]);
            return;
        case RANDO_MOVE_UPGRADE:
            snprintf(out, size, "Instrument Upgrade");
            return;
        case RANDO_MOVE_FLAG:
            snprintf(out, size, "%s", kFlagMoveNames[it->kong < 6 ? it->kong : 0]);
            return;
        case RANDO_MOVE_CLIMBING:
            snprintf(out, size, "Climbing");
            return;
        case RANDO_MOVE_CAMERA_SHOCKWAVE:
            snprintf(out, size, "Fairy Camera and Shockwave");
            return;
        case RANDO_MOVE_CANNONS:
            snprintf(out, size, "Barrel Cannons");
            return;
        }
        break;
    }
    snprintf(out, size, "Nothing");
}

/* the page's notice of a received item (web/src/game/boot.ts Module.onRandoItem) */
EM_JS(void, port_rando_received, (const char *name), {
    if (Module.onRandoItem) {
        Module.onRandoItem(UTF8ToString(name));
    }
});

void portRandoAnnounce(const RandoItem *it) {
    char name[64];
    portRandoItemName(it, name, sizeof name);
    PORT_TRACE(PORT_TRACE_MAP, "rando: received %s", name);
    port_rando_received(name);
}

typedef struct {
    char *o;
    char *end;
    s32 first;
} JsonList;

static void appendChecked(const RandoLocation *l, void *arg) {
    JsonList *j = arg;
    if (j->end - j->o > 16) {
        j->o += snprintf(j->o, j->end - j->o, "%s%d", j->first ? "" : ",", l->location);
        j->first = 0;
    }
}

/* JSON for headless --rando-dump and the debug API: the derived inventory and the checked locations */
EMSCRIPTEN_KEEPALIVE const char *port_rando_state(void) {
    static char buf[65536];
    char *o = buf, *end = buf + sizeof buf;
    const RandoInventory *v;
    if (gRandoGame == NULL) {
        return "{\"active\":false}";
    }
    portRandoInventoryDirty();
    v = portRandoInventory();
    o += snprintf(o, end - o,
                  "{\"active\":true,\"blueprints\":[%d,%d,%d,%d,%d],\"keys\":%d,\"crowns\":%d,\"medals\":%d,"
                  "\"rainbowCoins\":%d,\"companyCoins\":%d,\"kongs\":%d,\"special\":[%d,%d,%d,%d,%d],\"slam\":%d,"
                  "\"belt\":%d,\"upgrades\":%d,\"guns\":%d,\"instruments\":%d,\"homing\":%d,\"sniper\":%d,"
                  "\"flagMoves\":%d,\"gbItems\":%d,\"junk\":%d,\"checked\":[",
                  v->blueprints[0], v->blueprints[1], v->blueprints[2], v->blueprints[3], v->blueprints[4], v->keys,
                  v->crowns, v->medals, v->rainbowCoins, v->companyCoins, v->kongs, v->special[0], v->special[1],
                  v->special[2], v->special[3], v->special[4], v->slam, v->belt, v->upgrades, v->guns,
                  v->instruments, v->homing, v->sniper, v->flagMoves, v->goldenBananas, v->junk);
    {
        JsonList checked;
        checked.o = o;
        checked.end = end;
        checked.first = 1;
        forEachChecked(appendChecked, &checked);
        o = checked.o;
    }
    {
        u8 f[31];
        s32 j;
        mapRandoMoveFields(f);
        o += snprintf(o, end - o, "],\"moveFields\":[");
        for (j = 0; j < 31; j++) {
            o += snprintf(o, end - o, "%s%d", j ? "," : "", f[j]);
        }
    }
    o += snprintf(o, end - o, "],\"spawners\":[");
    {
        static s32 sp[256 * 5];
        s32 n = spawnNodeRandoList(sp, 256), j;
        for (j = 0; j < n && end - o > 64; j++) {
            o += snprintf(o, end - o, "%s[%d,%d,%d,%d,%d]", j ? "," : "", sp[j * 5], sp[j * 5 + 1], sp[j * 5 + 2],
                          sp[j * 5 + 3], sp[j * 5 + 4]);
        }
    }
    {
        s32 lc[8];
        mapRandoLevelCounts(lc);
        o += snprintf(o, end - o, "],\"levelCounts\":[%d,%d,%d,%d,%d,%d,%d,%d", lc[0], lc[1], lc[2], lc[3], lc[4], lc[5],
                      lc[6], lc[7]);
    }
    {
        extern s32 gCurrentMap; /* src/global/450_main_loop.c */
        s32 sc[4];
        mapRandoSetupCounts(gCurrentMap, sc);
        o += snprintf(o, end - o, "],\"setupCounts\":[%d,%d,%d,%d", sc[0], sc[1], sc[2], sc[3]);
    }
    o += snprintf(o, end - o, "],\"collectables\":[");
    {
        static s32 cl[512 * 4];
        s32 n = mapRandoCollectables(cl, 512), j;
        for (j = 0; j < n && end - o > 64; j++) {
            o += snprintf(o, end - o, "%s[%d,%d,%d,%d]", j ? "," : "", cl[j * 4], cl[j * 4 + 1], cl[j * 4 + 2],
                          cl[j * 4 + 3]);
        }
    }
    o += snprintf(o, end - o, "],\"objects\":[");
    {
        static s32 objs[64 * 5];
        s32 n = mapRandoObjects(objs, 64), j;
        for (j = 0; j < n && end - o > 64; j++) {
            o += snprintf(o, end - o, "%s[%d,%d,%d,%d,%d]", j ? "," : "", objs[j * 5], objs[j * 5 + 1],
                          objs[j * 5 + 2], objs[j * 5 + 3], objs[j * 5 + 4]);
        }
    }
    snprintf(o, end - o, "]}");
    return buf;
}

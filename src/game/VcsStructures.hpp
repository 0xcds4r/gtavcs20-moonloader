#pragma once

#include <cstddef>
#include <cstdint>

// Partial reverse-engineered VCS 20th Anniversary (PC x64) runtime layouts.
// Fields that were not identified are kept as explicit char padding so that
// offsets stay stable and documented.
namespace moonloader::vcs {

struct CEntity {
    char pad_000[0x38];   // unknown / base entity data
    float positionX;      // 0x38
    float positionY;      // 0x3C
    float positionZ;      // 0x40
    char pad_044[0x0C];   // unknown tail to 0x50
};

struct CPed {
    CEntity base;         // 0x00
    char pad_050[0x41C];  // unknown CPed fields 0x50..0x46B
    float health;         // 0x46C
    char pad_470[0x68];   // unknown fields 0x470..0x4D7
    CEntity* vehicle;     // 0x4D8
    uint8_t inVehicle;    // 0x4E0
    char pad_4E1[0x48F];  // unknown tail to pool stride 0x970
};

// Player ped is a CPed in the observed subset; extra player-only fields are
// not reversed yet and remain part of the trailing padding.
struct CPlayerPed : CPed {
};

struct CVehicle {
    CEntity base;         // 0x00
    char pad_050[0x268];  // unknown CVehicle fields 0x50..0x2B7
    float health;         // 0x2B8
    char pad_2BC[0x4AC];  // unknown tail to pool stride 0x768
};

struct CObject {
    CEntity base;         // 0x00
    char pad_050[0x1E8];  // unknown tail to pool stride 0x238
};

// Pool manager: global slot points to an instance of this structure.
struct CPool {
    void* data;           // 0x00 base of the entity array
    uint8_t* flags;       // 0x08 one byte per slot (bit0 active, low7 type)
    uint32_t size;        // 0x10 number of slots
    uint32_t used;        // 0x14 likely allocated/used counter
    char pad_018[0x18];   // remaining manager fields not reversed
};

// Global pool pointer slots (game base + 0x19B9348).
struct CPools {
    char pad_000[0x10];   // unknown global slots before ped pool
    CPool* pedPool;       // 0x10 (RVA 0x19B9358)
    CPool* vehiclePool;   // 0x18 (RVA 0x19B9360)
    char pad_020[0x10];   // unknown global slots before object pool
    CPool* objectPool;    // 0x30 (RVA 0x19B9378)
    char pad_038[0x08];   // unknown tail
};

static_assert(sizeof(CEntity) == 0x50, "CEntity layout");
static_assert(offsetof(CEntity, positionX) == 0x38, "CEntity::positionX");
static_assert(offsetof(CEntity, positionY) == 0x3C, "CEntity::positionY");
static_assert(offsetof(CEntity, positionZ) == 0x40, "CEntity::positionZ");

static_assert(sizeof(CPed) == 0x970, "CPed pool stride");
static_assert(offsetof(CPed, base.positionX) == 0x38, "CPed position offset");
static_assert(offsetof(CPed, health) == 0x46C, "CPed::health");
static_assert(offsetof(CPed, vehicle) == 0x4D8, "CPed::vehicle");
static_assert(offsetof(CPed, inVehicle) == 0x4E0, "CPed::inVehicle");
static_assert(sizeof(CPlayerPed) == sizeof(CPed), "CPlayerPed layout");

static_assert(sizeof(CVehicle) == 0x768, "CVehicle pool stride");
static_assert(offsetof(CVehicle, base.positionX) == 0x38, "CVehicle position offset");
static_assert(offsetof(CVehicle, health) == 0x2B8, "CVehicle::health");

static_assert(sizeof(CObject) == 0x238, "CObject pool stride");
static_assert(offsetof(CObject, base.positionX) == 0x38, "CObject position offset");

static_assert(offsetof(CPool, data) == 0x00, "CPool::data");
static_assert(offsetof(CPool, flags) == 0x08, "CPool::flags");
static_assert(offsetof(CPool, size) == 0x10, "CPool::size");
static_assert(offsetof(CPool, used) == 0x14, "CPool::used");

static_assert(offsetof(CPools, pedPool) == 0x10, "CPools::pedPool");
static_assert(offsetof(CPools, vehiclePool) == 0x18, "CPools::vehiclePool");
static_assert(offsetof(CPools, objectPool) == 0x30, "CPools::objectPool");

} // namespace moonloader::vcs

#pragma once

#include <cstddef>
#include <cstdint>

// Partial reverse-engineered VCS 20th Anniversary (PC x64) runtime layouts.
// Fields that were not identified are kept as explicit char padding so that
// offsets stay stable and documented.
namespace moonloader::vcs {

struct CEntity {
    char pad_000[0x08];          // unknown base fields
    float orientationCos;        // 0x08 rotation basis cos (verified via heading change)
    float orientationSin;        // 0x0C rotation basis sin
    char pad_010[0x08];          // unknown
    float orientationNegSin;     // 0x18 rotation basis -sin
    float orientationCos2;       // 0x1C rotation basis cos
    char pad_020[0x18];          // unknown tail before position (includes altitude)
    float positionX;             // 0x38
    float positionY;             // 0x3C
    float positionZ;             // 0x40
    char pad_044[0x28];          // unknown
    uint16_t model;              // 0x6C model id (verified on vehicle/object)
    char pad_06E[0x02];          // unknown tail to 0x70
};

struct CPed {
    CEntity base;                // 0x00
    char pad_070[0x3FC];         // unknown CPed fields 0x70..0x46B
    float health;                // 0x46C
    float armour;                // 0x470
    char pad_474[0x18];          // unknown fields 0x474..0x48B
    float heading;               // 0x48C heading in radians (setHeading writes 2.155 for 123.5 deg)
    float headingAux;            // 0x490 same heading value, role not identified
    char pad_494[0x44];          // unknown fields 0x494..0x4D7
    CEntity* vehicle;            // 0x4D8
    uint8_t inVehicle;           // 0x4E0
    char pad_4E1[0x2EF];         // unknown tail 0x4E1..0x7CF
    float maxHealth;             // 0x7D0
    char pad_7D4[0x19C];         // unknown tail to pool stride 0x970
};

// Player ped is a CPed in the observed subset; extra player-only fields are
// not reversed yet and remain part of the trailing padding.
struct CPlayerPed : CPed {
};

struct CVehicle {
    CEntity base;                // 0x00
    char pad_070[0x1A0];         // unknown CVehicle fields 0x70..0x20F
    uint8_t primaryColour;       // 0x210 palette id (matches getCarColours)
    uint8_t secondaryColour;     // 0x211 palette id
    char pad_212[0xA6];          // unknown fields 0x212..0x2B7
    float health;                // 0x2B8
    float maxHealth;             // 0x2BC
    char pad_2C0[0x4A8];         // unknown tail to pool stride 0x768
};

struct CObject {
    CEntity base;                // 0x00
    char pad_070[0x198];         // unknown CObject fields 0x70..0x207
    int32_t health;              // 0x208
    char pad_20C[0x2C];          // unknown tail to pool stride 0x238
};

// Pool manager: global slot points to an instance of this structure.
struct CPool {
    void* data;           // 0x00 base of the entity array
    uint8_t* flags;       // 0x08 one byte per slot (bit0 active, low7 type)
    uint32_t size;        // 0x10 number of slots
    uint32_t used;        // 0x14 allocated/used counter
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

static_assert(sizeof(CEntity) == 0x70, "CEntity layout");
static_assert(offsetof(CEntity, orientationCos) == 0x08, "CEntity::orientationCos");
static_assert(offsetof(CEntity, orientationSin) == 0x0C, "CEntity::orientationSin");
static_assert(offsetof(CEntity, orientationNegSin) == 0x18, "CEntity::orientationNegSin");
static_assert(offsetof(CEntity, orientationCos2) == 0x1C, "CEntity::orientationCos2");
static_assert(offsetof(CEntity, positionX) == 0x38, "CEntity::positionX");
static_assert(offsetof(CEntity, positionY) == 0x3C, "CEntity::positionY");
static_assert(offsetof(CEntity, positionZ) == 0x40, "CEntity::positionZ");
static_assert(offsetof(CEntity, model) == 0x6C, "CEntity::model");

static_assert(sizeof(CPed) == 0x970, "CPed pool stride");
static_assert(offsetof(CPed, base.positionX) == 0x38, "CPed position offset");
static_assert(offsetof(CPed, health) == 0x46C, "CPed::health");
static_assert(offsetof(CPed, armour) == 0x470, "CPed::armour");
static_assert(offsetof(CPed, heading) == 0x48C, "CPed::heading");
static_assert(offsetof(CPed, headingAux) == 0x490, "CPed::headingAux");
static_assert(offsetof(CPed, vehicle) == 0x4D8, "CPed::vehicle");
static_assert(offsetof(CPed, inVehicle) == 0x4E0, "CPed::inVehicle");
static_assert(offsetof(CPed, maxHealth) == 0x7D0, "CPed::maxHealth");
static_assert(sizeof(CPlayerPed) == sizeof(CPed), "CPlayerPed layout");

static_assert(sizeof(CVehicle) == 0x768, "CVehicle pool stride");
static_assert(offsetof(CVehicle, base.positionX) == 0x38, "CVehicle position offset");
static_assert(offsetof(CVehicle, primaryColour) == 0x210, "CVehicle::primaryColour");
static_assert(offsetof(CVehicle, secondaryColour) == 0x211, "CVehicle::secondaryColour");
static_assert(offsetof(CVehicle, health) == 0x2B8, "CVehicle::health");
static_assert(offsetof(CVehicle, maxHealth) == 0x2BC, "CVehicle::maxHealth");

static_assert(sizeof(CObject) == 0x238, "CObject pool stride");
static_assert(offsetof(CObject, base.positionX) == 0x38, "CObject position offset");
static_assert(offsetof(CObject, base.model) == 0x6C, "CObject model offset");
static_assert(offsetof(CObject, health) == 0x208, "CObject::health");

static_assert(offsetof(CPool, data) == 0x00, "CPool::data");
static_assert(offsetof(CPool, flags) == 0x08, "CPool::flags");
static_assert(offsetof(CPool, size) == 0x10, "CPool::size");
static_assert(offsetof(CPool, used) == 0x14, "CPool::used");

static_assert(offsetof(CPools, pedPool) == 0x10, "CPools::pedPool");
static_assert(offsetof(CPools, vehiclePool) == 0x18, "CPools::vehiclePool");
static_assert(offsetof(CPools, objectPool) == 0x30, "CPools::objectPool");

} // namespace moonloader::vcs

#pragma once

#include <cstdint>
#include <cstddef>

// Central place for everything that depends on the game binary layout:
// byte signatures, instruction offsets, structure offsets and vtable slots.
// When a game update changes the executable, update only this file.

namespace moonloader::common {

inline constexpr const char* PluginVersion = "1.7.3";

struct EngineSignatures {
    // GameMemory: resolves the native player ped getter.
    static constexpr const char* PlayerResolveNear =
        "40 55 57 48 81 EC F8 00 00 00 48 8D 6C 24 30 "
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0";

    // GameMemory: get_char_coordinates handler used to locate the ped pool manager.
    static constexpr const char* CharCoordinatesHandler =
        "E8 ?? ?? ?? ?? 48 8B 8D 70 17 00 00 48 8B 95 68 17 00 00 8B 14 11 48 8B C8 "
        "E8 ?? ?? ?? ?? 48 89 85 F8 05 00 00 E8 ?? ?? ?? ?? 48 8D 8D 38 06 00 00 "
        "E8 ?? ?? ?? ?? 48 8B 85 F8 05 00 00 0F B6 80 E0 04 00 00 85 C0 74 ?? "
        "48 8B 85 F8 05 00 00 48 8B 80 D8 04 00 00";

    static constexpr const char* CallRel32Check = "E8 ?? ?? ?? ??";
    static constexpr const char* CallRel32Byte = "\xE8";
    static constexpr const char* MovRaxRipCheck = "\x48\x8B\x05";
};

// Signatures for game globals (via RIP-relative references) and functions.
// Each RIP pattern starts at the referencing instruction; dispOffset is the
// offset of its disp32 and nextOffset is the distance to the next instruction.
struct GameSignatures {
    static constexpr const char* GameState = "83 3D ?? ?? ?? ?? 09 75 0F BA 01 00 00 00";
    static constexpr uint8_t GameStateDisp = 2;
    static constexpr uint8_t GameStateNext = 7;

    static constexpr const char* FrontEndManager =
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 00 74 05";
    static constexpr uint8_t FrontEndManagerDisp = 3;
    static constexpr uint8_t FrontEndManagerNext = 7;

    static constexpr const char* MenuActive =
        "0F B6 05 ?? ?? ?? ?? 85 C0 75 14 0F B6 05 ?? ?? ?? ?? 85 C0 75 09 C6 85 74 17 00 00 01";
    static constexpr uint8_t MenuActiveDisp = 3;
    static constexpr uint8_t MenuActiveNext = 7;

    static constexpr const char* WantToRestart =
        "0F B6 05 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 8B 85 10 01 00 00 C6 80 FB 08 00 00 00";
    static constexpr uint8_t WantToRestartDisp = 3;
    static constexpr uint8_t WantToRestartNext = 7;

    static constexpr const char* WantToLoad =
        "0F B6 05 ?? ?? ?? ?? 85 C0 75 48 0F B6 05 ?? ?? ?? ?? 85 C0 75 3D 48 8D 0D";
    static constexpr uint8_t WantToLoadDisp = 3;
    static constexpr uint8_t WantToLoadNext = 7;

    static constexpr const char* GameNotLoaded =
        "0F B6 05 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 0F BE 85";
    static constexpr uint8_t GameNotLoadedDisp = 3;
    static constexpr uint8_t GameNotLoadedNext = 7;

    static constexpr const char* NoMovies =
        "0F B6 05 ?? ?? ?? ?? 85 C0 74 0C C7 85 74 04 00 00 05 00 00 00 EB 0A";
    static constexpr uint8_t NoMoviesDisp = 3;
    static constexpr uint8_t NoMoviesNext = 7;

    static constexpr const char* MovieSkipFlag = "C7 05 ?? ?? ?? ?? 01 00 00 00 33 C9 E8";
    static constexpr uint8_t MovieSkipFlagDisp = 2;
    static constexpr uint8_t MovieSkipFlagNext = 10;

    static constexpr const char* SaveResultFlag = "C7 05 ?? ?? ?? ?? 00 00 00 00 48 8D 15";
    static constexpr uint8_t SaveResultFlagDisp = 2;
    static constexpr uint8_t SaveResultFlagNext = 10;

    static constexpr const char* PedPoolSlot =
        "48 8B 05 ?? ?? ?? ?? 48 89 85 08 01 00 00 48 83 BD 08 01 00 00 00";
    static constexpr uint8_t PoolSlotDisp = 3;
    static constexpr uint8_t PoolSlotNext = 7;

    static constexpr const char* VehiclePoolSlot =
        "48 8B 05 ?? ?? ?? ?? 48 89 85 28 01 00 00 48 83 BD 28 01 00 00 00";

    static constexpr const char* ObjectPoolSlot =
        "48 8B 05 ?? ?? ?? ?? 48 89 85 88 01 00 00 48 83 BD 88 01 00 00 00";

    static constexpr const char* CheckSlot =
        "89 4C 24 08 55 57 48 81 EC E8 00 00 00 48 8D 6C 24 20 48 8D 0D ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? 00 00 00 00 48 8D 15 ?? ?? ?? ??";

    static constexpr const char* DoSettings =
        "48 89 4C 24 08 55 56 57 48 81 EC 50 01 00 00 48 8D 6C 24 20 48 8B 05 ?? ?? ?? ?? "
        "48 33 C5 48 89 85 28 01 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 85 50 01 00 00";

    static constexpr const char* FrontendIdle =
        "40 55 57 48 81 EC F8 00 00 00 48 8D 6C 24 20 48 8D 0D ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ??";

    static constexpr const char* GenericLoad =
        "40 55 57 48 81 EC D8 01 00 00 48 8D 6C 24 20";

    static constexpr const char* SaveSlot =
        "89 54 24 10 48 89 4C 24 08 55 57 48 81 EC 08 01 00 00 48 8D 6C 24 20 "
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 8D 08 01 00 00 E8 ?? ?? ?? ?? "
        "C7 05 ?? ?? ?? ?? 00 00 00 00";

    static constexpr const char* GenericSave =
        "89 4C 24 08 55 57 48 81 EC F8 03 00 00 48 8D 6C 24 30 48 8D 7C 24 30 "
        "B9 92 00 00 00 B8 CC CC CC CC F3 AB 8B 8C 24 18 04 00 00";

    static constexpr const char* GameIdle =
        "48 89 4C 24 08 55 57 48 81 EC 38 01 00 00 48 8D 6C 24 40";

    // Alternative reference patterns used if the primary site changes.
    static constexpr const char* GameStateAlt =
        "83 3D ?? ?? ?? ?? 05 76 ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ??";
    static constexpr const char* FrontEndManagerAlt =
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C9 E8 ?? ?? ?? ?? E8 ?? ?? ?? ??";
    static constexpr const char* MenuActiveAlt =
        "0F B6 05 ?? ?? ?? ?? 85 C0 75 ?? 0F B6 05 ?? ?? ?? ?? 85 C0 75 ?? C6 85 74 17 00 00 01";
    static constexpr const char* WantToRestartAlt =
        "0F B6 05 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 8B 85 10 01 00 00";
    static constexpr const char* WantToLoadAlt =
        "0F B6 05 ?? ?? ?? ?? 85 C0 75 ?? 0F B6 05 ?? ?? ?? ?? 85 C0 75 ?? 48 8D 0D ?? ?? ?? ??";
    static constexpr const char* GameNotLoadedAlt =
        "0F B6 05 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 0F BE 85 E8 00 00 00";
    static constexpr const char* NoMoviesAlt =
        "0F B6 05 ?? ?? ?? ?? 85 C0 74 ?? C7 85 74 04 00 00 05 00 00 00";
    static constexpr const char* MovieSkipFlagAlt =
        "C7 05 ?? ?? ?? ?? 01 00 00 00 33 C9";
    static constexpr const char* SaveResultFlagAlt =
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 4D E0 48 8D 15 ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? 48 8B 8D F8 00 00 00";
    static constexpr uint8_t SaveResultFlagAltDisp = 3;
    static constexpr uint8_t SaveResultFlagAltNext = 7;
    static constexpr const char* PedPoolSlotAlt =
        "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ??";
    static constexpr const char* VehiclePoolSlotAlt =
        "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D A5 C8 00 00 00";
    static constexpr const char* ObjectPoolSlotAlt =
        "48 89 05 ?? ?? ?? ?? B9 18 00 00 00 E8 ?? ?? ?? ?? 48 89 85 68 03 00 00";
};

struct PlayerMemoryOffsets {
    // Near function instruction layout (call findVehicle, then call getPed).
    static constexpr uintptr_t CallCheckOffset = 0x1B;
    static constexpr uintptr_t CallDispOffset = 0x1C;
    static constexpr uintptr_t CallNextInstruction = 0x20;

    // get_char_coordinates handler: call getter thunk at offset 0.
    static constexpr uintptr_t HandlerGetterCallLength = 5;
    static constexpr uintptr_t HandlerGetterCallDispOffset = 1;

    // Getter body: `48 8B 05 disp32` returns the ped pool manager pointer.
    static constexpr uintptr_t GetterPoolManagerMovOffset = 0x1B;
    static constexpr uintptr_t GetterPoolManagerMovLength = 7;
    static constexpr uintptr_t GetterPoolManagerMovDispOffset = 3;

    // Pool manager structure.
    static constexpr uintptr_t PoolBaseOffset = 0x00;
    static constexpr uintptr_t PoolFlagsOffset = 0x08;
    static constexpr uintptr_t PoolEntityStride = 0x970;
    static constexpr uint32_t MaxPoolIndex = 0xFFFF;

    // CPed / entity fields.
    static constexpr uintptr_t PedInVehicleFlag = 0x4E0;
    static constexpr uintptr_t PedVehiclePointer = 0x4D8;
    static constexpr uintptr_t PositionX = 0x38;
    static constexpr uintptr_t PositionY = 0x3C;
    static constexpr uintptr_t PositionZ = 0x40;
    // Entity health stored as float in CPed / CVehicle.
    static constexpr uintptr_t PedHealth = 0x46C;
    static constexpr uintptr_t VehicleHealth = 0x2B8;
};

struct PoolOffsets {
    static constexpr uint32_t PoolsGlobalRva = 0x19B9348;
    static constexpr uint32_t PedManagerRva = 0x19B9358;
    static constexpr uint32_t VehicleManagerRva = 0x19B9360;
    static constexpr uint32_t ObjectManagerRva = 0x19B9378;
    static constexpr uint32_t PedStride = 0x970;
    static constexpr uint32_t VehicleStride = 0x768;
    static constexpr uint32_t ObjectStride = 0x238;
    static constexpr uint32_t ManagerSizeOffset = 0x10;
    static constexpr uint32_t MaxPoolSize = 100000;
};

struct GameOffsets {
    // Global game state machine and frontend manager (VCS 20th Anniversary).
    static constexpr uintptr_t GameState = 0x25499C4;      // int32 GS_*
    static constexpr uintptr_t FrontEndManager = 0x19B5EF0;
    static constexpr uintptr_t MenuActive = FrontEndManager + 0x44;
    static constexpr uintptr_t WantToRestart = FrontEndManager + 0x45;
    static constexpr uintptr_t WantToLoad = FrontEndManager + 0x48;
    static constexpr uintptr_t GameNotLoaded = FrontEndManager + 0x78;
    static constexpr uintptr_t NoMovies = 0x1B513D3;       // gbNoMovies
    static constexpr uintptr_t MovieSkipFlag = 0x2549FE0;  // skip movie wait states
    static constexpr uintptr_t SaveResultFlag = 0x2549944; // int32 result of last SaveSlot call
    static constexpr uint32_t CheckSlotRva = 0x880A40;     // CheckSlotDataValid(slot)
    static constexpr uint32_t DoSettingsRva = 0x6032A0;    // DoSettingsBeforeStartingAGame(this)
    static constexpr uint32_t FrontendIdleRva = 0x69A7C0;  // rsFRONTENDIDLE handler (game logic thread)
    static constexpr uint32_t GenericLoadRva = 0x880D10;   // GenericLoad() save loader
    static constexpr uint32_t SaveSlotRva = 0x884520;      // SaveSlot(result, slot) save entry
    static constexpr uint32_t GenericSaveRva = 0x881B10;   // GenericSave(fileHandle) save writer
    static constexpr uint32_t GameIdleRva = 0x69ACF0;      // rsIDLE handler (gameplay logic thread)
};

enum class GameState : int32_t {
    Startup = 0,
    InitLogoMpeg = 1,
    LogoMpeg = 2,
    InitIntroMpeg = 3,
    IntroMpeg = 4,
    InitOnce = 5,
    InitFrontend = 6,
    Frontend = 7,
    InitPlayingGame = 8,
    PlayingGame = 9,
};

struct ScmSignatures {
    // VCS SCM runtime discovery (mirrors include/vcsscripting.h).
    static constexpr const char* Block =
        "48 8B 85 00 01 00 00 8B 00 48 8B 0D ?? ?? ?? ?? 0F B6 04 01 88 45 04";
    static constexpr const char* ProcessBody =
        "81 7D 24 F2 04 00 00 75 17 8B 55 24 48 8B 8D E0 01 00 00";
    static constexpr const char* ProcessPrologue =
        "48 89 4C 24 08 55 57 48 81 EC E8 01 00 00 48 8D 6C 24 20";
    static constexpr const char* CollectBody =
        "0F B7 85 00 01 00 00 66 89 85 C0 00 00 00 0F B7 85 00 01 00 00 "
        "66 FF C8 66 89 85 00 01 00 00";
    static constexpr const char* GetVarBody =
        "0F B6 45 04 3D E6 00 00 00 0F 8C";
    static constexpr const char* CompareBody =
        "0F B6 80 10 02 00 00 85 C0 74 2E 0F B6 85 F8 00 00 00";
    static constexpr const char* StartBody =
        "48 8B 05 ?? ?? ?? ?? 48 89 45 08 E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? "
        "48 8B 4D 08 E8 ?? ?? ?? ?? 48 8B 45 08 8B 0D";
};

struct ScmOffsets {
    // SIG_SCM_BLOCK: `48 8B 0D disp32` at hit + 9 loads the script-space pointer.
    static constexpr uintptr_t BlockLoadInstructionOffset = 9;
    static constexpr uintptr_t BlockLoadInstructionLength = 7;
    static constexpr uintptr_t BlockLoadDispOffset = 3;

    // Internal script call slots.
    static constexpr uint32_t CallBase = 0x47000u;
    static constexpr uint32_t CallSlotSize = 256u;
    static constexpr uint32_t CallSlotCount = 32u;
    static constexpr uint32_t ScriptSpaceSize = 300000u;
    static constexpr uint32_t MaxCallVariables = 16u;
};

struct ScmBytecode {
    // Internal plugin opcodes.
    static constexpr uint16_t OpcodeSetup = 0x7FFE;
    static constexpr uint16_t OpcodeDone = 0x7FFD;

    // Game SCM opcodes used by the bridge.
    static constexpr uint16_t OpcodeTerminate = 0x0023;
    static constexpr uint16_t OpcodeStartNewScript = 0x0024;
    static constexpr uint16_t OpcodeCall = 0x037B;
    static constexpr uint16_t OpcodeCallNot = 0x037A;
    static constexpr uint16_t OpcodeGoto = 0x0002;
    static constexpr uint16_t OpcodeSetVarInt = 0x0004;
    static constexpr uint16_t OpcodeGotoIfFalse = 0x0022;

    // Operand tags.
    static constexpr uint8_t TagImmediate = 0x06;
    static constexpr uint8_t TagString = 0x0A;
    static constexpr uint8_t LocalVarBase = 0x0D;
    static constexpr uint8_t TagTerminator = 0x00;

    // Condition mini-script branch offsets.
    static constexpr uint32_t ConditionFalseLabelDelta = 22u;
    static constexpr uint32_t ConditionEndLabelDelta = 30u;
};

struct D3D9HookOffsets {
    static constexpr const char* ModuleName = "d3d9.dll";
    static constexpr const char* CreateFunctionName = "Direct3DCreate9";

    // COM vtable slots.
    static constexpr int CreateDeviceVTableSlot = 16;
    static constexpr int EndSceneVTableSlot = 42;
    static constexpr int ResetVTableSlot = 16;

    // Plausibility checks for the IAT pointer.
    static constexpr uintptr_t PointerBelowGameBaseMin = 0x10000000ULL;
    static constexpr uintptr_t PointerAboveGameBaseMax = 0x40000000ULL;
    static constexpr uintptr_t GameImageSizeBound = 0x3000000ULL;
};

struct InputHookOffsets {
    static constexpr const char* DInputModule = "dinput8.dll";
    static constexpr const char* DInputCreateFunction = "DirectInput8Create";

    static constexpr const char* User32Module = "user32.dll";
    static constexpr const char* SetCursorPosFunction = "SetCursorPos";
    static constexpr const char* ClipCursorFunction = "ClipCursor";
    static constexpr const char* ShowCursorFunction = "ShowCursor";
    static constexpr const char* SetCursorFunction = "SetCursor";

    // COM vtable slots.
    static constexpr int DInputCreateDeviceVTableSlot = 3;
    static constexpr int DeviceGetDeviceStateVTableSlot = 9;
    static constexpr int DeviceGetDeviceDataVTableSlot = 10;

    static constexpr int MaxDeviceVTables = 16;
    static constexpr int MinHooksRequired = 2;
};

} // namespace moonloader::common

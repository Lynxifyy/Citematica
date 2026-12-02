#pragma once

#include <cstdint>

// Verified RVAs and RTTI vtable offsets from BEDROCK_OFFSETS_1.26.60.4
// Target binary: libminecraftpe.so (arm64-v8a, imageBase = 0x0)
// Build ID: eb291b883dfdfaff70c4999c2eabd61885ae3e15
namespace litematica::offsets_1_26_60_4 {

inline constexpr const char* kTargetVersion = "1.26.60.4";
inline constexpr const char* kBuildId = "eb291b883dfdfaff70c4999c2eabd61885ae3e15";

// Rendering & Compositor
inline constexpr uintptr_t kVtable_LevelRenderer = 0x13a54f70;          // 36 slots
inline constexpr uintptr_t kVtable_LevelRendererPlayer = 0x13a557c0;    // 44 slots
inline constexpr uintptr_t kVtable_MinecraftUIRenderContext = 0x13a52f38; // 42 slots
inline constexpr uintptr_t kVtable_GameRenderer = 0x13a58f10;           // 4 slots
inline constexpr uintptr_t kVtable_BgfxRendererContextGL = 0x13ed1900;  // 65 slots

// Client & World
inline constexpr uintptr_t kVtable_ClientInstance = 0x1388fe60;         // 436 slots
inline constexpr uintptr_t kVtable_LocalPlayer = 0x139f6e90;            // 247 slots
inline constexpr uintptr_t kVtable_ClientLevel = 0x1394f500;            // 413 slots
inline constexpr uintptr_t kVtable_BlockSource = 0x13d6dcc0;            // 67 slots
inline constexpr uintptr_t kVtable_Block = 0x13dfc098;                  // 2 slots
inline constexpr uintptr_t kVtable_BlockType = 0x13ded088;              // 134 slots (replaces BlockLegacy)

// GameMode & Block Placement
inline constexpr uintptr_t kVtable_GameMode = 0x13d227c0;               // 21 slots
inline constexpr uintptr_t kVtable_SurvivalMode = 0x13d228f0;           // 21 slots
inline constexpr uintptr_t kFunc_GameMode_buildBlock = 0x1009e2a0;      // slot 7 (off 0x38)
inline constexpr uintptr_t kFunc_SurvivalMode_buildBlock = 0x100a1408;  // slot 7 override
inline constexpr uintptr_t kFunc_GameMode_useItemOn = 0x1009f214;       // slot 14 (off 0x70)
inline constexpr uintptr_t kFunc_SurvivalMode_useItemOn = 0x100a1480;   // slot 14 override

// Input
inline constexpr uintptr_t kVtable_MinecraftKeyboardManager = 0x1395a9a8; // 20 slots
inline constexpr uintptr_t kFunc_MainActivity_nativeKeyHandler = 0x889dec4;
inline constexpr uintptr_t kFunc_onKeyDownNative = 0x82e80d0;
inline constexpr uintptr_t kFunc_onKeyUpNative = 0x82e8128;

} // namespace litematica::offsets_1_26_60_4

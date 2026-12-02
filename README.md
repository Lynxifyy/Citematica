<p align="center">
  <img src="icon.png" alt="Citematica icon" width="180">
</p>

# Litematica for CaramelClient (Bedrock 1.26.60.4)

## Important Research Finding: `.singularity` vs `preload-native`

After inspecting `SweetLoader-main` and `CaramelClient-main`:

1. **What `.singularity` is truly capable of:**
   - In `SweetLoader-main` (`include/pl/singularity/singularity_api.h`, `rust/singularity-core/src/manifest.rs`), `.singularity` is a **world-generation / terrain-shaper package format** for `libcaramel_singularity.so`.
   - Its native `singularity_host_t` ABI only exposes `world_seed`, `noise2`, `noise3`, `register_biome`, `register_structure`, `set_gravity`, `set_block_material`, `get_block`, and `log`.
   - It does **not** expose `pl::render::RegisterRenderCallback`, `pl::modmenu`, `pl::input`, `pl::config`, or `DobbyHookManager`.
   - Furthermore, CaramelClient (`ModNativeLoader.java`, `UniverseRuntime.java`, `ModRowPresentation.java`) skips `.singularity` packages during native mod loading and marks them **"Preview only"** because Bedrock's world generator is not yet hooked to consume `.singularity` chunks.

2. **How Litematica must be packaged (`preload-native`):**
   - Full client-side mods with 3D GLES3 hologram rendering, Mod Menu UI, floating HUD buttons, schematic file picking, and `1.26.60.4` memory hooks use SweetLoader's **`preload-native`** format (`.zip` containing `manifest.json` + `arm64-v8a` `liblitematica.so`).

## Included Features
- **`.litematic` & `.schem` Parser (`src/core/nbt.cpp`, `litematic_loader.cpp`)**: Gzip/zlib decompression, big-endian NBT parser, variable-bit-width `LongArray` palette decoding, Sponge varint `BlockData`, and Java-to-Bedrock block mapping.
- **Bedrock 1.26.60 Block Registry (`include/bedrock_blocks_1_26_60.hpp`)**: All 1,466 vanilla blocks from `mojang-blocks.json`, `blocks.json`, `terrain_texture.json`, and `*.block.json` map colors.
- **Placement, Layers, Material List & Verifier (`src/core/schematic_placement.cpp`)**: Rotation (`0/90/180/270`), mirror, `All` / `SingleLayer` / `BelowLayer` / `AboveLayer` filtering, material counts, and world verification.
- **GLES3 Ghost Renderer & SweetLoader UI (`src/android/GhostRenderer.cpp`, `LitematicaMod.cpp`)**: Translucent ghost blocks + wireframe outlines via `pl::render::RegisterRenderCallback`, `pl::modmenu::ModuleBuilder`, floating HUD buttons (`Load .litematic`, `Y+`, `Y-`), and `PLRequestDocument` file picker.
- **Bedrock 1.26.60.4 Offsets (`include/bedrock_offsets_1_26_60.hpp`)**: Verified RVAs for `LevelRenderer`, `ClientInstance`, `LocalPlayer`, `BlockSource`, `BlockType`, `GameMode::buildBlock` (slot 7), and `GameMode::useItemOn` (slot 14).

## Building
1. **Run host unit tests** (no Android NDK required):
   ```sh
   g++ -std=c++20 -O2 -Wall -Wextra -Iinclude src/core/nbt.cpp src/core/litematic_loader.cpp src/core/schematic_placement.cpp tests/test_litematica_core.cpp -lz -o test_litematica_core && ./test_litematica_core
   ```
2. **Build `libcitematica.so` for CaramelClient (`arm64-v8a`)**:
   ```sh
   export ANDROID_NDK_HOME=/path/to/android-ndk-r27c
   export SWEETLOADER_INCLUDE_DIR=/path/to/SweetLoader-main/include
   chmod +x build.sh && ./build.sh
   ```
   Import the resulting `citematica-caramel-arm64-v8a.zip` in CaramelClient's Mods tab.

   CI builds the same package on every push to `main` (`.github/workflows/build.yml`) and uploads it as the `citematica-caramel-arm64-v8a` artifact.

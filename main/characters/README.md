# Character Pack Architecture (`main/characters/`)

`aio-reliquary` separates core firmware UI and gameplay logic from character-specific assets and lore through [`character_pack_t`](character_pack.h) and build-time Kconfig selection (`main/Kconfig.projbuild`).

## Adding or Swapping a Character (Arknights or Non-Arknights)

1. **Metadata & Stories**: Create `main/characters/char_<name>.c` exporting `const character_pack_t g_char_pack_<name>` with:
   - `numeric_id` (unique ID used in BLE beacons and peer handshakes), `id`, `code`, and `franchise` (e.g. `"Arknights"`, `"Touhou"`, `"Original"`).
   - Localized `str_id_t` bindings for `name_id`, showcase labels/quotes, and `pet_voices[PET_VOICE_COUNT]`.
   - `docs` / `doc_count` pointing to localized `character_doc_t` lore/story records (or `{NULL, 0}` if none).
   - `combat` stats (`base_hp`, `base_atk`, `base_def`, `speed`, `skill_name`) used by [`bt_link_proto.h`](../bt_link_proto.h) PvP/PvE encounters.
2. **Visual Assets**:
   - **Pets (`app_pets.c`)**: Generate RLE/RGB565 sprite frames (`pet_<name>_sprites.c` via `tools/pack_pet_*.py`).
   - **Showcase (`app_showcase.c`)**: Generate Dual-LOD illustration assets (`showcase_<name>_data.c` via `tools/pack_showcase_*.py`).
3. **Register in Kconfig & Registry**:
   - Add `config RELIQUARY_CHAR_<NAME>` under `choice RELIQUARY_CHARACTER_PACK` in `main/Kconfig.projbuild`.
   - Add `#elif defined(CONFIG_RELIQUARY_CHAR_<NAME>)` in `main/characters/character_registry.c`.
   - Add `"characters/char_<name>.c"` to `main/CMakeLists.txt` (or conditionally select by Kconfig) and run `./tools/build.sh --clean-config`.

#include "character_pack.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

extern const character_pack_t g_char_pack_rosmon;

const character_pack_t *character_active(void) {
#if defined(CONFIG_RELIQUARY_CHAR_ROSMONTIS)
    return &g_char_pack_rosmon;
#else
    return &g_char_pack_rosmon;
#endif
}

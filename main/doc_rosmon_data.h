#pragma once

#include "character_pack.h"
#include <stddef.h>

typedef character_doc_t rosmon_doc_t;

#define DOC_ROSMON_COUNT 8U

extern const rosmon_doc_t g_rosmon_docs[DOC_ROSMON_COUNT];
extern const size_t g_rosmon_doc_count;

#pragma once

#include "pet_core.h"

void pet_storage_init_and_load(void);
pet_state_t *pet_storage_state(void);
void pet_storage_save(void);
void pet_storage_tick_1s(void);

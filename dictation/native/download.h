#pragma once
#include <stdatomic.h>
#include <stdbool.h>
static atomic_bool downloading_model;
static bool model_busy(void) { return atomic_load(&downloading_model); }
static bool model_acquire(void) { return !atomic_exchange(&downloading_model, true); }
static void model_release(void) { atomic_store(&downloading_model, false); }

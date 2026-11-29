/* RibOS - sound on PCs: not yet (the HD Audio driver is in drivers/virt). */
#include "drivers.h"

bool sound_present(void) { return false; }
const char *sound_name(void) { return "none"; }
int sound_write(const int16_t *frames, int n) { return 0; }
int sound_space(void) { return 0; }
int sound_queued(void) { return 0; }
void sound_stop(void) { }
void sound_poll(void) { }
int sound_volume(void) { return 0; }
void sound_set_volume(int v) { }

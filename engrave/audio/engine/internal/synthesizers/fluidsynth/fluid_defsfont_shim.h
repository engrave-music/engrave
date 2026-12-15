// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <fluidsynth.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _fluid_defsfont_t fluid_defsfont_t;

const fluid_file_callbacks_t *fluid_defsfont_shim_init_file_callbacks(fluid_sfloader_callback_open_t open_cb,
                                                                      fluid_sfloader_callback_read_t read_cb,
                                                                      fluid_sfloader_callback_seek_t seek_cb,
                                                                      fluid_sfloader_callback_close_t close_cb,
                                                                      fluid_sfloader_callback_tell_t tell_cb);

fluid_defsfont_t *fluid_defsfont_shim_new(fluid_settings_t *settings);
int fluid_defsfont_shim_delete(fluid_defsfont_t *defsfont);

fluid_sfont_t *fluid_defsfont_shim_new_sfont(fluid_sfont_free_t free_cb);
void fluid_defsfont_shim_bind(fluid_defsfont_t *defsfont, fluid_sfont_t *sfont, const fluid_file_callbacks_t *fcbs);
int fluid_defsfont_shim_load(fluid_defsfont_t *defsfont, const fluid_file_callbacks_t *fcbs, const char *filename);

fluid_sfont_t *fluid_defsfont_shim_loader_load(fluid_sfloader_t *loader, const char *filename);
int fluid_defsfont_shim_sfont_delete(fluid_sfont_t *sfont);

void fluid_defsfont_shim_sfont_iteration_start(fluid_sfont_t *sfont);
fluid_preset_t *fluid_defsfont_shim_sfont_iteration_next(fluid_sfont_t *sfont);
int fluid_defsfont_shim_preset_get_banknum(fluid_preset_t *preset);
int fluid_defsfont_shim_preset_get_num(fluid_preset_t *preset);
const char *fluid_defsfont_shim_preset_get_name(fluid_preset_t *preset);

#ifdef __cplusplus
}
#endif

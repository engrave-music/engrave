// SPDX-License-Identifier: GPL-3.0-only
#include "fluid_defsfont_shim.h"

#include <sfloader/fluid_defsfont.h>
#include <sfloader/fluid_sfont.h>

static fluid_file_callbacks_t g_cached_file_callbacks;

const fluid_file_callbacks_t *fluid_defsfont_shim_init_file_callbacks(fluid_sfloader_callback_open_t open_cb,
                                                                      fluid_sfloader_callback_read_t read_cb,
                                                                      fluid_sfloader_callback_seek_t seek_cb,
                                                                      fluid_sfloader_callback_close_t close_cb,
                                                                      fluid_sfloader_callback_tell_t tell_cb) {
    g_cached_file_callbacks.fopen = open_cb;
    g_cached_file_callbacks.fread = read_cb;
    g_cached_file_callbacks.fseek = seek_cb;
    g_cached_file_callbacks.fclose = close_cb;
    g_cached_file_callbacks.ftell = tell_cb;
    return &g_cached_file_callbacks;
}

fluid_defsfont_t *fluid_defsfont_shim_new(fluid_settings_t *settings) { return new_fluid_defsfont(settings); }

int fluid_defsfont_shim_delete(fluid_defsfont_t *defsfont) { return delete_fluid_defsfont(defsfont); }

fluid_sfont_t *fluid_defsfont_shim_new_sfont(fluid_sfont_free_t free_cb) {
    return new_fluid_sfont(fluid_defsfont_sfont_get_name, fluid_defsfont_sfont_get_preset, fluid_defsfont_sfont_iteration_start,
                           fluid_defsfont_sfont_iteration_next, free_cb);
}

void fluid_defsfont_shim_bind(fluid_defsfont_t *defsfont, fluid_sfont_t *sfont, const fluid_file_callbacks_t *fcbs) {
    defsfont->sfont = sfont;
    defsfont->fcbs = fcbs;
}

int fluid_defsfont_shim_load(fluid_defsfont_t *defsfont, const fluid_file_callbacks_t *fcbs, const char *filename) {
    return fluid_defsfont_load(defsfont, fcbs, filename);
}

fluid_sfont_t *fluid_defsfont_shim_loader_load(fluid_sfloader_t *loader, const char *filename) {
    return fluid_defsfloader_load(loader, filename);
}

int fluid_defsfont_shim_sfont_delete(fluid_sfont_t *sfont) { return fluid_defsfont_sfont_delete(sfont); }

void fluid_defsfont_shim_sfont_iteration_start(fluid_sfont_t *sfont) { fluid_defsfont_sfont_iteration_start(sfont); }

fluid_preset_t *fluid_defsfont_shim_sfont_iteration_next(fluid_sfont_t *sfont) { return fluid_defsfont_sfont_iteration_next(sfont); }

int fluid_defsfont_shim_preset_get_banknum(fluid_preset_t *preset) { return fluid_defpreset_preset_get_banknum(preset); }

int fluid_defsfont_shim_preset_get_num(fluid_preset_t *preset) { return fluid_defpreset_preset_get_num(preset); }

const char *fluid_defsfont_shim_preset_get_name(fluid_preset_t *preset) { return fluid_defpreset_preset_get_name(preset); }

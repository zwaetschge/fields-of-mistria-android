/*
 * host/main.c - Linux x86-64 verification host for Fields of Mistria clean-room runtime.
 *
 * Usage: fom-host <gamedir> [userdir] [-- extra game args...]
 */
#define _GNU_SOURCE
#include "ol.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void mkdir_p(const char *path)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <gamedir> [userdir]\n", argv[0]);
        return 2;
    }

    char abs_game[1024];
    if (!realpath(argv[1], abs_game)) {
        fprintf(stderr, "fom-host: invalid gamedir '%s': %s\n", argv[1], strerror(errno));
        return 1;
    }

    char abs_user[1024];
    if (argc >= 3 && argv[2][0] != '-') {
        mkdir_p(argv[2]);
        if (!realpath(argv[2], abs_user)) snprintf(abs_user, sizeof abs_user, "%s", argv[2]);
    } else {
        snprintf(abs_user, sizeof abs_user, "%s/user", abs_game);
        mkdir_p(abs_user);
    }

    snprintf(ol_gamedir, sizeof ol_gamedir, "%s", abs_game);
    snprintf(ol_userdir, sizeof ol_userdir, "%s", abs_user);

    char xdg_data[1088], xdg_cfg[1088], xdg_cache[1088];
    snprintf(xdg_data, sizeof xdg_data, "%s/data", ol_userdir);
    snprintf(xdg_cfg, sizeof xdg_cfg, "%s/config", ol_userdir);
    snprintf(xdg_cache, sizeof xdg_cache, "%s/cache", ol_userdir);
    mkdir_p(xdg_data);
    mkdir_p(xdg_cfg);
    mkdir_p(xdg_cache);

    setenv("HOME", ol_userdir, 1);
    setenv("XDG_DATA_HOME", xdg_data, 1);
    setenv("XDG_CONFIG_HOME", xdg_cfg, 1);
    setenv("XDG_CACHE_HOME", xdg_cache, 1);

    if (getenv("OL_TRACE")) ol_trace = atoi(getenv("OL_TRACE"));

    if (chdir(ol_gamedir) != 0) {
        fprintf(stderr, "fom-host: chdir(%s) failed: %s\n", ol_gamedir, strerror(errno));
        return 1;
    }

    ol_log("=== Fields of Mistria Linux Host Runtime ===");
    ol_log("gamedir=%s userdir=%s", ol_gamedir, ol_userdir);

    ol_register_libc();
    ol_register_sdl3();
    ol_register_gl();
    ol_register_fmod_steam();

    if (ol_load_fom_modules(ol_gamedir) != 0) {
        fprintf(stderr, "fom-host: failed to load Fields of Mistria ELF64 modules\n");
        return 1;
    }

    char exe_arg[1088];
    snprintf(exe_arg, sizeof exe_arg, "%s/FieldsOfMistria", ol_gamedir);
    char *guest_argv[4] = { exe_arg, NULL, NULL, NULL };
    int guest_argc = 1;

    return ol_run(guest_argc, guest_argv);
}

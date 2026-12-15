// The 100% save (options menu): a completed save of the European disc, decrypted to the plain format this port
// keeps saves in (assets/save100). It is built into the .nro and written to ms0/PSP/SAVEDATA_100 the first time
// the option is used; from then on the game loads and saves there.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define STR2(x) #x
#define STR(x) STR2(x)

#define BLOB(name, file)                                                                     \
    __asm__(".section .rodata\n.balign 16\n.global " #name "\n" #name ":\n.incbin \"" SAVE100_DIR \
            "/" file "\"\n.global " #name "_end\n" #name "_end:\n.byte 0\n.previous\n");      \
    extern const unsigned char name[], name##_end[];

#ifdef SAVE100_DIR
BLOB(s100_system, "SYSTEM.BIN")
BLOB(s100_caflist, "CAFLIST.BIN")
BLOB(s100_icon, "ICON0.PNG")
BLOB(s100_sfo, "SFOPARAM.BIN")
BLOB(s100_title, "TITLE.TXT")

static int write_file(const char *dir, const char *name, const unsigned char *a, const unsigned char *b) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t n = (size_t)(b - a), w = fwrite(a, 1, n, f);
    fclose(f);
    return w == n ? 0 : -1;
}

// Writes the save unless the folder already has one. Returns 0 when it is there.
int save100_install(void) {
    const char *dir = "ms0/PSP/SAVEDATA_100/ULES014100000";
    struct stat st;
    char sys[300];
    snprintf(sys, sizeof sys, "%s/SYSTEM.BIN", dir);
    if (stat(sys, &st) == 0) return 0;
    mkdir("ms0", 0755);
    mkdir("ms0/PSP", 0755);
    mkdir("ms0/PSP/SAVEDATA_100", 0755);
    mkdir(dir, 0755);
    int r = write_file(dir, "SYSTEM.BIN", s100_system, s100_system_end) |
            write_file(dir, "CAFLIST.BIN", s100_caflist, s100_caflist_end) |
            write_file(dir, "ICON0.PNG", s100_icon, s100_icon_end) |
            write_file(dir, "SFOPARAM.BIN", s100_sfo, s100_sfo_end) |
            write_file(dir, "TITLE.TXT", s100_title, s100_title_end);
    fprintf(stderr, "[nx] 100%% save written to %s: %s\n", dir, r ? "failed" : "ok");
    return r;
}
#else
int save100_install(void) { return -1; }
#endif

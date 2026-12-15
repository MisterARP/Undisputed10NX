// SPDX-License-Identifier: GPL-3.0-or-later
// prxdecrypt: the PRX decryption of pspdecrypt (John-K, GPLv3), with no PSAR/IPL support, built as a
// WASI program for the web installer.  prxdecrypt <EBOOT.BIN> <EBOOT.ELF>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "PrxDecrypter.h"
extern "C" {  // libkirk is C, compiled as C here
#include "libkirk/kirk_engine.h"
}

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: prxdecrypt <in> <out>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<u8> in(size), out(size);
    if (fread(in.data(), 1, size, f) != (size_t)size) { fprintf(stderr, "short read\n"); return 1; }
    fclose(f);
    kirk_init();
    int n = pspDecryptPRX(in.data(), out.data(), (u32)size);
    if (n <= 0) { fprintf(stderr, "decryption failed (%d)\n", n); return 1; }
    f = fopen(argv[2], "wb");
    if (!f || fwrite(out.data(), 1, n, f) != (size_t)n) { perror(argv[2]); return 1; }
    fclose(f);
    printf("%d bytes\n", n);
    return 0;
}

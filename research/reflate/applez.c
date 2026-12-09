/* Helper of research/reflate/gen.py (macOS only): raw deflate from Apple's libcompression (COMPRESSION_ZLIB), the
 * encoder behind the system frameworks.   cc -O2 applez.c -lcompression -o applez;   applez FILE > out.deflate */
#include <compression.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *in = malloc((size_t)n + 1), *out = malloc((size_t)n + (size_t)n / 8 + 4096);
    if (!in || !out || fread(in, 1, (size_t)n, f) != (size_t)n) return 2;
    const size_t k = compression_encode_buffer(out, (size_t)n + (size_t)n / 8 + 4096, in, (size_t)n, NULL, COMPRESSION_ZLIB);
    if (!k) return 1;
    fwrite(out, 1, k, stdout);
    return 0;
}

#include <gif_lib.h>
#include <stdint.h>
#include <stdio.h>

enum { WIDTH = 192, HEIGHT = 112, COLORS = 32, FRAMES = 4 };

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    int error = 0;
    GifFileType *gif = EGifOpenFileName(argv[1], false, &error);
    if (!gif) return 1;
    EGifSetGifVersion(gif, true);
    ColorMapObject *map = GifMakeMapObject(COLORS, NULL);
    if (!map) return 1;
    for (int i = 0; i < COLORS; i++)
        map->Colors[i] = (GifColorType){(GifByteType)(i * 7), (GifByteType)(i * 5), (GifByteType)(i * 3)};
    if (EGifPutScreenDesc(gif, WIDTH, HEIGHT, 5, 0, map) == GIF_ERROR) return 1;
    GifFreeMapObject(map);
    GifPixelType source[HEIGHT][WIDTH];
    uint32_t state = 0x7351b1d2u;
    for (int y = 0; y < HEIGHT; y++) for (int x = 0; x < WIDTH; x++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        source[y][x] = (GifPixelType)(state % COLORS);
    }
    for (int f = 0; f < FRAMES; f++) {
        if (EGifPutImageDesc(gif, 0, 0, WIDTH, HEIGHT, false, NULL) == GIF_ERROR) return 1;
        GifPixelType row[WIDTH];
        for (int y = 0; y < HEIGHT; y++) {
            for (int x = 0; x < WIDTH; x++)
                row[x] = y >= 2*f && x >= 4*f ? source[y-2*f][x-4*f] : 0;
            if (EGifPutLine(gif, row, WIDTH) == GIF_ERROR) return 1;
        }
    }
    return EGifCloseFile(gif, &error) == GIF_ERROR;
}

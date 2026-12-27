// The menus' planet: writes assets/ragol.dat, Ragol's surface and clouds (256 x 128 each, longitude x latitude, noise on the
// sphere, so no seam). menus.c turns it into a globe (ragol_load).
//   gcc -O2 -o ragol.exe tools/ragol.c -lm && ./ragol.exe assets/ragol.dat
// File: "RGL1", 16 colours (u32 0xRRGGBB), 256 * 128 colour numbers, 256 * 128 cloud densities.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
typedef uint32_t u32; typedef uint8_t u8;
#define PI_F 3.14159265f
#define RGB(r, g, b) ((u32)(r) << 16 | (u32)(g) << 8 | (u32)(b))
#define SEA 0.60f                      // higher = more ocean
static float rg_h3(int x, int y, int z, u32 s) { u32 h = (u32)x * 374761393u ^ (u32)y * 668265263u ^ (u32)z * 2147483647u ^ s * 1274126177u; h = (h ^ h >> 13) * 1274126177u; h ^= h >> 16; return (h & 0xFFFF) / 65535.0f; }
static float rg_n3(float x, float y, float z, u32 s)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z); float fx = x - ix, fy = y - iy, fz = z - iz, v = 0;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    for (int k = 0; k < 8; k++) v += rg_h3(ix + (k & 1), iy + (k >> 1 & 1), iz + (k >> 2), s) * (k & 1 ? fx : 1 - fx) * (k >> 1 & 1 ? fy : 1 - fy) * (k >> 2 ? fz : 1 - fz);
    return v;
}
static float rg_fbm(float x, float y, float z, int oct, u32 s) { float v = 0, a = 0.5f, t = 0; for (int o = 0; o < oct; o++) { v += a * rg_n3(x, y, z, s + o); t += a; a *= 0.5f; x *= 2.03f; y *= 2.03f; z *= 2.03f; } return v / t; }
enum { SHOAL, SHELF, SEA2, DEEP, BEACH, ROCK, FOREST, GREEN, MEADOW, DRY, ICE };
static const u32 pal[16] = { RGB(62, 128, 168), RGB(30, 82, 146), RGB(14, 46, 122), RGB(8, 28, 96), RGB(150, 150, 98), RGB(122, 112, 88),
                             RGB(30, 84, 40), RGB(52, 112, 48), RGB(84, 136, 58), RGB(128, 140, 74), RGB(214, 226, 240) };
static u8 map[128][256], cloud[128][256];
int main(int argc, char **argv)
{
    for (int j = 0; j < 128; j++) for (int i = 0; i < 256; i++) {
        float la = (j + 0.5f) / 128 * PI_F, lo = i / 256.0f * 2 * PI_F, r = sinf(la), x = r * cosf(lo), y = cosf(la), z = r * sinf(lo);
        float wx = rg_n3(x * 2 + 7, y * 2, z * 2, 91) - 0.5f, wz = rg_n3(x * 2, y * 2 + 5, z * 2, 92) - 0.5f;
        float h = rg_fbm(x * 1.7f + 11 + wx * 0.7f, y * 1.7f + 4, z * 1.7f + 6 + wz * 0.7f, 5, 17), d = h - SEA;
        float wet = rg_fbm(x * 3 + 3, y * 3 + 9, z * 3 + 1, 3, 55);
        int c;
        if (d < 0) c = d > -0.018f ? SHOAL : d > -0.05f ? SHELF : d > -0.12f ? SEA2 : DEEP;
        else if (d < 0.008f) c = BEACH;
        else if (d > 0.14f) c = ROCK;
        else c = wet > 0.56f ? FOREST : wet > 0.47f ? GREEN : wet > 0.40f ? MEADOW : DRY;
        if (fabsf(y) > 0.90f + (wet - 0.5f) * 0.25f) c = ICE;
        map[j][i] = (u8)c;
        float q = 1.6f * (rg_fbm(x * 2.2f + 20, y * 2.2f, z * 2.2f, 2, 71) - 0.5f);   // clouds: stretched along the latitudes and stirred
        float cl = (rg_fbm(x * 2.4f + q * 1.6f, y * 5.0f + q * 2.2f + 30, z * 2.4f - q * 1.6f, 5, 23) - 0.50f) / 0.17f;
        cloud[j][i] = (u8)(255 * (cl < 0 ? 0 : cl > 1 ? 1 : cl));
    }
    FILE *f = fopen(argc > 1 ? argv[1] : "assets/ragol.dat", "wb");
    if (!f) { printf("can't write\n"); return 1; }
    int ok = fwrite("RGL1", 1, 4, f) == 4 && fwrite(pal, 4, 16, f) == 16 && fwrite(map, 1, sizeof map, f) == sizeof map && fwrite(cloud, 1, sizeof cloud, f) == sizeof cloud;
    return fclose(f) || !ok;
}

// Render 6WB road-shield bitmaps to scaled PPM images for visual review.
// Build: g++ -std=gnu++0x -I milestone-7/src -I milestone-7/include
//          milestone-7/tests/preview_shield.cpp -o preview_shield
#include "cluster/6wb/6wb_road_shield.hpp"
#include "cluster/6wb/6wb_shield_bitmap.hpp"
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    const char* roads[] = {"N1", "N3", "N12", "R21", "R57", "R101", "R512", "M5", "M71"};
    const int scale = 8;
    for (size_t i = 0; i < sizeof(roads)/sizeof(*roads); ++i) {
        const nbt::signs::Shield shield = nbt::hudterm::wb::streetShield(roads[i], "ZA");
        const nbt::hudterm::Raster image = nbt::hudterm::wb::paintShield(shield);
        std::printf("%-5s label='%s' shape=%d background=%08x ink=%08x border=%08x size=%dx%d\n",
                    roads[i], shield.label.c_str(), (int)shield.shape,
                    shield.background, shield.ink, shield.border, image.width, image.height);
        std::string path = std::string(out) + "/" + roads[i] + ".ppm";
        FILE* file = std::fopen(path.c_str(), "wb");
        if (!file) { std::perror(path.c_str()); return 1; }
        std::fprintf(file, "P6\n%d %d\n255\n", image.width*scale, image.height*scale);
        for (int y = 0; y < image.height; ++y) {
            for (int sy = 0; sy < scale; ++sy) {
                for (int x = 0; x < image.width; ++x) {
                    const uint32_t argb = image.pixels[y*image.width + x];
                    const unsigned a = argb >> 24;
                    const unsigned r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
                    const unsigned br = (r*a + 32*(255-a) + 127)/255;
                    const unsigned bg = (g*a + 36*(255-a) + 127)/255;
                    const unsigned bb = (b*a + 44*(255-a) + 127)/255;
                    for (int sx = 0; sx < scale; ++sx) {
                        const unsigned char rgb[3] = {(unsigned char)br, (unsigned char)bg, (unsigned char)bb};
                        std::fwrite(rgb, 1, 3, file);
                    }
                }
            }
        }
        std::fclose(file);
    }
    return 0;
}

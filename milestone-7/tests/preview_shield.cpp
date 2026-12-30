// Render 6WB road-shield bitmaps to scaled PPM images for visual review.
// Build: g++ -std=gnu++0x -I milestone-7/src -I milestone-7/include
//          milestone-7/tests/preview_shield.cpp -o preview_shield
#include "cluster/6wb/6wb_road_shield.hpp"
#include "cluster/6wb/6wb_shield_bitmap.hpp"
#include <cstdio>
#include <string>

struct Sample { const char* country; const char* road; const char* name; };

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    const Sample samples[] = {
        {"RU", "\xD0\x9C-11", "RU_M11"}, {"RU", "\xD0\xA0-21", "RU_P21"},
        {"US", "I-95", "US_I95"}, {"US", "US-66", "US_US66"},
        {"DE", "A7", "DE_A7"}, {"DE", "B2", "DE_B2"},
        {"IT", "A1", "IT_A1"}, {"IT", "SS16", "IT_SS16"},
        {"NO", "RV7", "NO_RV7"}, {"NO", "FV40", "NO_FV40"},
        {"SE", "RV40", "SE_RV40"}, {"SE", "RIKSV\xC3\x84G 40", "SE_RV40b"},
        {"PL", "A2", "PL_A2"}, {"PL", "DK7", "PL_DK7"}, {"PL", "DW719", "PL_DW719"},
        {"ZA", "N1", "ZA_N1"}, {"ZA", "N12", "ZA_N12"},
        {"ZA", "R512", "ZA_R512"}, {"ZA", "R799", "ZA_R799"}, {"ZA", "M5", "ZA_M5"},
    };
    const int scale = 8;
    for (size_t i = 0; i < sizeof(samples)/sizeof(*samples); ++i) {
        const Sample& sp = samples[i];
        const nbt::signs::Shield shield = nbt::hudterm::wb::streetShield(sp.road, sp.country);
        const nbt::hudterm::Raster image = nbt::hudterm::wb::paintShield(shield);
        std::printf("%-2s %-12s label='%s' shape=%d background=%08x ink=%08x border=%08x size=%dx%d\n",
                    sp.country, sp.name, shield.label.c_str(), (int)shield.shape,
                    shield.background, shield.ink, shield.border, image.width, image.height);
        std::string path = std::string(out) + "/" + sp.name + ".ppm";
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

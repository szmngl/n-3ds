// Renders N's own graphics (from Nv2-PC.exe) to PPM images, to check the SWF renderer.
// usage: swf_test Nv2-PC.exe outdir symbol[:frame[:scale]] ...
#include <cstdio>
#include <cstdlib>
#include <string>
#include "../src/nv2data.h"
#include "../src/swf.h"
int main(int argc, char** argv) {
    if (argc < 4) { printf("usage: swf_test Nv2-PC.exe outdir symbol[:frame[:scale]]...\n"); return 2; }
    NV2Data d;
    if (!d.loadFromFile(argv[1], false, true)) { printf("%s\n", d.error.c_str()); return 1; }
    printf("gfx swf %zu bytes\n", d.gfxSwf.size());
    swf::Movie m;
    if (!m.load(std::move(d.gfxSwf))) { printf("swf load failed\n"); return 1; }
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        std::string name = a.substr(0, a.find(':'));
        int frame = 0; float scale = 1;
        size_t c1 = a.find(':');
        if (c1 != std::string::npos) { frame = atoi(a.c_str() + c1 + 1); size_t c2 = a.find(':', c1 + 1); if (c2 != std::string::npos) scale = (float)atof(a.c_str() + c2 + 1); }
        int id = m.symbol(name);
        if (id < 0) { printf("no symbol %s\n", name.c_str()); continue; }
        swf::Image img = m.render(id, frame, swf::Matrix::scale(scale, scale));
        char path[512];
        snprintf(path, sizeof path, "%s/%s_%d.ppm", argv[2], name.c_str(), frame);
        FILE* f = fopen(path, "wb");
        fprintf(f, "P6 %d %d 255\n", img.w, img.h);
        for (int p = 0; p < img.w * img.h; ++p) {  // composite on N's background colour
            float a2 = img.rgba[p * 4 + 3] / 255.f;
            unsigned char bg[3] = {0xca, 0xca, 0xd0};
            for (int k = 0; k < 3; ++k) fputc((int)(img.rgba[p * 4 + k] * a2 + bg[k] * (1 - a2)), f);
        }
        fclose(f);
        printf("%s frame %d: %dx%d origin %.1f,%.1f frames %d\n", name.c_str(), frame, img.w, img.h, img.originX, img.originY, m.frameCount(id));
    }
}

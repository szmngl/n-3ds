// Minimal Flash (SWF) vector graphics player: shapes, morph shapes, sprite timelines,
// and an anti-aliased software rasterizer. Used to turn N's own vector art (read from
// the user's Nv2-PC.exe) into bitmaps at load time.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace swf {

struct Matrix {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;  // x' = a*x + c*y + tx ; y' = b*x + d*y + ty
    Matrix operator*(const Matrix& o) const;          // this applied after o
    void apply(float x, float y, float& ox, float& oy) const { ox = a * x + c * y + tx; oy = b * x + d * y + ty; }
    static Matrix scale(float sx, float sy) { Matrix m; m.a = sx; m.d = sy; return m; }
    static Matrix translate(float x, float y) { Matrix m; m.tx = x; m.ty = y; return m; }
    static Matrix rotate(float r);
};

struct CXForm {
    float mr = 1, mg = 1, mb = 1, ma = 1, ar = 0, ag = 0, ab = 0, aa = 0;  // add terms in 0..255
    CXForm operator*(const CXForm& o) const;  // this applied after o
};

struct Rect { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool empty = true; void add(float x, float y); void add(const Rect& r); };

struct Placement {
    int depth = 0, charId = 0, ratio = 0, clipDepth = 0;
    Matrix m;
    CXForm cx;
    bool hasCx = false;
    std::string name;  // instance name (PlaceObject2 HasName)
};

struct Image {
    int w = 0, h = 0;
    float originX = 0, originY = 0;  // pixel position of the symbol's (0,0)
    std::vector<uint8_t> rgba;       // straight (non-premultiplied) RGBA
};

class Movie {
  public:
    // Takes the raw SWF bytes (uncompressed FWS). Returns false if not a usable SWF.
    bool load(std::vector<uint8_t>&& swfBytes);
    int symbol(const std::string& className) const;  // SymbolClass lookup, -1 if missing
    int frameCount(int charId) const;
    int labelFrame(int charId, const std::string& label) const;  // 0-based, -1 if missing
    const std::vector<std::pair<int, std::string>>* labels(int charId) const;
    // Bounds (pixels) of a character's frame after the matrix
    Rect bounds(int charId, int frame, const Matrix& m);
    // Render a character's frame into a new image; m maps symbol pixels to output pixels
    // (e.g. Matrix::scale(0.2, 0.2) for the ninja). Padding in pixels around the bounds.
    Image render(int charId, int frame, const Matrix& m, const CXForm& cx = CXForm(), int pad = 1);
    const std::vector<Placement>& displayList(int charId, int frame);
    float frameRate = 60;

    struct Shape;  // parsed shape (public so the rasterizer helpers can use it)

  private:
    struct Tag { int code; size_t off, len; };
    std::vector<uint8_t> data;
    std::map<int, Tag> chars;
    std::map<std::string, int> symbols;
    struct Timeline { std::vector<std::vector<Placement>> frames; std::vector<std::pair<int, std::string>> labels; };
    std::map<int, Timeline> timelines;
    std::map<int, Shape*> shapes;
    Timeline* timeline(int charId);
    Shape* shape(int charId, int ratio);
    void draw(class Raster& r, int charId, int frame, const Matrix& m, const CXForm& cx, int ratio, int depthLevel);
    void collectBounds(Rect& out, int charId, int frame, const Matrix& m, int ratio, int depthLevel);
};

}  // namespace swf

#include "decoder/canvas_size.h"

namespace mcoimg {
CanvasSize ReadCanvasSize(BitReader& r) {
    unsigned w, h;
    switch (r.ReadBits(2)) {
    case 0: w = r.ReadBits(6) + 1; h = w; break;
    case 1:
        w = r.ReadBits(5) + 1; h = r.ReadBits(5) + 1;
        if (w == h) throw DecodeError("Non-canonical small square");
        break;
    case 2:
        w = r.ReadBits(6) + 1; h = r.ReadBits(6) + 1;
        if (w == h || (w <= 32 && h <= 32)) throw DecodeError("Non-canonical medium dimensions");
        break;
    default:
        if (r.ReadBits(1) == 0) {
            w = r.ReadBits(8) + 1; h = w;
            if (w <= 64) throw DecodeError("Non-canonical extended square");
        } else {
            w = r.ReadBits(8) + 1; h = r.ReadBits(8) + 1;
            if (w == h || (w <= 64 && h <= 64)) throw DecodeError("Non-canonical extended dimensions");
        }
    }
    return {w, h};
}
}

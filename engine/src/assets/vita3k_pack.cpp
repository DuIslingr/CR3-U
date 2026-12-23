#include "assets/vita3k_pack.hpp"

#include "assets/dds.hpp"
#include "assets/hd_texture.hpp"
#include "assets/mvgl.hpp"
#include "platform/atomic_file.hpp"

#include <SDL3/SDL.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

// (The float arithmetic below must stay NumPy's, one rounding an operation: this file is built without
// floating-point contraction - CMakeLists.txt - and never with fast-math)

namespace cr3::vita3k {

namespace {

// tools/vita3k_pack.py's defaults (its --help): what it was tuned with on a real pack
constexpr double kThreshold = 20.0, kTie = 1.5, kTieAbs = 1.0, kRelative = 0.9, kDecisive = 0.75, kDup = 3.0;
constexpr double kMaxScale = 32.0, kAspect = 0.02, kCoarse = 24.0, kCoarseWindow = 12.0;
constexpr int kCandidates = 24, kFp = 8, kDupSide = 32, kPngLevel = 6;
constexpr const char* kConverter = "cr3view vita3k 1"; // (in the state's key: a converter that decides otherwise converts again)

// ------------------------------------------------------------------ Pillow's pixels

inline uint8_t mulDiv255(unsigned a, unsigned b) {
    const unsigned t = a * b + 128;
    return uint8_t(((t >> 8) + t) >> 8);
}
inline void premulPx(const uint8_t* s, uint8_t* o) {
    const unsigned a = s[3];
    o[0] = mulDiv255(s[0], a), o[1] = mulDiv255(s[1], a), o[2] = mulDiv255(s[2], a), o[3] = uint8_t(a);
}
inline void unpremulPx(uint8_t* p) {
    const int a = p[3];
    if (a == 255 || a == 0) return;
    for (int c = 0; c < 3; ++c) p[c] = uint8_t(std::min(255, 255 * p[c] / a));
}
// "RGB" -> "L" (ITU-R 601-2, Pillow's fixed point)
inline uint8_t luma(const uint8_t* p) { return uint8_t((p[0] * 19595u + p[1] * 38470u + p[2] * 7471u + 0x8000u) >> 16); }

// ---- Image.resize: two passes (across, then down), each output an 8-bit rounding of the filter's sum (Resample.c)
constexpr int kPrecision = 32 - 8 - 2;

struct Kernel {
    int ksize = 0;
    std::vector<int> bounds; // (first, count) an output
    std::vector<int32_t> k;
};

double boxFilter(double x) { return x > -0.5 && x <= 0.5 ? 1.0 : 0.0; }
double sinc(double x) {
    if (x == 0.0) return 1.0;
    x = x * 3.14159265358979323846;
    return std::sin(x) / x;
}
double lanczosFilter(double x) { return -3.0 <= x && x < 3.0 ? sinc(x) * sinc(x / 3) : 0.0; }

Kernel kernel(int inSize, int outSize, bool lanczos) {
    Kernel kn;
    const double scale = double(float(inSize)) / outSize;
    const double filterscale = scale < 1.0 ? 1.0 : scale;
    const double support = (lanczos ? 3.0 : 0.5) * filterscale;
    kn.ksize = int(std::ceil(support)) * 2 + 1;
    std::vector<double> kk(size_t(outSize) * size_t(kn.ksize), 0.0);
    kn.bounds.resize(size_t(outSize) * 2);
    for (int xx = 0; xx < outSize; ++xx) {
        const double center = 0.0 + (xx + 0.5) * scale;
        double ww = 0.0;
        const double ss = 1.0 / filterscale;
        int xmin = int(center - support + 0.5);
        if (xmin < 0) xmin = 0;
        int xmax = int(center + support + 0.5);
        if (xmax > inSize) xmax = inSize;
        xmax -= xmin;
        double* k = &kk[size_t(xx) * size_t(kn.ksize)];
        for (int x = 0; x < xmax; ++x) {
            const double t = (double(x + xmin) - center + 0.5) * ss;
            const double w = lanczos ? lanczosFilter(t) : boxFilter(t);
            k[x] = w;
            ww += w;
        }
        for (int x = 0; x < xmax; ++x)
            if (ww != 0.0) k[x] /= ww;
        kn.bounds[size_t(xx) * 2] = xmin, kn.bounds[size_t(xx) * 2 + 1] = xmax;
    }
    kn.k.resize(kk.size());
    for (size_t i = 0; i < kk.size(); ++i)
        kn.k[i] = kk[i] < 0 ? int32_t(-0.5 + kk[i] * (1 << kPrecision)) : int32_t(0.5 + kk[i] * (1 << kPrecision));
    return kn;
}

inline uint8_t clip8(int32_t in) {
    if (in >= (1 << kPrecision << 8)) return 255;
    if (in <= 0) return 0;
    return uint8_t(in >> kPrecision);
}

// one output row across: `line` (w pixels) through the horizontal kernel into `o` (ow pixels)
inline void across(const Kernel& kh, int ow, const uint8_t* line, uint8_t* o) {
    for (int xx = 0; xx < ow; ++xx) {
        const int xmin = kh.bounds[size_t(xx) * 2], xmax = kh.bounds[size_t(xx) * 2 + 1];
        const int32_t* k = &kh.k[size_t(xx) * size_t(kh.ksize)];
        int32_t s0 = 1 << (kPrecision - 1), s1 = s0, s2 = s0, s3 = s0;
        const uint8_t* p = &line[size_t(xmin) * 4];
        for (int x = 0; x < xmax; ++x, p += 4) s0 += p[0] * k[x], s1 += p[1] * k[x], s2 += p[2] * k[x], s3 += p[3] * k[x];
        o[xx * 4] = clip8(s0), o[xx * 4 + 1] = clip8(s1), o[xx * 4 + 2] = clip8(s2), o[xx * 4 + 3] = clip8(s3);
    }
}
// the output's rows down: `src` (rows of `stride` bytes, bounds from its first) through the vertical kernel into `out`
inline void down(const Kernel& kv, int oh, const uint8_t* src, size_t stride, uint8_t* out) {
    for (int yy = 0; yy < oh; ++yy) {
        const int ymin = kv.bounds[size_t(yy) * 2], ymax = kv.bounds[size_t(yy) * 2 + 1];
        const int32_t* k = &kv.k[size_t(yy) * size_t(kv.ksize)];
        uint8_t* o = &out[size_t(yy) * stride];
        for (size_t xc = 0; xc < stride; ++xc) {
            int32_t s = 1 << (kPrecision - 1);
            const uint8_t* p = &src[size_t(ymin) * stride + xc];
            for (int y = 0; y < ymax; ++y, p += stride) s += *p * k[y];
            o[xc] = clip8(s);
        }
    }
}

// `row(y, out)` fills the input's row y (w pixels, 4 channels): a view of a picture made as it is read. Pillow's
// two passes in its order: across first, unless the height shrinks by more than twice what the width does
// (ImagingResampleInner) - the order changes the result's rounding
template <class Row>
std::vector<uint8_t> resample(const Row& row, int w, int h, int ow, int oh, bool lanczos) {
    std::vector<uint8_t> out(size_t(ow) * size_t(oh) * 4);
    if (ow == w && oh == h) { // (Pillow: a copy)
        for (int y = 0; y < h; ++y) row(y, &out[size_t(y) * size_t(w) * 4]);
        return out;
    }
    const bool needAcross = ow != w, needDown = oh != h;
    const bool acrossFirst = !(h - oh > 0 && h - oh > (w - ow) * 2);
    Kernel kv = kernel(h, oh, lanczos);
    // (the rows the vertical pass uses, alone)
    const int yFirst = kv.bounds[0], yLast = kv.bounds[size_t(oh - 1) * 2] + kv.bounds[size_t(oh - 1) * 2 + 1];
    for (int i = 0; i < oh; ++i) kv.bounds[size_t(i) * 2] -= yFirst;
    const int rows = yLast - yFirst;
    if (acrossFirst) {
        const int tw = needAcross ? ow : w;
        std::vector<uint8_t> temp(size_t(tw) * size_t(rows) * 4);
        if (needAcross) {
            const Kernel kh = kernel(w, ow, lanczos);
            std::vector<uint8_t> line(size_t(w) * 4);
            for (int y = yFirst; y < yLast; ++y) {
                row(y, line.data());
                across(kh, ow, line.data(), &temp[size_t(y - yFirst) * size_t(ow) * 4]);
            }
            if (!needDown) return temp;
        } else
            for (int y = yFirst; y < yLast; ++y) row(y, &temp[size_t(y - yFirst) * size_t(w) * 4]);
        down(kv, oh, temp.data(), size_t(tw) * 4, out.data());
        return out;
    }
    // (down first: the height shrinks)
    std::vector<uint8_t> in(size_t(w) * size_t(rows) * 4);
    for (int y = yFirst; y < yLast; ++y) row(y, &in[size_t(y - yFirst) * size_t(w) * 4]);
    if (!needAcross) {
        down(kv, oh, in.data(), size_t(w) * 4, out.data());
        return out;
    }
    std::vector<uint8_t> temp(size_t(w) * size_t(oh) * 4);
    down(kv, oh, in.data(), size_t(w) * 4, temp.data());
    in = std::vector<uint8_t>();
    const Kernel kh = kernel(w, ow, lanczos);
    for (int y = 0; y < oh; ++y) across(kh, ow, &temp[size_t(y) * size_t(w) * 4], &out[size_t(y) * size_t(ow) * 4]);
    return out;
}

std::vector<uint8_t> resizeView(const uint8_t* rgba, int w, int h, int ow, int oh, bool lanczos) {
    return resample([&](int y, uint8_t* o) { std::memcpy(o, rgba + size_t(y) * size_t(w) * 4, size_t(w) * 4); }, w, h, ow, oh, lanczos);
}

// ------------------------------------------------------------------ NumPy's float32 sums

// a block of at most 128 (pairwise_sum's leaf: eight running sums, then the rest)
float leafSum(const float* a, size_t n) {
    if (n < 8) {
        float r = 0.f;
        for (size_t i = 0; i < n; ++i) r += a[i];
        return r;
    }
    float r[8];
    for (int j = 0; j < 8; ++j) r[j] = a[j];
    size_t i = 8;
    for (; i < n - n % 8; i += 8)
        for (int j = 0; j < 8; ++j) r[j] += a[i + size_t(j)];
    float res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
    for (; i < n; ++i) res += a[i];
    return res;
}

// `fill(i0, n, out)`: the elements i0 .. i0 + n (n <= 128)
template <class Fill>
float pairwise(const Fill& fill, size_t i0, size_t n) {
    if (n <= 128) {
        float b[128];
        fill(i0, n, b);
        return leafSum(b, n);
    }
    size_t n2 = n / 2;
    n2 -= n2 % 8;
    return pairwise(fill, i0, n2) + pairwise(fill, i0 + n2, n - n2);
}

// np.mean's last step: the float32 sum over the count, rounded once to float32
inline float meanOf(float sum, size_t n) { return float(double(sum) / double(n)); }

// Python's round(x, 3): the decimal nearest, as the tool keeps its scores
double round3(double x) {
    char s[64];
    std::snprintf(s, sizeof s, "%.3f", x);
    return std::strtod(s, nullptr);
}

// the RMS error of `down` (its rows the other way up if `flip`) against `e`: np.sqrt(np.mean((down - e) ** 2))
float rmse(const uint8_t* down, const uint8_t* e, int w, int h, bool flip) {
    const size_t rowLen = size_t(w) * 4, n = rowLen * size_t(h);
    const auto fill = [&](size_t i0, size_t cnt, float* b) {
        size_t y = i0 / rowLen, x = i0 % rowLen;
        const uint8_t* dr = down + (flip ? size_t(h) - 1 - y : y) * rowLen;
        const uint8_t* er = e + y * rowLen;
        for (size_t k = 0; k < cnt; ++k) {
            const float d = float(int(dr[x]) - int(er[x]));
            b[k] = d * d;
            if (++x == rowLen && ++y < size_t(h)) x = 0, dr = down + (flip ? size_t(h) - 1 - y : y) * rowLen, er = e + y * rowLen;
        }
    };
    return std::sqrt(meanOf(0.f + pairwise(fill, 0, n), n));
}

// the worst RMS error of a 16 x 16 grid's cell (the tool's peak)
float peak(const uint8_t* down, const uint8_t* e, int w, int h, bool flip) {
    const int gy = std::min(16, h), gx = std::min(16, w), bh = h / gy, bw = w / gx;
    const size_t rowLen = size_t(w) * 4, seg = size_t(bw) * 4;
    float worst = -1.f;
    for (int cy = 0; cy < gy; ++cy)
        for (int cx = 0; cx < gx; ++cx) {
            float acc = 0.f;
            for (int r = 0; r < bh; ++r) {
                const size_t y = size_t(cy) * size_t(bh) + size_t(r);
                const uint8_t* dr = down + (flip ? size_t(h) - 1 - y : y) * rowLen + size_t(cx) * seg;
                const uint8_t* er = e + y * rowLen + size_t(cx) * seg;
                const auto fill = [&](size_t i0, size_t cnt, float* b) {
                    for (size_t k = 0; k < cnt; ++k) {
                        const float d = float(int(dr[i0 + k]) - int(er[i0 + k]));
                        b[k] = d * d;
                    }
                };
                acc = acc + pairwise(fill, 0, seg);
            }
            worst = std::max(worst, meanOf(acc, size_t(bh) * seg));
        }
    return std::sqrt(worst);
}

// (the error against a, against b) over the pixels where a and b differ (by more than 24 in a channel); false if
// fewer than 8 do. `down`'s rows the other way up if `flip`
bool whereTheyDiffer(const uint8_t* down, bool flip, const uint8_t* a, const uint8_t* b, int w, int h, float& ra, float& rb) {
    std::vector<uint32_t> sel;
    const size_t px = size_t(w) * size_t(h);
    for (size_t i = 0; i < px; ++i) {
        int m = 0;
        for (int c = 0; c < 4; ++c) m = std::max(m, std::abs(int(a[i * 4 + size_t(c)]) - int(b[i * 4 + size_t(c)])));
        if (m > 24) sel.push_back(uint32_t(i));
    }
    if (sel.size() < 8) return false;
    const auto at = [&](size_t i) { // (`down`'s pixel i, its rows as asked)
        if (!flip) return down + i * 4;
        const size_t y = i / size_t(w), x = i % size_t(w);
        return down + ((size_t(h) - 1 - y) * size_t(w) + x) * 4;
    };
    const auto against = [&](const uint8_t* e) {
        const auto fill = [&](size_t i0, size_t cnt, float* o) {
            for (size_t k = 0; k < cnt; ++k) {
                const size_t j = i0 + k, p = sel[j / 4], c = j % 4;
                const float d = float(int(at(p)[c]) - int(e[p * 4 + c]));
                o[k] = d * d;
            }
        };
        return std::sqrt(meanOf(0.f + pairwise(fill, 0, sel.size() * 4), sel.size() * 4));
    };
    ra = against(a), rb = against(b);
    return true;
}

// float32 variance along axis 0 of an (n, channels) array (NumPy: the sums row by row)
template <int C, class Get>
std::array<float, C> variance0(size_t n, const Get& get) {
    std::array<float, C> sum{}, mean{}, sq{}, out{};
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < C; ++c) sum[size_t(c)] = sum[size_t(c)] + float(get(i, c));
    for (int c = 0; c < C; ++c) mean[size_t(c)] = meanOf(sum[size_t(c)], n);
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < C; ++c) {
            const float x = float(get(i, c)) - mean[size_t(c)];
            const float x2 = x * x;
            sq[size_t(c)] = sq[size_t(c)] + x2;
        }
    for (int c = 0; c < C; ++c) out[size_t(c)] = meanOf(sq[size_t(c)], n);
    return out;
}

// ------------------------------------------------------------------ JSON (the state and the written list)

struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    std::string text; // a string's value, a number's digits, "true" / "false"
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json* get(const std::string& k) const {
        for (const auto& [name, v] : members)
            if (name == k) return &v;
        return nullptr;
    }
};

class JsonReader {
public:
    JsonReader(const char* p, const char* end) : p_(p), end_(end) {}
    bool parse(Json& out) { return value(out, 0) && (space(), p_ == end_); }

private:
    const char* p_;
    const char* end_;
    void space() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_;
    }
    bool literal(const char* s) {
        const size_t n = std::strlen(s);
        if (size_t(end_ - p_) < n || std::memcmp(p_, s, n) != 0) return false;
        p_ += n;
        return true;
    }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) o += char(0xc0 | c >> 6), o += char(0x80 | (c & 0x3f));
        else if (c < 0x10000) o += char(0xe0 | c >> 12), o += char(0x80 | ((c >> 6) & 0x3f)), o += char(0x80 | (c & 0x3f));
        else o += char(0xf0 | c >> 18), o += char(0x80 | ((c >> 12) & 0x3f)), o += char(0x80 | ((c >> 6) & 0x3f)), o += char(0x80 | (c & 0x3f));
    }
    bool hex4(uint32_t& v) {
        if (end_ - p_ < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = *p_++;
            v = v * 16 + uint32_t(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99);
            if (v >= 0x10000) return false;
        }
        return true;
    }
    bool string(std::string& o) {
        if (p_ >= end_ || *p_ != '"') return false;
        ++p_;
        while (p_ < end_ && *p_ != '"') {
            if (*p_ != '\\') {
                o += *p_++;
                continue;
            }
            if (++p_ >= end_) return false;
            const char e = *p_++;
            switch (e) {
            case 'n': o += '\n'; break;
            case 't': o += '\t'; break;
            case 'r': o += '\r'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'u': {
                uint32_t c = 0;
                if (!hex4(c)) return false;
                if (c >= 0xd800 && c < 0xdc00 && end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') { // (a surrogate pair)
                    p_ += 2;
                    uint32_t lo = 0;
                    if (!hex4(lo) || lo < 0xdc00 || lo >= 0xe000) return false;
                    c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
                }
                utf8(o, c);
                break;
            }
            default: o += e; break;
            }
        }
        if (p_ >= end_) return false;
        ++p_;
        return true;
    }
    bool value(Json& out, int depth) {
        if (depth > 32) return false;
        space();
        if (p_ >= end_) return false;
        const char c = *p_;
        if (c == '{') {
            out.kind = Json::Object;
            ++p_;
            space();
            if (p_ < end_ && *p_ == '}') return ++p_, true;
            for (;;) {
                space();
                std::string k;
                if (!string(k)) return false;
                space();
                if (p_ >= end_ || *p_++ != ':') return false;
                out.members.emplace_back(std::move(k), Json());
                if (!value(out.members.back().second, depth + 1)) return false;
                space();
                if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                if (p_ < end_ && *p_ == '}') return ++p_, true;
                return false;
            }
        }
        if (c == '[') {
            out.kind = Json::Array;
            ++p_;
            space();
            if (p_ < end_ && *p_ == ']') return ++p_, true;
            for (;;) {
                out.items.emplace_back();
                if (!value(out.items.back(), depth + 1)) return false;
                space();
                if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                if (p_ < end_ && *p_ == ']') return ++p_, true;
                return false;
            }
        }
        if (c == '"') return out.kind = Json::String, string(out.text);
        if (literal("true")) return out.kind = Json::Bool, out.text = "true", true;
        if (literal("false")) return out.kind = Json::Bool, out.text = "false", true;
        if (literal("null")) return out.kind = Json::Null, true;
        const char* s = p_;
        while (p_ < end_ && (std::isdigit(static_cast<unsigned char>(*p_)) || *p_ == '-' || *p_ == '+' || *p_ == '.' || *p_ == 'e' || *p_ == 'E')) ++p_;
        if (p_ == s) return false;
        out.kind = Json::Number, out.text.assign(s, p_);
        return true;
    }
};

bool readJson(const std::string& path, Json& out) {
    size_t n = 0;
    void* data = SDL_LoadFile(path.c_str(), &n);
    if (!data) return false;
    const bool ok = n < (size_t(64) << 20) && JsonReader(static_cast<const char*>(data), static_cast<const char*>(data) + n).parse(out);
    SDL_free(data);
    return ok;
}

std::string jsonString(const std::string& s) {
    std::string o = "\"";
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') o += '\\', o += ch;
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else
            o += ch;
    }
    return o + "\"";
}

// ------------------------------------------------------------------ files

std::filesystem::path fsPath(const std::string& utf8) { return std::filesystem::u8path(utf8); }
std::string utf8Of(const std::filesystem::path& p) {
    const auto u = p.generic_u8string(); // (std::string, or C++20's std::u8string)
    return std::string(u.begin(), u.end());
}
std::string withSlash(std::string d) {
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
    return d;
}

struct Stamp {
    int64_t size = -1, mtimeNs = -1; // (-1, -1: none)
    bool operator==(const Stamp& o) const { return size == o.size && mtimeNs == o.mtimeNs; }
    bool none() const { return size < 0; }
};

bool stampOf(const std::string& path, Stamp& s) {
    SDL_PathInfo info{};
    if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE) return false;
    s.size = int64_t(info.size), s.mtimeNs = int64_t(info.modify_time);
    return true;
}

// a PNG, 8-bit RGBA: each row's filter the one with the least sum of absolute values (libpng's way), zlib's deflate
bool encodePng(const uint8_t* rgba, int w, int h, std::vector<uint8_t>& out) {
    out.clear();
    const auto be32 = [&](uint32_t v) {
        for (int i = 3; i >= 0; --i) out.push_back(uint8_t(v >> (8 * i)));
    };
    const auto chunk = [&](const char* type, const uint8_t* data, size_t n) {
        be32(uint32_t(n));
        const size_t at = out.size();
        out.insert(out.end(), type, type + 4);
        if (n) out.insert(out.end(), data, data + n);
        be32(uint32_t(crc32(0, out.data() + at, uInt(n + 4))));
    };
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    out.insert(out.end(), sig, sig + 8);
    uint8_t ihdr[13] = {uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w), uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h), 8, 6, 0, 0, 0};
    chunk("IHDR", ihdr, 13);
    z_stream z{};
    if (deflateInit(&z, kPngLevel) != Z_OK) return false;
    // (let go however it ends - an allocation below can throw)
    const std::unique_ptr<z_stream, int (*)(z_stream*)> zEnd(&z, [](z_stream* s) { return deflateEnd(s); });
    const size_t rowLen = size_t(w) * 4;
    std::vector<uint8_t> cand(5 * (rowLen + 1)), zero(rowLen, 0), idat;
    std::vector<uint8_t> buf(size_t(1) << 18);
    bool ok = true;
    const auto pump = [&](const uint8_t* data, size_t n, int flush) {
        z.next_in = const_cast<Bytef*>(data);
        z.avail_in = uInt(n);
        do {
            z.next_out = buf.data();
            z.avail_out = uInt(buf.size());
            const int r = deflate(&z, flush);
            if (r == Z_STREAM_ERROR) return false;
            idat.insert(idat.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
        } while (z.avail_out == 0);
        return true;
    };
    for (int y = 0; y < h && ok; ++y) {
        const uint8_t* cur = rgba + size_t(y) * rowLen;
        const uint8_t* up = y ? cur - rowLen : zero.data();
        size_t best = 0;
        uint64_t bestCost = ~uint64_t(0);
        for (int f = 0; f < 5; ++f) {
            uint8_t* o = &cand[size_t(f) * (rowLen + 1)];
            o[0] = uint8_t(f);
            uint64_t cost = 0;
            for (size_t i = 0; i < rowLen; ++i) {
                const int a = i >= 4 ? cur[i - 4] : 0, b = up[i], c = i >= 4 ? up[i - 4] : 0;
                int pred = 0;
                if (f == 1) pred = a;
                else if (f == 2) pred = b;
                else if (f == 3) pred = (a + b) / 2;
                else if (f == 4) {
                    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    pred = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                }
                const uint8_t v = uint8_t(cur[i] - pred);
                o[i + 1] = v;
                cost += uint64_t(v < 128 ? v : 256 - v);
            }
            if (cost < bestCost) bestCost = cost, best = size_t(f);
        }
        ok = pump(&cand[best * (rowLen + 1)], rowLen + 1, Z_NO_FLUSH);
        // (IDAT chunks of about 1 MB as the stream grows: the whole stream never held twice)
        while (ok && idat.size() >= (size_t(1) << 20)) {
            chunk("IDAT", idat.data(), size_t(1) << 20);
            idat.erase(idat.begin(), idat.begin() + (std::ptrdiff_t(1) << 20));
        }
    }
    ok = ok && pump(nullptr, 0, Z_FINISH);
    if (!ok) return false;
    if (!idat.empty()) chunk("IDAT", idat.data(), idat.size());
    chunk("IEND", nullptr, 0);
    return true;
}

// the whole file written and closed (a picture's <name>.png.part: renamed over its name once its stamp is recorded)
bool writeWhole(const std::string& path, const std::vector<uint8_t>& data, std::string* why) {
    SDL_IOStream* f = SDL_IOFromFile(path.c_str(), "wb");
    if (!f) return *why = SDL_GetError(), false;
    bool ok = SDL_WriteIO(f, data.data(), data.size()) == data.size() && SDL_FlushIO(f);
    if (!ok) *why = SDL_GetError();
    if (!SDL_CloseIO(f) && ok) ok = false, *why = SDL_GetError();
    if (!ok) SDL_RemovePath(path.c_str());
    return ok;
}

// a pack's loose file read whole; false and why - `retry` where reading it again may do (it couldn't be opened or read
// now), not where it is no pack's picture (too large)
bool readPackFile(const std::string& path, std::vector<uint8_t>& out, std::string& why, bool& retry) {
    retry = false;
    const std::unique_ptr<SDL_IOStream, bool (*)(SDL_IOStream*)> f(SDL_IOFromFile(path.c_str(), "rb"), &SDL_CloseIO);
    if (!f) return retry = true, why = "can't be opened", false;
    const Sint64 n = SDL_GetIOSize(f.get());
    if (n < 0) return retry = true, why = "can't be read", false;
    // (the size first: a file far over the largest picture's - 8192 x 8192, 4 bytes a pixel - is no pack's)
    if (uint64_t(n) > kDdsMaxPixels * 4 + 4096) return why = "too large", false;
    out.resize(size_t(n));
    if (SDL_ReadIO(f.get(), out.data(), out.size()) != out.size()) return retry = true, why = "can't be read", false;
    return true;
}

bool isHashName(const std::string& n) {
    if (n.size() != 16) return false;
    for (const char c : n)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

// ------------------------------------------------------------------ the converter

struct Export {
    size_t src = 0; // the original's index
    uint64_t hash = 0;
    std::string name;
    int w = 0, h = 0;
    bool alpha = false;
    double stdev = 0;                   // its contrast: each channel's spread, RMS like the scores
    std::array<uint8_t, kFp * kFp * 4> fp{}; // boxed to (min(w, 8), min(h, 8)), premultiplied
};

struct Cand {
    int exp = 0, w = 0, h = 0;
    bool mask = false;
    double fp = 0;
    double score[2] = {0, 0}, peak[2] = {0, 0}, straight[2] = {0, 0}; // [0] as is, [1] the rows the other way up
    bool premul[2] = {false, false};
    int beaten[2] = {-1, -1}; // (the export it lost to, where look-alikes differ)
};

struct PackResult {
    bool read = false;
    std::string error;
    int W = 0, H = 0;
    bool single = false;
    std::array<uint8_t, kDupSide * kDupSide * 4> dup{};
    std::vector<Cand> cands;
};

struct Decision {
    enum Status { Unmatched, Matched, Rivals, Ambiguous } status = Unmatched;
    int pack = -1, cand = -1;
    double score = 0;
    std::vector<int> dups;
    struct Entry {
        double s;
        int pack, cand;
    };
    std::vector<Entry> cands;
    std::vector<std::pair<double, int>> rivals; // (score, pack)
    bool hasSecond = false, settled = false, same = false;
    std::pair<double, int> second{0, -1};
};

// a picture's pixels: the original's upright (as its PNG), premultiplied - shared by the workers, the least recent
// dropped past the budget
class PixelCache {
public:
    using Pixels = std::shared_ptr<const std::vector<uint8_t>>;
    explicit PixelCache(size_t budget) : budget_(budget) {}
    template <class Load>
    Pixels get(int key, const Load& load) {
        {
            std::lock_guard<std::mutex> l(m_);
            auto it = map_.find(key);
            if (it != map_.end()) {
                lru_.splice(lru_.begin(), lru_, it->second.second);
                return it->second.first;
            }
        }
        Pixels p = load();
        if (!p) return p;
        std::lock_guard<std::mutex> l(m_);
        if (map_.count(key)) return map_[key].first;
        lru_.push_front(key);
        map_[key] = {p, lru_.begin()};
        bytes_ += p->size();
        while (bytes_ > budget_ && lru_.size() > 1) {
            const int old = lru_.back();
            lru_.pop_back();
            bytes_ -= map_[old].first->size();
            map_.erase(old);
        }
        return p;
    }

private:
    std::mutex m_;
    std::list<int> lru_;
    std::unordered_map<int, std::pair<Pixels, std::list<int>::iterator>> map_;
    size_t bytes_ = 0, budget_;
};

// a pack file decoded: its views as the comparisons read them
struct PackPicture {
    DdsPicture pic;
    bool opaque = true, alphaMask = false; // (alphaMask: its mask from alpha - some pixel's under 250 -, else brightness)
    void prepare() {
        int lo = 255;
        for (size_t i = 3; i < pic.rgba.size(); i += 4) lo = std::min(lo, int(pic.rgba[i]));
        opaque = lo >= 255, alphaMask = lo < 250;
    }
    enum View { Picture, Raw, Mask }; // (Picture: premultiplied; Raw: its bytes read as premultiplied already; Mask: (0, 0, 0, its mask))
    void row(View v, int y, uint8_t* o) const {
        const uint8_t* s = &pic.rgba[size_t(y) * size_t(pic.width) * 4];
        const int w = pic.width;
        if (v == Raw) std::memcpy(o, s, size_t(w) * 4);
        else if (v == Picture)
            for (int x = 0; x < w; ++x) premulPx(s + x * 4, o + x * 4);
        else
            for (int x = 0; x < w; ++x, s += 4, o += 4) o[0] = o[1] = o[2] = 0, o[3] = pic.oneChannel ? s[3] : alphaMask ? s[3] : luma(s);
    }
    std::vector<uint8_t> box(View v, int ow, int oh) const {
        return resample([&](int y, uint8_t* o) { row(v, y, o); }, pic.width, pic.height, ow, oh, false);
    }
    // could it be a U8 mask's upscale: one channel, grey, or one colour where it shows
    bool maskish() const {
        if (pic.oneChannel) return true;
        // (Pillow's RGBA resize: premultiplied, resized, divided back out - one already 32 x 32 copied as it is)
        std::vector<uint8_t> t;
        if (pic.width == 32 && pic.height == 32) t = pic.rgba;
        else {
            t = resample([&](int y, uint8_t* o) { row(Picture, y, o); }, pic.width, pic.height, 32, 32, false);
            unpremultiply(t.data(), 32 * 32);
        }
        int64_t grey = 0;
        for (size_t i = 0; i < 32 * 32; ++i) grey += std::abs(int(t[i * 4]) - int(t[i * 4 + 1])) + std::abs(int(t[i * 4 + 1]) - int(t[i * 4 + 2]));
        if (grey < 4 * 32 * 32) return true;
        std::vector<size_t> seen;
        for (size_t i = 0; i < 32 * 32; ++i)
            if (t[i * 4 + 3] > 16) seen.push_back(i);
        if (seen.empty()) return false;
        const auto var = variance0<3>(seen.size(), [&](size_t i, int c) { return t[seen[i] * 4 + size_t(c)]; });
        float worst = 0;
        for (const float v : var) worst = std::max(worst, std::sqrt(v));
        return worst < 4.f;
    }
};

// fn(i) for i in [0, count) on the workers; the calling thread reports (tick(done)) every 50 ms. False: cancelled
bool runAll(size_t count, int threads, const std::function<void(size_t)>& fn, const std::function<bool(size_t)>& tick) {
    std::atomic<size_t> next{0}, done{0};
    std::atomic<bool> stop{false};
    const auto work = [&] {
        for (;;) {
            if (stop) return;
            const size_t i = next++;
            if (i >= count) return;
            fn(i);
            ++done;
        }
    };
    std::vector<std::thread> pool;
    const size_t n = std::min(count, size_t(std::max(threads, 1)));
    for (size_t k = 0; k < n; ++k) pool.emplace_back(work);
    bool go = true;
    while (done < count) {
        if (!tick(done)) {
            go = false, stop = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    for (std::thread& t : pool) t.join();
    if (go) tick(done);
    return go;
}

std::string sizeText(int w, int h) { return std::to_string(w) + "x" + std::to_string(h); }
std::string fixed3(double v) {
    char s[48];
    std::snprintf(s, sizeof s, "%.3f", v);
    return s;
}
std::string fixed2(double v) {
    char s[48];
    std::snprintf(s, sizeof s, "%.2f", v);
    return s;
}
std::string num17(double v) {
    char s[48];
    std::snprintf(s, sizeof s, "%.17g", v);
    return s;
}
std::string csvField(const std::string& s) {
    if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
    std::string o = "\"";
    for (const char c : s) o += c == '"' ? std::string("\"\"") : std::string(1, c);
    return o + "\"";
}

bool isFolder(const std::string& p) {
    std::error_code ec;
    return std::filesystem::is_directory(fsPath(p), ec);
}

class Converter {
public:
    Converter(const std::string& packDir, const std::string& outDir, const Originals& originals, const Options& options,
              const std::function<bool(const Progress&)>& progress, Summary& summary)
        : packDir_(isFolder(packDir) ? withSlash(packDir) : packDir), out_(withSlash(outDir)), originals_(originals), options_(options), progress_(progress), sum_(summary),
          cache_(options.cacheBytes ? options.cacheBytes : defaultCache()) {}

    Outcome run(const std::vector<PackFile>& files, const std::string& key);

private:
    // a pack file: loose (source -1, root_ + rel) or an archive's (archives_[source]'s entry)
    struct Item {
        std::string rel;
        int source = -1;
        size_t entry = 0;
    };
    struct Archive {
        std::string path, name; // (name: as listed, the pack's folder's)
        std::unique_ptr<ArchiveReader> reader;
        std::vector<ArchiveEntry> entries;
    };
    // fn(p, its picture - or null and why it can't be read) for each pack file of `which`, on the workers: the loose
    // ones as they come, an archive's in its order (read ahead on a thread of its own, at most queueBytes_). The
    // calling thread ticks every 50 ms (tick(the files done so far)). False: cancelled - or an archive couldn't be read
    // through (fatal_)
    using PackFn = std::function<void(int p, DdsPicture* pic, const std::string& error)>;
    bool forEachPack(const std::vector<int>& which, const PackFn& fn, const std::function<bool(size_t)>& tick);
    bool streamArchive(int source, const std::vector<int>& ps, const PackFn& fn, std::atomic<size_t>& done, const std::function<bool(size_t)>& tick);
    bool listItems(const std::vector<PackFile>& files);
    Outcome stopped() { return fatal_.empty() ? Outcome::Cancelled : (sum_.error = fatal_, Outcome::Failed); }

    std::string packDir_, root_, out_, fatal_;
    std::vector<Archive> archives_;
    size_t queueBytes_ = 0;
    const Originals& originals_;
    const Options& options_;
    const std::function<bool(const Progress&)>& progress_;
    Summary& sum_;
    PixelCache cache_;
    int threads_ = 1;
    std::vector<Item> files_;
    std::vector<Export> exports_;
    std::map<std::pair<int, int>, std::vector<int>> bySize_; // (w, h) -> exports
    std::vector<PackResult> results_;
    bool flip_ = false;
    int votes_[2] = {0, 0}; // (the row order's confident matches: as is, flipped)
    size_t keptOther_ = 0; // (of sum_.kept: another picture where one would go)
    int key_ = 0; // (flip_'s score: [1] the rows the other way up)
    std::vector<Decision> decisions_;
    size_t unreadableOriginals_ = 0;
    // (a picture - the pack's or the game's - that couldn't be read now but might be another time: out of memory, a
    // file that couldn't be opened. Its matches unknown, not absent: nothing an earlier run wrote removed, the state
    // not recorded - the next start tries again)
    std::atomic<size_t> unsure_{0};
    std::mutex unsureM_;
    std::string unsureWhy_;
    void unsure(const std::string& what) {
        if (unsure_++ == 0) {
            std::lock_guard<std::mutex> l(unsureM_);
            unsureWhy_ = what;
        }
    }
    size_t removeFailed_ = 0; // (pictures an earlier run wrote that couldn't be removed: still listed, the run a failure)

    static size_t defaultQueue() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        return size_t(96) << 20;
#else
        return size_t(384) << 20;
#endif
    }
    static size_t defaultCache() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        return size_t(64) << 20;
#else
        return size_t(256) << 20;
#endif
    }
    bool tick(Stage stage, size_t done, size_t total) {
        static const double from[] = {0.0, 0.1, 0.75, 0.8}, to[] = {0.1, 0.75, 0.8, 1.0};
        const int s = int(stage);
        Progress p;
        p.stage = stage, p.done = done, p.total = total;
        p.fraction = from[s] + (to[s] - from[s]) * (total ? double(done) / double(total) : 1.0);
        return !progress_ || progress_(p);
    }
    PixelCache::Pixels exportPixels(int e) {
        return cache_.get(e, [&]() -> PixelCache::Pixels {
            Image img;
            if (!originals_.decode(exports_[size_t(e)].src, img)) return nullptr;
            auto px = std::make_shared<std::vector<uint8_t>>(std::move(img.rgba));
            if (img.bottomUp) flipRows(*px, img.width, img.height);
            premultiply(px->data(), px->size() / 4);
            return px;
        });
    }
    static void flipRows(std::vector<uint8_t>& px, int w, int h) {
        const size_t row = size_t(w) * 4;
        for (int y = 0; y < h / 2; ++y)
            std::swap_ranges(px.begin() + std::ptrdiff_t(row * size_t(y)), px.begin() + std::ptrdiff_t(row * size_t(y + 1)),
                             px.begin() + std::ptrdiff_t(row * size_t(h - 1 - y)));
    }
    bool acceptable(double score, int e) const {
        const double sd = exports_[size_t(e)].stdev;
        if (sd < 1.0) return false; // (a flat fill: nothing to upscale, and every flat file would fit it)
        return score <= kThreshold && score <= kRelative * sd;
    }
    bool samePicture(int p, int q) const {
        int64_t s = 0;
        for (size_t i = 0; i < results_[size_t(p)].dup.size(); ++i) s += std::abs(int(results_[size_t(p)].dup[i]) - int(results_[size_t(q)].dup[i]));
        return double(float(s)) / double(results_[size_t(p)].dup.size()) < kDup;
    }
    std::vector<int> lookAlikes(const std::vector<Cand>& cands, int o) const;
    bool indexOriginals();
    void matchPack(size_t p, DdsPicture* pic, const std::string& error);
    void decide();
    bool settle();
    bool write(std::vector<std::string>& csvWritten);
    void logMatches(const std::string& path) const;
};

bool Converter::indexOriginals() {
    struct Seen {
        bool ok = false;
        uint64_t hash = 0;
        Export e;
    };
    std::vector<Seen> all(originals_.count);
    const bool go = runAll(
        originals_.count, threads_,
        [&](size_t i) {
            Image img;
            try {
                if (!originals_.decode(i, img) || img.width <= 0 || img.height <= 0 || img.rgba.size() < size_t(img.width) * size_t(img.height) * 4) return;
                Seen& s = all[i];
                s.hash = imageHash(img);
                if (img.bottomUp) flipRows(img.rgba, img.width, img.height);
                premultiply(img.rgba.data(), size_t(img.width) * size_t(img.height));
                Export& e = s.e;
                e.src = i, e.hash = s.hash, e.name = hashName(s.hash), e.w = img.width, e.h = img.height, e.alpha = img.alphaOnly;
                const int fw = std::min(e.w, kFp), fh = std::min(e.h, kFp);
                const std::vector<uint8_t> fp = resizeView(img.rgba.data(), e.w, e.h, fw, fh, false);
                std::copy(fp.begin(), fp.end(), e.fp.begin());
                // (its contrast: each channel's spread over the picture - not the spread between channels, which gives
                // a flat opaque fill, (0, 0, 0, 255), 110)
                const auto var = variance0<4>(size_t(e.w) * size_t(e.h), [&](size_t k, int c) { return img.rgba[k * 4 + size_t(c)]; });
                float m = 0.f;
                for (const float v : var) m += v;
                e.stdev = double(std::sqrt(meanOf(m, 4)));
                s.ok = true;
            } catch (const std::exception& ex) {
                all[i].ok = false;
                unsure(std::string("a picture of the game's: ") + ex.what());
            }
        },
        [&](size_t done) { return tick(Stage::Originals, done, originals_.count); });
    if (!go) return false;
    std::set<uint64_t> seen;
    for (Seen& s : all) {
        if (!s.ok) {
            ++unreadableOriginals_;
            continue;
        }
        if (!seen.insert(s.hash).second) continue; // (the same picture again: --export-textures writes it once)
        exports_.push_back(std::move(s.e));
    }
    for (size_t i = 0; i < exports_.size(); ++i) bySize_[{exports_[i].w, exports_[i].h}].push_back(int(i));
    sum_.originals = exports_.size();
    SDL_Log("vita3k pack: %zu pictures of the copy (%zu sizes)%s", exports_.size(), bySize_.size(),
            unreadableOriginals_ ? (", " + std::to_string(unreadableOriginals_) + " unreadable").c_str() : "");
    return true;
}

std::vector<int> Converter::lookAlikes(const std::vector<Cand>& cands, int o) const {
    std::vector<int> ok;
    double s1 = 0;
    for (size_t i = 0; i < cands.size(); ++i)
        if (acceptable(cands[i].score[o], cands[i].exp)) {
            if (ok.empty() || cands[i].score[o] < s1) s1 = cands[i].score[o];
            ok.push_back(int(i));
        }
    std::vector<int> tied;
    for (const int i : ok)
        if (cands[size_t(i)].score[o] <= s1 * kTie + kTieAbs) tied.push_back(i);
    std::stable_sort(tied.begin(), tied.end(), [&](int a, int b) { return cands[size_t(a)].score[o] < cands[size_t(b)].score[o]; });
    return tied;
}

void Converter::matchPack(size_t p, DdsPicture* pic, const std::string& error) {
    PackResult& res = results_[p];
    PackPicture pk;
    try {
        if (!pic) return (void)(res.error = error);
        pk.pic = std::move(*pic);
        pk.prepare();
        res.read = true;
        const int W = pk.pic.width, H = pk.pic.height;
        res.W = W, res.H = H, res.single = pk.pic.oneChannel;
        {
            const std::vector<uint8_t> d = pk.box(PackPicture::Picture, kDupSide, kDupSide);
            std::copy(d.begin(), d.end(), res.dup.begin());
        }
        // the sizes it could be an upscale of: one scale s >= 1 across and down (within --aspect), at most --max-scale
        std::vector<const std::pair<const std::pair<int, int>, std::vector<int>>*> sizes;
        for (const auto& entry : bySize_) {
            const std::pair<int, int>& wh = entry.first;
            const double sx = double(W) / wh.first, sy = double(H) / wh.second;
            if (sx < 0.999 || sy < 0.999 || std::max(sx, sy) > kMaxScale) continue;
            if (std::abs(sx - sy) > kAspect * std::max(sx, sy)) continue;
            sizes.push_back(&entry);
        }
        if (sizes.empty()) return;
        // coarse: the fingerprints, both row orders - each picture's best reading
        struct Coarse {
            float d;
            int exp;
        };
        std::vector<Coarse> coarse;
        std::map<std::tuple<int, int, int>, std::pair<std::vector<uint8_t>, std::vector<uint8_t>>> fps;
        const auto fingerprint = [&](int fw, int fh, PackPicture::View v) -> const std::pair<std::vector<uint8_t>, std::vector<uint8_t>>& {
            auto& f = fps[{fw, fh, int(v)}];
            if (f.first.empty()) {
                f.first = pk.box(v, fw, fh);
                f.second = f.first;
                flipRows(f.second, fw, fh);
            }
            return f;
        };
        for (const auto* size : sizes) {
            const int fw = std::min(size->first.first, kFp), fh = std::min(size->first.second, kFp), n = fw * fh * 4;
            for (const int e : size->second) {
                const Export& ex = exports_[size_t(e)];
                std::vector<PackPicture::View> views;
                if (ex.alpha) views = {PackPicture::Mask};
                else if (!pk.opaque) views = {PackPicture::Picture, PackPicture::Raw}; // (a see-through picture: both readings)
                else views = {PackPicture::Picture};
                float d = INFINITY;
                for (const PackPicture::View v : views) {
                    const auto& f = fingerprint(fw, fh, v);
                    int64_t a = 0, b = 0;
                    for (int i = 0; i < n; ++i) a += std::abs(int(ex.fp[size_t(i)]) - int(f.first[size_t(i)])), b += std::abs(int(ex.fp[size_t(i)]) - int(f.second[size_t(i)]));
                    d = std::min(d, std::min(float(double(float(a)) / n), float(double(float(b)) / n)));
                }
                if (d < kCoarse) coarse.push_back({d, e});
            }
        }
        std::sort(coarse.begin(), coarse.end(), [&](const Coarse& a, const Coarse& b) {
            if (a.d != b.d) return a.d < b.d;
            return exports_[size_t(a.exp)].name < exports_[size_t(b.exp)].name;
        });
        {
            const double best = coarse.empty() ? 0.0 : double(coarse[0].d);
            size_t keep = 0;
            while (keep < coarse.size() && double(coarse[keep].d) <= best + kCoarseWindow) ++keep;
            coarse.resize(std::min(keep, size_t(kCandidates)));
        }
        // fine: the full size, both row orders
        std::map<std::tuple<int, int, int>, std::vector<uint8_t>> downs;
        const auto boxed = [&](int w, int h, PackPicture::View v) -> const std::vector<uint8_t>& {
            auto& d = downs[{w, h, int(v)}];
            if (d.empty()) d = pk.box(v, w, h);
            return d;
        };
        std::map<int, PixelCache::Pixels> arrs;
        int maskish = -1;
        for (const Coarse& c : coarse) {
            const Export& ex = exports_[size_t(c.exp)];
            if (ex.alpha) {
                if (maskish < 0) maskish = pk.maskish() ? 1 : 0;
                if (!maskish) continue; // (a coloured picture is no U8 mask's upscale)
            }
            const std::vector<uint8_t>& down = boxed(ex.w, ex.h, ex.alpha ? PackPicture::Mask : PackPicture::Picture);
            const PixelCache::Pixels e = arrs[c.exp] = exportPixels(c.exp);
            if (!e) continue;
            Cand cd;
            cd.exp = c.exp, cd.w = ex.w, cd.h = ex.h, cd.mask = ex.alpha, cd.fp = round3(double(c.d));
            for (int o = 0; o < 2; ++o) {
                cd.score[o] = round3(double(rmse(down.data(), e->data(), ex.w, ex.h, o == 1)));
                cd.peak[o] = round3(double(peak(down.data(), e->data(), ex.w, ex.h, o == 1)));
            }
            if (!ex.alpha && !pk.opaque) {
                // the pack's colour already multiplied by its alpha (some of its files are): its bytes read as
                // premultiplied; the better reading counts, and is undone when written
                const std::vector<uint8_t>& pd = boxed(ex.w, ex.h, PackPicture::Raw);
                for (int o = 0; o < 2; ++o) {
                    const double sp = double(rmse(pd.data(), e->data(), ex.w, ex.h, o == 1));
                    if (sp < cd.score[o] * 0.9 - 0.25) {
                        cd.straight[o] = cd.score[o], cd.score[o] = round3(sp), cd.premul[o] = true;
                        cd.peak[o] = round3(double(peak(pd.data(), e->data(), ex.w, ex.h, o == 1)));
                    }
                }
            }
            res.cands.push_back(cd);
        }
        // look-alikes (a portrait's expressions, a title in two languages): of the exports this file matches about
        // equally, compared only where they differ from each other
        for (int o = 0; o < 2; ++o) {
            const std::vector<int> tied = lookAlikes(res.cands, o);
            if (tied.empty()) continue;
            const bool tiedPremul = res.cands[size_t(tied[0])].premul[o];
            const auto against = [&](Cand& ca, Cand& cb) {
                if (ca.w != cb.w || ca.h != cb.h || ca.mask != cb.mask) return; // (one picture at two sizes: a copy each)
                const std::vector<uint8_t>& down =
                    boxed(ca.w, ca.h, tiedPremul && !ca.mask ? PackPicture::Raw : ca.mask ? PackPicture::Mask : PackPicture::Picture);
                float ra = 0, rb = 0;
                if (!whereTheyDiffer(down.data(), o == 1, arrs[ca.exp]->data(), arrs[cb.exp]->data(), ca.w, ca.h, ra, rb)) return; // (the same picture)
                if (double(ra) <= kDecisive * double(rb)) {
                    if (cb.beaten[o] < 0) cb.beaten[o] = ca.exp;
                } else if (double(rb) <= kDecisive * double(ra)) {
                    if (ca.beaten[o] < 0) ca.beaten[o] = cb.exp;
                }
            };
            for (size_t k = 1; k < tied.size(); ++k) against(res.cands[size_t(tied[0])], res.cands[size_t(tied[k])]); // (every one against the closest...)
            std::vector<int> left;
            for (const int i : tied)
                if (res.cands[size_t(i)].beaten[o] < 0 && left.size() < 12) left.push_back(i);
            for (size_t i = 0; i < left.size(); ++i) // (...then those left against each other)
                for (size_t j = i + 1; j < left.size(); ++j) against(res.cands[size_t(left[i])], res.cands[size_t(left[j])]);
        }
    } catch (const std::exception& ex) {
        res = PackResult();
        res.error = std::string("can't be compared: ") + ex.what();
        unsure(files_[p].rel + ": " + res.error);
    }
}

void Converter::decide() {
    // the row order: from confident matches whose picture isn't the same both ways up
    int* votes = votes_;
    for (const PackResult& r : results_) {
        if (r.cands.empty()) continue;
        const Cand* b = &r.cands[0];
        for (const Cand& c : r.cands)
            if (std::min(c.score[0], c.score[1]) < std::min(b->score[0], b->score[1])) b = &c;
        const double lo = std::min(b->score[0], b->score[1]), hi = std::max(b->score[0], b->score[1]);
        if (lo < kThreshold && hi > 2 * lo + 2) ++votes[b->score[1] < b->score[0] ? 1 : 0];
    }
    flip_ = votes[1] > votes[0];
    key_ = flip_ ? 1 : 0;
    sum_.flipped = flip_;
    SDL_Log("vita3k pack: row order %s (%d confident matches bottom row first, %d top first)", flip_ ? "bottom row first - flipped" : "top row first - as is",
            votes[1], votes[0]);
    // each pack file: the exports it matches (acceptable, within the tie window of its own best, not beaten where
    // look-alikes differ)
    std::vector<std::vector<Decision::Entry>> byExport(exports_.size());
    for (size_t p = 0; p < results_.size(); ++p) {
        const PackResult& r = results_[p];
        double s1 = 0;
        bool any = false;
        for (const Cand& c : r.cands)
            if (acceptable(c.score[key_], c.exp)) s1 = any ? std::min(s1, c.score[key_]) : c.score[key_], any = true;
        if (!any) continue;
        const double win = s1 * kTie + kTieAbs;
        for (size_t i = 0; i < r.cands.size(); ++i) {
            const Cand& c = r.cands[i];
            if (acceptable(c.score[key_], c.exp) && c.score[key_] <= win && c.beaten[key_] < 0) byExport[size_t(c.exp)].push_back({c.score[key_], int(p), int(i)});
        }
    }
    decisions_.assign(exports_.size(), Decision());
    for (size_t e = 0; e < exports_.size(); ++e) {
        Decision& d = decisions_[e];
        std::vector<Decision::Entry>& cands = byExport[e];
        std::stable_sort(cands.begin(), cands.end(), [](const Decision::Entry& a, const Decision::Entry& b) { return a.s < b.s; });
        if (cands.empty()) continue;
        const Decision::Entry& c1 = cands[0];
        const double win = c1.s * kTie + kTieAbs;
        d.status = Decision::Matched, d.pack = c1.pack, d.cand = c1.cand, d.score = c1.s;
        for (size_t k = 1; k < cands.size(); ++k) {
            const bool same = samePicture(cands[k].pack, c1.pack);
            if (!same && cands[k].s <= win) d.rivals.push_back({cands[k].s, cands[k].pack});
            if (same) d.dups.push_back(cands[k].pack);
            else if (!d.hasSecond) d.hasSecond = true, d.second = {cands[k].s, cands[k].pack};
        }
        d.cands = std::move(cands);
        if (!d.rivals.empty()) d.status = Decision::Rivals;
    }
}

// exports matched about equally by pack files that are different pictures: the one decisively closest where they
// differ from each other, or none (ambiguous) - never guessed
bool Converter::settle() {
    std::vector<int> todo;
    for (size_t e = 0; e < decisions_.size(); ++e)
        if (decisions_[e].status == Decision::Rivals) todo.push_back(int(e));
    if (todo.empty()) return true;
    std::vector<int> winner(todo.size(), -1);
    // each rival's pack file boxed down to the export's size - its reading as the comparison chose it -: the pack files
    // read once each (an archive's in its order)
    struct Need {
        size_t j, i;
        PackPicture::View view;
    };
    std::vector<std::vector<int>> packsOf(todo.size());
    std::vector<std::vector<std::vector<uint8_t>>> downs(todo.size());
    std::vector<char> unread(todo.size(), 0);
    std::map<int, std::vector<Need>> need;
    for (size_t j = 0; j < todo.size(); ++j) {
        const Export& ex = exports_[size_t(todo[j])];
        const Decision& d = decisions_[size_t(todo[j])];
        std::vector<int>& packs = packsOf[j];
        packs = {d.pack};
        for (const auto& r : d.rivals) packs.push_back(r.second);
        downs[j].resize(packs.size());
        for (size_t i = 0; i < packs.size(); ++i) {
            bool pm = false;
            for (const Decision::Entry& c : d.cands)
                if (c.pack == packs[i]) pm = results_[size_t(packs[i])].cands[size_t(c.cand)].premul[key_];
            need[packs[i]].push_back({j, i, pm ? PackPicture::Raw : ex.alpha ? PackPicture::Mask : PackPicture::Picture});
        }
    }
    std::vector<int> which;
    for (const auto& n : need) which.push_back(n.first);
    std::mutex m;
    if (!forEachPack(
            which,
            [&](int p, DdsPicture* pic, const std::string&) {
                const std::vector<Need>& uses = need[p];
                try {
                    if (pic) {
                        PackPicture pk;
                        pk.pic = std::move(*pic);
                        pk.prepare();
                        for (const Need& n : uses) {
                            const Export& ex = exports_[size_t(todo[n.j])];
                            std::vector<uint8_t> dn = pk.box(n.view, ex.w, ex.h);
                            if (flip_) flipRows(dn, ex.w, ex.h);
                            downs[n.j][n.i] = std::move(dn);
                        }
                        return;
                    }
                } catch (const std::exception& ex) {
                    unsure(files_[size_t(p)].rel + ": " + ex.what());
                }
                std::lock_guard<std::mutex> l(m);
                for (const Need& n : uses) unread[n.j] = 1;
            },
            [&](size_t done) { return tick(Stage::Settling, done, which.size() + todo.size()); }))
        return false;
    const bool go = runAll(
        todo.size(), threads_,
        [&](size_t j) {
            try {
                if (unread[j]) return; // (one of them can't be read: no verdict)
                const int e = todo[j];
                const Export& ex = exports_[size_t(e)];
                const PixelCache::Pixels px = exportPixels(e);
                if (!px) return;
                const std::vector<int>& packs = packsOf[j];
                for (size_t i = 0; i < downs[j].size(); ++i) {
                    bool wins = true;
                    for (size_t k = 0; k < downs[j].size() && wins; ++k) {
                        if (i == k) continue;
                        float ra = 0, rb = 0; // (no place they differ: no evidence either way)
                        if (!whereTheyDiffer(px->data(), false, downs[j][i].data(), downs[j][k].data(), ex.w, ex.h, ra, rb) ||
                            !(double(ra) <= kDecisive * double(rb)))
                            wins = false;
                    }
                    if (wins) {
                        winner[j] = packs[i];
                        return;
                    }
                }
            } catch (const std::exception& ex) {
                unsure(std::string("look-alikes told apart: ") + ex.what());
            }
        },
        [&](size_t done) { return tick(Stage::Settling, which.size() + done, which.size() + todo.size()); });
    if (!go) return false;
    size_t settled = 0, ambiguous = 0;
    for (size_t j = 0; j < todo.size(); ++j) {
        Decision& d = decisions_[size_t(todo[j])];
        if (winner[j] < 0) {
            d.status = Decision::Ambiguous, ++ambiguous;
            continue;
        }
        const Decision::Entry* t = nullptr;
        for (const Decision::Entry& c : d.cands)
            if (c.pack == winner[j]) t = &c;
        if (t->pack != d.pack) { // (a rival won: the closest overall is the one it won over now)
            std::vector<std::pair<double, int>> beat = {{d.score, d.pack}};
            for (const auto& r : d.rivals)
                if (r.second != t->pack) beat.push_back(r);
            std::sort(beat.begin(), beat.end(), [&](const auto& a, const auto& b) {
                if (a.first != b.first) return a.first < b.first;
                return files_[size_t(a.second)].rel < files_[size_t(b.second)].rel;
            });
            d.rivals = beat, d.hasSecond = true, d.second = beat[0];
        }
        d.status = Decision::Matched, d.settled = true, d.pack = t->pack, d.score = t->s, d.cand = t->cand, ++settled;
    }
    SDL_Log("vita3k pack: %zu exports had look-alike rivals: %zu settled, %zu ambiguous", todo.size(), settled, ambiguous);
    return true;
}

// the written pictures; csvWritten[e] what the CSV says of each export's. False: cancelled
bool Converter::write(std::vector<std::string>& csvWritten) {
    struct Target {
        int exp;
        bool pm;
    };
    std::map<int, std::vector<Target>> jobs; // (by pack file)
    for (size_t e = 0; e < decisions_.size(); ++e) {
        Decision& d = decisions_[e];
        if (d.status != Decision::Matched) continue;
        const Export& ex = exports_[e];
        const PackResult& r = results_[size_t(d.pack)];
        if (r.W == ex.w && r.H == ex.h && d.score < 1) { // (the original itself: nothing to gain)
            d.same = true;
            continue;
        }
        jobs[d.pack].push_back({int(e), results_[size_t(d.pack)].cands[size_t(d.cand)].premul[key_]});
    }
    // what an earlier run (the Python tool's too) wrote: <out>/vita3k_pack_written.json's "files", each picture's stamp
    // as written. Before a run writes, it lists there what it sets out to write ("planned": each with the stamp of the
    // one of its own there before, [-1, -1] none), and as it writes each picture it records the picture's stamp in
    // vita3k_pack_written.journal, before the picture takes its name. A run cut short anyhow leaves a planned picture
    // its own where the journal or the stamp before says what is there now - one changed since (the player's) left alone
    const std::string manifest = out_ + "vita3k_pack_written.json", journal = out_ + "vita3k_pack_written.journal";
    std::map<std::string, Stamp> before;
    {
        std::map<std::string, Stamp> planned;
        const auto stamps = [](const Json* o, std::map<std::string, Stamp>& to) {
            if (!o || o->kind != Json::Object) return;
            for (const auto& [name, st] : o->members)
                if (isHashName(name) && st.kind == Json::Array && st.items.size() == 2 && st.items[0].kind == Json::Number && st.items[1].kind == Json::Number)
                    to[name] = {std::strtoll(st.items[0].text.c_str(), nullptr, 10), std::strtoll(st.items[1].text.c_str(), nullptr, 10)};
        };
        Json m;
        if (readJson(manifest, m) && m.kind == Json::Object) stamps(m.get("files"), before), stamps(m.get("planned"), planned);
        for (auto it = before.begin(); it != before.end();) { // (no stamp in "files": planned, none of its own there before)
            if (it->second.none()) planned.emplace(it->first, Stamp()), it = before.erase(it);
            else ++it;
        }
        if (!planned.empty()) {
            std::map<std::string, std::vector<Stamp>> wrote;
            std::ifstream in(fsPath(journal));
            std::string name;
            for (Stamp s; in >> name >> s.size >> s.mtimeNs;)
                if (isHashName(name)) wrote[name].push_back(s);
            for (const auto& [n, prior] : planned) {
                before.erase(n);
                Stamp now;
                if (!stampOf(out_ + n + ".png", now)) continue; // (none there: nothing to own)
                bool own = !prior.none() && prior == now;
                if (const auto j = wrote.find(n); j != wrote.end())
                    for (const Stamp& s : j->second) own = own || s == now;
                if (own) before[n] = now;
                else SDL_Log("vita3k pack: %s.png - a run cut short set out to write it, changed since: left alone", n.c_str());
            }
        }
    }
    const auto ours = [&](const std::string& name) { // (a picture there this tool wrote, unchanged since)
        Stamp now;
        if (!stampOf(out_ + name + ".png", now)) return true; // (none there)
        const auto it = before.find(name);
        return it != before.end() && it->second == now;
    };
    std::vector<std::pair<int, std::vector<Target>>> work;
    for (auto& [p, targets] : jobs) {
        std::vector<Target> go;
        for (const Target& t : targets) {
            const std::string& name = exports_[size_t(t.exp)].name;
            if (ours(name)) go.push_back(t);
            else csvWritten[size_t(t.exp)] = "not written: another picture there", ++sum_.kept, ++keptOther_;
        }
        if (!go.empty()) work.push_back({p, std::move(go)});
    }
    const std::string outReal = [&] {
        std::error_code ec;
        const std::filesystem::path r = std::filesystem::weakly_canonical(fsPath(out_), ec);
        std::string s = ec ? out_ : utf8Of(r);
        while (s.size() > 1 && s.back() == '/') s.pop_back();
        return s;
    }();
    const auto saveManifest = [&](const std::map<std::string, Stamp>& files, const std::map<std::string, Stamp>& planned, std::string& why) {
        const auto list = [](const std::map<std::string, Stamp>& l) {
            std::string t;
            for (const auto& [name, st] : l)
                t += (t.empty() ? "" : ", ") + jsonString(name) + ": [" + std::to_string(st.size) + ", " + std::to_string(st.mtimeNs) + "]";
            return "{" + t + "}";
        };
        const std::string t = "{\"out\": " + jsonString(outReal) + ", \"files\": " + list(files) + (planned.empty() ? "" : ", \"planned\": " + list(planned)) + "}";
        return crstorage::replaceFile(manifest, t, &why);
    };
    std::unique_ptr<SDL_IOStream, bool (*)(SDL_IOStream*)> jot(nullptr, &SDL_CloseIO);
    {
        std::map<std::string, Stamp> planned;
        for (const auto& [p, targets] : work)
            for (const Target& t : targets) {
                const std::string& name = exports_[size_t(t.exp)].name;
                const auto it = before.find(name);
                planned[name] = it == before.end() ? Stamp() : it->second;
            }
        std::string why;
        if (!saveManifest(before, planned, why)) return fatal_ = manifest + " can't be written: " + why, false;
        // (begun again: what it held is in the list now)
        jot.reset(SDL_IOFromFile(journal.c_str(), "wb"));
        if (!jot && !work.empty()) return fatal_ = journal + " can't be written: " + SDL_GetError(), false;
        // (the state: the folder's no longer, until the run is through - one cut short now leaves the pack to convert again)
        const std::string state = out_ + "vita3k_pack.json";
        if (SDL_GetPathInfo(state.c_str(), nullptr) && !SDL_RemovePath(state.c_str())) return fatal_ = state + " can't be replaced: " + SDL_GetError(), false;
    }
    const auto record = [&](const std::string& name, const Stamp& st) { // (the journal's line: under m)
        const std::string line = name + " " + std::to_string(st.size) + " " + std::to_string(st.mtimeNs) + "\n";
        return jot && SDL_WriteIO(jot.get(), line.data(), line.size()) == line.size() && SDL_FlushIO(jot.get());
    };
    const auto journalDone = [&] { // (all of it in the list now)
        jot.reset();
        SDL_RemovePath(journal.c_str());
    };
    std::mutex m;
    std::map<std::string, Stamp> written;
    std::atomic<size_t> failed{0};
    size_t total = 0;
    for (const auto& w : work) total += w.second.size();
    std::atomic<size_t> pictures{0};
    std::vector<int> which;
    std::map<int, size_t> jobOf;
    for (size_t j = 0; j < work.size(); ++j) which.push_back(work[j].first), jobOf[work[j].first] = j;
    const bool go = forEachPack(
        which,
        [&](int p, DdsPicture* pic, const std::string& error) {
            const std::vector<Target>& targets = work[jobOf.at(p)].second;
            PackPicture pk;
            std::string why;
            const auto failAll = [&](const std::string& what) {
                std::lock_guard<std::mutex> l(m);
                for (const Target& t : targets) csvWritten[size_t(t.exp)] = "failed: " + what, ++failed;
                pictures += targets.size();
            };
            try {
                if (!pic) return failAll(error);
                pk.pic = std::move(*pic);
                DdsPicture& im = pk.pic;
                const int W = im.width, H = im.height;
                if (flip_) flipRows(im.rgba, W, H);
                std::vector<uint8_t> straight; // (its colour premultiplied: divided back out, as the game's pictures are straight)
                for (const Target& t : targets) {
                    const Export& ex = exports_[size_t(t.exp)];
                    const std::vector<uint8_t>* src = &im.rgba;
                    if (t.pm) {
                        if (straight.empty()) straight = im.rgba, unpremultiply(straight.data(), straight.size() / 4);
                        src = &straight;
                    }
                    // one scale across and down, resized slightly where the pack's size isn't exactly that
                    int nw = W, nh = H;
                    if (!hdShapeFits(W, H, ex.w, ex.h)) {
                        double s = std::min({std::sqrt((double(W) / ex.w) * (double(H) / ex.h)), 8192.0 / ex.w, 8192.0 / ex.h});
                        s = std::max(s, 1.0);
                        bool found = false;
                        for (const double ds : {0.0, -1e-6, 1e-6}) {
                            nw = std::max(ex.w, int(std::nearbyint(ex.w * (s + ds)))), nh = std::max(ex.h, int(std::nearbyint(ex.h * (s + ds))));
                            if ((found = hdShapeFits(nw, nh, ex.w, ex.h))) break;
                        }
                        if (!found) nw = ex.w * int(s), nh = ex.h * int(s);
                    }
                    std::vector<uint8_t> resized;
                    const std::vector<uint8_t>* o = src;
                    if (nw != W || nh != H) { // (Pillow's RGBA resize: premultiplied, resized, divided back out)
                        std::vector<uint8_t> pre = *src;
                        premultiply(pre.data(), pre.size() / 4);
                        resized = resizeLanczos(pre.data(), W, H, nw, nh);
                        unpremultiply(resized.data(), resized.size() / 4);
                        o = &resized;
                    }
                    std::vector<uint8_t> mask;
                    if (ex.alpha && !im.oneChannel) { // (a mask: its value in alpha, no colour - as the export has it)
                        mask = *o;
                        int lo = 255;
                        for (size_t i = 3; i < mask.size(); i += 4) lo = std::min(lo, int(mask[i]));
                        for (size_t i = 0; i < mask.size(); i += 4) {
                            const uint8_t v = lo < 250 ? mask[i + 3] : luma(&mask[i]);
                            mask[i] = mask[i + 1] = mask[i + 2] = 0, mask[i + 3] = v;
                        }
                        o = &mask;
                    }
                    // (written as <name>.png.part, its stamp recorded, then renamed over its name - which keeps the
                    // stamp -: never a half-written picture under its name, nor one of its own the journal doesn't know)
                    std::vector<uint8_t> png;
                    const std::string path = out_ + ex.name + ".png", part = path + ".part";
                    Stamp st;
                    if (!encodePng(o->data(), nw, nh, png)) why = "the PNG can't be made";
                    else if (!writeWhole(part, png, &why)) {
                        if (why.empty()) why = "can't be written";
                    } else if (!stampOf(part, st)) why = "can't be written";
                    else {
                        {
                            std::lock_guard<std::mutex> l(m);
                            if (!record(ex.name, st)) why = "its record can't be written into " + journal;
                        }
                        if (why.empty() && !SDL_RenamePath(part.c_str(), path.c_str())) why = SDL_GetError(), why = why.empty() ? "can't be written" : why;
                        Stamp now; // (a file system that stamped it again as it was renamed: that one recorded too)
                        if (why.empty() && stampOf(path, now) && !(now == st)) {
                            std::lock_guard<std::mutex> l(m);
                            record(ex.name, now), st = now;
                        }
                    }
                    if (!why.empty()) SDL_RemovePath(part.c_str());
                    std::lock_guard<std::mutex> l(m);
                    ++pictures;
                    if (!why.empty()) {
                        csvWritten[size_t(t.exp)] = "failed: " + why, ++failed;
                        why.clear();
                        continue;
                    }
                    written[ex.name] = st;
                    csvWritten[size_t(t.exp)] = sizeText(nw, nh) + (nw == W && nh == H ? std::string() : " (resized from " + sizeText(W, H) + ")") +
                                                (t.pm ? ", colour un-premultiplied" : "");
                }
            } catch (const std::exception& ex) {
                failAll(std::string("out of memory? ") + ex.what());
            }
        },
        [&](size_t) { return tick(Stage::Writing, pictures, total); });
    // (an archive that couldn't be read through: as a failure - nothing removed)
    sum_.written = written.size(), sum_.failed = failed;
    // cut short, not all written, or a picture whose matches are unknown (unsure_): nothing removed; what it wrote listed
    // as its own, for the next run
    if (!go || failed || unsure_) {
        std::map<std::string, Stamp> files = before;
        for (const auto& [name, st] : written) files[name] = st;
        std::string why;
        if (!saveManifest(files, {}, why)) { // (the journal kept: the next run knows its pictures from it)
            SDL_Log("vita3k pack: %s: %s", manifest.c_str(), why.c_str());
            if (go) return fatal_ = manifest + " can't be written: " + why, false;
            return false;
        }
        journalDone();
        return go;
    }
    // what an earlier run wrote that this decision doesn't: removed - the game would still draw it - unless changed since
    // (one that can't be removed: still listed, the run a failure - the next start tries again)
    std::map<std::string, std::string> gone;
    std::map<std::string, Stamp> files = written;
    for (const auto& [name, st] : before) {
        if (written.count(name)) continue;
        const std::string path = out_ + name + ".png";
        Stamp now;
        if (!stampOf(path, now)) continue;
        if (!(st == now)) {
            gone[name] = "kept: an earlier run wrote it, changed since", ++sum_.kept;
            continue;
        }
        if (SDL_RemovePath(path.c_str())) gone[name] = "removed: an earlier run wrote it", ++sum_.removed;
        else gone[name] = std::string("kept: can't be removed (") + SDL_GetError() + ")", ++sum_.kept, ++removeFailed_, files[name] = now;
    }
    std::string why;
    if (!saveManifest(files, {}, why)) return fatal_ = manifest + " can't be written: " + why, false;
    journalDone();
    for (size_t e = 0; e < exports_.size(); ++e) {
        const auto it = gone.find(exports_[e].name);
        if (it == gone.end()) continue;
        std::string& w = csvWritten[e];
        if (w.empty()) w = decisions_[e].same ? "not written: the original itself; " + it->second : it->second;
    }
    return true;
}

bool Converter::listItems(const std::vector<PackFile>& files) {
    // (the pack's folder: a folder's, or the one an archive given alone is in)
    {
        std::error_code ec;
        const std::filesystem::path given = fsPath(packDir_.size() > 1 && packDir_.back() == '/' ? packDir_.substr(0, packDir_.size() - 1) : packDir_);
        root_ = std::filesystem::is_directory(given, ec) ? packDir_ : withSlash(utf8Of(given.parent_path()));
    }
    size_t sources = 0;
    for (const PackFile& f : files) sources += f.archive ? 1 : 0;
    const bool loose = sources < files.size();
    std::vector<Item> items;
    for (const PackFile& f : files) {
        if (!f.archive) {
            items.push_back({f.rel, -1, 0});
            continue;
        }
        Archive a;
        a.path = root_ + f.rel, a.name = f.rel;
        std::string why;
        if (!options_.openArchive) return fatal_ = f.rel + ": this build can't open archives - unpack it into the folder", false;
        a.reader = options_.openArchive(a.path, why);
        if (!a.reader || !a.reader->list(a.entries, why)) return fatal_ = f.rel + " can't be read: " + why, false;
        // (the one folder all its files sit in - the pack's own folder, packed -: left out)
        std::string top;
        bool common = !a.entries.empty();
        for (const ArchiveEntry& e : a.entries) {
            const size_t slash = e.name.find('/');
            if (slash == std::string::npos) common = false;
            else if (top.empty()) top = e.name.substr(0, slash + 1);
            else if (e.name.compare(0, top.size(), top) != 0) common = false;
            if (!common) break;
        }
        const int source = int(archives_.size());
        for (size_t i = 0; i < a.entries.size(); ++i) {
            std::string rel = common ? a.entries[i].name.substr(top.size()) : a.entries[i].name;
            if (sources > 1 || loose) rel = f.rel + "/" + rel;
            items.push_back({rel, source, i});
        }
        SDL_Log("vita3k pack: %s - %zu .dds files", f.rel.c_str(), a.entries.size());
        archives_.push_back(std::move(a));
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.rel < b.rel; });
    // (a name twice - an archive holding one file twice -: the first)
    items.erase(std::unique(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.rel == b.rel; }), items.end());
    if (items.empty()) return fatal_ = "no .dds files in the pack", false;
    files_ = std::move(items);
    return true;
}

bool Converter::forEachPack(const std::vector<int>& which, const PackFn& fn, const std::function<bool(size_t)>& tick) {
    std::atomic<size_t> done{0};
    std::vector<int> loose;
    std::map<int, std::vector<int>> inArchive;
    for (const int p : which) {
        if (files_[size_t(p)].source < 0) loose.push_back(p);
        else inArchive[files_[size_t(p)].source].push_back(p);
    }
    const auto safely = [&](int p, DdsPicture* pic, const std::string& why) {
        try {
            fn(p, pic, why);
        } catch (const std::exception& e) {
            unsure(files_[size_t(p)].rel + ": " + e.what());
        }
    };
    if (!loose.empty() && !runAll(
                              loose.size(), threads_,
                              [&](size_t j) {
                                  const int p = loose[j];
                                  const std::string& rel = files_[size_t(p)].rel;
                                  DdsPicture pic;
                                  std::string why;
                                  bool retry = false, ok = false;
                                  try {
                                      std::vector<uint8_t> bytes;
                                      ok = readPackFile(root_ + rel, bytes, why, retry) && decodeDds(bytes, pic, &why);
                                  } catch (const std::exception& e) {
                                      why = e.what(), retry = true;
                                  }
                                  if (retry) unsure(rel + ": " + why); // (it may read another time: its matches unknown)
                                  safely(p, ok ? &pic : nullptr, ok ? std::string() : why);
                                  ++done;
                              },
                              [&](size_t) { return tick(done); }))
        return false;
    for (const auto& [source, ps] : inArchive)
        if (!streamArchive(source, ps, safely, done, tick)) return false;
    return true;
}

bool Converter::streamArchive(int source, const std::vector<int>& ps, const PackFn& fn, std::atomic<size_t>& done, const std::function<bool(size_t)>& tick) {
    Archive& a = archives_[size_t(source)];
    std::unordered_map<size_t, int> want;
    for (const int p : ps) want[files_[size_t(p)].entry] = p;
    struct Job {
        int p;
        std::vector<uint8_t> bytes;
        std::string error;
    };
    std::mutex m;
    std::condition_variable cv;
    std::deque<Job> queue;
    size_t queued = 0;
    bool readerDone = false, readOk = true, stop = false;
    std::string readError;
    std::set<int> seen; // (the entries read: what the archive no longer holds told apart)
    std::thread reader([&] {
        std::string err;
        bool ok = false;
        try {
            ok = a.reader->read(
                [&](size_t i) {
                    std::lock_guard<std::mutex> l(m);
                    // (all it wants read: the rest - a solid block's, decoded to pass over - left alone. Asked between
                    // entries too - kBetween, the other files' -: stopped there as well)
                    return stop || seen.size() == want.size() ? -1 : want.count(i) ? 1 : 0;
                },
                [&](size_t i, std::vector<uint8_t>& bytes, const std::string& e) {
                    std::unique_lock<std::mutex> l(m);
                    // (read ahead at most queueBytes_ - one at a time past it)
                    cv.wait(l, [&] { return stop || queue.empty() || queued + bytes.size() <= queueBytes_; });
                    if (stop) return false;
                    const int p = want.at(i);
                    if (!seen.insert(p).second) return true; // (the same entry twice: the first)
                    queued += bytes.size();
                    queue.push_back({p, std::move(bytes), e});
                    cv.notify_all();
                    return seen.size() < want.size(); // (the last it wants: stopped now, not at the next entry)
                },
                err);
        } catch (const std::exception& e) {
            err = e.what();
        }
        std::lock_guard<std::mutex> l(m);
        readerDone = true;
        if (!ok && !stop) readOk = false, readError = err.empty() ? "it can't be read through" : err;
        cv.notify_all();
    });
    std::atomic<int> working{0};
    const auto work = [&] {
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [&] { return stop || !queue.empty() || readerDone; });
                if (stop || queue.empty()) break;
                job = std::move(queue.front());
                queue.pop_front();
                queued -= job.bytes.size();
                cv.notify_all();
            }
            DdsPicture pic;
            std::string why = job.error;
            bool ok = false;
            bool retry = why == kEntryOutOfMemory; // (it may read another time: its matches unknown)
            try {
                ok = why.empty() && decodeDds(job.bytes, pic, &why);
            } catch (const std::exception& e) {
                why = e.what(), retry = true;
            }
            if (retry) unsure(files_[size_t(job.p)].rel + ": " + why);
            job.bytes = std::vector<uint8_t>();
            fn(job.p, ok ? &pic : nullptr, why);
            ++done;
        }
        --working;
    };
    const int n = std::max(1, std::min(threads_, int(ps.size())));
    working = n;
    std::vector<std::thread> pool;
    for (int k = 0; k < n; ++k) pool.emplace_back(work);
    bool go = true;
    while (working > 0) {
        if (!tick(done)) {
            go = false;
            std::lock_guard<std::mutex> l(m);
            stop = true;
            cv.notify_all();
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    for (std::thread& t : pool) t.join();
    reader.join();
    if (!go) return false;
    if (!readOk) return fatal_ = a.name + " can't be read: " + readError, false;
    for (const int p : ps) // (listed, and not there now: the archive changed under it - read again, it may match)
        if (!seen.count(p)) {
            const std::string why = "not in " + a.name + " any more";
            unsure(files_[size_t(p)].rel + ": " + why);
            fn(p, nullptr, why), ++done;
        }
    tick(done);
    return true;
}

void Converter::logMatches(const std::string& path) const {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const char* os[2] = {"asis", "flip"};
    for (size_t p = 0; p < results_.size(); ++p) {
        const PackResult& r = results_[p];
        std::string t = "{\"pack\": " + jsonString(files_[p].rel);
        if (!r.read) t += ", \"error\": " + jsonString(r.error);
        else {
            t += ", \"W\": " + std::to_string(r.W) + ", \"H\": " + std::to_string(r.H) + ", \"single\": " + (r.single ? "true" : "false") + ", \"cands\": [";
            for (size_t i = 0; i < r.cands.size(); ++i) {
                const Cand& c = r.cands[i];
                t += (i ? ", " : "") + std::string("{\"export\": ") + jsonString(exports_[size_t(c.exp)].name) + ", \"w\": " + std::to_string(c.w) +
                     ", \"h\": " + std::to_string(c.h) + ", \"mask\": " + (c.mask ? "true" : "false") + ", \"fp\": " + num17(c.fp);
                for (int o = 0; o < 2; ++o) {
                    t += std::string(", \"") + os[o] + "\": " + num17(c.score[o]) + ", \"peak_" + os[o] + "\": " + num17(c.peak[o]);
                    if (c.premul[o]) t += std::string(", \"premul_") + os[o] + "\": true, \"straight_" + os[o] + "\": " + num17(c.straight[o]);
                    if (c.beaten[o] >= 0) t += std::string(", \"beaten_") + os[o] + "\": " + jsonString(exports_[size_t(c.beaten[o])].name);
                }
                t += "}";
            }
            t += "], \"dup\": [";
            for (size_t i = 0; i < r.dup.size(); ++i) t += (i ? ", " : "") + std::to_string(r.dup[i]);
            t += "]";
        }
        t += "}\n";
        std::fwrite(t.data(), 1, t.size(), f);
    }
    std::fclose(f);
}

Outcome Converter::run(const std::vector<PackFile>& files, const std::string& key) {
    const auto t0 = std::chrono::steady_clock::now();
    threads_ = options_.threads > 0 ? options_.threads : defaultThreads();
    queueBytes_ = options_.queueBytes ? options_.queueBytes : defaultQueue();
    if (!listItems(files)) return sum_.error = fatal_, Outcome::Failed;
    sum_.packFiles = files_.size();
    {
        std::error_code ec;
        std::filesystem::create_directories(fsPath(out_), ec);
        if (!std::filesystem::is_directory(fsPath(out_), ec)) return sum_.error = out_ + " can't be made", Outcome::Failed;
        // (what a run cut short left: its <hash>.png.part - never another's file)
        for (const auto& e : std::filesystem::directory_iterator(fsPath(out_), ec)) {
            const std::string n = utf8Of(e.path().filename());
            if (n.size() == 25 && n.compare(16, 9, ".png.part") == 0 && isHashName(n.substr(0, 16))) std::filesystem::remove(e.path(), ec);
        }
    }
    SDL_Log("vita3k pack: %s - %zu files, into %s (%d workers)", packDir_.c_str(), files_.size(), out_.c_str(), threads_);
    // 1. the copy's pictures
    if (!indexOriginals()) return Outcome::Cancelled;
    if (exports_.empty()) return sum_.error = "no pictures in the copy of the game", Outcome::Failed;
    // 2. the pack, a worker a file
    results_.assign(files_.size(), PackResult());
    {
        std::vector<int> all(files_.size());
        for (size_t p = 0; p < all.size(); ++p) all[p] = int(p);
        if (!forEachPack(all, [&](int p, DdsPicture* pic, const std::string& error) { matchPack(size_t(p), pic, error); },
                         [&](size_t done) { return tick(Stage::Matching, done, files_.size()); }))
            return stopped();
    }
    for (const PackResult& r : results_)
        if (!r.read) ++sum_.unreadable;
    if (!options_.matchesLog.empty()) logMatches(options_.matchesLog);
    // 3. the decision
    decide();
    if (!settle()) return stopped();
    // 4. the pictures
    std::vector<std::string> csvWritten(exports_.size());
    if (!write(csvWritten)) return stopped();
    // 5. the log (the tool's columns) and the totals, the state last: an unchanged pack isn't converted again
    std::vector<int> used(results_.size(), 0);
    for (const Decision& d : decisions_)
        if (d.status == Decision::Matched) ++used[size_t(d.pack)];
    std::vector<bool> matchedNote(results_.size(), false); // (the tool's "matched n": some export within its tie window)
    for (size_t p = 0; p < results_.size(); ++p)
        for (const Cand& c : results_[p].cands)
            if (acceptable(c.score[key_], c.exp)) matchedNote[p] = true;
    std::string csv = "kind,name,size,status,match,match_size,scale,score,other_order_score,runner_up,runner_up_score,duplicates,written,note\r\n";
    std::vector<int> order(exports_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return exports_[size_t(a)].name < exports_[size_t(b)].name; });
    const auto row = [&](const std::vector<std::string>& f) {
        for (size_t i = 0; i < f.size(); ++i) csv += (i ? "," : "") + csvField(f[i]);
        csv += "\r\n";
    };
    size_t premulFiles = 0;
    std::set<int> premulSeen;
    for (const int e : order) {
        const Export& ex = exports_[size_t(e)];
        const Decision& d = decisions_[size_t(e)];
        const std::string size = sizeText(ex.w, ex.h);
        if (d.status == Decision::Unmatched) {
            ++sum_.unmatched;
            row({"export", ex.name, size, "unmatched", "", "", "", "", "", "", "", "", csvWritten[size_t(e)], ex.stdev < 1 ? "a flat fill: nothing to upscale" : ""});
            continue;
        }
        if (d.status == Decision::Matched) ++sum_.matched;
        if (d.status == Decision::Ambiguous) ++sum_.ambiguous;
        if (d.same) ++sum_.same;
        const PackResult& r = results_[size_t(d.pack)];
        const Cand& c = r.cands[size_t(d.cand)];
        if (d.status == Decision::Matched && c.premul[key_] && premulSeen.insert(d.pack).second) ++premulFiles;
        std::string dups;
        for (const int p : d.dups) dups += (dups.empty() ? "" : " ") + files_[size_t(p)].rel;
        std::string written = csvWritten[size_t(e)];
        if (written.empty() && d.same) written = "not written: the original itself";
        std::string note = ex.stdev < 1 ? "flat" : "";
        if (!d.rivals.empty()) {
            note = std::string(d.settled ? "won over" : "no clear winner among") + " rivals: ";
            for (size_t k = 0; k < d.rivals.size(); ++k) note += (k ? " " : "") + files_[size_t(d.rivals[k].second)].rel + "=" + fixed2(d.rivals[k].first);
        }
        row({"export", ex.name, size, d.status == Decision::Matched ? "matched" : "ambiguous", files_[size_t(d.pack)].rel, sizeText(r.W, r.H),
             fixed3(double(r.W) / ex.w), fixed3(d.score), fixed3(c.score[1 - key_]), d.hasSecond ? files_[size_t(d.second.second)].rel : "",
             d.hasSecond ? fixed3(d.second.first) : "", dups, written, note});
    }
    for (size_t p = 0; p < results_.size(); ++p) {
        const PackResult& r = results_[p];
        const Cand* b = nullptr;
        for (const Cand& c : r.cands)
            if (!b || c.score[key_] < b->score[key_]) b = &c;
        const std::string st = !r.read ? "error" : used[p] ? "used" : matchedNote[p] ? "matched, not best" : "unmatched";
        if (st == "used") ++sum_.packUsed;
        if (st == "unmatched") ++sum_.packUnmatched;
        row({"pack", files_[p].rel, r.read ? sizeText(r.W, r.H) : "", st, b ? exports_[size_t(b->exp)].name : "", b ? sizeText(b->w, b->h) : "",
             b ? fixed3(double(r.W) / b->w) : "", b ? fixed3(b->score[key_]) : "", b ? fixed3(b->score[1 - key_]) : "", "", "", "",
             used[p] ? std::to_string(used[p]) : "", !r.read ? r.error : b && b->premul[key_] ? "premultiplied colour" : ""});
    }
    std::string why;
    if (!crstorage::replaceFile(out_ + "vita3k_pack.csv", csv, &why)) SDL_Log("vita3k pack: vita3k_pack.csv: %s", why.c_str());
    sum_.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (sum_.failed) {
        sum_.error = std::to_string(sum_.failed) + " pictures couldn't be written into " + out_;
        return Outcome::Failed;
    }
    if (removeFailed_) {
        sum_.error = std::to_string(removeFailed_) + " pictures an earlier conversion wrote can't be removed from " + out_ + " - tried again at the next start";
        return Outcome::Failed;
    }
    if (unsure_) {
        std::lock_guard<std::mutex> l(unsureM_);
        sum_.error = std::to_string(unsure_) + " pictures couldn't be read now (" + unsureWhy_ + ") - tried again at the next start";
        return Outcome::Failed;
    }
    size_t flat = 0;
    for (const Export& e : exports_) flat += e.stdev < 1;
    const auto n = [](size_t v) { return std::to_string(v); };
    const std::string json = "{\n \"exports\": " + n(exports_.size()) + ",\n \"exports_unreadable\": " + n(unreadableOriginals_) +
                             ",\n \"pack_files\": " + n(results_.size()) + ",\n \"exports_flat\": " + n(flat) + ",\n \"exports_matched\": " + n(sum_.matched) +
                             ",\n \"exports_ambiguous\": " + n(sum_.ambiguous) + ",\n \"exports_unmatched\": " + n(sum_.unmatched) +
                             ",\n \"pack_files_used\": " + n(sum_.packUsed) +
                             ",\n \"pack_files_matched_not_best\": " + n(results_.size() - sum_.packUsed - sum_.packUnmatched - sum_.unreadable) + ",\n \"pack_files_unmatched\": " + n(sum_.packUnmatched) +
                             ",\n \"pack_files_unreadable\": " + n(sum_.unreadable) + ",\n \"written\": " + n(sum_.written) + ",\n \"removed\": " + n(sum_.removed) +
                             ",\n \"kept_changed_since\": " + n(sum_.kept - keptOther_) + ",\n \"kept_another_picture\": " + n(keptOther_) +
                             ",\n \"matched_original_itself\": " + n(sum_.same) + ",\n \"row_order\": \"" + (flip_ ? "flipped" : "as is") +
                             "\",\n \"row_order_votes\": {" + (votes_[0] ? "\"asis\": " + n(size_t(votes_[0])) : std::string()) +
                             (votes_[0] && votes_[1] ? ", " : "") + (votes_[1] ? "\"flip\": " + n(size_t(votes_[1])) : std::string()) + "},\n \"pack_files_premultiplied\": " + n(premulFiles) + ",\n \"threshold\": 20.0,\n \"seconds\": " +
                             n(size_t(sum_.seconds + 0.5)) + ",\n \"state\": {\"key\": " + jsonString(key) + ", \"pack\": " + jsonString(packDir_) +
                             ", \"converter\": " + jsonString(kConverter) + "}\n}\n";
    if (!crstorage::replaceFile(out_ + "vita3k_pack.json", json, &why)) return sum_.error = out_ + "vita3k_pack.json: " + why, Outcome::Failed;
    SDL_Log("vita3k pack: %zu matched, %zu ambiguous, %zu unmatched (%zu the original itself); %zu written, %zu removed, %zu kept; %zu pack files "
            "used, %zu unreadable - %.0f s",
            sum_.matched, sum_.ambiguous, sum_.unmatched, sum_.same, sum_.written, sum_.removed, sum_.kept, sum_.packUsed, sum_.unreadable, sum_.seconds);
    return Outcome::Converted;
}

} // namespace

// ------------------------------------------------------------------ the interface

void premultiply(uint8_t* rgba, size_t pixels) {
    for (size_t i = 0; i < pixels; ++i) premulPx(rgba + i * 4, rgba + i * 4);
}
void unpremultiply(uint8_t* rgba, size_t pixels) {
    for (size_t i = 0; i < pixels; ++i) unpremulPx(rgba + i * 4);
}
std::vector<uint8_t> resizeBox(const uint8_t* rgba, int w, int h, int ow, int oh) { return resizeView(rgba, w, h, ow, oh, false); }
std::vector<uint8_t> resizeLanczos(const uint8_t* rgba, int w, int h, int ow, int oh) { return resizeView(rgba, w, h, ow, oh, true); }
float numpySum(const float* a, size_t n) {
    return 0.f + pairwise([&](size_t i0, size_t cnt, float* b) { std::memcpy(b, a + i0, cnt * sizeof(float)); }, 0, n);
}

int defaultThreads() {
    const int hw = int(std::max(1u, std::thread::hardware_concurrency()));
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return std::clamp(hw / 2, 1, 3);
#else
    return std::clamp(hw - 1, 1, 8);
#endif
}

bool isPackArchive(const std::string& name) {
    std::string n = name;
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    const auto ends = [&](const char* e) { const size_t l = std::strlen(e); return n.size() > l && n.compare(n.size() - l, l, e) == 0; };
    return ends(".zip") || ends(".7z") || ends(".rar");
}

std::vector<PackFile> listPack(const std::string& path) {
    namespace fs = std::filesystem;
    std::vector<PackFile> out;
    std::error_code ec;
    const fs::path root = fsPath(path.size() > 1 && (path.back() == '/' || path.back() == '\\') ? path.substr(0, path.size() - 1) : path);
    if (fs::is_regular_file(root, ec)) { // (an archive given alone)
        Stamp st;
        if (isPackArchive(utf8Of(root.filename())) && stampOf(utf8Of(root), st))
            out.push_back({utf8Of(root.filename()), uint64_t(st.size), st.mtimeNs, true});
        return out;
    }
    if (!fs::is_directory(root, ec)) return out;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end && !ec; it.increment(ec)) {
        if (it.depth() > 16) it.disable_recursion_pending();
        const std::string name = utf8Of(it->path().filename());
        std::string ext = utf8Of(it->path().extension());
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        const bool archive = isPackArchive(name);
        if ((ext != ".dds" && !archive) || !it->is_regular_file(ec)) continue;
        PackFile f;
        f.rel = utf8Of(it->path().lexically_relative(root));
        std::replace(f.rel.begin(), f.rel.end(), '\\', '/');
        Stamp st;
        if (!stampOf(utf8Of(it->path()), st)) continue;
        f.size = uint64_t(st.size), f.mtimeNs = st.mtimeNs, f.archive = archive;
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const PackFile& a, const PackFile& b) { return a.rel < b.rel; });
    return out;
}

std::string stateKey(const std::vector<PackFile>& files, const std::string& originalsKey) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull;
    };
    const std::string head = std::string(kConverter) + '\n' + originalsKey + '\n';
    mix(head.data(), head.size());
    for (const PackFile& f : files) {
        mix(f.rel.data(), f.rel.size() + 1); // (with its terminating zero: one name's end)
        const uint64_t v[3] = {f.size, uint64_t(f.mtimeNs), f.archive ? 1u : 0u};
        mix(v, sizeof v);
    }
    return hashName(h) + "-" + std::to_string(files.size());
}

bool upToDate(const std::string& outDir, const std::string& key) {
    Json j;
    if (!readJson(withSlash(outDir) + "vita3k_pack.json", j) || j.kind != Json::Object) return false;
    const Json* state = j.get("state");
    const Json* k = state && state->kind == Json::Object ? state->get("key") : nullptr;
    return k && k->kind == Json::String && k->text == key;
}

std::vector<std::string> gameTextureNames(const Database& db) {
    std::vector<std::string> out;
    // (images_eng\'s too: the mobile releases' English pictures - what their English run draws in their place)
    for (const auto& e : db.entries())
        for (const char* folder : {"images\\", "images_eng\\"}) {
            const size_t n = std::strlen(folder);
            if (e.name.size() > n + 4 && e.name.compare(0, n, folder) == 0 && e.name.compare(e.name.size() - 4, 4, ".img") == 0) out.push_back(e.name);
        }
    return out;
}

Originals gamePictures(const Database& db) {
    auto names = std::make_shared<std::vector<std::string>>(gameTextureNames(db));
    Originals o;
    o.count = names->size();
    uint64_t h = 1469598103934665603ull; // (what tells this copy's pictures from another's: its archives' entries)
    const auto mix = [&](const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull;
    };
    for (const std::string& n : *names) {
        const Database::Entry* e = db.find(n);
        if (!e) continue;
        // (where it is read from - an overlay's own, a loose file's path and stamp too: two translations' files alike in
        // name and size told apart, one replaced by another of its size)
        const std::string from = db.sourceOf(n) + '\n' + (e->overlay ? db.overlayPath() : std::string());
        Stamp loose;
        if (e->file < 0) stampOf(db.sourceOf(n), loose);
        const uint64_t v[7] = {e->size, e->stored, uint64_t(int64_t(e->file)), e->overlay ? 1u : 0u, e->offset, uint64_t(loose.size), uint64_t(loose.mtimeNs)};
        mix(n.data(), n.size() + 1);
        mix(from.data(), from.size() + 1);
        mix(v, sizeof v);
    }
    o.key = std::string(db.kindName()) + " " + std::to_string(names->size()) + " " + hashName(h);
    auto lock = std::make_shared<std::mutex>(); // (the archive read one at a time - its FILE -, decoded on the workers)
    const Database* d = &db;
    o.decode = [d, names, lock](size_t i, Image& img) {
        std::vector<uint8_t> file;
        {
            std::lock_guard<std::mutex> l(*lock);
            if (!d->read((*names)[i], file)) return false;
        }
        return decodeImg(file, img);
    };
    return o;
}

namespace {
// <out>/vita3k_pack.lock, held from the state's check to its record: one conversion into a folder at a time - the
// start's, the picker's, --convert-vita3k's, another copy of the game's. Let go however the run ends (POSIX: flock
// LOCK_EX | LOCK_NB; Windows: opened _SH_DENYRW)
struct OutLock {
    bool held = false, busy = false;
    int fd = -1;
    explicit OutLock(const std::string& path) {
#ifdef _WIN32
        held = _wsopen_s(&fd, fsPath(path).wstring().c_str(), _O_CREAT | _O_RDWR, _SH_DENYRW, _S_IREAD | _S_IWRITE) == 0 && fd >= 0;
        busy = !held && _doserrno == 32; // (ERROR_SHARING_VIOLATION: another has it open)
#else
        fd = ::open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
        held = fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0;
        busy = fd >= 0 && !held && errno == EWOULDBLOCK;
#endif
    }
    ~OutLock() {
#ifdef _WIN32
        if (fd >= 0) _close(fd);
#else
        if (fd >= 0) ::close(fd);
#endif
    }
    OutLock(const OutLock&) = delete;
    OutLock& operator=(const OutLock&) = delete;
};
} // namespace

Outcome convert(const std::string& packDir, const std::string& outDir, const Originals& originals, const Options& options,
                const std::function<bool(const Progress&)>& progress, Summary& summary) {
    summary = Summary();
    const std::vector<PackFile> files = listPack(packDir);
    if (files.empty()) return Outcome::NoPack;
    const std::string key = stateKey(files, originals.key);
    {
        std::error_code ec;
        std::filesystem::create_directories(fsPath(outDir), ec);
    }
    const OutLock lock(withSlash(outDir) + "vita3k_pack.lock");
    if (lock.busy) return summary.error = "another conversion into " + outDir + " is running now", Outcome::Failed;
    if (!lock.held) SDL_Log("vita3k pack: %svita3k_pack.lock can't be taken - converting without it", withSlash(outDir).c_str()); // (a file system without locks)
    if (upToDate(outDir, key)) return Outcome::UpToDate;
    if (!originals.count || !originals.decode) return summary.error = "no pictures in the copy of the game", Outcome::Failed;
    Converter c(packDir, outDir, originals, options, progress, summary);
    try {
        return c.run(files, key);
    } catch (const std::exception& e) {
        summary.error = std::string("the conversion stopped: ") + e.what();
        return Outcome::Failed;
    }
}

} // namespace cr3::vita3k

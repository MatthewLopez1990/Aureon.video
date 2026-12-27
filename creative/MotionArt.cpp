#include "MotionArt.hpp"
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <vector>

// Every scene is a small world: a camera, a light and surfaces found by following a ray per pixel.
// Light is linear and unbounded until develop() exposes it, so suns, signs and glints can bloom.
namespace aureon::creative {
namespace {
constexpr float Pi = std::numbers::pi_v<float>;
constexpr float Far = 1e9F;

struct Vec {
    float x = 0, y = 0, z = 0;
};
constexpr Vec operator+(Vec a, Vec b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
constexpr Vec operator-(Vec a, Vec b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
constexpr Vec operator*(Vec a, Vec b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}
constexpr Vec operator*(Vec a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
constexpr Vec& operator+=(Vec& a, Vec b) {
    return a = a + b;
}
constexpr float dot(Vec a, Vec b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
constexpr Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float length(Vec a) {
    return std::sqrt(dot(a, a));
}
Vec unit(Vec a) {
    return a * (1 / std::max(length(a), 1e-12F));
}
constexpr Vec mirror(Vec d, Vec n) {
    return d - n * (2 * dot(d, n));
}
constexpr float sat(float x) {
    return std::clamp(x, 0.F, 1.F);
}
constexpr float mix(float a, float b, float t) {
    return a + (b - a) * t;
}
constexpr Vec mix(Vec a, Vec b, float t) {
    return a + (b - a) * t;
}
constexpr float ramp(float from, float to, float x) {
    const float t = sat((x - from) / (to - from));
    return t * t * (3 - 2 * t);
}
constexpr float square(float x) {
    return x * x;
}
constexpr float luma(Vec c) {
    return .2126F * c.x + .7152F * c.y + .0722F * c.z;
}
float fraction(float x) {
    return x - std::floor(x);
}
// A soft hump of the given width around zero.
float hump(float x, float width) {
    return std::exp(-square(x / width));
}

// Random numbers and noise -------------------------------------------------------------------------

constexpr std::uint32_t scramble(std::uint32_t n) {
    n ^= n >> 15;
    n *= 0x2c1b3c6dU;
    n ^= n >> 12;
    n *= 0x297a2d39U;
    return n ^ (n >> 15);
}
constexpr std::uint32_t AlongX = 0x8da6b343U, AlongY = 0xd8163841U, AlongZ = 0xcb1ab31fU;
constexpr std::uint32_t scramble(int x, int y, int z) {
    return scramble(std::uint32_t(x) * AlongX ^ std::uint32_t(y) * AlongY ^ std::uint32_t(z) * AlongZ);
}
// Repeatable chance in [0, 1) for a cell.
constexpr float chance(int x, int y, int z = 0) {
    return float(scramble(x, y, z) >> 8) * (1.F / 16777216.F);
}
int whole(float x) {
    const int i = int(x);
    return i - (x < float(i));
}
constexpr float ease(float f) {
    return f * f * f * (f * (f * 6 - 15) + 10);
}

struct Slope {
    float value = 0, dx = 0, dy = 0;
};
// Gradient noise around zero with its exact derivatives.
Slope slope(float x, float y, int salt) {
    const int i = whole(x), j = whole(y);
    const float fx = x - float(i), fy = y - float(j);
    const float u = ease(fx), v = ease(fy);
    const float du = 30 * fx * fx * (fx * (fx - 2) + 1), dv = 30 * fy * fy * (fy * (fy - 2) + 1);
    // The four corners do the same arithmetic side by side, so the compiler can use one vector.
    const std::uint32_t left = std::uint32_t(i) * AlongX, low = std::uint32_t(j) * AlongY,
                        key = std::uint32_t(salt) * AlongZ;
    std::array<std::uint32_t, 4> bits{left ^ low ^ key, (left + AlongX) ^ low ^ key,
                                      left ^ (low + AlongY) ^ key,
                                      (left + AlongX) ^ (low + AlongY) ^ key};
    const std::array<float, 4> px{fx, fx - 1, fx, fx - 1}, py{fy, fy, fy - 1, fy - 1};
    std::array<float, 4> gx, gy, at;
    for (std::size_t c = 0; c < 4; ++c) {
        bits[c] = scramble(bits[c]);
        gx[c] = float(int(bits[c] & 0xffff)) * (1 / 32768.F) - 1;
        gy[c] = float(int(bits[c] >> 16)) * (1 / 32768.F) - 1;
        at[c] = gx[c] * px[c] + gy[c] * py[c];
    }
    const auto across = [&](const std::array<float, 4>& g) {
        return g[0] + u * (g[1] - g[0]) + v * (g[2] - g[0]) + u * v * (g[0] - g[1] - g[2] + g[3]);
    };
    const float twist = at[0] - at[1] - at[2] + at[3];
    return {across(at), across(gx) + du * (at[1] - at[0] + v * twist),
            across(gy) + dv * (at[2] - at[0] + u * twist)};
}
// Layered noise around .5.
float layers(float x, float y, int octaves, int salt) {
    float sum = .5F, gain = .5F;
    for (int o = 0; o < octaves; ++o) {
        sum += gain * slope(x, y, salt + o).value;
        const float turned = 1.62F * x + 1.18F * y;
        y = 1.62F * y - 1.18F * x;
        x = turned;
        gain *= .5F;
    }
    return sum;
}
float noise(Vec p, int salt) {
    const int i = whole(p.x), j = whole(p.y), k = whole(p.z);
    const float u = ease(p.x - float(i)), v = ease(p.y - float(j)), w = ease(p.z - float(k));
    const auto edge = [&](int dy, int dz) {
        const int z = (k + dz) * 57 + salt;
        return mix(chance(i, j + dy, z), chance(i + 1, j + dy, z), u);
    };
    return mix(mix(edge(0, 0), edge(1, 0), v), mix(edge(0, 1), edge(1, 1), v), w);
}
float layers(Vec p, int octaves, int salt) {
    float sum = 0, gain = .5F;
    for (int o = 0; o < octaves; ++o) {
        sum += gain * noise(p, salt + o * 131);
        p = Vec{.8F * p.y + .6F * p.z, .64F * p.y - .48F * p.z + .6F * p.x, .8F * p.x - .6F * p.y} *
                2.03F +
            Vec{17.3F, 9.1F, 4.7F};
        gain *= .5F;
    }
    return sum / (1 - gain * 2);
}

// Work sharing ------------------------------------------------------------------------------------

// One pass over the rows of a frame. Helpers may arrive late, or never on a busy computer, so the
// pass ends when its rows are done rather than when its helpers are.
struct Pass {
    int rows;
    const void* body;
    void (*run)(const void*, int);
    std::atomic<int> next{0}, left;
    QSemaphore finished;

    Pass(int count, const void* what, void (*how)(const void*, int))
        : rows(count), body(what), run(how), left(count) {}
    void help() {
        for (int row = next.fetch_add(1); row < rows; row = next.fetch_add(1)) {
            run(body, row);
            if (left.fetch_sub(1) == 1)
                finished.release();
        }
    }
};
QThreadPool& crew() {
    static QThreadPool pool;
    // The caller works too, and the window keeps a core or two for itself.
    static const bool ready =
        (pool.setMaxThreadCount(std::max(1, QThread::idealThreadCount() - 3)), true);
    (void)ready;
    return pool;
}
// Runs body(row) for every row. Rows never share output, so the result does not depend on timing.
template <class Body> void eachRow(int rows, const Body& body) {
    if (rows < 1)
        return;
    const auto pass = std::make_shared<Pass>(
        rows, &body, [](const void* what, int row) { (*static_cast<const Body*>(what))(row); });
    for (int i = 0; i < std::min(crew().maxThreadCount(), rows - 1); ++i)
        crew().start([pass] { pass->help(); });
    pass->help();
    pass->finished.acquire();
}

// Direction and canvas ----------------------------------------------------------------------------

struct Mood {
    Vec accent, sky; // Linear hues with a peak of one.
    float air = 0;   // How bright the sky color was, from .3 to 1.
    float time = 0, drive = 1;
    int salt = 0;
    QSize size;

    // Distance covered so far. A calm scene still drifts.
    float travel() const { return time * (.22F + .78F * drive); }
    // The width of a pixel at a distance of one, seen through a lens.
    float pixel(float lens) const {
        const float w = float(size.width()), h = float(size.height());
        return 2 / (lens * std::min(h, std::sqrt(w * h)));
    }
    // One for a wide frame, smaller when a portrait frame needs its subjects closer together.
    float breadth() const { return std::min(1.F, float(size.width()) / float(size.height()) * .62F); }
    float chanceOf(int what) const { return chance(what, 911, salt); }
};
// Turns a hue around the gray axis.
Vec turned(Vec c, float angle) {
    const float cosine = std::cos(angle), sine = std::sin(angle), gray = (c.x + c.y + c.z) / 3;
    const Vec axis = Vec{1, 1, 1} * .57735F;
    const Vec out = c * cosine + cross(axis, c) * sine + Vec{gray, gray, gray} * (1 - cosine);
    return {std::max(out.x, .01F), std::max(out.y, .01F), std::max(out.z, .01F)};
}

struct Shade {
    Vec light;
    float depth = Far;
};
struct Canvas {
    int width, height;
    float reach; // Pixels per unit of view.
    std::vector<Shade> pixels;

    explicit Canvas(QSize size)
        : width(size.width()), height(size.height()),
          reach(.5F * std::min(float(height), std::sqrt(float(width) * float(height)))),
          pixels(std::size_t(width) * std::size_t(height)) {}
    float u(float x) const { return (x - .5F * float(width)) / reach; }
    float v(float y) const { return (.5F * float(height) - y) / reach; }
    float x(float u) const { return u * reach + .5F * float(width); }
    float y(float v) const { return .5F * float(height) - v * reach; }
    Shade& at(int x, int y) { return pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)]; }
    const Shade& at(int x, int y) const {
        return pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)];
    }
};
float perceived(Vec c) {
    const float l = std::max(luma(c), 0.F);
    return std::sqrt(l / (1 + l));
}
bool rough(const Canvas& canvas, int x, int y) {
    const auto& here = canvas.at(x, y);
    const float tone = perceived(here.light);
    const auto differs = [&](int nx, int ny) {
        const auto& other =
            canvas.at(std::clamp(nx, 0, canvas.width - 1), std::clamp(ny, 0, canvas.height - 1));
        const float step = std::abs(perceived(other.light) - tone);
        const bool cliff = std::abs(other.depth - here.depth) > .08F * std::min(other.depth, here.depth);
        return step > (cliff ? .015F : .05F);
    };
    return differs(x + 1, y) || differs(x - 1, y) || differs(x, y + 1) || differs(x, y - 1);
}
// Follows one ray per pixel, then three more wherever neighbors disagree. That buys clean edges
// for the price of the edges alone.
template <class Shader> Canvas paint(QSize size, const Shader& shader) {
    Canvas canvas(size);
    eachRow(canvas.height, [&](int y) {
        for (int x = 0; x < canvas.width; ++x)
            canvas.at(x, y) = shader(canvas.u(float(x) + .5F), canvas.v(float(y) + .5F));
    });
    std::vector<std::uint8_t> marks(canvas.pixels.size());
    eachRow(canvas.height, [&](int y) {
        for (int x = 0; x < canvas.width; ++x)
            marks[std::size_t(y) * std::size_t(canvas.width) + std::size_t(x)] = rough(canvas, x, y);
    });
    eachRow(canvas.height, [&](int y) {
        constexpr std::array<std::array<float, 2>, 3> Spots{{{.20F, .30F}, {.70F, .10F}, {.40F, .85F}}};
        for (int x = 0; x < canvas.width; ++x) {
            if (!marks[std::size_t(y) * std::size_t(canvas.width) + std::size_t(x)])
                continue;
            const Vec center = canvas.at(x, y).light;
            float weights = 1 / (1 + luma(center));
            Vec sum = center * weights;
            for (const auto& spot : Spots) {
                const auto light =
                    shader(canvas.u(float(x) + spot[0]), canvas.v(float(y) + spot[1])).light;
                const float weight = 1 / (1 + luma(light));
                sum += light * weight;
                weights += weight;
            }
            canvas.at(x, y).light = sum * (1 / weights);
        }
    });
    return canvas;
}
// Adds a soft round light. Lights below a pixel keep their energy instead of flickering.
void glow(Canvas& canvas, float u, float v, float radius, Vec light, float depth) {
    const float wanted = radius * canvas.reach, size = std::max(wanted, 1.25F);
    light = light * square(std::min(1.F, wanted / size));
    const float cx = canvas.x(u), cy = canvas.y(v);
    const float width = float(canvas.width), height = float(canvas.height);
    if (!(cx > -size && cx < width + size && cy > -size && cy < height + size))
        return;
    const int left = std::max(0, whole(cx - size)), right = std::min(canvas.width - 1, whole(cx + size));
    const int top = std::max(0, whole(cy - size)),
              bottom = std::min(canvas.height - 1, whole(cy + size));
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) {
            const float away =
                (square(float(x) + .5F - cx) + square(float(y) + .5F - cy)) / (size * size);
            if (away < 1 && canvas.at(x, y).depth > depth)
                canvas.at(x, y).light += light * square(1 - away);
        }
}

struct Camera {
    Vec eye, right, up, forward;
    float lens = 1.6F;

    Vec ray(float u, float v) const { return unit(forward * lens + right * u + up * v); }
    // View position and depth. Only meaningful in front of the camera.
    Vec place(Vec p) const {
        const Vec q = p - eye;
        const float z = dot(q, forward), scale = lens / std::max(z, 1e-6F);
        return {dot(q, right) * scale, dot(q, up) * scale, z};
    }
};
Camera aim(Vec eye, Vec target, float lens, float roll = 0) {
    const Vec forward = unit(target - eye), level = unit(cross({0, 1, 0}, forward));
    const Vec raised = cross(forward, level);
    const float cosine = std::cos(roll), sine = std::sin(roll);
    return {eye, level * cosine + raised * sine, raised * cosine - level * sine, forward, lens};
}

// Exposure ----------------------------------------------------------------------------------------

struct Grade {
    float exposure = 1, bloom = .12F, streak = 0, vignette = .3F;
};
// A small copy of the frame used for light spill.
struct Veil {
    int width, height;
    std::vector<Vec> cells;

    Vec& at(int x, int y) { return cells[std::size_t(y) * std::size_t(width) + std::size_t(x)]; }
    const Vec& at(int x, int y) const {
        return cells[std::size_t(y) * std::size_t(width) + std::size_t(x)];
    }
    Vec sample(float x, float y) const {
        x = std::clamp(x - .5F, 0.F, float(width - 1));
        y = std::clamp(y - .5F, 0.F, float(height - 1));
        const int i = int(x), j = int(y), right = std::min(i + 1, width - 1),
                  below = std::min(j + 1, height - 1);
        return mix(mix(at(i, j), at(right, j), x - float(i)),
                   mix(at(i, below), at(right, below), x - float(i)), y - float(j));
    }
};
Veil shrink(const Canvas& canvas, int step) {
    Veil veil{(canvas.width + step - 1) / step, (canvas.height + step - 1) / step, {}};
    veil.cells.resize(std::size_t(veil.width) * std::size_t(veil.height));
    eachRow(veil.height, [&](int y) {
        for (int x = 0; x < veil.width; ++x) {
            Vec sum;
            int count = 0;
            for (int py = y * step; py < std::min((y + 1) * step, canvas.height); ++py)
                for (int px = x * step; px < std::min((x + 1) * step, canvas.width); ++px, ++count) {
                    const Vec light = canvas.at(px, py).light;
                    sum += light * std::min(1.F, 24 / std::max(luma(light), 1e-3F));
                }
            veil.at(x, y) = sum * (1 / float(count));
        }
    });
    return veil;
}
// One running average along a line of cells.
void smear(Vec* cells, int count, int stride, int radius, std::vector<Vec>& line) {
    line.resize(std::size_t(count));
    const auto cell = [&](int i) { return cells[std::ptrdiff_t(std::clamp(i, 0, count - 1)) * stride]; };
    Vec sum;
    for (int i = -radius; i <= radius; ++i)
        sum += cell(i);
    for (int i = 0; i < count; ++i) {
        line[std::size_t(i)] = sum * (1 / float(2 * radius + 1));
        sum += cell(i + radius + 1) - cell(i - radius);
    }
    for (int i = 0; i < count; ++i)
        cells[std::ptrdiff_t(i) * stride] = line[std::size_t(i)];
}
Veil softened(Veil veil, int across, int down) {
    eachRow(veil.height, [&](int y) {
        std::vector<Vec> line;
        for (int pass = 0; pass < 3; ++pass)
            smear(&veil.at(0, y), veil.width, 1, across, line);
    });
    if (down)
        eachRow(veil.width, [&](int x) {
            std::vector<Vec> line;
            for (int pass = 0; pass < 3; ++pass)
                smear(&veil.at(x, 0), veil.height, veil.width, down, line);
        });
    return veil;
}
Veil spill(const Canvas& canvas, const Grade& grade) {
    const Veil base = shrink(canvas, std::max(1, int(canvas.reach / 90)));
    const float unit = std::max(1.F, float(std::min(base.width, base.height)) / 180);
    const auto near = softened(base, int(unit), int(unit)),
               wide = softened(base, int(5 * unit), int(5 * unit)),
               broad = softened(base, int(16 * unit), int(16 * unit));
    Veil hot = base;
    for (auto& cell : hot.cells)
        cell = cell * ramp(1.2F, 5, luma(cell));
    hot = softened(std::move(hot), int(34 * unit), 0);
    Veil sum = base;
    for (std::size_t i = 0; i < sum.cells.size(); ++i)
        sum.cells[i] =
            (near.cells[i] * .4F + wide.cells[i] * .35F + broad.cells[i] * .25F) * grade.bloom +
            hot.cells[i] * grade.streak;
    return sum;
}
// Filmic response that lets bright colors roll off toward white.
float film(float x) {
    x = std::max(x, 0.F);
    return sat(x * (2.51F * x + .03F) / (x * (2.43F * x + .59F) + .14F));
}
int encode(float linear, float dither) {
    const float light =
        linear <= .0031308F ? linear * 12.92F : 1.055F * std::pow(linear, 1 / 2.4F) - .055F;
    return std::clamp(int(light * 255 + dither), 0, 255);
}
QImage develop(const Canvas& canvas, const Grade& grade) {
    const Veil veil = spill(canvas, grade);
    const float sx = float(veil.width) / float(canvas.width),
                sy = float(veil.height) / float(canvas.height);
    const float corner = square(canvas.u(0)) + square(canvas.v(0));
    QImage out(canvas.width, canvas.height, QImage::Format_RGB32);
    if (out.isNull())
        throw std::runtime_error("There was not enough memory for a motion frame.");
    auto* bits = out.bits();
    const auto stride = out.bytesPerLine();
    eachRow(canvas.height, [&](int y) {
        auto* line = reinterpret_cast<QRgb*>(bits + stride * y);
        for (int x = 0; x < canvas.width; ++x) {
            const float fx = float(x) + .5F, fy = float(y) + .5F;
            const float edge = (square(canvas.u(fx)) + square(canvas.v(fy))) / std::max(corner, 1e-6F);
            const Vec light =
                (canvas.at(x, y).light * (1 - grade.bloom) + veil.sample(fx * sx, fy * sy)) *
                (grade.exposure * (1 - grade.vignette * edge));
            const float dither = chance(x, y, 77);
            line[x] = qRgb(encode(film(light.x), dither), encode(film(light.y), dither),
                           encode(film(light.z), dither));
        }
    });
    return out;
}

// Sky ---------------------------------------------------------------------------------------------

struct Heaven {
    Vec sun, zenith, horizon, warmth;
    float cover = .5F, drift = 0, scale = 1;
    int salt = 0;

    struct Cloud {
        float body = 0, front = 0; // Thickness here, and between here and the sun.
    };
    Cloud cloud(Vec d, int octaves) const {
        const float reach = scale / (d.y + .07F);
        float x = d.x * reach + drift * .4F, z = d.z * reach * 1.35F + drift;
        const float bend = slope(x * .55F, z * .55F, salt + 40).value;
        x += bend * 1.1F;
        z += bend * .6F;
        const float open = .62F - .3F * cover;
        const auto thickness = [&](float px, float pz, int count) {
            return ramp(open, open + .34F, layers(px, pz, count, salt));
        };
        return {thickness(x, z, octaves),
                thickness(x + sun.x * .3F, z + sun.z * .3F, std::max(2, octaves - 2))};
    }
    Vec look(Vec d, int octaves) const {
        const float mu = dot(d, sun), up = std::max(d.y, 0.F), low = std::exp(-up * 5.2F);
        const float toward = .28F + .72F * square(.5F + .5F * mu);
        const float near2 = square(std::max(mu, 0.F)), near8 = square(near2) * square(near2);
        const float near32 = square(square(near8)), near512 = square(square(square(square(near32))));
        Vec light = zenith * (1 - .7F * low) + horizon * (low * toward);
        light += warmth * (.05F * near8 + .16F * near32 + 1.1F * near512);
        const float disc = ramp(.99972F, .99984F, mu) * 16;
        if (octaves <= 0 || d.y < .004F)
            return light + warmth * disc;
        const auto [body, front] = cloud(d, octaves);
        const float through = std::exp(-3.6F * body), lit = std::exp(-2.1F * front);
        const Vec puff =
            zenith * .5F + horizon * (.2F * toward) +
            warmth * (toward * (.05F + .3F * lit) + through * (.7F * near32 + .25F * near8));
        const float fade = body * ramp(.004F, .09F, d.y) * .95F;
        return mix(light, puff, fade) + warmth * (disc * through * through);
    }
};

// A dome of light sampled by direction, for skies that are costly to compute and also reflected.
struct Dome {
    static constexpr float Spread = 1.4F; // Radians to either side of straight ahead.
    Veil veil;

    template <class Light> Dome(int width, int height, const Light& light) : veil{width, height, {}} {
        veil.cells.resize(std::size_t(width) * std::size_t(height));
        eachRow(height, [&](int y) {
            const float up = square((float(y) + .5F) / float(height)), flat = std::sqrt(1 - up * up);
            for (int x = 0; x < width; ++x) {
                const float turn = ((float(x) + .5F) / float(width) * 2 - 1) * Spread;
                veil.at(x, y) = light(Vec{std::sin(turn) * flat, up, std::cos(turn) * flat});
            }
        });
    }
    Vec look(Vec d) const {
        const float turn = std::atan2(d.x, d.z) / Spread;
        return veil.sample((turn * .5F + .5F) * float(veil.width),
                           std::sqrt(sat(d.y)) * float(veil.height));
    }
};

void stars(Canvas& canvas, const Camera& camera, int count, Vec tint, int salt) {
    for (int i = 0; i < count; ++i) {
        const float height = chance(i, 1, salt) * 2 - 1, angle = chance(i, 2, salt) * 2 * Pi;
        const float flat = std::sqrt(1 - height * height);
        const Vec d{std::cos(angle) * flat, height, std::sin(angle) * flat};
        const Vec at = camera.place(camera.eye + d);
        if (at.z < .1F)
            continue;
        const float bright = std::pow(chance(i, 3, salt), 14.F);
        const Vec color = mix(mix(Vec{.7F, .82F, 1}, Vec{1, .8F, .6F}, chance(i, 4, salt)), tint, .3F);
        glow(canvas, at.x, at.y, .0026F + .0034F * bright, color * (.35F + 7 * bright), Far * .5F);
    }
}

// Land --------------------------------------------------------------------------------------------

struct Relief {
    int side;
    float cell, left, near, top = 0;
    std::vector<float> heights;
    std::vector<float> roofs; // The highest land in and around each block.
    static constexpr int Block = 8;
    static constexpr float Steepest = 1.7F; // Rise per run along the grid. Steeper rock breaks away.

    template <class Shape>
    Relief(int cells, float span, float x, float z, const Shape& shape)
        : side(cells), cell(span / float(cells)), left(x), near(z),
          heights(std::size_t(cells) * std::size_t(cells)) {
        eachRow(side, [&](int j) {
            for (int i = 0; i < side; ++i)
                at(i, j) = shape(left + float(i) * cell, near + float(j) * cell);
        });
    }
    float& at(int i, int j) { return heights[std::size_t(j) * std::size_t(side) + std::size_t(i)]; }
    float at(int i, int j) const { return heights[std::size_t(j) * std::size_t(side) + std::size_t(i)]; }
    float height(float x, float z) const { return blend(heights, x, z); }
    float blend(const std::vector<float>& field, float x, float z) const {
        const float gx = std::clamp((x - left) / cell, 0.F, float(side) - 1.001F);
        const float gz = std::clamp((z - near) / cell, 0.F, float(side) - 1.001F);
        const int i = int(gx), j = int(gz);
        const float* row = field.data() + std::size_t(j) * std::size_t(side) + std::size_t(i);
        const float fx = gx - float(i);
        return mix(mix(row[0], row[1], fx), mix(row[side], row[side + 1], fx), gz - float(j));
    }
    Vec normal(float x, float z, float reach) const {
        return unit({height(x - reach, z) - height(x + reach, z), 2 * reach,
                     height(x, z - reach) - height(x, z + reach)});
    }
    // Call once the land has its final shape.
    void settle() {
        // Two sweeps leave the highest land that never exceeds the steepest slope.
        const float step = Steepest * cell;
        const auto rest = [&](int i, int j, int back) {
            auto& here = at(i, j);
            if (i + back >= 0 && i + back < side)
                here = std::min(here, at(i + back, j) + step);
            if (j + back >= 0 && j + back < side)
                here = std::min(here, at(i, j + back) + step);
        };
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i)
                rest(i, j, -1);
        for (int j = side - 1; j >= 0; --j)
            for (int i = side - 1; i >= 0; --i)
                rest(i, j, 1);
        const int blocks = side / Block;
        std::vector<float> own(std::size_t(blocks) * std::size_t(blocks), -Far);
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i) {
                auto& roof = own[std::size_t(j / Block) * std::size_t(blocks) + std::size_t(i / Block)];
                roof = std::max(roof, at(i, j));
            }
        roofs = own;
        for (int j = 0; j < blocks; ++j)
            for (int i = 0; i < blocks; ++i)
                for (int n = 0; n < 9; ++n) {
                    const int x = std::clamp(i + n % 3 - 1, 0, blocks - 1),
                              z = std::clamp(j + n / 3 - 1, 0, blocks - 1);
                    auto& roof = roofs[std::size_t(j) * std::size_t(blocks) + std::size_t(i)];
                    roof = std::max(roof, own[std::size_t(z) * std::size_t(blocks) + std::size_t(x)]);
                }
        top = *std::max_element(own.begin(), own.end());
    }
    float roof(float x, float z) const {
        const int blocks = side / Block;
        const int i = std::clamp(int((x - left) / cell) / Block, 0, blocks - 1),
                  j = std::clamp(int((z - near) / cell) / Block, 0, blocks - 1);
        return roofs[std::size_t(j) * std::size_t(blocks) + std::size_t(i)];
    }
    // How much of the sky a place sees. Ribs stand above one, gullies fall below it.
    float openness(float x, float z, float reach, float strength) const {
        const float around = .25F * (height(x - reach, z) + height(x + reach, z) + height(x, z - reach) +
                                     height(x, z + reach));
        return 1 + (height(x, z) - around) * strength;
    }
    // Leaps over air that is certainly empty, then walks no further than the slope allows. Pixel is
    // the width of one at a distance of one, below which nothing can be seen.
    float strike(Vec o, Vec d, float from, float limit, float pixel) const {
        const float leap = float(Block) * cell / std::max(std::sqrt(d.x * d.x + d.z * d.z), .05F),
                    dip = std::min(d.y * leap, 0.F);
        // Along a diagonal the grid slope applies twice, less the share of each axis.
        const float safe = 1 / (Steepest * (std::abs(d.x) + std::abs(d.z)) + std::max(-d.y, 0.F) + .05F);
        float last = from, t = from;
        while (t < limit) {
            const Vec p = o + d * t;
            if (p.y > top && d.y >= 0)
                return Far;
            if (p.y + dip > roof(p.x, p.z)) {
                last = t;
                t += leap;
                continue;
            }
            const float gap = p.y - height(p.x, p.z);
            if (gap < .15F * pixel * t)
                return refine(o, d, last, t);
            last = t;
            t += std::max(gap * safe, std::min(1.6F * pixel * t + .0005F, 1.6F * cell));
        }
        return Far;
    }

  private:
    float refine(Vec o, Vec d, float above, float below) const {
        for (int i = 0; i < 6; ++i) {
            const float middle = .5F * (above + below);
            const Vec p = o + d * middle;
            (p.y > height(p.x, p.z) ? above : below) = middle;
        }
        return below;
    }
};
// Rain finds its way downhill, carving gullies and leaving fans. This is what makes noise look
// like a mountain.
void weather(Relief& land, int drops, int salt) {
    const auto cells = float(land.side);
    const auto share = [&](float x, float z, float amount) {
        const int i = int(x), j = int(z);
        const float fx = x - float(i), fz = z - float(j);
        land.at(i, j) += amount * (1 - fx) * (1 - fz);
        land.at(i + 1, j) += amount * fx * (1 - fz);
        land.at(i, j + 1) += amount * (1 - fx) * fz;
        land.at(i + 1, j + 1) += amount * fx * fz;
    };
    const auto height = [&](float x, float z) {
        return land.height(land.left + x * land.cell, land.near + z * land.cell);
    };
    for (int drop = 0; drop < drops; ++drop) {
        float x = 2 + chance(drop, 1, salt) * (cells - 5), z = 2 + chance(drop, 2, salt) * (cells - 5);
        float dx = 0, dz = 0, water = 1, load = 0, speed = 1, here = height(x, z);
        for (int step = 0; step < 46 && here > .002F; ++step) {
            const float gx = height(x + 1, z) - height(x - 1, z),
                        gz = height(x, z + 1) - height(x, z - 1);
            dx = dx * .3F - gx * .7F;
            dz = dz * .3F - gz * .7F;
            const float pace = std::sqrt(dx * dx + dz * dz);
            if (pace < 1e-7F)
                break;
            const float nx = x + dx / pace, nz = z + dz / pace;
            if (!(nx > 2 && nz > 2 && nx < cells - 3 && nz < cells - 3))
                break;
            const float there = height(nx, nz), fall = here - there;
            const float room = std::max(fall, .0002F) * speed * water * 3;
            if (fall < 0 || load > room) {
                const float left = fall < 0 ? std::min(-fall, load) : (load - room) * .25F;
                share(x, z, left);
                load -= left;
            } else {
                const float taken = std::min((room - load) * .16F, fall * .22F);
                share(x, z, -taken);
                load += taken;
            }
            speed = std::sqrt(std::max(.05F, speed * speed + fall * 60));
            water *= .97F;
            x = nx;
            z = nz;
            here = height(x, z);
        }
    }
    land.settle();
}
// Ridged layers where steep ground gathers less detail, so crests stay sharp and slopes run clean.
float alpine(float x, float z, int octaves, int salt) {
    float sum = 0, gain = .5F, dx = 0, dz = 0;
    for (int o = 0; o < octaves; ++o) {
        const auto n = slope(x, z, salt + o);
        const float soft = std::sqrt(n.value * n.value + .0016F);
        dx += -2 * n.dx * n.value / soft * gain * 1.4F;
        dz += -2 * n.dy * n.value / soft * gain * 1.4F;
        sum += gain * (1 - 2 * soft) / (1 + .8F * (dx * dx + dz * dz));
        const float turnedX = 1.6F * x + 1.2F * z;
        z = 1.6F * z - 1.2F * x;
        x = turnedX;
        gain *= .44F;
    }
    return sum;
}
// Land takes a moment to form and never changes for a seed, so recent land is kept.
template <class Make> std::shared_ptr<const Relief> remembered(int kind, int salt, const Make& make) {
    struct Entry {
        int kind, salt;
        std::shared_ptr<const Relief> land;
    };
    static std::mutex guard;
    static std::vector<Entry> recent;
    const std::lock_guard lock(guard);
    for (const auto& entry : recent)
        if (entry.kind == kind && entry.salt == salt)
            return entry.land;
    if (recent.size() >= 4)
        recent.erase(recent.begin());
    recent.push_back({kind, salt, std::make_shared<const Relief>(make())});
    return recent.back().land;
}
// For every point of land, the height below which the sun is hidden. One lookup then answers
// whether any point in the air is lit, which makes shadows and light shafts affordable.
struct Dusk {
    const Relief& land;
    std::vector<float> line;

    Dusk(const Relief& relief, Vec sun) : land(relief), line(relief.heights) {
        const float across = sun.x / sun.z, drop = sun.y / sun.z * land.cell;
        for (int j = land.side - 2; j >= 0; --j) {
            const float* behind = line.data() + std::size_t(j + 1) * std::size_t(land.side);
            float* row = line.data() + std::size_t(j) * std::size_t(land.side);
            for (int i = 0; i < land.side; ++i) {
                const float from = std::clamp(float(i) + across, 0.F, float(land.side) - 1.001F);
                const int k = int(from);
                row[i] = std::max(row[i], mix(behind[k], behind[k + 1], from - float(k)) - drop);
            }
        }
    }
    float lit(Vec p, float softness) const {
        return ramp(-.2F * softness, softness, p.y - land.blend(line, p.x, p.z));
    }
};

// A few birds circling, each a pair of beating wings.
struct Flock {
    Vec center, tint;
    float spread, span;
    int count, salt;
};
void fly(Canvas& canvas, const Camera& camera, const Flock& flock, float time) {
    for (int i = 0; i < flock.count; ++i) {
        const float key = chance(i, 1, flock.salt),
                    turn = 2 * Pi * chance(i, 2, flock.salt) + time * (1.1F + .5F * key),
                    r = flock.spread * (.35F + .65F * chance(i, 3, flock.salt));
        const Vec p = flock.center + Vec{std::cos(turn) * r,
                                         (chance(i, 4, flock.salt) - .5F + .16F * std::sin(turn * 2)) *
                                             flock.spread * .5F,
                                         std::sin(turn) * r};
        const Vec at = camera.place(p);
        const float size = flock.span * camera.lens / std::max(at.z, 1e-3F) * canvas.reach,
                    cx = canvas.x(at.x), cy = canvas.y(at.y);
        if (at.z < flock.span * 8 || size < .8F || !(std::abs(cx) < 1e5F && std::abs(cy) < 1e5F))
            continue;
        const float beat = .16F + .42F * std::sin(time * (120 + 30 * key) + key * 40), soft = .8F / size,
                    away = length(p - camera.eye);
        for (int y = std::max(0, whole(cy - size)); y < std::min(canvas.height, whole(cy + size) + 1);
             ++y)
            for (int x = std::max(0, whole(cx - size)); x < std::min(canvas.width, whole(cx + size) + 1);
                 ++x) {
                const float across = std::abs(float(x) + .5F - cx) / size,
                            up = (cy - float(y) - .5F) / size;
                const float wing = beat * (across * 1.5F - across * across * .9F),
                            thick = .13F * (1 - across) + .02F;
                auto& pixel = canvas.at(x, y);
                if (across < 1 && pixel.depth > away)
                    pixel.light = mix(pixel.light, flock.tint,
                                      ramp(thick + soft, thick - soft, std::abs(up - wing)) *
                                          std::min(1.F, size * .3F));
            }
    }
}

struct Pine {
    Vec foot;
    float height, key, away;
};
// Position within a tier of branches. Across runs from -1 to 1 and up from 0 to 1.
float pineTier(const Pine& pine, float across, float up) {
    const float tiers = 8 + 5 * pine.key, droop = .055F * std::abs(across) / (1.15F - up);
    return fraction((up + droop) * tiers + .7F * slope(up * 9, pine.key * 60 + across * 1.3F, 6).value +
                    pine.key * 9);
}
float pineCover(const Pine& pine, float across, float up, float soft) {
    if (up < 0 || up > 1)
        return 0;
    const float ragged = slope(across * 8 + pine.key * 50, up * 38, 5).value;
    const float reach =
        std::pow(1 - up, .85F) * (.55F + .45F * (1 - pineTier(pine, across, up))) * (1 + .6F * ragged);
    const float trunk = up < .1F ? .05F : 0;
    return ramp(-soft, soft, std::max(reach, trunk) - std::abs(across));
}
template <class Color>
void plant(Canvas& canvas, const Camera& camera, std::vector<Pine> pines, const Color& color) {
    std::erase_if(pines, [&](Pine& pine) {
        pine.away = length(pine.foot - camera.eye);
        return camera.place(pine.foot).z < .02F;
    });
    std::sort(pines.begin(), pines.end(), [](const Pine& a, const Pine& b) { return a.away > b.away; });
    constexpr int Band = 24;
    eachRow((canvas.height + Band - 1) / Band, [&](int band) {
        for (const auto& pine : pines) {
            const Vec foot = camera.place(pine.foot),
                      tip = camera.place(pine.foot + Vec{0, pine.height, 0});
            const float bottom = canvas.y(foot.y), size = bottom - canvas.y(tip.y), wide = size * .23F;
            const float middle = canvas.x(foot.x);
            if (size < 1.5F || middle + wide < 0 || middle - wide > float(canvas.width))
                continue;
            const int first = std::max(band * Band, whole(bottom - size));
            const int last = std::min({(band + 1) * Band, canvas.height, whole(bottom) + 1});
            for (int y = first; y < last; ++y) {
                const float up = (bottom - float(y) - .5F) / size;
                for (int x = std::max(0, whole(middle - wide));
                     x < std::min(canvas.width, whole(middle + wide) + 2); ++x) {
                    const float across = (float(x) + .5F - middle) / wide;
                    auto& pixel = canvas.at(x, y);
                    if (pixel.depth < pine.away)
                        continue;
                    const float cover = pineCover(pine, across, up, 1 / wide + .02F);
                    if (cover <= 0)
                        continue;
                    pixel.light = mix(pixel.light, color(pine, across, up), cover);
                    if (cover > .5F)
                        pixel.depth = pine.away;
                }
            }
        }
    });
}

// Ridge: first light over an alpine lake ----------------------------------------------------------

class Ridge {
  public:
    explicit Ridge(const Mood& given)
        : mood(given), day(mood.time), heaven(sunrise(given)),
          land(remembered(0, mood.salt, [&] { return carve(mood.salt); })), dusk(*land, heaven.sun) {
        const float go = mood.travel();
        const Vec eye{.2F - .30F * go, .10F + .24F * go * (.6F + .4F * go / 1.8F), -.6F + 2.1F * go};
        camera =
            aim(eye, {mix(-.9F, .1F, mood.breadth()) - .25F * go, eye.y + 1.72F - .25F * go, eye.z + 9},
                1.7F, .012F * std::sin(go * 2.2F));
        ambient = heaven.zenith * 1.25F + heaven.horizon * .13F;
    }
    Shade operator()(float u, float v) const {
        const Vec d = camera.ray(u, v);
        const float water = d.y < 0 ? -camera.eye.y / d.y : Far; // Land below the water never shows.
        const float ground =
            land->strike(camera.eye, d, .03F, std::min(Reach, water), mood.pixel(camera.lens));
        if (water < std::min(ground, Reach))
            return {air(camera.eye, d, water, lake(camera.eye + d * water, d, water)), water};
        if (ground < Far)
            return {air(camera.eye, d, ground, slopes(camera.eye + d * ground, ground)), ground};
        return {air(camera.eye, d, Reach, heaven.look(d, 6)), Far};
    }
    void finish(Canvas& canvas) const {
        std::vector<Pine> pines;
        for (int i = 0; i < 9000; ++i) {
            const float z = -.4F + 9.5F * square(chance(i, 11, mood.salt)), side = i % 2 ? 1.F : -1.F;
            const float x =
                middle(z) + side * (shore(z) + .02F + 2.7F * std::pow(chance(i, 12, mood.salt), 1.6F));
            const float y = land->height(x, z);
            if (y > .006F && y < .62F && land->normal(x, z, .03F).y > .70F)
                pines.push_back({{x, y - .002F, z},
                                 .05F + .065F * chance(i, 13, mood.salt),
                                 chance(i, 14, mood.salt),
                                 0});
        }
        plant(canvas, camera, std::move(pines), [&](const Pine& pine, float across, float up) {
            const Vec p = pine.foot + Vec{0, pine.height * up, 0};
            const float rim = ramp(.1F, .9F, across * -1 + up * .6F);
            const Vec leaf = pine.key > .7F ? Vec{.55F, .30F, .07F} : Vec{.08F, .12F, .08F};
            const float shade = .45F + .55F * (1 - pineTier(pine, across, up));
            const Vec needles =
                leaf * (ambient * (1.1F * shade) +
                        heaven.warmth * (dusk.lit(p, .05F) * (.12F + .6F * rim) * shade));
            return air(camera.eye, unit(p - camera.eye), pine.away, needles, 3);
        });
        fly(canvas, camera,
            {camera.eye + Vec{.35F * mood.breadth() - .2F * mood.travel(), .74F, 2.3F}, ambient * .06F,
             .5F, .022F, 9, mood.salt + 15},
            mood.time);
    }
    Grade grade() const { return {.exposure = mix(1.45F, .98F, day), .bloom = .17F, .vignette = .32F}; }

  private:
    static constexpr float Reach = 24;
    Mood mood;
    float day;
    Heaven heaven;
    std::shared_ptr<const Relief> land;
    Dusk dusk;
    Camera camera;
    Vec ambient;

    static float middle(float z) { return .42F * std::sin(z * .42F) * ramp(1, 5, z); }
    static float shore(float z) {
        return mix(.74F, 1.62F, ramp(-.8F, 2.6F, z)) * ramp(9.2F, 5.6F, z) + .02F;
    }
    static Heaven sunrise(const Mood& mood) {
        const float day = mood.time, height = mix(.022F, .225F, day);
        const Vec light = mix(Vec{1, .5F, .22F}, mood.accent, .72F);
        return {.sun = unit({-.33F * mix(.72F, 1, mood.breadth()), height, 1}),
                .zenith = mix(Vec{.10F, .2F, .5F}, mood.sky, .72F) *
                          (mix(.10F, .34F, day) * (.5F + .5F * mood.air)),
                .horizon = mix(light, mood.sky, .18F) * mix(.55F, .95F, day),
                .warmth = light * mix(1.5F, 3.1F, day),
                .cover = .62F,
                .drift = .55F * mood.travel() + 9 * mood.chanceOf(1),
                .scale = .9F,
                .salt = mood.salt + 300};
    }
    static Relief carve(int salt) {
        const float shift = 40 * chance(1, 2, salt), lean = chance(3, 4, salt) - .5F;
        Relief land(1024, 26, -13, -2, [&](float x, float z) {
            const float off =
                std::abs(x - middle(z)) + .35F * slope(x * 1.4F, z * 1.4F, salt + 60).value;
            const float wall = ramp(shore(z), shore(z) + 5.2F, off),
                        bank = ramp(shore(z) - .1F, shore(z) + .5F, off);
            const float rugged = alpine(x * .34F + shift, z * .34F, 9, salt);
            const auto peak = [&](float px, float pz, float height, float width) {
                const float away = (square(x - px) + square(z - pz)) / (width * width);
                return height * std::exp(-std::pow(std::sqrt(away + .12F) - .346F, 1.15F));
            };
            const float crown =
                std::max({peak(2.4F + lean, 10.8F, 4.3F, 2.9F), peak(5.6F, 13.5F, 4.3F, 3.0F),
                          peak(-7.2F, 11.5F + lean, 4.0F, 2.8F), peak(8.4F, 8.8F, 3.2F, 2.6F),
                          peak(-1.2F + lean, 16.5F, 3.2F, 2.6F), peak(-6.2F, 20, 2.0F, 3)});
            return -.05F + .12F * bank +
                   (wall * (.08F + 1.25F * rugged) +
                    crown * (.42F + .92F * rugged) *
                        std::max(ramp(6.5F, 10, z), ramp(shore(z) - .05F, shore(z) + 2.3F, off))) *
                       ramp(12.9F, 10.5F, std::abs(x));
        });
        weather(land, 150000, salt + 90);
        return land;
    }
    // Light gathered along a ray: shafts between the peaks and mist on the water.
    Vec air(Vec o, Vec d, float distance, Vec behind, int steps = 11) const {
        const float mu = std::max(dot(d, heaven.sun), 0.F),
                    beam = .16F + .55F * std::pow(mu, 5.F) + 1.5F * std::pow(mu, 40.F);
        const Vec shaft = heaven.warmth * (beam * .46F), veil = ambient * .8F + heaven.horizon * .05F;
        Vec sum;
        float clear = 1, last = 0;
        for (int i = 1; i <= steps; ++i) {
            const float t = distance * square(float(i) / float(steps)), step = t - last;
            const Vec p = o + d * (last + step * .5F);
            last = t;
            const float low = std::exp(-std::max(p.y, 0.F) * 12);
            const float wisps =
                low > .04F
                    ? sat(1.3F +
                          3 * slope(p.x * 2.1F + mood.travel() * .5F, p.z * 1.5F, mood.salt + 70).value)
                    : 0;
            const float thick = .034F * std::exp(-std::max(p.y, 0.F) * .75F) + .24F * low * wisps;
            const float kept = std::exp(-thick * step);
            sum += (veil + shaft * dusk.lit(p, .22F)) * (clear * (1 - kept));
            clear *= kept;
        }
        return sum + behind * clear;
    }
    Vec slopes(Vec p, float distance) const {
        const float grain = std::max(.012F, distance * .0016F), detail = ramp(9, 1, distance);
        const Vec shape = land->normal(p.x, p.z, grain), broad = land->normal(p.x, p.z, .07F);
        const auto rough = slope(p.x * 26, p.z * 26 + p.y * 14, mood.salt + 80),
                   fine = slope(p.x * 90, p.z * 90, mood.salt + 81);
        const Vec n = unit(shape + Vec{rough.dx + fine.dx * .5F, 0, rough.dy + fine.dy * .5F} *
                                       (.12F * detail + .085F));
        const float strata = .45F + 1.1F * layers(p.y * 11 + p.x * .6F, p.z * .8F, 3, mood.salt + 82);
        Vec albedo = mix(Vec{.15F, .14F, .15F}, Vec{.27F, .23F, .22F}, rough.value + .5F) * strata;
        const float meadow = ramp(1.0F, .3F, p.y + rough.value * .3F) * ramp(.6F, .85F, broad.y);
        const float gold = ramp(-.05F, .25F, slope(p.x * 2.3F, p.z * 2.3F, mood.salt + 84).value);
        albedo = mix(albedo, mix(Vec{.06F, .085F, .05F}, Vec{.30F, .19F, .06F}, gold * .45F), meadow);
        albedo =
            mix(Vec{.05F, .05F, .055F}, albedo, ramp(.004F, .035F, p.y)); // Wet gravel at the water.
        const float line = .62F + .7F * (layers(p.x * 1.3F, p.z * 1.3F, 3, mood.salt + 83) - .5F);
        const float snow = ramp(line, line + .55F, p.y) *
                           ramp(.50F, .68F, broad.y * .6F + n.y * .4F + .22F * rough.value);
        albedo = mix(albedo, Vec{.86F, .89F, .95F}, snow);
        const float facing = std::max(dot(n, heaven.sun), 0.F), wrap = dot(n, heaven.sun) * .5F + .5F;
        const float lit = dusk.lit(p + n * .02F, .05F);
        // Before the valley wakes, daylight has already found the high faces and works its way down.
        const float reached = mix(3.3F, .55F, day),
                    early = ramp(reached - .5F, reached + .7F, p.y) * ramp(.0F, .25F, day);
        const float glowing = std::max(dot(n, unit({-.86F, .30F, -.12F})), 0.F);
        const Vec key =
            heaven.warmth * (lit * (facing * 1.7F + .06F * snow * wrap) + early * glowing * .42F);
        // Gullies see less of the sky than ribs do.
        const float open = std::clamp(land->openness(p.x, p.z, .085F, 22), .35F, 1.7F);
        // The sky opposite the sun glows too, and fills the faces turned toward the camera.
        const float back = std::max(dot(n, unit({-.75F, .30F, -.58F})), 0.F) * ramp(-.1F, .9F, p.y);
        return albedo * (key + (ambient * (.5F + .5F * n.y) +
                                mix(heaven.horizon, heaven.warmth, .3F) * (.26F * back)) *
                                   open);
    }
    Vec lake(Vec p, Vec d, float distance) const {
        const float calm = 1 / (1 + distance * 1.4F), drift = mood.travel() * 1.6F;
        const auto broad = slope(p.x * 9 + drift, p.z * 22 - drift, mood.salt + 90),
                   small = slope(p.x * 34 - drift * 2, p.z * 80, mood.salt + 91);
        const Vec n = unit({(broad.dx * .5F + small.dx * .35F) * .022F * calm + broad.dx * .002F, 1,
                            (broad.dy * .5F + small.dy * .35F) * .03F * calm + broad.dy * .003F});
        Vec r = mirror(d, n);
        r.y = std::max(r.y, .002F);
        r = unit(r);
        const float hit =
            land->strike(p + Vec{0, .001F, 0}, r, .01F, Reach, 2 * mood.pixel(camera.lens));
        const Vec seen = hit < Far ? air(p, r, hit, slopes(p + r * hit, hit + distance), 5)
                                   : air(p, r, Reach, heaven.look(r, 4), 5);
        const float fresnel = .05F + .95F * std::pow(1 - sat(-dot(d, n)), 4.F);
        const Vec deep =
            (mix(Vec{.02F, .08F, .09F}, mood.sky, .3F) * .16F) * (ambient + Vec{.3F, .3F, .3F});
        return mix(deep, seen * .92F, fresnel);
    }
};

// Orbit: the sun clears the limb of a ringed giant ------------------------------------------------

class Orbit {
  public:
    explicit Orbit(const Mood& given) : mood(given) {
        const float go = mood.travel(), b = mood.breadth();
        sun = unit({std::sin(SunTurn), .085F, std::cos(SunTurn)});
        const float turn = -.21F + .50F * go, away = 3.15F - .55F * go;
        const Vec eye{std::sin(turn) * away, .42F - .21F * go, -std::cos(turn) * away};
        const float ahead = -turn + mix(.10F, .30F, b);
        camera = aim(eye, eye + Vec{std::sin(ahead), -.045F, std::cos(ahead)}, 1.55F, -.2F + .1F * go);
        light = mix(Vec{1, .86F, .7F}, mood.accent, .45F) * 3.2F;
        haze = mix(Vec{.3F, .55F, 1}, mood.sky, .7F);
        cream = mix(Vec{1, .84F, .64F}, mood.accent, .42F);
        rust = mix(Vec{.62F, .3F, .16F}, mood.accent, .6F) * .62F;
        slate = mix(Vec{.35F, .45F, .6F}, mood.sky, .5F) * .6F;
        moon = {-1.75F * mix(.45F, 1, b) + .16F * go, .98F - .05F * go, .35F};
        backdrop = nebula();
    }
    Shade operator()(float u, float v) const {
        const Vec d = camera.ray(u, v), o = camera.eye;
        const float middle = -dot(o, d), miss2 = dot(o, o) - middle * middle;
        Shade out{space(u, v, d)};
        const float globe = miss2 < 1 && middle > 0 ? middle - std::sqrt(1 - miss2) : Far;
        if (globe < Far)
            out = {planet(o + d * globe, d), globe};
        else if (middle > 0)
            out.light += limb(o + d * middle, std::sqrt(miss2) - 1, d);
        const Vec toMoon = moon - o;
        const float along = dot(toMoon, d), off2 = dot(toMoon, toMoon) - along * along;
        if (off2 < MoonSize * MoonSize && along > 0 && along < out.depth) {
            const float t = along - std::sqrt(MoonSize * MoonSize - off2);
            out = {cratered(unit(o + d * t - moon)), t};
        }
        const float plane = -o.y / d.y;
        if (plane > .02F && plane < out.depth) {
            const Vec p = o + d * plane;
            const float r = std::sqrt(p.x * p.x + p.z * p.z), thick = ring(r, plane);
            if (thick > .003F) {
                out.light = mix(out.light * (1 - thick * .6F), ice(p, r, d, plane), thick);
                if (thick > .5F)
                    out.depth = std::min(out.depth, plane + .4F);
            }
        }
        return out;
    }
    void finish(Canvas& canvas) const {
        stars(canvas, camera, 5200, haze, mood.salt + 5);
        rocks(canvas);
        const Vec at = camera.place(camera.eye + sun);
        const float seen = clearance();
        if (at.z > 0 && seen > 0)
            flare(canvas, at, seen);
    }
    Grade grade() const { return {.exposure = 1.05F, .bloom = .15F, .streak = .05F, .vignette = .3F}; }

  private:
    static constexpr float SunTurn = .40F, MoonSize = .13F, Inner = 1.28F, Outer = 2.42F;
    Mood mood;
    Camera camera;
    Vec sun, light, haze, cream, rust, slate, moon;
    Veil backdrop{};

    // How far the sun has cleared the planet, from hidden to fully out.
    float clearance() const {
        const float middle = -dot(camera.eye, sun);
        return ramp(-.012F, .035F, length(camera.eye + sun * middle) - 1);
    }
    Veil nebula() const {
        Veil veil{240, 240, std::vector<Vec>(240 * 240)};
        const float wide = canvasReach(float(mood.size.width())),
                    tall = canvasReach(float(mood.size.height()));
        const Vec warm = turned(mood.accent, -.25F), cool = haze;
        eachRow(veil.height, [&](int y) {
            for (int x = 0; x < veil.width; ++x) {
                const Vec d =
                    camera.ray(((float(x) + .5F) / 120 - 1) * wide, (1 - (float(y) + .5F) / 120) * tall);
                const Vec q = d * 2.3F + Vec{mood.chanceOf(1) * 30, 3, 7};
                const float bend = layers(q * 1.3F, 3, mood.salt + 20);
                const float gas = layers(q + Vec{bend, bend * 1.6F, -bend} * 1.5F, 5, mood.salt + 21);
                const float dust = layers(q * 1.9F + Vec{4, bend * 2, 1}, 5, mood.salt + 22);
                const float river = hump(d.y * .8F + d.x * .45F - .12F + (bend - .5F) * .6F, .42F);
                const float cloud = ramp(.42F, .85F, gas) * (.18F + river),
                            lane = 1 - .8F * ramp(.45F, .72F, dust) * river;
                veil.at(x, y) =
                    (mix(cool, warm, ramp(.5F, .8F, gas * .6F + bend * .5F)) * (cloud * .5F) +
                     cool * (.012F + .05F * river)) *
                    (lane * (.55F + .45F * mood.air));
            }
        });
        return veil;
    }
    float canvasReach(float pixels) const {
        const float w = float(mood.size.width()), h = float(mood.size.height());
        return pixels / std::min(h, std::sqrt(w * h));
    }
    Vec space(float u, float v, Vec d) const {
        const float x = u / canvasReach(float(mood.size.width())) * .5F + .5F;
        const float y = .5F - v / canvasReach(float(mood.size.height())) * .5F;
        const float mu = std::max(dot(d, sun), 0.F), seen = clearance();
        const float disc = ramp(.99985F, .99992F, mu) * 60;
        const float near =
            std::pow(mu, 26.F) * .035F + std::pow(mu, 160.F) * .10F + std::pow(mu, 1500.F) * 1.1F;
        return backdrop.sample(x * 240, y * 240) + light * (disc + near * seen);
    }
    // The thin shell of air around the planet, brightest where the sun shines through it.
    Vec limb(Vec closest, float above, Vec d) const {
        const float day = ramp(-.35F, .5F, dot(unit(closest), sun)),
                    through = std::pow(std::max(dot(d, sun), 0.F), 6.F);
        const float shell = std::exp(-above * 75) * .9F + std::exp(-above * 16) * .1F;
        const float burst = std::pow(std::max(dot(d, sun), 0.F), 60.F);
        return (haze * (day * (.5F + 2.2F * through)) + light * (.9F * burst * day)) * shell;
    }
    float ring(float r, float distance) const {
        if (r < Inner || r > Outer)
            return 0;
        const float fine = ramp(3.2F, .3F, distance);
        const float bands = .55F * slope(r * 13, 3, mood.salt + 30).value +
                            .4F * slope(r * 47, 9, mood.salt + 31).value +
                            fine * (.35F * slope(r * 170, 1, mood.salt + 32).value +
                                    .25F * slope(r * 520, 1, mood.salt + 33).value);
        const float gap = 1 - .93F * ramp(.034F, .022F, std::abs(r - 1.98F)) -
                          .7F * ramp(.012F, .006F, std::abs(r - 2.27F));
        const float body = mix(.32F, .82F, ramp(1.36F, 1.62F, r)) - .2F * ramp(2.02F, 2.4F, r);
        return sat(body + bands * .9F) * std::max(gap, 0.F) * ramp(Inner, Inner + .05F, r) *
               ramp(Outer, Outer - .02F, r);
    }
    Vec ice(Vec p, float r, Vec d, float distance) const {
        // The planet's shadow falls across the rings behind it.
        const float middle = -dot(p, sun);
        const float lit = middle > 0 ? ramp(-.02F, .03F, length(p + sun * middle) - 1) : 1;
        const float glowing = .36F + 1.7F * std::pow(std::max(dot(d, sun), 0.F), 5.F);
        float grit = 1;
        if (const float close = ramp(1.5F, .15F, distance); close > 0)
            grit += close * (1.1F * slope(p.x * 90, p.z * 90, mood.salt + 34).value +
                             1.3F * slope(p.x * 260, p.z * 260, mood.salt + 35).value);
        const Vec tint = mix(cream, slate * 1.5F, .5F + .9F * slope(r * 6, 1, mood.salt + 36).value);
        const float grooves = .72F + .9F * slope(r * 31, 2, mood.salt + 37).value;
        return tint * light * (lit * glowing * grit * grooves * .27F) + haze * (.016F * grit);
    }
    Vec planet(Vec n, Vec d) const {
        const float spin = mood.travel() * .22F, cosine = std::cos(spin), sine = std::sin(spin);
        const Vec q{n.x * cosine - n.z * sine, n.y, n.x * sine + n.z * cosine};
        // Storm belts shear past each other, so the noise is stretched along them.
        const Vec flow{q.x * 2.6F, q.y * 7.5F, q.z * 2.6F};
        const float eddy = layers(flow, 4, mood.salt + 40) - .5F;
        const float curl =
            layers(Vec{q.x * 5, q.y * 20, q.z * 5} + Vec{eddy, eddy, -eddy} * 3.4F, 5, mood.salt + 41) -
            .5F;
        const Vec eye = unit({std::sin(StormTurn), -.36F, -std::cos(StormTurn)});
        const Vec gap = q - eye;
        const float storm = std::sqrt(square(gap.x) + square(gap.z) + square(gap.y * 1.9F)),
                    spot = ramp(.27F, .12F, storm);
        const float lat =
            q.y + .055F * eddy + .02F * curl + spot * .05F * std::sin(storm * 60 + eddy * 6);
        const float belts = .5F + .75F * slope(lat * 7.5F, 2, mood.salt + 42).value +
                            .42F * slope(lat * 21, 4, mood.salt + 43).value + .22F * curl;
        Vec tint = mix(rust, cream, ramp(.22F, .7F, belts));
        tint = mix(tint, slate, .75F * ramp(.45F, .95F, std::abs(q.y)) + .25F * ramp(.6F, .9F, belts));
        tint = mix(tint, mix(rust * 1.5F, cream, ramp(.1F, .03F, storm) * .6F), spot * .75F) *
               (.86F + 1.1F * curl);

        const float facing = dot(n, sun), day = ramp(-.12F, .35F, facing) * std::max(facing + .1F, 0.F);
        const float up = -n.y / sun.y; // Where sunlight crossed the ring plane.
        const Vec crossing = n + sun * up;
        const float veiled =
            up > 0 ? 1 - .82F * ring(std::sqrt(crossing.x * crossing.x + crossing.z * crossing.z), 9)
                   : 1;
        const float rim = std::pow(1 - sat(-dot(n, d)), 3.5F);
        const float ringshine =
            (.030F + .05F * ramp(.0F, .5F, std::abs(n.y))) * ramp(.9F, .2F, std::abs(n.y));
        const float dusk = hump(facing - .02F, .13F);
        return tint * light * (day * veiled * 2.3F + ringshine * .8F) +
               tint * mix(light, turned(light, -.4F), .7F) * (dusk * .09F) +
               haze * (rim * (.05F + 1.5F * ramp(-.25F, .5F, facing)));
    }
    static constexpr float StormTurn = .28F;
    Vec cratered(Vec n) const {
        Vec bump = n;
        float shade = .75F + .5F * (layers(n * 4, 4, mood.salt + 50) - .5F);
        for (int i = 0; i < 26; ++i) {
            const float h = chance(i, 1, mood.salt + 51) * 2 - 1,
                        a = chance(i, 2, mood.salt + 51) * 2 * Pi, f = std::sqrt(1 - h * h);
            const Vec c{std::cos(a) * f, h, std::sin(a) * f};
            const float size = .08F + .3F * square(chance(i, 3, mood.salt + 51)),
                        away = length(n - c) / size;
            if (away > 1.3F)
                continue;
            const float wall = hump(away - .85F, .22F);
            bump += unit(c - n * dot(c, n)) * (wall * (away < .85F ? -.55F : .5F));
            shade *= 1 - .25F * ramp(1, .6F, away);
        }
        const float key = std::max(dot(unit(bump), sun), 0.F);
        return Vec{.55F, .52F, .5F} * shade * (light * key * .9F + haze * .035F);
    }

    // Rubble drifting past close to the camera.
    struct Rock {
        Vec at;
        float size, away;
        int key;
    };
    void rocks(Canvas& canvas) const {
        std::vector<Rock> field;
        for (int i = 0; i < 420; ++i) {
            const float turn = -Pi / 2 + (chance(i, 1, mood.salt + 60) - .5F) * 1.5F,
                        r = 1.9F + 1.25F * chance(i, 2, mood.salt + 60);
            const float drift = turn + mood.travel() * (.05F + .05F * chance(i, 7, mood.salt + 60));
            const Vec at{std::cos(drift) * r,
                         (chance(i, 3, mood.salt + 60) - .5F) * .3F +
                             .1F * square(chance(i, 8, mood.salt + 60)),
                         std::sin(drift) * r};
            const float size = .0035F + .026F * std::pow(chance(i, 4, mood.salt + 60), 7.F),
                        away = length(at - camera.eye);
            if (away > size * 5 + .05F && camera.place(at).z > .04F)
                field.push_back({at, size, away, i});
        }
        std::sort(field.begin(), field.end(),
                  [](const Rock& a, const Rock& b) { return a.away > b.away; });
        constexpr int Band = 24;
        eachRow((canvas.height + Band - 1) / Band, [&](int band) {
            for (const auto& rock : field)
                carve(canvas, rock, band * Band, std::min((band + 1) * Band, canvas.height));
        });
    }
    void carve(Canvas& canvas, const Rock& rock, int from, int to) const {
        const Vec at = camera.place(rock.at);
        const float cx = canvas.x(at.x), cy = canvas.y(at.y),
                    size = std::max(rock.size * camera.lens / at.z * canvas.reach * 1.25F, 1.F);
        const int left = std::max(0, whole(cx - size)),
                  right = std::min(canvas.width - 1, whole(cx + size));
        for (int y = std::max(from, whole(cy - size)); y < std::min(to, whole(cy + size) + 1); ++y)
            for (int x = left; x <= right; ++x) {
                auto& pixel = canvas.at(x, y);
                if (pixel.depth < rock.away)
                    continue;
                const auto [color, cover] = stone(
                    rock, camera.ray(canvas.u(float(x) + .5F), canvas.v(float(y) + .5F)), canvas.reach);
                pixel.light = mix(pixel.light, color, cover);
                if (cover > .5F)
                    pixel.depth = rock.away;
            }
    }
    struct Chip {
        Vec color;
        float cover;
    };
    Chip stone(const Rock& rock, Vec d, float reach) const {
        const float tumble = mood.travel() * (1.2F + 2 * chance(rock.key, 5)) + 9 * chance(rock.key, 6);
        const float cosine = std::cos(tumble), sine = std::sin(tumble);
        const auto surface = [&](Vec p) {
            const Vec q{p.x * cosine - p.y * sine, (p.x * sine + p.y * cosine) * 1.25F, p.z * 1.1F};
            return length(q) - .55F -
                   .62F * layers(q * 1.5F + Vec{float(rock.key), 0, 0}, 3, mood.salt + 61);
        };
        const Vec o = (camera.eye - rock.at) * (1 / rock.size);
        const float middle = -dot(o, d), pixel = middle / (camera.lens * reach);
        float t = middle - 1.3F, closest = Far;
        for (int i = 0; i < 14 && t < middle + 1; ++i) {
            const float gap = surface(o + d * t);
            closest = std::min(closest, gap);
            if (gap < .004F)
                break;
            t += gap * .8F;
        }
        const float cover = ramp(pixel * 1.4F + .01F, 0, closest);
        if (cover <= 0)
            return {{}, 0};
        const Vec p = o + d * std::min(t, middle + 1);
        constexpr float E = .03F;
        const float base = surface(p);
        const Vec n = unit({surface(p + Vec{E, 0, 0}) - base, surface(p + Vec{0, E, 0}) - base,
                            surface(p + Vec{0, 0, E}) - base});
        const float key = std::max(dot(n, sun), 0.F),
                    rim = std::pow(1 - sat(-dot(n, d)), 3.F) * ramp(-.3F, .6F, dot(n, sun));
        const Vec tint = mix(Vec{.34F, .3F, .28F}, slate, .5F * chance(rock.key, 9));
        return {tint * (light * (key * .8F + rim * .55F) + haze * (.05F + .05F * n.y)) + haze * .006F,
                cover};
    }
    void flare(Canvas& canvas, Vec at, float seen) const {
        const auto ghost = [&](float where, float size, Vec tint, float strength) {
            glow(canvas, at.x * where, at.y * where, size, tint * (strength * seen), 0);
        };
        glow(canvas, at.x, at.y, .13F, light * (.35F * seen), 0);
        ghost(.42F, .05F, haze, .06F);
        ghost(-.22F, .1F, light, .008F);
        ghost(-.5F, .19F, turned(haze, .5F), .022F);
        ghost(-.62F, .035F, light, .03F);
    }
};

// Ocean: long swell under a low sun ---------------------------------------------------------------

// One repeating square of sea built from many traveling waves. Crests are pulled together the way
// real swell is, which leaves broad troughs and sharp tops.
struct Swell {
    static constexpr int Side = 256;
    struct Water {
        float height = 0, dx = 0, dz = 0, foam = 0;
    };
    float span, top = 0;
    std::vector<Water> cells;

    struct Sea {
        float span, shortest, longest, height, choppy, heading, spread;
        int waves, salt;
    };
    Swell(const Sea& sea, float seconds) : span(sea.span), cells(std::size_t(Side) * Side) {
        struct Wave {
            float kx, kz, size, phase, nx, nz;
        };
        std::vector<Wave> waves;
        float power = 0;
        for (int i = 0; i < sea.waves; ++i) {
            const float wanted =
                sea.shortest * std::pow(sea.longest / sea.shortest,
                                        (float(i) + chance(i, 1, sea.salt)) / float(sea.waves));
            const float angle =
                sea.heading + (chance(i, 2, sea.salt) + chance(i, 3, sea.salt) - 1) * sea.spread;
            const float kx = std::round(std::sin(angle) * span / wanted),
                        kz = std::round(std::cos(angle) * span / wanted);
            if (kx == 0 && kz == 0)
                continue;
            const float turns = std::sqrt(kx * kx + kz * kz), k = 2 * Pi * turns / span,
                        size = std::pow(span / turns, 1.12F);
            waves.push_back({kx, kz, size,
                             chance(i, 4, sea.salt) * 2 * Pi - std::sqrt(9.81F * k) * seconds,
                             kx / turns, kz / turns});
            power += size * size * .5F;
        }
        for (auto& wave : waves)
            wave.size *= sea.height / std::sqrt(power);
        // Every wave fits the square a whole number of times, so one turn of each is enough.
        std::vector<std::array<std::array<float, Side>, 2>> turns(waves.size());
        for (std::size_t w = 0; w < waves.size(); ++w)
            for (int i = 0; i < Side; ++i) {
                const float angle = 2 * Pi * float(i) / Side + waves[w].phase;
                turns[w][0][std::size_t(i)] = std::cos(angle) * waves[w].size;
                turns[w][1][std::size_t(i)] = -std::sin(angle) * waves[w].size;
            }
        std::vector<Vec> raw(cells.size()); // Sideways pull in x and z, height in y.
        eachRow(Side, [&](int j) {
            Vec* row = raw.data() + std::size_t(j) * Side;
            for (std::size_t w = 0; w < waves.size(); ++w) {
                const auto& [rise, pull] = turns[w];
                const int step = int(waves[w].kx), start = int(waves[w].kz) * j;
                for (int i = 0; i < Side; ++i) {
                    const auto at = std::size_t((start + step * i) & (Side - 1));
                    row[i] += {pull[at] * waves[w].nx, rise[at], pull[at] * waves[w].nz};
                }
            }
        });
        gather(raw, sea.choppy);
        for (const auto& water : cells)
            top = std::max(top, water.height);
    }
    Water at(float x, float z) const {
        const Spot spot = locate(x, z);
        return {blend(spot, &Water::height), blend(spot, &Water::dx), blend(spot, &Water::dz),
                blend(spot, &Water::foam)};
    }
    float height(float x, float z) const { return blend(locate(x, z), &Water::height); }

  private:
    struct Spot {
        std::array<const Water*, 4> corners;
        float across, along;
    };
    Spot locate(float x, float z) const {
        const float gx = fraction(x / span) * Side, gz = fraction(z / span) * Side;
        const int i = int(gx), j = int(gz);
        return {{&cells[wrap(i, j)], &cells[wrap(i + 1, j)], &cells[wrap(i, j + 1)],
                 &cells[wrap(i + 1, j + 1)]},
                gx - std::floor(gx),
                gz - std::floor(gz)};
    }
    static float blend(const Spot& spot, float Water::* part) {
        const auto& [a, b, c, d] = spot.corners;
        return mix(mix(a->*part, b->*part, spot.across), mix(c->*part, d->*part, spot.across),
                   spot.along);
    }
    static std::size_t wrap(int i, int j) {
        return std::size_t(j & (Side - 1)) * Side + std::size_t(i & (Side - 1));
    }
    void gather(const std::vector<Vec>& raw, float choppy) {
        const float cell = span / Side, pull = choppy / cell;
        const auto sample = [&](float x, float z) {
            const int i = whole(x), j = whole(z);
            const float fx = x - float(i), fz = z - float(j);
            return mix(mix(raw[wrap(i, j)], raw[wrap(i + 1, j)], fx),
                       mix(raw[wrap(i, j + 1)], raw[wrap(i + 1, j + 1)], fx), fz);
        };
        eachRow(Side, [&](int j) {
            for (int i = 0; i < Side; ++i) {
                float x = float(i), z = float(j);
                for (int turn = 0; turn < 4; ++turn) {
                    const Vec shift = sample(x, z);
                    x = mix(x, float(i) - shift.x * pull, .75F);
                    z = mix(z, float(j) - shift.z * pull, .75F);
                }
                auto& water = cells[wrap(i, j)];
                water.height = sample(x, z).y;
                const Vec ex = (sample(x + 1, z) - sample(x - 1, z)) * (.5F * pull),
                          ez = (sample(x, z + 1) - sample(x, z - 1)) * (.5F * pull);
                water.foam = ramp(.68F, .22F, (1 + ex.x) * (1 + ez.z) - ex.z * ez.x);
            }
        });
        eachRow(Side, [&](int j) {
            for (int i = 0; i < Side; ++i) {
                auto& water = cells[wrap(i, j)];
                water.dx = (cells[wrap(i + 1, j)].height - cells[wrap(i - 1, j)].height) / (2 * cell);
                water.dz = (cells[wrap(i, j + 1)].height - cells[wrap(i, j - 1)].height) / (2 * cell);
            }
        });
    }
};

class Ocean {
  public:
    explicit Ocean(const Mood& given)
        : mood(given), swell(.35F + .65F * mood.drive), heaven(sunset(given)),
          seconds(9.5F * mood.travel() + 60 * mood.chanceOf(2)),
          big({210, 15, 96, 1.15F * swell, 2.0F, 2.8F, .95F, 36, mood.salt + 1}, seconds),
          middle({47, 2.6F, 15, .20F * swell + .02F, 1.5F, 2.5F, 1.4F, 44, mood.salt + 2}, seconds),
          small({11.3F, .5F, 3.1F, .024F, .7F, 2.9F, 2.4F, 44, mood.salt + 3}, seconds) {
        const float go = mood.travel(), z = 30 * go, x = -9 + 16 * go;
        const float lift = .35F * (surface(x, z + 4) + surface(x + 3, z + 9) + surface(x - 3, z - 3));
        const Vec eye{x, std::max(3.3F + lift, surface(x, z) + 1.6F), z};
        camera = aim(eye, eye + Vec{.02F + .10F * go, .045F, 1}, 1.55F, .035F * std::sin(go * 5 + 1));
        const float left = -mix(.10F, .34F, mood.breadth()), right = mix(.24F, .60F, mood.breadth());
        const float jitter = 14 * (mood.chanceOf(5) - .5F);
        stacks = {Stack{{left * 175 + jitter, 0, 190}, 15, 58, 1},
                  Stack{{(left - .20F) * 240, 0, 262 + jitter}, 27, 74, 2},
                  Stack{{(left + .13F) * 210, 0, 226}, 6.5F, 27, 3},
                  Stack{{right * 330, 0, 390 + jitter}, 30, 62, 4}};
        water = mix(Vec{.02F, .22F, .26F}, mood.sky, .5F);
        ambient = heaven.zenith * .8F + heaven.horizon * .25F;
    }
    Shade operator()(float u, float v) const {
        const Vec d = camera.ray(u, v);
        const float rock = cliff(camera.eye, d), sea = surf(camera.eye, d);
        if (rock < sea && rock < Far)
            return {air(d, rock, face(camera.eye + d * rock, d)), rock};
        if (sea < Far)
            return {air(d, sea, wave(camera.eye + d * sea, d, sea)), sea};
        return {heaven.look(d, 6), Far};
    }
    void finish(Canvas& canvas) const {
        // Mist torn from the crests hangs in the light.
        for (int i = 0; i < 420; ++i) {
            const float z = camera.eye.z + 7 + 110 * square(chance(i, 1, mood.salt + 9)),
                        x = camera.eye.x +
                            (chance(i, 2, mood.salt + 9) - .5F) * (z - camera.eye.z) * 2.6F;
            const float life = fraction(chance(i, 3, mood.salt + 9) + seconds * .16F),
                        crest = surface(x, z);
            const float strength = ramp(.9F * swell, 2.6F * swell, crest) * std::sin(life * Pi) *
                                   ramp(12, 30, z - camera.eye.z);
            if (strength <= 0)
                continue;
            const Vec p{x + life * 2.4F, crest + .1F + life * .7F, z}, at = camera.place(p);
            glow(canvas, at.x, at.y, (.5F + 1.1F * life) * camera.lens / at.z,
                 (heaven.warmth * .05F + ambient * .10F) * strength, length(p - camera.eye) - 2);
        }
        fly(canvas, camera,
            {stacks[0].foot + Vec{26, 52, -45}, ambient * .12F, 44, 2.1F, 11, mood.salt + 15},
            mood.time);
    }
    Grade grade() const { return {.exposure = 1.02F, .bloom = .15F, .streak = .015F, .vignette = .32F}; }

  private:
    struct Stack {
        Vec foot;
        float radius = 1, height = 1;
        int key = 0;
    };
    static constexpr float Reach = 2600;
    Mood mood;
    float swell;
    Heaven heaven;
    float seconds;
    Swell big, middle, small;
    Camera camera;
    std::array<Stack, 4> stacks;
    Vec water, ambient;

    static Heaven sunset(const Mood& mood) {
        const Vec light = mix(Vec{1, .52F, .24F}, mood.accent, .72F);
        return {.sun = unit({.16F * mood.breadth(), mix(.125F, .062F, mood.time), 1}),
                .zenith = mix(Vec{.10F, .24F, .5F}, mood.sky, .75F) * (.20F * (.45F + .55F * mood.air)),
                .horizon = mix(light, mood.sky, .20F) * .6F,
                .warmth = light * 2.9F,
                .cover = .74F,
                .drift = .5F * mood.travel() + 9 * mood.chanceOf(1),
                .scale = .62F,
                .salt = mood.salt + 300};
    }
    float surface(float x, float z) const {
        return big.height(x, z) + middle.height(x * .8F - z * .6F, z * .8F + x * .6F);
    }
    float surf(Vec o, Vec d) const {
        const float top = big.top + middle.top;
        float t = .3F;
        if (o.y > top) {
            if (d.y >= 0)
                return Far;
            t = (top - o.y) / d.y;
        }
        float last = t;
        const float flat = std::sqrt(1 - d.y * d.y);
        for (int i = 0; i < 90; ++i) {
            const Vec p = o + d * t;
            if (p.y > top && d.y >= 0)
                return Far;
            if (t > Reach)
                return d.y < 0 ? t : Far;
            // The chop only matters close to the swell that carries it.
            float gap = p.y - big.height(p.x, p.z) - middle.top;
            if (gap < .15F)
                gap = p.y - surface(p.x, p.z);
            if (gap < .001F * t) {
                float above = last, below = t;
                for (int k = 0; k < 5; ++k) {
                    const float half = .5F * (above + below);
                    const Vec q = o + d * half;
                    (q.y > surface(q.x, q.z) ? above : below) = half;
                }
                return below;
            }
            last = t;
            t += std::max(gap / (std::max(-d.y, 0.F) + .5F * flat), .006F * t);
        }
        return d.y < 0 ? t : Far;
    }
    Vec air(Vec d, float t, Vec behind) const {
        const float mu = std::max(dot(d, heaven.sun), 0.F), thick = 1 - std::exp(-t * .00075F);
        const Vec veil = heaven.look(unit({d.x, .012F, d.z}), 0);
        return mix(behind, veil * (.62F + .3F * mu), thick);
    }
    Vec wave(Vec p, Vec d, float t) const {
        const float keepMiddle = 1 / (1 + square(t / 120)), keepSmall = 1 / (1 + square(t / 26)),
                    keepBig = 1 / (1 + square(t / 620));
        const auto a = big.at(p.x, p.z), b = middle.at(p.x * .8F - p.z * .6F, p.z * .8F + p.x * .6F),
                   c = small.at(p.x * .6F + p.z * .8F, p.z * .6F - p.x * .8F);
        const float dx = a.dx * keepBig + (b.dx * .8F + b.dz * .6F) * keepMiddle +
                         (c.dx * .6F - c.dz * .8F) * keepSmall;
        const float dz = a.dz * keepBig + (b.dz * .8F - b.dx * .6F) * keepMiddle +
                         (c.dx * .8F + c.dz * .6F) * keepSmall;
        const auto ripple = slope(p.x * 5.5F + seconds * .9F, p.z * 7 - seconds * 1.3F, mood.salt + 12);
        const float close = .022F * ramp(24, 2, t);
        const Vec n = unit({-dx - ripple.dx * close, 1, -dz - ripple.dy * close});
        const float facing = std::max(-dot(n, d), .02F),
                    fresnel = .02F + .98F * std::pow(1 - facing, 5.F) / (1 + 2.5F * (1 - keepMiddle));
        Vec r = mirror(d, n);
        r.y = std::abs(r.y) + .015F;
        r = unit(r);
        const Vec sky = heaven.look(r, 3) * shelter(p, r);

        // Light entering the back of a crest leaves its front as color.
        const float through = std::pow(sat(dot(d, heaven.sun) * .5F + .5F), 5.F),
                    crest = ramp(-.4F, 2.3F, (a.height + b.height * 1.6F) / swell);
        const float thin = sat(.25F + 1.5F * (dx * d.x + dz * d.z));
        const Vec body =
            water * ambient * .5F +
            water * heaven.warmth * (.012F + .62F * through * crest * crest * (.12F + thin));

        const float spread = .012F + .05F * (1 - keepSmall) + .05F * (1 - keepMiddle);
        const Vec half = unit(heaven.sun - d);
        const float tilt = std::max(dot(n, half), 1e-3F),
                    gloss = std::exp(-(1 / (tilt * tilt) - 1) / spread) / spread;
        const Vec glint =
            heaven.warmth *
            (gloss * (.02F + .98F * std::pow(1 - sat(dot(half, heaven.sun)), 5.F)) * .42F) *
            shelter(p, heaven.sun);

        const float lace = layers(p.x * .9F + b.dx * 2, p.z * .9F + b.dz * 2, 4, mood.salt + 6),
                    web = 1 - std::abs(lace - .5F) * 7;
        const float churn = a.foam * 1.3F + b.foam * .5F * keepMiddle + wash(p);
        // Older foam lies in marbled streaks between the crests.
        const float streaks =
            t > 320 ? 0
                    : ramp(.50F, .68F, layers(p.x * .035F + 5, p.z * .07F, 3, mood.salt + 13)) *
                          ramp(.35F, .95F, web) * .5F / (1 + square(t / 90)) * ramp(320, 220, t);
        const float foam =
            std::max(streaks, 0.F) +
            (1 - streaks) *
                ramp(.12F, 1.1F, churn * (.55F + .8F * std::max(web, 0.F)) + churn * churn * .5F) * .92F;
        const Vec white =
            (ambient * 1.5F + heaven.warmth * (.13F + .30F * std::max(dot(n, heaven.sun), 0.F))) * .8F;
        return mix(mix(body, sky, fresnel) + glint, white, foam);
    }
    // Water breaking around the foot of each stack.
    float wash(Vec p) const {
        float sum = 0;
        for (const auto& stack : stacks) {
            const float away = std::sqrt(square(p.x - stack.foot.x) + square(p.z - stack.foot.z)) -
                               stack.radius * 1.02F;
            sum += hump(
                std::max(away - 1.5F * std::sin(seconds * .8F + away * .3F + float(stack.key)), 0.F),
                5.F);
        }
        return std::min(sum, 1.F);
    }
    // A stack between the water and the sky darkens the reflection.
    float shelter(Vec p, Vec r) const {
        float open = 1;
        for (const auto& stack : stacks) {
            const float x = stack.foot.x - p.x, z = stack.foot.z - p.z,
                        flat = std::max(std::sqrt(r.x * r.x + r.z * r.z), 1e-3F);
            const float along = (x * r.x + z * r.z) / flat, off = std::abs(x * r.z - z * r.x) / flat;
            if (along > 0)
                open *= 1 - .85F * ramp(1.15F, .8F, off / stack.radius) *
                                ramp(1.05F, .85F, (p.y + r.y / flat * along) / stack.height);
        }
        return open;
    }
    float rock(const Stack& stack, Vec p) const {
        const Vec q = p - stack.foot;
        const float up = q.y / stack.height,
                    taper = stack.radius *
                            (1.08F - .34F * up - .5F * ramp(.8F, 1.05F, up) + .22F * hump(up, .12F));
        const Vec s = q * (1 / stack.radius);
        const float bulk =
            layers(Vec{s.x * 1.1F, s.y * .55F, s.z * 1.1F} + Vec{float(stack.key) * 7, 0, 0}, 2,
                   mood.salt + 7) -
            .5F;
        const float ledge = layers(Vec{s.x * 2.2F, s.y * 7, s.z * 2.2F}, 2, mood.salt + 8) - .5F;
        const float side =
            std::sqrt(q.x * q.x + q.z * q.z * 1.2F) - taper * (1 + 1.15F * bulk + .16F * ledge);
        return std::max(side, q.y - stack.height * (1 + .5F * bulk + .06F * ledge));
    }
    float cliff(Vec o, Vec d) const {
        float best = Far;
        for (const auto& stack : stacks) {
            const float x = stack.foot.x - o.x, z = stack.foot.z - o.z,
                        flat2 = std::max(d.x * d.x + d.z * d.z, 1e-6F);
            const float along = (x * d.x + z * d.z) / flat2,
                        off2 = square(x - d.x * along) + square(z - d.z * along),
                        wide = stack.radius * 1.75F;
            if (off2 > wide * wide || along < 0)
                continue;
            const float half = std::sqrt((wide * wide - off2) / flat2);
            float t = along - half;
            for (int i = 0; i < 64 && t < std::min(along + half, best); ++i) {
                const Vec p = o + d * t;
                if (p.y > stack.height * 1.35F || p.y < -4)
                    break;
                const float gap = rock(stack, p);
                if (gap < .02F + .0006F * t) {
                    best = t;
                    break;
                }
                t += gap * .62F;
            }
        }
        return best;
    }
    Vec face(Vec p, Vec d) const {
        const auto apart = [&](const Stack& stack) {
            return (square(p.x - stack.foot.x) + square(p.z - stack.foot.z)) / square(stack.radius);
        };
        const Stack* owner =
            std::min_element(stacks.begin(), stacks.end(),
                             [&](const Stack& a, const Stack& b) { return apart(a) < apart(b); });
        constexpr float E = .35F;
        const float base = rock(*owner, p);
        const Vec n = unit({rock(*owner, p + Vec{E, 0, 0}) - base, rock(*owner, p + Vec{0, E, 0}) - base,
                            rock(*owner, p + Vec{0, 0, E}) - base});
        const float strata = layers(p.y * .55F + p.x * .05F, p.z * .06F, 4, mood.salt + 11),
                    wet = ramp(9, 1, p.y);
        Vec stone = mix(Vec{.10F, .085F, .08F}, Vec{.3F, .24F, .2F}, strata) * (1 - .55F * wet);
        const float grass = ramp(.55F, .85F, n.y) * ramp(.5F, .8F, p.y / owner->height);
        stone = mix(stone, Vec{.06F, .09F, .04F}, grass);
        const float key = std::max(dot(n, heaven.sun) * .94F + .06F, 0.F),
                    rim = std::pow(1 - sat(-dot(n, d)), 3.F) * std::max(dot(d, heaven.sun), 0.F);
        return stone * (ambient * (.9F + .5F * n.y) + heaven.warmth * (key * .9F + rim * .55F));
    }
};

// City: driving a wet avenue at night -------------------------------------------------------------

struct Ray {
    Vec from, way, inverse;

    Ray(Vec o, Vec d) : from(o), way(d), inverse{flip(d.x), flip(d.y), flip(d.z)} {}
    Vec at(float t) const { return from + way * t; }

  private:
    static float flip(float x) { return 1 / (std::abs(x) < 1e-6F ? std::copysign(1e-6F, x) : x); }
};
struct Face {
    float t = Far;
    Vec n;
};
Face block(const Ray& ray, Vec low, Vec high) {
    const Vec a = (low - ray.from) * ray.inverse, b = (high - ray.from) * ray.inverse;
    const Vec in{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
    const float enter = std::max({in.x, in.y, in.z});
    const float leave = std::min({std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)});
    if (enter > leave || enter < .01F)
        return {};
    if (enter == in.x)
        return {enter, {std::copysign(1.F, -ray.way.x), 0, 0}};
    if (enter == in.y)
        return {enter, {0, std::copysign(1.F, -ray.way.y), 0}};
    return {enter, {0, 0, std::copysign(1.F, -ray.way.z)}};
}
// Coverage of a strip between two edges, softened by the size of a pixel.
float strip(float x, float low, float high, float soft) {
    return ramp(low - soft, low + soft, x) * ramp(high + soft, high - soft, x);
}

class City {
  public:
    explicit City(const Mood& given) : mood(given) {
        const float go = mood.travel(), z = 118 * go + Cell * std::floor(mood.chanceOf(1) * 63);
        const Vec eye{1.7F + 1.5F * std::sin(go * 2.4F + .4F), 1.75F + 1.5F * ramp(.1F, 1.2F, go), z};
        camera = aim(eye, eye + Vec{-.03F * std::cos(go * 2.4F + .4F) - .02F, .135F - .03F * go, 1},
                     1.32F, .03F * std::cos(go * 2.4F + .4F));
        accent = mood.accent;
        second = turned(mood.accent, -2.25F);
        smear = 118 * (.22F + .78F * mood.drive) / 240 * .6F;
        cool = mix(mood.sky, Vec{.1F, .5F, 1}, .25F);
        murk = mix(mood.sky, mood.accent, .22F) * (.075F * (.5F + .5F * mood.air));
        lay();
        traffic();
    }
    Shade operator()(float u, float v) const {
        const Ray ray(camera.eye, camera.ray(u, v));
        const Hit hit = trace(ray, Reach);
        if (hit.kind == Kind::Sky)
            return {sky(ray.way), Far};
        const Vec p = ray.at(hit.t);
        const Vec light =
            hit.kind == Kind::Road ? road(p, ray.way, hit.t) : surface(hit, p, ray.way, hit.t);
        return {fog(ray.way, hit.t, p.y, light), hit.t};
    }
    void finish(Canvas& canvas) const {
        for (const auto& car : cars)
            for (const float side : {-1.F, 1.F}) {
                const Vec lamp =
                    car.at + Vec{side * .68F, car.away ? .78F : .66F, car.away ? -2.25F : -2.3F};
                const Vec at = camera.place(lamp);
                if (at.z < 2)
                    continue;
                const float size = (car.away ? .55F : .95F) / at.z;
                glow(canvas, at.x, at.y, size,
                     (car.away ? Vec{1, .06F, .03F} : Vec{.9F, .95F, 1}) * (car.away ? .5F : .55F),
                     at.z - 3);
            }
        // Fine drizzle, close enough to slide past.
        for (int i = 0; i < 500; ++i) {
            const float ahead = 1.5F + 24 * fraction(chance(i, 1, mood.salt + 70) - camera.eye.z / 24);
            const float fall = fraction(chance(i, 2, mood.salt + 70) - mood.travel() * 5);
            const Vec p{camera.eye.x + (chance(i, 3, mood.salt + 70) - .5F) * ahead * 1.9F,
                        camera.eye.y + (fall - .4F) * 9, camera.eye.z + ahead};
            const Vec at = camera.place(p);
            glow(canvas, at.x, at.y, .011F / at.z, avenue(p) * .5F + murk, length(p - camera.eye));
        }
    }
    Grade grade() const { return {.exposure = 1.12F, .bloom = .22F, .streak = .035F, .vignette = .34F}; }

  private:
    static constexpr float Cell = 17, Reach = 620, Curb = 6.7F, Wall = 8.5F;
    static constexpr Vec Moon{.035F, .345F, .9379F};
    enum class Kind { Sky, Road, Tower, Blade, Awning, Bridge, Car };
    struct Hit {
        float t = Far;
        Vec n;
        Kind kind = Kind::Sky;
        int i = 0, j = 0, part = 0;
    };
    struct Car {
        Vec at;
        bool away = true;
        int key = 0;
    };
    struct Sign {
        Vec low, high, color;
    };
    Mood mood;
    Camera camera;
    Vec accent, second, cool, murk;
    float smear = 0; // How far the camera moves while the shutter is open.
    std::vector<Car> cars;
    struct Tower {
        Vec low, high, crownLow, crownHigh;
        bool crown = false, mast = false;
    };
    static constexpr int Rows = 44, Behind = 4, Sides = 22;
    int first = 0; // The nearest row kept, a little behind the camera.
    std::vector<Tower> towers;
    std::vector<Sign> signs;

    void lay() {
        first = whole(camera.eye.z / Cell) - Behind;
        for (int j = first; j < first + Rows; ++j) {
            for (int slot = 0; slot < 4; ++slot)
                signs.push_back(design(j, slot));
            for (int i = -Sides; i <= Sides; ++i)
                towers.push_back(raise(i, j));
        }
    }
    bool laid(int i, int j) const { return j >= first && j < first + Rows && std::abs(i) <= Sides; }
    const Sign& sign(int j, int slot) const {
        return signs[std::size_t((std::clamp(j, first, first + Rows - 1) - first) * 4 + slot)];
    }

    static bool crossing(int j) { return (j % 7 + 7) % 7 == 0; }
    static bool bridged(int j) { return (j % 9 + 9) % 9 == 4; }
    float draw(int i, int j, int what) const { return chance(i * 37 + what, j, mood.salt + 80); }

    void traffic() {
        const float go = mood.travel(), z = camera.eye.z;
        for (int i = 0; i < 9; ++i) {
            const float gap = 8 + 15 * float(i) + 8 * chance(i, 1, mood.salt + 81),
                        pace = (chance(i, 2, mood.salt + 81) - .35F) * 26;
            cars.push_back(
                {{i % 3 == 1 ? 1.9F : 5.0F, 0, z + gap + pace * go + (i % 3 == 1 ? 14.F : 0.F)},
                 true,
                 i});
        }
        for (int i = 0; i < 16; ++i) {
            const float gap = 18 + 36 * float(i) + 22 * chance(i, 3, mood.salt + 81);
            cars.push_back({{i % 2 ? -1.9F : -5.0F, 0, z + gap - 230 * go}, false, 20 + i});
        }
        std::erase_if(cars, [&](const Car& car) { return car.at.z < z + 3 || car.at.z > z + 330; });
    }
    Vec hue(float pick) const {
        if (pick < .45F)
            return accent;
        if (pick < .7F)
            return second;
        return pick < .9F ? cool : mix(Vec{1, .55F, .18F}, accent, .25F);
    }
    Sign design(int j, int slot) const {
        const float side = slot & 1 ? 1.F : -1.F, base = 4.1F + 6 * draw(slot, j, 1),
                    tall = 2.8F + 7 * square(draw(slot, j, 2));
        const float z = (float(j) + .06F + .5F * float(slot >> 1) + .36F * draw(slot, j, 3)) * Cell,
                    out = 1.1F + .9F * draw(slot, j, 4);
        const float inner = side * (Wall - out), outer = side * Wall;
        return {{std::min(inner, outer), base, z},
                {std::max(inner, outer), base + tall, z + .38F},
                hue(draw(slot, j, 5))};
    }
    // Color thrown on nearby surfaces by the signs of the avenue.
    Vec avenue(Vec p) const {
        Vec sum;
        const int j = whole(p.z / Cell);
        for (int near = j - 1; near <= j + 1; ++near) {
            if (crossing(near))
                continue;
            for (int slot = 0; slot < 4; ++slot) {
                const auto& lamp = sign(near, slot);
                const Vec gap = p - (lamp.low + lamp.high) * .5F;
                sum += lamp.color * (3.2F / (9 + dot(gap, gap)));
            }
        }
        return sum;
    }

    Hit trace(const Ray& ray, float limit) const {
        Hit hit;
        if (ray.way.y < 0)
            hit = {-ray.from.y / ray.way.y, {0, 1, 0}, Kind::Road, 0, 0, 0};
        int i = whole(ray.from.x / Cell + .5F), j = whole(ray.from.z / Cell);
        const int stepX = ray.way.x < 0 ? -1 : 1, stepZ = ray.way.z < 0 ? -1 : 1;
        const float acrossX = std::abs(ray.inverse.x) * Cell, acrossZ = std::abs(ray.inverse.z) * Cell;
        float nextX = ((float(i) - .5F + (stepX > 0 ? 1.F : 0.F)) * Cell - ray.from.x) * ray.inverse.x;
        float nextZ = ((float(j) + (stepZ > 0 ? 1.F : 0.F)) * Cell - ray.from.z) * ray.inverse.z;
        for (float t = 0; t < std::min(hit.t, limit) && ray.from.y + ray.way.y * t < 190;) {
            visit(ray, i, j, hit);
            if (nextX < nextZ) {
                t = nextX;
                nextX += acrossX;
                i += stepX;
            } else {
                t = nextZ;
                nextZ += acrossZ;
                j += stepZ;
            }
        }
        if (ray.from.y < 1.55F || ray.way.y < 0) // Only a ray near the road can meet a car.
            for (std::size_t k = 0; k < cars.size(); ++k)
                meet(ray, k, hit);
        if (hit.t > limit)
            return {};
        return hit;
    }
    static void keep(Hit& hit, const Face& face, Kind kind, int i, int j, int part) {
        if (face.t < hit.t)
            hit = {face.t, face.n, kind, i, j, part};
    }
    Tower raise(int i, int j) const {
        const float x = float(i) * Cell, z = float(j) * Cell, far = float(std::min(std::abs(i), 6));
        const float grow = draw(i, j, 1), gap = std::abs(i) == 1 ? 0.F : .8F;
        const float tall =
            std::abs(i) == 1 ? 13 + 34 * square(grow) : 20 + far * 7 + 95 * grow * grow * grow;
        Tower tower{{x - Cell / 2 + gap, 0, z + .5F * draw(i, j, 2)},
                    {x + Cell / 2 - gap, tall, z + Cell - .5F * draw(i, j, 3)},
                    {},
                    {}};
        const float inset = 2.2F + 2.5F * draw(i, j, 5); // A narrower crown breaks up the skyline.
        tower.crown = draw(i, j, 4) > .35F;
        tower.mast = tower.crown && draw(i, j, 7) > .55F;
        tower.crownLow = {tower.low.x + inset, tall, tower.low.z + inset};
        tower.crownHigh = {tower.high.x - inset, tall * (1.12F + .4F * draw(i, j, 6)),
                           tower.high.z - inset};
        return tower;
    }
    void visit(const Ray& ray, int i, int j, Hit& hit) const {
        if (!laid(i, j))
            return;
        if (i == 0)
            return furnish(ray, j, hit);
        if (crossing(j) || i % 6 == 0)
            return;
        const auto& tower = towers[std::size_t((j - first) * (2 * Sides + 1) + i + Sides)];
        keep(hit, block(ray, tower.low, tower.high), Kind::Tower, i, j, 0);
        if (tower.crown)
            keep(hit, block(ray, tower.crownLow, tower.crownHigh), Kind::Tower, i, j, 1);
        if (tower.mast) {
            const Vec foot{float(i) * Cell, tower.crownHigh.y, (float(j) + .5F) * Cell};
            keep(hit, block(ray, foot - Vec{.22F, 0, .22F}, foot + Vec{.22F, 9, .22F}), Kind::Tower, i,
                 j, 2);
        }
    }
    void furnish(const Ray& ray, int j, Hit& hit) const {
        if (bridged(j)) {
            const float z = (float(j) + .5F) * Cell;
            keep(hit, block(ray, {-Wall, 8.2F, z - 1.5F}, {Wall, 11, z + 1.5F}), Kind::Bridge, 0, j, 0);
        }
        if (crossing(j))
            return;
        for (int slot = 0; slot < 4; ++slot) {
            const auto& lamp = sign(j, slot);
            keep(hit, block(ray, lamp.low, lamp.high), Kind::Blade, 0, j, slot);
        }
        for (const int side : {-1, 1})
            if (draw(side, j, 20) > .3F) {
                const float a = float(side) * (Wall - 1.15F), b = float(side) * Wall;
                keep(hit,
                     block(ray, {std::min(a, b), 3.25F, (float(j) + .08F) * Cell},
                           {std::max(a, b), 3.6F, (float(j) + .92F) * Cell}),
                     Kind::Awning, side, j, 0);
            }
    }
    static float shell(Vec p) {
        const auto rounded = [](Vec q, Vec half, float r) {
            const Vec e{std::abs(q.x) - half.x + r, std::abs(q.y) - half.y + r,
                        std::abs(q.z) - half.z + r};
            return length({std::max(e.x, 0.F), std::max(e.y, 0.F), std::max(e.z, 0.F)}) +
                   std::min(std::max({e.x, e.y, e.z}), 0.F) - r;
        };
        const float body = rounded(p - Vec{0, .62F, 0}, {.94F, .34F, 2.25F}, .22F);
        const float lean = 1 + .55F * std::max(p.y - .9F, 0.F);
        const float cabin =
            rounded(Vec{p.x * lean, p.y - 1.05F, (p.z + .1F) * lean}, {.8F, .4F, 1.45F}, .24F) * .8F;
        const float blendIn = std::max(.18F - std::abs(body - cabin), 0.F) / .18F;
        return std::min(body, cabin) - blendIn * blendIn * .045F;
    }
    void meet(const Ray& ray, std::size_t k, Hit& hit) const {
        const Vec at = cars[k].at;
        const auto near = block(ray, at + Vec{-1, .2F, -2.35F}, at + Vec{1, 1.55F, 2.35F});
        if (near.t >= hit.t)
            return;
        float t = near.t;
        for (int i = 0; i < 40 && t < near.t + 6; ++i) {
            const Vec p = ray.at(t) - at;
            const float gap = shell(p);
            if (gap < .004F) {
                constexpr float E = .01F;
                const Vec n = unit({shell(p + Vec{E, 0, 0}) - gap, shell(p + Vec{0, E, 0}) - gap,
                                    shell(p + Vec{0, 0, E}) - gap});
                keep(hit, {t, n}, Kind::Car, 0, 0, int(k));
                return;
            }
            t += gap;
        }
    }

    Vec sky(Vec d) const {
        const float up = std::max(d.y, 0.F), base = std::exp(-up * 3.4F),
                    ahead = square(std::max(d.z, 0.F));
        const float reach = 1 / (up + .16F);
        const float cloud =
            ramp(.35F, .8F,
                 layers(d.x * reach * .8F + mood.travel() * .2F, d.z * reach * .8F, 4, mood.salt + 90));
        Vec light = murk * (.22F + 1.9F * base + 1.5F * cloud * std::exp(-up * 1.4F)) +
                    accent * (.16F * ahead * std::exp(-up * 9)) +
                    cool * (.05F * ahead * std::exp(-up * 3));
        // A huge low moon hangs in the haze where the avenue ends.
        const Vec face = d - Moon;
        const float away = length(face), size = .125F;
        if (d.z > 0 && away < .6F) {
            const Vec tint = mix(accent, Vec{1, .86F, .74F}, .5F);
            const float seas = layers(face.x * 14 + 4, face.y * 14, 4, mood.salt + 91),
                        disc = ramp(size, size - .002F, away);
            light += tint * (disc * (.42F + .55F * ramp(.3F, .7F, seas)) *
                                 mix(.55F, 1.15F, ramp(-size, size, face.y)) * (1 - .75F * cloud) +
                             .10F * std::exp(-std::max(away - size, 0.F) * 9));
        }
        return light;
    }
    Vec fog(Vec d, float t, float height, Vec light) const {
        const float thick =
            1 - std::exp(-std::max(t - 6, 0.F) * (.0035F + .0035F * std::exp(-height * .05F)));
        return mix(light, sky(unit({d.x, std::max(d.y, 0.F) * .6F + .02F, d.z})) * 1.05F, thick);
    }

    float glyph(float x, float y, int key, float soft) const {
        const float r = std::sqrt(x * x + y * y);
        switch (key % 6) {
        case 0:
            return strip(r, .42F, .72F, soft);
        case 1:
            return strip(std::abs(x), -1, .7F, soft) * strip(std::abs(y), .3F, .62F, soft);
        case 2:
            return strip(y + std::abs(x) * .9F, .0F, .42F, soft) +
                   strip(y + std::abs(x) * .9F, -.75F, -.33F, soft);
        case 3:
            return strip(std::abs(x) + std::abs(y), -1, .72F, soft);
        case 4:
            return strip(std::abs(x), -1, .16F, soft) * strip(std::abs(y), -1, .75F, soft) +
                   strip(std::abs(x), .42F, .7F, soft) * strip(std::abs(y), -1, .4F, soft);
        default:
            return strip(r, -1, .55F, soft);
        }
    }
    Vec blade(const Hit& hit, Vec p, float pixel) const {
        const auto& lamp = sign(hit.j, hit.part);
        const float wide = lamp.high.x - lamp.low.x, tall = lamp.high.y - lamp.low.y;
        const float hum = .92F + .08F * std::sin(mood.travel() * 40 + float(hit.j * 5 + hit.part * 11));
        if (hit.n.z == 0)
            return lamp.color * ((hit.n.x != 0 ? 1.6F : .5F) * hum);
        const float x = (p.x - lamp.low.x) / wide * 2 - 1, y = (p.y - lamp.low.y) / wide,
                    rows = std::max(1.F, std::round(tall / wide));
        const float edge =
            std::min((1 - std::abs(x)) * wide * .5F, std::min(p.y - lamp.low.y, lamp.high.y - p.y));
        const float frame = strip(edge, .05F, .14F, pixel), row = y * rows / (tall / wide),
                    cell = fraction(row) * 2 - 1;
        const int key = int(draw(hit.part * 7 + whole(row), hit.j, 9) * 60);
        const float soft = std::max(.05F, pixel * 2.5F / wide),
                    mark = std::min(glyph(x * 1.15F, cell * 1.15F, key, soft), 1.F);
        const Vec ink = draw(hit.part, hit.j, 10) > .5F ? mix(lamp.color, Vec{1, 1, 1}, .55F)
                                                        : turned(lamp.color, 1.1F);
        return (lamp.color * (.16F + 3.4F * frame) + ink * (3.2F * mark)) * hum;
    }
    Vec screen(const Hit& hit, Vec p, float pixel, float& cover) const {
        const float z = (p.z / Cell - float(hit.j) - .5F) * Cell,
                    y = p.y - 11.5F - 3 * draw(hit.i, hit.j, 31);
        cover = strip(std::abs(z), -1, 5.2F, pixel) * strip(std::abs(y), -1, 3.6F, pixel);
        if (cover <= 0)
            return {};
        const float flow = mood.travel() * 5,
                    bend = slope(z * .22F + flow * .3F, y * .3F, mood.salt + 33).value;
        const float wave = std::sin(z * .8F + bend * 7 + flow) * .5F + .5F,
                    orb = std::sqrt(square(z - 2 * std::sin(flow * .6F)) + y * y * 1.1F);
        const float lines = .8F + .2F * std::sin(p.y * 22) * ramp(.12F, .03F, pixel);
        const Vec base = mix(hue(draw(hit.i, hit.j, 32)), cool, wave) * (.35F + 1.1F * square(wave));
        return (base + mix(accent, Vec{1, 1, 1}, .4F) *
                           (1.7F * strip(orb, 1.2F, 1.65F, .1F + pixel) + .7F * hump(orb, 1.3F))) *
               lines;
    }
    // What a ray finds inside a lit room behind glass: walls, a lamp, furniture and depth.
    struct Room {
        float wide, high, deep;
        Vec lamp;
        int key;
    };
    Vec inside(const Room& room, float x, float y, Vec way) const {
        const auto until = [](float at, float step, float size) {
            return std::abs(step) < 1e-4F ? Far : ((step > 0 ? size : 0) - at) / step;
        };
        const float side = until(x, way.x, room.wide), level = until(y, way.y, room.high),
                    back = room.deep / std::max(way.z, 1e-3F);
        const float t = std::min({side, level, back});
        const Vec q{x + way.x * t, y + way.y * t, way.z * t},
            bulb{room.wide * .5F, room.high * .93F, room.deep * .45F};
        const float reach = 1.5F / (.8F + dot(q - bulb, q - bulb) * .42F);
        Vec light = room.lamp * reach;
        if (t == back) {
            const int shelf = whole(q.y / .52F), item = whole(q.x / .34F);
            const float pick = chance(item, shelf, room.key);
            light = light * (pick > .45F && fraction(q.y / .52F) > .16F ? .45F + .6F * pick : .62F);
        } else if (t == level) {
            light =
                way.y > 0
                    ? light * .7F +
                          room.lamp * (2.4F * strip(std::abs(q.x - bulb.x), -1, room.wide * .28F, .05F) *
                                       strip(std::abs(q.z - bulb.z), -1, .22F, .05F))
                    : light * .3F;
        } else {
            const float pick = chance(whole(q.z / .34F), whole(q.y / .52F), room.key + 1);
            light = light * (pick > .5F && fraction(q.y / .52F) > .16F ? .34F + .5F * pick : .5F);
        }
        // Furniture and people stand in silhouette halfway back.
        const float middle = room.deep * .38F / std::max(way.z, 1e-3F);
        if (middle < t) {
            const float px = x + way.x * middle, py = y + way.y * middle;
            const float tall = .5F + .75F * chance(whole(px / .7F), 5, room.key),
                        person = room.wide * (.2F + .6F * chance(room.key, 8));
            const bool figure = chance(room.key, 9) > .55F &&
                                (square((px - person) / .25F) + square((py - .85F) / .85F) < 1 ||
                                 square(px - person) + square(py - 1.72F) < .017F);
            if (py < tall * .8F || figure)
                light = light * .16F;
        }
        return light;
    }
    // Turns a street ray into facade space: along the wall, up, and inward.
    static Vec inward(Vec d, Vec n) {
        return std::abs(n.x) > .5F ? Vec{d.z, d.y, std::abs(d.x)} : Vec{d.x, d.y, std::abs(d.z)};
    }
    Vec lampTint(float pick) const {
        return pick < .60F   ? Vec{1, .64F, .32F}
               : pick < .84F ? Vec{.70F, .85F, 1}
                             : mix(accent, second, pick * 6.25F - 5.25F);
    }
    struct Glass {
        Vec light;
        float cover; // Share of the wall that is window here.
    };
    Glass windows(const Hit& hit, Vec p, Vec d, float along, float pixelAlong, float pixelUp) const {
        const float style = draw(hit.i, hit.j, 11), pitch = 1.7F + 1.5F * draw(hit.i, hit.j, 12),
                    storey = 3.3F;
        const float gx = along / pitch, gy = p.y / storey, fx = fraction(gx), fy = fraction(gy);
        const int column = whole(gx), floor = whole(gy), key = hit.i * 31 + hit.j * 17;
        const float full = .24F + .36F * draw(hit.i, hit.j, 13),
                    busy = chance(floor, key, mood.salt + 85) > .86F ? .45F : 0;
        const float wide = style < .3F ? .485F : .36F, high = style < .3F   ? .27F
                                                              : style < .6F ? .33F
                                                                            : .40F;
        const float softX = pixelAlong / pitch * .6F + .006F, softY = pixelUp / storey * .6F + .006F,
                    coarse = ramp(.3F, 1, std::max(softX, softY));
        const Vec blur =
            (lampTint(.3F) * .6F + lampTint(.7F) * .3F + accent * .1F) * (full * wide * high * 1.9F);
        if (coarse >= 1)
            return {blur, 1};
        const float bars = 1 - strip(std::abs(fx - .5F), -1, .012F, softX) * .85F,
                    sash = 1 - strip(std::abs(fy - .62F), -1, .010F, softY) * (style > .6F ? .85F : 0);
        const float cover = strip(std::abs(fx - .5F), -1, wide, softX) *
                            strip(std::abs(fy - .5F), -1, high, softY) * bars * sash;
        const bool on = chance(column, floor, key + mood.salt) < full + busy;
        Vec light = cool * .010F + murk * .5F;
        if (on) {
            const float level = .35F + 1.0F * square(chance(column, floor, key + 9));
            const Vec lamp = lampTint(chance(column, floor, key + 7)) * level;
            const float far = ramp(.05F, .32F, std::max(pixelAlong, pixelUp));
            const Vec flat = lamp * (.42F + .5F * fy);
            light = far < 1 ? mix(inside({pitch, storey, 3.2F + 2.5F * chance(column, floor, key + 3),
                                          lamp, key * 7 + column * 13 + floor},
                                         fx * pitch, fy * storey, inward(d, hit.n)),
                                  flat, far)
                            : flat;
            const float blind = chance(column, floor, key + 4) * 1.5F - .6F;
            if (fy > .9F - blind * .6F)
                light = lamp * (.22F + .10F * std::sin(p.y * 60) * (1 - far));
        }
        return {mix(light * cover, blur, coarse), mix(cover, 1, coarse)};
    }
    Vec tower(const Hit& hit, Vec p, Vec d, float t) const {
        const bool lengthwise = std::abs(hit.n.x) > .5F, avenueSide = std::abs(hit.i) == 1,
                   front = avenueSide && lengthwise;
        const float pixel = t * mood.pixel(camera.lens), graze = std::max(std::abs(dot(hit.n, d)), .04F);
        const float across = lengthwise ? p.z : p.x,
                    pixelAcross = pixel / graze + (lengthwise ? smear : 0);
        // Ledges at each floor and piers between bays catch the light from the street.
        const float floors = fraction(p.y / 3.3F), piers = std::abs(fraction(across / 5.67F) - .5F);
        const float relief = 1 + .8F * strip(floors, -1, .06F, pixel / 3.3F + .01F) +
                             .45F * strip(piers, .44F, 1, pixelAcross / 5.67F + .01F);
        const Vec skin =
            mix(Vec{.09F, .09F, .11F}, Vec{.24F, .21F, .21F}, draw(hit.i, hit.j, 14)) * relief;
        const Vec bounce = avenueSide && p.y < 40 ? avenue(p) : murk * .4F;
        Vec light = skin * (bounce + murk * 1.5F + accent * (.18F * std::exp(-p.y * .10F)));
        if (hit.n.y != 0 || hit.part == 2)
            return light;
        if (p.y > 4.2F || !front) {
            const auto glass = windows(hit, p, d, across, pixelAcross, pixel);
            light = light * (1 - .8F * glass.cover) + glass.light;
        } else {
            light = light * .5F + shop(hit, p, d, pixelAcross);
        }
        if (front && draw(hit.i, hit.j, 30) > .5F) {
            float cover = 0;
            const Vec picture = screen(hit, p, pixelAcross, cover);
            light = mix(light, picture, cover);
        }
        // Light tubes trace the corners of some buildings above the street.
        if (draw(hit.i, hit.j, 15) > .6F && p.y > 6) {
            const float place = fraction(across / Cell + (lengthwise ? 0 : .5F)) * Cell,
                        edge = std::min(place, Cell - place), width = .06F + pixelAcross * .6F;
            light += hue(draw(hit.i, hit.j, 16)) *
                     (1.7F * hump(edge - .75F, width) * std::min(1.F, .10F / width));
        }
        return light;
    }
    Vec shop(const Hit& hit, Vec p, Vec d, float pixel) const {
        constexpr float Bay = 4.25F;
        const float gx = p.z / Bay, x = fraction(gx) * Bay, high = 2.75F;
        const int bay = whole(gx), key = bay * 5 + hit.i * 3 + mood.salt;
        const float pane = strip(std::abs(x - Bay / 2), .03F, Bay / 2 - .22F, pixel + .01F) *
                           strip(p.y, .45F, high + .30F, .03F);
        const Vec tint = mix(hue(chance(bay, hit.i, mood.salt + 35)), Vec{1, .80F, .58F}, .5F),
                  neon = hue(chance(bay, 9, mood.salt));
        const bool open = chance(bay, 3, mood.salt + 36) > .16F;
        const Vec room = open ? inside({Bay, high, 5, tint * 1.5F, key}, x, p.y - .45F, inward(d, hit.n))
                              : tint * .03F;
        const float top =
            strip(p.y, 3.72F, 3.86F, .03F) + (open ? .5F * strip(p.y, .36F, .42F, .02F) : 0);
        return room * pane + neon * (2.4F * top);
    }
    Vec coach(const Hit& hit, Vec p, Vec d) const {
        const auto& car = cars[std::size_t(hit.part)];
        const Vec q = p - car.at,
                  paint = mix(Vec{.02F, .02F, .025F}, hue(chance(car.key, 5, mood.salt)) * .25F,
                              chance(car.key, 6, mood.salt));
        const Vec r = mirror(d, hit.n);
        const float fresnel = .06F + .94F * std::pow(1 - sat(-dot(d, hit.n)), 4.F);
        Vec light = paint * (avenue(p) + murk) +
                    mix(murk * 2.2F, avenue(p + r * 5) * .8F, ramp(.8F, .1F, r.y)) * (fresnel + .12F);
        const float side = std::abs(q.x);
        if (hit.n.z < -.3F && car.away)
            light += Vec{1, .035F, .02F} * (strip(q.y, .72F, .82F, .015F) * strip(side, -1, .86F, .02F) *
                                            (4 + 5 * ramp(.45F, .7F, side)));
        if (hit.n.z < -.3F && !car.away)
            light +=
                Vec{.86F, .93F, 1} * (strip(q.y, .58F, .74F, .02F) * strip(side, .42F, .84F, .02F) * 22 +
                                      strip(q.y, .75F, .79F, .015F) * strip(side, -1, .86F, .02F) * 3);
        return light;
    }
    Vec surface(const Hit& hit, Vec p, Vec d, float t) const {
        const float pixel = t * mood.pixel(camera.lens);
        switch (hit.kind) {
        case Kind::Blade:
            return blade(hit, p, pixel);
        case Kind::Awning: {
            const Vec tube = hue(draw(hit.i, hit.j, 21));
            if (hit.n.y < 0) // Small lamps under the canopy.
                return avenue(p) * .12F + mix(tube, Vec{1, .85F, .65F}, .6F) *
                                              (.10F + 2.2F * strip(std::abs(fraction(p.z / 1.4F) - .5F),
                                                                   -1, .09F, .02F + smear / 1.4F));
            return avenue(p) * .10F +
                   tube * (hit.n.x != 0 ? 3.F * strip(p.y, 3.38F, 3.46F, .02F + pixel) : .1F);
        }
        case Kind::Bridge: {
            const float rail = strip(p.y, 8.35F, 8.55F, .03F) + strip(p.y, 10.65F, 10.85F, .03F),
                        bay = std::abs(fraction(p.x / 1.7F) - .5F);
            const Vec glass =
                Vec{1, .70F, .40F} * (.5F * strip(bay, -1, .43F, .03F) * strip(p.y, 9, 10.3F, .04F));
            const float under =
                hit.n.y < 0 ? 1.6F * strip(std::abs(fraction(p.x / 3.4F) - .5F), -1, .1F, .02F) : 0;
            return hit.n.y < 0 ? avenue(p) * .06F + cool * under
                               : avenue(p) * .08F + accent * (3 * rail) + glass;
        }
        case Kind::Car:
            return coach(hit, p, d);
        default:
            return tower(hit, p, d, t);
        }
    }
    Vec mirrored(Vec p, Vec r) const {
        const Ray ray(p + Vec{0, .02F, 0}, r);
        const Hit hit = trace(ray, 300);
        if (hit.kind == Kind::Sky || hit.kind == Kind::Road)
            return sky(r);
        const Vec q = ray.at(hit.t);
        return fog(r, hit.t, q.y, surface(hit, q, r, hit.t + length(p - camera.eye)));
    }
    Vec road(Vec p, Vec d, float t) const {
        const float side = std::abs(p.x), pixel = t * mood.pixel(camera.lens),
                    walk = std::abs(p.x) < Wall ? ramp(Curb - .05F, Curb + .05F, side) : 0;
        const float pool = ramp(.42F, .62F, layers(p.x * .32F, p.z * .13F, 4, mood.salt + 95)),
                    detail = ramp(45, 4, t);
        const auto chop = slope(p.x * 2.6F, p.z * 2.6F, mood.salt + 96),
                   grain = slope(p.x * 17, p.z * 17, mood.salt + 97);
        const float rough = mix(.055F, .010F, pool);
        const Vec tilt = Vec{chop.dx, 0, chop.dy} * (.006F + .010F * (1 - pool)) +
                         Vec{grain.dx, 0, grain.dy} * (rough * .32F * detail);
        const float graze = std::pow(1 - sat(-d.y), 3.F),
                    shine = mix(.20F, .55F, pool) * (.25F + .75F * graze) * (1 - .45F * walk);
        // Wet asphalt stretches reflections toward the viewer. Far away one ray is enough.
        const auto bounce = [&](float lean) {
            Vec r = mirror(d, unit(Vec{0, 1, 0} + tilt + Vec{0, 0, -lean * rough}));
            r.y = std::max(r.y, .006F);
            return mirrored(p, unit(r));
        };
        const Vec seen = t > 70 ? bounce(.35F) : (bounce(-.6F) + bounce(1.1F)) * .5F;
        const float tarmac = (.030F + .02F * grain.value * detail) * (1 - .5F * pool);
        Vec light = (avenue(p) + murk * 2 + accent * .05F) * mix(tarmac, .05F, walk);
        const float dash = strip(fraction(p.z / 9), .2F, .62F, pixel * 6 / 9),
                    soft = pixel * 1.2F + .01F;
        const float paint = strip(side, 3.4F, 3.54F, soft) * dash + strip(side, .12F, .24F, soft) +
                            strip(side, Curb - .3F, Curb - .16F, soft);
        light += (avenue(p) * .5F + murk * 3 + Vec{.02F, .02F, .02F}) * (paint * .5F * (1 - .6F * pool));
        for (const auto& car : cars) { // Tail light and headlight pools.
            const float ahead = car.at.z - 2.3F - p.z, off = p.x - car.at.x;
            if (ahead > -1 && ahead < 26)
                light += (car.away ? Vec{.5F, .02F, .01F} : Vec{.5F, .55F, .6F}) *
                         (hump(off, 1.1F + ahead * .12F) *
                          std::exp(-std::max(ahead, 0.F) * (car.away ? .42F : .13F)) *
                          (car.away ? .22F : .28F));
        }
        return light + seen * shine;
    }
};

// Aurora: curtains of light over a frozen lake ----------------------------------------------------

class Aurora {
  public:
    explicit Aurora(const Mood& given)
        : mood(given), low(mood.accent), high(mix(turned(mood.accent, 1.9F), mood.sky, .35F)),
          night(mood.sky * (.020F * (.4F + .6F * mood.air))),
          land(remembered(1, mood.salt, [&] { return freeze(mood.salt); })),
          levels(heights(int(24 + 26 * fineness()))),
          dome(int(fineness() * 420), int(fineness() * 280), [this](Vec d) { return curtains(d); }) {
        const float go = mood.travel(), b = mood.breadth();
        const Vec eye{-.42F + .62F * go, .10F + .05F * go, -.75F + .55F * go};
        camera = aim(eye, eye + Vec{mix(.27F, .16F, b) - .06F * go, mix(.42F, .27F, b) + .035F * go, 1},
                     mix(1.15F, 1.36F, b), -.012F * std::sin(go * 2));
        for (const auto& cell : dome.veil.cells)
            wash += cell * (1 / float(dome.veil.cells.size()));
        wash = mix(wash, mix(mood.sky, Vec{.6F, .75F, 1}, .4F) * (1.3F * luma(wash)),
                   .42F); // Snow answers green light with blue.
        hut = {0, 0, mix(2.7F, 1.75F, b)};
        hut.x = shore(hut.z) + .16F;
        hut.y = land->height(hut.x, hut.z) + .012F;
    }
    Shade operator()(float u, float v) const {
        const Vec d = camera.ray(u, v);
        const float ice = d.y < 0 ? -camera.eye.y / d.y : Far,
                    ground =
                        land->strike(camera.eye, d, .03F, std::min(Reach, ice), mood.pixel(camera.lens)),
                    home = cabin(camera.eye, d);
        const float first = std::min({ground, ice, home});
        if (first >= Far)
            return {above(d), Far};
        const Vec p = camera.eye + d * first;
        const Vec light = first == home  ? timber(p)
                          : first == ice ? frozen(p, d, first)
                                         : snow(p, first);
        return {air(first, light), first};
    }
    void finish(Canvas& canvas) const {
        stars(canvas, camera, 5200, mix(mood.sky, Vec{1, 1, 1}, .5F), mood.salt + 5);
        std::vector<Pine> pines;
        for (int i = 0; i < 2600; ++i) {
            const float z = .3F + 6.5F * square(chance(i, 11, mood.salt)), side = i % 2 ? 1.F : -1.F,
                        x = side * (shore(z) + .05F + 1.9F * square(chance(i, 12, mood.salt)));
            const float y = land->height(x, z);
            if (y > .008F && y < .55F && length(Vec{x, y, z} - hut) > .25F &&
                slope(x * 1.6F, z * 1.6F, mood.salt + 77).value > -.12F)
                pines.push_back({{x, y - .003F, z},
                                 .07F + .085F * chance(i, 13, mood.salt),
                                 chance(i, 14, mood.salt),
                                 0});
        }
        plant(canvas, camera, std::move(pines), [&](const Pine& pine, float across, float up) {
            const float tier = pineTier(pine, across, up),
                        frost = ramp(.45F, .1F, tier) * ramp(-.9F, .3F, -across + .3F);
            const Vec p = pine.foot + Vec{0, pine.height * up, 0};
            return air(pine.away, (ambient() + hearth(p, {0, .7F, -.7F})) * mix(.05F, .5F, frost));
        });
        // Smoke from the chimney leans with the wind.
        for (int i = 0; i < 26; ++i) {
            const float life = fraction((float(i) + mood.travel() * 16) / 26);
            const Vec p = hut + Vec{.055F + .26F * life * life + .012F * std::sin(life * 9),
                                    .235F + .42F * life, .03F};
            const Vec at = camera.place(p);
            glow(canvas, at.x, at.y, (.012F + .06F * life) * camera.lens / at.z,
                 (ambient() * .22F + Vec{.03F, .018F, .01F}) * (1 - life), length(p - camera.eye));
        }
    }
    Grade grade() const { return {.exposure = 1.25F, .bloom = .16F, .vignette = .3F}; }

  private:
    static constexpr float Reach = 22;
    Mood mood;
    Vec low, high, night;
    std::shared_ptr<const Relief> land;
    std::vector<float> levels; // Heights at which the curtains are sampled, closest near their hems.
    Dome dome;
    Camera camera;
    Vec wash, hut;

    static std::vector<float> heights(int count) {
        std::vector<float> out;
        for (int i = 1; i <= count; ++i)
            out.push_back(1 + 2.4F * std::pow(float(i) / float(count), 1.4F));
        return out;
    }
    // Small frames need a smaller sky.
    float fineness() const {
        return std::clamp(std::sqrt(float(std::min(mood.size.width(), mood.size.height())) / 720), .42F,
                          1.2F);
    }
    static float shore(float z) { return mix(.5F, 1.9F, ramp(-1, 3.4F, z)) * ramp(7, 5, z); }
    static Relief freeze(int salt) {
        const float shift = 40 * chance(5, 2, salt);
        Relief land(896, 23, -11.5F, -1.6F, [&](float x, float z) {
            const float off =
                std::abs(x + .3F * std::sin(z * .7F)) + .3F * slope(x * 1.2F, z * 1.2F, salt + 60).value;
            const float bank = ramp(shore(z) - .12F, shore(z) + .65F, off),
                        rise = ramp(shore(z), shore(z) + 5, off) + ramp(5.5F, 10, z);
            const float drift = .5F + slope(x * 1.1F, z * 1.7F, salt + 61).value;
            const float peaks = alpine(x * .42F + shift, z * .42F, 9, salt + 200);
            return -.05F + bank * (.08F + .10F * drift) +
                   (rise * (.06F + 1.35F * peaks) + ramp(6.5F, 12, z) * (.45F + 1.9F * peaks)) *
                       ramp(11.4F, 9, std::abs(x));
        });
        weather(land, 70000, salt + 91);
        return land;
    }
    // Curtains hang along the zero lines of a slow wave that drifting noise bends and folds, so every
    // sky has some and no two match. Light is gathered through their height, sharp below and fading far
    // above.
    Vec curtains(Vec d) const {
        if (d.y < .02F)
            return {};
        const float flow = mood.travel(), pulse = mood.time * (1 + 2 * mood.drive);
        Vec sum;
        float last = 1;
        for (const float level : levels) {
            const float rise = level - last, stride = rise / d.y;
            const float y = .5F * (level + last), away = y / d.y;
            last = level;
            if (away > 24)
                break;
            const float x = d.x * away, z = d.z * away;
            const float alive =
                .40F +
                .60F *
                    ramp(.24F, .68F,
                         .5F + .9F * slope(x * .13F - pulse * .22F, z * .13F + 5, mood.salt + 34).value);
            const float sway = .22F * slope(x * .5F, z * .5F + flow * .8F, mood.salt + 31).value;
            const auto n = slope(x * .15F + sway + flow * .10F,
                                 z * .2F + mood.chanceOf(1) * 20 + flow * .16F, mood.salt + 30);
            constexpr float Bend = .8F, Swing = .36F,
                            Often = 4.6F; // Strength of the noise and wave, and its pace.
            // One crossing always hangs in front of the camera, between the peaks and the zenith.
            const float phase =
                (z - 1.5F - 1.3F * mood.chanceOf(2)) * .2F * Often + x * .16F + (flow - .5F) * .35F;
            const float across = Bend * n.dx + Swing * std::cos(phase) * (.16F / .15F),
                        ahead = Bend * n.dy + Swing * Often * std::cos(phase);
            const float steep = std::sqrt(across * across + ahead * ahead) + .12F,
                        distance = std::abs(Bend * n.value + Swing * std::sin(phase)) / steep;
            const float width = .013F + .22F * stride,
                        sheet = std::exp(-square(distance / width)) * (.013F / width);
            const float veil = .018F * std::exp(-distance * 11);
            if (sheet + veil < .002F)
                continue;
            const float ray =
                .5F +
                slope(x * 2.6F + flow * 1.1F, z * 2.6F, mood.salt + 32).value * hump(stride, .55F) +
                .6F * slope(x * 7 - flow * 1.7F, z * 7, mood.salt + 33).value * hump(stride, .16F);
            const float lift = (y - 1) / 2.4F,
                        fade = ramp(0, .035F, lift) * std::exp(-lift * (2.6F + 2.4F * (1 - sat(ray))));
            const Vec tint = mix(mix(low, high, ramp(.10F, .55F, lift)), mix(low, Vec{1, 1, 1}, .35F),
                                 ramp(.07F, .0F, lift) * .6F);
            sum += tint * ((sheet * (.25F + 1.5F * sat(ray)) + veil * .5F) * fade * alive * rise /
                           (d.y + .25F));
        }
        return sum * (7.2F * ramp(.02F, .16F, d.y) * (.75F + .25F * mood.drive));
    }
    Vec above(Vec d) const {
        const float up = std::max(d.y, 0.F);
        return night * (.35F + 1.9F * std::exp(-up * 4)) + low * (.018F * std::exp(-up * 7)) +
               dome.look(d);
    }
    Vec ambient() const { return wash * .8F + night * 2.6F; }
    Vec air(float t, Vec light) const {
        const float thick = 1 - std::exp(-t * .055F);
        return mix(light, night * 1.5F + wash * .34F, thick);
    }
    // Warm light from the cabin windows.
    Vec hearth(Vec p, Vec n) const {
        const Vec gap = hut + Vec{-.02F, .05F, -.12F} - p;
        const float away2 = dot(gap, gap);
        return Vec{1, .5F, .17F} *
               (.0042F * (.25F + std::max(dot(n, unit(gap)), 0.F)) / (away2 + .0025F));
    }
    Vec snow(Vec p, float t) const {
        const float fine = ramp(5, .6F, t);
        const auto wind = slope(p.x * 7, p.z * 19, mood.salt + 40),
                   grain = slope(p.x * 60, p.z * 60, mood.salt + 41);
        const Vec n =
            unit(land->normal(p.x, p.z, std::max(.014F, t * .0018F)) +
                 Vec{wind.dx * .06F + grain.dx * .05F, 0, wind.dy * .06F + grain.dy * .05F} * fine);
        const float bare = ramp(.72F, .5F, n.y + .1F * wind.value) * ramp(.05F, .2F, p.y);
        const Vec albedo = mix(Vec{.78F, .84F, .92F}, Vec{.07F, .075F, .09F}, bare);
        const float open = std::clamp(land->openness(p.x, p.z, .09F, 20), .4F, 1.6F);
        const float moon = std::max(dot(n, unit({-.62F, .42F, -.55F})), 0.F),
                    back = std::max(dot(n, unit({.25F, .75F, .6F})), 0.F);
        const Vec light = wash * (.35F + 1.35F * back) + night * 1.6F +
                          mix(mood.sky, Vec{.7F, .8F, 1}, .6F) * (.10F * moon);
        const float spark = chance(whole(p.x * 420), whole(p.z * 420), mood.salt) > .9965F
                                ? 2.5F * ramp(2.2F, .5F, t)
                                : 0;
        return albedo * (light * open + hearth(p, n)) + wash * (spark * (1 - bare));
    }
    Vec frozen(Vec p, Vec d, float t) const {
        const auto broad = slope(p.x * 3.1F, p.z * 3.1F, mood.salt + 50),
                   small = slope(p.x * 21, p.z * 21, mood.salt + 51);
        const float detail = ramp(4, .3F, t);
        const Vec n = unit({broad.dx * .006F + small.dx * .012F * detail, 1,
                            broad.dy * .006F + small.dy * .012F * detail});
        const float blown = ramp(.5F, .68F, layers(p.x * 1.5F + 3, p.z * 3.4F, 5, mood.salt + 52));
        const float fresnel = .10F + .9F * std::pow(1 - sat(-dot(d, n)), 3.F);
        Vec r = mirror(d, n);
        r.y = std::max(r.y, .004F);
        const Vec seen = reflected(p, unit(r), t);
        // Cracks near the surface and deeper ones that slide beneath them.
        const auto crack = [&](float depth, float scale, int salt) {
            const Vec q = p + d * (depth / std::max(-d.y, .08F));
            const float bend = .25F * slope(q.x * 3, q.z * 3, salt + 5).value,
                        line = std::abs(slope(q.x * scale + bend, q.z * scale - bend, salt).value);
            const float width = .012F + t * scale * .0035F;
            return ramp(width, 0, line) * std::min(1.F, .02F / width);
        };
        const float cracks = crack(0, 1.9F, mood.salt + 53) * .8F +
                             crack(.02F, 3.3F, mood.salt + 54) * .4F +
                             crack(.05F, 1.3F, mood.salt + 55) * .3F;
        const Vec deep = (mix(Vec{.03F, .16F, .2F}, mood.sky, .5F) * .5F) * ambient();
        const Vec ice = mix(deep + ambient() * (cracks * .38F), seen, fresnel * .85F);
        const Vec cover = Vec{.74F, .8F, .88F} * (ambient() * .85F + hearth(p, {0, 1, 0}));
        return mix(ice, cover, blown * .85F) + hearth(p, {0, 1, 0}) * .05F;
    }
    Vec reflected(Vec p, Vec r, float t) const {
        if (const float home = cabin(p, r); home < Far)
            return timber(p + r * home);
        const float hit =
            land->strike(p + Vec{0, .001F, 0}, r, .02F, Reach, 2 * mood.pixel(camera.lens));
        if (hit < Far)
            return air(hit, snow(p + r * hit, hit + t));
        // Ice blurs the sky it mirrors.
        return (above(unit(r + Vec{0, .055F, 0})) + above(r) +
                above(unit(r - Vec{0, std::min(.055F, r.y * .8F), 0}))) *
               (1 / 3.F);
    }
    static float plank(Vec p, Vec half) {
        const Vec e{std::abs(p.x) - half.x, std::abs(p.y) - half.y, std::abs(p.z) - half.z};
        return length({std::max(e.x, 0.F), std::max(e.y, 0.F), std::max(e.z, 0.F)}) +
               std::min(std::max({e.x, e.y, e.z}), 0.F);
    }
    static float roof(Vec p) {
        const float slab = std::abs((p.y - .118F) * .82F + std::abs(p.x) * .57F) - .009F;
        return std::max({slab, std::abs(p.z) - .098F, std::abs(p.x) - .098F});
    }
    static float walls(Vec p) {
        const float gable = std::max({(p.y - .112F) * .82F + std::abs(p.x) * .57F, std::abs(p.x) - .074F,
                                      std::abs(p.z) - .082F, -p.y - .03F});
        return std::min(gable, plank(p - Vec{.04F, .125F, .02F}, {.011F, .035F, .011F}));
    }
    static constexpr float Size = 1.45F;
    Vec local(Vec p) const {
        const Vec q = p - hut;
        return Vec{q.x * .88F + q.z * .47F, q.y, q.z * .88F - q.x * .47F} * (1 / Size);
    }
    float cabin(Vec o, Vec d) const {
        const Vec gap = hut + Vec{0, .06F, 0} - o;
        const float along = dot(gap, d), off2 = dot(gap, gap) - along * along;
        if (along < 0 || off2 > .03F * Size * Size)
            return Far;
        float t = along - .18F * Size;
        for (int i = 0; i < 60 && t < along + .18F * Size; ++i) {
            const Vec q = local(o + d * t);
            const float away = std::min(roof(q), walls(q)) * Size;
            if (away < .0006F)
                return t;
            t += away * .9F;
        }
        return Far;
    }
    Vec timber(Vec p) const {
        const Vec q = local(p);
        if (roof(q) < walls(q))
            return Vec{.8F, .86F, .94F} * ambient() *
                   (q.y > .115F - std::abs(q.x) * .695F ? 1.05F : .25F);
        const bool front = std::abs(q.z) > .0795F;
        const float x = front ? std::abs(std::abs(q.x) - .036F) : std::abs(std::abs(q.z) - .038F),
                    y = std::abs(q.y - .045F);
        const float pane = ramp(.0165F, .0150F, x) * ramp(.0175F, .016F, y),
                    bars = ramp(.0008F, .0016F, std::min(x, y));
        const float logs = .6F + .4F * std::abs(std::sin(q.y * 420));
        return Vec{.17F, .10F, .06F} * (ambient() * logs + Vec{.05F, .025F, .01F}) +
               Vec{1, .52F, .16F} * (4.2F * pane * bars);
    }
};

// Ribbon: silk and light spiraling through the dark -----------------------------------------------

class Ribbon {
  public:
    explicit Ribbon(const Mood& given) : mood(given) {
        const float go = mood.travel();
        camera = aim({}, {.10F * std::sin(go * 2 + 1), .06F * std::cos(go * 1.7F), 1}, 1.25F,
                     .10F * std::sin(go * 1.6F) - .05F);
        const Vec far = path(11);
        core = unit(far);
        palette = {mood.accent, turned(mood.accent, -.75F), mix(mood.sky, mood.accent, .12F),
                   turned(mood.sky, .5F), mix(mood.accent, Vec{1, 1, 1}, .45F)};
        for (int i = 0; i < Count; ++i)
            weave(i);
    }
    Shade operator()(float u, float v) const { return {backdrop(camera.ray(u, v)), Far}; }
    void finish(Canvas& canvas) const {
        rasterize(canvas);
        for (int i = 0; i < 460; ++i) {
            const float z = .5F + 13 * fraction(chance(i, 1, mood.salt + 5) - mood.travel() * .42F),
                        angle = chance(i, 2, mood.salt + 5) * 2 * Pi + mood.travel() * .5F;
            const float r = .15F + 1.9F * std::sqrt(chance(i, 3, mood.salt + 5));
            const Vec p = path(z) + Vec{std::cos(angle) * r, std::sin(angle) * r * .8F, 0},
                      at = camera.place(p);
            const float blur = .055F * std::abs(1 / z - 1 / 3.2F), size = .004F * camera.lens / z + blur,
                        bright = .4F + 2.6F * std::pow(chance(i, 4, mood.salt + 5), 4.F);
            const float fade = ramp(.5F, 1.1F, z) * ramp(13.5F, 9, z);
            glow(canvas, at.x, at.y, size,
                 palette[std::size_t(i) % palette.size()] *
                     (bright * fade * std::min(1.2F, square(.009F / size) * 3 + .03F)),
                 z);
        }
    }
    Grade grade() const { return {.exposure = 1.05F, .bloom = .2F, .streak = .02F, .vignette = .34F}; }

  private:
    static constexpr int Count = 22, Bands = 11, Along = 420,
                         Across = 8; // Broad bands first, then threads.
    struct Knot {
        Vec at, normal;
        float along = 0, across = 0;
    };
    struct Point { // A knot on the sample grid, divided by depth for true perspective.
        float x = 0, y = 0, near = 0;
        Knot knot;
    };
    struct Triangle {
        std::array<int, 3> corners;
        int owner;
    };
    struct Fragment {
        float near = 0;
        Vec at, normal;
        float along = 0, across = 0;
        int owner = 0;
    };
    Mood mood;
    Camera camera;
    Vec core;
    std::array<Vec, 5> palette;
    std::vector<Knot> knots;

    // The tunnel the ribbons follow, bending as it recedes.
    Vec path(float z) const {
        const float go = mood.travel(), b = mood.breadth(), bend = square(z / 11);
        return {(1.7F * b * std::sin(z * .16F + go * 1.1F + 5 * mood.chanceOf(1)) + .4F) * bend * 1.3F,
                1.1F * std::sin(z * .19F + go * .8F + 5 * mood.chanceOf(2)) * bend, z};
    }
    // Broad bands turn together on two alternating layers, so they weave past each other but never
    // cut through. Threads wander freely.
    Vec spine(int i, float z) const {
        const float key = chance(i, 1, mood.salt + 7), go = mood.travel(), flow = z + go * 3.1F;
        const bool broad = i < Bands;
        const float own = broad ? .12F * key : key,
                    layer = broad ? (i % 2 ? .27F : -.17F)
                                  : .35F * (chance(i, 2, mood.salt + 7) - .3F) +
                                        .22F * std::sin(flow * 1.7F + key * 50);
        const float angle = 2 * Pi * (float(i) + 2 * own) / Bands +
                            flow * (.30F + (broad ? 0 : .10F * (key - .5F))) +
                            .5F * std::sin(flow * .43F + own * 8 + 6 * mood.chanceOf(3));
        const float r = 1.10F + layer + (broad ? .12F : .30F) * std::sin(flow * .55F + own * 31);
        const float spread = r + 1.1F * square(ramp(1.7F, .2F, z)); // The near ends leave the frame.
        return path(z) + Vec{std::cos(angle) * spread, std::sin(angle) * spread * .78F, 0};
    }
    void weave(int i) {
        const float key = chance(i, 3, mood.salt + 7),
                    wide = i < Bands ? .12F + .27F * key : .006F + .010F * key;
        for (int a = 0; a <= Along; ++a) {
            const float s = float(a) / Along, z = .2F + 13.6F * s * s;
            const Vec at = spine(i, z), ahead = unit(spine(i, z + .03F) - spine(i, z - .03F)),
                      outward = unit(at - path(z));
            const Vec side = unit(cross(ahead, outward)), up = cross(side, ahead);
            const float flow = z + mood.travel() * 3.1F, twist = .55F * std::sin(flow * .8F + key * 17) +
                                                                 .5F * std::sin(flow * .37F + key * 9);
            const Vec across = side * std::cos(twist) + up * std::sin(twist),
                      normal = cross(across, ahead);
            const float width = wide * (.75F + .25F * std::sin(flow * .6F + key * 5));
            for (int c = 0; c <= Across; ++c) {
                const float v = float(c) / Across * 2 - 1, curl = .28F * v * std::abs(v);
                knots.push_back({at + across * (v * width) + normal * (curl * v * width),
                                 unit(normal - across * (2.2F * curl * (v < 0 ? -1.F : 1.F))), flow, v});
            }
        }
    }
    Vec backdrop(Vec d) const {
        const float mu = std::max(dot(d, core), 0.F),
                    swirl = layers(Vec{d.x * 2.2F, d.y * 2.2F, mood.travel() * .6F}, 4, mood.salt + 9);
        const Vec base = mood.sky * (.022F + .035F * mood.air * swirl);
        return base + mix(mood.sky, mood.accent, .55F) * (.10F * std::pow(mu, 7.F) * (.5F + swirl)) +
               mix(mood.accent, Vec{1, 1, 1}, .3F) *
                   (.5F * std::pow(mu, 60.F) + 1.5F * std::pow(mu, 700.F));
    }
    // Large soft lamps around the tunnel, seen in the satin.
    static float lamps(Vec r) {
        const auto tube = [&](Vec axis, float width) { return hump(dot(r, unit(axis)), width); };
        return 1.3F * tube({.35F, .9F, -.1F}, .13F) * ramp(-.4F, .5F, r.y + r.x) +
               .9F * tube({.9F, -.25F, .2F}, .10F) * ramp(-.2F, .6F, r.z + .4F) +
               .35F * ramp(-.2F, 1, r.y);
    }
    Vec satin(const Fragment& f) const {
        const Vec d = unit(f.at);
        const Vec n = dot(f.normal, d) > 0 ? f.normal * -1.F : f.normal;
        const std::size_t own = std::size_t(f.owner) % palette.size();
        const float depth = f.at.z, fade = std::exp(-std::max(depth - 1.4F, 0.F) * .15F);
        const float beat = fraction(f.along * .16F + chance(f.owner, 5) - mood.travel() * .7F),
                    pulse = .3F + 1.9F * std::exp(-square((beat - .5F) * 5));
        if (f.owner >= Bands)
            return mix(backdrop(d) * 1.2F, mix(palette[own], Vec{1, 1, 1}, .3F) * (.12F + 1.5F * pulse),
                       fade);
        const float blend = .5F + .5F * std::sin(f.along * .7F + float(f.owner) * 2.1F);
        const Vec dye = mix(palette[own], palette[(own + 2) % palette.size()], blend);
        const float facing = sat(-dot(n, d)), rim = std::pow(1 - facing, 3.F);
        const Vec toCore = unit(path(9) - f.at);
        // Cloth turned toward the core glows through. Folds facing away fall into deep shade.
        const float lit = .035F + .85F * std::pow(.5F + .5F * dot(n, toCore), 2.2F) + .12F * sat(n.y);
        const float shine = lamps(mirror(d, n));
        Vec light = dye * dye * (lit * .5F) + dye * (lit * .16F) +
                    mix(dye, Vec{1, 1, 1}, .5F) * (shine * (.16F + .9F * rim)) +
                    turned(dye, .6F) * (rim * .3F);
        // Current runs just inside the hems.
        const float hem = hump(1 - std::abs(f.across) - .055F, .028F),
                    halo = std::exp(-(1 - std::abs(f.across)) * 7);
        light += mix(palette[own], Vec{1, 1, 1}, .4F) * ((3.2F * hem + .16F * halo) * pulse);
        return mix(backdrop(d) * 1.2F, light, fade);
    }

    static constexpr int Fine = 2, Band = 16; // Samples per pixel side, pixel rows per band.
    void rasterize(Canvas& canvas) const {
        std::vector<Point> points(knots.size());
        eachRow(int(knots.size() / 1024) + 1, [&](int part) {
            for (std::size_t i = std::size_t(part) * 1024;
                 i < std::min(knots.size(), std::size_t(part + 1) * 1024); ++i) {
                const Vec at = camera.place(knots[i].at);
                points[i] = {canvas.x(at.x) * Fine, canvas.y(at.y) * Fine, at.z > .05F ? 1 / at.z : 0,
                             knots[i]};
            }
        });
        const int bands = (canvas.height + Band - 1) / Band;
        std::vector<std::vector<Triangle>> bins;
        bins.resize(std::size_t(bands));
        const auto file = [&](int a, int b, int c, int owner) {
            const auto &p = points[std::size_t(a)], &q = points[std::size_t(b)],
                       &r = points[std::size_t(c)];
            if (p.near == 0 || q.near == 0 || r.near == 0 || std::max({p.x, q.x, r.x}) < 0 ||
                std::min({p.x, q.x, r.x}) > float(canvas.width * Fine))
                return;
            const float top = std::min({p.y, q.y, r.y}), bottom = std::max({p.y, q.y, r.y});
            if (bottom < 0 || top > float(canvas.height * Fine))
                return;
            const int from = std::max(0, int(std::max(top, 0.F)) / (Band * Fine)),
                      to = std::min(bands - 1, int(bottom) / (Band * Fine));
            for (int band = from; band <= to; ++band)
                bins[std::size_t(band)].push_back({{a, b, c}, owner});
        };
        constexpr int Row = Across + 1;
        for (int i = 0; i < Count; ++i)
            for (int a = 0; a < Along; ++a)
                for (int c = 0; c < Across; ++c) {
                    const int k = (i * (Along + 1) + a) * Row + c;
                    file(k, k + 1, k + Row, i);
                    file(k + 1, k + Row + 1, k + Row, i);
                }
        eachRow(bands, [&](int band) { fill(canvas, points, bins[std::size_t(band)], band); });
    }
    void fill(Canvas& canvas, const std::vector<Point>& points, const std::vector<Triangle>& triangles,
              int band) const {
        const int wide = canvas.width * Fine, top = band * Band * Fine,
                  rows = std::min(Band, canvas.height - band * Band) * Fine;
        std::vector<Fragment> samples(std::size_t(wide) * std::size_t(rows));
        for (const auto& triangle : triangles)
            cover(samples, wide, top, rows, points, triangle);
        for (int y = 0; y < rows / Fine; ++y)
            for (int x = 0; x < canvas.width; ++x)
                resolve(canvas.at(x, band * Band + y), samples, wide, x * Fine, y * Fine);
    }
    static void cover(std::vector<Fragment>& samples, int wide, int top, int rows,
                      const std::vector<Point>& points, const Triangle& triangle) {
        const auto &a = points[std::size_t(triangle.corners[0])],
                   &b = points[std::size_t(triangle.corners[1])],
                   &c = points[std::size_t(triangle.corners[2])];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6F)
            return;
        const int left = std::max(0, int(std::max(std::min({a.x, b.x, c.x}), 0.F))),
                  right = std::min(float(wide - 1), std::max({a.x, b.x, c.x}));
        const int first = std::max(top, int(std::max(std::min({a.y, b.y, c.y}), 0.F))),
                  last = std::min(float(top + rows - 1), std::max({a.y, b.y, c.y}));
        for (int y = first; y <= last; ++y)
            for (int x = left; x <= right; ++x) {
                const float px = float(x) + .5F, py = float(y) + .5F;
                const float wb = ((px - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) / area,
                            wc = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area,
                            wa = 1 - wb - wc;
                if (wa < 0 || wb < 0 || wc < 0)
                    continue;
                const float near = wa * a.near + wb * b.near + wc * c.near;
                auto& sample = samples[std::size_t(y - top) * std::size_t(wide) + std::size_t(x)];
                if (near <= sample.near)
                    continue;
                const float ka = wa * a.near / near, kb = wb * b.near / near, kc = wc * c.near / near;
                sample = {near,
                          a.knot.at * ka + b.knot.at * kb + c.knot.at * kc,
                          unit(a.knot.normal * ka + b.knot.normal * kb + c.knot.normal * kc),
                          a.knot.along * ka + b.knot.along * kb + c.knot.along * kc,
                          a.knot.across * ka + b.knot.across * kb + c.knot.across * kc,
                          triangle.owner};
            }
    }
    void resolve(Shade& pixel, const std::vector<Fragment>& samples, int wide, int x, int y) const {
        Vec sum;
        float weights = 0, nearest = 0;
        for (int i = 0; i < Fine * Fine; ++i) {
            const auto& sample =
                samples[std::size_t(y + i / Fine) * std::size_t(wide) + std::size_t(x + i % Fine)];
            const Vec light = sample.near > 0 ? satin(sample) : pixel.light;
            const float weight = 1 / (1 + luma(light));
            sum += light * weight;
            weights += weight;
            nearest = std::max(nearest, sample.near);
        }
        pixel.light = sum * (1 / weights);
        if (nearest > 0)
            pixel.depth = 1 / nearest;
    }
};

// Entry -------------------------------------------------------------------------------------------

template <class World> QImage film(const Mood& mood) {
    const World world(mood);
    Canvas canvas = paint(mood.size, world);
    world.finish(canvas);
    return develop(canvas, world.grade());
}
struct Entry {
    const char* key;
    QImage (*render)(const Mood&);
};
constexpr std::array<Entry, 6> Scenes{{{"ridge", film<Ridge>},
                                       {"orbit", film<Orbit>},
                                       {"ocean", film<Ocean>},
                                       {"city", film<City>},
                                       {"aurora", film<Aurora>},
                                       {"ribbon", film<Ribbon>}}};

float linear(double channel) {
    const auto c = float(channel);
    return c <= .04045F ? c / 12.92F : std::pow((c + .055F) / 1.055F, 2.4F);
}
// The hue at full strength. Black has no hue, so it lights a scene in neutral gray.
Vec hue(Vec c) {
    const Vec lifted = c + Vec{.015F, .015F, .015F};
    return lifted * (1 / std::max({lifted.x, lifted.y, lifted.z}));
}
Vec linear(const QColor& color, const QColor& fallback) {
    const QColor known = (color.isValid() ? color : fallback).toRgb();
    return {linear(known.redF()), linear(known.greenF()), linear(known.blueF())};
}
double within(double value, double high, double missing) {
    return std::isnan(value) ? missing : std::clamp(value, 0., high);
}
Mood moodOf(const QColor& accent, const QColor& sky, double progress, int seed, QSize size,
            double energy) {
    const Vec air = linear(sky, QColor(0x3f, 0x6f, 0xb5));
    return {.accent = hue(linear(accent, QColor(0xff, 0x9a, 0x4d))),
            .sky = hue(air),
            .air = std::clamp(.25F + 1.4F * std::max({air.x, air.y, air.z}), .3F, 1.F),
            .time = float(within(progress, 1, 0)),
            .drive = float(within(energy, 2, 1)),
            .salt = int(scramble(std::uint32_t(seed)) & 0xffffU),
            .size = size};
}
} // namespace

QStringList motionScenes() {
    QStringList keys;
    for (const auto& scene : Scenes)
        keys << QString::fromLatin1(scene.key);
    return keys;
}

QImage motionArt(const QString& scene, const QColor& accent, const QColor& sky, double progress,
                 int seed, QSize size, double energy) {
    constexpr int Largest = 8192;
    if (size.width() < 1 || size.height() < 1 || size.width() > Largest || size.height() > Largest)
        throw std::invalid_argument("A motion frame needs a size between 1 and 8192 pixels per side.");
    const auto found = std::find_if(Scenes.begin(), Scenes.end(), [&](const Entry& entry) {
        return scene == QLatin1String(entry.key);
    });
    if (found == Scenes.end())
        throw std::invalid_argument("There is no motion scene named " + scene.toStdString() + ".");
    return found->render(moodOf(accent, sky, progress, seed, size, energy));
}
} // namespace aureon::creative

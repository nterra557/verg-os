// Tuning for small laptop speakers that sound thin, as a LADSPA plugin for
// PipeWire's filter chain, which has equalisers but nothing that holds loud
// sound back.
//
// Everything comes down a little except the low mids (warmth), so the sound
// is fuller by balance, at every level, and not by being louder. Quiet and
// normal sound also gets more below 300 Hz, where such speakers fall away.
// The louder that part gets the less is added: the volume slider comes after
// this filter, so to it most music is loud, and the balance has to be right
// without that lift. What lies under the speakers' range is taken out, as it
// only rattles, and a limiter keeps the sum from clipping.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

extern "C" {
// The LADSPA 1.1 interface, as far as it is used here.
typedef float LADSPA_Data;
typedef void *LADSPA_Handle;
struct LADSPA_PortRangeHint {
    int HintDescriptor;
    LADSPA_Data LowerBound, UpperBound;
};
struct LADSPA_Descriptor {
    unsigned long UniqueID;
    const char *Label;
    int Properties;
    const char *Name, *Maker, *Copyright;
    unsigned long PortCount;
    const int *PortDescriptors;
    const char *const *PortNames;
    const LADSPA_PortRangeHint *PortRangeHints;
    void *ImplementationData;
    LADSPA_Handle (*instantiate)(const LADSPA_Descriptor *, unsigned long);
    void (*connect_port)(LADSPA_Handle, unsigned long, LADSPA_Data *);
    void (*activate)(LADSPA_Handle);
    void (*run)(LADSPA_Handle, unsigned long);
    void (*run_adding)(LADSPA_Handle, unsigned long);
    void (*set_run_adding_gain)(LADSPA_Handle, LADSPA_Data);
    void (*deactivate)(LADSPA_Handle);
    void (*cleanup)(LADSPA_Handle);
};
}

namespace
{
constexpr int input = 1, output = 2, control = 4, audio = 8;
constexpr int bounded = 1 | 2;

enum Port { InL, InR, OutL, OutR, LowCut, Bass, Presence, Ceiling, Warmth, Level, Ports };
const int kinds[Ports] = {input | audio, input | audio, output | audio, output | audio,
                          input | control, input | control, input | control, input | control, input | control, input | control};
const char *const names[Ports] = {"In L", "In R", "Out L", "Out R",
                                  "Low cut (Hz)", "Bass (dB)", "Presence (dB)", "Ceiling (dB)", "Warmth (dB)", "Level (dB)"};
const LADSPA_PortRangeHint hints[Ports] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0},
                                           {bounded, 40, 300}, {bounded, 0, 12}, {bounded, -12, 12}, {bounded, -12, 0},
                                           {bounded, 0, 12}, {bounded, -12, 0}};

constexpr double bassTop = 300;
constexpr double presenceAt = 3200, presenceQ = 0.8;
constexpr double warmthAt = 210, warmthQ = 0.7;
// How loud the bass part may get before its lift is taken back.
constexpr double bassRoom = 0.32;

double fromDb(double db)
{
    return std::pow(10, db / 20);
}

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] = {}, z2[2] = {};

    void set(double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {
        b0 = nb0 / a0;
        b1 = nb1 / a0;
        b2 = nb2 / a0;
        a1 = na1 / a0;
        a2 = na2 / a0;
    }
    // More or less around one frequency.
    void bell(double rate, double at, double q, double db)
    {
        const double w = 2 * M_PI * at / rate, c = std::cos(w), al = std::sin(w) / (2 * q), a = std::pow(10, db / 40);
        set(1 + al * a, -2 * c, 1 - al * a, 1 + al / a, -2 * c, 1 - al / a);
    }
    double step(int side, double x)
    {
        const double y = b0 * x + z1[side];
        z1[side] = b1 * x - a1 * y + z2[side];
        z2[side] = b2 * x - a2 * y;
        return y;
    }
};

struct Tune {
    double rate;
    float *ports[Ports] = {};
    float set[Ports] = {};
    Biquad cut, warm, low, presence;
    double bassLevel = 0, lift = 0, level = 1, gain = 1, ceiling = 1;
    double bassAttack, bassRelease, limitRelease;
    // The limiter hears the sound this many samples before it is played.
    std::vector<double> held[2], need;
    size_t at = 0;

    explicit Tune(unsigned long r)
        : rate(double(r))
    {
        const size_t ahead = std::max<size_t>(8, size_t(rate * 0.004));
        held[0].assign(ahead, 0);
        held[1].assign(ahead, 0);
        need.assign(ahead, 1);
        bassAttack = 1 - std::exp(-1 / (rate * 0.004));
        bassRelease = 1 - std::exp(-1 / (rate * 0.18));
        limitRelease = 1 - std::exp(-1 / (rate * 0.12));
    }

    double value(Port p, double otherwise) const
    {
        const double v = ports[p] ? *ports[p] : otherwise;
        return std::isfinite(v) ? std::clamp(v, double(hints[p].LowerBound), double(hints[p].UpperBound)) : otherwise;
    }

    void design()
    {
        const float now[Ports] = {0, 0, 0, 0, float(value(LowCut, 80)), float(value(Bass, 4)), float(value(Presence, -2)),
                                  float(value(Ceiling, -0.5)), float(value(Warmth, 6)), float(value(Level, -4))};
        if (std::equal(now, now + Ports, set))
            return;
        std::copy(now, now + Ports, set);
        lift = fromDb(set[Bass]) - 1;
        level = fromDb(set[Level]);
        ceiling = fromDb(set[Ceiling]);
        const double w = 2 * M_PI * set[LowCut] / rate, c = std::cos(w), al = std::sin(w) / std::sqrt(2);
        cut.set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        // One pole, so that adding it back never dips where the two meet.
        const double k = std::tan(M_PI * bassTop / rate);
        low.set(k, k, 0, 1 + k, k - 1, 0);
        warm.bell(rate, warmthAt, warmthQ, set[Warmth]);
        presence.bell(rate, presenceAt, presenceQ, set[Presence]);
    }

    void run(unsigned long n)
    {
        design();
        for (unsigned long i = 0; i < n; ++i) {
            double x[2], bass[2];
            for (int s = 0; s < 2; ++s) {
                const double in = ports[InL + s][i];
                x[s] = warm.step(s, cut.step(s, std::isfinite(in) ? in * level : 0));
                bass[s] = low.step(s, x[s]);
            }
            const double now = std::max(std::abs(bass[0]), std::abs(bass[1]));
            bassLevel += (now - bassLevel) * (now > bassLevel ? bassAttack : bassRelease) + 1e-20;
            // All of the lift while there is room for it, then only what fits.
            const double added = std::clamp(bassRoom / std::max(bassLevel, 1e-9) - 1, 0.0, lift);

            double peak = 0;
            for (int s = 0; s < 2; ++s) {
                x[s] = presence.step(s, x[s] + added * bass[s]);
                peak = std::max(peak, std::abs(x[s]));
            }
            need[at] = peak > ceiling ? ceiling / peak : 1;
            const double want = *std::min_element(need.begin(), need.end());
            // Down in a straight line that arrives with the peak, up slowly.
            if (want < gain)
                gain = std::max(want, gain - (1 - want) / double(need.size()) - 1e-9);
            else
                gain += (want - gain) * limitRelease;
            const size_t next = (at + 1) % need.size();
            for (int s = 0; s < 2; ++s) {
                held[s][at] = x[s];
                ports[OutL + s][i] = float(std::clamp(held[s][next] * gain, -ceiling, ceiling));
            }
            at = next;
        }
    }
};

const LADSPA_Descriptor descriptor = {
    0x574f5354, "speakertune", 4, "VERGOS laptop speaker tuning", "VERGOS", "GPL-3.0-or-later",
    Ports, kinds, names, hints, nullptr,
    [](const LADSPA_Descriptor *, unsigned long rate) -> LADSPA_Handle { return new Tune(rate); },
    [](LADSPA_Handle h, unsigned long p, LADSPA_Data *d) { if (p < Ports) static_cast<Tune *>(h)->ports[p] = d; },
    nullptr,
    [](LADSPA_Handle h, unsigned long n) { static_cast<Tune *>(h)->run(n); },
    nullptr, nullptr, nullptr,
    [](LADSPA_Handle h) { delete static_cast<Tune *>(h); },
};
}

extern "C" __attribute__((visibility("default"))) const LADSPA_Descriptor *ladspa_descriptor(unsigned long i)
{
    return i == 0 ? &descriptor : nullptr;
}

// reSID wrapper. Works with reSID 1.0 (namespace reSID, VICE / daglem/reSID) and 0.16 (no namespace).
#include "resid_shim.h"
#include "sid.h"

namespace reSID {}
using namespace reSID;

struct ResidShim {
    SID sid;
};

extern "C" ResidShim *resid_create(double cpu_hz, int sample_rate, int model) {
    ResidShim *s = new ResidShim();
    s->sid.set_chip_model(model == 8580 ? MOS8580 : MOS6581);
    s->sid.enable_filter(true);
    // SAMPLE_RESAMPLE gives the best quality; reSID computes its own anti-alias filter.
    s->sid.set_sampling_parameters(cpu_hz, SAMPLE_RESAMPLE, (double)sample_rate);
    s->sid.reset();
    return s;
}

extern "C" void resid_destroy(ResidShim *s) { delete s; }

extern "C" void resid_write(ResidShim *s, uint8_t reg, uint8_t val) { s->sid.write(reg & 0x1F, val); }

extern "C" int resid_clock(ResidShim *s, int cycles, int16_t *out, int max) {
    cycle_count dt = cycles;
    int total = 0;
    while (dt > 0 && total < max) {
        int n = s->sid.clock(dt, (short *)out + total, max - total);
        total += n;
        if (n == 0) break;
    }
    return total;
}

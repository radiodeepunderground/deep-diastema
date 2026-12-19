// SPDX-License-Identifier: GPL-3.0-only
#include <ladspa.h>
#include "processor.hpp"
#include <new>
#ifdef RDU_WEB
#include "live.hpp"
using Engine = rdu::LiveProcessor;
#else
using Engine = rdu::Processor;
#endif
namespace {
using namespace rdu;
struct Plugin {
    LADSPA_Descriptor d{};
    LADSPA_PortDescriptor flags[count]{};
    const char* names[count] = {"left_in", "right_in", "left_out", "right_out"};
    LADSPA_PortRangeHint hints[count]{};
    Plugin() {
        d.UniqueID = 0x524455; // Private test ID. Check for collisions before any installation.
        d.Label = "deepdiastema";
        d.Name = "DEEP DIASTEMA S3 Lab";
#ifdef RDU_SERVER
        d.UniqueID = 0x524459;
        d.Label = "deepdiastemaserver";
        d.Name = "DEEP DIASTEMA Server 0.19";
#elif defined(RDU_STARTUP)
        d.UniqueID = 0x524458;
        d.Label = "deepdiastemastart";
        d.Name = "DEEP DIASTEMA Web 0.15";
#elif defined(RDU_METERS)
        d.UniqueID = 0x524457;
        d.Label = "deepdiastemameters";
        d.Name = "DEEP DIASTEMA Web 0.13";
#elif defined(RDU_WEB)
        d.UniqueID = 0x524456;
        d.Label = "deepdiastemaweb";
        d.Name = "DEEP DIASTEMA Web 0.12";
#endif
        d.Maker = "Radio Deep Underground";
        d.Copyright = "Radio Deep Underground";
        d.PortCount = count;
        d.PortDescriptors = flags;
        d.PortNames = names;
        d.PortRangeHints = hints;
        for (int i = 0; i < 4; i++)
            flags[i] = LADSPA_PORT_AUDIO | (i < 2 ? LADSPA_PORT_INPUT : LADSPA_PORT_OUTPUT);
        for (int i = 0; i < numControls; i++) {
            int p = i + 4;
            const auto& s = ports[i];
            names[p] = s.key;
            flags[p] = LADSPA_PORT_CONTROL | LADSPA_PORT_INPUT;
            auto& h = hints[p];
            h.LowerBound = s.low;
            h.UpperBound = s.high;
            h.HintDescriptor = LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE;
            if (s.high == 1)
                h.HintDescriptor = LADSPA_HINT_TOGGLED;
            if (i == 1)
                h.HintDescriptor |= LADSPA_HINT_INTEGER;
            const double x = s.low + defaults[i] * (s.high - s.low);
            if (i == 0)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_100;
            else if (std::abs(x) < 1e-8)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_0;
            else if (x == 1)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_1;
            else if (defaults[i] == 1)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_MAXIMUM;
            else if (defaults[i] == .5)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_MIDDLE;
            else if (defaults[i] == .75)
                h.HintDescriptor |= LADSPA_HINT_DEFAULT_HIGH;
        }
        d.instantiate = [](const LADSPA_Descriptor*, unsigned long sr) -> LADSPA_Handle {
            auto* p = new (std::nothrow) Engine;
            if (p && p->prepare(sr)) {
#ifdef RDU_WEB
                p->start();
#endif
                return p;
            }
            delete p;
            return nullptr;
        };
        d.connect_port = [](LADSPA_Handle h, unsigned long i, float* data) {
            if (i < count)
                static_cast<Engine*>(h)->port[i] = data;
        };
        d.activate = [](LADSPA_Handle h) { static_cast<Engine*>(h)->activate(); };
        d.run = [](LADSPA_Handle h, unsigned long n) { static_cast<Engine*>(h)->run(n); };
        d.cleanup = [](LADSPA_Handle h) { delete static_cast<Engine*>(h); };
    }
};
const Plugin plugin;
} // namespace
extern "C" __attribute__((visibility("default"))) const LADSPA_Descriptor*
ladspa_descriptor(unsigned long index) {
    return index ? nullptr : &plugin.d;
}

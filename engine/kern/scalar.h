#pragma once
#include <glass_ffi.h>

namespace scalar {
bool compatible();
int frost(float, GlassFrostPlan*);
int sample(const GlassSampleQuery*, GlassRect*);
int spring(GlassSpring*, double);
} // namespace scalar

extern "C" {
int stream_spring(GlassSpring*, double);
int stream_frost(float, GlassFrostPlan*);
int stream_sample(const GlassSampleQuery*, GlassRect*);
}

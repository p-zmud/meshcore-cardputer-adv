#pragma once
// Radio settings suggested by the MeshCore community (api.meshcore.nz/api/v1/config, December 2026).
// Only the bands the SX1262 cap is built for.
#include <stdint.h>

namespace radio {
struct Preset {
  const char *name;
  float freq, bw;
  uint8_t sf, cr;
  uint8_t hash; // suggested path hash size, 0: no suggestion
};

static const Preset PRESETS[] = {
  { "Australia", 915.800f, 250.0f, 10, 5, 2 },
  { "Australia (Narrow)", 916.575f, 62.5f, 7, 7, 2 },
  { "Australia (Mid)", 915.075f, 125.0f, 9, 5, 2 },
  { "Australia: SA, WA", 923.125f, 62.5f, 8, 8, 2 },
  { "Australia: QLD", 923.125f, 62.5f, 8, 5, 2 },
  { "Brazil", 923.125f, 62.5f, 8, 8, 0 },
  { "Canada", 910.525f, 62.5f, 7, 5, 3 },
  { "Costa Rica", 910.525f, 125.0f, 11, 5, 0 },
  { "EU/UK (Narrow)", 869.618f, 62.5f, 8, 8, 0 },
  { "EU/UK (Deprecated)", 869.525f, 250.0f, 11, 5, 0 },
  { "Czech Republic (Narrow)", 869.432f, 62.5f, 7, 5, 2 },
  { "Hungary", 869.618f, 62.5f, 7, 5, 2 },
  { "Netherlands", 869.618f, 62.5f, 7, 5, 0 },
  { "Netherlands (Limburg)", 869.618f, 62.5f, 8, 8, 2 },
  { "New Zealand (Narrow)", 917.375f, 62.5f, 7, 5, 2 },
  { "New Zealand (Gisborne)", 917.375f, 250.0f, 11, 5, 1 },
  { "Portugal 868", 869.618f, 62.5f, 7, 6, 2 },
  { "Slovakia", 869.618f, 62.5f, 7, 5, 2 },
  { "Switzerland", 869.618f, 62.5f, 8, 8, 0 },
  { "Thailand", 921.000f, 62.5f, 7, 5, 0 },
  { "USA", 910.525f, 62.5f, 7, 5, 0 },
  { "USA - Southern California", 927.875f, 62.5f, 7, 5, 3 },
  { "Vietnam (Narrow)", 920.250f, 62.5f, 8, 5, 0 },
  { "Vietnam (Deprecated)", 920.250f, 250.0f, 11, 5, 0 },
};
static const int PRESET_COUNT = sizeof PRESETS / sizeof PRESETS[0];

inline int presetOf(float freq, float bw, int sf, int cr) {
  for (int i = 0; i < PRESET_COUNT; i++) {
    const Preset &p = PRESETS[i];
    float df = p.freq - freq, db = p.bw - bw;
    if (df < 0.0005f && df > -0.0005f && db < 0.05f && db > -0.05f && p.sf == sf && p.cr == cr) return i;
  }
  return -1;
}
} // namespace radio

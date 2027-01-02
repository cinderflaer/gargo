/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* This file replaces the CPU info methods originally implemented in
 * src/dsp/cpu.c, due to missing dependencies for Andriod builds. It
 * controls if NEON/SSE/etc is used. */

#include "../dsp/dsp.h"
#include "mozilla/arm.h"
#include "mozilla/SSE.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

extern "C" {
extern VP8CPUInfo VP8GetCPUInfo;
extern VP8CPUInfo SharpYuvGetCPUInfo;
}

static int MozCPUInfo(CPUFeature feature)
{
  switch (feature) {
    case kSSE2:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_sse2(mozilla::supports_sse2() ? 1 : 0);
#else
      return mozilla::supports_sse2();
#endif
    case kSSE3:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_sse3(mozilla::supports_sse3() ? 1 : 0);
#else
      return mozilla::supports_sse3();
#endif
    case kSSE4_1:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_sse4_1(mozilla::supports_sse4_1() ? 1 : 0);
#else
      return mozilla::supports_sse4_1();
#endif
    case kAVX:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_avx(mozilla::supports_avx() ? 1 : 0);
#else
      return mozilla::supports_avx();
#endif
    case kAVX2:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_avx2(mozilla::supports_avx2() ? 1 : 0);
#else
      return mozilla::supports_avx2();
#endif
    case kNEON:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_neon(mozilla::supports_neon() ? 1 : 0);
#else
      return mozilla::supports_neon();
#endif
#if defined(WEBP_USE_MIPS32) || defined(WEBP_USE_MIPS_DSP_R2) || defined(WEBP_USE_MSA)
    case kMIPS32:
    case kMIPSdspR2:
    case kMSA:
      return 1;
#endif
    default:
#ifdef MOZ_FIREBLOOD_GECKO
      return fb_media_wcpu_unknown_feature();
#else
      return 0;
#endif
  }
}

VP8CPUInfo VP8GetCPUInfo = MozCPUInfo;
VP8CPUInfo SharpYuvGetCPUInfo = MozCPUInfo;

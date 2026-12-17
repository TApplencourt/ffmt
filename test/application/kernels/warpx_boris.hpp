#pragma once
/* Copyright 2019 David Grote, Maxence Thevenet, Remi Lehe
 * Weiqun Zhang
 *
 * This file is part of WarpX.
 *
 * License: BSD-3-Clause-LBNL
 */
// SPDX-License-Identifier: BSD-3-Clause-LBNL
// Modified 2026-12-16 for ffmt CI. Specialize UpdateMomentumBoris to the full relativistic step.
// Use deterministic double inputs, component arrays and an optional diagnostic.
// See ../LICENSES for the full terms and notices.
// https://github.com/BLAST-WarpX/warpx/blob/d6708f272f2d526542a2bc9ae1dee0963676a892/Source/Particles/Pusher/UpdateMomentumBoris.H
// https://github.com/BLAST-WarpX/warpx/blob/d6708f272f2d526542a2bc9ae1dee0963676a892/Source/ablastr/constant.H
// Adapted from WarpX, Source/Particles/Pusher/UpdateMomentumBoris.H.
// Copyright 2019 David Grote, Maxence Thevenet, Remi Lehe, Weiqun Zhang.
// Physical constants: Copyright 2019-2022 Andrew Myers, Luca Fedeli,
// Maxence Thevenet, Weiqun Zhang, Axel Huebl.
// License: BSD-3-Clause-LBNL; full terms in ../LICENSES/WarpX-LICENSE.txt.
// Additional notice: ../LICENSES/WarpX-NOTICE.txt.
inline constexpr const char *kernel_name = "warpx_boris";
inline constexpr int diagnostic_index = 0;
inline constexpr int input_count = 12;
inline constexpr int output_count = 3;

APP_HD inline void initialize(State &s, int i) {
  for (double &x : s.v) x = 0.0;
  constexpr double c = 299792458.0;
  const double k = static_cast<double>(i % 97);
  s.v[0] = 0.10 * c + 2000.0 * k;  // ux, uy, uz: momentum divided by mass
  s.v[1] = -0.02 * c + 500.0 * static_cast<double>(i % 29);
  s.v[2] = 0.03 * c - 750.0 * static_cast<double>(i % 31);
  s.v[3] = 2.0e6 + 2.0e4 * k;     // electric field, SI units
  s.v[4] = -1.0e6 + 1.0e4 * static_cast<double>(i % 13);
  s.v[5] = 5.0e5;
  s.v[6] = 0.1 + 0.001 * static_cast<double>(i % 17);  // magnetic field
  s.v[7] = -0.2;
  s.v[8] = 1.0;
  s.v[9] = -1.602176634e-19;       // electron charge
  s.v[10] = 9.1093837139e-31;      // electron mass, upstream CODATA 2022
  s.v[11] = 1.0e-12;              // time step
}

APP_HD inline void compute(State &s, int) {
  double &ux = s.v[0];
  double &uy = s.v[1];
  double &uz = s.v[2];
  const double Ex = s.v[3], Ey = s.v[4], Ez = s.v[5];
  const double Bx = s.v[6], By = s.v[7], Bz = s.v[8];
  const double q = s.v[9], m = s.v[10], dt = s.v[11];

  // Upstream MomentumPushType::Full specialization, preserving operation order.
  const double econst = 0.5 * q * dt / m;
  ux += econst * Ex;
  uy += econst * Ey;
  uz += econst * Ez;
  constexpr double c = 299792458.0;
  constexpr double inv_c2 = 1.0 / (c * c);
  const double inv_gamma =
      1.0 / std::sqrt(1.0 + (ux * ux + uy * uy + uz * uz) * inv_c2);
  const double tx = econst * inv_gamma * Bx;
  const double ty = econst * inv_gamma * By;
  const double tz = econst * inv_gamma * Bz;
  const double tsqi = 2.0 / (1.0 + tx * tx + ty * ty + tz * tz);
  const double sx = tx * tsqi;
  const double sy = ty * tsqi;
  const double sz = tz * tsqi;
  const double ux_p = ux + uy * tz - uz * ty;
  const double uy_p = uy + uz * tx - ux * tz;
  const double uz_p = uz + ux * ty - uy * tx;
  ux += uy_p * sz - uz_p * sy;
  uy += uz_p * sx - ux_p * sz;
  uz += ux_p * sy - uy_p * sx;
  ux += econst * Ex;
  uy += econst * Ey;
  uz += econst * Ez;
}

APP_HD inline void emit_multi(const State &s, int i) {
  APP_PRINT("APP id=%d ux=%.6e uy=%.6e uz=%.6e\n",
            "APP id={} ux={:.6e} uy={:.6e} uz={:.6e}\n", i, s.v[0], s.v[1],
            s.v[2]);
}

inline int expected_multi(char *dst, std::size_t cap, const State &s, int i) {
  return std::snprintf(dst, cap, "APP id=%d ux=%.6e uy=%.6e uz=%.6e\n", i,
                       s.v[0], s.v[1], s.v[2]);
}

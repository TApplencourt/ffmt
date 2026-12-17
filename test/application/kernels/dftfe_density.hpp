#pragma once
// ---------------------------------------------------------------------
//
// Copyright (c) 2017-2025 The Regents of the University of Michigan and DFT-FE
// authors.
//
// This file is part of the DFT-FE code.
//
// The DFT-FE code is free software; you can use it, redistribute
// it, and/or modify it under the terms of the GNU Lesser General
// Public License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
// The full text of the license can be found in the file LICENSE at
// the top level of the DFT-FE distribution.
//
// ---------------------------------------------------------------------
// Modified 2026-12-16 for ffmt CI. Specialize the complex orbital contribution to all three gradients.
// Use deterministic double inputs, component arrays and an optional diagnostic.
// See ../LICENSES for the full terms and notices.
// https://github.com/dftfeDevelopers/dftfe/blob/9139180765790eb5155a58fcced0211f3e38c065/src/dft/densityCalculatorDeviceKernels.cc
// Adapted from DFT-FE, src/dft/densityCalculatorDeviceKernels.cc,
// computeRhoGradRhoFromInterpolatedValues, complex-double overload.
// Copyright (c) 2017-2025 The Regents of the University of Michigan and
// DFT-FE authors. Original kernel author: Sambit Das.
// SPDX-License-Identifier: LGPL-2.1-or-later
// Modified 2026-12-14: extract the per-orbital/quadrature-point computation,
// enable all three gradients, use component-array storage, add diagnostics.
// Full terms: ../LICENSES/DFT-FE-LICENSE.txt; changes: DFT-FE-NOTICE.txt.
inline constexpr const char *kernel_name = "dftfe_density";
inline constexpr int diagnostic_index = 0;
inline constexpr int input_count = 8;
inline constexpr int output_count = 4;

APP_HD inline void initialize(State &s, int i) {
  for (double &x : s.v) x = 0.0;
  s.v[0] = 0.25 + static_cast<double>(i % 97) / 128.0;  // Re(psi)
  s.v[1] = -0.2 + static_cast<double>(i % 29) / 80.0;  // Im(psi)
  s.v[2] = static_cast<double>(i % 31 - 15) / 64.0;    // Re(dpsi/dx)
  s.v[3] = static_cast<double>(i % 19 - 9) / 128.0;    // Im(dpsi/dx)
  s.v[4] = static_cast<double>(i % 37 - 18) / 96.0;    // Re(dpsi/dy)
  s.v[5] = static_cast<double>(i % 23 - 11) / 128.0;   // Im(dpsi/dy)
  s.v[6] = static_cast<double>(i % 41 - 20) / 128.0;   // Re(dpsi/dz)
  s.v[7] = static_cast<double>(i % 17 - 8) / 64.0;     // Im(dpsi/dz)
}

APP_HD inline void compute(State &s, int) {
  const double psi_real = s.v[0], psi_imag = s.v[1];
  const double grad_x_real = s.v[2], grad_x_imag = s.v[3];
  const double grad_y_real = s.v[4], grad_y_imag = s.v[5];
  const double grad_z_real = s.v[6], grad_z_imag = s.v[7];

  // Complete per-orbital density and gradient contribution. The upstream
  // occupation-weighted BLAS reduction is a separate kernel and is excluded.
  s.v[0] = psi_real * psi_real + psi_imag * psi_imag;
  s.v[1] = 2.0 * (psi_real * grad_x_real + psi_imag * grad_x_imag);
  s.v[2] = 2.0 * (psi_real * grad_y_real + psi_imag * grad_y_imag);
  s.v[3] = 2.0 * (psi_real * grad_z_real + psi_imag * grad_z_imag);
}

APP_HD inline void emit_multi(const State &s, int i) {
  APP_PRINT("APP id=%d rho=%.6e gx=%.6e gy=%.6e\n",
            "APP id={} rho={:.6e} gx={:.6e} gy={:.6e}\n", i, s.v[0], s.v[1],
            s.v[2]);
}

inline int expected_multi(char *dst, std::size_t cap, const State &s, int i) {
  return std::snprintf(dst, cap, "APP id=%d rho=%.6e gx=%.6e gy=%.6e\n", i,
                       s.v[0], s.v[1], s.v[2]);
}

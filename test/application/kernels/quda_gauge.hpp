#pragma once

// SPDX-License-Identifier: MIT
// Modified 2026-12-16 for ffmt CI. Use the degree-eight nonconjugated update with scalar complex pairs.
// Use deterministic double inputs, component arrays and an optional diagnostic.
// See ../LICENSES for the full terms and notices.
// https://github.com/lattice/quda/blob/8a9f5ead73763dcb37e95d2d44422c79d84efd8b/include/kernels/gauge_update.cuh
// https://github.com/lattice/quda/blob/8a9f5ead73763dcb37e95d2d44422c79d84efd8b/lib/gauge_update_quda.cu
// https://github.com/lattice/quda/blob/8a9f5ead73763dcb37e95d2d44422c79d84efd8b/include/quda_matrix.h
// Adapted from QUDA, include/kernels/gauge_update.cuh::UpdateGauge.
// The upstream launch fixes the polynomial degree to eight.
// Copyright (c) 2009-2022, QUDA Developers.
// License: MIT; full upstream terms/notices in ../LICENSES/QUDA-LICENSE.txt.
inline constexpr const char *kernel_name = "quda_gauge";
inline constexpr int diagnostic_index = 0;
inline constexpr int input_count = 37;
inline constexpr int output_count = 18;

// Real/imaginary pairs of the nine entries, in upstream row-major order.
struct QudaMatrix {
  double v[18];
};

// Scalar operation order follows QUDA's complex Matrix multiplication.
APP_HD inline QudaMatrix quda_multiply(const QudaMatrix &a,
                                      const QudaMatrix &b) {
  QudaMatrix result{};
APP_UNROLL
  for (int i = 0; i < 3; ++i) {
APP_UNROLL
    for (int k = 0; k < 3; ++k) {
      const int c = 2 * (3 * i + k);
      const int a0 = 2 * (3 * i);
      const int b0 = 2 * k;
      result.v[c] = a.v[a0] * b.v[b0];
      result.v[c] = result.v[c] - a.v[a0 + 1] * b.v[b0 + 1];
      result.v[c + 1] = a.v[a0] * b.v[b0 + 1];
      result.v[c + 1] = result.v[c + 1] + a.v[a0 + 1] * b.v[b0];
APP_UNROLL
      for (int j = 1; j < 3; ++j) {
        const int aj = 2 * (3 * i + j);
        const int bj = 2 * (3 * j + k);
        result.v[c] = result.v[c] + a.v[aj] * b.v[bj];
        result.v[c] = result.v[c] - a.v[aj + 1] * b.v[bj + 1];
        result.v[c + 1] = result.v[c + 1] + a.v[aj] * b.v[bj + 1];
        result.v[c + 1] = result.v[c + 1] + a.v[aj + 1] * b.v[bj];
      }
    }
  }
  return result;
}

APP_HD inline QudaMatrix quda_identity() {
  QudaMatrix result{};
  result.v[0] = result.v[8] = result.v[16] = 1.0;
  return result;
}

APP_HD inline void initialize(State &s, int i) {
  for (double &x : s.v) x = 0.0;

  // Construct a dense SU(3) link from three real plane rotations and phases.
  // This preparation is outside the measured interval.
  QudaMatrix link = quda_identity();
  const int planes[3][2] = {{0, 1}, {1, 2}, {0, 2}};
  for (int p = 0; p < 3; ++p) {
    const double angle = 0.13 * (p + 1) + 0.001 * ((i + 7 * p) % 47);
    const double c = std::cos(angle), sn = std::sin(angle);
    const int a = planes[p][0], b = planes[p][1];
    QudaMatrix rotation = quda_identity();
    rotation.v[2 * (3 * a + a)] = c;
    rotation.v[2 * (3 * b + b)] = c;
    rotation.v[2 * (3 * a + b)] = sn;
    rotation.v[2 * (3 * b + a)] = -sn;
    link = quda_multiply(link, rotation);
  }
  const double phi = 0.11 + 0.002 * (i % 31);
  const double psi = -0.07 + 0.001 * (i % 23);
  const double phases[3] = {phi, psi, -phi - psi};
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      const int k = 2 * (3 * row + col);
      s.v[k] = link.v[k] * std::cos(phases[col]);
      s.v[k + 1] = link.v[k] * std::sin(phases[col]);
    }
  }

  // Anti-Hermitian momentum with a nonzero trace, removed by the kernel.
  // The upper and lower off-diagonals are z and -conj(z).
  QudaMatrix momentum{};
  momentum.v[1] = 0.12 + 0.003 * (i % 11);
  momentum.v[9] = -0.08 - 0.002 * (i % 13);
  momentum.v[17] = 0.02 + 0.001 * (i % 17);
  momentum.v[2] = 0.06 + 0.001 * (i % 19);
  momentum.v[3] = -0.04;
  momentum.v[6] = -momentum.v[2];
  momentum.v[7] = momentum.v[3];
  momentum.v[4] = -0.02;
  momentum.v[5] = 0.07 + 0.001 * (i % 7);
  momentum.v[12] = -momentum.v[4];
  momentum.v[13] = momentum.v[5];
  momentum.v[10] = 0.05;
  momentum.v[11] = 0.03 + 0.001 * (i % 13);
  momentum.v[14] = -momentum.v[10];
  momentum.v[15] = momentum.v[11];
  for (int k = 0; k < 18; ++k) s.v[18 + k] = momentum.v[k];
  s.v[36] = 0.75;  // uniform time step, repeated per item by the interface
}

APP_HD inline void compute(State &s, int) {
  QudaMatrix link{}, momentum{};
APP_UNROLL
  for (int k = 0; k < 18; ++k) {
    link.v[k] = s.v[k];
    momentum.v[k] = s.v[18 + k];
  }
  const double dt = s.v[36];
  const double trace_re = momentum.v[0] + momentum.v[8] + momentum.v[16];
  const double trace_im = momentum.v[1] + momentum.v[9] + momentum.v[17];
  for (int c = 0; c < 3; ++c) {
    momentum.v[2 * (3 * c + c)] -= trace_re / 3.0;
    momentum.v[2 * (3 * c + c) + 1] -= trace_im / 3.0;
  }

  // Upstream specialization: exact=false, conj_mom=false, N=8.
  // result = (dt/r) * momentum * result + link, for r = 8,...,1.
  QudaMatrix result = link;
  for (int r = 8; r > 0; --r) {
    QudaMatrix scaled{};
    const double factor = dt / r;
APP_UNROLL
    for (int k = 0; k < 18; ++k) scaled.v[k] = factor * momentum.v[k];
    result = quda_multiply(scaled, result);
APP_UNROLL
    for (int k = 0; k < 18; ++k) result.v[k] = result.v[k] + link.v[k];
  }
APP_UNROLL
  for (int k = 0; k < 18; ++k) s.v[k] = result.v[k];
}

APP_HD inline void emit_multi(const State &s, int i) {
  APP_PRINT("APP id=%d u00r=%.6e u00i=%.6e u11r=%.6e\n",
            "APP id={} u00r={:.6e} u00i={:.6e} u11r={:.6e}\n", i,
            s.v[0], s.v[1], s.v[8]);
}

inline int expected_multi(char *dst, std::size_t cap, const State &s, int i) {
  return std::snprintf(dst, cap,
                       "APP id=%d u00r=%.6e u00i=%.6e u11r=%.6e\n", i,
                       s.v[0], s.v[1], s.v[8]);
}

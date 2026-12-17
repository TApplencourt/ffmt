#pragma once
// clang-format off
/* ----------------------------------------------------------------------
   LAMMPS - Large-scale Atomic/Molecular Massively Parallel Simulator
   https://www.lammps.org/, Sandia National Laboratories
   LAMMPS development team: developers@lammps.org

   Copyright (2003) Sandia Corporation.  Under the terms of Contract
   DE-AC04-94AL85000 with Sandia Corporation, the U.S. Government retains
   certain rights in this software.  This software is distributed under
   the GNU General Public License.

   See the README file in the top-level LAMMPS directory.
------------------------------------------------------------------------- */


// Modified 2026-12-16 for ffmt CI. Evaluate one neighbor through twojmax=3 using small precomputed tables.
// Use deterministic double inputs, component arrays and an optional diagnostic.
// See ../LICENSES for the full terms and notices.
// https://github.com/lammps/lammps/blob/e6dfbdf57ff6e320d50da6c8da4c0c97a7a9a5db/src/ML-SNAP/sna.cpp
// https://github.com/lammps/lammps/blob/e6dfbdf57ff6e320d50da6c8da4c0c97a7a9a5db/src/ML-SNAP/pair_snap.cpp
// Adapted from LAMMPS, src/ML-SNAP/sna.cpp::SNA::compute_uarray.
// Copyright (2003) Sandia Corporation. Under the terms of Contract
// DE-AC04-94AL85000 with Sandia Corporation, the U.S. Government retains
// certain rights in this software. Contributing authors: Aidan Thompson,
// Christian Trott, SNL.
// SPDX-License-Identifier: GPL-2.0-only
// Full terms and adaptation notice: ../LICENSES/LAMMPS-LICENSE.txt and
// ../LICENSES/LAMMPS-NOTICE.txt.
// Complete one-neighbor expansion through twojmax=3, before neighbor summation.
inline constexpr const char *kernel_name = "lammps_snap";
inline constexpr int diagnostic_index = 14;
inline constexpr int input_count = 5;
inline constexpr int output_count = 60;

APP_HD inline void initialize(State &s, int i) {
  for (double &x : s.v) x = 0.0;
  const double x = 0.35 + 0.01 * static_cast<double>(i % 31);
  const double y = -0.20 + 0.0125 * static_cast<double>(i % 37);
  const double z = 0.15 - 0.0075 * static_cast<double>(i % 41);
  const double r = std::sqrt(x * x + y * y + z * z);
  // Match compute_ui's radial-to-quaternion input transformation. The cutoff
  // and displacements are constructed inputs, not an application data set.
  constexpr double pi = 3.141592653589793238462643383279502884;
  constexpr double rfac0 = 0.99363;  // PairSNAP::read_files default
  constexpr double rcut = 2.5;
  const double theta0 = r * rfac0 * pi / rcut;  // rmin0 = 0
  s.v[0] = x;
  s.v[1] = y;
  s.v[2] = z;
  s.v[3] = r / std::tan(theta0);
  s.v[4] = r;
}

APP_HD inline void compute(State &s, int) {
  // Load every input before overwriting the State with the complete output.
  const double x = s.v[0], y = s.v[1], z = s.v[2];
  const double z0 = s.v[3], r = s.v[4];
  const double r0inv = 1.0 / std::sqrt(r * r + z0 * z0);
  const double a_r = r0inv * z0;
  const double a_i = -r0inv * z;
  const double b_r = r0inv * y;
  const double b_i = -r0inv * x;

  constexpr int twojmax = 3;
  constexpr int idxu_block[4] = {0, 1, 5, 14};
  // These are the binary64 values initialized by upstream init_rootpqarray:
  // sqrt(double(p)/q), p,q in 1..3. Rows/columns zero are unused.
  constexpr double rootpqarray[4][4] = {
      {0.0, 0.0, 0.0, 0.0},
      {0.0, 1.0, 0.7071067811865476, 0.5773502691896257},
      {0.0, 1.4142135623730951, 1.0, 0.8164965809277260},
      {0.0, 1.7320508075688772, 1.2247448713915890, 1.0}};
  double *ulist_r = s.v;
  double *ulist_i = s.v + 30;
  ulist_r[0] = 1.0;
  ulist_i[0] = 0.0;

  for (int j = 1; j <= twojmax; j++) {
    int jju = idxu_block[j];
    int jjup = idxu_block[j - 1];

    // Fill the left side of this matrix layer from the previous layer.
    for (int mb = 0; 2 * mb <= j; mb++) {
      ulist_r[jju] = 0.0;
      ulist_i[jju] = 0.0;
      for (int ma = 0; ma < j; ma++) {
        double rootpq = rootpqarray[j - ma][j - mb];
        ulist_r[jju] +=
            rootpq * (a_r * ulist_r[jjup] + a_i * ulist_i[jjup]);
        ulist_i[jju] +=
            rootpq * (a_r * ulist_i[jjup] - a_i * ulist_r[jjup]);
        rootpq = rootpqarray[ma + 1][j - mb];
        ulist_r[jju + 1] =
            -rootpq * (b_r * ulist_r[jjup] + b_i * ulist_i[jjup]);
        ulist_i[jju + 1] =
            -rootpq * (b_r * ulist_i[jjup] - b_i * ulist_r[jjup]);
        jju++;
        jjup++;
      }
      jju++;
    }

    // Copy the left side to the right side using upstream inversion symmetry.
    jju = idxu_block[j];
    jjup = jju + (j + 1) * (j + 1) - 1;
    int mbpar = 1;
    for (int mb = 0; 2 * mb <= j; mb++) {
      int mapar = mbpar;
      for (int ma = 0; ma <= j; ma++) {
        if (mapar == 1) {
          ulist_r[jjup] = ulist_r[jju];
          ulist_i[jjup] = -ulist_i[jju];
        } else {
          ulist_r[jjup] = -ulist_r[jju];
          ulist_i[jjup] = ulist_i[jju];
        }
        mapar = -mapar;
        jju++;
        jjup--;
      }
      mbpar = -mbpar;
    }
  }
}

APP_HD inline void emit_multi(const State &s, int i) {
  APP_PRINT("APP id=%d u300r=%.6e u300i=%.6e u311r=%.6e\n",
            "APP id={} u300r={:.6e} u300i={:.6e} u311r={:.6e}\n", i,
            s.v[14], s.v[44], s.v[19]);
}

inline int expected_multi(char *dst, std::size_t cap, const State &s, int i) {
  return std::snprintf(dst, cap,
                       "APP id=%d u300r=%.6e u300i=%.6e u311r=%.6e\n", i,
                       s.v[14], s.v[44], s.v[19]);
}

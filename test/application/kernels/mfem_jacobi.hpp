#pragma once
// Copyright (c) 2010-2026, Lawrence Livermore National Security, LLC. Produced
// at the Lawrence Livermore National Laboratory. All Rights reserved. See files
// LICENSE and NOTICE for details. LLNL-CODE-806117.
//
// This file is part of the MFEM library. For more information and source code
// availability visit https://mfem.org.
//
// MFEM is free software; you can redistribute it and/or modify it under the
// terms of the BSD-3 license. We welcome feedback and contributions, see file
// CONTRIBUTING.md for details.
// SPDX-License-Identifier: BSD-3-Clause
// Modified 2026-12-16 for ffmt CI. Keep the nonzero diagonal loop with optional absolute value.
// Use deterministic double inputs, component arrays and an optional diagnostic.
// See ../LICENSES for the full terms and notices.
// https://github.com/mfem/mfem/blob/4ff7e0571454563788eb8caa7755b614da2499bc/linalg/solvers.cpp
// Adapted from MFEM, linalg/solvers.cpp::OperatorJacobiSmoother::Setup.
// Copyright (c) 2010-2026, Lawrence Livermore National Security, LLC.
// Produced at the Lawrence Livermore National Laboratory. All Rights reserved.
// LLNL-CODE-806117. This code is part of the MFEM library: https://mfem.org.
// License: BSD-3-Clause; full terms in ../LICENSES/MFEM-LICENSE.txt.
// Additional notice: ../LICENSES/MFEM-NOTICE.txt.
inline constexpr const char *kernel_name = "mfem_jacobi";
inline constexpr int diagnostic_index = 0;
inline constexpr int input_count = 4;
inline constexpr int output_count = 1;

APP_HD inline void initialize(State &s, int i) {
  for (double &x : s.v) x = 0.0;
  const double magnitude = 1.0 + static_cast<double>(i % 127) / 16.0;
  s.v[1] = (i % 2 == 0) ? magnitude : -magnitude;  // D[i], always nonzero
  s.v[2] = 2.0 / 3.0;                            // damping
  s.v[3] = 1.0;                                  // use_abs_diag, uniform
}

APP_HD inline void compute(State &s, int) {
  const double diagonal = s.v[1];
  const double delta = s.v[2];
  const bool use_abs_diag = s.v[3] != 0.0;
  if (!use_abs_diag) {
    s.v[0] = delta / diagonal;
  } else {
    s.v[0] = delta / std::abs(diagonal);
  }
}

APP_HD inline void emit_multi(const State &s, int i) {
  APP_PRINT("APP id=%d diag=%.6e inv=%.6e\n",
            "APP id={} diag={:.6e} inv={:.6e}\n", i, s.v[1], s.v[0]);
}

inline int expected_multi(char *dst, std::size_t cap, const State &s, int i) {
  return std::snprintf(dst, cap, "APP id=%d diag=%.6e inv=%.6e\n", i, s.v[1],
                       s.v[0]);
}

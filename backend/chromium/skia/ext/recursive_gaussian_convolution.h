// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SKIA_EXT_RECURSIVE_GAUSSIAN_CONVOLUTION_H_
#define SKIA_EXT_RECURSIVE_GAUSSIAN_CONVOLUTION_H_

#include "skia/ext/convolver.h"
#include "third_party/skia/include/core/SkSize.h"
#include "third_party/skia/include/core/SkTypes.h"

namespace skia {

// RecursiveFilter, paired with SingleChannelRecursiveGaussianX and
// SingleChannelRecursiveGaussianY routines below implement recursive filters as
// described in 'Recursive implementation of the Gaussian filter' (Young, Vliet)
// (1995). Single-letter variable names mirror exactly the usage in the paper to
// ease reading and analysis.
class RecursiveFilter {
 public:
  enum Order {
    FUNCTION,
    FIRST_DERIVATIVE,
    SECOND_DERIVATIVE
  };

  static float qFromSigma(float sigma);
  static void computeCoefficients(float q, float b[4]);
  SK_API RecursiveFilter(float sigma, Order order);

  Order order() const { return order_; }
  const float* b() const { return b_; }

 private:
  Order order_;
  float q_;
  float b_[4];
};
}  // namespace skia

#endif  // SKIA_EXT_RECURSIVE_GAUSSIAN_CONVOLUTION_H_

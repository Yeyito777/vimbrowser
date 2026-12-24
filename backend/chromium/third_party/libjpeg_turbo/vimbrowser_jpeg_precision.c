/* Copyright 2026 The Chromium Authors
 * Use of this source code is governed by a BSD-style license that can be
 * found in the LICENSE file.
 *
 * libjpeg-turbo compiles most of itself again for 12-bit and 16-bit samples,
 * read with jpeg12_read_scanlines() and jpeg16_read_scanlines(). Nothing here
 * calls those: every caller uses the 8-bit functions, which refuse such files
 * with JERR_BAD_PRECISION. Only the 8-bit code is built, and these stand in for
 * the module constructors that jdmaster.c, jdtrans.c and jcinit.c pick for more
 * than 8 bits, so the same error comes from jpeg_start_decompress() instead.
 */

#define JPEG_INTERNALS
#include "jinclude.h"
#include "jpeglib.h"
#include "jerror.h"

#define REJECT(type, name) \
  GLOBAL(void) name(type cinfo) { \
    ERREXIT1(cinfo, JERR_BAD_PRECISION, cinfo->data_precision); \
  }

#define REJECT_BUFFERED(type, name) \
  GLOBAL(void) name(type cinfo, boolean need_full_buffer) { \
    (void)need_full_buffer; \
    ERREXIT1(cinfo, JERR_BAD_PRECISION, cinfo->data_precision); \
  }

REJECT(j_decompress_ptr, j12init_1pass_quantizer)
REJECT(j_decompress_ptr, j12init_2pass_quantizer)
REJECT(j_decompress_ptr, j12init_color_deconverter)
REJECT(j_decompress_ptr, j12init_inverse_dct)
REJECT(j_decompress_ptr, j12init_lossless_decompressor)
REJECT(j_decompress_ptr, j12init_merged_upsampler)
REJECT(j_decompress_ptr, j12init_upsampler)
REJECT_BUFFERED(j_decompress_ptr, j12init_d_coef_controller)
REJECT_BUFFERED(j_decompress_ptr, j12init_d_diff_controller)
REJECT_BUFFERED(j_decompress_ptr, j12init_d_main_controller)
REJECT_BUFFERED(j_decompress_ptr, j12init_d_post_controller)

REJECT(j_decompress_ptr, j16init_color_deconverter)
REJECT(j_decompress_ptr, j16init_lossless_decompressor)
REJECT(j_decompress_ptr, j16init_upsampler)
REJECT_BUFFERED(j_decompress_ptr, j16init_d_diff_controller)
REJECT_BUFFERED(j_decompress_ptr, j16init_d_main_controller)
REJECT_BUFFERED(j_decompress_ptr, j16init_d_post_controller)

REJECT(j_compress_ptr, j12init_color_converter)
REJECT(j_compress_ptr, j12init_downsampler)
REJECT(j_compress_ptr, j12init_forward_dct)
REJECT(j_compress_ptr, j12init_lossless_compressor)
REJECT_BUFFERED(j_compress_ptr, j12init_c_coef_controller)
REJECT_BUFFERED(j_compress_ptr, j12init_c_diff_controller)
REJECT_BUFFERED(j_compress_ptr, j12init_c_main_controller)
REJECT_BUFFERED(j_compress_ptr, j12init_c_prep_controller)

REJECT(j_compress_ptr, j16init_color_converter)
REJECT(j_compress_ptr, j16init_downsampler)
REJECT(j_compress_ptr, j16init_lossless_compressor)
REJECT_BUFFERED(j_compress_ptr, j16init_c_diff_controller)
REJECT_BUFFERED(j_compress_ptr, j16init_c_main_controller)
REJECT_BUFFERED(j_compress_ptr, j16init_c_prep_controller)

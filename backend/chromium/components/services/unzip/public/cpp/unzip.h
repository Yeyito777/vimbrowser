// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SERVICES_UNZIP_PUBLIC_CPP_UNZIP_H_
#define COMPONENTS_SERVICES_UNZIP_PUBLIC_CPP_UNZIP_H_

#include "base/functional/callback_forward.h"
#include "components/services/unzip/public/mojom/unzipper.mojom-forward.h"
#include "mojo/public/cpp/bindings/pending_remote.h"

namespace base {
class FilePath;
}

namespace unzip {

// A type storing how to create Unzipper remotes, for dependency injection.
// This will typically be unzip::LaunchUnzipper, except in tests / iOS.
using UnzipperFactory =
    base::RepeatingCallback<mojo::PendingRemote<mojom::Unzipper>()>;

// Unzips the files and directories in `zip_file` into `output_dir`. Returns a
// closure that cancels the unzip operation when called. Unzip must be called on
// a sequenced task runner. The cancellation closure may be called on any
// sequence (or none at all). Unzip does not block. `result_callback` will run
// on the same sequence Unzip is called on.
using UnzipCallback = base::OnceCallback<void(bool result)>;
base::OnceClosure Unzip(mojo::PendingRemote<mojom::Unzipper> unzipper,
                        const base::FilePath& zip_file,
                        const base::FilePath& output_dir,
                        UnzipCallback result_callback);

// Must be called on a sequenced task runner. `result_callback` will run on the
// same sequence.
// Decodes an xz file at `in_file` and writes the results to `out_file`.
// Must be called on a sequenced task runner. `callback` will run on the
// same sequence, with `true` if and only if decoding is successful. `out_file`
// must not already exist. The `out_file` dirname must already exist. Returns a
// cancellation closure. The cancellation closure may be invoked on any sequence
// and will cancel the decoding operation, triggering `callback`.
base::OnceClosure DecodeXz(mojo::PendingRemote<mojom::Unzipper> unzipper,
                           const base::FilePath& in_file,
                           const base::FilePath& out_file,
                           base::OnceCallback<void(bool)> callback);

}  // namespace unzip

#endif  // COMPONENTS_SERVICES_UNZIP_PUBLIC_CPP_UNZIP_H_

# Copyright 2026 The Lynxtron Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import sys
from pathlib import Path


if __name__ == "__main__":
    source, output = map(Path, sys.argv[1:])
    script = source.read_bytes()
    delimiter = b"EXPORT_JS"
    if b")" + delimiter + b'"' in script:
        raise ValueError(f"{source} contains the C++ raw string delimiter")

    header = (
        b"// Generated from export.js. Do not edit.\n"
        b"#pragma once\n\n"
        b"namespace lynxtron {\n\n"
        b'constexpr char kExportScript[] = R"'
        + delimiter + b"(" + script + b")" + delimiter + b'";\n\n'
        b"}  // namespace lynxtron\n"
    )
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(header)

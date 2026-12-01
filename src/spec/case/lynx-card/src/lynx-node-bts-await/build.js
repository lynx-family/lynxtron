// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

const { execFileSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const { SRC_DIR, getOutDir } = require('../../../../../script/lib/utils');

module.exports = (buildDir = path.join(__dirname, 'build')) => {
  const outDir = path.join(SRC_DIR, 'out', getOutDir());
  const headers = path.join(
    outDir,
    'include/third_party/weak-node-api/headers'
  );
  const output = path.join(buildDir, 'preload.node');
  fs.mkdirSync(buildDir, { recursive: true });
  if (process.platform === 'win32') {
    const env = { ...process.env };
    const toolchainEnv = fs.readFileSync(
      path.join(outDir, `environment.${process.arch}`), 'utf8'
    );
    for (const entry of toolchainEnv.split('\0')) {
      const separator = entry.indexOf('=');
      const key = entry.slice(0, separator);
      if (['INCLUDE', 'LIB', 'LIBPATH', 'PATH'].includes(key)) {
        env[key] = entry.slice(separator + 1);
      }
    }
    execFileSync(
      path.join(SRC_DIR, 'third_party/llvm-build/Release+Asserts/bin/clang-cl.exe'),
      [
        '/nologo', '/std:c++17', '/MD', '/LD', '/DBUILDING_NODE_EXTENSION',
        `/I${headers}`,
        path.join(__dirname, 'preload.cc'),
        `/Fo${path.join(buildDir, 'preload.obj')}`,
        '/link',
        `/OUT:${output}`,
        `/IMPLIB:${path.join(buildDir, 'preload.lib')}`,
        path.join(outDir, 'lynxtron.dll.lib'),
      ],
      { env, cwd: buildDir, stdio: 'inherit' }
    );
    return output;
  }
  execFileSync(
    'c++',
    [
      '-std=c++17',
      '-shared',
      '-fPIC',
      '-pthread',
      ...(process.platform === 'darwin'
        ? ['-undefined', 'dynamic_lookup']
        : []),
      `-I${headers}`,
      path.join(__dirname, 'preload.cc'),
      '-o',
      output,
    ],
    { stdio: 'inherit' }
  );
  return output;
};

#!/usr/bin/env python3
# Copyright 2026 The Lynxtron Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Package GN runtime_deps into a distribution ZIP archive."""

import argparse
import os
import pathlib
import stat
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '../../build'))
import action_helpers

# Debugger support and symbols are distributed separately from the runtime.
EXTENSIONS_TO_SKIP = ('.pdb', '.debug', '.dsym')
FILE_NAMES_TO_SKIP = {'dbgcore.dll', 'dbghelp.dll', 'msdia140.dll'}
# ANGLE test data, generated metadata, and the standalone V8 snapshot blob are
# not runtime resources. The app embeds the Node snapshot (which includes the
# base V8 snapshot), so snapshot_blob.bin is kept only for build tools.
PATHS_TO_SKIP = {
    'angledata',
    'debug',
    'gen/angle/angle_commit.h',
    'snapshot_blob.bin',
}
ANGLE_TEST_PREFIXES = ('libvkicd_mock_', 'vkicd_mock_')
MACOS_ZIP_EXCLUDES = (
    '*.pdb',
    '*.debug',
    '*.dSYM',
    '*.dSYM/*',
    '*.dsym',
    '*.dsym/*',
    'angledata',
    'angledata/*',
    'debug',
    'debug/*',
    'gen/angle/angle_commit.h',
    'libVkICD_mock_*',
    '*/libVkICD_mock_*',
    'VkICD_mock_*',
    '*/VkICD_mock_*',
)


def skip_path(path):
  """Return whether a runtime dependency path should be excluded."""
  relative = os.path.normpath(path).replace('\\', '/').lower()
  name = relative.rsplit('/', 1)[-1]
  return (
      name.endswith(EXTENSIONS_TO_SKIP) or
      name in FILE_NAMES_TO_SKIP or
      name.startswith(ANGLE_TEST_PREFIXES) or
      any(relative == prefix or relative.startswith(prefix + '/')
          for prefix in PATHS_TO_SKIP)
  )


def runtime_paths(manifest):
  """Yield normalized, existing runtime paths listed in a GN manifest."""
  with open(manifest, encoding='utf-8') as deps:
    for line in deps:
      path = line.strip()
      if path and not skip_path(path):
        normalized = os.path.normpath(path)
        if not os.path.exists(normalized):
          raise FileNotFoundError(
              f'Missing runtime dependency: {normalized}')
        yield normalized


def collect_files(paths):
  """Expand runtime paths into a set of files to include in the archive."""
  entries = set()
  for path in paths:
    if not os.path.isdir(path):
      entries.add(path)
      continue
    for root, subdirs, files in os.walk(path):
      subdirs[:] = [name for name in subdirs
                    if not skip_path(os.path.join(root, name))]
      entries.update(os.path.join(root, name) for name in files
                     if not skip_path(os.path.join(root, name)))
  return entries


def write_archive(output, entries, include_directories=False):
  """Write entries to a ZIP file, optionally including parent directories."""
  with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED,
                       allowZip64=True, strict_timestamps=False) as archive:
    if include_directories:
      # Preserve the directory entries emitted by the old Windows packer.
      directories = {
          parent for entry in entries for parent in pathlib.Path(entry).parents
          if parent != pathlib.Path('.')
      }
      for directory in sorted(directories):
        archive.write(directory)
    for entry in sorted(entries):
      if sys.platform == 'win32' and entry.lower().endswith('.dll'):
        os.chmod(entry, stat.S_IWRITE)
      archive.write(entry)


def write_macos_archive(archive_path, paths):
  """Create a macOS ZIP archive atomically while preserving symlinks."""
  archive_dir = os.path.dirname(archive_path) or '.'
  os.makedirs(archive_dir, exist_ok=True)
  fd, temp_path = tempfile.mkstemp(
      prefix='.tempfile.',
      suffix='.' + os.path.basename(archive_path),
      dir=archive_dir,
  )
  os.close(fd)
  # Info-ZIP fails if the destination file already exists as an empty file.
  os.unlink(temp_path)
  try:
    cmd = (
        ['zip', '-r', '-y', temp_path] +
        sorted(paths) +
        ['-x'] +
        list(MACOS_ZIP_EXCLUDES)
    )
    subprocess.run(cmd, check=True)
    os.replace(temp_path, archive_path)
  finally:
    if os.path.exists(temp_path):
      os.unlink(temp_path)


def main():
  """Parse arguments and build the runtime distribution ZIP archive."""
  parser = argparse.ArgumentParser()
  parser.add_argument('archive')
  parser.add_argument('runtime_deps')
  parser.add_argument('depfile', nargs='?')
  args = parser.parse_args()

  paths = set(runtime_paths(args.runtime_deps))
  if sys.platform == 'darwin':
    write_macos_archive(args.archive, paths)
    return

  entries = collect_files(paths)
  if args.depfile:
    with action_helpers.atomic_output(args.archive) as output:
      write_archive(output, entries, include_directories=True)
    action_helpers.write_depfile(args.depfile, args.archive, sorted(entries))
  else:
    with action_helpers.atomic_output(args.archive) as output:
      write_archive(output, entries)


if __name__ == '__main__':
  main()

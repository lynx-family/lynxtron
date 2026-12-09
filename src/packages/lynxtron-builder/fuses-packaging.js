'use strict';

const fs = require('node:fs/promises');
const path = require('node:path');
const { randomUUID } = require('node:crypto');
const { pathToFileURL } = require('node:url');
const { resolveFuseConfig } = require('./runtime-config.js');

const FUSE_KEYS = {
  runAsNode: 'runAsNode',
  enableNodeOptionsEnvironmentVariable: 'nodeOptions',
  enableNodeCliInspectArguments: 'nodeCliInspect',
  enableEmbeddedAsarIntegrityValidation: 'embeddedAsarIntegrityValidation',
  onlyLoadAppFromAsar: 'onlyLoadAppFromAsar',
};

function packagedAppPath(context) {
  const { appOutDir, electronPlatformName, packager } = context;
  return ['darwin', 'mas'].includes(electronPlatformName)
    ? path.join(appOutDir, `${packager.appInfo.productFilename}.app`)
    : appOutDir;
}

// appPath is the finished .app on macOS and the unpacked directory elsewhere.
async function getTarget(packager, appPath) {
  let binary;
  switch (packager.platform.nodeName) {
    case 'darwin':
      binary = path.join(
        appPath,
        'Contents',
        'Frameworks',
        'Lynxtron Framework.framework',
        'Lynxtron Framework'
      );
      break;
    case 'win32':
      binary = path.join(appPath, 'lynxtron.dll');
      break;
    case 'linux':
      binary = path.join(appPath, packager.executableName);
      break;
    default:
      throw new Error(
        `Unsupported Lynxtron fuse platform: ${packager.platform.nodeName}`
      );
  }
  // Framework symlinks inside the bundle are normal. Links escaping the output
  // must never let packaging patch a shared runtime or download cache.
  const root = await fs.realpath(appPath);
  const resolvedBinary = await fs.realpath(binary);
  const relative = path.relative(root, resolvedBinary);
  if (
    !relative ||
    relative === '..' ||
    relative.startsWith(`..${path.sep}`) ||
    path.isAbsolute(relative)
  ) {
    throw new Error(
      `Lynxtron fuse binary is outside the packaged app: ${binary}`
    );
  }
  return { binary: resolvedBinary };
}

function policyFor(packager) {
  const builderConfig = resolveFuseConfig(
    'release',
    packager.config.electronFuses
  );
  return Object.fromEntries(
    Object.entries(builderConfig).map(([key, value]) => [FUSE_KEYS[key], value])
  );
}

async function fuseApi(packager) {
  const modulePath = require.resolve('@lynx-js/lynxtron/fuses', {
    paths: [packager.projectDir],
  });
  return import(pathToFileURL(modulePath).href);
}

function assertPolicy(current, expected) {
  for (const [key, value] of Object.entries(expected)) {
    if (current[key] !== value) {
      throw new Error(
        `Lynxtron fuse verification failed: ${key} expected ${value}, got ${current[key]}`
      );
    }
  }
}

async function verifyPackagedFuses(packager, appPath) {
  const policy = policyFor(packager);
  const api = await fuseApi(packager);
  const target = await getTarget(packager, appPath);
  const current = await api.getCurrentFuses(target);
  assertPolicy(current, policy);
  return current;
}

async function applyPackagedFuses(context) {
  const { packager } = context;
  const policy = policyFor(packager);
  const api = await fuseApi(packager);
  const target = await getTarget(packager, packagedAppPath(context));
  // Validate before any write. Old/missing/malformed wires are fatal.
  const before = await api.getCurrentFuses(target);
  const expected = { ...before, ...policy };
  if (Object.entries(policy).some(([key, value]) => before[key] !== value)) {
    // Detach even if a staging implementation used hardlinks. Never patch the
    // source inode; copy the whole binary, retaining its executable mode.
    const temporary = `${target.binary}.${randomUUID()}.fuses`;
    try {
      await fs.copyFile(target.binary, temporary, fs.constants.COPYFILE_EXCL);
      await api.flipFuses(
        { binary: temporary },
        { version: api.FuseVersion.V1, ...policy }
      );
      const staged = await api.getCurrentFuses({ binary: temporary });
      assertPolicy(staged, { ...expected, binaryPath: temporary });
      await fs.rename(temporary, target.binary);
    } finally {
      await fs.rm(temporary, { force: true });
    }
  }
  // Read the actual output back, checking untouched fuses too, before signing.
  const current = await api.getCurrentFuses(target);
  assertPolicy(current, expected);
  return current;
}

// Only our manual universal merge asks electron-builder to re-sign a
// prepackaged app. Ordinary --prepackaged inputs are verified, never rewritten.
async function preparePrepackagedMac(packager, appPath, outDir, arch, targets) {
  await verifyPackagedFuses(packager, appPath);
  const mergedApp = process.env.LYNXTRON_BUILDER_MERGED_APP;
  if (mergedApp && path.resolve(mergedApp) === path.resolve(appPath)) {
    const config = packager.getPlatformConfig('mac');
    const signed = await packager.doSignAfterPack(
      outDir,
      path.dirname(appPath),
      config.platformName,
      arch,
      config.config,
      targets
    );
    if (!signed) {
      throw new Error(
        'The merged universal app must be re-signed (at least ad-hoc); signing was skipped'
      );
    }
    await verifyPackagedFuses(packager, appPath);
  }
}

module.exports = {
  applyPackagedFuses,
  packagedAppPath,
  preparePrepackagedMac,
  verifyPackagedFuses,
};

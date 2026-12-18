// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

import * as fs from 'node:fs';
import { Module, createRequire } from 'node:module';
import * as path from 'node:path';
import type { AsyncCompleter } from 'node:readline';
import * as url from 'node:url';

// Use the CommonJS API object so unrelated API getters remain lazy.
const lynxtron = createRequire(import.meta.url)(
  'lynxtron'
) as typeof import('lynxtron');
const { app } = lynxtron;

type DefaultAppOptions = {
  file: null | string;
  noHelp: boolean;
  version: boolean;
  interactive: boolean;
  abi: boolean;
  modules: string[];
};

const argv = process.argv.slice(1);

const option: DefaultAppOptions = {
  file: null,
  noHelp: Boolean(process.env.LYNXTRON_NO_HELP),
  version: false,
  interactive: false,
  abi: false,
  modules: [],
};

let nextArgIsRequire = false;

for (const arg of argv) {
  if (nextArgIsRequire) {
    option.modules.push(arg);
    nextArgIsRequire = false;
    continue;
  } else if (arg === '--version' || arg === '-v') {
    option.version = true;
    break;
  } else if (arg.match(/^--app=/)) {
    option.file = arg.split('=')[1];
    break;
  } else if (arg === '--interactive' || arg === '-i' || arg === '-repl') {
    option.interactive = true;
  } else if (arg === '--require' || arg === '-r') {
    nextArgIsRequire = true;
    continue;
  } else if (arg === '--abi' || arg === '-a') {
    option.abi = true;
    continue;
  } else if (arg === '--no-help') {
    option.noHelp = true;
    continue;
  } else if (arg[0] === '-') {
    continue;
  } else {
    option.file = arg;
    break;
  }
}

if (nextArgIsRequire) {
  console.error('Invalid Usage: --require [file]\n\n"file" is required');
  process.exit(1);
}

if (option.modules.length > 0) {
  (Module as any)._preloadModules(option.modules);
}

async function loadApplicationPackage(packagePath: string) {
  // Indicate that the app was launched through the default app.
  Object.defineProperty(process, 'defaultApp', {
    configurable: false,
    enumerable: true,
    value: true,
  });

  try {
    packagePath = path.resolve(packagePath);
    const packageJsonPath = path.join(packagePath, 'package.json');
    let appPath;
    if (fs.existsSync(packageJsonPath)) {
      let packageJson;
      try {
        packageJson = JSON.parse(fs.readFileSync(packageJsonPath, 'utf8'));
      } catch (e) {
        showErrorMessage(
          `Unable to parse ${packageJsonPath}\n\n${(e as Error).message}`
        );
        return;
      }

      if (packageJson.version) {
        app.setVersion(packageJson.version);
      }
      if (packageJson.productName) {
        app.name = packageJson.productName;
      } else if (packageJson.name) {
        app.name = packageJson.name;
      }
      appPath = packagePath;
    }

    let filePath: string;

    try {
      filePath = (Module as any)._resolveFilename(packagePath, null, true);
      app.setAppPath(appPath || path.dirname(filePath));
    } catch (e) {
      showErrorMessage(
        `Unable to find Lynxtron app at ${packagePath}\n\n${
          (e as Error).message
        }`
      );
      return;
    }

    await import(url.pathToFileURL(filePath).toString());
  } catch (e) {
    console.error('App threw an error during load');
    console.error((e as Error).stack || e);
    throw e;
  }
}

function showErrorMessage(message: string) {
  console.log('Error launching app', message);
  process.exit(1);
}

async function startRepl() {
  if (process.platform === 'win32') {
    console.error('Lynxtron REPL not currently supported on Windows');
    process.exit(1);
  }

  app.on('window-all-closed', () => {});

  const GREEN = '32';
  const colorize = (color: string, s: string) => `\x1b[${color}m${s}\x1b[0m`;
  const lynxtronVersion = colorize(GREEN, `v${process.versions.lynxtron}`);
  const nodeVersion = colorize(GREEN, `v${process.versions.node}`);

  console.info(`
    Welcome to the Lynxtron REPL \\[._.]/

    You can access all Lynxtron modules here as well as Node.js modules.
    Using: Node.js ${nodeVersion} and Lynxtron ${lynxtronVersion}
  `);

  const { start } = await import('node:repl');
  const repl = start({
    prompt: '> ',
  }).on('exit', () => {
    process.exit(0);
  });

  function defineBuiltin(context: any, name: string, getter: Function) {
    const setReal = (val: any) => {
      delete context[name];
      context[name] = val;
    };

    Object.defineProperty(context, name, {
      get: () => {
        const lib = getter();

        delete context[name];
        Object.defineProperty(context, name, {
          get: () => lib,
          set: setReal,
          configurable: true,
          enumerable: false,
        });

        return lib;
      },
      set: setReal,
      configurable: true,
      enumerable: false,
    });
  }

  defineBuiltin(repl.context, 'lynxtron', () => lynxtron);
  for (const api of Object.keys(lynxtron) as (keyof typeof lynxtron)[]) {
    defineBuiltin(repl.context, api, () => lynxtron[api]);
  }

  const commonWords = [
    'async',
    'await',
    'break',
    'case',
    'catch',
    'const',
    'continue',
    'debugger',
    'default',
    'delete',
    'do',
    'else',
    'export',
    'false',
    'finally',
    'for',
    'function',
    'if',
    'import',
    'in',
    'instanceof',
    'let',
    'new',
    'null',
    'return',
    'switch',
    'this',
    'throw',
    'true',
    'try',
    'typeof',
    'var',
    'void',
    'while',
    'with',
    'yield',
  ];

  const lynxtronBuiltins = [
    ...Object.keys(lynxtron),
    'original-fs',
    'lynxtron',
  ];

  // Node's default REPL completer uses the asynchronous callback form.
  const replWithCompleter = repl as { completer: AsyncCompleter };
  const defaultCompleter = replWithCompleter.completer;
  replWithCompleter.completer = (line, callback) => {
    const lastSpace = line.lastIndexOf(' ');
    const currentSymbol = line.substring(lastSpace + 1, repl.cursor);

    const filterFn = (c: string) => c.startsWith(currentSymbol);
    const ignores = commonWords.filter(filterFn);
    const hits = lynxtronBuiltins.filter(filterFn);

    if (!ignores.length && hits.length) {
      callback(null, [hits, currentSymbol]);
    } else {
      defaultCompleter.call(repl, line, callback);
    }
  };
}

if (option.file) {
  await loadApplicationPackage(option.file);
} else if (option.version) {
  console.log('v' + process.versions.lynxtron);
  process.exit(0);
} else if (option.abi) {
  console.log(process.versions.modules);
  process.exit(0);
} else if (option.interactive) {
  await startRepl();
} else {
  if (!option.noHelp) {
    const welcomeMessage = `
Lynxtron ${process.versions.lynxtron} - Build cross platform desktop apps with Lynx
Usage: lynxtron [options] [path]

A path to an Lynxtron app may be specified. It must be one of the following:
  - index.js file.
  - Folder containing a package.json file.
  - Folder containing an index.js file.

Options:
  -i, --interactive     Open a REPL to the main process.
  -r, --require         Module to preload (option can be repeated).
  -v, --version         Print the version.
  -a, --abi             Print the Node ABI version.`;

    console.log(welcomeMessage);
  }

  const currentFilePath = url.fileURLToPath(import.meta.url);
  const appPath = path.join(
    path.dirname(path.dirname(currentFilePath)),
    'default_app.asar',
    'default_app.bundle'
  );
  // The entry module must finish evaluating before the runtime emits ready.
  void import('./default_app.js')
    .then(({ loadFile }) => loadFile(appPath))
    .catch((error: unknown) => {
      console.error('Failed to launch the default app:', error);
    });
}

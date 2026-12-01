// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

import { LynxWindow } from 'lynxtron';

import { expect } from 'chai';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import * as fs from 'node:fs';
import { tmpdir } from 'node:os';
import * as path from 'node:path';
import { setTimeout } from 'node:timers/promises';

import { ifit } from './lib/spec-helpers';
import { closeAllWindows } from './lib/window-helpers';

describe('lynx BTS await with contextBridge', () => {
  afterEach(closeAllWindows);

  // FIXME(Guo Xi): Fix it
  ifit(process.platform !== 'win32')(
    'async/await works in lynx BTS and node preload',
    async function () {
      this.timeout(30000);
      const testNative = !process.env.ELECTRON_SKIP_NATIVE_MODULE_TESTS;
      if (testNative) {
        require('./case/lynx-card/src/lynx-node-bts-await/build')();
      }
      const w = new LynxWindow({
        width: 800,
        height: 600,
        title: 'Lynxtron BTS Await Test',
        lynxPreference: {
          preload: path.resolve(
            __dirname,
            './case/lynx-card/src/lynx-node-bts-await/preload.js'
          ),
        },
      });

      const messagePromise = once(w as any, '-lynx-message') as Promise<
        [string, any]
      >;

      const bundlePath = path.resolve(
        __dirname,
        './case/lynx-card/dist/lynx-node-bts-await.lynx.bundle'
      );
      if (!fs.existsSync(bundlePath)) {
        this.skip();
        return;
      }
      const started = await w.loadFile(bundlePath);

      expect(started).to.equal(true);

      await w.sendGlobalEvent('node_event', { msg: 'test-await', testNative });

      const [messageMethod, messageParams] = await Promise.race([
        messagePromise,
        setTimeout(10000).then(() => {
          throw new Error('Timed out waiting for -lynx-message');
        }),
      ]);

      expect(messageMethod).to.equal('nodejs_event');
      expect(messageParams.from).to.equal('contextBridge');
      expect(messageParams.message).to.equal(
        JSON.stringify({ msg: 'test-await', testNative })
      );
      expect(messageParams.exists).to.equal(false);
      expect(messageParams.nestedExists).to.equal(false);
      expect(messageParams.tsfn).to.equal(testNative ? true : undefined);
      expect(w.isDestroyed()).to.equal(false);
    }
  );
});

describe('native TSFN cleanup', () => {
  ifit(!process.env.ELECTRON_SKIP_NATIVE_MODULE_TESTS)(
    'finalizes pending TSFN when app quits',
    async function () {
      this.timeout(30000);
      const buildDir = fs.mkdtempSync(path.join(tmpdir(), 'lynxtron-tsfn-'));
      try {
        const addonPath = require('./case/lynx-card/src/lynx-node-bts-await/build')(
          buildDir
        );
        const child = spawn(
          process.execPath,
          [
            path.join(
              __dirname,
              'case/lynx-card/src/lynx-node-bts-await/preload.js'
            ),
            '--quit-tsfn',
            addonPath,
          ],
          { timeout: 10000 }
        );
        let stdout = '';
        let stderr = '';
        child.stdout.on('data', (data) => {
          stdout += data;
        });
        child.stderr.on('data', (data) => {
          stderr += data;
        });
        const [code, signal] = await once(child, 'close');
        expect(signal, stderr).to.equal(null);
        expect(code, stderr).to.equal(0);
        expect(stdout).to.include('TSFN finalized');
      } finally {
        fs.rmSync(buildDir, { recursive: true, force: true });
      }
    }
  );
});

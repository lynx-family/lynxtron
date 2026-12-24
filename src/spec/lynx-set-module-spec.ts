// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

import { LynxWindow } from 'lynxtron';

import { expect } from 'chai';
import { once } from 'node:events';
import * as fs from 'node:fs';
import { tmpdir } from 'node:os';
import * as path from 'node:path';
import { setTimeout } from 'node:timers/promises';
import { pathToFileURL } from 'node:url';

import { closeAllWindows } from './lib/window-helpers';

const bundlePath = path.resolve(
  __dirname,
  './case/lynx-card/dist/lynx-set-module.lynx.bundle'
);

describe('LynxWindow lynxGroup', () => {
  it('runs scripts once per BTS context', async function () {
    this.timeout(15000);
    const dir = fs.mkdtempSync(path.join(tmpdir(), 'lynx group-'));
    const first = path.join(dir, 'first.js');
    const second = path.join(dir, 'second.js');
    const open = async (paths: string[], groupId?: string) => {
      const w = new LynxWindow({
        show: false,
        lynxPreference: { lynxGroup: { groupId, preloadJSPaths: paths } },
      });
      paths.length = 0;
      const ready = once(w, '-lynx-message');
      expect(w.loadFile(bundlePath)).to.equal(true);
      const [, state] = await ready;
      return state.preloadOrder;
    };
    try {
      fs.writeFileSync(
        first,
        'Date.preloadOrder = (Date.preloadOrder || "") + "A"'
      );
      fs.writeFileSync(
        second,
        'Date.preloadOrder = (Date.preloadOrder || "") + "B"'
      );
      const paths = [
        path.relative(process.cwd(), first),
        pathToFileURL(second).href,
      ];
      const id = 'lynx-group-spec';
      expect(await open(paths, id)).to.equal('AB');
      expect(await open([second], id)).to.equal('AB');
      expect(await open([second])).to.equal('B');
      await closeAllWindows();
      expect(await open([first], id)).to.equal('A');
    } finally {
      await closeAllWindows();
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });
});

describe('LynxSetModule', () => {
  afterEach(closeAllWindows);

  it('allows keyboardstatuschanged listener registration', async function () {
    this.timeout(15000);

    expect(fs.existsSync(bundlePath)).to.equal(true);

    const window = new LynxWindow({
      width: 800,
      height: 600,
      title: 'LynxSetModule compatibility',
    });
    const message = once(window as any, '-lynx-message') as Promise<
      [string, { registered: boolean }]
    >;
    const loadError = once(window as any, '--lynx-error').then(
      ([, code, errorMessage]) => {
        throw new Error(
          `Lynx load failed (${String(code)}): ${String(errorMessage)}`
        );
      }
    );

    expect(window.loadFile(bundlePath)).to.equal(true);

    const [method, params] = await Promise.race([
      message,
      loadError,
      setTimeout(10000).then(() => {
        throw new Error('Timed out waiting for LynxSetModule demo result');
      }),
    ]);

    expect(method).to.equal('lynx-set-module-ready');
    expect(params.registered).to.equal(true);
  });
});

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

(function (lynx) {
  const emitter = lynx.getJSModule('GlobalEventEmitter');
  let prepareFrame;
  let lastRequested;
  let preparation = lynx.Promise.resolve();

  function waitForRenderUpdates() {
    return new lynx.Promise((resolve, reject) => {
      // Let GlobalProps listeners and their queued ReactLynx updates submit
      // patches first. The query then runs behind those patches on the engine.
      lynx.getNativeApp().setTimeout(() => {
        try {
          lynx.createSelectorQuery().selectRoot().fields({ id: true }, resolve).exec();
        } catch (error) {
          reject(error);
        }
      }, 0);
    });
  }

  function onGlobalPropsChanged() {
    const seq = lynx.__globalProps?.seq;
    if (typeof seq !== 'string' || !seq || seq === lastRequested) return;
    lastRequested = seq;
    const isCurrent = () => lynx.__globalProps?.seq === seq;
    preparation = preparation.then(async () => {
      if (!isCurrent()) return;
      if (!prepareFrame) await waitForRenderUpdates();
      if (!isCurrent()) return;
      const prepare = prepareFrame;
      const videoTimes = prepare ? await prepare({ seq }) : {};
      if (isCurrent() && prepareFrame === prepare) {
        lynx.getApp().NativeModules.ViewExporter.ack(
          seq, JSON.stringify(videoTimes ?? {}));
      }
    }).catch((error) => {
      lynx.getApp().sharedConsole?.error?.(`Export frame preparation failed: ${error}`);
    });
  }

  // prepareFrame may return a promise and an optional map of video times.
  // The returned function unregisters the page's callback.
  lynx.__registerExportFramePreparation = (prepare) => {
    if (typeof prepare !== 'function') {
      throw new TypeError('Export frame preparation requires a callback');
    }
    if (prepareFrame) {
      throw new Error('Only one export frame preparation callback may be registered per view');
    }
    const registration = (request) => prepare(request);
    prepareFrame = registration;
    return () => {
      if (prepareFrame === registration) prepareFrame = undefined;
    };
  };

  emitter.addListener('onGlobalPropsChanged', onGlobalPropsChanged);
})

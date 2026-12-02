const assert = require('node:assert/strict');
const { once } = require('node:events');
const { app, LynxWindow } = require('lynxtron');

app.on('window-all-closed', () => {});
app.whenReady().then(async () => {
  const win = new LynxWindow({ show: false });
  const shown = once(win, 'show');
  win.show();
  await shown;

  win.setFullScreen(true);
  win.destroy();
  assert.equal(win.isDestroyed(), true);
  // Give AppKit time to deliver any pending fullscreen notifications.
  setTimeout(() => app.exit(0), 3000);
}).catch((error) => {
  console.error(error);
  app.exit(1);
});

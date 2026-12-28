// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

import { NativeImage } from './native-image';
import { BaseWindow, WillResizeDetails } from './base-window';
import { LynxTemplateBundle } from './lynx-template-bundle';
import { LynxUpdateMeta } from './lynx-update-meta';
import { Point } from '../structures/point';
import { Rectangle } from '../structures/rectangle';

export interface LynxGroupPreference {
  /** Shared BTS context ID. Defaults to "-1" (independent). */
  groupId?: string;
  groupName?: string;
  /** Local scripts evaluated in order when the BTS context is created. */
  preloadJSPaths?: string[];
}

export interface LynxPreference {
  lynxGroup?: LynxGroupPreference;
  /**
   * Script path to load before the Lynx page runs, mirroring Electron's
   * `webPreferences.preload` option.
   */
  preload?: string;
}

export interface LynxTouchEventCoordinates {
  x?: number;
  y?: number;
  clientX?: number;
  clientY?: number;
  pageX?: number;
  pageY?: number;
}

export interface LynxWindowConstructorOptions {
  /**
   * Window's width in pixels. Default is `800`.
   */
  width?: number;
  /**
   * Window's height in pixels. Default is `600`.
   */
  height?: number;
  /**
   * Device scale factor used by windowless rendering. Supported since `0.0.4`.
   * Default is `1`, and changed to `2` since `0.0.10`.
   */
  deviceScaleFactor?: number;
  /**
   * Whether to create the Lynx view with a windowless renderer instead of a
   * native parent window. Default is `false`. Supported since `0.0.4`.
   *
   * On Linux, Lynxtron only supports headless mode. You must set
   * `windowless: true` when creating a `LynxWindow`; normal windowed mode is not
   * supported.
   *
   * On macOS and Windows, this option can be used to dynamically choose between
   * headless mode and windowed mode.
   */
  windowless?: boolean;
  /** Windowless mode. Defaults to `normal`. */
  windowless_mode?: 'normal' | 'export';
  /**
   * Whether to render this window's Lynx content on the CPU. Default is `false`.
   * Not supported when `windowless` is `true`.
   */
  softwareRendering?: boolean;
  /**
   * (**required** if y is used) Window's left offset from screen. Default is to
   * center the window.
   */
  x?: number;
  /**
   * (**required** if x is used) Window's top offset from screen. Default is to
   * center the window.
   */
  y?: number;
  /**
   * The `width` and `height` would be used as the content area's size, which means
   * the actual window's size will include the window frame's size and be slightly
   * larger. Default is `false`.
   */
  useContentSize?: boolean;
  /**
   * Show window in the center of the screen.
   */
  center?: boolean;
  /**
   * Window's minimum width. Default is `0`.
   */
  minWidth?: number;
  /**
   * Window's minimum height. Default is `0`.
   */
  minHeight?: number;
  /**
   * Window's maximum width. Default is no limit.
   */
  maxWidth?: number;
  /**
   * Window's maximum height. Default is no limit.
   */
  maxHeight?: number;
  /**
   * Whether window is resizable. Default is `true`.
   */
  resizable?: boolean;
  /**
   * Whether window is movable. This is not implemented on Linux. Default is `true`.
   */
  movable?: boolean;
  /**
   * Whether window is minimizable. This is not implemented on Linux. Default is
   * `true`.
   */
  minimizable?: boolean;
  /**
   * Whether window is maximizable. This is not implemented on Linux. Default is
   * `true`.
   */
  maximizable?: boolean;
  /**
   * Whether window is closable. This is not implemented on Linux. Default is `true`.
   */
  closable?: boolean;
  /**
   * Whether the window can be focused. Default is `true`. On Windows setting
   * `focusable: false` also implies setting `skipTaskbar: true`. On Linux setting
   * `focusable: false` makes the window stop interacting with wm, so the window will
   * always stay on top in all workspaces.
   */
  focusable?: boolean;
  /**
   * Whether the window should always stay on top of other windows. Default is
   * `false`.
   */
  alwaysOnTop?: boolean;
  /**
   * Whether the window should show in fullscreen. When explicitly set to `false` the
   * fullscreen button will be hidden or disabled on macOS. Default is `false`.
   */
  fullscreen?: boolean;
  /**
   * Whether the window can be put into fullscreen mode. On macOS, also whether the
   * maximize/zoom button should toggle full screen mode or maximize window. Default
   * is `true`.
   */
  fullscreenable?: boolean;
  /**
   * Use pre-Lion fullscreen on macOS. Default is `false`.
   */
  simpleFullscreen?: boolean;
  /**
   * Whether to show the window in taskbar. Default is `false`.
   */
  skipTaskbar?: boolean;
  hiddenInMissionControl?: boolean;
  /**
   * The window icon. On Windows it is recommended to use `ICO` icons to get best
   * visual effects, you can also leave it undefined so the executable's icon will be
   * used.
   */
  icon?: NativeImage | string;
  /**
   * Whether window should be shown when created. Default is `true`.
   */
  show?: boolean;
  /**
   * Specify `false` to create a [Frameless Window]. Default is `true`.
   */
  frame?: boolean;
  /**
   * Specify parent window. Default is `null`.
   */
  parent?: LynxWindow;
  /**
   * Whether this is a modal window. This only works when the window is a child
   * window. Default is `false`.
   */
  modal?: boolean;
  /**
   * Whether to hide cursor when typing. Default is `false`.
   */
  disableAutoHideCursor?: boolean;
  /**
   * Auto hide the menu bar unless the `Alt` key is pressed. Default is `false`.
   */
  autoHideMenuBar?: boolean;
  /**
   * Enable the window to be resized larger than screen. Only relevant for macOS, as
   * other OSes allow larger-than-screen windows by default. Default is `false`.
   */
  enableLargerThanScreen?: boolean;
  /**
   * Window's background color as a hexadecimal value, like `#66CD00` or `#FFF` or
   * `#80FFFFFF` (alpha in #AARRGGBB format is supported if `transparent` is set to
   * `true`). Default is `#FFF` (white).
   */
  backgroundColor?: string;
  /**
   * Whether window should have a shadow. Default is `true`.
   */
  hasShadow?: boolean;
  /**
   * Set the initial opacity of the window, between 0.0 (fully transparent) and 1.0
   * (fully opaque). This is only implemented on Windows and macOS.
   */
  opacity?: number;
  /**
   * Makes the window [transparent]. Default is `false`. On Windows, does not work
   * unless the window is frameless.
   */
  transparent?: boolean;
  /**
   * The type of window, default is normal window. See more about this below.
   */
  type?: string;
  /**
   * Specify how the material appearance should reflect window activity state on
   * macOS. Must be used with the `vibrancy` property. Possible values are:
   */
  visualEffectState?: 'followWindow' | 'active' | 'inactive';
  /**
   * The style of window title bar. Default is `default`. Only supported on macOS.
   * Other platforms ignore this option.
   *
   * @platform darwin
   */
  titleBarStyle?: 'default' | 'hidden' | 'hiddenInset' | 'customButtonsOnHover';
  /**
   * Set a custom position for the traffic light buttons in frameless windows.
   */
  trafficLightPosition?: Point;
  /**
   * Whether frameless window should have rounded corners on macOS. Default is
   * `true`.
   */
  roundedCorners?: boolean;
  /**
   * Use `WS_THICKFRAME` style for frameless windows on Windows, which adds standard
   * window frame. Setting it to `false` will remove window shadow and window
   * animations. Default is `true`.
   */
  thickFrame?: boolean;
  /**
   * Add a type of vibrancy effect to the window, only on macOS. Can be
   * `appearance-based`, `light`, `dark`, `titlebar`, `selection`, `menu`, `popover`,
   * `sidebar`, `medium-light`, `ultra-dark`, `header`, `sheet`, `window`, `hud`,
   * `fullscreen-ui`, `tooltip`, `content`, `under-window`, or `under-page`. Please
   * note that `appearance-based`, `light`, `dark`, `medium-light`, and `ultra-dark`
   * are deprecated and have been removed in macOS Catalina (10.15).
   */
  vibrancy?:
    | 'appearance-based'
    | 'light'
    | 'dark'
    | 'titlebar'
    | 'selection'
    | 'menu'
    | 'popover'
    | 'sidebar'
    | 'medium-light'
    | 'ultra-dark'
    | 'header'
    | 'sheet'
    | 'window'
    | 'hud'
    | 'fullscreen-ui'
    | 'tooltip'
    | 'content'
    | 'under-window'
    | 'under-page';
  /**
   * Tab group name, allows opening the window as a native tab on macOS 10.12+.
   * Windows with the same tabbing identifier will be grouped together. This also
   * adds a native new tab button to your window's tab bar and allows your `app` and
   * window to receive the `new-window-for-tab` event.
   */
  tabbingIdentifier?: string;
  /**
   * Lynx page preferences.
   */
  lynxPreference?: LynxPreference;

  title?: string;
}

export interface LynxBridgeInvokeEvent {
  sendReply(result?: any): boolean;
}

export type LynxBridgeInvokeListener = (
  event: LynxBridgeInvokeEvent,
  methodName: string,
  params: any
) => void | Promise<void>;

export type LynxBridgeMessageListener = (
  methodName: string,
  params: any
) => void;

export type ExportResult =
  | { success: true; outputPath: string }
  | { success: false; outputPath: string; error: string };

export type ExportOptions = {
  output_path: string;
  with_audio?: boolean;
  /** Local directory for `media://` resources. */
  media?: string;
  /** Path to a JSON file containing a `resource_mapping` URL-to-file map. */
  resource_mapping?: string;
} & (
  | {
      export_mode: 'picture';
      /** Export a Canvas snapshot by default, or the composed view with 'ui'. */
      picture_mode?: 'canvas' | 'ui';
    }
  | {
      export_mode: 'video';
      /** Positive integer frames per second. */
      fps: number;
      /** Start time on the page timeline, in seconds. Defaults to 0. */
      start?: number;
      /** Duration in seconds. */
      duration: number;
    }
);

export interface LynxWindowLoadOptions {
  data?: Object;
  globalProps?: Object;
  /**
   * Export configuration for the first load of a windowless view in export mode.
   */
  exportOptions?: ExportOptions;
}

export declare class LynxWindow extends BaseWindow {
  /**
   * LynxWindow
   */
  constructor(options?: LynxWindowConstructorOptions);
  on(event: '-lynx-invoke', listener: LynxBridgeInvokeListener): this;
  on(event: '-lynx-message', listener: LynxBridgeMessageListener): this;
  /**
   * Emitted once for an accepted explicit export, after it succeeds or fails.
   */
  on(event: 'export-complete', listener: (result: ExportResult) => void): this;
  once: ((event: string | symbol, listener: (...args: any[]) => void) => this) &
    ((
      event: 'export-complete',
      listener: (result: ExportResult) => void
    ) => this);
  on(
    event: 'app-command',
    listener: (event: Event, command: string) => void
  ): this;
  on(event: 'blur', listener: (event: Event) => void): this;
  on(event: 'close', listener: (event: Event) => void): this;
  on(event: 'closed', listener: () => void): this;
  on(event: 'enter-full-screen', listener: () => void): this;
  on(event: 'focus', listener: (event: Event) => void): this;
  on(event: 'hide', listener: () => void): this;
  on(event: 'leave-full-screen', listener: () => void): this;
  on(event: 'maximize', listener: () => void): this;
  on(event: 'minimize', listener: () => void): this;
  on(event: 'move', listener: () => void): this;
  on(event: 'moved', listener: () => void): this;
  on(event: 'resize', listener: () => void): this;
  on(event: 'resized', listener: () => void): this;
  on(event: 'restore', listener: () => void): this;
  on(
    event: 'always-on-top-changed',
    listener: (event: Event, isAlwaysOnTop: boolean) => void
  ): this;
  on(
    event: 'rotate-gesture',
    listener: (event: Event, rotation: number) => void
  ): this;
  on(event: 'session-end', listener: (event: any) => void): this;
  on(event: 'sheet-begin', listener: () => void): this;
  on(event: 'sheet-end', listener: () => void): this;
  on(event: 'new-window-for-tab', listener: (event: Event) => void): this;
  on(event: 'show', listener: () => void): this;
  on(event: 'swipe', listener: (event: Event, direction: string) => void): this;
  on(
    event: 'system-context-menu',
    listener: (event: Event, point: Point) => void
  ): this;
  on(event: 'unmaximize', listener: () => void): this;
  on(
    event: 'will-move',
    listener: (event: Event, newBounds: Rectangle) => void
  ): this;
  on(
    event: 'will-resize',
    listener: (
      event: Event,
      newBounds: Rectangle,
      details: WillResizeDetails
    ) => void
  ): this;
  /**
   * The window with the given `id`.
   */
  static fromId(id: number): LynxWindow | null;
  /**
   * An array of all opened windows.
   */
  static getAllWindows(): LynxWindow[];
  /**
   * The window that is focused in this application, otherwise returns `null`.
   */
  static getFocusedWindow(): LynxWindow | null;
  tabbingIdentifier: string;
  /**
   * Starts loading a Lynx bundle from a local file path.
   *
   * Returns `true` when the request is accepted synchronously. Final load
   * completion is reported asynchronously via window events such as
   * `ready-to-show` and `--lynx-error`.
   */
  loadFile(filePath: string, options?: LynxWindowLoadOptions): boolean;
  /**
   * Load a Lynx bundle from a URL.
   *
   * Supported URLs include remote URLs such as `https://...` and local file
   * URLs such as `file:///abs/path/to/main.lynx.bundle`.
   *
   * Returns `true` when the request is accepted synchronously. Final load
   * completion is reported asynchronously via window events such as
   * `ready-to-show` and `--lynx-error`.
   */
  loadURL(url: string, options?: LynxWindowLoadOptions): boolean;
  /**
   * Load a pre-decoded Lynx template bundle.
   *
   * Returns `true` when the request is accepted synchronously. Final load
   * completion is reported asynchronously via window events such as
   * `ready-to-show` and `--lynx-error`.
   */
  loadBundle(
    templateBundle: LynxTemplateBundle,
    options?: LynxWindowLoadOptions
  ): boolean;
  /**
   * Updates the Lynx view with new template data.
   *
   * This is the primary entry point for triggering template data updates on the client side.
   *
   * Provide at least one of the following fields. Omitted fields leave their
   * corresponding state unchanged.
   *
   * - `meta.updateData`: Template data content used to update the page.
   * - `meta.globalProps`: Global props content used to update the page.
   *
   * When called before the first template load, updates are cached and applied after the view is created and the first load finishes.
   */
  updateMetaData(meta: LynxUpdateMeta): boolean;
  /**
   * Set global props for the Lynx view.
   *
   * This is the primary entry point for setting global props on the client side.
   *
   * When called before the first template load, updates are cached and applied after the view is created and the first load finishes.
   */
  setGlobalProps(globalProps: Object): boolean;
  /**
   * Send global event to the window.
   * Lynx-side GlobalEventListener signature:
   * `(...args) => { }`
   */
  sendGlobalEvent(eventName: string, ...args: any[]): boolean;

  /**
   * Ask Lynx to dispatch a synthetic event (for example, `tap`) to the node
   * with the given internal tag. Coordinates are event data and do not affect
   * target selection. Each omitted coordinate defaults to zero.
   * Returns false if the Lynx view is unavailable. A true result does not
   * confirm that the target node handled the event.
   */
  sendTouchEvent(
    eventName: string,
    tag: number,
    coordinates?: LynxTouchEventCoordinates
  ): boolean;
}

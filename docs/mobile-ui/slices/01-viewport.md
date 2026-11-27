# Slice 01 Viewport and orientation

Implement the browser surface and landscape rule in UI-2 to UI-4. The client
fills the available viewport and uses original MapleStory notice artwork to
request rotation on touch-first devices in portrait. [Shared requirements](../README.md)

## Ownership and interfaces

- Own [Constants.h](../../../src/client/Constants.h), the orientation notice
  work in `UINotice.*`, and the viewport tests. Send `web/index.html`, `Window.*`,
  and state-dispatch changes to the coordinator as integration hunks.
- Publish safe usable bounds, density, orientation, and input profile through
  the agreed surface interface. Use fixtures to supply focus state and consume
  resulting viewport updates. This slice can run without feature layouts.

## Implementation

1. Remove the minimum CSS canvas width and height from the shared surface path.
   Keep the last valid metrics on transient zero-size reports. Coalesce browser
   signals and apply backing-size and projection updates together at the existing
   flush point. Keep the density cap, framebuffer budget, and draw order.
2. Derive the usable rectangle from browser bounds and safe-area insets. Distinguish
   actual rotation, browser chrome changes, display density, and the reduced
   visible rectangle during text entry. Reuse the existing UI/world coordinate
   conversions and use the same resulting geometry for input mapping.
3. Show the portrait notice above the current touch-first screen once notice
   assets are ready. Reuse `Basic.img/Notice6` artwork. Invalidate captured input
   and blur the native editor while retaining the C++ draft. Clear the notice
   and reveal the active screen when landscape returns. Keep the session and
   packet processing active through rotation, including pending login results
   and connection recovery.

## Acceptance

- `node tests/viewport_canvas_test.js` and CTest `viewport` cover narrow desktop,
  short landscape, safe insets, keyboard-only viewport changes, zero or invalid
  measurements, deferred resize, and density limits. Feed the same displayed
  point through the fixture before and after resize and verify its routing.
- In a ChromeDriver session, resize below the previous floor and verify that canvas overflow
  disappears and mouse input follows the rendered controls. On a real phone,
  rotate twice while connected and verify the same screen and selections. In
  landscape, opening the system keyboard must leave the rotate notice hidden.

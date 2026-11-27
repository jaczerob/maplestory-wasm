# Slice 11 Cash Shop and MTS

Make the existing Cash Shop and MTS usable in compact landscape while retaining
the original authored art and the wide 800 × 600 composition. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UICashShop.*`, `UICashShopDialog.*`, `UIMTS.*`, `ShopLayout.h`, and the
  focused shop and MTS layout tests. The client sources live under
  `src/client/IO/UITypes/`.
- Use the shared viewport and pointer rules with fixture shop data. Verify
  art and mouse or touch behavior independently of the field HUD. Reuse the
  current classic Cash Shop asset loader. [Cash Shop notes](../../cash-shop.md)

## Implementation

1. Keep the original shop panel and backdrop in the wide layout. For compact
   viewports, fit the same assets and existing navigation. If uniform scaling
   makes the original controls too small, use the existing page or list
   boundaries to make each interactive group reachable at a readable size.
2. Keep exit, pagination, category controls, selection, item details, and
   existing modal actions inside usable bounds. Update `ShopLayout` positions and
   hit tests together. Preserve page and item selection through rotation and
   resize. Keep existing disabled and unavailable states.
3. Preserve the existing shop and MTS routes and their requests. Keep modal
   capture over the shop and confirm that closing the panel restores the
   field's current layout and input mode.

## Acceptance

- Run `cash_shop_test`, `mts_test`, and asset `cash_shop_assets` and `shop_layout`
  cases as applicable. Check compact and wide pages, first and last page,
  item selection, modal capture, cancellation, and exit.
- In the live client, open the available panels, advance a page once by touch,
  resize and rotate with a selection, then exit. Verify the authored desktop
  composition and existing mouse interactions with ChromeDriver.

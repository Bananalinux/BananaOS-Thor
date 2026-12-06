# Naming

This gaming ROM for the AYN Thor is called **HypnOS**.

- **The logo** is in `branding/hypnos/`: the mark (a spiral around a dot, in a scalloped Material 3 "cookie"), the
  lockup with the "HypnOS" wordmark, the colours and the rules for using them (`branding/hypnos/README.md`).
  `branding/hypnos/make-logo.py` generates every file there.
- **Where a user sees it.**
  - The boot animation carries the mark and the wordmark (`android/homeboot/bootanimation`,
    [home-boot.md](home-boot.md)).
  - The launcher's icon is the mark (`android/launcher/src/main/res/drawable/icon.xml`, written by `make-logo.py`).
  - The default wallpaper is drawn from the mark's shapes (`android/branding`, `android/product/gaming/branding.mk`).
- **The colours are violet by default.** The seed is `#8A58EA`.
  - On the device the launcher and the Thor menu draw with the system palette, which Android derives from the
    wallpaper; the default wallpaper makes it violet from the first boot, and it follows the user's wallpaper after.
  - Where there is no system palette (the host previews), both use the same fixed violet scheme
    (`branding/hypnos/make-palette.py`).
  - The edition built with `BANANA_STRIP_AGGRESSIVE=true` has no wallpaper service, so its system palette is
    SystemUI's built-in default, not violet. **Open.**
- **Still to rename for users:** the launcher's label is "Home", and the helpers are labelled "Game setup" and "First
  run". Settings' About screen shows the device as AYN Thor and the LineageOS version, as LineageOS does. Whether any
  of these should say HypnOS is the owner's call.
- **"Banana" is only an internal working codename**, kept for:
  - package names (`org.bananaos.*`)
  - module and class names (`BananaLauncher`, `banana-hwd`)
  - build switches (`BANANA_*`)
  - properties (`ro.banana.*`, `persist.banana.*`)
  - SELinux types
  - paths (`vendor/banana`, `/product/etc/banana`)
  - the product name `lineage_banana_thor`

  Renaming these is a separate pass (below); nothing a user sees depends on it.

## Still to do with the name

1. **User-visible strings**, if any should carry the name: the `android:label` values in the `AndroidManifest.xml`
   files under `android/`, and any text the launcher and Thor menu draw.
2. **Optionally the codename**, in one pass:
   - package names (this changes app identity, so do it before the first public release, never after)
   - `BANANA_*` switches, properties and SELinux types
   - the product name

   The validator (`tools/gaming-lineage/validate/run.sh`) and `check-product.sh` catch most leftovers.

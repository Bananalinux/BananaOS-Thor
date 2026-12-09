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
  - The edition built with `HYPNOS_STRIP_AGGRESSIVE=true` has no wallpaper service, so its system palette is
    SystemUI's built-in default, not violet. **Open.**
- **Still to rename for users:** the launcher's label is "Home", and the helpers are labelled "Game setup" and "First
  run". Settings' About screen shows the device as AYN Thor and the LineageOS version, as LineageOS does. Whether any
  of these should say HypnOS is the owner's call.
- **The internal names are HypnOS's too:**
  - package names (`org.hypnos.*`)
  - module and class names (`HypnosLauncher`, `hypnos-hwd`)
  - build switches (`HYPNOS_*`)
  - properties (`ro.hypnos.*`, `persist.hypnos.*`)
  - SELinux types (`hypnos_*`)
  - paths (`vendor/hypnos`, `/product/etc/hypnos`)
  - the product name `lineage_hypnos_thor`
- **Kept as "banana" on purpose**, because the Linux image and the Android build share them:
  - the card's `banana/` folder (settings.conf, playstats.tsv, the card's launch.conf)
  - the `banana:<page>` values in `launch.conf` and `systems.conf`
  - the Linux runners, paths and cores that `systems.conf` names (`run-bananafront`, `/usr/libexec/banana`,
    `/usr/share/banana`, BananaNES, BananaSNES, BananaGBA)
  - the repository's own name

## Still to do with the name

1. **User-visible strings**, if any should carry the name: the `android:label` values in the `AndroidManifest.xml`
   files under `android/`, and any text the launcher and Thor menu draw.
2. **The shared card formats**, if the Linux image is renamed too: rename both sides in one release, so a card
   works with either.

   The validator (`tools/gaming-lineage/validate/run.sh`) and `check-product.sh` catch most leftovers.

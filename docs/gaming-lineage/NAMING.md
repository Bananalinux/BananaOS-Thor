# Naming

This gaming ROM for the AYN Thor has **no name yet**. Until it does:

- **Nothing a user can see carries a name.** The boot animation has no wordmark. The launcher's label is "Home", and
  the helpers are labelled "Game setup" and "First run". Settings' About screen shows the device as AYN Thor and the
  LineageOS version, as LineageOS does.
- **"Banana" is only an internal working codename**, kept for:
  - package names (`org.bananaos.*`)
  - module and class names (`BananaLauncher`, `banana-hwd`)
  - build switches (`BANANA_*`)
  - properties (`ro.banana.*`, `persist.banana.*`)
  - SELinux types
  - paths (`vendor/banana`, `/product/etc/banana`)
  - the product name `lineage_banana_thor`

  Renaming these now would mean doing it twice, so they wait for the real name.

## When the name is chosen

1. **User-visible strings.** These are:
   - the `android:label` values in the `AndroidManifest.xml` files under `android/`
   - any text the launcher and Thor menu draw
   - the boot animation: run `android/homeboot/bootanimation/make-bootanimation.py --logo LOGO.png
     android/homeboot/bootanimation/zip`
2. **Optionally the codename**, in one pass:
   - package names (this changes app identity, so do it before the first public release, never after)
   - `BANANA_*` switches, properties and SELinux types
   - the product name

   The validator (`tools/gaming-lineage/validate/run.sh`) and `check-product.sh` catch most leftovers.

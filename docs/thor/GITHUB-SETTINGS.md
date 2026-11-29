# GitHub settings for JorreFog/BananaOS-Thor (proposal, not applied)

For the owner to approve. Nothing here has been set on GitHub.

## About

**Description** (the line under the repository's name):

> BananaOS's two-screen menu for the AYN Thor, sideloaded onto ROCKNIX. Alpha.

**Website:** leave empty for now (there is no Thor download page yet).

**Topics:**

`ayn-thor` `rocknix` `bananaos` `handheld` `dual-screen` `frontend` `emulation` `retro-gaming`
`retroachievements` `sm8550` `linux`

## Social preview

`docs/thor/social-preview.png` (1280x640 PNG, under 1 MB as GitHub asks). Settings > General > Social preview >
Edit > Upload an image. It is made by `tools/make-thor-readme-art.py` with the rest of the README's pictures.

## Left as they are

- Visibility: private.
- No releases (there is no download yet; tester builds are never published openly).

## Applying it (after approval)

```sh
gh repo edit JorreFog/BananaOS-Thor \
  --description "BananaOS's two-screen menu for the AYN Thor, sideloaded onto ROCKNIX. Alpha." \
  --add-topic ayn-thor,rocknix,bananaos,handheld,dual-screen,frontend,emulation,retro-gaming,retroachievements,sm8550,linux
```

The social preview has no `gh` command: upload it in the web settings.

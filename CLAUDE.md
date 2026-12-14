# barney-metal

Barney plus a Metal backend with device code in slang. See `doc/MetalBackend.md`.
All work on the Metal backend is done in this repository, on `main`. It used to be
the `iw/metal` branch of https://github.com/ingowald/barney; that is obsolete, do
not use it any more.

## Follow `iw/pynari-wheels`

The upstream branch that `main` follows is **`iw/pynari-wheels`** of
https://github.com/ingowald/barney. It replaces `iw/kill-multi-rtc`, which it was created from at
`1f728a9c`. The regular linux and windows pynari wheels get built from it, and
barney-metal and barney-vulkan have to get whatever is added there:

| Called | Is |
|---|---|
| wheel branch | `iw/pynari-wheels` of https://github.com/ingowald/barney, created from `iw/kill-multi-rtc` at `1f728a9c` |
| barney-vulkan | https://github.com/vulkanite/barney-vkn, branch `main` |
| barney-metal | https://github.com/ingowald/barney-metal, branch `main` (until 2026-12-13: branch `iw/metal` of ingowald/barney) |
| pynari | https://github.com/ingowald/pynari, branch `main` |

When working in this repository, check what is new there, and tell the user if there
is anything. Nothing does this automatically:

```sh
git fetch https://github.com/ingowald/barney iw/pynari-wheels
git log --oneline origin/main..FETCH_HEAD
```

- Merge (no squash, rebase, or cherry-pick), then update the sync state and port
  log in `doc/MetalBackend.md` in the same commit.
- Host code comes in with the merge. Changes to C++ device code also have to be
  ported to slang by hand, and mostly nothing fails if that is forgotten. Tell
  the user for each commit whether it needs that. barney-vulkan has mostly the
  same slang code, so check whether the port already exists there.
- Commits on `iw/kill-multi-rtc` only matter once they are on `iw/pynari-wheels`.
- The macOS pynari wheels get built from `main` here, and pynari refers to
  `barney_metal::` and `barney_cpu::` by name. So `BARNEY_ANARI_LIBRARY_NAME` has
  to stay `barney` here.

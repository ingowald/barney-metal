# barney-metal

This is the `iw/metal` branch of https://github.com/ingowald/barney, also called
barney-metal: barney plus a Metal backend with device code in slang. See
`doc/MetalBackend.md`. This file is only about this branch; do not merge it into
other branches.

## Follow `iw/pynari-wheels`

The upstream branch that `iw/metal` follows is **`iw/pynari-wheels`** of the same
repository. It replaces `iw/kill-multi-rtc`, which it was created from at
`1f728a9c`. The regular linux and windows pynari wheels get built from it, and
barney-metal and barney-vulkan have to get whatever is added there:

| Called | Is |
|---|---|
| wheel branch | `iw/pynari-wheels` of https://github.com/ingowald/barney, created from `iw/kill-multi-rtc` at `1f728a9c` |
| barney-vulkan | https://github.com/vulkanite/barney-vkn, branch `main` |
| barney-metal | branch `iw/metal` of https://github.com/ingowald/barney (its main branch; there is no separate repository) |
| pynari | https://github.com/ingowald/pynari, branch `main` |

When working on this branch, check what is new there, and tell the user if there
is anything. Nothing does this automatically:

```sh
git fetch origin
git log --oneline origin/iw/metal..origin/iw/pynari-wheels
```

- Merge (no squash, rebase, or cherry-pick), then update the sync state and port
  log in `doc/MetalBackend.md` in the same commit.
- Host code comes in with the merge. Changes to C++ device code also have to be
  ported to slang by hand, and mostly nothing fails if that is forgotten. Tell
  the user for each commit whether it needs that. barney-vulkan has mostly the
  same slang code, so check whether the port already exists there.
- Commits on `iw/kill-multi-rtc` only matter once they are on `iw/pynari-wheels`.
- The macOS pynari wheels get built from `iw/metal`, and pynari refers to
  `barney_metal::` and `barney_cpu::` by name. So `BARNEY_ANARI_LIBRARY_NAME` has
  to stay `barney` here.

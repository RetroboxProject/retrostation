# Drop-ins

On Android the app writes the base file in `config/`, inside its folder of the storage of the device (`retrostation/config`),
and writes it again when it is not there (a new installation, a file that was deleted, one that was left empty): that is why
the changes of your own go here, in a drop-in, and not in the base file.

Every `.yml` of this folder is read over `config/<the base file>`, and the tree of a console or of an
emulator that is in one of them and in the base file is the one of the drop-in, whole.

Between two files that write the same tree, the one whose name comes first in alphabetical order wins
(`00-mine.yml` over `99-other.yml`). A tree written as `null` takes that console or that emulator out.

An example (this file is not read, only the `.yml` ones are):

```yaml
# 10-my-snes.yml
snes:
  name: Super Nintendo
  manufacturer: Nintendo
  release: 1990
  type: console
  extensions: .smc .sfc .zip .7z
  default: libretro
  emulators:
    libretro:
      default: bsnes
      cores: bsnes snes9x
```

See ../README.md for the whole format.

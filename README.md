# mod-riding-speed

An [AzerothCore](https://www.azerothcore.org) module: mount speed follows your
riding skill, as in Cataclysm, instead of depending on the mount.

| Riding skill    | Ground | Flying                       |
|-----------------|--------|------------------------------|
| 75 (Apprentice) | 60%    | mount default                |
| 150 (Journeyman)| 100%   | mount default                |
| 225 (Expert)    | 100%   | 150%                         |
| 300 (Artisan)   | 100%   | 280%, or 310% (see below)    |

300-skill players fly at 310% on every mount if they own a 310% mount.

No core changes, SQL or client patch.

## Installation

<!-- TODO: replace <your-repo-url> once you have published the module -->
```sh
cd azerothcore-wotlk/modules
git clone <your-repo-url> mod-riding-speed
```

The folder must be named `mod-riding-speed`. Re-run CMake, rebuild, then copy
`mod_riding_speed.conf.dist` to `mod_riding_speed.conf` in your `etc/modules`
folder if you want to change the defaults.

## Scope

Affected: mount spells in the Mounts skill line, plus the spells cast by
scripted mounts (Invincible, Celestial Steed, X-53 and others).

Not affected: druid flight forms, loaner and quest mounts, and a few legacy or
novelty items whose spells are outside the Mounts skill line.

## Known limitations

- Mount tooltips still show the original speed.
- After disabling the module, a player who is already mounted can keep the
  changed speed until they remount.
- `.setskill` takes effect the next time the player mounts.
- If the core adds a scripted mount, add its spell IDs to `ScriptedMountSpells`.

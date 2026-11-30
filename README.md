# MPC Plugins

Open-source plugins by Jan Nehring for two platforms:

- **Akai MPC standalone hardware** (MPC Live, Live II, One, X, Key and newer, and the MPC Sample). The plugins run inside MPC OS, without a computer, with their own touch-screen pages.
- **macOS on Apple silicon**, as VST2 plug-ins for desktop hosts such as Ableton Live. There they have no touch-screen pages: the host shows a list of the parameters.

They are built with the [inMusic MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk).

## Plugins

| Plugin | Type | What it does |
| --- | --- | --- |
| [DJ Effects](dj-effects/) | Insert effect | One Macro knob in the style of the one-knob effects on DJ mixers. The centre is off, and turning the knob either way takes the effect from subtle to extreme. Eleven modes: DJ Filter, Space, Dub Echo, Noise, Crush, Gate, Roll, Jet, Barber Pole, Wash Out, Tape Stop. Echo, gate and roll follow the tempo. |
| [Echo Line](echo-line/) | Insert effect | A delay whose time is one line from 1 ms to 10 s, with the note values of the current tempo marked on it. Six machines (Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer), Insert or Send on one track, Freeze, Throw and Tap, and a LOOP page that captures a short piece, freezes it and reshapes it with Pitch, Speed, Voices, Length and Position. |
| [Boom 808](boom-808/) | Instrument | A monophonic synthesizer for modern 808 basses. Twelve Types from Clean to Crushed, slides from overlapping notes, punch, click, and drive with a clean sub underneath. Not for the MPC Sample, which loads only effects. |

Each plugin has its own folder with its own README (parameters, modes, design notes) and tests.

Every release on the [Releases](https://github.com/jnehring/mpc-plugins/releases) page has these files:

| File | For |
| --- | --- |
| `<Name>-<version>-mpc-sdk.zip` | Every MPC, MPC OS 3.10.1 or later |
| `<Name>-<version>-macos.zip` | A Mac with Apple silicon (VST2) |
| `<Name>-<version>-mpc-armv7.zip`, `-mpc-aarch64.zip` | Older MPC firmware and the open-mpc catalog, see below |

## Install on your MPC

You need MPC OS 3.10.1 or later.

1. Turn on plugin support: **Preferences → Enhancements (Beta) → Enable Enhancements**, then **External Plugin Support**.
2. Download `<Name>-<version>-mpc-sdk.zip`. The same zip works on every MPC.
3. Unzip it. You get one folder, for example `Jan Nehring - VST - DJ Effects`.
4. Copy that folder into a folder named `VST2 Plugins` at the top level of a drive the MPC uses: an SD card, a USB stick or the internal drive. Create `VST2 Plugins` if it does not exist.
5. Restart the MPC. Effects are listed under **External Plugins** when you add an insert effect; instruments when you choose the plugin of a plugin track.

To update, replace the folder with the new one and restart. On a track that already uses the plugin, remove it and add it again so the new version loads.

**MPC Sample:** effects run as Knob FX (firmware 1.4.0 or later, **MIDI Config → Dev Enhancements (Beta) → Custom Plug-In Support**). Copy the folder to the SD card's `VST2 Plugins` folder.

**Older firmware (MPC OS 3.9.1) and the open-mpc catalog:** the per-CPU zips (`-mpc-armv7.zip` for the 32-bit MPCs, `-mpc-aarch64.zip` for the 64-bit ones) contain an `install.sh`, and their `INSTALL.md` explains the steps. The script needs root access on the MPC, which only modified units have. [open-mpc](https://open-mpc.github.io/)'s catalog and Plugin Manager install from these zips.

## Install on a Mac (Ableton Live)

You need a Mac with an Apple chip (M1 or later) and a host that loads VST2 plug-ins, such as Ableton Live.

1. Download `<Name>-<version>-macos.zip` and unzip it. You get a folder with `<Name>.vst` and an `INSTALL.md`.
2. Move `<Name>.vst` to `~/Library/Audio/Plug-Ins/VST/` (in Finder: **Go → Go to Folder…**). Create the folder if it does not exist.
3. The plug-ins are not notarised by Apple, so macOS blocks them after a download. Remove the download mark once, in Terminal, for example:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST/"Echo Line.vst"
   ```

4. In Ableton Live, open **Settings → Plug-Ins**, turn on **Use VST2 Plug-In System Folders** and click **Rescan**. The plugins are listed under **Plug-Ins → VST**.

On the Mac, a plugin shows its parameters in the host's own list instead of the MPC's pages. Tempo-synced values follow the host's tempo. Controls that are touch keys on the MPC, such as Echo Line's Throw, are ordinary parameters there: map them to a MIDI controller to play them.

## Local development

### Setup

- Python 3.9 or newer.
- A C++17 compiler for the desktop builds and tests: on macOS, Xcode's command line tools (`xcode-select --install`).
- The MPC cross compiler (Zig) needs nothing extra: the SDK downloads it the first time you build (about 50 MB).

Clone the SDK next to the plugin folders. The projects find it at `../mpc-plugin-builder-sdk`, and this repository ignores that folder.

```bash
git clone git@github.com:jnehring/mpc-plugins.git
```

```bash
cd mpc-plugins && git clone https://github.com/inmusic-software/mpc-plugin-builder-sdk.git
```

The result:

```
mpc-plugins/
  dj-effects/               a plugin: plugin.json, src/, tests/, skins/, spec/
  echo-line/                another plugin, the same layout
  mpc-plugin-builder-sdk/   the SDK (separate repository, ignored here)
  mpc-vst-plugins/          optional: open-mpc's tools for local releases (separate repository, ignored here)
```

### Build and test

Run these from the plugin's folder, for example `dj-effects/`:

```bash
python3 ../mpc-plugin-builder-sdk/tools/build.py .
```

```bash
../mpc-plugin-builder-sdk/.sdk-tools/host_sim build/native/dj-effects.dylib test --seconds 3
```

```bash
tests/run.sh
```

- `build.py` compiles the plugin for 32-bit and 64-bit ARM, which covers every MPC, and as a native library for testing on your computer. It then validates the result. The finished plugin folder is `build/<Manufacturer> - VST - <Name>/`.
- `host_sim` is the SDK's MPC host simulator. It loads the native build, renders audio through it and checks state, parameters, stability and CPU use.
- `tests/run.sh` runs the plugin's own measurements and writes WAV files to listen to into `build/tests/`.

For the Mac build, run `python3 ../mpc-plugin-builder-sdk/tools/build.py . --target desktop`. It writes `build/desktop/<Name>.vst`, which you can copy to `~/Library/Audio/Plug-Ins/VST/` (a local build needs no `xattr`).

The touch-screen skins in `dj-effects/skins/` and `echo-line/skins/` are generated. After you change a plugin's `tools/make_skin.py`, run `python3 tools/make_skin.py` from that plugin's folder (it needs `numpy`) and commit the result. The release build uses the committed `skins/` folder as it is.

### Try it on your MPC over the network

The SDK can copy a build to an MPC on the same network. This needs developer mode: in **Preferences → Info**, tap the Version value three times, the Serial Number value twice and the Firmware Version value once. Run this from the SDK folder:

```bash
python3 tools/mpc_remote.py <mpc-ip> update ../dj-effects --drive 3
```

```bash
python3 tools/mpc_remote.py <mpc-ip> restart
```

`restart` restarts the MPC app, so save your project first. `python3 tools/mpc_remote.py <mpc-ip> doctor` checks the connection and lists the drives. Turn developer mode off again on networks you do not control.

## Releasing

Releases are built by GitHub Actions, never by hand. You choose only the plugin and the kind of release; the version numbers, the version commit and the tag follow from that. Two workflows do the work:

- **Release** ([release.yml](.github/workflows/release.yml)) is the one you start. It reads the plugin's current version from `plugin.json`, raises it, writes it to `plugin.json` and to `info.version` in `src/` (with [.github/scripts/plugin_version.py](.github/scripts/plugin_version.py)), commits that to `main` as `<Name> <version>`, and starts Release build.
- **Release build** ([release-build.yml](.github/workflows/release-build.yml)) builds the version that is in `plugin.json` and puts every zip on a draft release tagged `<plugin>-v<version>`, for example `echo-line-v1.0.0`:

  | Job | Runs on | What it does |
  | --- | --- | --- |
  | `prepare` | Linux | Reads the version and stops if `plugin.json` and `info.version` in `src/` disagree, or if `description` or `license` is missing. |
  | `release` | Linux | [open-mpc](https://open-mpc.github.io/workflow.html)'s reusable release workflow. It builds the plugin for both MPC CPUs, packages the MPC zips, runs open-mpc's catalog check and attaches the zips to the draft with release notes. |
  | `macos` | macOS, Apple silicon | Builds the plugin with the same SDK, runs `tests/run.sh` and `host_sim`, builds the VST2 bundle (`--target desktop`), checks its signature and packs `<Name>-<version>-macos.zip`. |
  | `macos-release` | Linux | Attaches the macOS zip to the same draft and adds the macOS install steps to the release notes. |

The release stays a **draft** until you publish it, so nobody sees it before you have tested it. Publishing creates the tag.

### Kinds of release

| Kind | Version | When |
| --- | --- | --- |
| `patch` | 1.0.0 → 1.0.1 | Fixes. |
| `minor` | 1.0.0 → 1.1.0 | New parameters, modes, pages or platforms. |
| `major` | 1.0.0 → 2.0.0 | Changed parameter indices. This breaks saved projects and automation, so it should never be needed. |
| `keep` | 1.0.0 stays | A plugin's first release, or a new draft of a version that is not published yet (after a fix found while testing the draft). |

Minor and patch go up to 9, because the plugin reports its version to the host as four digits (1.1.0 is `info.version = 1100`). The `uid` in `plugin.json`, the parameter order and the mode order stay the same for ever; new parameters and modes are only appended.

### Steps

1. **Update the pin.** Release build uses `open-mpc/mpc-vst-plugins` at one commit, written three times in `release-build.yml`: `uses: ...@<sha>` and `tools_ref` in the `release` job, and `TOOLS_REF` in the `macos` job. Move all three to the current `main` of that repository, and commit and push. Its install scripts, its checks and the SDK both builds use reach the release only through this pin.
2. **Dry run.** On GitHub, go to **Actions → Release → Run workflow**, pick the plugin and the kind of release, and leave **dry_run** ticked. It commits nothing and builds the current version, so you see that everything builds before you release. The Release run's summary names the version a real release would get and links the Release build run, whose artifacts hold the zips.
3. **Draft.** Run it again with **dry_run** unticked. The new version is committed to `main` and all zips go to a draft release.
4. **Test on the devices.** Download the zips from the draft:
   - MPC: install `-mpc-sdk.zip` as described in [Install on your MPC](#install-on-your-mpc). Load the plugin, play through every mode, turn every Q-Link, and save and reload a project.
   - Mac: install `-macos.zip` as described in [Install on a Mac](#install-on-a-mac-ableton-live). Load it in Ableton Live, try every parameter, and save and reload a Live set.

   If you find a bug, fix it on `main` and run Release again with `keep`: the draft gets new zips at the same version.

   Then add a record per device to `tested.json` at the repository root and commit it. Every record names its plugin with `id`; the open-mpc catalog shows these records as "Tested on".

   ```json
   [
     {"id": "echo-line", "version": "1.0.0", "device": "MPC Live II", "firmware": "3.10.1", "date": "2026-11-30"}
   ]
   ```

5. **Publish.** Publish the draft on GitHub. Publishing creates the tag, and people get exactly the zips you tested.

Release commits to `main` with the workflow's own token. If `main` is ever protected against direct pushes, that token needs to be allowed to push.

**CPU figure (optional):** the MPC zips' `INSTALL.md` has a CPU section only if `<plugin>/bench.txt` exists. That file is the `-j` output of open-mpc's `tools/bench.sh`, measured on a device (see their `docs/BENCH.md`).

### A new plugin

1. Give it its own folder at the repository root, with `plugin.json` (`name`, `version`, `description` in one line, `license`), `src/` with one `info.version = NNNN;` line, `skins/` and `tests/run.sh`. The `macos` job runs `tests/run.sh`, so every plugin needs one. The folder name is also the plugin's catalog id and the prefix of its release tags, so choose it once and keep it.
2. Add the folder name to the `plugin` list (`options`) at the top of `release.yml`. Its first release uses the kind `keep`, so it is released at the version its `plugin.json` already has.
3. After its first published release, list it in the open-mpc catalog (below).

### Listing in the open-mpc catalog

The catalog lists the MPC zips; the macOS zip is not part of it. This is done once per plugin, after its first published release. Open a pull request to [open-mpc/mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) that adds `catalog/plugins/<plugin>.json`, for example:

```json
{
  "id": "dj-effects",
  "name": "DJ Effects",
  "author": "Jan Nehring",
  "repo": "jnehring/mpc-plugins",
  "kind": "effect",
  "license": "MIT",
  "summary": "One-knob DJ effects: filter, space, dub echo, roll, tape stop and six more on a single Macro knob.",
  "tags": ["dj", "filter", "delay", "reverb"],
  "asset_pattern": "DJ-Effects-*-mpc-armv7.zip",
  "screenshot": "https://raw.githubusercontent.com/jnehring/mpc-plugins/dj-effects-v1.0.0/dj-effects/spec/screenshot.png"
}
```

The entry has no versions or checksums: the catalog reads them from this repository's releases. A nightly build checks each new release (layout, checksums, ARM builds, installer, id, uid and repository) and lists it if it passes. The screenshot link is pinned to the release tag, so it works once that release is published.

Because this repository holds several plugins, each one needs its own tag prefix (the workflow makes it from the folder name), its own `asset_pattern` that matches only its own MPC zips, and its `id` on every record in `tested.json`. With more than five plugins in this repository, the catalog also needs a collection: a file `catalog/collections/<id>.json` in open-mpc's repository, plus `"collection": "<id>"` in each plugin's entry (see their `catalog/README.md`).

## Licence

MIT, see [LICENSE](LICENSE). The SDK and open-mpc's tools are separate projects with their own licences.

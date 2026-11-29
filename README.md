# MPC Plugins

Open-source plugins for Akai MPC standalone hardware (MPC Live, Live II, One, X, Key and newer, and the MPC Sample), by Jan Nehring. They are built with the [inMusic MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) and run inside MPC OS, without a computer.

## Plugins

| Plugin | Type | What it does |
| --- | --- | --- |
| [DJ Effects](dj-effects/) | Insert effect | One Macro knob in the style of the one-knob effects on DJ mixers. The centre is off, and turning the knob either way takes the effect from subtle to extreme. Eleven modes: DJ Filter, Space, Dub Echo, Noise, Crush, Gate, Roll, Jet, Barber Pole, Wash Out, Tape Stop. Echo, gate and roll follow the MPC's tempo. |
| [Echo Line](echo-line/) | Insert effect | A delay whose time is one line from 1 ms to 10 s, with the note values of the current tempo marked on it. Six machines (Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer), Insert or Send on one track, Freeze, Throw and Tap, and a LOOP page that captures a short piece, freezes it and reshapes it with Pitch, Speed, Voices, Length and Position. |
| [Boom 808](boom-808/) | Instrument | A monophonic synthesizer for modern 808 basses. Twelve Types from Clean to Crushed, slides from overlapping notes, punch, click and drive with a clean sub underneath, and a built-in duck for the kick. Not for the MPC Sample, which loads only effects. |

Each plugin has its own folder with its own README (parameters, modes, design notes) and tests.

## Install a plugin on your MPC

You need MPC OS 3.10.1 or later.

1. Turn on plugin support: **Preferences → Enhancements (Beta) → Enable Enhancements**, then **External Plugin Support**.
2. From this repository's [Releases](https://github.com/jnehring/mpc-plugins/releases), download `<Name>-<version>-mpc-sdk.zip`. The same zip works on every MPC.
3. Unzip it. You get one folder, for example `Jan Nehring - VST - DJ Effects`.
4. Copy that folder into a folder named `VST2 Plugins` at the top level of a drive the MPC uses: an SD card, a USB stick or the internal drive. Create `VST2 Plugins` if it does not exist.
5. Restart the MPC. Effects are listed under **External Plugins** when you add an insert effect; instruments when you choose the plugin of a plugin track.

To update, replace the folder with the new one and restart. On a track that already uses the plugin, remove it and add it again so the new version loads.

**MPC Sample:** effects run as Knob FX (firmware 1.4.0 or later, **MIDI Config → Dev Enhancements (Beta) → Custom Plug-In Support**). Copy the folder to the SD card's `VST2 Plugins` folder.

**Older firmware (MPC OS 3.9.1) and the open-mpc catalog:** each release also has per-CPU zips (`-mpc-armv7.zip` for the 32-bit MPCs, `-mpc-aarch64.zip` for the 64-bit ones). They contain an `install.sh`, and their `INSTALL.md` explains the steps. The script needs root access on the MPC, which only modified units have. [open-mpc](https://open-mpc.github.io/)'s catalog and Plugin Manager install from these zips.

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

The touch-screen skins in `dj-effects/skins/` and `echo-line/skins/` are generated. After you change a plugin's `tools/make_skin.py`, run `python3 tools/make_skin.py` from that plugin's folder (it needs `numpy`) and commit the result. The release build uses the committed `skins/` folder as it is.

### Try it on your MPC over the network

The SDK can copy a build to an MPC on the same network. This needs developer mode: in **Preferences → Info**, tap the version value three times, the serial number value twice and the firmware version once. Run this from the SDK folder:

```bash
python3 tools/mpc_remote.py <mpc-ip> update ../dj-effects --drive 3
```

```bash
python3 tools/mpc_remote.py <mpc-ip> restart
```

`restart` restarts the MPC app, so save your project first. `python3 tools/mpc_remote.py <mpc-ip> doctor` checks the connection and lists the drives. Turn developer mode off again on networks you do not control.

## Releasing

Releases go out through GitHub Actions with [open-mpc](https://open-mpc.github.io/workflow.html)'s reusable release workflow, which also makes them ready for the open-mpc catalog. One workflow, [.github/workflows/release.yml](.github/workflows/release.yml), releases every plugin in this repository: you pick the plugin when you start it. It takes the plugin's one-line description and licence from its `plugin.json` (`description`, `license`) and refuses to run when the version you enter differs from `plugin.json`.

### Versions

Versions are `X.Y.Z`. Raise Z for fixes and Y for new parameters, modes or pages. X would mean parameter indices changed, which breaks saved projects, so it never should. The `uid` in `plugin.json`, the parameter order and the mode order stay the same for ever; new parameters and modes are only appended.

### Steps

1. **Prepare.** Set the new version in `plugin.json` (`version`) and in `src/` (`info.version`, for example 1000 for 1.0.0). Build and test locally, and commit.
2. **Update the pin.** The workflow uses `open-mpc/mpc-vst-plugins` at one commit, written twice in the workflow file (`uses: ...@<sha>` and `tools_ref`). Move both to the current `main` of that repository before every release. Its install scripts and checks reach the release only through this pin.
3. **Dry run.** On GitHub, go to **Actions → Release → Run workflow**, pick the plugin (for example `dj-effects`), enter the version and leave **dry_run** ticked. The run builds both CPUs with the SDK pinned in open-mpc's repository, packages the zips, runs the catalog check and keeps the zips as run artifacts.
4. **Draft.** Run it again with **dry_run** unticked. The zips are then attached to a draft release, tagged `<plugin>-v<version>` (for example `dj-effects-v1.0.0`), that is not public yet.
5. **Test on a device.** Install the draft's `-mpc-sdk.zip` on an MPC as described in [Install a plugin](#install-a-plugin-on-your-mpc). Load the plugin, play through every mode, turn every Q-Link, and save and reload a project. Then add a record to `tested.json` at the repository root. Every record names its plugin with `id`, because this repository is meant to hold several plugins, and the catalog ignores records without `id` once there are two:

   ```json
   [
     {"id": "dj-effects", "version": "1.0.0", "device": "MPC Live II", "firmware": "3.10.1", "date": "2026-11-29"}
   ]
   ```

   The catalog shows these records as "Tested on".
6. **Publish.** Publish the draft on GitHub. Publishing creates the tag, and people get exactly the zip you tested.

**CPU figure (optional):** the release's `INSTALL.md` has a CPU section only if `dj-effects/bench.txt` exists. That file is the `-j` output of open-mpc's `tools/bench.sh`, measured on a device (see their `docs/BENCH.md`).

### Releasing without GitHub Actions

With `mpc-vst-plugins` checked out next to the plugins, the same zips can be made by hand. Run this after `build.py`, from the repository root:

```bash
python3 mpc-vst-plugins/tools/sdk_release.py "dj-effects/build/Jan Nehring - VST - DJ Effects" --version 1.0.0 --id dj-effects --repo jnehring/mpc-plugins --license MIT -o dist
```

```bash
python3 mpc-vst-plugins/tools/sdk_zip.py dist/DJ-Effects-1.0.0-mpc-sdk.zip dist/*-mpc-armv7.zip dist/*-mpc-aarch64.zip
```

```bash
python3 mpc-vst-plugins/tools/catalog_check.py dist/DJ-Effects-1.0.0-mpc-armv7.zip --catalog --expect-id dj-effects --expect-repo jnehring/mpc-plugins
```

The zips are named after the plugin's name with hyphens for spaces (`DJ-Effects-<version>-mpc-armv7.zip`). Attach the zips to a GitHub release tagged `dj-effects-v1.0.0`.

### Listing in the open-mpc catalog

This is done once per plugin, after its first published release. Open a pull request to [open-mpc/mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) that adds `catalog/plugins/dj-effects.json`:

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

### Several plugins in this repository

The catalog takes several plugins from one repository when each of them has:

- **its own tag prefix** ending in `v<version>`, for example `dj-effects-v1.0.0`. The release workflow makes it from the plugin's folder name.
- **its own `asset_pattern`** in its catalog entry, which matches only its own zips, for example `DJ-Effects-*-mpc-armv7.zip`. Without it, the catalog could take another plugin's zip from the same repository.
- **its `id` on every record in `tested.json`.**

To release a new plugin, add its folder name to the `plugin` list (`options`) at the top of `release.yml`. The folder name is also the plugin's catalog id and the prefix of its release tags, so choose it once and keep it. Its `plugin.json` needs `version`, `description` (one line) and `license`. The plugin also needs its own catalog entry. With more than five plugins in this repository, the catalog also needs a collection: a file `catalog/collections/<id>.json` in open-mpc's repository, plus `"collection": "<id>"` in each plugin's entry (see their `catalog/README.md`).

## Licence

MIT, see [LICENSE](LICENSE). The SDK and open-mpc's tools are separate projects with their own licences.

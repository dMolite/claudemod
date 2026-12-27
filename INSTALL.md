# Installing Claude Mod

This explains which files from this repository go where. You need Half-Life (25th Anniversary Update) from Steam on Windows.

## Just play

1. Download `claudemod-<version>-windows.zip` from the [releases page](https://github.com/dMolite/claudemod/releases).
2. Extract it into your Half-Life folder, so that `Half-Life\claudemod\liblist.gam` exists.
3. Restart Steam and start "Claude Mod" from the library.

Everything is included, only the [rain sound](#optional-rain-sound) is optional. The rest of this page is for building the mod yourself.

## Where the mod lives

The mod lives in its own folder next to `valve`. The name must be `claudemod`:

```
<Steam library>\steamapps\common\Half-Life\claudemod
```

Nothing in the `valve` folder is changed. Everything the mod does not bring along itself, such as maps, models, sounds and `skill.cfg`, is loaded from there.

## What goes where

| From this repository | Into `Half-Life\claudemod\` | Copied by the build? |
|---|---|---|
| `game/claudemod/liblist.gam` | `liblist.gam` | **No, copy by hand** |
| `projects/vs2019/Release/hldll/hl.dll` (after building) | `dlls\hl.dll` | Yes |
| `projects/vs2019/Release/hl_cdll/client.dll` (after building) | `cl_dlls\client.dll` | Yes |
| `cl_dll/gl_shaders/` (all files) | `gl_shaders\` | Yes |
| `cl_dll/sprites/*.spr` | `sprites\` | Yes |
| `cl_dll/gfx/shell/kb_act.lst` | `gfx\shell\kb_act.lst` | Yes |
| `cl_dll/weather.txt` | `weather.txt` | Yes |

The two DLLs are not in the repository. Build them first, or take them from a release. Always use both DLLs from the same build.

What the files are for:

- `liblist.gam`: tells the game the name of the mod and where its server DLL is. Without it the mod does not start.
- `weather.txt`: rain, snow and fog per map. The format is explained in the file.
- `gl_shaders`: the mod's own shaders. Without them the new HUD and most graphics effects are missing.
- `sprites`: particles for impacts, blood, explosions and muzzle flashes.
- `kb_act.lst`: shows the new keys in the game's keyboard options.

## Finished folder

```
Half-Life\claudemod\
├── liblist.gam
├── weather.txt
├── cl_dlls\client.dll
├── dlls\hl.dll
├── gfx\shell\kb_act.lst
├── gl_shaders\   (*.frag, *.vert)
└── sprites\      (mod_*.spr)
```

The game creates other files, such as `config.cfg` and `SAVE`, by itself.

## Step by step

### 1. Create the mod folder

Create `Half-Life\claudemod` and copy `game/claudemod/liblist.gam` into it.

### 2. Link the build output (optional)

The build copies its files to `..\game\mod`, a folder **next to** the repository, not the `game` folder inside it:

```
some folder\
├── game\mod\            <- the build copies here
└── <this repository>\
```

If you link `game\mod` to the mod folder, every build lands directly in the game. Open a command prompt (`cmd`) in the folder that contains the repository, adjust the path and run:

```bat
mkdir game
mklink /J game\mod "C:\Program Files (x86)\Steam\steamapps\common\Half-Life\claudemod"
```

`game\mod` must not exist yet. If a build has already created it, delete or rename it first.

Without the link, `game\mod` becomes a normal folder. Copy its contents into `Half-Life\claudemod` after each build.

### 3. Build

1. Open `projects/vs2019/projects.sln` in Visual Studio with the C++ toolset v145 and a Windows 10 or 11 SDK.
2. Choose `Release` and `Win32`.
3. Build the solution.

Close the game first, otherwise the DLLs cannot be replaced. Shaders, sprites, `kb_act.lst` and `weather.txt` are only copied if they are newer than the ones in the mod folder.

### 4. Start

Restart Steam and choose "Claude Mod" in the library, or start it directly:

```bat
"C:\Program Files (x86)\Steam\steam.exe" -applaunch 70 -game claudemod -dev -console -insecure
```

`-insecure` turns off VAC for this session, so you can not join VAC-secured servers with it.

## Optional: rain sound

The rain uses `sound\ambience\rain.wav`. The file belongs to Counter-Strike and is therefore not included. If you own Counter-Strike, copy it from `Half-Life\cstrike\sound\ambience\` to `Half-Life\claudemod\sound\ambience\`. Without it, a quiet Half-Life sound is used instead.

## Making a release

GitHub Actions builds and packs every push to `main`; the zip is attached to the run. A tag also creates a release, its number becomes the version in `liblist.gam`. The description comes from `.github/release-notes.md`, update its feature list first:

```bat
git tag v0.2
git push origin v0.2
```

To pack the zip yourself, build `Release` and run `devtools/package.ps1`. The result is in `package`.

## If something is missing

- **The mod does not start or is not in the list:** check that `liblist.gam` is directly in `claudemod`.
- **Old HUD, no new effects:** check the `gl_shaders` folder and run `mod_glinfo` in the console.
- **No weather:** check `weather.txt` and the "Weather" slider in the settings menu (`mod_menu`).

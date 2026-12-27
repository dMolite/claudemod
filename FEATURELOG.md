# Claude Mod – Feature Log

Everything the mod adds to the original Half-Life SDK (25th Anniversary Update).
As of 2026-12-27, up to commit `fbd7fa5`.

Most features have a console variable, given in brackets. Unless noted otherwise, `0` turns the feature off or restores the original look. Nearly all of them are also in the settings window (`mod_menu`).

## Latest: weather

- Rain, snow and distance fog, with wind (`mod_weather`, 0–2)
- Rain and snow only fall below open sky, with splashes and rain sound
- Fog stays outside: rooms remain clear, and the view through a door is fogged only for the part that is outdoors
- Set per map in `weather.txt`; ten original maps already have weather, including the first surface maps, the desert storm in `c3a1a` and parts of Xen
- New entity `env_weather` for custom maps, can be switched by triggers and blends over about 4 seconds
- `mod_weathertest` tries out weather on any map, e.g. `mod_weathertest rain 1 wind 120 90`

## Graphics

**Image**
- Bloom, vignette, brightness, contrast, saturation and color temperature (`mod_post` is the main switch)
- Sharpening without bright edges (`mod_sharpen`)
- Light haze in the distance; world colors otherwise stay original

**Water**
- Reflections and small ripples on water surfaces, original texture and waves are kept (`mod_water`)
- Under water: gentle waves, soft edges and a color tint (`mod_underwater`)

**Light**
- Flashlight as a soft, per-pixel cone on the world and on models (`mod_flashlight`)
- Muzzle flashes of players and enemies light up the surroundings, and the Egon beam glows at both ends (`mod_gunlight`)

**Damage and death**
- Red, darker screen edges when hit, scaled by damage; no red if only armor was hit (`mod_painfx`)
- Below 30 health the image gets paler and darker at the edges (`mod_painfx`)
- On death the image slowly turns gray, dark and blurry (`mod_deathfx`)

## Weapons and effects

- Impacts by material: dust, splinters and sparks, also for enemies, turrets and the crowbar (`mod_impacts`)
- Muzzle flash per weapon type, slightly different with every shot, also for soldiers, turrets and other players (`mod_muzzleflash`)
- Thin smoke at the muzzle (`mod_gunsmoke`)
- Explosions with fireball, sparks, dust and debris, bubbles under water, plus smoke and rocket trails (`mod_explosions`)
- Blood in the direction of the shot, amount by damage; sparks instead of blood on helmets and armor (`mod_blood`)
- Weapon model sways (`mod_sway`) and kicks back (`mod_recoil`); visual only, aim is unchanged

## HUD and interface

- New HUD for health, armor and ammo, sharp at any resolution (`mod_hud`, size with `mod_hud_scale`)
- Weapon selection as cards with ammo bars, and animated pickup messages
- Redrawn damage icons, flashlight and train display; the pain indicator points exactly at the source
- Own crosshair per weapon, a scope for the crossbow and a new laser dot (`mod_crosshair`)
- Hit marker: bright for a hit, orange for a headshot, red for a kill (`mod_hitmark`)
- Chapter titles and map texts in the new font, and an animated Half-Life logo at game start
- Settings window for the mod's options and new keys, warns about keys already in use (`mod_menu`)

## Movement

- **Sprint:** hold the speed key (Shift), 40 % faster, forward on the ground only (`mod_sprint`)
- **Slide:** duck while sprinting (`mod_slide`)
- **Climb ledges:** jump and hold forward (`mod_mantle`)
- **Lean around corners:** `+lean` with the strafe keys, or `+leanleft` / `+leanright` (`mod_lean`)
- **Walk:** `togglewalk` or `+walk`, now separate from the speed key

The movement variables are server settings. Keys for walking and leaning can be set in the settings window under "Keys".

## Enemies

Smarter soldiers (`mod_smartgrunts`), only when fighting players:
- Take cover that hides the whole body when under fire, low on health or reloading
- Only know where they last saw the player, heard a shot or were hit from, and share it in the squad
- Throw a grenade at hidden players, then move in and search the area
- Work together: one flanks while the others give covering fire
- Do not shoot through squadmates, and aim at the visible part of a leaning player

## Fixes

- The crowbar no longer marks the last wall after hitting a living target
- Damage from the world and `trigger_hurt` is now reported from the player's position
- Compiler warnings in the game DLLs and tools fixed

## For developers

- OpenGL base with GLEW and own shaders as files; `mod_reloadshaders` reloads them while the game runs
- Diagnostics: `mod_glinfo`, `mod_viewinfo`, `mod_gruntdebug`
- All projects moved to toolset v145
- Deathmatch Classic and Ricochet sources removed

# Dino Game for Flipper Zero

A Chrome-style dinosaur jump game for the Flipper Zero.

## Controls

| Button     | Action           |
|------------|------------------|
| **OK / Up**| Jump / Start     |
| **Back**   | Exit             |

## Gameplay

Jump over cacti to survive as long as possible. The game speeds up every 100 points. Your high score is tracked for the session.

### Obstacles
- **Small cactus** — short, easy to clear
- **Tall cactus** — requires a well-timed jump
- **Double cactus** — two cacti side-by-side, wider gap needed

## Building & Installing

### Using ufbt (recommended)

1. Install [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):
   ```
   pip install ufbt
   ```

2. Build the app:
   ```
   cd DinoJump
   ufbt
   ```

3. Install to your Flipper Zero (connected via USB):
   ```
   ufbt install
   ```

The `.fap` file will also be in the `dist/` folder if you want to copy it manually to your Flipper's SD card under `apps/Games/`.

### Using firmware build system (fbt)

Place this folder inside `applications_user/` of the Flipper Zero firmware tree, then:

```
./fbt fap_dino_game
```

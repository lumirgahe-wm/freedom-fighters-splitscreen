# Guide: Freedom Fighters split screen (unofficial mod)

## What you need

- Freedom Fighters from **Steam**, installed. Other versions do not work (the setup checks this and changes nothing).
- Windows 10 or 11.
- For two players: a pad and keyboard and mouse, or two pads (Xbox pads or USB pads).

## Install

1. Download `FreedomFighters-SplitScreen-Setup.exe` from this repository's **Releases** page.
   If you like, check that its SHA-256 matches the one on that page.
2. Open it. The program is not signed, so Windows may say **"Windows protected your PC"**:
   press **"More info"**, then **"Run anyway"**.
3. Choose the **language** (Spanish or English). It is the language of the mod's texts in the game.
4. The setup looks for the game in Steam. If it does not find it, press **Browse** and choose the game folder.
5. Choose how to install:
   - **Install in the Steam game**: you play with Steam's Play button. If Steam verifies the files it removes the mod;
     run the setup again to put it back.
   - **Make a separate copy** (about 640 MB): the Steam game stays as it is. You can make a desktop shortcut and add the
     copy to your Steam library (Steam has to be closed for that).
6. If you like, tick **Copy my normal saved games to the mod** (your normal saves are not changed).
7. Choose the **flag** that replaces the US one: Colombia, Argentina, Spain, Mexico or Peru (or keep the game's).
8. Press **Install**.

To **update** or **repair**, open the new setup and press **Update or repair**.
To **uninstall**, open the setup and press **Uninstall**; it asks whether to keep the split screen saves.

## Play

1. Start the game (Steam's Play button, or the copy's shortcut).
2. In the main menu choose **SPLIT SCREEN**.
3. On that page:
   - **PLAYER 1** and **PLAYER 2**: press to change who uses keyboard and mouse and who uses each pad.
   - **LANGUAGE**: switches the mod's texts between Spanish and English.
   - **CONTINUE**: goes on to the profiles. Make a new one (**NEW**) or load one (**LOAD**).
4. The whole campaign is played with both heroes, each in their half of the screen.

### In the game

- **Down:** when a player goes down, the other can revive them by going to them and pressing the action key.
  It costs one medkit; without one you see "YOU NEED A MEDKIT". There is a time limit, shown on screen.
- **Spectator:** when a partner is lost until the next level, you can watch an ally or move a free camera
  (SPACE on keyboard, R1 on a pad, for the next one).
- **Pause menu → SPLIT SCREEN OPTIONS:**
  - **FRIENDLY FIRE**: whether the players can hurt each other.
  - **MACHINE GUN ZOOM**: whether you keep the zoom of the binoculars or sniper rifle when you get on a fixed machine gun.
  - Each player's look.

## Known issues

- Only the Steam version works.
- With two views the game sometimes crashed while drawing; the mod now skips the broken piece, but the cause is unknown.
  If it crashes, the mod saves a report in the game's `crash` folder.
- The "VIEW MAP" text only shows in player 1's half.
- The flag raised at the end of missions is replaced too, but this has not been seen in the game.
- In full screen the original game spends one CPU core waiting; the mod reduces this.
- The mod's log is `splitscreen.log` in the game folder. Send it when you report a problem.

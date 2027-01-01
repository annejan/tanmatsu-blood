# Changelog

## 0.1.2

- With a Google Stadia controller each trigger fired both ways at once. Now the
  right one fires and the left one is the other way to fire. Other controllers
  work as before.
- Built with tanmatsu-port-kit 0.4.3, which has the repair. Still ESP-IDF
  v6.0.2. In the game itself nothing changed: its files, settings and saved
  games stay as they are.

## 0.1.1

- The game starts at the volume that you set in the launcher. 0.1.0 always
  started at the loudest. If you change the volume with the volume keys, the
  game keeps yours for the next time, in `/blood/volume.txt` on the card. Delete
  that file to go back to the launcher's.
- In the menus a short press of a key or of a gamepad's button, or a click of
  the mouse, is no longer lost while the game draws a picture, and two quick
  presses count as two.
- A key that you tap once more while the game saves or loads no longer acts in
  the game after it: an Enter too many could use an item.
- A film or a page that waits for a key no longer ends by a press that you made
  before it began.
- With Cryptic Passage on the card, the page that asks which game to play works
  with a gamepad too: up, down, A to play, B for the launcher.
- If the game stands still for a minute, the badge restarts and goes back to the
  launcher. 0.1.0 stayed on that picture.
- After a crash or a standstill there is a report in `/blood/crash.txt` on the
  card.

Saved games and settings of 0.1.0 work as they are.

Tested on a PC, and by script on the badge. Not played by hand. Not tested: a real gamepad.

## 0.1.0

The first version.

- Blood and the add-on Cryptic Passage at 37 to 60 frames a second, with music,
  sound, films, saved games and the demos.
- The badge's keyboard, a USB keyboard and a USB mouse.

The data of the game as files that can be changed. This text comes from tools/editable/READ_ME.txt.
Like the ROM, these files must not be shared or committed.

After a change build the game again: cmake --build build/cmake
If something does not fit, the build stops and says in which file and where. Without this folder the game is the original.

  map/areaN_side.tmx      the areas for the tank from the side, with doors, enemies and items: for Tiled (mapeditor.org)
  map/areaN_above.tmx     the bases, seen from above
  map/blocks/*.tmx        the blocks of an area: 2 x 2 tiles each; new ones behind the last one are possible
  map/blocks/*.yaml       which blocks are walls, water, ladders, ...
  map/areas.yaml          colors, graphics and music of the areas
  screens/*.tmx           title, story, menus, ending: for Tiled
  graphics/*.png          all tiles, in exactly these 4 shades of gray; about.txt says what is where
  texts.txt               menus and credits
  enemies.yaml, items.yaml, values.yaml, colors.yaml
  music/*.txt             songs and sound effects, explained at the beginning of each file
  map/pictures, screens/pictures   only for Tiled. After changes of graphics, colors or blocks draw them again:
                          python tools/assets.py redraw

Maps in Tiled
  blocks        The size can only change downwards: 128 blocks wide, up to 128 high, a multiple of 4. A map goes on at
                the opposite side.
  walls         A mark in the corner of a screen: here the camera stops, above the screen, left of it, or both. The rooms
                of the game are what is between them. Marks are only possible in the corners of the 8 x 8 screens.
                Where a mark is, the map itself must be closed (doors are fine). If the player can walk through, or if you
                make a hole there and leave the mark, the picture jumps by a screen, as it does in the original.
  things        Enemies and items. Only the name counts, not the type: copy one and rename it, all names are in
                enemies.yaml and items.yaml. An enemy appears when its place comes near the picture.
  places        "start" is where the area begins, "after the boss" where the tank stands when the boss is gone.
                Doors: "door 12a" leads to "door 12b" and back, in the same area or another one. New ones get a new number.
                There the map needs a block with the property door (map/blocks).

A quick save from before a change shows the old graphics until the next room, and an old map until the next area.

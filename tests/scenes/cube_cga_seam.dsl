# The stone-brick walls belong to one naturally generated 7x7 dungeon.
terrain varied
world seed 1234
start
wait until game.screen == "playing" timeout 7200
view distance 4
fly on
surface address 0 3 1032 4 0 -1.1
wait until stream.surface_ready timeout 1800
cell inspect address 0 3 1032 10
wait until cell.known timeout 1200
assert cell.block == "Stone Bricks"
cell inspect address 4 4093 1032 10
wait until cell.known timeout 1200
assert cell.block == "Stone Bricks"
screenshot
exit 0

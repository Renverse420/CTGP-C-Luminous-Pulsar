LOADER.PUL

The small program that puts the pack's code (CodeR.pul) into the game. The XML writes it to 0x80004000 and makes the
game jump there twice: early at startup, and again once StaticR.rel is linked.

Files
  kamekLoader.cpp, kamekLoader.hpp, mkw.cpp   the sources: Retro Rewind's loader (rr-pulsar, commit 7d90645a) with the
                                              memory use changed on 2026-12-15
  Loader.pul                                  the build in the pack since Beta 71: 3544 bytes,
                                              sha1 f36c05372ee0eeb37bc8d68fe9ae719a4b5af18d
  build_loader.ps1                            builds Loader.pul. The same sources always give the same bytes
  simcheck.ps1 -Pul CodeR.pul                 checks without the game that the loader applies every patch of a CodeR.pul
                                              ("lost 0" on every line; the 15 stray writes of the first call are normal
                                              and go to memory nothing uses)
  original_2024\                              what was in this folder before (Betas 1 to 70 had another build, see Going back)

What changed in 2026-12
  Before: the region's whole part of CodeR.pul (467 KB) stayed in the game's 1.5 MB system heap from the start until
  StaticR.rel was linked, next to the code itself. Once the two took about 920 KB together, the game crashed at startup.
  Now: the part is read into the second memory (MEM2) and given back right away. Only its list of patches (75 KB) waits in
  the system heap. If MEM2 had no room, it would load the old way.

After a change here
  Start the pack on PAL, JPN and USA with .claude\tools\boottest.ps1 -Seconds 200 -Loader <file>, and once with a picture
  (.claude\tools\autotest\run_profile.ps1 -Shots -Loader <file>): the two run with different timing.

Going back
  backup_before_ram_reduction.zip has the loader used until Beta 70 (2916 bytes). It also runs the code of Beta 71.
  Neither the new loader nor that combination has been tried on a real Wii.
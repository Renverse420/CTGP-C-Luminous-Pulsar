LOADER.PUL

The small program that puts the pack's code (CodeR.pul) into the game. The XML writes it to 0x80004000 and makes the
game jump there twice: early at startup, and again once StaticR.rel is linked.

Files
  kamekLoader.cpp, kamekLoader.hpp, mkw.cpp   the sources: Retro Rewind's loader (rr-pulsar, commit 7d90645a) with the
                                              memory use changed on 2026-12-15
  update.cpp                                  the update the game downloaded for itself, if there is one (2026-12-16)
  Loader.pul                                  the build in the pack since Beta 92: 6252 bytes of the 7988 there is room for,
                                              sha1 c1e9e7e0b904fba7126b64935212e9c77e783780
  build_loader.ps1                            builds Loader.pul. The same sources always give the same bytes
  LoaderLauncher.pul                          the launcher's own loader (build_loader.ps1 -Launcher; 2026-12-20): the same sources with PUL_LAUNCHER_LOADER. Started
                                              without Riivolution by the Luminous Launcher (PulsarEngine\Launcher.hpp), the game has its downloaded updates on
                                              the SD card but no Riivolution to read them with: this one reads them through the launcher's SD card functions.
                                              It goes on the card as /LuminousLauncher/Loader.pul, never into the pack: the pack's Loader.pul must stay as it is
  simcheck.ps1 -Pul CodeR.pul                 checks without the game that the loader applies every patch of a CodeR.pul
                                              ("lost 0" on every line; the 15 stray writes of the first call are normal
                                              and go to memory nothing uses)
  original_2024\                              what was in this folder before (Betas 1 to 70 had another build, see Going back)

Updates (since Beta 92)
  The main menu can download a newer beta's files. They go next to the saved data, not into the pack (PulsarEngine\Update\
  UpdateState.hpp has the whole picture). At the start the loader looks there first: if a complete update for this disc is
  there, made for the very beta the pack is (Binaries\Version.txt), it takes the code from it instead of from CodeR.pul.
  If anything about it is wrong, or it has failed to start three times (six if it got as far as the title screen), the
  pack's own code starts as always. What was decided stands at 0x800017E0 (Handoff) for the code.
  The game can't replace this loader: a change to what it reads (UpdateState.hpp, update.cpp) only reaches those who put a
  new pack in place by hand. A beta with another Loader.pul can't be downloaded in the game (announce.ps1 sees to that).

What changed in 2026-12
  Before: the region's whole part of CodeR.pul (467 KB) stayed in the game's 1.5 MB system heap from the start until
  StaticR.rel was linked, next to the code itself. Once the two took about 920 KB together, the game crashed at startup.
  Now: the part is read into the second memory (MEM2) and given back right away. Only its list of patches (75 KB) waits in
  the system heap. If MEM2 had no room, it would load the old way.

After a change here
  Start the pack on all four discs with .claude\tools\boottest.ps1 -Seconds 200 -Loader <file>, and once with a picture
  (.claude\tools\autotest\run_profile.ps1 -Shots -Loader <file>): the two run with different timing. The tests with good
  and broken updates: .claude\tools\newbeta\readme.txt.

Going back
  backup_before_download_button.zip has the loader of Betas 71 to 91 (3544 bytes): with it the pack runs, but can't download.
  backup_before_ram_reduction.zip has the one used until Beta 70 (2916 bytes). It also runs the code of Beta 71.
  None of these has been tried on a real Wii here.
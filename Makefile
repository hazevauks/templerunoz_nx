#---------------------------------------------------------------------------------
# Temple Run: Oz -- Nintendo Switch wrapper (32-bit / AArch32, Unity 5.3 Mono)
#
# Ships NO game code and NO game assets: the game's own APK (the player's
# copy, any name) is read at run time, and its libraries are unpacked from it
# on the first launch.
#
# The build is the android32 runtime's (runtime/runtime.mk: devkitARM +
# libnx32 + mesa32 from portlibs32/); ./build.sh runs it in the toolchain
# container (GitHub Actions: .github/workflows/build.yml). Output:
# templerunoz_nx.nsp, which the launcher NRO carries (launcher/).
#---------------------------------------------------------------------------------
TARGET               := templerunoz_nx
PORT_NPDM_PROGRAM_ID := 0x01000000000010F0
include runtime/runtime.mk

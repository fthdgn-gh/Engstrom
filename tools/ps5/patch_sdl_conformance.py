"""Let SDL_gpu's Vulkan backend take a non-conformant driver on the PS5.

  python3 tools/ps5/patch_sdl_conformance.py <SDL>/src/gpu/vulkan/SDL_gpu_vulkan.c

SDL_gpu ranks out every Vulkan driver whose VkPhysicalDeviceDriverProperties
conformanceVersion.major is 0 (VULKAN_INTERNAL_GetDeviceRank: "if
(!isConformant) return 0;"), and then reports "SDL_HINT_GPU_DRIVER vulkan
unsupported!". The PS5's RADV build (PS5_Vulkan) has not been through
conformance, so on the PS5 (__PROSPERO__) this check is compiled out. Other
platforms keep it. Idempotent: a file already patched is left alone; a file
without the expected check stops the build.
"""
import sys

MARK = "ENGSTROM_PS5_NONCONFORMANT"
OLD = """    if (!isConformant) {
        return 0;
    }
"""
NEW = """    /* ENGSTROM_PS5_NONCONFORMANT: the PS5's RADV build is not conformance-tested;
     * take it anyway there (Engstrom on the PS5). */
#ifndef __PROSPERO__
    if (!isConformant) {
        return 0;
    }
#endif
"""


def main():
    path = sys.argv[1]
    with open(path, encoding="utf-8") as fh:
        text = fh.read()
    if MARK in text:
        print("SDL_gpu conformance check: already patched")
        return
    if text.count(OLD) != 1:
        sys.exit("SDL_gpu conformance check not found as expected in " + path)
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text.replace(OLD, NEW))
    print("SDL_gpu conformance check: compiled out on the PS5")


if __name__ == "__main__":
    main()

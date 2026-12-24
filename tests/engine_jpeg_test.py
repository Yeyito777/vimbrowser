#!/usr/bin/env python3
"""Check which JPEG files the page can draw.

  python3 tests/engine_jpeg_test.py build-ci/Release/vimbrowser

The build has libjpeg-turbo's 8-bit code only. 8-bit files must give the right
colour, and 12-bit and 16-bit files must be refused without hurting the page.
Takes a few seconds.
"""
import argparse
import json
import sys

from engine_harness import launch, until

# 16x16 of rgb(200, 60, 20), written by libjpeg-turbo's own encoder.
DRAWN = {
    "8-bit baseline": (
        "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBgYGBwkIBgcJ"
        "BwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoK"
        "CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wAARCAAQABADASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAA"
        "AAf/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFQEBAQAAAAAAAAAAAAAAAAAACAn/xAAUEQEAAAAAAAAAAAAAAAAA"
        "AAAA/9oADAMBAAIRAxEAPwCBgCepI//Z"
    ),
    "8-bit progressive": (
        "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBgYGBwkIBgcJ"
        "BwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoK"
        "CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wgARCAAQABADASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAA"
        "AAb/xAAVAQEBAAAAAAAAAAAAAAAAAAAHCP/aAAwDAQACEAMQAAABgQT0l//EABQQAQAAAAAAAAAAAAAAAAAAACD/"
        "2gAIAQEAAQUCH//EABQRAQAAAAAAAAAAAAAAAAAAAAD/2gAIAQMBAT8Bf//EABQRAQAAAAAAAAAAAAAAAAAAAAD/"
        "2gAIAQIBAT8Bf//EABQQAQAAAAAAAAAAAAAAAAAAACD/2gAIAQEABj8CH//EABQQAQAAAAAAAAAAAAAAAAAAACD/"
        "2gAIAQEAAT8hH//aAAwDAQACAAMAAAAQA//EABQRAQAAAAAAAAAAAAAAAAAAAAD/2gAIAQMBAT8Qf//EABQRAQAA"
        "AAAAAAAAAAAAAAAAAAD/2gAIAQIBAT8Qf//EABQQAQAAAAAAAAAAAAAAAAAAACD/2gAIAQEAAT8QH//Z"
    ),
}
REFUSED = {
    "12-bit baseline": (
        "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBgYGBwkIBgcJ"
        "BwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoK"
        "CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wQARDAAQABADASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAA"
        "AAv/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFQEBAQAAAAAAAAAAAAAAAAAADA3/xAAUEQEAAAAAAAAAAAAAAAAA"
        "AAAA/9oADAMBAAIRAxEAPwCCmAKLqSg//9k="
    ),
    "12-bit progressive": (
        "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBgYGBwkIBgcJ"
        "BwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoK"
        "CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wgARDAAQABADASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAA"
        "AAr/xAAVAQEBAAAAAAAAAAAAAAAAAAALDP/aAAwDAQACEAMQAAABgpBRdJR//8QAFBABAAAAAAAAAAAAAAAAAAAA"
        "IP/aAAgBAQABBQIf/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAwEBPwF//8QAFBEBAAAAAAAAAAAAAAAAAAAA"
        "AP/aAAgBAgEBPwF//8QAFBABAAAAAAAAAAAAAAAAAAAAIP/aAAgBAQAGPwIf/8QAFBABAAAAAAAAAAAAAAAAAAAA"
        "IP/aAAgBAQABPyEf/9oADAMBAAIAAwAAABAD/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAgBAwEBPxB//8QAFBEB"
        "AAAAAAAAAAAAAAAAAAAAAP/aAAgBAgEBPxB//8QAFBABAAAAAAAAAAAAAAAAAAAAIP/aAAgBAQABPxAf/9k="
    ),
    "16-bit lossless": (
        "/9j/7gAOQWRvYmUAZAAAAAAA/8MAERAAEAAQA1IRAEcRAEIRAP/EABUAAQEAAAAAAAAAAAAAAAAAAAAP/9oADANS"
        "AEcAQgABAACkAE7/AOJ/4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
        "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/9k="
    ),
}

DRAW = r"""(files => {
  window.pixels = {};
  for (const [name, data] of Object.entries(files)) {
    const image = new Image();
    // A refused file may still report its size and "load", so look at pixels.
    image.onload = image.onerror = () => {
      const ctx = new OffscreenCanvas(16, 16).getContext("2d");
      try { ctx.drawImage(image, 0, 0); } catch (e) {}  // Broken images throw.
      pixels[name] = [...ctx.getImageData(8, 8, 1, 1).data];
    };
    image.src = "data:image/jpeg;base64," + data;
  }
})"""


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    args = parser.parse_args()
    files = DRAWN | REFUSED
    failed = 0
    with launch(args.binary, url="about:blank", debugging=False) as b:
        tab = b.json("tabs")["active_tabid"]

        def draw(names):
            chosen = json.dumps({name: files[name] for name in names})
            b.js(tab, f"{DRAW}({chosen})")

            def finished():
                pixels = json.loads(b.js(tab, "JSON.stringify(window.pixels)"))
                return pixels if len(pixels) == len(names) else None
            return until(finished, "the images to finish")

        pixels = draw(files)
        # Once more, after the refused files, in the same process.
        again = draw(DRAWN)
        for name in files:
            for seen in [pixels[name]] + ([again[name]] if name in DRAWN else []):
                if name in DRAWN:
                    ok = all(abs(a - e) <= 6 for a, e in zip(seen, (200, 60, 20, 255)))
                else:
                    ok = seen == [0, 0, 0, 0]
                failed += not ok
                print("PASS" if ok else "FAIL", name, "" if ok else seen, flush=True)
    print(f"{failed} failed" if failed else "all JPEG checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

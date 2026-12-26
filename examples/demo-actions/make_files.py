"""Make the picture of the blast: a soft round light. Run it in this folder: python make_files.py"""
from PIL import Image

SIZE = 64


def main() -> None:
    image = Image.new("RGBA", (SIZE, SIZE))
    middle = (SIZE - 1) / 2
    for y in range(SIZE):
        for x in range(SIZE):
            far = min(1.0, (((x - middle) ** 2 + (y - middle) ** 2) ** 0.5) / middle)
            light = (1.0 - far) ** 1.5
            image.putpixel((x, y), (255, int(120 + 135 * light), int(40 + 180 * light * light), int(255 * light)))
    image.save("texture/blast.png")


if __name__ == "__main__":
    main()

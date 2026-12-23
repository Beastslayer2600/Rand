# Paints the shopfront signs into one sheet: 16 boards, all invented businesses.
#   py Scripts/make_signs.py <output.png>
import random
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H, ROWS = 1024, 2048, 16
FONTS = "C:/Windows/Fonts/"
BOARDS = [  # text, font, board, letters, small line
    ("MAMA THEMBI'S HAIR", "impact.ttf", (214, 52, 40), (255, 236, 120), "braids  weaves  fade"),
    ("JOZI CELL REPAIRS", "ariblk.ttf", (18, 74, 160), (255, 255, 255), "screens  airtime  unlock"),
    ("KASI KITCHEN", "comicbd.ttf", (244, 190, 32), (170, 24, 20), "pap  vleis  kota"),
    ("MARSHALL ST. BUTCHERY", "georgiab.ttf", (240, 236, 224), (150, 20, 24), "beef  boerewors  mogodu"),
    ("GOLDEN REEF PAWN", "impact.ttf", (24, 24, 26), (232, 178, 52), "we buy gold"),
    ("EZWENI FUNERALS", "georgiab.ttf", (32, 22, 62), (236, 226, 196), "dignity from R99 a month"),
    ("BRA SOLLY'S TAVERN", "impact.ttf", (22, 104, 58), (250, 240, 200), "cold beer  pool  soccer"),
    ("CITY LAW CHAMBERS", "georgiab.ttf", (58, 50, 44), (224, 204, 150), "commissioner of oaths"),
    ("THE BLANKET SHOP", "trebucbd.ttf", (150, 72, 24), (255, 244, 214), "lay-by welcome"),
    ("FRESH FRUIT & VEG", "comicbd.ttf", (56, 142, 48), (255, 255, 255), "bananas  cabbage  tomatoes"),
    ("UBUNTU PHARMACY", "arialbd.ttf", (244, 246, 246), (20, 128, 92), "clinic  scripts  advice"),
    ("RAND INTERNET CAFE", "ariblk.ttf", (90, 28, 120), (255, 226, 60), "print  scan  CVs"),
    ("SPAZA 24", "impact.ttf", (232, 96, 24), (255, 255, 255), "bread  milk  electricity"),
    ("NKOSI TAILORS", "georgiab.ttf", (16, 40, 70), (238, 232, 214), "suits  alterations  uniforms"),
    ("TWO BROTHERS HARDWARE", "arialbd.ttf", (248, 210, 40), (24, 24, 24), "keys cut  paint  plumbing"),
    ("TO LET", "arialbd.ttf", (226, 222, 210), (170, 30, 30), "offices  storage  apply at guard"),
]


def main(out):
    rng = random.Random(7)
    sheet = Image.new("RGB", (W, H))
    h = H // ROWS
    for i, (text, font, board, ink, small) in enumerate(BOARDS):
        row = Image.new("RGB", (W, h), board)
        d = ImageDraw.Draw(row)
        size = 80
        while True:
            f = ImageFont.truetype(FONTS + font, size)
            box = d.textbbox((0, 0), text, font=f)
            if box[2] - box[0] < W * 0.9:
                break
            size -= 2
        d.text((W / 2 - (box[2] + box[0]) / 2, 43 - (box[1] + box[3]) / 2), text, font=f, fill=ink)
        s = ImageFont.truetype(FONTS + "trebucbd.ttf", 25)
        box = d.textbbox((0, 0), small, font=s)
        d.text((W / 2 - box[2] / 2, 90), small, font=s, fill=ink)
        d.rectangle((3, 3, W - 4, h - 4), outline=tuple(int(c * 0.6) for c in board), width=3)
        # Years of sun, rain and dust.
        wear = Image.new("L", (W, h), 0)
        w = ImageDraw.Draw(wear)
        for _ in range(60):
            x, y = rng.randrange(W), rng.randrange(h)
            w.line((x, y, x + rng.randint(-4, 4), y + rng.randint(10, 80)), fill=rng.randint(20, 90), width=rng.randint(1, 6))
        for _ in range(26):
            x, y, r = rng.randrange(W), rng.choice([rng.randrange(h), h - 6, 4]), rng.randint(2, 12)
            w.ellipse((x - r, y - r / 2, x + r, y + r / 2), fill=rng.randint(60, 150))
        row = Image.composite(Image.new("RGB", (W, h), (96, 78, 60)), row, wear.filter(ImageFilter.GaussianBlur(2.2)))
        sheet.paste(row, (0, i * h))
    sheet.save(out)


main(sys.argv[1])

from PIL import Image

WIDTH  = 128
HEIGHT = 32
PAGES  = HEIGHT // 8  # 4

# 读取图像
img = Image.open("HandlePressButton.jpg").convert("1")  # 转为1bit黑白
img = img.resize((WIDTH, HEIGHT))

pixels = img.load()

buf = [0] * (WIDTH * PAGES)

for page in range(PAGES):
    for x in range(WIDTH):
        byte = 0
        for bit in range(8):
            y = page * 8 + bit
            if pixels[x, y]:     # 白色像素
                byte |= (1 << bit)
        buf[page * WIDTH + x] = byte

# 输出为 C 数组
print("uint8_t buf[{}] = {{".format(WIDTH * PAGES))
for i, b in enumerate(buf):
    if i % 16 == 0:
        print("\n    ", end="")
    print("0x{:02X}, ".format(b), end="")
print("\n};")

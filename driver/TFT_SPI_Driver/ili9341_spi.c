#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/gpio/consumer.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/spi/spi.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#define ILI9341_WIDTH 240
#define ILI9341_HEIGHT 320

#define ILI9341_CMD_SWRESET 0x01
#define ILI9341_CMD_SLPOUT 0x11
#define ILI9341_CMD_DISPON 0x29
#define ILI9341_CMD_CASET 0x2A
#define ILI9341_CMD_PASET 0x2B
#define ILI9341_CMD_RAMWR 0x2C
#define ILI9341_CMD_MADCTL 0x36
#define ILI9341_CMD_PIXFMT 0x3A

#define ILI9341_MAX_TEXT_LEN 64

#define ILI9341_IOC_MAGIC 'i'
#define ILI9341_IOC_RESET      _IO(ILI9341_IOC_MAGIC, 1)
#define ILI9341_IOC_INIT       _IO(ILI9341_IOC_MAGIC, 2)
#define ILI9341_IOC_FILL       _IOW(ILI9341_IOC_MAGIC, 3, struct ili9341_fill)
#define ILI9341_IOC_DRAW_PIXEL _IOW(ILI9341_IOC_MAGIC, 4, struct ili9341_pixel)
#define ILI9341_IOC_DRAW_TEXT  _IOW(ILI9341_IOC_MAGIC, 5, struct ili9341_text)
#define ILI9341_IOC_DRAW_AREA  _IOW(ILI9341_IOC_MAGIC, 6, struct ili9341_area)

struct ili9341_fill { uint16_t color; };
struct ili9341_pixel { uint16_t x; uint16_t y; uint16_t color; };
struct ili9341_text {
    uint16_t x; uint16_t y; uint16_t color; uint16_t bg_color;
    uint8_t scale; char text[ILI9341_MAX_TEXT_LEN];
};

struct ili9341_area {
    uint16_t x1;
    uint16_t y1;
    uint16_t x2;
    uint16_t y2;
    uint16_t *pixels;
};

struct ili9341_dev {
    struct spi_device *spi;
    struct gpio_desc *dc;
    struct gpio_desc *reset;
    struct miscdevice miscdev;
    struct mutex lock;
};

static int ili9341_write(struct ili9341_dev *dev, bool is_data, const u8 *buf, size_t len)
{
    if (!buf || !len) return 0;
    gpiod_set_value_cansleep(dev->dc, is_data ? 1 : 0);
    return spi_write(dev->spi, buf, len);
}

static int ili9341_cmd(struct ili9341_dev *dev, u8 cmd) { return ili9341_write(dev, false, &cmd, 1); }
static int ili9341_data(struct ili9341_dev *dev, const u8 *data, size_t len) { return ili9341_write(dev, true, data, len); }
static int ili9341_cmd_data(struct ili9341_dev *dev, u8 cmd, const u8 *data, size_t len)
{
    int ret = ili9341_cmd(dev, cmd);
    if (ret || !len) return ret;
    return ili9341_data(dev, data, len);
}

static int ili9341_hw_reset(struct ili9341_dev *dev)
{
    if (!dev->reset) return 0;
    gpiod_set_value_cansleep(dev->reset, 1);
    msleep(10);
    gpiod_set_value_cansleep(dev->reset, 0);
    msleep(10);
    gpiod_set_value_cansleep(dev->reset, 1);
    msleep(120);
    return 0;
}

static int ili9341_set_window(struct ili9341_dev *dev, u16 x0, u16 y0, u16 x1, u16 y1)
{
    u8 data[4];
    int ret;

    data[0] = x0 >> 8; data[1] = x0 & 0xFF;
    data[2] = x1 >> 8; data[3] = x1 & 0xFF;
    ret = ili9341_cmd_data(dev, ILI9341_CMD_CASET, data, sizeof(data));
    if (ret) return ret;

    data[0] = y0 >> 8; data[1] = y0 & 0xFF;
    data[2] = y1 >> 8; data[3] = y1 & 0xFF;
    ret = ili9341_cmd_data(dev, ILI9341_CMD_PASET, data, sizeof(data));
    if (ret) return ret;

    return ili9341_cmd(dev, ILI9341_CMD_RAMWR);
}

static int ili9341_push_color(struct ili9341_dev *dev, u16 color, u32 count)
{
    u8 *buf;
    u32 i;
    int ret = 0;
    u32 pixels_per_chunk = 128;
    u16 spi_color; /* Khai báo chuẩn C90 ở đầu hàm */

    spi_color = (color >> 8) | (color << 8);

    buf = kmalloc(pixels_per_chunk * 2, GFP_KERNEL);
    if (!buf) return -ENOMEM;

    for (i = 0; i < pixels_per_chunk; i++) {
        buf[i * 2] = spi_color >> 8;
        buf[i * 2 + 1] = spi_color & 0xFF;
    }

    while (count) {
        u32 chunk = min(count, pixels_per_chunk);
        ret = ili9341_data(dev, buf, chunk * 2);
        if (ret) break;
        count -= chunk;
    }

    kfree(buf);
    return ret;
}

static int ili9341_draw_pixel(struct ili9341_dev *dev, u16 x, u16 y, u16 color)
{
    u8 pix[2];
    int ret;
    u16 spi_color; /* Khai báo chuẩn C90 ở đầu hàm */

    if (x >= ILI9341_WIDTH || y >= ILI9341_HEIGHT) return -EINVAL;

    ret = ili9341_set_window(dev, x, y, x, y);
    if (ret) return ret;

    spi_color = (color >> 8) | (color << 8);
    pix[0] = spi_color >> 8;
    pix[1] = spi_color & 0xFF;
    return ili9341_data(dev, pix, sizeof(pix));
}

static const u8 font5x7[96][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x4F, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7F, 0x14, 0x7F, 0x14},
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62}, {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00},
    {0x00, 0x1C, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1C, 0x00}, {0x14, 0x08, 0x3E, 0x08, 0x14}, {0x08, 0x08, 0x3E, 0x08, 0x08},
    {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4B, 0x31},
    {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1E}, {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00},
    {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14}, {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06},
    {0x32, 0x49, 0x79, 0x41, 0x3E}, {0x7E, 0x11, 0x11, 0x11, 0x7E}, {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22},
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41}, {0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A},
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, {0x00, 0x41, 0x7F, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41},
    {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x04, 0x08, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E},
    {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E}, {0x7F, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31},
    {0x01, 0x01, 0x7F, 0x01, 0x01}, {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}, {0x00, 0x7F, 0x41, 0x41, 0x00},
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x7F, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04}, {0x40, 0x40, 0x40, 0x40, 0x40},
    {0x00, 0x01, 0x02, 0x04, 0x00}, {0x20, 0x54, 0x54, 0x54, 0x78}, {0x7F, 0x48, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x20},
    {0x38, 0x44, 0x44, 0x48, 0x7F}, {0x38, 0x54, 0x54, 0x54, 0x18}, {0x08, 0x7E, 0x09, 0x01, 0x02}, {0x18, 0xA4, 0xA4, 0xA4, 0x7C},
    {0x7F, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7D, 0x40, 0x00}, {0x20, 0x40, 0x44, 0x3D, 0x00}, {0x7F, 0x10, 0x28, 0x44, 0x00},
    {0x00, 0x41, 0x7F, 0x40, 0x00}, {0x7C, 0x04, 0x18, 0x04, 0x78}, {0x7C, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38},
    {0x7C, 0x14, 0x14, 0x14, 0x08}, {0x08, 0x14, 0x14, 0x18, 0x7C}, {0x7C, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x20},
    {0x04, 0x3F, 0x44, 0x40, 0x20}, {0x3C, 0x40, 0x40, 0x20, 0x7C}, {0x1C, 0x20, 0x40, 0x20, 0x1C}, {0x3C, 0x40, 0x30, 0x40, 0x3C},
    {0x44, 0x28, 0x10, 0x28, 0x44}, {0x1C, 0xA0, 0xA0, 0xA0, 0x7C}, {0x44, 0x64, 0x54, 0x4C, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00},
    {0x00, 0x00, 0x7F, 0x00, 0x00}, {0x00, 0x41, 0x36, 0x08, 0x00}, {0x10, 0x08, 0x10, 0x08, 0x10}
};

static int ili9341_draw_char(struct ili9341_dev *dev, u16 x, u16 y, char c, u16 fg, u16 bg, u8 scale)
{
    int col, row, sx, sy;
    int ret;
    const u8 *glyph;

    if (scale == 0) scale = 1;
    if (c < 32 || c > 126) return 0;
    
    glyph = font5x7[c - 32];

    for (col = 0; col < 5; col++) {
        for (row = 0; row < 7; row++) {
            u16 color = (glyph[col] & (1 << row)) ? fg : bg;
            for (sx = 0; sx < scale; sx++) {
                for (sy = 0; sy < scale; sy++) {
                    u16 px = x + col * scale + sx;
                    u16 py = y + row * scale + sy;
                    if (px >= ILI9341_WIDTH || py >= ILI9341_HEIGHT) continue;
                    ret = ili9341_draw_pixel(dev, px, py, color);
                    if (ret) return ret;
                }
            }
        }
    }
    return 0;
}

static int ili9341_draw_text(struct ili9341_dev *dev, const struct ili9341_text *txt)
{
    u16 x = txt->x; u16 y = txt->y;
    u8 scale = txt->scale ? txt->scale : 1;
    size_t i, len = strnlen(txt->text, ILI9341_MAX_TEXT_LEN);
    int ret;

    for (i = 0; i < len; i++) {
        ret = ili9341_draw_char(dev, x, y, txt->text[i], txt->color, txt->bg_color, scale);
        if (ret) return ret;
        x += (5 + 1) * scale;
        if (x >= ILI9341_WIDTH) break;
    }
    return 0;
}

static int ili9341_init_panel(struct ili9341_dev *dev)
{
    int ret;
    u8 data;

    ret = ili9341_hw_reset(dev);
    if (ret) return ret;

    ret = ili9341_cmd(dev, ILI9341_CMD_SWRESET);
    if (ret) return ret;
    msleep(120);

    ret = ili9341_cmd(dev, ILI9341_CMD_SLPOUT);
    if (ret) return ret;
    msleep(120);

    data = 0x55;
    ret = ili9341_cmd_data(dev, ILI9341_CMD_PIXFMT, &data, 1);
    if (ret) return ret;

    data = 0x00;
    ret = ili9341_cmd_data(dev, ILI9341_CMD_MADCTL, &data, 1);
    if (ret) return ret;

    ret = ili9341_cmd(dev, ILI9341_CMD_DISPON);
    if (ret) return ret;
    msleep(20);

    return 0;
}

static int ili9341_open(struct inode *inode, struct file *file)
{
    struct miscdevice *misc = file->private_data;
    struct ili9341_dev *dev = container_of(misc, struct ili9341_dev, miscdev);
    file->private_data = dev;
    return 0;
}

static long ili9341_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct ili9341_dev *dev = file->private_data;
    int ret = 0;

    mutex_lock(&dev->lock);

    switch (cmd) {
    case ILI9341_IOC_RESET:
        ret = ili9341_hw_reset(dev);
        break;
    case ILI9341_IOC_INIT:
        ret = ili9341_init_panel(dev);
        break;
    case ILI9341_IOC_FILL: {
        struct ili9341_fill fill;
        if (copy_from_user(&fill, (void __user *)arg, sizeof(fill))) { ret = -EFAULT; break; }
        ret = ili9341_set_window(dev, 0, 0, ILI9341_WIDTH - 1, ILI9341_HEIGHT - 1);
        if (!ret) ret = ili9341_push_color(dev, fill.color, ILI9341_WIDTH * ILI9341_HEIGHT);
        break;
    }
    case ILI9341_IOC_DRAW_PIXEL: {
        struct ili9341_pixel px;
        if (copy_from_user(&px, (void __user *)arg, sizeof(px))) { ret = -EFAULT; break; }
        ret = ili9341_draw_pixel(dev, px.x, px.y, px.color);
        break;
    }
    case ILI9341_IOC_DRAW_TEXT: {
        struct ili9341_text text;
        if (copy_from_user(&text, (void __user *)arg, sizeof(text))) { ret = -EFAULT; break; }
        text.text[ILI9341_MAX_TEXT_LEN - 1] = '\0';
        ret = ili9341_draw_text(dev, &text);
        break;
    }
    case ILI9341_IOC_DRAW_AREA: {
        struct ili9341_area area;
        u32 num_pixels, buf_size;
        u8 *kbuf;

        if (copy_from_user(&area, (void __user *)arg, sizeof(area))) { ret = -EFAULT; break; }

        if (area.x1 > area.x2 || area.y1 > area.y2 || area.x2 >= ILI9341_WIDTH || area.y2 >= ILI9341_HEIGHT) {
            ret = -EINVAL; break;
        }

        num_pixels = (area.x2 - area.x1 + 1) * (area.y2 - area.y1 + 1);
        buf_size = num_pixels * sizeof(u16);

        kbuf = vmalloc(buf_size);
        if (!kbuf) { ret = -ENOMEM; break; }

        if (copy_from_user(kbuf, (void __user *)area.pixels, buf_size)) {
            vfree(kbuf); ret = -EFAULT; break;
        }

        ret = ili9341_set_window(dev, area.x1, area.y1, area.x2, area.y2);
        if (!ret) {
            ret = ili9341_data(dev, kbuf, buf_size);
        }

        vfree(kbuf);
        break;
    }
    default:
        ret = -ENOTTY;
        break;
    }

    mutex_unlock(&dev->lock);
    return ret;
}

static const struct file_operations ili9341_fops = {
    .owner = THIS_MODULE,
    .open = ili9341_open,
    .unlocked_ioctl = ili9341_ioctl,
};

static int ili9341_probe(struct spi_device *spi)
{
    struct ili9341_dev *dev;
    int ret;

    dev = devm_kzalloc(&spi->dev, sizeof(*dev), GFP_KERNEL);
    if (!dev) return -ENOMEM;

    dev->spi = spi;
    mutex_init(&dev->lock);

    dev->dc = devm_gpiod_get(&spi->dev, "dc", GPIOD_OUT_LOW);
    if (IS_ERR(dev->dc)) return dev_err_probe(&spi->dev, PTR_ERR(dev->dc), "failed to get dc gpio\n");

    dev->reset = devm_gpiod_get_optional(&spi->dev, "reset", GPIOD_OUT_HIGH);
    if (IS_ERR(dev->reset)) return dev_err_probe(&spi->dev, PTR_ERR(dev->reset), "failed to get reset gpio\n");

    spi->mode = SPI_MODE_0;
    spi->bits_per_word = 8;
    ret = spi_setup(spi);
    if (ret) return dev_err_probe(&spi->dev, ret, "spi_setup failed\n");

    ret = ili9341_init_panel(dev);
    if (ret) {
        dev_err(&spi->dev, "Loi: Khong the khoi tao man hinh ILI9341\n");
        return ret;
    }

    dev->miscdev.minor = MISC_DYNAMIC_MINOR;
    dev->miscdev.name = "ili9341";
    dev->miscdev.fops = &ili9341_fops;

    ret = misc_register(&dev->miscdev);
    if (ret) return dev_err_probe(&spi->dev, ret, "failed to register /dev/ili9341\n");

    spi_set_drvdata(spi, dev);
    dev_info(&spi->dev, "ILI9341 SPI driver loaded and Panel Initialized!\n");

    return 0;
}

static int ili9341_remove(struct spi_device *spi)
{
    struct ili9341_dev *dev = spi_get_drvdata(spi);
    misc_deregister(&dev->miscdev);
    return 0;
}

static const struct of_device_id ili9341_of_match[] = {
    { .compatible = "tft,ili9341-spi" },
    {}
};
MODULE_DEVICE_TABLE(of, ili9341_of_match);

static const struct spi_device_id ili9341_ids[] = {
    { "ili9341-spi", 0 },
    { "ili9341", 0 },
    {}
};
MODULE_DEVICE_TABLE(spi, ili9341_ids);

static struct spi_driver ili9341_driver = {
    .driver = {
        .name = "ili9341_spi",
        .of_match_table = ili9341_of_match,
    },
    .probe = ili9341_probe,
    .remove = ili9341_remove,
    .id_table = ili9341_ids,
};
module_spi_driver(ili9341_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Chu Ha Nam");
MODULE_DESCRIPTION("LVGL Optimized SPI driver for ILI9341 TFT LCD");
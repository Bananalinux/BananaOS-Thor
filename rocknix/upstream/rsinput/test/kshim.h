/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Just enough of the kernel's API for rsinput.c to build as a userspace program, so its
 * serdev receive path can be fed byte streams on a PC (rsinput-test.c). Force-included
 * (-include kshim.h); the driver's own #include <linux/...> lines resolve to empty files.
 * The input, serdev and device calls the test watches are defined in rsinput-test.c.
 */
#ifndef KSHIM_H
#define KSHIM_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

/* Basic helpers */
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BIT(n) (1UL << (n))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define __set_bit(nr, addr) ((addr)[0] |= BIT(nr))
#define bitmap_xor(dst, a, b, n) (*(dst) = (*(a) ^ *(b)) & ((n) >= 64 ? ~0UL : BIT(n) - 1))
#define for_each_set_bit(bit, addr, size) \
    for ((bit) = 0; (bit) < (int)(size); (bit)++) if ((*(addr) >> (bit)) & 1)
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define PTR_ERR(p) ((long)(intptr_t)(p))
#define GFP_KERNEL 0
#define GPIOD_OUT_HIGH 1

/* Module boilerplate */
#define module_param(name, type, perm)
#define MODULE_LICENSE(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_AUTHOR(x)
#define MODULE_DEVICE_TABLE(type, name)
#define module_serdev_device_driver(drv) \
    void *kshim_driver_ref __attribute__((unused)) = &(drv)

/* Devices */
struct device { void *drvdata; };
struct device_attribute { int unused; };
struct dev_pm_ops { int (*suspend)(struct device *); int (*resume)(struct device *); };
#define DEFINE_SIMPLE_DEV_PM_OPS(name, s, r) const struct dev_pm_ops name = { s, r }
#define pm_sleep_ptr(p) (p)
#define DEVICE_ATTR_RW(name) \
    void *kshim_attr_##name[] __attribute__((unused)) = { (void *)name##_show, (void *)name##_store }
struct of_device_id { const char *compatible; };
struct regulator;
struct gpio_desc;
struct platform_device;

static inline void *dev_get_drvdata(struct device *dev) { return dev->drvdata; }
static inline void *devm_kzalloc(struct device *dev, size_t n, int gfp) { (void)dev; (void)gfp; return calloc(1, n); }
static inline bool device_property_present(struct device *dev, const char *p) { (void)dev; (void)p; return false; }
static inline int device_property_read_u32(struct device *dev, const char *p, u32 *v) { (void)dev; (void)p; (void)v; return -EINVAL; }
static inline int device_property_read_string(struct device *dev, const char *p, const char **v) { (void)dev; (void)p; (void)v; return -EINVAL; }
static inline struct regulator *devm_regulator_get(struct device *dev, const char *id) { (void)dev; (void)id; return (struct regulator *)1; }
static inline int regulator_enable(struct regulator *r) { (void)r; return 0; }
static inline int regulator_disable(struct regulator *r) { (void)r; return 0; }
static inline struct gpio_desc *devm_gpiod_get_optional(struct device *dev, const char *id, int f) { (void)dev; (void)id; (void)f; return NULL; }
static inline void gpiod_set_value_cansleep(struct gpio_desc *g, int v) { (void)g; (void)v; }
static inline void msleep(unsigned int ms) { (void)ms; }
static inline int kstrtobool(const char *s, bool *res) { *res = s[0] == '1' || s[0] == 'y' || s[0] == 'Y'; return 0; }

/* Logging: counted by message (rsinput-test.c), printed when RSINPUT_TEST_VERBOSE is set */
void kshim_log(const char *level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#define dev_info(dev, ...) kshim_log("info", __VA_ARGS__)
#define dev_warn(dev, ...) kshim_log("warn", __VA_ARGS__)
#define dev_warn_ratelimited(dev, ...) kshim_log("warn", __VA_ARGS__)
#define dev_err(dev, ...) kshim_log("err", __VA_ARGS__)
#define dev_dbg(dev, ...) kshim_log("dbg", __VA_ARGS__)
#define pr_err(...) kshim_log("err", __VA_ARGS__)
#define dev_err_probe(dev, err, ...) (kshim_log("err", __VA_ARGS__), (err))

/* Locking: a mutex that must not be taken twice, and must be free whenever rx returns */
struct mutex { int init; int held; };
void mutex_init(struct mutex *m);
void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);

/* serdev */
struct serdev_device;
struct serdev_device_ops { size_t (*receive_buf)(struct serdev_device *, const u8 *, size_t); };
struct serdev_device { struct device dev; const struct serdev_device_ops *ops; };
struct serdev_device_driver {
    int (*probe)(struct serdev_device *);
    void (*remove)(struct serdev_device *);
    struct { const char *name; const struct of_device_id *of_match_table; const struct dev_pm_ops *pm; } driver;
};
static inline void *serdev_device_get_drvdata(const struct serdev_device *s) { return s->dev.drvdata; }
static inline void serdev_device_set_drvdata(struct serdev_device *s, void *d) { s->dev.drvdata = d; }
static inline int serdev_device_open(struct serdev_device *s) { (void)s; return 0; }
static inline void serdev_device_close(struct serdev_device *s) { (void)s; }
static inline int serdev_device_set_baudrate(struct serdev_device *s, unsigned int b) { (void)s; return (int)b; }
static inline void serdev_device_set_flow_control(struct serdev_device *s, bool f) { (void)s; (void)f; }
static inline void serdev_device_set_client_ops(struct serdev_device *s, const struct serdev_device_ops *o) { s->ops = o; }
static inline int serdev_device_write_buf(struct serdev_device *s, const u8 *b, size_t n) { (void)s; (void)b; return (int)n; }

/* input */
#define EV_KEY 0x01
#define EV_ABS 0x03
#define EV_FF 0x15
#define FF_PERIODIC 0x51
#define ABS_X 0x00
#define ABS_Y 0x01
#define ABS_Z 0x02
#define ABS_RX 0x03
#define ABS_RY 0x04
#define ABS_RZ 0x05
#define ABS_CNT 0x40
#define BTN_SOUTH 0x130
#define BTN_EAST 0x131
#define BTN_NORTH 0x133
#define BTN_WEST 0x134
#define BTN_TL 0x136
#define BTN_TR 0x137
#define BTN_SELECT 0x13a
#define BTN_START 0x13b
#define BTN_MODE 0x13c
#define BTN_THUMBL 0x13d
#define BTN_THUMBR 0x13e
#define BTN_BACK 0x116
#define BTN_DPAD_UP 0x220
#define BTN_DPAD_DOWN 0x221
#define BTN_DPAD_LEFT 0x222
#define BTN_DPAD_RIGHT 0x223
struct ff_effect { int unused; };
struct input_dev;
struct ff_device {
    int (*upload)(struct input_dev *, struct ff_effect *, struct ff_effect *);
    int (*playback)(struct input_dev *, int, int);
};
struct input_dev {
    const char *name;
    const char *phys;
    struct { u16 bustype, vendor, product, version; } id;
    unsigned long evbit[1];
    struct ff_device *ff;
};
struct input_dev *devm_input_allocate_device(struct device *dev);
int input_register_device(struct input_dev *in);
void input_unregister_device(struct input_dev *in);
int input_ff_create(struct input_dev *in, unsigned int n);
void input_set_capability(struct input_dev *in, unsigned int type, unsigned int code);
void input_set_abs_params(struct input_dev *in, unsigned int axis, int min, int max, int fuzz, int flat);
void input_report_key(struct input_dev *in, unsigned int code, int value);
void input_report_abs(struct input_dev *in, unsigned int code, int value);
void input_sync(struct input_dev *in);

#endif

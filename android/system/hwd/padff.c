/* padff.h: the virtual pad's force-feedback effects passed to the real pad */
#include "padff.h"

#include <errno.h>
#include <string.h>

void padff_init(struct padff *f, const struct padff_ops *ops, void *ctx)
{
    for (int i = 0; i < PADFF_MAX; i++)
        f->real[i] = -1;
    f->ops = *ops;
    f->ctx = ctx;
}

int padff_upload(struct padff *f, const struct ff_effect *e)
{
    struct ff_effect r;
    int v = e->id, rc;
    if (v < 0 || v >= PADFF_MAX)
        return -EINVAL;
    r = *e;
    r.id = (short)f->real[v];   /* an update of an effect the real pad has, or -1: a new one */
    rc = f->ops.upload(f->ctx, &r);
    if (rc)
        return rc;
    f->real[v] = r.id;
    return 0;
}

int padff_erase(struct padff *f, int v)
{
    int rc;
    if (v < 0 || v >= PADFF_MAX)
        return -EINVAL;
    if (f->real[v] < 0)
        return 0;   /* never reached the real pad (its upload failed): nothing to erase */
    rc = f->ops.erase(f->ctx, f->real[v]);
    f->real[v] = -1;   /* gone from the virtual pad whatever the real one said */
    return rc;
}

void padff_event(struct padff *f, int code, int value)
{
    if (code == FF_GAIN || code == FF_AUTOCENTER) {   /* the device's own settings, passed as they are */
        f->ops.event(f->ctx, code, value);
        return;
    }
    if (code >= 0 && code < PADFF_MAX && f->real[code] >= 0)
        f->ops.event(f->ctx, f->real[code], value);
}

void padff_clear(struct padff *f)
{
    for (int i = 0; i < PADFF_MAX; i++)
        if (f->real[i] >= 0) {
            f->ops.erase(f->ctx, f->real[i]);
            f->real[i] = -1;
        }
}

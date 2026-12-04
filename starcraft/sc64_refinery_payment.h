/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_REFINERY_PAYMENT_H
#define SC64_REFINERY_PAYMENT_H

/* Refinery has no level-based job. Persist the player payment in its existing
 * building row, with zero representing a legacy or scripted foundation. */
enum { PAID_REFINERY = 1 };

static int
refinery_payment_valid(int type, int level)
{
    return type != B_REFINERY || !level || level == PAID_REFINERY;
}

/* Authored removal and older readers can leave a receipt on a retired
 * foundation. Discard it before the restored actor is actionable. */
static void
refinery_payment_reconcile(Building *q)
{
    if (q->type == B_REFINERY && (!q->alive || q->owner != SIDE || !q->under_construction))
        q->level = 0;
}

#endif

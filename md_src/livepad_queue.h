#ifndef LIVEPAD_QUEUE_H
#define LIVEPAD_QUEUE_H

/* Three independent modulo-four press counters packed into six bits.  The
 * producer advances a counter on each physical press edge.  A slower consumer
 * advances its matching counter once per game tick and recreates one press.
 * Unlike a one-bit toggle, two presses between ticks do not cancel out. */
#define LIVEPAD_QUEUE_MASK 0x3fu
#define LIVEPAD_MAILBOX_TAG 0x4000u
#define LIVEPAD_MAILBOX_TAG_MASK 0xc000u

static inline unsigned livepad_queue_add(unsigned counters, unsigned pressed)
{
    unsigned button;
    counters &= LIVEPAD_QUEUE_MASK;
    for (button = 0; button < 3u; button++) {
        unsigned shift, count;
        if (!(pressed & (1u << button))) continue;
        shift = button * 2u;
        count = ((counters >> shift) + 1u) & 3u;
        counters = (counters & ~(3u << shift)) | (count << shift);
    }
    return counters;
}

static inline unsigned livepad_queue_take(unsigned counters, unsigned *seen)
{
    unsigned button, edges = 0u, consumed = *seen & LIVEPAD_QUEUE_MASK;
    counters &= LIVEPAD_QUEUE_MASK;
    for (button = 0; button < 3u; button++) {
        unsigned shift = button * 2u;
        unsigned wanted = (counters >> shift) & 3u;
        unsigned have = (consumed >> shift) & 3u;
        if (wanted == have) continue;
        edges |= 1u << button;
        have = (have + 1u) & 3u;
        consumed = (consumed & ~(3u << shift)) | (have << shift);
    }
    *seen = consumed;
    return edges;
}

#endif

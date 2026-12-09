#include <assert.h>
#include <stdio.h>
#include "../../md_src/livepad_queue.h"

int main(void)
{
    unsigned posted = 0u, seen = 0u;

    /* Existing renderer/status messages must never be accepted as pad posts. */
    assert((0xBAD1u & LIVEPAD_MAILBOX_TAG_MASK) != LIVEPAD_MAILBOX_TAG);
    assert((0xBA50u & LIVEPAD_MAILBOX_TAG_MASK) != LIVEPAD_MAILBOX_TAG);
    assert((0xBB00u & LIVEPAD_MAILBOX_TAG_MASK) != LIVEPAD_MAILBOX_TAG);

    /* Two turbo presses between game ticks survive independently. */
    posted = livepad_queue_add(posted, 1u);
    posted = livepad_queue_add(posted, 1u);
    assert(livepad_queue_take(posted, &seen) == 1u);
    assert(livepad_queue_take(posted, &seen) == 1u);
    assert(livepad_queue_take(posted, &seen) == 0u);

    /* Buttons have independent counters and may arrive together. */
    posted = livepad_queue_add(posted, 5u);
    assert(livepad_queue_take(posted, &seen) == 5u);
    assert(livepad_queue_take(posted, &seen) == 0u);

    /* Modulo wrap is valid when fewer than four presses are outstanding. */
    posted = livepad_queue_add(posted, 2u);
    assert(livepad_queue_take(posted, &seen) == 2u);
    posted = livepad_queue_add(posted, 2u);
    posted = livepad_queue_add(posted, 2u);
    posted = livepad_queue_add(posted, 2u);
    assert(livepad_queue_take(posted, &seen) == 2u);
    assert(livepad_queue_take(posted, &seen) == 2u);
    assert(livepad_queue_take(posted, &seen) == 2u);
    assert(livepad_queue_take(posted, &seen) == 0u);

    puts("livepad queue: PASS");
    return 0;
}

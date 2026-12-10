#ifndef LUMASEQ_BUTTONS_H
#define LUMASEQ_BUTTONS_H

enum button_id {
    BUTTON_CHASE,
    BUTTON_PAIRS,
    BUTTON_FASTER,
    BUTTON_SLOWER
};

/* called from the system workqueue. Must not block.*/
typedef void (*button_handler_t)(enum button_id button);

/* initialize once from the application thread.*/
int buttons_init(button_handler_t handler);

#endif
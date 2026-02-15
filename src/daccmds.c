// TODO: double checking and stuff
// currently pretty much a copy paste of pwmcmds.c

#include "basecmd.h" // oid_alloc
#include "board/gpio.h" // struct gpio_adc
#include "board/irq.h" // irq_disable
#include "board/misc.h" // timer_is_before
#include "command.h" // DECL_COMMAND
#include "sched.h" // DECL_TASK

struct analog_out {
    struct timer timer;
    struct gpio_dac pin;
    uint32_t max_duration;
    uint16_t default_value;
    struct move_queue_head mq;
};

struct analog_move {
    struct move_node node;
    uint32_t waketime;
    uint16_t value;
};

static uint_fast8_t
analog_out_end_event(struct timer *timer)
{
    shutdown("Missed scheduling of next analog out event");
}

static uint_fast8_t
analog_out_event(struct timer *timer)
{
    // Apply next update and remove it from queue
    struct analog_out *a = container_of(timer, struct analog_out, timer);
    struct move_node *mn = move_queue_pop(&a->mq);
    struct analog_move *m = container_of(mn, struct analog_move, node);
    uint16_t value = m->value;
    gpio_dac_write(a->pin, value);
    move_free(m);

    // Check if more updates queued
    if (move_queue_empty(&a->mq)) {
        if (value == a->default_value || !a->max_duration)
            return SF_DONE;

        // Start the safety timeout
        a->timer.waketime += a->max_duration;
        a->timer.func = analog_out_end_event;
        return SF_RESCHEDULE;
    }

    // Schedule next update
    struct move_node *nn = move_queue_first(&a->mq);
    uint32_t wake = container_of(nn, struct analog_move, node)->waketime;
    if (value != a->default_value && a->max_duration
        && timer_is_before(a->timer.waketime + a->max_duration, wake))
        shutdown("Scheduled analog out event will exceed max_duration");
    a->timer.waketime = wake;
    return SF_RESCHEDULE;
}

void
command_config_analog_out(uint32_t *args)
{
    struct gpio_dac pin = gpio_dac_setup(args[1], args[2]);
    struct analog_out *a = oid_alloc(
        args[0], command_config_analog_out, sizeof(*a));
    a->pin = pin;
    a->default_value = args[3];
    a->max_duration = args[4];
    a->timer.func = analog_out_event;
    move_queue_setup(&a->mq, sizeof(struct analog_move));
}
DECL_COMMAND(command_config_analog_out,
             "config_analog_out oid=%c pin=%u value=%hu"
             " default_value=%hu max_duration=%u");

void
command_queue_analog_out(uint32_t *args)
{
    struct analog_out *a = oid_lookup(args[0], command_config_analog_out);
    struct analog_move *m = move_alloc();
    m->waketime = args[1];
    m->value = args[2];

    irq_disable();
    int need_add_timer = move_queue_push(&m->node, &a->mq);
    irq_enable();
    if (!need_add_timer)
        return;

    // queue was empty and a timer needs to be added
    sched_del_timer(&a->timer);
    if (a->timer.func == analog_out_end_event
        && timer_is_before(a->timer.waketime, m->waketime))
        shutdown("Scheduled analog out event will exceed max_duration");
    a->timer.func = analog_out_event;
    a->timer.waketime = m->waketime;
    sched_add_timer(&a->timer);
}
DECL_COMMAND(command_queue_analog_out, "queue_analog_out oid=%c clock=%u value=%hu");

void
analog_out_shutdown(void)
{
    uint8_t i;
    struct analog_out *a;
    foreach_oid(i, a, command_config_analog_out) {
        gpio_dac_write(a->pin, a->default_value);
        a->timer.func = analog_out_event;
        move_queue_clear(&a->mq);
    }
}
DECL_SHUTDOWN(analog_out_shutdown);

void
command_set_analog_out(uint32_t *args)
{
    gpio_dac_setup(args[0], args[1]);
}
DECL_COMMAND(command_set_analog_out, "set_analog_out pin=%u value=%hu");

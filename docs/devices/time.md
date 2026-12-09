---
title: "9. Time"
parent: "Part 3: The devices"
nav_order: 3
---

# 9. Time

{: .summary }
> Two clocks on the chip, one we trust and one we measured and rejected. Key fact: a free-running
> 1 MHz counter is the simplest timer there is, and subtracting two readings gives the right
> answer even across the 32-bit wrap.

## The microsecond counter

At `0x40082104` is a 32-bit register that counts up once a microsecond from power on. It needs
no set-up, no interrupt and no driver:

```c
static inline uint32_t now_us(void) { return REG(COUNTER_LO); }
```

Every delay and timeout in this project uses it. A busy-wait:

```c
void delay_us(uint32_t us)
{
    uint32_t t0 = now_us();
    for (uint32_t i = 0; i < 10000000u && now_us() - t0 < us; ++i)
        ;
}
```

Two details keep it from hanging or lying:

- **Unsigned subtraction handles the wrap.** The counter wraps every 2<sup>32</sup> µs, about 71
  minutes. If `t0` is just before the wrap and `now` just after, `now - t0` in 32-bit unsigned
  arithmetic is still the true difference. This only fails for intervals over 71 minutes.
- **An iteration cap as well as a time limit.** If the counter were ever stopped, the loop would
  still end. Timeouts that depend on a single source of truth are how firmware hangs.

For deadlines, compare with a signed difference: `(int32_t)(now_us() - deadline) >= 0` is true
once the deadline has passed, again across the wrap.

## The calendar clock that runs fast

The power chip has a real-time clock with a calendar, which keeps going while the player is
off. We tried to use it for the clock in the status bar, and checked it first.

{: .measured }
> In recovery mode, the PMU's RTC advanced **32 seconds while 23.4 seconds passed** on the PC,
> about 1.37 times too fast.

A clock that gains 22 minutes an hour is useless. The likely cause: the RTC runs from a slow
oscillator that stock firmware (and the Rockbox port) sets up in a board initialisation step we
do not run. We did not chase it further.

The lesson is the habit, not the fix: **measure a clock against a known one before using it**.
A wrong clock does not fail; it just gives wrong answers.

## A software clock

The player keeps the time of day itself instead ([`player/power.c`]({{ site.repo }}/player/power.c)):

1. The host tool writes the PC's local time into a mailbox in RAM (`0x83C000`, tagged `"TIME"`)
   just before starting the player.
2. The player copies it into its clock and remembers the counter value.
3. Every call to `clock_read()` adds the elapsed microseconds and carries whole seconds into the
   time of day.

```c
void clock_read(struct clock_time *t)
{
    uint32_t now = now_us();
    frac_us += now - last_us;
    last_us = now;
    while (frac_us >= 1000000u) {
        frac_us -= 1000000u;
        if (++secs_of_day == 86400u)
            secs_of_day = 0;            /* and the day of the week moves on */
    }
    ...
}
```

The status bar calls it many times a second, well within the 71-minute limit. If the player is
started without a time (the mailbox tag is missing), the clock shows `--:--` instead of a wrong
time. A `clock = 12` line in `player.cfg` switches to a 12-hour display.

The limit of this design: the time is lost when the player resets. Fixing the RTC's oscillator
would solve that, and it is a good exercise.

{: .exercise }
> 1. Measure the counter against your PC over 10 minutes: read it with `./yp3 read32 0x40082104`
>    at the start and end. How many parts per million is it off?
> 2. Write `deadline_passed(uint32_t deadline)` and test it with values either side of the wrap.
> 3. Read the Rockbox port's `rtc-yp3.c` and find what it sets that we do not. Try it and
>    measure again.

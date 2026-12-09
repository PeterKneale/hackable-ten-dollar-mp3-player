---
title: "8. Inputs"
parent: "Part 3: The devices"
nav_order: 2
---

# 8. Inputs: five keys, three circuits

{: .summary }
> The player's five keys use three different circuits: a resistor ladder read by the ADC, one
> pin shared by two keys and a key wired to the power chip. Key fact: one ADC pin can read many
> keys if each key pulls the voltage to a different level.

![Key circuits: resistor ladder into the ADC, a shared pin with pull-up and pull-down, and the PMU key]({{ '/assets/diagrams/button-ladder.png' | relative_url }})

| Key | Circuit | Reading on our unit |
|---|---|---|
| Up | ADC channel 1 ladder, pad 3.0 | about `0x7BA` (Up when below `0xC90`) |
| Down | Same ladder | `0x01E` to `0x040` (Down when below `0x5C0`) |
| (none) | Same ladder, idle | `0xE92` to `0xE95` |
| Left | Pad 3.12 | High with the pad's pull-down on |
| Right | Pad 3.12 | Low with the pad's pull-up on |
| Centre | Power chip register `0x2A`, bit 1 | `0x4C` idle, `0x4E` pressed |

The pads, thresholds and ADC set-up come from the Rockbox port. We checked every row with the
key test (`./yp3 keys`), which prints the raw readings as you press each key.

## Up and Down: a resistor ladder

An ADC (analogue-to-digital converter) turns a voltage into a number: 12 bits here, so `0x000`
to `0xFFF`. The Up and Down keys each connect the ADC pin to ground through a different
resistor. With no key pressed the pin sits near the supply voltage. Down pulls it almost to
zero; Up pulls it to about half way. Two thresholds tell them apart:

```c
if (s->adc < LADDER_DOWN_BELOW)          /* 0x5C0 */
    keys |= K_DOWN;
else if (s->adc < LADDER_UP_BELOW)       /* 0xC90 */
    keys |= K_UP;
```

The thresholds sit between the measured levels with wide margins, because resistors vary and
the battery voltage moves. A ladder can carry many keys on one pin; the price is that two keys
pressed together read as some third level.

Starting the ADC ([`lib/keys.c`]({{ site.repo }}/lib/keys.c), `keys_init()`) means turning on its
clock gate, writing a configuration for channel 1, setting it running and switching pad 3.0 to
its analogue function. After that, the latest conversion is always waiting in a register.

## Left and Right: one pin, two pulls

Each pad has optional internal **pull-up** and **pull-down** resistors: weak resistors that hold
a pin high or low when nothing else drives it. Left and Right share pad 3.12. Pressing Left
connects the pin to the supply; pressing Right connects it to ground. So:

1. Turn on the pull-down and read. High means Left is pressed (nothing else can pull it up).
2. Turn on the pull-up and read. Low means Right is pressed.

```c
pad_cfg(LR_BANK, LR_PIN, MUX_GPIO, 0, 0, 1, 3);     /* pull-down */
delay_us(1000);
s->lr_pulldown = (REG(GPIO_INPUT(LR_BANK)) & bit) != 0;
pad_cfg(LR_BANK, LR_PIN, MUX_GPIO, 0, 0, 2, 2);     /* pull-up */
delay_us(1000);
s->lr_pullup = (REG(GPIO_INPUT(LR_BANK)) & bit) != 0;
```

The 1 ms waits matter. A pull resistor is weak and the pin has some capacitance, so after
switching pulls the pin takes time to settle. Read too soon and you see the old level.

## Centre: the power key

The centre key is also the power key, so it is wired to the power-management chip (PMU), which
has to see it even when the CPU is off. The CPU reads it over the PMU bridge
([chapter 13](power.html)): register `0x2A`, bit 1. A PMU read takes about 3.5 ms.

## One call, all five keys

`keys_read()` samples all three circuits and returns a bit mask (`K_UP`, `K_DOWN`, `K_LEFT`,
`K_RIGHT`, `K_CENTRE`). One call takes about 5.5 ms, mostly the two pad settles and the PMU read.
That is short enough to call every pass of the main loop.

## From levels to events

A key read gives levels: pressed or not. A user interface wants **events**: pressed now,
released now, held for a while. The player's main loop keeps the previous reading and compares:

```c
uint32_t k = keys_read(), t = now_us();
uint32_t down = k & ~prev, up = prev & ~k;   /* changed since last pass */
if (k != prev)
    held_since = t;
```

From there:

- **Auto-repeat.** Up and Down held for 400 ms start repeating every 120 ms.
- **Long press.** Centre held for 700 ms stops playback. A short tap pauses on **release**, not
  on press, because only at release is it known not to be a long press.

Because each pass takes several milliseconds, the loop also does debouncing for free: contact
bounce lasts a millisecond or two and ends before the next read.

## Worked bug: the press that opened the track

The first version had a bug that only some people hit. In the file browser, Centre opens the
selected song. On the playing screen, Centre released means pause. A slow press opened the song,
then its release, a moment later on the new screen, paused it. The song started and stopped at
once.

The fix is one flag: a Centre press that has already done something is **used up** until the key
is released.

```c
if (down & (K_RIGHT | K_CENTRE)) {
    open_selected();
    if (k & K_CENTRE)
        centre_long = 1;        /* this press is spent: ignore its release */
}
...
if (!(k & K_CENTRE))
    centre_long = 0;
```

The general lesson: when one key means different things on different screens, decide which
screen owns a press that spans the switch.

{: .exercise }
> 1. Run `./yp3 keys` and press Up and Down together. What does the ladder read? Can you decode
>    both?
> 2. Shorten the 1 ms settle delay until Left and Right read wrong. How long does the pin take?
> 3. Add a double-tap on Centre that skips to the next track. What does that do to how quickly a
>    single tap can pause?

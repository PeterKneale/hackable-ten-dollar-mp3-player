---
title: "13. Power"
parent: "Part 3: The devices"
nav_order: 7
---

# 13. Power

{: .summary }
> The power-management chip (PMU) charges the battery, watches the power key and measures the
> battery voltage. The CPU talks to it through a small bridge, one register at a time. Key fact:
> a battery's voltage is a poor fuel gauge unless you know whether it is under load.

![The PMU bridge and a battery reading]({{ '/assets/diagrams/power-pmu.png' | relative_url }})

## The PMU and its bridge

The PMU has its own small register file: power state, charger, a calendar clock, the battery
converter. The CPU cannot address it directly. Instead the SoC has a **bridge** at
`0x40085100`: write a command word holding the register number, set a start bit, poll until
the bridge clears it, then read the result.

```c
int pmu_read(uint32_t index, uint32_t *value)
{
    uint32_t cmd = (index << 8) | PMU_CMD_READ;
    if ((REG(PMU_CMD) & PMU_START) || (REG(PMU_STATUS) & PMU_STATUS_ERROR))
        return 1;                       /* busy or in error before we started */
    REG(PMU_CMD) = cmd;
    if (REG(PMU_CMD) != cmd)
        return 2;                       /* command did not latch */
    REG(PMU_CMD) = cmd | PMU_START;
    for (unsigned poll = 0; poll < 64u; ++poll) {
        delay_us(500);
        uint32_t v = REG(PMU_CMD);
        if (v & PMU_START)
            continue;                   /* still going */
        if (v != cmd)
            return 3;
        *value = REG(PMU_RDATA) & 0xffu;
        return (REG(PMU_STATUS) & PMU_STATUS_ERROR) ? 4 : 0;
    }
    return 5;                           /* timeout */
}
```

The sequence is the one auto-rockbox's flash service uses ([`lib/hw.c`]({{ site.repo }}/lib/hw.c)).
Every failure returns a different number. When something goes wrong on a device with no
debugger, "it failed at step 3" is far more useful than "it failed".

{: .warning }
> The PMU controls power to the whole board. Reading is harmless. Our code writes only one
> register (`0x47`, below) and puts it back. A wrong write could switch the player off, or
> worse, change charging. Check every write against the Rockbox port first.

## Registers we use

| Register | Bit | Meaning | Used for |
|---|---|---|---|
| `0x2A` | 1 | Power key pressed | The Centre key ([chapter 8](inputs.html)) |
| `0x2A` | 2 | External power present (USB or charger) | The "+" in the status bar, the USB drive menu entry |
| `0x47` | 4 | Start a battery conversion | Battery level |
| `0x2E` | 0-6 | Conversion result | Battery level |

## Measuring the battery

A reading takes three steps ([`player/power.c`]({{ site.repo }}/player/power.c)):

```c
pmu_read(PMU_REG_47, &ctl);
pmu_write(PMU_REG_47, ctl | 0x10u);     /* start a conversion */
delay_us(21000);                        /* Rockbox: 2 ms reads stale, 20 ms works */
pmu_read(PMU_REG_BATTERY, &raw);
pmu_write(PMU_REG_47, ctl & ~0x10u);
return 2800 + (raw & 0x7f) * 14173 / 1000;   /* millivolts */
```

The scale comes from the Rockbox port: 2,800 mV at zero, 14.173 mV per step, so the 7-bit
result covers 2.8 V to 4.6 V. A lithium cell runs from about 4.2 V full to about 3.3 V empty.

## Voltage is not charge

The voltage of a lithium cell depends on how much charge is left, but also on the current being
drawn. Under load (playing music, backlight on) it sags; at rest it recovers. Rockbox's two curves for
this player differ by about 70 mV at every charge level.

So the conversion to a percentage uses two curves from the Rockbox port, measured on this
player: one for discharging under playback load, one for resting on USB power. Each has 11
points, at 0%, 10%, ... 100%, and the code interpolates between them:

```c
static const uint16_t discharge[11] = {3350, 3551, 3690, 3791, 3834, 3860,
                                       3890, 3976, 4006, 4021, 4075};
```

The flat stretch from 30% to 60% (3.79 V to 3.89 V) is typical of lithium cells, and it is why
cheap devices show a battery level that sticks and then drops quickly.

Single readings jump around with the load, so the status bar averages: each new reading counts
for a quarter. It reads the battery every 30 seconds, and starts again from a fresh reading when
the cable goes in or out.

## Charging

The PMU charges the battery by itself whenever USB power is present. The firmware does not need
to do anything, and ours does not. Rockbox reads the charge state; adding a charging indicator
is an exercise.

{: .exercise }
> 1. Show the raw millivolts in the status bar. Note them every 10 minutes while playing from
>    full, and plot them against the discharge curve.
> 2. How long does a reading take, end to end? Why does it matter that the status bar only
>    reads every 30 seconds?
> 3. Find the charge state register in the Rockbox port and show "charging" or "full".

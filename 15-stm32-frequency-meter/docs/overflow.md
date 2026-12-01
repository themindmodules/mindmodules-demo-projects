# Timer overflow handling

A timer counter is a fixed number of bits wide and wraps back to zero. At a 100 MHz timer clock:

| Width | Wraps every |
|---|---|
| 16 bit | 655.36 us |
| 32 bit | 42.95 s |

Any time you subtract two timer readings, or measure something longer than one wrap, you have to
think about this. This project meets the problem in three places.

## 1. Edge counter (TIM2): wrap safe subtraction

TIM2 runs freely and is never reset. Each tick takes the difference from the last reading:

```c
uint32_t edges = cnt_diff(now, prev, 32u);   /* (now - prev) & mask */
```

Unsigned subtraction in C wraps the same way the counter does, so the answer is right even if the
counter passed 0xFFFFFFFF between the two reads. The only rule is that the counter must not wrap
**twice** between reads. At the 25 MHz theoretical limit of the ETR input, TIM2 wraps every
172 s, and it is read every 100 ms. For a 16 bit counter the same code works with `bits = 16` as
long as you read it at least once per 65536 edges.

## 2. Period capture (TIM5): an overflow means "too slow"

In PWM input mode the counter is reset by every rising edge. It can only reach ARR (2.5 s) if no
edge came for that long. Two cases need care:

**The overflow interrupt runs on its own.** The signal stopped or is slower than 0.4 Hz. The counter
wrapped to zero and kept counting, so the next capture would hold "time since the wrap", not a
period. `HAL_TIM_PeriodElapsedCallback` sets `s_skip_next` and that capture is thrown away.

**The overflow and the capture are pending together.** The HAL interrupt handler runs the capture
callback first. If the capture callback sees the update flag still set, the counter wrapped before
this edge, so this value is wrong. It is dropped, and the flag is cleared right there. Because
this edge has already reset the counter, the **next** capture is good, so `s_skip_next` is
cleared too. Without that last step one more good period would be lost each time, which at 1 Hz
costs a whole second.

**Why URS is set.** In reset mode every rising edge reinitialises the counter. With the default
URS = 0, that reinitialisation also sets the update flag, so every edge would look like an
overflow. `app_init` sets URS so that only a real overflow sets the flag.

## 3. Free running capture on a 16 bit timer: extending to 64 bits

The F411 has two 32 bit timers, so this design does not need this part. Many STM32 parts only have
16 bit timers, though, and the usual way to measure long periods on them is to keep the timer
free running, count overflows in software, and join the two into one long timestamp. The function
is in `freq_meter.c` and tested in `test_freq_meter.c` so it is ready for a port.

```c
static ext_t ext;               /* ext.hi counts overflows */

void TIMx_IRQHandler(void)      /* one handler for CC1 and update */
{
    uint32_t sr = TIMx->SR;
    if (sr & TIM_SR_CC1IF) {
        uint32_t ccr = TIMx->CCR1;                       /* clears CC1IF */
        uint64_t ts = ext_capture(&ext, ccr, (sr & TIM_SR_UIF) != 0u, 16u);
        /* period = ts - last_ts, in ticks */
    }
    if (sr & TIM_SR_UIF) {
        TIMx->SR = ~TIM_SR_UIF;
        ext_on_overflow(&ext);
    }
}
```

The hard case is when the capture and the overflow happen close together and both are pending
when the interrupt starts. Did the edge come before the wrap or after it? The captured value tells
you:

| Overflow pending | Captured value | What happened | High word to use |
|---|---|---|---|
| no | any | nothing special | `hi` |
| yes | lower half (< 32768) | the counter wrapped, then the edge came | `hi + 1` |
| yes | upper half (>= 32768) | the edge came, then the counter wrapped | `hi` |

This is only correct if the interrupt is never delayed by more than half the counter range.
For 16 bits at 100 MHz that is 327 us. With a 1 MHz timer clock (prescaler 99) it grows to
32.8 ms. Both are much longer than any sane interrupt delay.

`python tools/meter_model.py --ovf` checks this with 200000 random cases:

```
latency up to 30000 ticks    0 of 200000 wrong
latency up to 40000 ticks    1717 of 200000 wrong
```

Under half range (32768 ticks) it was never wrong. Past it, it starts to pick the wrong side, which
is exactly the limit the table above predicts.

## Common mistakes this avoids

- Reading the overflow count in the capture interrupt without checking the pending flag. This
  gives an error of exactly one full wrap now and then, which is hard to find because it is rare.
- Resetting a counter in software to "start the window". Some edges are lost at every reset. Here
  nothing is ever reset by software, both counters run freely and only differences are used.
- Using `float` for the ticks. A float stops counting single ticks above 16777216 (0.17 s at
  100 MHz).

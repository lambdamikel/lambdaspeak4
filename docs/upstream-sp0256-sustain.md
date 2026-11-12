# Upstream report: a halted SP0256 should not output silence

**Filed as [GmEsoft/SP0256_CTS256A-AL2#10](https://github.com/GmEsoft/SP0256_CTS256A-AL2/pull/10)**
on 2026-10-21, a pull request that fixes #5; still open as of 2026-11-12.
Everything below is measured; the recordings are reproducible with the program
in the appendix.

---

## Summary

`sp0256_getNextSample()` returns `0` whenever `halted` is set, so the emulation
falls silent the moment the microsequencer reaches its HLT. A real SP0256-AL2
does not: it keeps sounding, at near full level, until the next allophone is
written. One line is responsible, and letting the filter run is the whole fix.

```c
	if  (	ivoice->halted
		||	( ivoice->silent && ivoice->filt.rpt <= 0 && ivoice->filt.cnt <= 0 )
		)
	{
		out = 0;
	}
	else
	{
		lpc12_update(&ivoice->filt, 1, &out, &optr);
	}
```

## What the part actually does

Measured on a real SP0256-AL2 fitted to a LambdaSpeak 3, recorded from its
line output at 44.1 kHz. The test program writes one allophone, waits two
seconds writing nothing at all, and repeats — four vowels, three passes each.

The chip sounds continuously from the first allophone to the end of the
recording, thirty-five seconds later:

```
  t=15.0s  rms  7388   lag 405 (108.9 Hz)  ncc +0.96
  t=18.0s  rms 12848   lag 405 (108.9 Hz)  ncc +0.99
  t=25.0s  rms 12188   lag 405 (108.9 Hz)  ncc +0.99
  t=31.0s  rms  7378   lag 405 (108.9 Hz)  ncc +0.96
```

Voiced, periodic at the part's own pitch, correlating 0.99 against itself a
period later, and not decaying. It is not mains hum — 50 Hz would be lag 882 —
and not a noise floor, at an RMS of 7000 to 12800 against a recorded peak of
29981.

## What it is doing, and how we know

The sustain carries each allophone's **own formants**. Energy per band,
sampled 1.5 s into each silent gap, over three passes:

| allophone | 200–600 | 600–1200 | 1200–2400 | 2400–4000 Hz |
| --- | ---: | ---: | ---: | ---: |
| EH | 1–3% | 34–36% | 46–49% | 13% |
| IH | 7–8% | 1–2% | 62–63% | 26% |
| AA | 0–1% | 9–10% | 84–85% | 3–4% |
| OW | 53–57% | 35–39% | 1% | 5–6% |

A distinct fingerprint each time, reproduced across passes, and each one close
to the body of its own allophone — EH goes `3/32/47/16` while speaking and
`1/34/49/13` while sustaining.

So the sequencer stops fetching, but the filter goes on being clocked with the
last frame's coefficients and the pitch excitation continues. The chip holds
the sound it was making.

## The fix

`sp0256_micro()`'s HALT branch already parks `filt.rpt` at 1, so the filter is
re-entered continuously with the coefficients it has. Nothing else is needed:

```c
	if  (	( ivoice->halted && !ivoice->sustain )
		||	( ivoice->silent && ivoice->filt.rpt <= 0 && ivoice->filt.cnt <= 0 )
		)
```

plus an `int sustain;` in `ivoice_t`, defaulted to 1 at reset, and a setter.
A pending ALD is still picked up first, by the branch above the HALT one, so
starting the next allophone is unaffected.

The guard is there because this runs until the next allophone by nature, which
a host renderer or a card mixing other sources may not want.
`sp0256_set_sustain(0)` restores the present behaviour bit for bit — verified:
15344 non-zero samples after the halt with it on, exactly 0 with it off.

The existing regression for the ALD-while-halted deadlock (pull request #8)
still passes with this in place.

## Why it matters

Software that feeds allophones slowly — a game synchronising mouth graphics to
speech, say — sounds chopped up under the emulation and continuous on the real
part, because the gaps it leaves are silent here and are not silent there.

## Appendix: reproducing it

Amstrad CPC, LambdaSpeak 3 with an SP0256-AL2 fitted, `&E2` for the authentic
SSA-1 mode. Record the line output.

```basic
100 OUT &FBEE,&E2
110 FOR i=1 TO 50:CALL &BD19:NEXT
120 DIM a(3)
130 a(0)=7:a(1)=12:a(2)=24:a(3)=53 : REM EH IH AA OW
140 FOR r=1 TO 3
150 FOR i=0 TO 3
160 OUT &FBEE,a(i)
170 FOR t=1 TO 100:CALL &BD19:NEXT : REM two seconds, writing nothing
180 NEXT:NEXT
```

`CALL &BD19` waits for frame flyback, so the spacing is exactly 2 s and every
allophone can be located in the recording.

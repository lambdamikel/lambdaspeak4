-- Stand in for a LambdaSpeak AI, so roms/LSAI.ROM can be exercised in MAME.
-- LambdaSpeak 4, GPL-3.
--
--     tools/run_rom.sh
--
-- MAME has an SSA-1 at &FBEE but not this card, so this answers in its place:
-- it logs every byte the ROM writes, serves the five-step getter handshake
-- from a fixed fake clock, and collects the text after &D0 &40/&41 (|SPO,
-- |PHON) so it can be read back as the string the ROM actually sent.
--
-- The point is to see the bus. Fifty-two RSXs went onto a card untested, and
-- |SAY, |SPO and |BIGCLOCK all failed with nothing to look at but a silent
-- CPC -- no way to tell a wrong command byte from a wrong string descriptor
-- from a card in the wrong mode. This makes that difference visible without
-- the hardware.
--
-- Every one of these subscriptions returns a token, and dropping it
-- unsubscribes silently -- Lua collects it, MAME stops calling back, and
-- nothing says so. They are held in globals for that reason; it is what once
-- made the vector head's stub look like a hang.

NK  = manager.machine.natkeyboard; NK.in_use = true
CPU = manager.machine.devices[":maincpu"]
IO  = CPU.spaces["io"]

PORT = 0xEE                       -- &FBEE, low byte
IDLE = 0xBF                       -- an idle SSA-1 SP0 mode reads this

-- A fake clock, chosen so every field is distinct and none is a plausible
-- accident: 21:34:56 on Thursday 22 October 2026, 19 degrees.
CLOCK = { [0xD3] = 21, [0xD4] = 34, [0xD5] = 56,
          [0xD6] = 26, [0xD7] = 10, [0xD8] = 22, [0xD9] = 4,
          [0xD2] = 19, [0xC9] = 100, [0xCF] = 0,
          [0xCA] = 4,  [0xCC] = 5, [0xCD] = 1, [0xCE] = 13 }

log, reply, text, collecting = {}, {}, {}, nil
ext = {}                          -- &D0, sub, argument: this card's own commands

-- How many reads return the STATUS before a getter's reply starts. The real
-- card serves its status until the main loop has the answer ready, and this
-- stub answering instantly is why it never caught |VERSION returning 0 from
-- the power-up mode: the ROM's loop was matching &FF, an SP0256-mode status
-- byte, as the 255 sentinel. Three is enough to make that visible.
notready = 0

local function note(s) log[#log + 1] = s end

TAPW = IO:install_write_tap(0xFBEE, 0xFBEE, "w", function(offset, data, mask)
  if (offset % 256) ~= PORT then return data end

  -- &D0 is always three bytes; LambdaSpeak 3 never sends it. Its sub-commands
  -- were single control bytes until 2026-11-05 (&E8 |SPO, &E9 |PHON, &EA MIDI).
  if #ext > 0 or (data == 0xD0 and not collecting) then
    ext[#ext + 1] = data
    if #ext < 3 then return data end
    local x, a = ext[2], ext[3]
    ext = {}
    if     x == 0x40 then collecting = "SPO (&D0 &40) text:"
    elseif x == 0x41 then collecting = "PHON (&D0 &41) text:"
    elseif x == 0x42 then note("&D0 &42 MIDI mode")
    elseif x == 0x43 then note(string.format("&D0 &43 PlayCity %d", a))
    elseif x == 0x45 then note(string.format("&D0 &45 bus LEDs %d", a))
    else note(string.format("&D0 &%02X %d", x, a)) end
    return data
  end

  if collecting then
    if data == 13 then
      note(string.format("%s %q", collecting, table.concat(text)))
      collecting, text = nil, {}
    else
      text[#text + 1] = string.char(data)
    end
    return data
  end

  if CLOCK[data] then
    -- A getter: 0 while it works, the value, 255, then one more 0. Queued
    -- ahead of the reader, which is what the real card does now and why the
    -- ROM can read it in Z80 without polling for timing.
    reply = { 0, CLOCK[data], 255, 0 }
    notready = 3
    note(string.format("getter &%02X -> %d", data, CLOCK[data]))
  elseif data == 0xE8 then note("&E8 confirmations off")
  elseif data == 0xE9 then note("&E9 confirmations on")
  elseif data == 0xEE then note("mode &EE DECtalk")
  elseif data == 0xE2 then note("mode &E2 SSA-1 SP0")
  elseif data == 0xE1 then note("mode &E1 DK SP0")
  elseif data == 0xED then note("mode &ED SSA-1 emu")
  elseif data == 0xEC then note("mode &EC DK emu")
  elseif data == 0xE4 then note("&E4 five-step getters")
  elseif data == 0xC2 then note("&C2 chime")
  elseif data >= 0x80 and data <= 0xBF then
    note(string.format("setting &%02X", data))
  else
    note(string.format("write &%02X (%d)", data, data))
  end
  return data
end)

TAPR = IO:install_read_tap(0xFBEE, 0xFBEE, "r", function(offset, data, mask)
  if (offset % 256) == PORT then
    if notready > 0 then notready = notready - 1; return IDLE end
    if #reply > 0 then return table.remove(reply, 1) end
    return IDLE
  end
  return data
end)

-- Typed in, one line per step, with room between them for the ROM to run.
STEPS = {
  { 300, 'v%=0:t%=0{ENTER}' },
  { 380, '|VERSION,@v%{ENTER}' },
  { 460, 'OUT &FBEE,&F0:OUT &FBEE,v%{ENTER}' },
  { 560, '|TEMP,@t%{ENTER}' },
  { 640, 'OUT &FBEE,&F0:OUT &FBEE,t%{ENTER}' },
}

F = 0
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  for _, s in ipairs(STEPS) do
    if F == s[1] then NK:post_coded(s[2]) end
  end
  if F == 740 then
    io.write("=== what the ROM put on the bus\n")
    for _, l in ipairs(log) do io.write("===   " .. l .. "\n") end
    if #log == 0 then io.write("===   NOTHING -- no write to &FBEE at all\n") end
    io.write("=== done\n")
    manager.machine:exit()
  end
end)

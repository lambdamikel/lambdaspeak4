-- Stand in for a LambdaSpeak AI, so roms/LSAI.ROM can be exercised in MAME.
-- LambdaSpeak 4, GPL-3.
--
--     tools/run_rom.sh
--
-- MAME has an SSA-1 at &FBEE but not this card, so this answers in its place:
-- it logs every byte the ROM writes, serves the five-step getter handshake
-- from a fixed fake clock, and collects the text after &E8/&E9 so a |SAY or
-- |SPO can be read back as the string it actually sent.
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

local function note(s) log[#log + 1] = s end

TAPW = IO:install_write_tap(0xFBEE, 0xFBEE, "w", function(offset, data, mask)
  if (offset % 256) ~= PORT then return data end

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
    note(string.format("getter &%02X -> %d", data, CLOCK[data]))
  elseif data == 0xE8 then collecting = "SPO (&E8) text:"
  elseif data == 0xE9 then collecting = "PHON (&E9) text:"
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
    if #reply > 0 then return table.remove(reply, 1) end
    return IDLE
  end
  return data
end)

-- Typed in, one line per step, with room between them for the ROM to run.
STEPS = {
  { 300, '|DECTALK{ENTER}' },
  -- |SAY three times over. Only the FIRST was ever tested here, and on real
  -- hardware the second one kills the CPC -- while |BIGCLOCK speaks and draws
  -- from the same ROM with no trouble. Everything that fails goes through
  -- sendstr; everything that works does not.
  { 360, '|SAY,"ONE"{ENTER}' },
  { 430, '|SAY,"TWO"{ENTER}' },
  { 500, '|SAY,"THREE"{ENTER}' },
  { 570, 'a$="FOUR"{ENTER}' },
  { 640, '|SAY,a${ENTER}' },
  { 710, '|SPO,"FIVE"{ENTER}' },
}

F = 0
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  for _, s in ipairs(STEPS) do
    if F == s[1] then NK:post_coded(s[2]) end
  end
  if F == 820 then
    io.write("=== what the ROM put on the bus\n")
    for _, l in ipairs(log) do io.write("===   " .. l .. "\n") end
    if #log == 0 then io.write("===   NOTHING -- no write to &FBEE at all\n") end
    io.write("=== done\n")
    manager.machine:exit()
  end
end)

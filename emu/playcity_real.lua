-- Drive MAME's own PlayCity device exactly as an Arkos player does, so its
-- audio can be compared against psg.c. Writes only: reset, clock, registers.
IO = manager.machine.devices[":maincpu"].spaces["io"]
local function w(a, v) IO:write_u8(a, v) end
local function reg(r, v) w(0xF988, r) w(0xF888, v) end   -- left PSG, dec b
F = 0
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  if F == 200 then
    w(0xF8FF, 0x00)                 -- soft reset
    -- NO clock sequence: leave it at the 2 MHz it powers up with
    reg(0, 239 % 256) reg(1, 0)     -- middle C at the CPC clock
    reg(8, 15)                      -- channel A full
    reg(7, 0x3E)                    -- tone A on, all else off
    io.write("=== wrote the Arkos sequence\n"); io.flush()
  end
  if F == 400 then io.write("=== done\n"); io.flush(); manager.machine:exit() end
end)

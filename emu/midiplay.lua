-- Does MPLAY.BIN stream the song correctly? Taps &FBEE and records every
-- byte the CPC writes, with the frame it went out on, then dumps them for
-- comparison against the song data. No card is emulated and none is needed:
-- the player writes to the port whatever is listening.
--
-- Hold the notifier and the tap in globals -- dropping the token
-- unsubscribes, silently. See the vector head repo's README.
NK  = manager.machine.natkeyboard; NK.in_use = true
CPU = manager.machine.devices[":maincpu"]
IO  = CPU.spaces["io"]

F, out, n = 0, {}, 0
LIMIT = tonumber(os.getenv("LIMIT") or "400")

TAPW = IO:install_write_tap(0xFBEE, 0xFBEE, "w", function(offset, data, mask)
  if (offset % 256) == 0xEE and n < LIMIT then
    n = n + 1
    out[n] = string.format("%d:%d", F, data)
  end
  return data
end)

sent, done = nil, nil
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  if F == 260 then NK:post_coded('{ENTER}') end
  if F == 340 then NK:post_coded('RUN"ALFEA{ENTER}'); sent = F end
  if not done and (n >= LIMIT or (sent and F == sent + 2500)) then
    done = 1
    io.write("=== bytes: " .. n .. "\n")
    io.write("=== stream: " .. table.concat(out, " ") .. "\n")
    manager.machine:exit()
  end
end)

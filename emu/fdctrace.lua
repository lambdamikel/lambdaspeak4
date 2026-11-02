NK  = manager.machine.natkeyboard; NK.in_use = true
IO  = manager.machine.devices[":maincpu"].spaces["io"]
OUT = io.open(os.getenv("TRACE"), "w")
msr = 0
TAPS = IO:install_read_tap(0xFB7E, 0xFB7E, "r", function(o,d,m) msr = d & 0xFF; return d end)
TAPR = IO:install_read_tap(0xFB7F, 0xFB7F, "r", function(o,d,m)
  OUT:write(string.format("R %02X %02X\n", d & 0xFF, msr)); return d end)
TAPW = IO:install_write_tap(0xFB7F, 0xFB7F, "w", function(o,d,m)
  OUT:write(string.format("W %02X %02X\n", d & 0xFF, msr)); return d end)
TAPM = IO:install_write_tap(0xFA7E, 0xFA7E, "w", function(o,d,m)
  OUT:write(string.format("M %02X 00\n", d & 0xFF)); return d end)
F = 0
STEPS = { {340,' CAT{ENTER}'}, {1500,' 10 PRINT 1{ENTER}'}, {1700,' SAVE"ZZ{ENTER}'} }
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  if F == 260 then NK:post_coded('{ENTER}') end
  for _,s in ipairs(STEPS) do if F == s[1] then NK:post_coded(s[2]) end end
  if F == 3000 then OUT:close(); io.write("=== traced\n"); manager.machine:exit() end
end)

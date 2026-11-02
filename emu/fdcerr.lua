NK = manager.machine.natkeyboard; NK.in_use = true
IO = manager.machine.devices[":maincpu"].spaces["io"]
JOBS = {
 {"READ DATA, wrong cylinder (C=5, head at 0)", {0x66,0x00,0x05,0x00,0xC1,0x02,0xC1,0x2A,0xFF},7},
 {"WRITE DATA to sector FF (not there)",        {0x45,0x00,0x00,0x00,0xFF,0x02,0xFF,0x2A,0xFF},7},
 {"READ ID on a good track",                    {0x4A,0x00},7},
 {"SENSE DRIVE STATUS",                         {0x04,0x00},1},
 {"invalid command 1F",                         {0x1F},1},
}
F, j, sent, res = 0, 1, 0, {}
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  if F == 260 then NK:post_coded('{ENTER}') end
  if F == 340 then NK:post_coded(' CAT{ENTER}') end
  if F == 1100 then IO:write_u8(0xFA7E, 0x01) end
  if F < 1250 then return end
  if j > #JOBS then io.write("=== done\n"); io.flush(); manager.machine:exit(); return end
  local name, cmd, nres = JOBS[j][1], JOBS[j][2], JOBS[j][3]
  local m = IO:read_u8(0xFB7E)
  if (m & 0x80) == 0 then return end
  if sent < #cmd then sent = sent + 1; IO:write_u8(0xFB7F, cmd[sent]); return end
  if (m & 0x20) ~= 0 then IO:read_u8(0xFB7F); return end   -- drain a data byte
  if (m & 0x40) ~= 0 then
    res[#res+1] = IO:read_u8(0xFB7F)
    if #res >= nres then
      local s={} for i=1,#res do s[i]=string.format("%02X",res[i]) end
      io.write(string.format("=== %-42s -> %s\n", name, table.concat(s," "))); io.flush()
      j, sent, res = j+1, 0, {}
    end
  end
end)

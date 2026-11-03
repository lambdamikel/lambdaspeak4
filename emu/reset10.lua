-- Record every PlayCity port write that ReSeT #10 makes, so the real demo's
-- register stream can be replayed through playcity.c.  GPL-3.
--
-- ReSeT #10 is the PlayCity music disc, by the card's own author: a PT3
-- TurboSound player driving both YMZs. It is the only piece of real PlayCity
-- software we can get hold of, and it found a bug the hand-written tests did
-- not -- it programs the clock with CTC control word $77, where Arkos's
-- example uses $7F.
--
-- The tap token MUST live in a global. A local is collected, MAME stops
-- calling back, and the trace comes out empty with no error at all.
local out = assert(io.open(os.getenv("PCTRACE") or "traces/reset10.txt", "w"))
local n = 0
IO = manager.machine.devices[":maincpu"].spaces["io"]

local function now()
    local ok, t = pcall(function() return manager.machine.time:as_double() end)
    return ok and t or 0.0
end

TAPS = {}
TAPS[1] = IO:install_write_tap(0xF800, 0xF9FF, "playcity", function(offset, data, mask)
    n = n + 1
    out:write(string.format("%.9f %04X %02X\n", now(), offset, data & 0xFF))
end)
-- Reads would be a problem: the card answers none of these addresses.
READS = 0
TAPS[2] = IO:install_read_tap(0xF800, 0xF9FF, "playcity_r", function(offset, data, mask)
    READS = READS + 1
end)

local F = 0
NOTIFY = emu.add_machine_frame_notifier(function()
    F = F + 1
    if F == 120 then
        manager.machine.natkeyboard:post(' RUN"RST10\n')
    end
    if F % 300 == 0 then
        io.write(string.format("frame %d: %d writes, %d reads\n", F, n, READS))
        io.flush()
    end
    if F == tonumber(os.getenv("PCFRAMES") or "1500") then
        out:close()
        io.write(string.format("=== %d writes, %d reads from &F8xx/&F9xx\n", n, READS))
        io.flush()
        manager.machine:exit()
    end
end)

-- Does |MIDIPIANO put the right MIDI on the wire?  LambdaSpeak 4, GPL-3.
--
--     tools/run_midipiano.sh
--
-- The card is not emulated and does not need to be: in MIDI mode it is a
-- wire, so whatever the ROM writes to &FBEE is what a synthesiser would
-- receive. This taps that port, decodes the stream as MIDI, and then presses
-- and RELEASES keys in the matrix on a schedule.
--
-- The releases are the point. |MIDIPIANO is the first thing in this ROM that
-- reads the key matrix with KM TEST KEY rather than taking characters out of
-- the firmware's buffer, because MIDI needs to know when a key is let go --
-- a note sounds from Note On until Note Off and nothing else stops it. None
-- of that can be tested by typing: natkeyboard presses a key and releases it
-- a frame later, which is a note nobody held. So this drives the ioport
-- fields directly, which is also why the mapping below is worth having --
-- MAME's own port masks ARE the key numbers, and the table in the ROM was
-- checked against them.
-- ONE THING MAME WILL NOT DO: run a program off this disc. A `|` inside a
-- REM makes its cpc464 fail at RUN with a syntax error in a line number
-- that does not exist -- ECHO.BAS dies there and works perfectly on the
-- real machine, so it is an emulation artefact and not worth chasing. Most
-- of disk/src uses `|` in REMs. Drive the RSXs by typing them instead, or
-- RUN from the first line after the REM block.
NK  = manager.machine.natkeyboard; NK.in_use = true
CPU = manager.machine.devices[":maincpu"]
IO  = CPU.spaces["io"]
SCR = manager.machine.screens[":screen"]

-- Key number -> the ioport field, built from the masks rather than the names,
-- so nothing depends on how MAME spells a key. Row N bit B is key N*8+B,
-- which is the CPC's own numbering. "Keyboard" is a dummy field that shares a
-- mask with a real key, hence the skip.
KEYFIELD = {}
for row = 0, 9 do
  local port = manager.machine.ioport.ports[string.format(":kbrow.%d", row)]
  if port then
    for name, f in pairs(port.fields) do
      if name ~= "Keyboard" then
        for bit = 0, 7 do
          if f.mask == (1 << bit) then KEYFIELD[row * 8 + bit] = f end
        end
      end
    end
  end
end

GM = {}                                   -- filled in below, for the log
NOTE = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }
local function notename(n)
  return string.format("%s%d", NOTE[(n % 12) + 1], math.floor(n / 12) - 1)
end

log, st, data, want = {}, nil, {}, 0
local function note(s) log[#log + 1] = string.format("%4d  %s", F or 0, s) end

local function message()
  local hi, ch = st & 0xF0, (st & 0x0F) + 1
  if hi == 0x90 and data[2] == 0 then
    note(string.format("%02X %02X 00    note OFF ch%-2d %s (%d)",
                       st, data[1], ch, notename(data[1]), data[1]))
  elseif hi == 0x90 then
    note(string.format("%02X %02X %02X    note on  ch%-2d %s (%d) vel %d",
                       st, data[1], data[2], ch, notename(data[1]), data[1], data[2]))
  elseif hi == 0x80 then
    note(string.format("%02X %02X %02X    note off ch%-2d %s (%d)",
                       st, data[1], data[2], ch, notename(data[1]), data[1]))
  elseif hi == 0xC0 then
    note(string.format("%02X %02X       PROGRAM  ch%-2d %d  %s",
                       st, data[1], ch, data[1] + 1, GM[data[1] + 1] or "?"))
  elseif hi == 0xB0 then
    note(string.format("%02X %02X %02X    control  ch%-2d cc%d = %d%s",
                       st, data[1], data[2], ch, data[1], data[2],
                       data[1] == 123 and "  (ALL NOTES OFF)" or ""))
  else
    note(string.format("%02X %s", st, table.concat(data, " ")))
  end
end

inmidi, pre = false, {}

TAPW = IO:install_write_tap(0xFBEE, 0xFBEE, "w", function(offset, b, mask)
  if (offset % 256) ~= 0xEE then return b end
  -- &D0 &42 0 puts the card in MIDI mode (the single byte &EA until
  -- 2026-11-05). Inside MIDI mode &D0 is Channel Pressure, so only the first
  -- &D0 &42 0 is the card's.
  if not inmidi then
    if (#pre == 0 and b == 0xD0) or (#pre == 1 and b == 0x42) then pre[#pre + 1] = b; return b end
    if #pre == 2 and b == 0 then
      note("D0 42 00    -> the card's MIDI mode"); inmidi, pre, st = true, {}, nil; return b
    end
    pre = {}
  end
  if b == 0xFF then note("FF          system reset / the card's escape"); st = nil; return b end
  if b >= 0x80 then
    st, data, want = b, {}, ((b & 0xF0) == 0xC0 or (b & 0xF0) == 0xD0) and 1 or 2
    return b
  end
  if st then
    data[#data + 1] = b
    if #data >= want then message(); data = {} end     -- running status
  else
    note(string.format("%02X          (%d) -- not inside a MIDI message", b, b))
  end
  return b
end)

-- A key is pressed for as many frames as a person would hold it: the ROM
-- scans once per flyback, so anything under two frames is a coin toss.
local function down(k) if KEYFIELD[k] then KEYFIELD[k]:set_value(1) end end
local function up(k)   if KEYFIELD[k] then KEYFIELD[k]:set_value(0) end end

-- key numbers, for reading the schedule
Z, X, C, V, B, N, M, Q, SPACE   = 71, 63, 62, 55, 54, 46, 38, 67, 47
CUP, CDOWN, CRIGHT, CLEFT       = 0, 2, 1, 8
F0, F2, F4, F5, F6, F7, F8, F9  = 15, 14, 20, 12, 4, 10, 11, 3

-- frame, what. Fifty frames to the second.
CMD  = os.getenv("CMD")  or "|MIDIPIANO,20"
QUIT = (os.getenv("QUIT") == "ESC") and 66 or SPACE

FULL = {
  { 300, function() NK:post_coded(CMD .. '{ENTER}') end },

  { 460, function() note("-- press Z") down(Z) end },
  { 490, function() note("-- release Z") up(Z) end },

  { 520, function() note("-- a C major triad: Z, C, B") down(Z) down(C) down(B) end },
  { 580, function() note("-- let go of C only") up(C) end },
  { 610, function() note("-- and the rest") up(Z) up(B) end },

  { 640, function() note("-- f6 held: the instrument should run on") down(F6) end },
  { 740, function() up(F6) end },
  { 750, nil, "SNAP" },

  { 770, function() note("-- f4: one instrument back") down(F4) end },
  { 780, function() up(F4) end },
  { 800, function() note("-- f8: eight on") down(F8) end },
  { 810, function() up(F8) end },
  { 830, function() note("-- f2: eight back") down(F2) end },
  { 840, function() up(F2) end },
  { 860, function() note("-- f5: send the Program Change again") down(F5) end },
  { 870, function() up(F5) end },

  { 900, function() note("-- hold Z, then transpose up an octave") down(Z) end },
  { 930, function() down(CUP) end },
  { 940, function() up(CUP) end },
  { 970, function() note("-- let Z go, press it again at the new transpose") up(Z) end },
  { 990, function() down(Z) end },
  { 1020, function() up(Z) end },

  { 1040, function() note("-- cursor right: a semitone up") down(CRIGHT) end },
  { 1050, function() up(CRIGHT) end },
  { 1070, function() down(Z) end },
  { 1100, function() up(Z) end },
  { 1120, function() note("-- cursor down twice: two octaves back") down(CDOWN) end },
  { 1130, function() up(CDOWN) end },
  { 1150, function() down(CDOWN) end },
  { 1160, function() up(CDOWN) end },
  { 1180, function() down(Z) end },
  { 1210, function() up(Z) end },

  { 1230, function() note("-- f9: the next MIDI channel") down(F9) end },
  { 1240, function() up(F9) end },
  { 1260, function() note("-- Z on the new channel") down(Z) end },
  { 1290, function() up(Z) end },
  { 1310, function() note("-- f7: back a channel") down(F7) end },
  { 1320, function() up(F7) end },

  { 1350, function() note("-- f0: all notes off") down(F0) end },
  { 1360, function() up(F0) end },
  { 1370, nil, "SNAP" },

  { 1400, function() note("-- leaving") down(QUIT) end },
  { 1410, function() up(QUIT) end },
  { 1500, nil, "END" },
}

-- Enough to see what the arguments did, and nothing else.
SHORT = {
  { 300, function() NK:post_coded(CMD .. '{ENTER}') end },
  { 460, function() note("-- press Z") down(Z) end },
  { 500, function() note("-- release Z") up(Z) end },
  -- late by default: MODE 2 TXT OUTPUT costs about 1.2 ms a character, so a
  -- full page of text takes well over a second to appear and an early
  -- snapshot photographs it half-printed.
  { tonumber(os.getenv("SNAPAT") or "520"), nil, "SNAP" },
  { 760, function() note("-- leaving") down(QUIT) end },
  { 770, function() up(QUIT) end },
  { 860, nil, "END" },
}

-- |MIDINOTE and friends: typed, not played, because they are what a BASIC
-- program uses. One line at a time with room between them -- |MIDINOTE with a
-- duration blocks inside the RSX for as long as the note lasts.
RSXLINES = {
  '|MIDI',
  '|MIDIPROG,1,20',
  '|MIDINOTE,1,60,100',
  '|MIDINOTE,1,60,0',
  '|MIDINOTE,1,64,100,25',
  '|MIDICC,1,7,64',
  '|MIDIPROG,10,1',
  '|MIDINOTE,10,38,120,10',
  '|MIDINOTE,1,200,200',
  '|MIDINOTE,16,60,1',
  '|MIDINOTE,1,60',
  '|MIDIPANIC',
  '|MIDIOFF',
}
RSX = {}
for i, line in ipairs(RSXLINES) do
  local at = 300 + (i - 1) * 130
  RSX[#RSX + 1] = { at, function() note("-- type " .. line) NK:post_coded(line .. '{ENTER}') end }
end
RSX[#RSX + 1] = { 300 + #RSXLINES * 130 + 60, nil, "SNAP" }
RSX[#RSX + 1] = { 300 + #RSXLINES * 130 + 120, nil, "END" }

-- MIDI.BAS off the disc, which is the only way to find a syntax error in
-- it. KEYS is the menu choices to press, GAP the frames to give each one.
BASKEYS = os.getenv("KEYS") or "1247q"
BASGAP  = tonumber(os.getenv("GAP") or "400")
-- An ASCII BASIC file is loaded by feeding its lines through BASIC's editor,
-- which is SLOW: MIDI.BAS is 172 lines and takes about twenty seconds of
-- emulated time. Typing the next thing before that finishes does not queue
-- it -- the characters are swallowed into the load, and the tail of a DATA
-- line arrives as a program line of its own. That is where a phantom
-- "Operand missing in 67" came from, and it cost an hour.
BASSTART = tonumber(os.getenv("START") or "1800")
BAS = { { 260, function() NK:post_coded('{ENTER}') end },
        { 340, function() note('-- RUN"MIDI') NK:post_coded('RUN"MIDI{ENTER}') end } }
for i = 1, #BASKEYS do
  local k = BASKEYS:sub(i, i)
  BAS[#BAS + 1] = { BASSTART + (i - 1) * BASGAP,
                    function() note("-- menu key " .. k) NK:post_coded(k) end }
end
BAS[#BAS + 1] = { BASSTART + #BASKEYS * BASGAP + 100, nil, "SNAP" }
BAS[#BAS + 1] = { BASSTART + #BASKEYS * BASGAP + 160, nil, "END" }

-- TYPE="line one;line two" -- whatever you need to type, for looking at
-- what the machine actually has rather than guessing.
TYPED = { { 260, function() NK:post_coded('{ENTER}') end } }
do
  local i, at = 0, 340
  for line in (os.getenv("TYPE") or ""):gmatch("[^;]+") do
    i = i + 1
    -- A leading space, because natkeyboard drops the first character of a
    -- posted string often enough to matter: RUN arrived as UN once and
    -- LIST 60-80 as LI-80. BASIC ignores leading spaces, so the space is
    -- what gets lost instead of the command.
    TYPED[#TYPED + 1] = { at, function() note("-- type " .. line)
                                         NK:post_coded(' ' .. line .. '{ENTER}') end }
    at = at + tonumber(os.getenv("GAP") or "300")
  end
  TYPED[#TYPED + 1] = { at + 150, nil, "SNAP" }
  TYPED[#TYPED + 1] = { at + 210, nil, "END" }
end

PLAN = (os.getenv("PLAN") == "type") and TYPED
    or (os.getenv("PLAN") == "bas") and BAS
    or (os.getenv("PLAN") == "short") and SHORT
    or (os.getenv("PLAN") == "rsx") and RSX or FULL

F, snaps = 0, 0
NOTIFY = emu.add_machine_frame_notifier(function()
  F = F + 1
  for _, s in ipairs(PLAN) do
    if F == s[1] then
      if s[2] then s[2]() end
      if s[3] == "SNAP" then
        snaps = snaps + 1
        SCR:snapshot(string.format("%s/midipiano-%d.png",
                     os.getenv("SNAPDIR") or ".", snaps))
        note("-- screenshot " .. snaps)
      elseif s[3] == "END" then
        io.write("=== the MIDI |MIDIPIANO sent\n")
        for _, l in ipairs(log) do io.write("=== " .. l .. "\n") end
        if #log == 0 then io.write("=== NOTHING reached &FBEE\n") end
        io.write("=== done\n")
        manager.machine:exit()
      end
    end
  end
end)

GM = { "Acoustic Grand Piano","Bright Acoustic Piano","Electric Grand Piano",
"Honky-tonk Piano","Electric Piano 1","Electric Piano 2","Harpsichord","Clavi",
"Celesta","Glockenspiel","Music Box","Vibraphone","Marimba","Xylophone",
"Tubular Bells","Dulcimer","Drawbar Organ","Percussive Organ","Rock Organ",
"Church Organ","Reed Organ","Accordion","Harmonica","Tango Accordion",
"Acoustic Guitar (nylon)","Acoustic Guitar (steel)","Electric Guitar (jazz)",
"Electric Guitar (clean)","Electric Guitar (muted)","Overdriven Guitar",
"Distortion Guitar","Guitar Harmonics","Acoustic Bass",
"Electric Bass (finger)","Electric Bass (pick)","Fretless Bass","Slap Bass 1",
"Slap Bass 2","Synth Bass 1","Synth Bass 2","Violin","Viola","Cello",
"Contrabass","Tremolo Strings","Pizzicato Strings","Orchestral Harp","Timpani",
"String Ensemble 1","String Ensemble 2","Synth Strings 1","Synth Strings 2",
"Choir Aahs","Voice Oohs","Synth Voice","Orchestra Hit","Trumpet","Trombone",
"Tuba","Muted Trumpet","French Horn","Brass Section","Synth Brass 1",
"Synth Brass 2","Soprano Sax","Alto Sax","Tenor Sax","Baritone Sax","Oboe",
"English Horn","Bassoon","Clarinet","Piccolo","Flute","Recorder","Pan Flute",
"Blown Bottle","Shakuhachi","Whistle","Ocarina","Lead 1 (square)",
"Lead 2 (sawtooth)","Lead 3 (calliope)","Lead 4 (chiff)","Lead 5 (charang)",
"Lead 6 (voice)","Lead 7 (fifths)","Lead 8 (bass+lead)","Pad 1 (new age)",
"Pad 2 (warm)","Pad 3 (polysynth)","Pad 4 (choir)","Pad 5 (bowed)",
"Pad 6 (metallic)","Pad 7 (halo)","Pad 8 (sweep)","FX 1 (rain)",
"FX 2 (soundtrack)","FX 3 (crystal)","FX 4 (atmosphere)","FX 5 (brightness)",
"FX 6 (goblins)","FX 7 (echoes)","FX 8 (sci-fi)","Sitar","Banjo","Shamisen",
"Koto","Kalimba","Bag pipe","Fiddle","Shanai","Tinkle Bell","Agogo",
"Steel Drums","Woodblock","Taiko Drum","Melodic Tom","Synth Drum",
"Reverse Cymbal","Guitar Fret Noise","Breath Noise","Seashore","Bird Tweet",
"Telephone Ring","Helicopter","Applause","Gunshot" }

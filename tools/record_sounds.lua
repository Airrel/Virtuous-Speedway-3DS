-- Roteiro do BizHawk que grava os sons da ROM do usuário (tools/rom_sounds.py, Docs/06_Sound.md).
-- Só executa um roteiro: o rom_sounds.py escreve o arquivo (VR_SOUND_SCHEDULE) e roda o EmuHawk com o dump de
-- áudio (--dump-type=wave); este script aperta os botões e escreve na RAM do 68000 nos quadros pedidos e grava o
-- quadro de cada escrita em VR_SOUND_LOG.
--
-- Linhas do roteiro (números em decimal, endereços e valores em hexadecimal):
--   frames <total>                       quadros até sair
--   pad <quadro> <botão> <quadros>       segura "P1 <botão>"
--   w8 <quadro> <endereço> <valor>       escreve um byte na RAM do 68000 ($FF0000 + endereço)
--   w16 <quadro> <endereço> <valor>      escreve uma palavra (big-endian)
--   watch <endereço>                     grava no log a palavra nesse endereço a cada quadro (para conferir)

local DOMAIN = "68K RAM"
local schedule = os.getenv("VR_SOUND_SCHEDULE")
local logPath = os.getenv("VR_SOUND_LOG")

local total = 0
local pads, writes, watches = {}, {}, {}
for line in io.lines(schedule) do
  local w = {}
  for token in line:gmatch("%S+") do w[#w + 1] = token end
  if w[1] == "frames" then
    total = tonumber(w[2])
  elseif w[1] == "pad" then
    pads[#pads + 1] = {tonumber(w[2]), w[3], tonumber(w[4])}
  elseif w[1] == "w8" or w[1] == "w16" then
    local frame = tonumber(w[2])
    writes[frame] = writes[frame] or {}
    table.insert(writes[frame], {w[1], tonumber(w[3], 16), tonumber(w[4], 16)})
  elseif w[1] == "watch" then
    watches[#watches + 1] = tonumber(w[2], 16)
  end
end

pcall(client.speedmode, 6400)
pcall(client.invisibleemulation, true)

local log = io.open(logPath, "w")
for frame = 1, total do
  local pad = {}
  for _, p in ipairs(pads) do
    if frame >= p[1] and frame < p[1] + p[3] then pad["P1 " .. p[2]] = true end
  end
  joypad.set(pad)
  for _, w in ipairs(writes[frame] or {}) do
    if w[1] == "w8" then
      memory.writebyte(w[2], w[3], DOMAIN)
    else
      memory.write_u16_be(w[2], w[3], DOMAIN)
    end
    log:write(string.format("%d %s %04X %X\n", frame, w[1], w[2], w[3]))
  end
  if #watches > 0 then
    local values = {}
    for i, a in ipairs(watches) do values[i] = string.format("%04X", memory.read_u16_be(a, DOMAIN)) end
    log:write(frame, " watch ", table.concat(values, " "), "\n")
  end
  emu.frameadvance()
end
log:close()
client.exit()

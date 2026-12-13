#include "DspFirmware.h"
#include <3ds.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <vector>

namespace vraudio
{
    namespace
    {
        //O caminho que todo homebrew com o libctru usa (o mesmo que o DSP1 grava): compartilhado entre os jogos.
        const char* const FirmwarePath = "sdmc:/3ds/dspfirm.cdc";
        const char* const TempPath = "sdmc:/3ds/dspfirm.cdc.tmp";
        const char* message = "";
        //O extraído fica na memória enquanto o jogo roda (ndspUseComponent): o ndsp o usa no ndspInit e de novo ao
        //voltar do modo de espera, e assim o som funciona mesmo se a gravação falhar.
        std::vector<u8> component;

        //O Menu HOME de cada região (o DSP1 tenta nesta ordem): EUA, Japão, Europa, China, Coreia, Taiwan.
        const u64 HomeMenus[] = {
            0x0004003000008F02ULL, 0x0004003000008202ULL, 0x0004003000009802ULL,
            0x000400300000A102ULL, 0x000400300000A902ULL, 0x000400300000B102ULL,
        };
        //O arquivo de conteúdo de um título (o "SaveDataAndContent" do fs), lido pelo caminho binário do ExeFS.
        const FS_ArchiveID TitleContentArchive = (FS_ArchiveID)0x2345678A;

        u32 Le32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }

        //O .code do ExeFS do título (NAND).
        bool ReadCode(u64 title, std::vector<u8>& out)
        {
            u32 archivePath[4] = { (u32)title, (u32)(title >> 32), MEDIATYPE_NAND, 0 };
            u32 filePath[5] = { 0, 0, 2, 0x646F632E, 0x00000065 };   //tipo 0, ExeFS, ".code"
            FS_Path archive = { PATH_BINARY, sizeof archivePath, archivePath };
            FS_Path file = { PATH_BINARY, sizeof filePath, filePath };
            Handle handle = 0;
            if (R_FAILED(FSUSER_OpenFileDirectly(&handle, TitleContentArchive, archive, file, FS_OPEN_READ, 0)))
                return false;
            u64 size = 0;
            bool ok = R_SUCCEEDED(FSFILE_GetSize(handle, &size)) && size > 8 && size < (32u << 20);
            if (ok)
            {
                out.resize((size_t)size);
                u32 read = 0;
                ok = R_SUCCEEDED(FSFILE_Read(handle, &read, 0, out.data(), (u32)size)) && read == size;
            }
            FSFILE_Close(handle);
            return ok;
        }

        //A compressão do ExeFS (LZSS de trás para a frente; o rodapé de 8 bytes diz o tamanho extra e onde ela termina).
        bool Decompress(const std::vector<u8>& in, std::vector<u8>& out)
        {
            u32 size = (u32)in.size();
            const u8* footer = in.data() + size - 8;
            u32 topAndBottom = Le32(footer), extra = Le32(footer + 4);
            if (extra == 0 || extra > (32u << 20))
                return false;
            u32 total = size + extra;
            out.assign(total, 0);
            std::memcpy(out.data(), in.data(), size);
            u32 index = size - ((topAndBottom >> 24) & 0xFF);
            u32 stop = size - (topAndBottom & 0xFFFFFF);
            if (index > size || stop > size)
                return false;
            u32 outIndex = total;
            const u8* src = in.data();
            u8* dst = out.data();
            while (index > stop)
            {
                u8 control = src[--index];
                for (int i = 0; i < 8; i++)
                {
                    if (index <= stop || outIndex == 0)
                        break;
                    if (control & 0x80)
                    {
                        if (index < 2)
                            return false;
                        index -= 2;
                        u32 segment = src[index] | src[index + 1] << 8;
                        u32 length = ((segment >> 12) & 15) + 3;
                        u32 offset = (segment & 0x0FFF) + 2;
                        if (outIndex < length)
                            return false;
                        for (u32 j = 0; j < length; j++)
                        {
                            if (outIndex + offset >= total)
                                return false;
                            u8 data = dst[outIndex + offset];
                            dst[--outIndex] = data;
                        }
                    }
                    else
                    {
                        if (outIndex < 1 || index < 1)
                            return false;
                        dst[--outIndex] = src[--index];
                    }
                    control <<= 1;
                }
            }
            return true;
        }

        //SHA-256 (FIPS 180-4), para conferir as seções do componente.
        struct Sha256
        {
            u32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
            static u32 Rotr(u32 x, int n) { return x >> n | x << (32 - n); }
            void Block(const u8* p)
            {
                static const u32 K[64] = {
                    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
                    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
                    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
                    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
                    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
                };
                u32 w[64];
                for (int i = 0; i < 16; i++)
                    w[i] = (u32)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
                for (int i = 16; i < 64; i++)
                {
                    u32 s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                    u32 s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
                }
                u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
                for (int i = 0; i < 64; i++)
                {
                    u32 t1 = k + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
                    u32 t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                    k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
                }
                h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
            }
            void Hash(const u8* data, u32 size, u8* out)
            {
                u32 full = size / 64 * 64;
                for (u32 i = 0; i < full; i += 64)
                    Block(data + i);
                u8 tail[128] = {};
                u32 rest = size - full;
                std::memcpy(tail, data + full, rest);
                tail[rest] = 0x80;
                u32 blocks = rest + 9 > 64 ? 2 : 1;
                u64 bits = (u64)size * 8;
                for (int i = 0; i < 8; i++)
                    tail[blocks * 64 - 1 - i] = (u8)(bits >> (8 * i));
                for (u32 i = 0; i < blocks; i++)
                    Block(tail + 64 * i);
                for (int i = 0; i < 8; i++)
                    for (int j = 0; j < 4; j++)
                        out[4 * i + j] = (u8)(h[i] >> (24 - 8 * j));
            }
        };

        //O componente: assinatura de 0x100 bytes, "DSP1" em +0x100, tamanho em +0x104 e, a partir de +0x120, até 10
        //seções de 0x30 bytes (deslocamento em +0, tamanho em +8, SHA-256 em +0x10). Prefere o candidato com os hashes
        //certos; sem nenhum, fica com o primeiro de cabeçalho coerente (o DSP1 grava mesmo com os hashes errados).
        bool FindComponent(const std::vector<u8>& code, u32& start, u32& size, bool& verified)
        {
            const u8* data = code.data();
            u32 total = (u32)code.size();
            bool fallback = false;
            for (u32 i = 0x100; i + 8 <= total; i++)
            {
                if (std::memcmp(data + i, "DSP1", 4) != 0)
                    continue;
                u32 base = i - 0x100, length = Le32(data + i + 4);
                if (length < 0x400 || length > 0x40000 || base + length > total)
                    continue;
                const u8* component = data + base;
                bool hashed = false, ok = true;
                for (int s = 0; s < 10 && ok; s++)
                {
                    const u8* section = component + 0x120 + 0x30 * s;
                    u32 offset = Le32(section), bytes = Le32(section + 8);
                    if (bytes == 0)
                        break;
                    if (offset + bytes > length)
                    {
                        ok = false;
                        break;
                    }
                    u8 hash[32];
                    Sha256 sha;
                    sha.Hash(component + offset, bytes, hash);
                    ok = std::memcmp(hash, section + 0x10, 32) == 0;
                    hashed = true;
                }
                if (ok && hashed)
                {
                    start = base;
                    size = length;
                    verified = true;
                    return true;
                }
                if (!fallback)
                {
                    fallback = true;
                    start = base;
                    size = length;
                }
            }
            verified = false;
            return fallback;
        }

        bool Save(const u8* data, u32 size)
        {
            mkdir("sdmc:/3ds", 0777);
            FILE* f = std::fopen(TempPath, "wb");
            if (!f)
                return false;
            bool ok = std::fwrite(data, 1, size, f) == size;
            ok = std::fclose(f) == 0 && ok;
            //Grava num temporário e só depois troca o nome: um arquivo cortado faria o ndspInit falhar sempre.
            if (ok)
                ok = std::rename(TempPath, FirmwarePath) == 0;
            if (!ok)
                std::remove(TempPath);
            return ok;
        }
    }

    DspFirmwareStatus EnsureDspFirmware()
    {
        struct stat st;
        if (stat(FirmwarePath, &st) == 0 && st.st_size > 0)
        {
            message = "firmware do DSP no SD";
            return DspFirmwareStatus::Present;
        }
        message = "sem o Menu HOME para extrair";
        for (u64 title : HomeMenus)
        {
            std::vector<u8> code, plain;
            if (!ReadCode(title, code))
                continue;
            u32 start = 0, size = 0;
            bool verified = false;
            //O .code do Menu HOME vem comprimido; sem a compressão, procura no arquivo como está.
            const std::vector<u8>* source = nullptr;
            if (Decompress(code, plain) && FindComponent(plain, start, size, verified))
                source = &plain;
            else if (FindComponent(code, start, size, verified))
                source = &code;
            if (!source)
            {
                message = "componente do DSP nao achado no Menu HOME";
                continue;
            }
            component.assign(source->begin() + start, source->begin() + start + size);
            //As máscaras que o libctru usa para o arquivo que ele mesmo lê (ndsp.c).
            ndspUseComponent(component.data(), size, 0xFF, 0x7F);
            //Sem conseguir gravar, o som funciona nesta execução e a extração se repete na próxima.
            if (!Save(component.data(), size))
                message = "firmware do DSP extraido, mas nao gravado no SD";
            else
                message = verified ? "firmware do DSP extraido do console" : "firmware do DSP extraido (hashes nao conferem)";
            return DspFirmwareStatus::Extracted;
        }
        return DspFirmwareStatus::Failed;
    }

    const char* DspFirmwareMessage()
    {
        return message;
    }
}

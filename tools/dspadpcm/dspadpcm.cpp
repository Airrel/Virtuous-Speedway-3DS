//Codificador DSP-ADPCM (o formato que o DSP do 3DS toca direto pelo ndsp), para o
//tools/convert_sounds.py. Algoritmo padrão do DSPADPCM da Nintendo, na forma publicada pelo dsptool de
//Jack Andersen (gc-dspadpcm-encode, domínio público): 8 pares de coeficientes por canal achados pela
//correlação do sinal, e cada quadro de 14 amostras (8 bytes) codificado com o par e a escala de menor erro.
//
//Uso: dspadpcm <saída .vrs> <taxa> <loop> <pcm do canal 0> [pcm do canal 1]
//  pcm = int16 little-endian cru, mono. Formato do .vrs: Docs/03_Data.md.
//  loop: 0 ou 1 grava a versão 1 com esse valor (a flag de laço); um número maior, múltiplo de 14, é o ponto do laço
//  (a amostra onde a música recomeça, tools/rom_sounds.py) e grava a versão 2, com o estado ADPCM nesse ponto.
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

typedef double tvec[3];

namespace
{
    void InnerProductMerge(tvec vecOut, const short pcmBuf[28])
    {
        for (int i = 0; i <= 2; i++)
        {
            vecOut[i] = 0.0;
            for (int x = 0; x < 14; x++)
                vecOut[i] -= pcmBuf[14 + x - i] * (double)pcmBuf[14 + x];
        }
    }

    void OuterProductMerge(tvec mtxOut[3], const short pcmBuf[28])
    {
        for (int x = 0; x <= 2; x++)
            for (int y = 0; y <= 2; y++)
            {
                mtxOut[x][y] = 0.0;
                for (int z = 0; z < 14; z++)
                    mtxOut[x][y] += pcmBuf[14 + z - x] * (double)pcmBuf[14 + z - y];
            }
    }

    bool AnalyzeRanges(tvec mtx[3], int* vecIdxsOut)
    {
        double recips[3];
        double val, tmp, min, max;
        for (int x = 1; x <= 2; x++)
        {
            val = std::fmax(std::fabs(mtx[x][1]), std::fabs(mtx[x][2]));
            if (val < DBL_EPSILON)
                return true;
            recips[x] = 1.0 / val;
        }
        int maxIndex = 0;
        for (int i = 1; i <= 2; i++)
        {
            for (int x = 1; x < i; x++)
            {
                tmp = mtx[x][i];
                for (int y = 1; y < x; y++)
                    tmp -= mtx[x][y] * mtx[y][i];
                mtx[x][i] = tmp;
            }
            val = 0.0;
            for (int x = i; x <= 2; x++)
            {
                tmp = mtx[x][i];
                for (int y = 1; y < i; y++)
                    tmp -= mtx[x][y] * mtx[y][i];
                mtx[x][i] = tmp;
                tmp = std::fabs(tmp) * recips[x];
                if (tmp >= val)
                {
                    val = tmp;
                    maxIndex = x;
                }
            }
            if (maxIndex != i)
            {
                for (int y = 1; y <= 2; y++)
                {
                    tmp = mtx[maxIndex][y];
                    mtx[maxIndex][y] = mtx[i][y];
                    mtx[i][y] = tmp;
                }
                recips[maxIndex] = recips[i];
            }
            vecIdxsOut[i] = maxIndex;
            if (mtx[i][i] == 0.0)
                return true;
            if (i != 2)
            {
                tmp = 1.0 / mtx[i][i];
                for (int x = i + 1; x <= 2; x++)
                    mtx[x][i] *= tmp;
            }
        }
        min = 1.0e10;
        max = 0.0;
        for (int i = 1; i <= 2; i++)
        {
            tmp = std::fabs(mtx[i][i]);
            if (tmp < min) min = tmp;
            if (tmp > max) max = tmp;
        }
        return min / max < 1.0e-10;
    }

    void BidirectionalFilter(tvec mtx[3], const int* vecIdxs, tvec vecOut)
    {
        double tmp;
        for (int i = 1, x = 0; i < 3; i++)
        {
            int index = vecIdxs[i];
            tmp = vecOut[index];
            vecOut[index] = vecOut[i];
            if (x != 0)
                for (int y = x; y <= i - 1; y++)
                    tmp -= vecOut[y] * mtx[i][y];
            else if (tmp != 0.0)
                x = i;
            vecOut[i] = tmp;
        }
        for (int i = 2; i > 0; i--)
        {
            tmp = vecOut[i];
            for (int y = i + 1; y < 3; y++)
                tmp -= vecOut[y] * mtx[i][y];
            vecOut[i] = tmp / mtx[i][i];
        }
        vecOut[0] = 1.0;
    }

    bool QuadraticMerge(tvec inOutVec)
    {
        double v2 = inOutVec[2];
        double tmp = 1.0 - (v2 * v2);
        if (tmp == 0.0)
            return true;
        double v0 = (inOutVec[0] - (v2 * v2)) / tmp;
        double v1 = (inOutVec[1] - (inOutVec[1] * v2)) / tmp;
        inOutVec[0] = v0;
        inOutVec[1] = v1;
        return std::fabs(v1) > 1.0;
    }

    void FinishRecord(tvec in, tvec out)
    {
        for (int z = 1; z <= 2; z++)
        {
            if (in[z] >= 1.0)
                in[z] = 0.9999999999;
            else if (in[z] <= -1.0)
                in[z] = -0.9999999999;
        }
        out[0] = 1.0;
        out[1] = (in[2] * in[1]) + in[1];
        out[2] = in[2];
    }

    void MatrixFilter(const tvec src, tvec dst)
    {
        tvec mtx[3];
        mtx[2][0] = 1.0;
        for (int i = 1; i <= 2; i++)
            mtx[2][i] = -src[i];
        for (int i = 2; i > 0; i--)
        {
            double val = 1.0 - (mtx[i][i] * mtx[i][i]);
            for (int y = 1; y <= i; y++)
                mtx[i - 1][y] = ((mtx[i][i] * mtx[i][y]) + mtx[i][y]) / val;
        }
        dst[0] = 1.0;
        for (int i = 1; i <= 2; i++)
        {
            dst[i] = 0.0;
            for (int y = 1; y <= i; y++)
                dst[i] += mtx[i][y] * dst[i - y];
        }
    }

    void MergeFinishRecord(const tvec src, tvec dst)
    {
        tvec tmp;
        double val = src[0];
        dst[0] = 1.0;
        for (int i = 1; i <= 2; i++)
        {
            double v2 = 0.0;
            for (int y = 1; y < i; y++)
                v2 += dst[y] * src[i - y];
            if (val > 0.0)
                dst[i] = -(v2 + src[i]) / val;
            else
                dst[i] = 0.0;
            tmp[i] = dst[i];
            for (int y = 1; y < i; y++)
                dst[y] += dst[i] * dst[i - y];
            val *= 1.0 - (dst[i] * dst[i]);
        }
        FinishRecord(tmp, dst);
    }

    double ContrastVectors(const tvec source1, const tvec source2)
    {
        double val = (source2[2] * source2[1] + -source2[1]) / (1.0 - source2[2] * source2[2]);
        double val1 = (source1[0] * source1[0]) + (source1[1] * source1[1]) + (source1[2] * source1[2]);
        double val2 = (source1[0] * source1[1]) + (source1[1] * source1[2]);
        double val3 = source1[0] * source1[2];
        return val1 + (2.0 * val * val2) + (2.0 * (-source2[1] * val + -source2[2]) * val3);
    }

    void FilterRecords(tvec vecBest[8], int exp, const tvec* records, int recordCount)
    {
        tvec bufferList[8];
        int buffer1[8];
        tvec buffer2;
        for (int x = 0; x < 2; x++)
        {
            for (int y = 0; y < exp; y++)
            {
                buffer1[y] = 0;
                for (int i = 0; i <= 2; i++)
                    bufferList[y][i] = 0.0;
            }
            for (int z = 0; z < recordCount; z++)
            {
                int index = 0;
                double value = 1.0e30;
                for (int i = 0; i < exp; i++)
                {
                    double tempVal = ContrastVectors(vecBest[i], records[z]);
                    if (tempVal < value)
                    {
                        value = tempVal;
                        index = i;
                    }
                }
                buffer1[index]++;
                MatrixFilter(records[z], buffer2);
                for (int i = 0; i <= 2; i++)
                    bufferList[index][i] += buffer2[i];
            }
            for (int i = 0; i < exp; i++)
                if (buffer1[i] > 0)
                    for (int y = 0; y <= 2; y++)
                        bufferList[i][y] /= buffer1[i];
            for (int i = 0; i < exp; i++)
                MergeFinishRecord(bufferList[i], vecBest[i]);
        }
    }

    short Coef(double d)
    {
        if (d > 0.0)
            return d > 32767.0 ? 32767 : (short)std::lround(d);
        return d < -32768.0 ? -32768 : (short)std::lround(d);
    }

    void CorrelateCoefs(const short* source, int samples, short coefsOut[16])
    {
        const int blockSamples = 0x3800;
        std::vector<short> blockBuffer(blockSamples + 14);
        short pcmHistBuffer[28] = {};
        tvec vec1, vec2, mtx[3];
        int vecIdxs[3];
        std::vector<tvec> records((samples + 13) / 14 * 2 + 1);
        int recordCount = 0;
        tvec vecBest[8];

        for (int x = samples; x > 0;)
        {
            int frameSamples;
            if (x > blockSamples)
            {
                frameSamples = blockSamples;
                x -= blockSamples;
            }
            else
            {
                frameSamples = x;
                for (int z = 0; z < 14 && z + frameSamples < blockSamples; z++)
                    blockBuffer[frameSamples + z] = 0;
                x = 0;
            }
            std::memcpy(blockBuffer.data(), source, frameSamples * sizeof(short));
            source += frameSamples;
            for (int i = 0; i < frameSamples;)
            {
                for (int z = 0; z < 14; z++)
                    pcmHistBuffer[z] = pcmHistBuffer[14 + z];
                for (int z = 0; z < 14; z++)
                    pcmHistBuffer[14 + z] = blockBuffer[i++];
                InnerProductMerge(vec1, pcmHistBuffer);
                if (std::fabs(vec1[0]) > 10.0)
                {
                    OuterProductMerge(mtx, pcmHistBuffer);
                    if (!AnalyzeRanges(mtx, vecIdxs))
                    {
                        BidirectionalFilter(mtx, vecIdxs, vec1);
                        if (!QuadraticMerge(vec1))
                        {
                            FinishRecord(vec1, records[recordCount]);
                            recordCount++;
                        }
                    }
                }
            }
        }

        vec1[0] = 1.0;
        vec1[1] = 0.0;
        vec1[2] = 0.0;
        for (int z = 0; z < recordCount; z++)
        {
            MatrixFilter(records[z], vecBest[0]);
            for (int y = 1; y <= 2; y++)
                vec1[y] += vecBest[0][y];
        }
        for (int y = 1; y <= 2; y++)
            vec1[y] /= recordCount ? recordCount : 1;
        MergeFinishRecord(vec1, vecBest[0]);

        int exp = 1;
        for (int w = 0; w < 3;)
        {
            vec2[0] = 0.0;
            vec2[1] = -1.0;
            vec2[2] = 0.0;
            for (int i = 0; i < exp; i++)
                for (int y = 0; y <= 2; y++)
                    vecBest[exp + i][y] = (0.01 * vec2[y]) + vecBest[i][y];
            ++w;
            exp = 1 << w;
            FilterRecords(vecBest, exp, records.data(), recordCount);
        }

        for (int z = 0; z < 8; z++)
        {
            coefsOut[z * 2] = Coef(-vecBest[z][1] * 2048.0);
            coefsOut[z * 2 + 1] = Coef(-vecBest[z][2] * 2048.0);
        }
    }

    int Clamp16(int v) { return v >= 32767 ? 32767 : (v <= -32768 ? -32768 : v); }

    void EncodeFrame(short pcmInOut[16], int sampleCount, unsigned char adpcmOut[8], const short coefsIn[8][2])
    {
        int inSamples[8][16];
        int outSamples[8][14];
        int scale[8];
        double distAccum[8];
        for (int i = 0; i < 8; i++)
        {
            inSamples[i][0] = pcmInOut[0];
            inSamples[i][1] = pcmInOut[1];
            int distance = 0;
            for (int s = 0; s < sampleCount; s++)
            {
                int v1 = ((pcmInOut[s] * coefsIn[i][1]) + (pcmInOut[s + 1] * coefsIn[i][0])) / 2048;
                inSamples[i][s + 2] = v1;
                int v3 = Clamp16(pcmInOut[s + 2] - v1);
                if (std::abs(v3) > std::abs(distance))
                    distance = v3;
            }
            for (scale[i] = 0; scale[i] <= 12 && (distance > 7 || distance < -8); scale[i]++, distance /= 2)
            {
            }
            scale[i] = scale[i] <= 1 ? -1 : scale[i] - 2;
            int index;
            do
            {
                scale[i]++;
                distAccum[i] = 0.0;
                index = 0;
                for (int s = 0; s < sampleCount; s++)
                {
                    int v1 = (inSamples[i][s] * coefsIn[i][1]) + (inSamples[i][s + 1] * coefsIn[i][0]);
                    int v2 = ((pcmInOut[s + 2] << 11) - v1) / 2048;
                    int v3 = v2 > 0 ? (int)((double)v2 / (1 << scale[i]) + 0.4999999f)
                                    : (int)((double)v2 / (1 << scale[i]) - 0.4999999f);
                    if (v3 < -8)
                    {
                        if (index < (v3 = -8 - v3))
                            index = v3;
                        v3 = -8;
                    }
                    else if (v3 > 7)
                    {
                        if (index < (v3 -= 7))
                            index = v3;
                        v3 = 7;
                    }
                    outSamples[i][s] = v3;
                    v1 = (v1 + ((v3 * (1 << scale[i])) << 11) + 1024) >> 11;
                    inSamples[i][s + 2] = v2 = Clamp16(v1);
                    v3 = pcmInOut[s + 2] - v2;
                    distAccum[i] += v3 * (double)v3;
                }
                for (int x = index + 8; x > 256; x >>= 1)
                    if (++scale[i] >= 12)
                        scale[i] = 11;
            } while (scale[i] < 12 && index > 1);
        }
        int bestIndex = 0;
        double min = DBL_MAX;
        for (int i = 0; i < 8; i++)
            if (distAccum[i] < min)
            {
                min = distAccum[i];
                bestIndex = i;
            }
        for (int s = 0; s < sampleCount; s++)
            pcmInOut[s + 2] = (short)inSamples[bestIndex][s + 2];
        adpcmOut[0] = (unsigned char)((bestIndex << 4) | (scale[bestIndex] & 0xF));
        for (int s = sampleCount; s < 14; s++)
            outSamples[bestIndex][s] = 0;
        for (int y = 0; y < 7; y++)
            adpcmOut[y + 1] = (unsigned char)((outSamples[bestIndex][y * 2] << 4) | (outSamples[bestIndex][y * 2 + 1] & 0xF));
    }

    //O estado do decodificador no começo de um quadro: o byte de preditor/escala e os dois últimos valores.
    struct LoopContext { unsigned short predScale; short history0, history1; };

    std::vector<unsigned char> Encode(const std::vector<short>& pcm, short coefs[16], uint32_t loopStart,
                                      LoopContext& loop)
    {
        CorrelateCoefs(pcm.data(), (int)pcm.size(), coefs);
        short pairs[8][2];
        std::memcpy(pairs, coefs, sizeof pairs);
        int frames = ((int)pcm.size() + 13) / 14;
        std::vector<unsigned char> out(frames * 8);
        short conv[16] = {};
        for (int p = 0; p < frames; p++)
        {
            int n = (int)pcm.size() - p * 14;
            if (n > 14)
                n = 14;
            for (int s = 0; s < n; s++)
                conv[s + 2] = pcm[p * 14 + s];
            //conv[0..1] = os dois últimos valores decodificados do quadro anterior (o mais recente em conv[1]).
            bool atLoop = loopStart && (uint32_t)p * 14 == loopStart;
            if (atLoop)
            {
                loop.history0 = conv[1];
                loop.history1 = conv[0];
            }
            EncodeFrame(conv, n, &out[p * 8], pairs);
            if (atLoop)
                loop.predScale = out[p * 8];
            conv[0] = conv[14];
            conv[1] = conv[15];
        }
        return out;
    }

    bool ReadPcm(const char* path, std::vector<short>& out)
    {
        FILE* f = std::fopen(path, "rb");
        if (!f)
            return false;
        std::fseek(f, 0, SEEK_END);
        long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        out.resize(n / 2);
        bool ok = std::fread(out.data(), 2, out.size(), f) == out.size();
        std::fclose(f);
        return ok;
    }

    void Put32(std::vector<unsigned char>& b, uint32_t v)
    {
        for (int i = 0; i < 4; i++)
            b.push_back((unsigned char)(v >> (8 * i)));
    }

    void Put16(std::vector<unsigned char>& b, uint16_t v)
    {
        b.push_back((unsigned char)v);
        b.push_back((unsigned char)(v >> 8));
    }
}

int main(int argc, char** argv)
{
    if (argc < 5 || argc > 6)
    {
        std::fprintf(stderr, "uso: dspadpcm <saida.vrs> <taxa> <loop 0/1> <canal0.pcm> [canal1.pcm]\n");
        return 2;
    }
    int channels = argc - 4;
    std::vector<short> pcm[2];
    for (int c = 0; c < channels; c++)
        if (!ReadPcm(argv[4 + c], pcm[c]) || (c && pcm[c].size() != pcm[0].size()))
        {
            std::fprintf(stderr, "erro lendo %s\n", argv[4 + c]);
            return 1;
        }
    //Cabeçalho (Docs/03_Data.md): "VRSN", versão, canais, taxa, amostras, loop, bytes por canal; por canal os 16
    //coeficientes, o byte do 1º quadro (preditor/escala) e o histórico inicial (0, 0); depois os dados de cada
    //canal, um depois do outro, cada um alinhado em 32 bytes do começo do arquivo.
    //Versão 2 (com o ponto do laço): o campo loop é a amostra do ponto, e logo depois dos dois canais vêm 2 x 3
    //palavras com o estado ADPCM nele (preditor/escala, último e penúltimo valor), dentro do espaço que o
    //alinhamento de 32 bytes já deixava; os dados ficam no mesmo lugar da versão 1.
    uint32_t loopArg = (uint32_t)std::strtoul(argv[3], nullptr, 10);
    uint32_t loopStart = loopArg > 1 ? loopArg : 0;
    if (loopStart && (loopStart % 14 || loopStart >= pcm[0].size()))
    {
        std::fprintf(stderr, "ponto do laço %u: precisa ser múltiplo de 14 e menor que %u\n", loopStart,
                     (unsigned)pcm[0].size());
        return 2;
    }
    std::vector<unsigned char> data[2];
    short coefs[2][16];
    LoopContext loop[2] = {};
    for (int c = 0; c < channels; c++)
        data[c] = Encode(pcm[c], coefs[c], loopStart, loop[c]);
    uint32_t bytes = (uint32_t)data[0].size();
    std::vector<unsigned char> out;
    out.insert(out.end(), { 'V', 'R', 'S', 'N' });
    Put16(out, loopStart ? 2 : 1);
    Put16(out, (uint16_t)channels);
    Put32(out, (uint32_t)std::atoi(argv[2]));
    Put32(out, (uint32_t)pcm[0].size());
    Put32(out, loopArg);
    Put32(out, bytes);
    for (int c = 0; c < 2; c++)
    {
        for (int i = 0; i < 16; i++)
            Put16(out, c < channels ? (uint16_t)coefs[c][i] : 0);
        Put16(out, c < channels && bytes ? data[c][0] : 0);
        Put16(out, 0);
        Put16(out, 0);
        Put16(out, 0);
    }
    if (loopStart)
        for (int c = 0; c < 2; c++)
        {
            Put16(out, loop[c].predScale);
            Put16(out, (uint16_t)loop[c].history0);
            Put16(out, (uint16_t)loop[c].history1);
        }
    for (int c = 0; c < channels; c++)
    {
        while (out.size() % 32)
            out.push_back(0);
        out.insert(out.end(), data[c].begin(), data[c].end());
    }
    FILE* f = std::fopen(argv[1], "wb");
    if (!f || std::fwrite(out.data(), 1, out.size(), f) != out.size())
    {
        std::fprintf(stderr, "erro gravando %s\n", argv[1]);
        return 1;
    }
    std::fclose(f);
    return 0;
}

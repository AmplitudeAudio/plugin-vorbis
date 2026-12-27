// Copyright (c) 2026-present Sparky Studios. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <cmath>
#include <fstream>
#include <iostream>
#include <random>

#include <src/Codec.h>

namespace
{
    constexpr AmUInt32 kSampleRate = 48000;
    constexpr AmUInt64 kFrames = 50000;

    int gFailures = 0;

    void Expect(bool condition, const char* what, int detail)
    {
        if (condition)
            return;

        ++gFailures;
        std::cerr << "[KO] " << what << " (" << detail << ")" << std::endl;
    }

    AudioBuffer MakeTones(AmUInt16 channels)
    {
        // Each channel has its own level and tone, to tell them apart. Tones are low because Vorbis cuts the LFE at 250 Hz.
        AudioBuffer buffer(kFrames, channels);
        for (AmUInt16 c = 0; c < channels; ++c)
            for (AmUInt64 i = 0; i < kFrames; ++i)
                buffer[c][i] = 0.1f * static_cast<AmReal32>(c + 1) * std::sin((0.01f + 0.002f * static_cast<AmReal32>(c)) * static_cast<AmReal32>(i));

        return buffer;
    }

    bool Encode(VorbisCodec& codec, const char* path, AudioBuffer& buffer, AmUInt16 bits)
    {
        SoundFormat format{};
        format.SetAll(
            kSampleRate, buffer.GetChannelCount(), bits, kFrames, buffer.GetChannelCount() * sizeof(AmReal32),
            eAudioSampleFormat_Float32);

        auto encoder = codec.CreateEncoder();
        encoder->SetFormat(format);
        if (!encoder->Open(std::make_shared<DiskFile>(path, eFileOpenMode_Write)))
            return false;

        const bool written = encoder->Write(&buffer, 0, kFrames) == kFrames;
        return encoder->Close() && written;
    }

    double Difference(const AudioBuffer& a, AmUInt64 aOffset, const AudioBuffer& b, AmUInt64 bOffset, AmUInt64 frames)
    {
        double worst = 0.0;
        for (AmUInt16 c = 0; c < a.GetChannelCount(); ++c)
            for (AmUInt64 i = 0; i < frames; ++i)
                worst = std::max(worst, static_cast<double>(std::abs(a[c][aOffset + i] - b[c][bOffset + i])));

        return worst;
    }

    void TestStreaming(Codec::Decoder& decoder, const AudioBuffer& loaded, AmUInt64 chunk)
    {
        AudioBuffer buffer(chunk + 10, loaded.GetChannelCount());

        // Out of order, and written after an offset in the buffer.
        for (const AmUInt64 position : { AmUInt64(20000), AmUInt64(0), chunk, kFrames - chunk })
        {
            const AmUInt64 read = decoder.Stream(&buffer, 10, position, chunk);
            Expect(read == chunk, "a chunk is read in full", static_cast<int>(position));
            Expect(Difference(loaded, position, buffer, 10, read) < 1e-6, "a chunk is the same as in the loaded file", static_cast<int>(position));
        }

        Expect(decoder.Stream(&buffer, 0, kFrames - 100, chunk) == 100, "the last chunk stops at the end", static_cast<int>(chunk));
        Expect(decoder.Stream(&buffer, 0, kFrames + 100, chunk) == 0, "there is nothing after the end", static_cast<int>(chunk));
        Expect(decoder.Stream(&buffer, 0, 0, chunk) == chunk, "the decoder still works after that", static_cast<int>(chunk));

        Expect(decoder.Seek(500), "seeking alone works", static_cast<int>(chunk));
        Expect(decoder.Stream(&buffer, 0, 500, chunk) == chunk, "streaming works after seeking", static_cast<int>(chunk));
        Expect(Difference(loaded, 500, buffer, 0, chunk) < 1e-6, "streaming is right after seeking", static_cast<int>(chunk));
    }

    // How much two channels have the same shape, whatever their levels, from 0 to 1.
    double Likeness(const AmReal32* a, const AmReal32* b)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (AmUInt64 i = 0; i < kFrames; ++i)
        {
            ab += static_cast<double>(a[i]) * b[i];
            aa += static_cast<double>(a[i]) * a[i];
            bb += static_cast<double>(b[i]) * b[i];
        }

        return aa > 0.0 && bb > 0.0 ? ab / std::sqrt(aa * bb) : 0.0;
    }

    double Level(const AmReal32* channel)
    {
        double sum = 0.0;
        for (AmUInt64 i = 0; i < kFrames; ++i)
            sum += static_cast<double>(channel[i]) * channel[i];

        return std::sqrt(2.0 * sum / static_cast<double>(kFrames));
    }

    // Reads a file without the plugin, in the channel order of Vorbis.
    std::vector<std::vector<AmReal32>> ReadWithoutPlugin(const char* path)
    {
        std::vector<std::vector<AmReal32>> channels;
        OggVorbis_File file;
        if (ov_fopen(path, &file) != 0)
            return channels;

        channels.resize(ov_info(&file, -1)->channels);

        float** data = nullptr;
        long frames = 0;
        while ((frames = ov_read_float(&file, &data, 4096, nullptr)) > 0)
            for (AmSize c = 0; c < channels.size(); ++c)
                channels[c].insert(channels[c].end(), data[c], data[c] + frames);

        for (auto& channel : channels)
            channel.resize(kFrames);

        ov_clear(&file);
        return channels;
    }

    // Where the speakers of the engine are in a Vorbis file.
    void TestSpeakers(const char* path, const AudioBuffer& source)
    {
        const AmUInt16 count = source.GetChannelCount();
        const std::vector<AmUInt16> order =
            count == 6 ? std::vector<AmUInt16>{ 0, 2, 1, 5, 3, 4 } : std::vector<AmUInt16>{ 0, 2, 1, 7, 5, 6, 3, 4 };

        const auto channels = ReadWithoutPlugin(path);
        Expect(channels.size() == count, "the file has all its channels", count);

        for (AmUInt16 c = 0; c < count && c < channels.size(); ++c)
            Expect(Likeness(source[c].begin(), channels[order[c]].data()) > 0.98, "each speaker is where Vorbis expects it", c);
    }

    bool EncodeNoise(VorbisCodec& codec, const char* path)
    {
        std::minstd_rand random(1);
        std::uniform_real_distribution<AmReal32> noise(-0.5f, 0.5f);

        AudioBuffer buffer(kFrames, 2);
        for (AmUInt16 c = 0; c < 2; ++c)
            for (AmUInt64 i = 0; i < kFrames; ++i)
                buffer[c][i] = noise(random);

        return Encode(codec, path, buffer, 16);
    }

    void Damage(const char* path, double from, double to)
    {
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekg(0, std::ios::end);
        const auto size = static_cast<double>(file.tellg());

        const std::vector<char> zeros(static_cast<std::size_t>(size * (to - from)), 0);
        file.seekp(static_cast<std::streamoff>(size * from));
        file.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
    }

    void TestDamagedFiles(VorbisCodec& codec)
    {
        const char* path = "test_damaged.ogg";
        AudioBuffer loaded(kFrames, 2);

        Expect(EncodeNoise(codec, path), "the noise is encoded", 0);
        Damage(path, 0.5, 0.6);
        {
            auto decoder = codec.CreateDecoder();
            Expect(decoder->Open(std::make_shared<DiskFile>(path, eFileOpenMode_Read)), "a file with damaged sound is opened", 0);

            const AmUInt64 read = decoder->Load(&loaded);
            Expect(read > kFrames / 2 && read < kFrames, "the sound around the damage is read", static_cast<int>(read));
            Expect(decoder->Stream(&loaded, 0, 0, 1024) == 1024, "a damaged file is still usable", 0);
            decoder->Close();
        }

        Damage(path, 0.0, 0.1);
        {
            auto decoder = codec.CreateDecoder();
            Expect(!decoder->Open(std::make_shared<DiskFile>(path, eFileOpenMode_Read)), "a file with damaged headers is refused", 0);
        }
    }

    void TestChainedFiles(VorbisCodec& codec)
    {
        const char* path = "test_chained.ogg";

        for (const AmUInt16 second : { 1, 2 })
        {
            AudioBuffer first = MakeTones(2);
            AudioBuffer other = MakeTones(second);
            Expect(Encode(codec, path, first, 16) && Encode(codec, "test_link.ogg", other, 16), "the links are encoded", second);
            {
                std::ifstream link("test_link.ogg", std::ios::binary);
                std::ofstream file(path, std::ios::binary | std::ios::app);
                file << link.rdbuf();
            }

            auto decoder = codec.CreateDecoder();
            const bool opened = decoder->Open(std::make_shared<DiskFile>(path, eFileOpenMode_Read));
            Expect(opened == (second == 2), "a chained file is opened only if its format never changes", second);
            if (!opened)
                continue;

            AudioBuffer loaded(2 * kFrames, 2);
            Expect(decoder->Load(&loaded) == 2 * kFrames, "all the links are loaded", second);
            decoder->Close();
        }
    }
} // namespace

int main()
{
    MemoryManager::Initialize();

    {
        VorbisCodec codec;
        const char* path = "test_streaming.ogg";

        for (const AmUInt16 channels : { 8, 6, 2 })
        {
            AudioBuffer source = MakeTones(channels);
            Expect(Encode(codec, path, source, 16), "the file is encoded", channels);

            auto decoder = codec.CreateDecoder();
            Expect(decoder->Open(std::make_shared<DiskFile>(path, eFileOpenMode_Read)), "the file is opened", channels);

            AudioBuffer loaded(kFrames, channels);
            Expect(decoder->Load(&loaded) == kFrames, "the file is loaded in full", channels);
            for (AmUInt16 c = 0; c < channels; ++c)
            {
                Expect(Likeness(source[c].begin(), loaded[c].begin()) > 0.98, "each speaker gets its own sound back", c);

                // libvorbis raises the level of the LFE in 5.1 files.
                if (channels != 6 || c != 3)
                    Expect(std::abs(Level(loaded[c].begin()) - Level(source[c].begin())) < 0.03, "the level is kept", c);
            }

            TestStreaming(*decoder, loaded, 1024);
            TestStreaming(*decoder, loaded, 9000);
            decoder->Close();

            if (channels > 2)
                TestSpeakers(path, source);
        }

        TestDamagedFiles(codec);
        TestChainedFiles(codec);
    }

    std::cout << (gFailures == 0 ? "All the checks passed" : "Some checks failed") << std::endl;

    MemoryManager::Deinitialize();
    return gFailures == 0 ? 0 : 1;
}

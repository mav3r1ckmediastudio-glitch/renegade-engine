#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <wiAudio.h>
#include <wiResourceManager.h>

namespace renegade::bridge
{
    struct AudioClipOverview
    {
        std::array<float, 120> peaks{};
        std::size_t frames = 0;
        unsigned channels = 0;
        int sampleRate = 0;

        double Seconds() const noexcept
        {
            return sampleRate > 0 ? double(frames) / sampleRate : 0.0;
        }
    };

    // Wicked decodes Ogg to signed 16-bit PCM. An imported WAV retains its
    // original sample width, even though SampleInfo exposes a short pointer.
    inline unsigned AudioSampleBytes(const std::uint8_t* data, std::size_t length)
    {
        if (!data || length < 4) return 0;
        if (std::memcmp(data, "OggS", 4) == 0) return 2;
        if (length < 12 || std::memcmp(data, "RIFF", 4) || std::memcmp(data + 8, "WAVE", 4)) return 0;
        for (std::size_t i = 12; length - i >= 8;)
        {
            const auto* header = data + i;
            std::uint32_t size = 0;
            std::memcpy(&size, header + 4, 4);
            i += 8;
            if (size > length - i) return 0;
            if (!std::memcmp(header, "fmt ", 4))
            {
                if (size < 16 || data[i] != 1 || data[i + 1] != 0 || data[i + 15] != 0) return 0;
                const auto bits = data[i + 14];
                return bits > 0 && bits <= 32 && bits % 8 == 0 ? bits / 8 : 0;
            }
            i += size;
            if (i < length) i += size % 2;
        }
        return 0;
    }

    inline AudioClipOverview SummarizeAudio(const std::uint8_t* pcm, std::size_t length,
        unsigned bytes, unsigned channels, int rate)
    {
        AudioClipOverview result;
        if (!pcm || !bytes || bytes > 4 || !channels || channels > 8 || rate <= 0) return result;
        const auto stride = bytes * channels;
        result.frames = length / stride;
        if (!result.frames) return result;
        result.channels = channels;
        result.sampleRate = rate;
        // Bound work for music tracks. Each bin samples up to 256 interleaved frames.
        for (std::size_t i = 0; i < result.peaks.size(); ++i)
        {
            const auto begin = result.frames * i / result.peaks.size();
            const auto end = std::max(begin + 1, result.frames * (i + 1) / result.peaks.size());
            const auto step = (end - begin + 255) / 256;
            for (auto frame = begin; frame < end; frame += step)
            {
                for (unsigned c = 0; c < channels; ++c)
                {
                    const auto* p = pcm + frame * stride + c * bytes;
                    // The high 16 bits are sufficient at thumbnail resolution.
                    int sample = (int(p[bytes - 1]) - 128) * 256;
                    if (bytes > 1)
                    {
                        sample = int(p[bytes - 1]) * 256 + p[bytes - 2];
                        if (sample >= 32768) sample -= 65536;
                    }
                    result.peaks[i] = std::max(result.peaks[i], std::abs(sample) / 32768.f);
                }
            }
        }
        return result;
    }

    inline AudioClipOverview DescribeAudioClip(const wi::Resource& resource, const std::string& file)
    {
        if (!resource.IsValid() || !resource.GetSound().IsValid()) return {};
        const auto& encoded = resource.GetFileData();
        unsigned bytes = AudioSampleBytes(encoded.data(), std::min<std::size_t>(encoded.size(), 65536));
        if (encoded.empty())
        {
            std::array<std::uint8_t, 4096> header;
            std::ifstream input(std::filesystem::u8path(file), std::ios::binary);
            if (!input) return {};
            input.read(reinterpret_cast<char*>(header.data()), header.size());
            bytes = AudioSampleBytes(header.data(), std::size_t(input.gcount()));
        }
        if (!bytes) return {};
        const auto info = wi::audio::GetSampleInfo(&resource.GetSound());
        auto length = info.sample_count * sizeof(short);
#ifdef _WIN32
        // Pinned XAudio2 counts complete groups of 16-bit words per channel.
        // Never read beyond that lower bound, even for a partial last group.
        length *= info.channel_count;
#endif
        return SummarizeAudio(reinterpret_cast<const std::uint8_t*>(info.samples),
            length, bytes, info.channel_count, info.sample_rate);
    }
}
